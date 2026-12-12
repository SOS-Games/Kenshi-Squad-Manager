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

// Kenshi TaskType values from KenshiLib Enums.h. A character with any
// assigned job is left loaded. These are the haul, craft, and machine
// tasks that also count when they are only the current order.
static const int TASK_BUILD = 2;
static const int TASK_PICKUP = 3;
static const int TASK_JOB_REPAIR_ROBOT = 57;
static const int TASK_JOB_MEDIC = 58;
static const int TASK_ADD_MATERIALS = 71;
static const int TASK_OPERATE_MACHINERY = 87;
static const int TASK_DELIVER_RESOURCES = 88;
static const int TASK_KEEP_RUNNING = 89;
static const int TASK_UNJAM_ALL = 90;
static const int TASK_UNJAM = 91;
static const int TASK_COLLECT_OUTPUT = 92;
static const int TASK_FILL_MACHINE = 93;
static const int TASK_WANT_FILL = 94;
static const int TASK_REPAIR = 95;
static const int TASK_DISMANTLE = 96;
static const int TASK_TRAINING_DUMMY = 97;
static const int TASK_EMPTY_OUTPUTS = 113;
static const int TASK_DROP_RESOURCES = 114;
static const int TASK_FIND_MATERIALS = 115;
static const int TASK_OPERATE_STORAGE = 124;
static const int TASK_JOB_BUILDER = 125;
static const int TASK_TURRET = 149;
static const int TASK_PROSPECTING = 150;
static const int TASK_EMPTYING_MACHINE = 151;
static const int TASK_OPERATE_AUTOMATIC = 152;
static const int TASK_PUT_LOOT_AWAY = 184;
static const int TASK_AUTO_MINE = 189;
static const int TASK_AUTO_MINE_PRETEND = 190;
static const int TASK_PRETEND_OPERATE = 221;
static const int TASK_TURRET_BUILDING = 222;
static const int TASK_TURRET_JOB = 234;
static const int TASK_LOOT_RESOURCES = 241;
static const int TASK_COLLECT_BUILD_MATS = 247;
static const int TASK_SPLINT_JOB = 250;

inline bool TaskIsWork(int task)
{
    switch (task)
    {
    case TASK_BUILD:
    case TASK_PICKUP:
    case TASK_JOB_REPAIR_ROBOT:
    case TASK_JOB_MEDIC:
    case TASK_ADD_MATERIALS:
    case TASK_OPERATE_MACHINERY:
    case TASK_DELIVER_RESOURCES:
    case TASK_KEEP_RUNNING:
    case TASK_UNJAM_ALL:
    case TASK_UNJAM:
    case TASK_COLLECT_OUTPUT:
    case TASK_FILL_MACHINE:
    case TASK_WANT_FILL:
    case TASK_REPAIR:
    case TASK_DISMANTLE:
    case TASK_TRAINING_DUMMY:
    case TASK_EMPTY_OUTPUTS:
    case TASK_DROP_RESOURCES:
    case TASK_FIND_MATERIALS:
    case TASK_OPERATE_STORAGE:
    case TASK_JOB_BUILDER:
    case TASK_TURRET:
    case TASK_PROSPECTING:
    case TASK_EMPTYING_MACHINE:
    case TASK_OPERATE_AUTOMATIC:
    case TASK_PUT_LOOT_AWAY:
    case TASK_AUTO_MINE:
    case TASK_AUTO_MINE_PRETEND:
    case TASK_PRETEND_OPERATE:
    case TASK_TURRET_BUILDING:
    case TASK_TURRET_JOB:
    case TASK_LOOT_RESOURCES:
    case TASK_COLLECT_BUILD_MATS:
    case TASK_SPLINT_JOB:
        return true;
    default:
        return false;
    }
}

// permajobCount > 0 is an assigned job, including cooking. A haul or craft
// order blocks unloading even when nothing is pinned to the jobs list.
inline bool BlocksUnload(int permajobCount, int currentTask)
{
    if (permajobCount > 0)
    {
        return true;
    }
    return TaskIsWork(currentTask);
}

// Cooked food stays in pockets. Raw ingredients and unequipped gear leave
// only when this character has no job and that category is enabled.
inline bool ShouldUnloadItem(bool hasJob, bool edible, bool rawOrIngredient, bool gear, bool unloadFood, bool unloadGear)
{
    if (hasJob || edible)
    {
        return false;
    }
    if (rawOrIngredient)
    {
        return unloadFood;
    }
    if (gear)
    {
        return unloadGear;
    }
    return false;
}

// Feeding may share cooked food from someone who is working. It may not
// take the raw meat or ingredients that job is carrying.
inline bool FeedingMayTake(bool donorHasJob, bool rawOrIngredient)
{
    if (donorHasJob && rawOrIngredient)
    {
        return false;
    }
    return true;
}

// 0 eater under the target, 1 pack animal, 2 the cook assigned to this
// fire, 3 anyone else with room. Eaters under the target come first.
// A full output continues into the later roles so the slot is cleared.
inline int PickCookRecipient(const int* food, const int* role, const int* room, int count, int target, bool emptyFullOutput)
{
    if (!food || !role || !room || count <= 0)
    {
        return -1;
    }
    if (target < 1)
    {
        target = 1;
    }
    int best = -1;
    int bestFood = 0;
    for (int i = 0; i < count; ++i)
    {
        if (!room[i] || role[i] != 0 || food[i] >= target)
        {
            continue;
        }
        if (best < 0 || food[i] < bestFood)
        {
            best = i;
            bestFood = food[i];
        }
    }
    if (best >= 0 || !emptyFullOutput)
    {
        return best;
    }
    for (int pass = 1; pass <= 3; ++pass)
    {
        for (int i = 0; i < count; ++i)
        {
            if (room[i] && role[i] == pass)
            {
                return i;
            }
        }
    }
    return -1;
}

}
