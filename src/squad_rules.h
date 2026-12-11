#pragma once

// Decisions that do not touch Kenshi objects. The game code calls these,
// and the unit test includes this header on its own.

namespace ksm
{

// Hunger is a 0..300 fullness bar (300 is full). A missing medical panel is
// reported as 300 so it is not treated as starving.
inline bool NeedsCookedFood(float hunger, int foodCount, int threshold, int target)
{
    if (foodCount < 0)
    {
        foodCount = 0;
    }
    if (target < 0)
    {
        target = 0;
    }
    return hunger < (float)threshold && foodCount < target;
}

// Humans start at humanReserve. Anyone who eats and is already under the
// hunger line keeps at least the target count. Pack animals start at 0.
inline int DonorFoodReserve(bool animal, bool eats, float hunger, int threshold, int humanReserve, int target)
{
    int keep = 0;
    if (!animal)
    {
        keep = humanReserve;
    }
    if (keep < 0)
    {
        keep = 0;
    }
    if (eats && hunger < (float)threshold && target > keep)
    {
        keep = target;
    }
    return keep;
}

// edibleByBoth is the overlap (the donor can eat it and so can the hungry
// member). Those pieces are reserved first. Food only the hungry member can
// eat is all spare.
inline int SpareFoodStacks(int edibleByHungry, int edibleByBoth, int keep)
{
    if (edibleByHungry < 0)
    {
        edibleByHungry = 0;
    }
    if (edibleByBoth < 0)
    {
        edibleByBoth = 0;
    }
    if (keep < 0)
    {
        keep = 0;
    }
    int locked = keep < edibleByBoth ? keep : edibleByBoth;
    int spare = edibleByHungry - locked;
    if (spare < 0)
    {
        spare = 0;
    }
    return spare;
}

// 0 leaves the character as they are (empty hands, a different weapon type,
// or a level that is not strictly higher). 1 replaces the primary slot.
// 2 replaces the secondary. When both slots are worse, the lower level is
// the one that gets replaced.
inline int WeaponSlotToReplace(
    int candidateLevel,
    int candidateCategory,
    int primaryLevel,
    int primaryCategory,
    int secondaryLevel,
    int secondaryCategory)
{
    if (candidateLevel < 0 || candidateCategory < 0)
    {
        return 0;
    }
    bool primary = primaryLevel >= 0 && primaryCategory == candidateCategory && candidateLevel > primaryLevel;
    bool secondary = secondaryLevel >= 0 && secondaryCategory == candidateCategory && candidateLevel > secondaryLevel;
    if (primary && secondary)
    {
        if (secondaryLevel < primaryLevel)
        {
            return 2;
        }
        return 1;
    }
    if (primary)
    {
        return 1;
    }
    if (secondary)
    {
        return 2;
    }
    return 0;
}

// worn < 0 means the slot is empty. A score of 0 does not fill it.
inline bool ArmorIsUpgrade(float worn, float candidate)
{
    if (candidate <= 0.0f)
    {
        return false;
    }
    float baseline = worn < 0.0f ? 0.0f : worn;
    return candidate > baseline;
}

// A transfer that was supposed to equip only stays if the piece is worn.
inline bool KeepGearAfterTransfer(bool wantedEquip, bool equipped)
{
    if (!wantedEquip)
    {
        return true;
    }
    return equipped;
}

}
