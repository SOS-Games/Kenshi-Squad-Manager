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

// Grid walk, including one level of backpack contents. The callback must not
// destroy items until the walk returns.
void VisitCharacterItems(Character* who, ItemFn fn, void* user);

bool IsPackAnimal(Character* who);
bool HasRoomFor(Character* who, Item* item);

// Cooked / edible food is ITEM_FOOD with charges left that this race can eat.
// ITEM_FOOD_RESTRICTED is raw meat and other race-locked food, and is skipped.
bool IsCookedFood(Item* item, Character* who);
int CountCookedFood(Character* who);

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

// holder is the inventory the item is in, or null for a loose world item.
// howMany < 0 takes the whole stack. On failure a removed stack is put back.
// The returned pointer is the stack now held by `to` (a split can be a new object).
Item* MoveItem(Character* from, Inventory* holder, Item* item, Character* to, int howMany);
bool EquipOwnedItem(Character* who, Item* item);

// Nearby characters, and loose weapon / armour / item objects. Both lists
// are deduped. Returns how many were written.
int GatherNearbyBodies(const Vec3& position, float radiusMetres, Character** out, int maxOut);
int GatherNearbyLoose(const Vec3& position, float radiusMetres, Item** out, int maxOut);

}
