#include "msvc_compat.h"

#define BOOST_ALL_NO_LIB
#define BOOST_SYSTEM_NO_DEPRECATED

#include "modules/cooking.h"

#include "config.h"
#include "game_read.h"
#include "items.h"
#include "jobs.h"
#include "log.h"
#include "offsets.h"
#include "squad.h"

#include <kenshi/gui/InventoryGUI.h>

// Examples-deps UseableStuff.h inherits InventoryLayout and names MyGUI::Widget
// without including either. InventoryGUI.h provides both, and StorageBuilding.h
// includes UseableStuff.h first, so this has to come before the building headers.
// The same headers forward-declare CraftingItem and then put it in a std::deque.
// The class body lives in the v0.5.0 tag. item is at 0x0 and progress01 at 0xC.
class Item;
class CraftingItem
{
public:
    Item* item;
    float endTime;
    float progress01;
};

#include <kenshi/Building/CraftingBuilding.h>
#include <kenshi/Building/ProductionBuilding.h>
#include <kenshi/Character.h>
#include <kenshi/Enums.h>
#include <kenshi/GameWorld.h>
#include <kenshi/Globals.h>
#include <kenshi/Inventory.h>
#include <kenshi/Item.h>
#include <kenshi/RootObject.h>
#include <kenshi/Town.h>
#include <kenshi/util/lektor.h>

#include <ogre/OgreVector3.h>

#include <string>

namespace
{

static const int kMaxBenches = 16;
static const int kMaxMoves = 16;
static const int kMaxWatch = 16;

struct Watch
{
    Character* who;
    Building* bench;
    unsigned int when;
};

Watch g_watch[kMaxWatch];
int g_watchCount = 0;

struct Bench
{
    Building* building;
    ProductionBuilding* production;
    CraftingBuilding* crafting;
    Inventory* inventory;
    bool full;
};

bool BuildingFinished(Building* building)
{
    if (!building)
    {
        return false;
    }
    Building::ConstructionState* state = building->getBuildState();
    if (!state)
    {
        return true;
    }
    return state->isComplete;
}

bool IsOutpostTown(TownBase* town)
{
    if (!town)
    {
        return false;
    }
    Town* asTown = town->isTown();
    if (asTown)
    {
        return asTown->isOutpost();
    }
    return town->isOutpost();
}

const char* LabelOf(const std::string& text, const char* fallback)
{
    if (text.empty())
    {
        return fallback;
    }
    return text.c_str();
}

int StackQuantity(Item* item)
{
    int quantity = ksm::ReadI32(item, ksm::kItemQuantity);
    if (quantity < 1)
    {
        quantity = 1;
    }
    return quantity;
}

bool StillCooking(CraftingBuilding* bench, Item* item)
{
    if (!bench || !item || !bench->hasCraftingQueued())
    {
        return false;
    }
    CraftingItem* craft = bench->getCraft(0);
    if (!craft || craft->item != item)
    {
        return false;
    }
    return craft->progress01 < 0.999f;
}

bool Already(Building** list, int count, Building* building)
{
    for (int i = 0; i < count; ++i)
    {
        if (list[i] == building)
        {
            return true;
        }
    }
    return false;
}

void ConsiderBench(Building* building, TownBase* town, Bench* benches, int* count, Building** seen)
{
    if (!building || !count || *count >= kMaxBenches || Already(seen, *count, building))
    {
        return;
    }
    if (!building->isThePlayer() || !BuildingFinished(building))
    {
        return;
    }
    TownBase* here = building->getCurrentTownLocation();
    if (town && here && here != town)
    {
        return;
    }
    if (building->getSpecialFunction() != BF_CRAFTING)
    {
        return;
    }
    ProductionBuilding* production = building->getProductionBuilding();
    if (!production || !building->getInventory())
    {
        return;
    }
    seen[*count] = building;
    benches[*count].building = building;
    benches[*count].production = production;
    benches[*count].crafting = static_cast<CraftingBuilding*>(production);
    benches[*count].inventory = building->getInventory();
    benches[*count].full = production->isProductionFull();
    *count += 1;
}

void CopyFunction(TownBase* town, Character* who, Bench* benches, int* count, Building** seen)
{
    lektor<Building*>* list = town->findAllBuildingsWithFunction(BF_CRAFTING, who);
    if (!list)
    {
        return;
    }
    ksm::LektorView<Building*> view = ksm::ViewLektor<Building*>(list);
    if (!view.data || view.count == 0 || view.count > 512)
    {
        return;
    }
    unsigned int seenCount = view.count;
    if (seenCount > 64)
    {
        seenCount = 64;
    }
    Building* local[64];
    for (unsigned int i = 0; i < seenCount; ++i)
    {
        local[i] = view.data[i];
    }
    for (unsigned int i = 0; i < seenCount; ++i)
    {
        ConsiderBench(local[i], town, benches, count, seen);
    }
}

lektor<RootObject*>* BuildingList()
{
    static lektor<RootObject*> list;
    return &list;
}

void CopySphere(TownBase* town, const Ogre::Vector3& position, float radius, Bench* benches, int* count, Building** seen)
{
    if (!ou || radius <= 0.0f)
    {
        return;
    }
    lektor<RootObject*>* list = BuildingList();
    list->count = 0;
    ou->getObjectsWithinSphere(*list, position, radius, BUILDING, 160, 0);
    ksm::LektorView<RootObject*> view = ksm::ViewLektor<RootObject*>(list);
    unsigned int seenCount = view.count;
    if (seenCount > 160)
    {
        seenCount = 160;
    }
    for (unsigned int i = 0; i < seenCount; ++i)
    {
        RootObject* obj = view.data ? view.data[i] : 0;
        if (!obj || obj->getDataType() != BUILDING)
        {
            continue;
        }
        ConsiderBench(static_cast<Building*>(obj), town, benches, count, seen);
    }
}

bool Skipped(Item** skipped, int skippedCount, Item* item)
{
    for (int i = 0; i < skippedCount; ++i)
    {
        if (skipped[i] == item)
        {
            return true;
        }
    }
    return false;
}

bool InSection(InventorySection* section, Item* item)
{
    if (!section || !item)
    {
        return false;
    }
    const Ogre::vector<InventorySection::SectionItem>::type& items = section->getItems();
    for (size_t n = 0; n < items.size(); ++n)
    {
        if (items[n].item == item)
        {
            return true;
        }
    }
    return false;
}

Item* NextOutput(const Bench& bench, Item** skipped, int skippedCount)
{
    CraftingBuilding* crafting = bench.crafting;
    InventorySection* section = bench.production ? bench.production->outSection : 0;
    if (section)
    {
        const Ogre::vector<InventorySection::SectionItem>::type& items = section->getItems();
        for (size_t n = 0; n < items.size(); ++n)
        {
            Item* item = items[n].item;
            if (!item || Skipped(skipped, skippedCount, item) || StillCooking(crafting, item) || !ksm::IsEdibleFood(item))
            {
                continue;
            }
            return item;
        }
    }
    if (crafting && crafting->outItem && !InSection(section, crafting->outItem)
        && !Skipped(skipped, skippedCount, crafting->outItem)
        && !StillCooking(crafting, crafting->outItem) && ksm::IsEdibleFood(crafting->outItem))
    {
        return crafting->outItem;
    }
    return 0;
}

bool OutputStillFull(const Bench& bench)
{
    CraftingBuilding* crafting = bench.crafting;
    InventorySection* section = bench.production ? bench.production->outSection : 0;
    if (section)
    {
        const Ogre::vector<InventorySection::SectionItem>::type& items = section->getItems();
        for (size_t n = 0; n < items.size(); ++n)
        {
            Item* item = items[n].item;
            if (item && !StillCooking(crafting, item) && ksm::IsEdibleFood(item))
            {
                return true;
            }
        }
        return false;
    }
    return crafting && crafting->outItem && !StillCooking(crafting, crafting->outItem) && ksm::IsEdibleFood(crafting->outItem);
}

int RecipientRole(const SquadMember& member, Character* who, Item* item, Building* bench, int food, int target)
{
    bool pack = member.animal && ksm::IsPackAnimal(who);
    bool canEat = ksm::IsCookedFood(item, who);
    if (!pack && canEat && food < target)
    {
        return 0;
    }
    if (pack)
    {
        return 1;
    }
    if (ksm::AssignedToBench(who, bench))
    {
        return 2;
    }
    return 3;
}

void AskToResume(Character* who, const char* benchName)
{
    if (!who || !who->isValid())
    {
        return;
    }
    std::string name = who->getName();
    const char* whoName = LabelOf(name, "someone");
    int before = ksm::CurrentTaskType(who);
    if (ksm::TaskIsWork(before))
    {
        ksm::Logf(ksm::LOG_DEBUG, "Cooking: %s is still working '%s'.", whoName, benchName);
        return;
    }
    who->reThinkCurrentAIAction();
    if (ksm::TaskIsWork(ksm::CurrentTaskType(who)))
    {
        ksm::Logf(ksm::LOG_DEBUG, "Cooking: %s resumed '%s'.", whoName, benchName);
        return;
    }
    ksm::NudgeIdleCook(who);
    if (ksm::TaskIsWork(ksm::CurrentTaskType(who)))
    {
        ksm::Logf(ksm::LOG_DEBUG, "Cooking: %s resumed '%s'.", whoName, benchName);
        return;
    }
    ksm::Logf(ksm::LOG_DEBUG, "Cooking: asked %s to resume '%s'.", whoName, benchName);
}

bool AlreadyWatching(Character* who, Building* bench)
{
    for (int i = 0; i < g_watchCount; ++i)
    {
        if (g_watch[i].who == who && g_watch[i].bench == bench)
        {
            return true;
        }
    }
    return false;
}

void RememberCooks(const SquadSnapshot& squad, const Bench& bench, unsigned int now)
{
    Character* active = 0;
    if (bench.crafting && !bench.crafting->whosCrafting.isNull())
    {
        active = bench.crafting->whosCrafting.getCharacter();
    }
    bool found = false;
    for (int i = 0; i < squad.memberCount; ++i)
    {
        Character* who = squad.members[i].character;
        if (!who || squad.members[i].dead || !who->isValid())
        {
            continue;
        }
        if (who != active && !ksm::AssignedToBench(who, bench.building))
        {
            continue;
        }
        found = true;
        if (AlreadyWatching(who, bench.building) || g_watchCount >= kMaxWatch)
        {
            continue;
        }
        g_watch[g_watchCount].who = who;
        g_watch[g_watchCount].bench = bench.building;
        g_watch[g_watchCount].when = now;
        g_watchCount += 1;
    }
    if (!found && bench.building)
    {
        std::string benchStore = bench.building->getName();
        ksm::Logf(ksm::LOG_DEBUG, "Cooking: no assigned cook in this squad for '%s'.", LabelOf(benchStore, "campfire"));
    }
}

void CheckCooks(unsigned int now)
{
    int keep = 0;
    for (int i = 0; i < g_watchCount; ++i)
    {
        Watch watch = g_watch[i];
        if (now - watch.when < 500)
        {
            g_watch[keep] = watch;
            keep += 1;
            continue;
        }
        Character* who = watch.who;
        Building* bench = watch.bench;
        if (!who || !who->isValid() || !bench || !bench->isValid())
        {
            continue;
        }
        std::string benchStore = bench->getName();
        const char* benchName = LabelOf(benchStore, "campfire");
        std::string name = who->getName();
        const char* whoName = LabelOf(name, "someone");
        if (ksm::TaskIsWork(ksm::CurrentTaskType(who)))
        {
            ksm::Logf(ksm::LOG_DEBUG, "Cooking: %s resumed '%s' on their own.", whoName, benchName);
            continue;
        }
        AskToResume(who, benchName);
    }
    g_watchCount = keep;
}

int EmptyBench(const Bench& bench, const SquadSnapshot& squad, TownBase* town, int target, int* food, int budget, unsigned int now)
{
    if (budget <= 0 || !bench.inventory)
    {
        return 0;
    }
    std::string benchStore;
    const char* benchName = "campfire";
    if (bench.building)
    {
        benchStore = bench.building->getName();
        benchName = LabelOf(benchStore, "campfire");
    }
    Item* skipped[kMaxMoves];
    int skippedCount = 0;
    int moved = 0;
    bool emptied = false;
    for (int step = 0; step < kMaxMoves && moved < budget; ++step)
    {
        Item* item = NextOutput(bench, skipped, skippedCount);
        if (!item)
        {
            break;
        }
        int foodNow[kMaxSquadMembers];
        int role[kMaxSquadMembers];
        int room[kMaxSquadMembers];
        for (int i = 0; i < squad.memberCount; ++i)
        {
            Character* who = squad.members[i].character;
            foodNow[i] = food[i];
            role[i] = 3;
            room[i] = 0;
            if (!who || squad.members[i].dead || !who->isValid())
            {
                continue;
            }
            TownBase* here = who->getCurrentTownLocation();
            if (here && here != town)
            {
                continue;
            }
            if (!ksm::HasRoomFor(who, item))
            {
                continue;
            }
            role[i] = RecipientRole(squad.members[i], who, item, bench.building, food[i], target);
            room[i] = 1;
        }
        // Every pass clears the output. People under the target are filled
        // first. Whatever is left, including a full slot, goes to a pack
        // animal, the assigned cook, or anyone with room.
        int pick = ksm::PickCookRecipient(foodNow, role, room, squad.memberCount, target, true);
        if (pick < 0)
        {
            break;
        }
        Character* who = squad.members[pick].character;
        int stack = StackQuantity(item);
        int howMany = stack;
        if (role[pick] == 0)
        {
            int need = target - food[pick];
            if (need < 1)
            {
                need = 1;
            }
            if (howMany > need)
            {
                howMany = need;
            }
        }
        std::string itemStore = item->getName();
        std::string whoStore = who->getName();
        if (!ksm::MoveItem(0, bench.inventory, item, who, howMany, ksm::XFER_COOK))
        {
            if (skippedCount < kMaxMoves)
            {
                skipped[skippedCount] = item;
                skippedCount += 1;
            }
            if (ksm::TransfersHalted(ksm::XFER_COOK))
            {
                break;
            }
            continue;
        }
        food[pick] += howMany;
        moved += 1;
        emptied = true;
        ksm::Logf(ksm::LOG_DEBUG, "Cooking: took %d '%s' from '%s' to %s",
            howMany, LabelOf(itemStore, "food"), benchName, LabelOf(whoStore, "someone"));
    }
    if (bench.full && emptied && !OutputStillFull(bench))
    {
        ksm::Logf(ksm::LOG_DEBUG, "Cooking: output full at '%s', emptied", benchName);
        RememberCooks(squad, bench, now);
    }
    else if (bench.full && !emptied && OutputStillFull(bench))
    {
        ksm::Logf(ksm::LOG_DEBUG, "Cooking: output full at '%s', no room in the squad.", benchName);
    }
    return moved;
}

}

CookingModule::CookingModule()
{
}

const char* CookingModule::id() const
{
    return "cooking";
}

void CookingModule::onConfigLoaded(const PluginConfig&)
{
}

void CookingModule::tick(const TickContext& ctx)
{
    if (!ctx.squad || !ctx.config || !ctx.config->cooking.enabled)
    {
        g_watchCount = 0;
        return;
    }
    CheckCooks(ctx.nowMs);
    if (ksm::TransfersHalted(ksm::XFER_COOK))
    {
        return;
    }
    const SquadSnapshot& squad = *ctx.squad;
    TownBase* town = 0;
    Character* anchor = 0;
    for (int i = 0; i < squad.memberCount; ++i)
    {
        Character* who = squad.members[i].character;
        if (!who || squad.members[i].dead || !who->isValid())
        {
            continue;
        }
        TownBase* here = who->getCurrentTownLocation();
        if (!here || !IsOutpostTown(here))
        {
            continue;
        }
        town = here;
        anchor = who;
        break;
    }
    if (!town || !anchor)
    {
        return;
    }

    Bench benches[kMaxBenches];
    Building* seen[kMaxBenches];
    int benchCount = 0;
    CopyFunction(town, anchor, benches, &benchCount, seen);
    float radius = town->getRadius();
    if (radius < 80.0f)
    {
        radius = 120.0f;
    }
    if (radius > 400.0f)
    {
        radius = 400.0f;
    }
    CopySphere(town, anchor->getPosition(), radius, benches, &benchCount, seen);
    if (benchCount <= 0)
    {
        return;
    }

    int food[kMaxSquadMembers];
    for (int i = 0; i < squad.memberCount; ++i)
    {
        Character* who = squad.members[i].character;
        food[i] = (who && !squad.members[i].dead) ? ksm::CountCookedFood(who) : 0;
    }

    ksm::ResetTransferLog(ksm::XFER_COOK);
    int target = ctx.config->cooking.targetFoodCount;
    int budget = kMaxMoves;
    for (int pass = 0; pass < 2 && budget > 0; ++pass)
    {
        for (int i = 0; i < benchCount && budget > 0; ++i)
        {
            if (benches[i].full != (pass == 0))
            {
                continue;
            }
            int moved = EmptyBench(benches[i], squad, town, target, food, budget, ctx.nowMs);
            budget -= moved;
            if (ksm::TransfersHalted(ksm::XFER_COOK))
            {
                budget = 0;
                break;
            }
        }
    }
    ksm::LogTransferTick(ksm::XFER_COOK);
}
