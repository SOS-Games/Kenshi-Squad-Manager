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

// Humans keep humanReserve even when they are already hungry, so a hungrier
// squadmate can be given the rest. A pack animal keeps nothing unless it
// eats and is already under the hunger line, in which case it keeps the
// target count.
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
    if (animal && eats && hunger < (float)threshold && target > keep)
    {
        keep = target;
    }
    return keep;
}

// Food left in pockets when unloading at an outpost. Each eater keeps the
// target count. A pack animal keeps the donor reserve.
inline int CarryFoodKeep(bool animal, bool eats, float hunger, int threshold, int humanReserve, int target)
{
    if (!eats)
    {
        return 0;
    }
    if (animal)
    {
        return DonorFoodReserve(true, eats, hunger, threshold, humanReserve, target);
    }
    if (target < 1)
    {
        return 1;
    }
    return target;
}

// cut and blunt are the resistance numbers Kenshi stores on the armour, the
// same figures the tooltip shows as percents. minimum <= 0 keeps every piece.
// A resistance below 0 counts as 0. The average has to reach minimum.
inline bool ArmorMeetsMinimum(float cut, float blunt, float minimum)
{
    if (minimum <= 0.0f)
    {
        return true;
    }
    if (cut < 0.0f)
    {
        cut = 0.0f;
    }
    if (blunt < 0.0f)
    {
        blunt = 0.0f;
    }
    float average = (cut + blunt) * 0.5f;
    return average + 0.001f >= minimum;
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

// What the two inventory counts say after one remove and one add.
// Counts are units of one item type, not stack objects.
// CREATED when the destination gained more than the source lost. That extra
// is this transfer copying, not outside hauling. UNCHANGED means the
// destination did not gain units, so a stack still in hand may be put back once.
enum TransferBalance
{
    TRANSFER_KEPT = 0,
    TRANSFER_UNCHANGED = 1,
    TRANSFER_CREATED = 2
};

inline TransferBalance JudgeTransfer(int sourceBefore, int destBefore, int sourceAfter, int destAfter, int moved)
{
    int sourceDrop = sourceBefore - sourceAfter;
    int destGain = destAfter - destBefore;
    if (destGain > sourceDrop)
    {
        return TRANSFER_CREATED;
    }
    if (moved < 1)
    {
        return TRANSFER_UNCHANGED;
    }
    if (destGain > 0)
    {
        return TRANSFER_KEPT;
    }
    return TRANSFER_UNCHANGED;
}

// InventorySection::addItem and Inventory::tryAddItem take a quantity that
// means "this object is one unit; also add (argument - 1)". The stack we
// move already stores its size on the object, so passing that size stores
// objectQuantity + argument - 1. A stack of N becomes 2N-1 (25 -> 49, 5 -> 9,
// 4 -> 7, 7 -> 13).
inline int AddedByQuantityCall(int objectQuantity, int argument)
{
    if (objectQuantity < 1)
    {
        objectQuantity = 1;
    }
    if (argument < 1)
    {
        argument = 1;
    }
    return objectQuantity + argument - 1;
}

// Write 1 onto the object, then pass the real stack size. The game then
// stores 1 + (stack - 1).
inline int StoredUnitsAfterAdd(int stack)
{
    int count = stack < 1 ? 1 : stack;
    return AddedByQuantityCall(1, count);
}

inline int ExcessUnits(int sourceDrop, int destGain)
{
    int extra = destGain - sourceDrop;
    if (extra < 0)
    {
        return 0;
    }
    return extra;
}

// One inventory is measured two ways: the sum of stack quantities sitting in
// its sections, and the game's countItems. Once the section walk has seen
// this item on either side of the move, that walk is the count for both
// sides. countItems can jump when a stack lands in a limited slot (a meat
// pot) even though the sections did not gain those units. Falling back to
// countItems only when the walk saw nothing keeps a container the walk
// cannot see from looking empty.
inline void CountSide(int beforeWalk, int afterWalk, int beforeGame, int afterGame, int* before, int* after)
{
    if (beforeWalk > 0 || afterWalk > 0)
    {
        *before = beforeWalk;
        *after = afterWalk;
    }
    else
    {
        *before = beforeGame < 0 ? 0 : beforeGame;
        *after = afterGame < 0 ? 0 : afterGame;
    }
}

inline TransferBalance JudgeSettled(
    int sourceBeforeWalk, int sourceAfterWalk, int sourceBeforeGame, int sourceAfterGame,
    int destBeforeWalk, int destAfterWalk, int destBeforeGame, int destAfterGame,
    int moved)
{
    int sourceBefore = 0;
    int sourceAfter = 0;
    int destBefore = 0;
    int destAfter = 0;
    CountSide(sourceBeforeWalk, sourceAfterWalk, sourceBeforeGame, sourceAfterGame, &sourceBefore, &sourceAfter);
    CountSide(destBeforeWalk, destAfterWalk, destBeforeGame, destAfterGame, &destBefore, &destAfter);
    return JudgeTransfer(sourceBefore, destBefore, sourceAfter, destAfter, moved);
}

// SPECIALIZED when a matching box can take the item.
// NONE when a matching box exists but has no free space: general storage is
// not a substitute for a full meat barrel. GENERAL only when nothing
// specialized accepts the item type and the fallback is allowed.
enum StorageChoice
{
    STORAGE_NONE = 0,
    STORAGE_SPECIALIZED = 1,
    STORAGE_GENERAL = 2
};

inline StorageChoice ChooseStorage(bool specializedAccepts, bool specializedHasRoom, bool generalHasRoom, bool allowGeneral)
{
    if (specializedAccepts)
    {
        if (specializedHasRoom)
        {
            return STORAGE_SPECIALIZED;
        }
        return STORAGE_NONE;
    }
    if (allowGeneral && generalHasRoom)
    {
        return STORAGE_GENERAL;
    }
    return STORAGE_NONE;
}

}
