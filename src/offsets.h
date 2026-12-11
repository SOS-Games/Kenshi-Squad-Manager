#pragma once

#include <stddef.h>

// Byte offsets copied from KenshiLib v0.5.0 header comments.
// These are locations inside the live game object, not offsets produced by
// compiling those headers with this plugin's toolset.

namespace ksm
{

// Include/kenshi/combat/CombatClass.h
static const size_t kCombatAttackers = 0x1F8; // lektor<hand> attackersH
static const size_t kCombatThreats = 0x220;   // lektor<Character*> threats

// Include/kenshi/MedicalSystem.h
static const size_t kMedicalHunger = 0x60; // float hunger. The in-game bar is 0..300, 300 full.
static const size_t kMedicalBlood = 0x70; // float blood

// Include/kenshi/Inventory.h InventorySection
static const size_t kSectionWidth = 0x30;
static const size_t kSectionHeight = 0x34;
static const size_t kSectionEquip = 0xB4;   // bool isAnEquippedItemSection
static const size_t kSectionEnabled = 0xD0; // bool enabled

// Include/kenshi/Gear.h
static const size_t kGearLevel0100 = 0x224; // int level_0_100. The grade bands read this, not the float at 0x220.

// Include/kenshi/Gear.h Armour
static const size_t kArmourCut = 0x228;   // float cutResistance
static const size_t kArmourBlunt = 0x22C; // float bluntResistance
static const size_t kArmourPierce = 0x230; // float pierceResistance. Harpoon uses this.

// Include/kenshi/Item.h InventoryItemBase
static const size_t kItemSlot = 0x110;     // AttachSlot slotType
static const size_t kItemFullCharges = 0x114; // float originalFullChargeAmount. 0 means this item does not use charges.
static const size_t kItemCharges = 0x118;  // float chargesLeft
static const size_t kItemFunction = 0x124; // ItemFunction
static const size_t kItemEquipped = 0x129; // bool isEquipped
static const size_t kItemQuantity = 0x12C; // int quantity
static const size_t kItemInInventory = 0xD8; // bool isInInventory

// Include/kenshi/Item.h ContainerItem. Item::getInventory is a null stub;
// the container's own inventory pointer lives here (Item 0x1E8 + RaceLimiter
// 0x48, then the fields through the races set, landing at 0x290).
static const size_t kContainerInventory = 0x290;

// Include/kenshi/RaceData.h
static const size_t kRaceHungerRate = 0x70; // float hungerRate
static const size_t kRaceRobot = 0x7C;      // bool robot
static const size_t kRaceNoHats = 0x7E;     // bool noHats
static const size_t kRaceNoShirts = 0x7F;   // bool noShirts
static const size_t kRaceNoShoes = 0x80;    // bool noShoes

// Include/kenshi/Character.h
static const size_t kCharacterCarrying = 0x348; // bool isCarryingSomething

// Include/kenshi/Tasker.h — hand subject sits at 0x10, immediately after the vptr and priority.
static const size_t kTaskerSubject = 0x10;

}
