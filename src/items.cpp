#include "msvc_compat.h"

#include "items.h"

#include "game_read.h"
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

int GradeFloor(int grade)
{
    static const int kFloors[6] = { 0, 20, 40, 60, 80, 95 };
    if (grade < 0)
    {
        grade = 0;
    }
    if (grade > 5)
    {
        grade = 5;
    }
    return kFloors[grade];
}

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
                if (depth < 2 && item->_NV_getClassType() == CONTAINER)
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

bool IsPackAnimal(Character* who)
{
    if (!who || !who->isValid() || !who->_NV_isAnimal())
    {
        return false;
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
    Inventory* inv = who->_NV_getInventory();
    GameData* data = item->_NV_getGameData();
    if (!inv || !data)
    {
        return false;
    }
    return inv->_NV_hasRoomForItem(data);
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
    return race->canEat(item, who->_NV_isAnimal() != 0);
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
    Gear* gear = item->_NV_isGear();
    if (!gear)
    {
        return -1;
    }
    return gear->_NV_getLevel();
}

bool IsWeaponItem(Item* item)
{
    return item && item->_NV_isWeapon() != 0;
}

bool IsArmorItem(Item* item)
{
    return item && item->_NV_isArmour() != 0 && item->_NV_isLockedArmour() == 0;
}

bool GearMeetsGrade(Item* item, int grade)
{
    int level = GearLevel(item);
    if (level < 0)
    {
        return false;
    }
    return level >= GradeFloor(grade);
}

float ArmorScore(Item* item)
{
    if (!item)
    {
        return -1.0f;
    }
    Armour* armour = item->_NV_isArmour();
    if (!armour || item->_NV_isLockedArmour())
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
    if (!who || !item || !who->isValid() || who->_NV_isAnimal())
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
    if (!who || !candidate || !who->isValid() || who->_NV_isAnimal())
    {
        return false;
    }
    Weapon* next = candidate->_NV_isWeapon();
    if (!next)
    {
        return false;
    }
    WeaponCategory category = next->getCategory();
    if (category == SKILL_UNARMED || category == ATTACK_NULL || category >= NUM_SKILL_TYPES)
    {
        return false;
    }
    int level = next->_NV_getLevel();
    Inventory* inv = who->_NV_getInventory();
    Weapon* primary = inv ? inv->getPrimaryWeapon() : 0;
    Weapon* secondary = inv ? inv->getSecondaryWeapon() : 0;
    if (!primary)
    {
        primary = who->getCurrentWeapon();
    }

    bool better = false;
    if (primary && primary != next && primary->getCategory() == category && level > primary->_NV_getLevel())
    {
        better = true;
    }
    if (secondary && secondary != primary && secondary != next && secondary->getCategory() == category && level > secondary->_NV_getLevel())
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
        moving = holder->_NV_removeItemDontDestroy_returnsItem(item, howMany, true);
        if (!moving)
        {
            return 0;
        }
    }
    if (!to->_NV_giveItem(moving, false, false))
    {
        if (!from || !from->isValid() || !from->_NV_giveItem(moving, true, false))
        {
            Logf(LOG_ERROR, "An item left its holder and could not be given to the squad or returned.");
        }
        return 0;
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
