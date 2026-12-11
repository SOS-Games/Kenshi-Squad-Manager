#include "msvc_compat.h"

#include "items.h"

#include "game_read.h"
#include "grade.h"
#include "log.h"
#include "offsets.h"
#include "squad_rules.h"

#include <kenshi/Character.h>
#include <kenshi/Enums.h>
#include <kenshi/GameWorld.h>
#include <kenshi/Gear.h>
#include <kenshi/Globals.h>
#include <kenshi/Inventory.h>
#include <kenshi/Item.h>
#include <kenshi/RaceData.h>
#include <kenshi/RootObject.h>
#include <kenshi/util/lektor.h>

#include <ogre/OgreVector3.h>

#include <string.h>

namespace ksm
{
namespace
{

static const int kMaxSeen = 256;
static const int kSphereCap = 48;
static const int kArmorSlots[] = {
    ATTACH_HAT,
    ATTACH_SHIRT,
    ATTACH_BODY,
    ATTACH_LEGS,
    ATTACH_BOOTS,
    ATTACH_GLOVES,
    ATTACH_BELT,
    ATTACH_NECK
};

bool Seen(void** seen, int seenCount, void* pointer)
{
    for (int i = 0; i < seenCount; ++i)
    {
        if (seen[i] == pointer)
        {
            return true;
        }
    }
    return false;
}

bool ManagedArmorSlot(int slot)
{
    for (int i = 0; i < (int)(sizeof(kArmorSlots) / sizeof(kArmorSlots[0])); ++i)
    {
        if (kArmorSlots[i] == slot)
        {
            return true;
        }
    }
    return false;
}

struct WalkState
{
    ItemFn fn;
    void* user;
    void* seenItem[kMaxSeen];
    int seenItems;
    Inventory* seenInv[16];
    int seenInvs;
};

bool MarkInv(WalkState* st, Inventory* inv)
{
    if (!st || !inv)
    {
        return false;
    }
    for (int i = 0; i < st->seenInvs; ++i)
    {
        if (st->seenInv[i] == inv)
        {
            return false;
        }
    }
    if (st->seenInvs < 16)
    {
        st->seenInv[st->seenInvs] = inv;
        st->seenInvs += 1;
    }
    return true;
}

// Item::getInventory is the null stub at 0xD2240. ContainerItem overrides it.
// If that virtual still returns null, the inventory pointer is the field at 0x290.
Inventory* OpenContainer(ContainerItem* box)
{
    if (!box)
    {
        return 0;
    }
    Inventory* inner = box->getInventory();
    if (!inner)
    {
        inner = static_cast<Inventory*>(ReadPtr(box, kContainerInventory));
    }
    return inner;
}

Inventory* ContainerInventory(Item* item)
{
    if (!item || item->getClassType() != CONTAINER)
    {
        return 0;
    }
    return OpenContainer(static_cast<ContainerItem*>(item));
}

void VisitInventory(Inventory* inv, WalkState* st, int depth)
{
    if (!inv || !st || !st->fn || depth > 2)
    {
        return;
    }
    if (!MarkInv(st, inv))
    {
        return;
    }

    lektor<InventorySection*>& sections = inv->getAllSections();
    LektorView<InventorySection*> view = ViewLektor<InventorySection*>(&sections);

    for (unsigned int s = 0; s < view.count; ++s)
    {
        InventorySection* section = view.data[s];
        if (!section)
        {
            continue;
        }
        int width = ReadI32(section, kSectionWidth);
        int height = ReadI32(section, kSectionHeight);
        if (width <= 0 || height <= 0 || width > 64 || height > 64)
        {
            continue;
        }
        for (int y = 0; y < height; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                Item* item = section->getItemAt(x, y);
                if (!item || Seen(st->seenItem, st->seenItems, item))
                {
                    continue;
                }
                if (st->seenItems < kMaxSeen)
                {
                    st->seenItem[st->seenItems] = item;
                    st->seenItems += 1;
                }
                st->fn(item, inv, st->user);
                if (depth < 2)
                {
                    Inventory* inner = ContainerInventory(item);
                    if (inner && inner != inv)
                    {
                        VisitInventory(inner, st, depth + 1);
                    }
                }
            }
        }
    }
}

lektor<RootObject*>* SphereList()
{
    // Kept for the process lifetime so the game can reuse the buffer it fills.
    // The header lektor does not free that buffer, which matches phase 1's
    // choice to avoid a destructor on a list this compiler laid out.
    static lektor<RootObject*> list;
    return &list;
}

void AppendSphere(const Ogre::Vector3& position, float radius, itemType type, void** out, int* count, int maxOut)
{
    if (!ou || !out || !count || *count >= maxOut || radius <= 0.0f)
    {
        return;
    }
    lektor<RootObject*>* list = SphereList();
    if (!list)
    {
        return;
    }
    list->count = 0;
    ou->getObjectsWithinSphere(*list, position, radius, type, kSphereCap, 0);
    unsigned int n = list->count;
    if (n > (unsigned int)kSphereCap)
    {
        n = (unsigned int)kSphereCap;
    }
    RootObject** data = list->stuff;
    if (!data)
    {
        return;
    }
    for (unsigned int i = 0; i < n && *count < maxOut; ++i)
    {
        RootObject* object = data[i];
        if (!object || Seen(out, *count, object))
        {
            continue;
        }
        out[*count] = object;
        *count += 1;
    }
}

struct FoodCount
{
    Character* who;
    int total;
};

void CountFoodVisit(Item* item, Inventory*, void* user)
{
    FoodCount* count = static_cast<FoodCount*>(user);
    if (!count || !IsCookedFood(item, count->who))
    {
        return;
    }
    int quantity = ReadI32(item, kItemQuantity);
    if (quantity < 1)
    {
        quantity = 1;
    }
    count->total += quantity;
}

struct FoodWalk
{
    Character* eater;
    Character* owner;
    int keep;
    int edible;
    int both;
    int raw;
    int rejected;
    int reservedPieces;
    Item* first;
    Inventory* firstHolder;
};

int StackQuantity(Item* item)
{
    int quantity = ReadI32(item, kItemQuantity);
    if (quantity < 1)
    {
        quantity = 1;
    }
    return quantity;
}

void FoodWalkVisit(Item* item, Inventory* holder, void* user)
{
    FoodWalk* walk = static_cast<FoodWalk*>(user);
    if (!walk || !item)
    {
        return;
    }
    int function = ReadI32(item, kItemFunction);
    if (function == (int)ITEM_FOOD_RESTRICTED && !item->isGoodFood())
    {
        walk->raw += 1;
        return;
    }
    bool eaterOk = IsCookedFood(item, walk->eater);
    bool ownerOk = walk->owner && IsCookedFood(item, walk->owner);
    if (!eaterOk)
    {
        bool looksCooked = item->isGoodFood() || function == (int)ITEM_FOOD;
        if (!looksCooked)
        {
            GameData* data = item->getGameData();
            looksCooked = data && Item::isFood(data);
        }
        if (looksCooked)
        {
            walk->rejected += 1;
        }
        return;
    }
    int quantity = StackQuantity(item);
    walk->edible += quantity;
    if (ownerOk)
    {
        walk->both += quantity;
    }
    int lockLeft = walk->keep - walk->reservedPieces;
    if (lockLeft < 0)
    {
        lockLeft = 0;
    }
    int lockedHere = 0;
    if (ownerOk && lockLeft > 0)
    {
        lockedHere = quantity < lockLeft ? quantity : lockLeft;
        walk->reservedPieces += lockedHere;
    }
    if (quantity > lockedHere && !walk->first)
    {
        walk->first = item;
        walk->firstHolder = holder;
    }
}

}

void VisitCharacterItems(Character* who, ItemFn fn, void* user)
{
    if (!who || !fn || !who->isValid())
    {
        return;
    }
    WalkState st;
    memset(&st, 0, sizeof(st));
    st.fn = fn;
    st.user = user;
    VisitInventory(who->getInventory(), &st, 0);
    VisitInventory(OpenContainer(who->hasABackpackOn()), &st, 0);
}

bool SectionHasGrid(Inventory* inv, int minCells)
{
    if (!inv || minCells < 1)
    {
        return false;
    }
    lektor<InventorySection*>& sections = inv->getAllSections();
    LektorView<InventorySection*> view = ViewLektor<InventorySection*>(&sections);
    for (unsigned int s = 0; s < view.count; ++s)
    {
        InventorySection* section = view.data[s];
        if (!section || ReadU8(section, kSectionEnabled) == 0)
        {
            continue;
        }
        int width = ReadI32(section, kSectionWidth);
        int height = ReadI32(section, kSectionHeight);
        if (width > 0 && height > 0 && width <= 64 && height <= 64 && width * height >= minCells)
        {
            return true;
        }
    }
    return false;
}

Inventory* BackpackInventory(Character* who)
{
    if (!who)
    {
        return 0;
    }
    return OpenContainer(who->hasABackpackOn());
}

bool InventoryRoom(Inventory* inv, GameData* data)
{
    return inv && data && inv->hasRoomForItem(data);
}

InventorySection* SectionHolding(Inventory* inv, Item* item)
{
    if (!inv || !item)
    {
        return 0;
    }
    lektor<InventorySection*>& sections = inv->getAllSections();
    LektorView<InventorySection*> view = ViewLektor<InventorySection*>(&sections);
    for (unsigned int s = 0; s < view.count; ++s)
    {
        InventorySection* section = view.data[s];
        if (section && section->hasItem(item))
        {
            return section;
        }
    }
    return 0;
}

bool AddToBackpack(Character* to, Item* moving)
{
    Inventory* pack = BackpackInventory(to);
    GameData* data = moving ? moving->getGameData() : 0;
    if (!InventoryRoom(pack, data))
    {
        return false;
    }
    int quantity = ReadI32(moving, kItemQuantity);
    if (quantity < 1)
    {
        quantity = 1;
    }
    if (pack->tryAddItem(moving, quantity))
    {
        return true;
    }
    return pack->addItem(moving, quantity, false, false);
}

bool IsPackAnimal(Character* who)
{
    // Virtual: Character::_NV_isAnimal is the humanoid body and returns null
    // for a garru or a bull. Those animals keep their cargo in an equipped
    // backpack ContainerItem, not in a large non-equip section.
    if (!who || !who->isValid() || !who->isAnimal())
    {
        return false;
    }
    if (SectionHasGrid(BackpackInventory(who), 4))
    {
        return true;
    }
    Inventory* inv = who->getInventory();
    if (!inv)
    {
        return false;
    }
    lektor<InventorySection*>& sections = inv->getAllSections();
    LektorView<InventorySection*> view = ViewLektor<InventorySection*>(&sections);
    for (unsigned int s = 0; s < view.count; ++s)
    {
        InventorySection* section = view.data[s];
        if (!section || ReadU8(section, kSectionEnabled) == 0)
        {
            continue;
        }
        if (ReadU8(section, kSectionEquip) != 0)
        {
            continue;
        }
        int width = ReadI32(section, kSectionWidth);
        int height = ReadI32(section, kSectionHeight);
        if (width > 0 && height > 0 && width <= 64 && height <= 64 && width * height >= 16)
        {
            return true;
        }
    }
    return false;
}

bool HasRoomFor(Character* who, Item* item)
{
    if (!who || !item || !who->isValid())
    {
        return false;
    }
    GameData* data = item->getGameData();
    if (!data)
    {
        return false;
    }
    if (InventoryRoom(BackpackInventory(who), data))
    {
        return true;
    }
    if (who->hasRoomForItem(data))
    {
        return true;
    }
    return InventoryRoom(who->getInventory(), data);
}

bool IsCookedFood(Item* item, Character* who)
{
    if (!item || !who || !who->isValid())
    {
        return false;
    }
    int function = ReadI32(item, kItemFunction);
    // isGoodFood() is Item's default body and stays false. itemFunction is the
    // field the headers document. Item::isFood is the game's data check, used
    // when the field does not say ITEM_FOOD. Raw meat stays ITEM_FOOD_RESTRICTED.
    if (function == (int)ITEM_FOOD_RESTRICTED && !item->isGoodFood())
    {
        return false;
    }
    bool cooked = item->isGoodFood() || function == (int)ITEM_FOOD;
    if (!cooked)
    {
        GameData* data = item->getGameData();
        if (data && Item::isFood(data))
        {
            cooked = true;
        }
    }
    if (!cooked)
    {
        return false;
    }
    // A fresh stack often has both charge fields at 0 because that item does
    // not use charges. Only an item whose full-charge amount is set, and
    // whose charges are spent, is empty.
    float fullCharges = ReadFloat(item, kItemFullCharges);
    if (fullCharges > 0.0f && ReadFloat(item, kItemCharges) <= 0.0f && !item->isGoodFood())
    {
        return false;
    }
    RaceData* race = who->getRace();
    if (!race)
    {
        return false;
    }
    bool animal = who->isAnimal() != 0;
    if (race->canEat(item, animal))
    {
        return true;
    }
    GameData* eaten = item->getGameData();
    return eaten && race->canEat(eaten, animal);
}

int CountCookedFood(Character* who)
{
    FoodCount count;
    count.who = who;
    count.total = 0;
    VisitCharacterItems(who, &CountFoodVisit, &count);
    return count.total;
}

namespace
{

Item* GameCookedFood(Character* owner, Character* eater, Inventory** holderOut)
{
    if (holderOut)
    {
        *holderOut = 0;
    }
    if (!owner || !eater)
    {
        return 0;
    }
    Inventory* lists[2];
    lists[0] = owner->getInventory();
    lists[1] = BackpackInventory(owner);
    for (int i = 0; i < 2; ++i)
    {
        Inventory* inv = lists[i];
        if (!inv || (i == 1 && inv == lists[0]))
        {
            continue;
        }
        Item* item = inv->_getBestFoodItem(ITEM_FOOD, eater);
        if (!item)
        {
            continue;
        }
        if (ReadI32(item, kItemFunction) == (int)ITEM_FOOD_RESTRICTED && !item->isGoodFood())
        {
            continue;
        }
        if (holderOut)
        {
            *holderOut = inv;
        }
        return item;
    }
    return 0;
}

}

void PickSpareCooked(Character* owner, Character* eater, int keep, CookedPick* out)
{
    if (!out)
    {
        return;
    }
    out->item = 0;
    out->holder = 0;
    out->spare = 0;
    out->edible = 0;
    out->ownerEdible = 0;
    out->raw = 0;
    out->rejected = 0;
    out->usedGameList = false;
    if (!owner || !eater || !owner->isValid() || !eater->isValid())
    {
        return;
    }
    if (keep < 0)
    {
        keep = 0;
    }
    FoodWalk walk;
    memset(&walk, 0, sizeof(walk));
    walk.eater = eater;
    walk.owner = owner;
    walk.keep = keep;
    VisitCharacterItems(owner, &FoodWalkVisit, &walk);
    if (!walk.first && walk.edible == 0)
    {
        Inventory* holder = 0;
        Item* found = GameCookedFood(owner, eater, &holder);
        if (found)
        {
            walk.first = found;
            walk.firstHolder = holder;
            walk.edible = 1;
            if (IsCookedFood(found, owner))
            {
                walk.both = 1;
            }
            out->usedGameList = true;
        }
    }
    out->edible = walk.edible;
    out->ownerEdible = walk.both;
    out->spare = SpareFoodStacks(walk.edible, walk.both, keep);
    out->raw = walk.raw;
    out->rejected = walk.rejected;
    if (out->spare > 0)
    {
        out->item = walk.first;
        out->holder = walk.firstHolder;
    }
}

int GearLevel(Item* item)
{
    if (!item)
    {
        return -1;
    }
    // Virtual. Item::_NV_isGear is the base body and returns null for weapons
    // and armour, so a stockpile check on an Item* never saw the gear.
    Gear* gear = item->isGear();
    if (!gear)
    {
        return -1;
    }
    return ReadI32(gear, kGearLevel0100);
}

bool IsWeaponItem(Item* item)
{
    return item && item->isWeapon() != 0;
}

bool IsArmorItem(Item* item)
{
    return item && item->isArmour() != 0 && item->isLockedArmour() == 0;
}

bool GearMeetsGrade(Item* item, int grade)
{
    return LevelMeetsGrade(GearLevel(item), grade);
}

void ArmorResistances(Item* item, float* cut, float* blunt)
{
    if (cut)
    {
        *cut = 0.0f;
    }
    if (blunt)
    {
        *blunt = 0.0f;
    }
    if (!item)
    {
        return;
    }
    Armour* armour = item->isArmour();
    if (!armour)
    {
        return;
    }
    if (cut)
    {
        *cut = ReadFloat(armour, kArmourCut);
    }
    if (blunt)
    {
        *blunt = ReadFloat(armour, kArmourBlunt);
    }
}

float ArmorScore(Item* item)
{
    if (!item)
    {
        return -1.0f;
    }
    Armour* armour = item->isArmour();
    if (!armour || item->isLockedArmour())
    {
        return -1.0f;
    }

    float coverage = 0.0f;
    typedef ogre_unordered_map<GameData*, float>::type CoverageMap;
    CoverageMap::iterator it = armour->bodypartCoverage.begin();
    CoverageMap::iterator end = armour->bodypartCoverage.end();
    for (; it != end; ++it)
    {
        if (it->second > 0.0f)
        {
            coverage += it->second;
        }
    }
    float resist = ReadFloat(armour, kArmourCut) + ReadFloat(armour, kArmourBlunt) + ReadFloat(armour, kArmourPierce);
    if (resist < 0.0f)
    {
        resist = 0.0f;
    }
    float weight = coverage;
    if (weight <= 0.0f && armour->hasArmourCoverage())
    {
        weight = 1.0f;
    }
    if (weight < 0.0f)
    {
        weight = 0.0f;
    }
    return weight * (1.0f + resist);
}

int ArmorSlot(Item* item)
{
    if (!IsArmorItem(item))
    {
        return -1;
    }
    int slot = ReadI32(item, kItemSlot);
    if (!ManagedArmorSlot(slot))
    {
        return -1;
    }
    return slot;
}

bool CanWearArmor(Character* who, Item* item)
{
    if (!who || !item || !who->isValid() || who->isAnimal())
    {
        return false;
    }
    int slot = ArmorSlot(item);
    if (slot < 0)
    {
        return false;
    }
    RaceData* race = who->getRace();
    if (!race)
    {
        return false;
    }
    if (slot == ATTACH_HAT && ReadU8(race, kRaceNoHats) != 0)
    {
        return false;
    }
    if (slot == ATTACH_SHIRT && ReadU8(race, kRaceNoShirts) != 0)
    {
        return false;
    }
    if (slot == ATTACH_BOOTS && ReadU8(race, kRaceNoShoes) != 0)
    {
        return false;
    }
    GameData* data = item->getGameData();
    RaceLimiter* limits = RaceLimiter::getSingleton();
    if (limits && data && !limits->_NV_canEquip(data, race, false))
    {
        return false;
    }
    Inventory* inv = who->getInventory();
    if (!inv)
    {
        return false;
    }
    InventorySection* section = inv->getSectionOfType((AttachSlot)slot);
    if (!section || ReadU8(section, kSectionEnabled) == 0)
    {
        return false;
    }
    if (!section->isLimitedSlotCompatible(item))
    {
        return false;
    }
    return true;
}

namespace
{

int ChooseWeaponSlot(Character* who, Weapon* next, Weapon** outOld)
{
    if (outOld)
    {
        *outOld = 0;
    }
    if (!who || !next || !who->isValid() || who->isAnimal())
    {
        return 0;
    }
    WeaponCategory category = next->getCategory();
    if (category == SKILL_UNARMED || category == ATTACK_NULL || category >= NUM_SKILL_TYPES)
    {
        return 0;
    }
    int level = ReadI32(next, kGearLevel0100);
    Inventory* inv = who->getInventory();
    Weapon* primary = inv ? inv->getPrimaryWeapon() : 0;
    Weapon* secondary = inv ? inv->getSecondaryWeapon() : 0;
    if (!primary)
    {
        primary = who->getCurrentWeapon();
    }
    if (secondary == primary)
    {
        secondary = 0;
    }
    int primaryLevel = -1;
    int primaryCategory = -1;
    int secondaryLevel = -1;
    int secondaryCategory = -1;
    if (primary && primary != next)
    {
        primaryCategory = (int)primary->getCategory();
        primaryLevel = ReadI32(primary, kGearLevel0100);
    }
    if (secondary && secondary != next)
    {
        secondaryCategory = (int)secondary->getCategory();
        secondaryLevel = ReadI32(secondary, kGearLevel0100);
    }
    int slot = WeaponSlotToReplace(level, (int)category, primaryLevel, primaryCategory, secondaryLevel, secondaryCategory);
    if (outOld)
    {
        if (slot == 1)
        {
            *outOld = primary;
        }
        else if (slot == 2)
        {
            *outOld = secondary;
        }
    }
    return slot;
}

Item* WornArmorPiece(InventorySection* section, int slot)
{
    if (!section || slot < 0)
    {
        return 0;
    }
    int width = ReadI32(section, kSectionWidth);
    int height = ReadI32(section, kSectionHeight);
    if (width <= 0 || height <= 0 || width > 64 || height > 64)
    {
        return 0;
    }
    bool equippedSection = ReadU8(section, kSectionEquip) != 0;
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            Item* owned = section->getItemAt(x, y);
            if (!owned || ArmorSlot(owned) != slot)
            {
                continue;
            }
            if (ReadU8(owned, kItemEquipped) != 0 || equippedSection)
            {
                return owned;
            }
        }
    }
    return 0;
}

bool TakeOff(Character* who, Item* item)
{
    if (!who || !item)
    {
        return false;
    }
    Inventory* inv = who->getInventory();
    InventorySection* section = SectionHolding(inv, item);
    if (!section || section->name.empty())
    {
        return false;
    }
    who->unequipItem(section->name, item);
    return true;
}

}

bool IsStrictlyBetterWeapon(Character* who, Item* candidate)
{
    if (!who || !candidate)
    {
        return false;
    }
    return ChooseWeaponSlot(who, candidate->isWeapon(), 0) != 0;
}

bool ItemIsWorn(Character* who, Item* item)
{
    if (!who || !item)
    {
        return false;
    }
    if (ReadU8(item, kItemEquipped) != 0)
    {
        return true;
    }
    Inventory* inv = who->getInventory();
    if (!inv)
    {
        return false;
    }
    Weapon* weapon = item->isWeapon();
    if (weapon)
    {
        if (inv->getPrimaryWeapon() == weapon || inv->getSecondaryWeapon() == weapon)
        {
            return true;
        }
        if (who->getCurrentWeapon() == weapon)
        {
            return true;
        }
    }
    int slot = ArmorSlot(item);
    if (slot >= 0)
    {
        InventorySection* section = inv->getSectionOfType((AttachSlot)slot);
        if (section && ReadU8(section, kSectionEquip) != 0 && section->hasItem(item))
        {
            return true;
        }
    }
    return false;
}

Inventory* InventoryHolding(Character* who, Item* item)
{
    if (!who || !item)
    {
        return 0;
    }
    Inventory* inv = who->getInventory();
    if (SectionHolding(inv, item) || (inv && inv->hasItem(item)))
    {
        return inv;
    }
    Inventory* pack = BackpackInventory(who);
    if (pack && pack != inv && (SectionHolding(pack, item) || pack->hasItem(item)))
    {
        return pack;
    }
    return 0;
}

Item* MoveItem(Character* from, Inventory* holder, Item* item, Character* to, int howMany)
{
    if (!item || !to || !to->isValid() || from == to)
    {
        return 0;
    }
    Item* moving = item;
    if (holder)
    {
        if (howMany < 0)
        {
            howMany = ReadI32(item, kItemQuantity);
        }
        if (howMany < 1)
        {
            howMany = 1;
        }
        // Worn gear stays in the equipped section until the character is told
        // to take it off. removeItem on its own leaves that piece behind.
        if (from && (ReadU8(item, kItemEquipped) != 0 || ItemIsWorn(from, item)))
        {
            TakeOff(from, item);
        }
        moving = holder->removeItemDontDestroy_returnsItem(item, howMany, true);
        if (!moving)
        {
            return 0;
        }
    }
    if (IsPackAnimal(to) && AddToBackpack(to, moving))
    {
        return moving;
    }
    if (!to->giveItem(moving, false, false))
    {
        if (!AddToBackpack(to, moving))
        {
            if (!from || !from->isValid() || !from->giveItem(moving, true, false))
            {
                Logf(LOG_ERROR, "An item left its holder and could not be given to the squad or returned.");
            }
            return 0;
        }
    }
    return moving;
}

bool EquipOwnedItem(Character* who, Item* item, Item** displaced)
{
    if (displaced)
    {
        *displaced = 0;
    }
    if (!who || !item || !who->isValid() || who->isAnimal())
    {
        return false;
    }
    Inventory* inv = who->getInventory();
    if (!inv)
    {
        return false;
    }

    Item* old = 0;
    Weapon* next = item->isWeapon();
    if (next)
    {
        Weapon* oldWeapon = 0;
        if (ChooseWeaponSlot(who, next, &oldWeapon) == 0)
        {
            return false;
        }
        old = oldWeapon;
    }
    else if (IsArmorItem(item))
    {
        int slot = ArmorSlot(item);
        InventorySection* section = slot >= 0 ? inv->getSectionOfType((AttachSlot)slot) : 0;
        old = WornArmorPiece(section, slot);
        float worn = old ? ArmorScore(old) : -1.0f;
        if (!ArmorIsUpgrade(worn, ArmorScore(item)))
        {
            return false;
        }
    }
    else
    {
        return false;
    }

    if (old && old != item)
    {
        TakeOff(who, old);
        if (ItemIsWorn(who, old))
        {
            return false;
        }
    }
    if (!inv->equipItem(item) || !ItemIsWorn(who, item))
    {
        TakeOff(who, item);
        if (old && old != item)
        {
            inv->equipItem(old);
        }
        return false;
    }
    if (displaced && old && old != item && !ItemIsWorn(who, old))
    {
        *displaced = old;
    }
    return true;
}

int GatherNearbyBodies(const Vec3& position, float radiusMetres, Character** out, int maxOut)
{
    if (!out || maxOut <= 0 || !ou)
    {
        return 0;
    }
    void* raw[kSphereCap];
    int rawCount = 0;
    Ogre::Vector3 center(position.x, position.y, position.z);
    AppendSphere(center, radiusMetres, CHARACTER, raw, &rawCount, kSphereCap);
    int written = 0;
    for (int i = 0; i < rawCount && written < maxOut; ++i)
    {
        RootObject* object = static_cast<RootObject*>(raw[i]);
        if (!object || !object->isValid() || object->getDataType() != CHARACTER)
        {
            continue;
        }
        out[written] = static_cast<Character*>(object);
        written += 1;
    }
    return written;
}

int GatherNearbyLoose(const Vec3& position, float radiusMetres, Item** out, int maxOut)
{
    if (!out || maxOut <= 0 || !ou)
    {
        return 0;
    }
    static const itemType kTypes[4] = { ITEM, WEAPON, ARMOUR, CROSSBOW };
    void* raw[kSphereCap];
    int rawCount = 0;
    Ogre::Vector3 center(position.x, position.y, position.z);
    for (int t = 0; t < 4; ++t)
    {
        AppendSphere(center, radiusMetres, kTypes[t], raw, &rawCount, kSphereCap);
    }
    int written = 0;
    for (int i = 0; i < rawCount && written < maxOut; ++i)
    {
        RootObject* object = static_cast<RootObject*>(raw[i]);
        if (!object || !object->isValid() || !object->_NV_typeIsAnItem())
        {
            continue;
        }
        Item* item = static_cast<Item*>(object);
        if (ReadU8(item, kItemInInventory) != 0)
        {
            continue;
        }
        out[written] = item;
        written += 1;
    }
    return written;
}

}
