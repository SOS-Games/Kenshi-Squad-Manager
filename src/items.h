#pragma once

#include "squad.h"

class Character;
class GameData;
class Inventory;
class Item;
class Weapon;

namespace ksm
{

typedef void (*ItemFn)(Item* item, Inventory* holder, void* user);

// Grid walk of the character inventory and an equipped backpack, plus one
// level of containers inside those. The callback must not destroy items
// until the walk returns.
void VisitCharacterItems(Character* who, ItemFn fn, void* user);

bool IsPackAnimal(Character* who);
bool HasRoomFor(Character* who, Item* item);

// Cooked or otherwise edible food. Raw meat (ITEM_FOOD_RESTRICTED) is not.
// This does not ask whether a particular race can eat it.
bool IsEdibleFood(Item* item);
// Cooked food is ITEM_FOOD (or the game's food data) with nutrition left,
// that this race can eat. ITEM_FOOD_RESTRICTED is raw meat and is skipped.
bool IsCookedFood(Item* item, Character* who);
int CountCookedFood(Character* who);

// Spare cooked food `eater` can eat on `owner`, after `keep` pieces the
// owner themselves can eat are held back. item is the first stack that can
// move. When the grid walk sees nothing, the game food query is tried.
struct CookedPick
{
    Item* item;
    Inventory* holder;
    int spare;
    int edible;
    int ownerEdible;
    int raw;
    int rejected;
    bool usedGameList;
};

// Cut and blunt resistance on an armour piece. Other items report 0.
void ArmorResistances(Item* item, float* cut, float* blunt);

void PickSpareCooked(Character* owner, Character* eater, int keep, CookedPick* out);

int GearLevel(Item* item);
bool IsWeaponItem(Item* item);
bool IsArmorItem(Item* item);
bool GearMeetsGrade(Item* item, int grade);
float ArmorScore(Item* item);
int ArmorSlot(Item* item);
bool CanWearArmor(Character* who, Item* item);
// Same category as an occupied weapon slot, and a strictly higher level.
// Unarmed characters (no weapon in either slot) are left unarmed.
bool IsStrictlyBetterWeapon(Character* who, Item* candidate);

// Which module a transfer belongs to. A module that would create items is
// stopped until Kenshi is restarted. The others keep running.
enum TransferChannel
{
    XFER_FEED = 0,
    XFER_HEAL = 1,
    XFER_LOOT = 2,
    XFER_UNLOAD = 3,
    XFER_COOK = 4
};

bool TransfersHalted(int channel);
void ResetTransferLog(int channel);
void LogTransferTick(int channel);

// True when the item is sitting in a building the player owns. Looting and
// stockpiling must not take those. Ground items and bodies are not buildings.
bool InPlayerBuilding(Item* item);

// holder is the inventory the item is in, or null for a loose world item.
// howMany < 0 takes the whole stack. One remove and one add. The move is kept
// only when the source count falls by the same amount the destination rises.
// A failed add is put back once, into the same inventory, and never dropped.
// The returned pointer is the stack now held by `to`. A stack merge can free
// that object, so callers may only test it for null.
Item* MoveItem(Character* from, Inventory* holder, Item* item, Character* to, int howMany, int channel);

// Same rules, into a building or container inventory rather than a character.
bool MoveIntoInventory(Character* from, Inventory* holder, Item* item, Inventory* dest, int howMany, int channel);

// Inventory that currently contains item, searching the character grid and
// an equipped backpack. Null when it is not on this character.
Inventory* InventoryHolding(Character* who, Item* item);

// Worn means the equipped flag, a weapon in a weapon slot, or a piece sitting
// in that armour section.
bool ItemIsWorn(Character* who, Item* item);

// Puts item into the slot it strictly upgrades. On success, *displaced is the
// piece that came off (now loose on `who`), or null when the slot was empty.
// On failure the previous piece is put back on and this returns false.
bool EquipOwnedItem(Character* who, Item* item, Item** displaced);

// Nearby characters, and loose weapon / armour / item objects. Both lists
// are deduped. Returns how many were written.
int GatherNearbyBodies(const Vec3& position, float radiusMetres, Character** out, int maxOut);
int GatherNearbyLoose(const Vec3& position, float radiusMetres, Item** out, int maxOut);

}
