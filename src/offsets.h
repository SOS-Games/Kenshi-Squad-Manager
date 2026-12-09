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
static const size_t kMedicalBlood = 0x70; // float blood

// Include/kenshi/Inventory.h InventorySection
static const size_t kSectionWidth = 0x30;
static const size_t kSectionHeight = 0x34;

// Include/kenshi/Item.h InventoryItemBase
static const size_t kItemCharges = 0x118;  // float chargesLeft
static const size_t kItemFunction = 0x124; // ItemFunction
static const size_t kItemEquipped = 0x129; // bool isEquipped
static const size_t kItemQuantity = 0x12C; // int quantity

// Include/kenshi/RaceData.h
static const size_t kRaceRobot = 0x7C; // bool robot

// Include/kenshi/Character.h
static const size_t kCharacterCarrying = 0x348; // bool isCarryingSomething

// Include/kenshi/Tasker.h — hand subject sits at 0x10, immediately after the vptr and priority.
static const size_t kTaskerSubject = 0x10;

}
