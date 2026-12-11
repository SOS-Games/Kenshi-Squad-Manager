#include "msvc_compat.h"

#include "items.h"

#include "game_read.h"
#include "grade.h"
#include "log.h"
#include "offsets.h"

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

void VisitInventory(Inventory* inv, ItemFn fn, void* user, int depth)
{
    if (!inv || !fn || depth > 2)
    {
        return;
    }

    lektor<InventorySection*>& sections = inv->getAllSections();
    LektorView<InventorySection*> view = ViewLektor<InventorySection*>(&sections);
    void* seen[kMaxSeen];
    int seenCount = 0;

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
                if (!item || Seen(seen, seenCount, item))
                {
                    continue;
                }
                if (seenCount < kMaxSeen)
                {
                    seen[seenCount] = item;
                    seenCount += 1;
                }
                fn(item, inv, user);
                // Virtual: Item::_NV_getClassType does not see a ContainerItem override.
                if (depth < 2 && item->getClassType() == CONTAINER)
                {
                    ContainerItem* box = static_cast<ContainerItem*>(item);
                    Inventory* inner = box->_NV_getInventory();
                    if (inner && inner != inv)
                    {
                        VisitInventory(inner, fn, user, depth + 1);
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

}

void VisitCharacterItems(Character* who, ItemFn fn, void* user)
{
    if (!who || !fn || !who->isValid())
    {
        return;
    }
    Inventory* inv = who->_NV_getInventory();
    VisitInventory(inv, fn, user, 0);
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
    ContainerItem* pack = who->hasABackpackOn();
    if (!pack)
    {
        return 0;
    }
    return pack->_NV_getInventory();
}

bool InventoryRoom(Inventory* inv, GameData* data)
{
    return inv && data && inv->_NV_hasRoomForItem(data);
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
    GameData* data = moving ? moving->_NV_getGameData() : 0;
    if (!InventoryRoom(pack, data))
    {
        return false;
    }
    int quantity = ReadI32(moving, kItemQuantity);
    if (quantity < 1)
    {
        quantity = 1;
    }
    if (pack->_NV_tryAddItem(moving, quantity))
    {
        return true;
    }
    return pack->_NV_addItem(moving, quantity, false, false);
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
    Inventory* inv = who->_NV_getInventory();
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
    GameData* data = item->_NV_getGameData();
    if (!data)
    {
        return false;
    }
    if (InventoryRoom(BackpackInventory(who), data))
    {
        return true;
    }
    if (who->_NV_hasRoomForItem(data))
    {
        return true;
    }
    return InventoryRoom(who->_NV_getInventory(), data);
}

bool IsCookedFood(Item* item, Character* who)
{
    if (!item || !who || !who->isValid())
    {
        return false;
    }
    if (ReadI32(item, kItemFunction) != (int)ITEM_FOOD)
    {
        return false;
    }
    if (ReadFloat(item, kItemCharges) <= 0.0f)
    {
        return false;
    }
    RaceData* race = who->_NV_getRace();
    if (!race)
    {
        return false;
    }
    return race->canEat(item, who->isAnimal() != 0);
}

int CountCookedFood(Character* who)
{
    FoodCount count;
    count.who = who;
    count.total = 0;
    VisitCharacterItems(who, &CountFoodVisit, &count);
    return count.total;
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
    RaceData* race = who->_NV_getRace();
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
    GameData* data = item->_NV_getGameData();
    RaceLimiter* limits = RaceLimiter::getSingleton();
    if (limits && data && !limits->_NV_canEquip(data, race, false))
    {
        return false;
    }
    Inventory* inv = who->_NV_getInventory();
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

bool IsStrictlyBetterWeapon(Character* who, Item* candidate)
{
    if (!who || !candidate || !who->isValid() || who->isAnimal())
    {
        return false;
    }
    Weapon* next = candidate->isWeapon();
    if (!next)
    {
        return false;
    }
    WeaponCategory category = next->getCategory();
    if (category == SKILL_UNARMED || category == ATTACK_NULL || category >= NUM_SKILL_TYPES)
    {
        return false;
    }
    int level = ReadI32(next, kGearLevel0100);
    Inventory* inv = who->_NV_getInventory();
    Weapon* primary = inv ? inv->getPrimaryWeapon() : 0;
    Weapon* secondary = inv ? inv->getSecondaryWeapon() : 0;
    if (!primary)
    {
        primary = who->getCurrentWeapon();
    }

    bool better = false;
    if (primary && primary != next && primary->getCategory() == category && level > ReadI32(primary, kGearLevel0100))
    {
        better = true;
    }
    if (secondary && secondary != primary && secondary != next && secondary->getCategory() == category && level > ReadI32(secondary, kGearLevel0100))
    {
        better = true;
    }
    return better;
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
        if (from && ReadU8(item, kItemEquipped) != 0)
        {
            InventorySection* section = SectionHolding(holder, item);
            if (section && !section->name.empty())
            {
                // Virtual. Humans override unequip; Character::_NV_unequipItem
                // does not take a bandit's worn piece off.
                from->unequipItem(section->name, item);
            }
        }
        moving = holder->_NV_removeItemDontDestroy_returnsItem(item, howMany, true);
        if (!moving)
        {
            return 0;
        }
    }
    if (IsPackAnimal(to) && AddToBackpack(to, moving))
    {
        return moving;
    }
    if (!to->_NV_giveItem(moving, false, false))
    {
        if (!AddToBackpack(to, moving))
        {
            if (!from || !from->isValid() || !from->_NV_giveItem(moving, true, false))
            {
                Logf(LOG_ERROR, "An item left its holder and could not be given to the squad or returned.");
            }
            return 0;
        }
    }
    return moving;
}

bool EquipOwnedItem(Character* who, Item* item)
{
    if (!who || !item || !who->isValid())
    {
        return false;
    }
    Inventory* inv = who->_NV_getInventory();
    if (!inv)
    {
        return false;
    }
    return inv->equipItem(item);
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
