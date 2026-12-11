#include "msvc_compat.h"

// Building.h pulls in boost/thread for a member type. The thread header
// asks the linker for libboost_thread, and boost/system then references
// system_category() from three deprecated namespace-scope constants.
// This plugin only has the Boost headers and never calls those functions.
#define BOOST_ALL_NO_LIB
#define BOOST_SYSTEM_NO_DEPRECATED

#include "modules/unload.h"

#include "config.h"
#include "game_read.h"
#include "items.h"
#include "log.h"
#include "offsets.h"
#include "squad.h"
#include "squad_rules.h"

#include <kenshi/Building/Building.h>
#include <kenshi/Character.h>
#include <kenshi/Enums.h>
#include <kenshi/GameWorld.h>
#include <kenshi/Globals.h>
#include <kenshi/Inventory.h>
#include <kenshi/Item.h>
#include <kenshi/MedicalSystem.h>
#include <kenshi/RaceData.h>
#include <kenshi/RootObject.h>
#include <kenshi/Town.h>
#include <kenshi/util/lektor.h>

#include <ogre/OgreVector3.h>

#include <string>

namespace
{

static const int kMaxMoves = 4;
static const int kMaxAttempts = 16;
static const int kMaxCargo = 64;
static const int kMaxBins = 24;
static const int kCheckMs = 2000;

enum CargoKind
{
    CARGO_SKIP = 0,
    CARGO_FOOD,
    CARGO_INGREDIENT,
    CARGO_GEAR
};

struct Cargo
{
    Item* item;
    Inventory* holder;
};

struct CargoScan
{
    Cargo cargo[kMaxCargo];
    int count;
};

struct Bin
{
    Inventory* inv;
    Building* building;
    bool resource;
};

struct TypeNote
{
    GameData* data;
    int count;
};

float HungerOf(Character* who)
{
    if (!who)
    {
        return 300.0f;
    }
    MedicalSystem* medical = who->getMedical();
    if (!medical)
    {
        return 300.0f;
    }
    float hunger = ksm::ReadFloat(medical, ksm::kMedicalHunger);
    if (hunger < 0.0f)
    {
        return 0.0f;
    }
    if (hunger > 300.0f)
    {
        return 300.0f;
    }
    return hunger;
}

bool EatsFood(Character* who, bool skeleton)
{
    if (!who || skeleton || !who->isValid())
    {
        return false;
    }
    RaceData* race = who->getRace();
    if (!race || ksm::ReadU8(race, ksm::kRaceRobot) != 0 || ksm::ReadFloat(race, ksm::kRaceHungerRate) <= 0.0f)
    {
        return false;
    }
    return true;
}

bool IsOutpostTown(TownBase* town)
{
    if (!town)
    {
        return false;
    }
    // Town::isOutpost is the override. A house in an NPC town is not an outpost,
    // even when the player owns that house. Storage is filtered separately with
    // Building::isThePlayer(), so another faction's outpost is not filled.
    Town* asTown = town->isTown();
    if (asTown)
    {
        return asTown->isOutpost();
    }
    return town->isOutpost();
}

void CargoVisit(Item* item, Inventory* holder, void* user)
{
    CargoScan* scan = static_cast<CargoScan*>(user);
    if (!scan || !item || !holder || scan->count >= kMaxCargo)
    {
        return;
    }
    scan->cargo[scan->count].item = item;
    scan->cargo[scan->count].holder = holder;
    scan->count += 1;
}

bool SectionIsLimited(InventorySection* section)
{
    if (!section)
    {
        return false;
    }
    if (section->getLimitedSlot() != ATTACH_NONE)
    {
        return true;
    }
    const lektor<GameData*>& very = section->getVeryLimitedSlot();
    ksm::LektorView<GameData*> view = ksm::ViewLektor<GameData*>(&very);
    return view.count > 0;
}

bool AcceptsSpecialized(Inventory* inv, Item* item)
{
    if (!inv || !item)
    {
        return false;
    }
    lektor<InventorySection*>& sections = inv->getAllSections();
    ksm::LektorView<InventorySection*> view = ksm::ViewLektor<InventorySection*>(&sections);
    for (unsigned int i = 0; i < view.count; ++i)
    {
        InventorySection* section = view.data[i];
        if (!section || !section->getEnabled())
        {
            continue;
        }
        if (!SectionIsLimited(section))
        {
            continue;
        }
        if (section->isLimitedSlotCompatible(item))
        {
            return true;
        }
    }
    return false;
}

const char* FunctionLabel(BuildingFunction function)
{
    if (function == BF_RESOURCE_STORAGE)
    {
        return "resource";
    }
    if (function == BF_GENERAL_STORAGE)
    {
        return "general";
    }
    return "other";
}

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

const char* BuildingLabel(Building* building, std::string* storage)
{
    if (!building)
    {
        return "unknown";
    }
    *storage = building->getName();
    if (storage->empty())
    {
        return "unnamed";
    }
    return storage->c_str();
}

void AddBin(Bin* bins, int* count, Inventory* inv, Building* building, bool resource)
{
    if (!bins || !count || !inv || *count >= kMaxBins)
    {
        return;
    }
    for (int i = 0; i < *count; ++i)
    {
        if (bins[i].inv == inv)
        {
            return;
        }
    }
    bins[*count].inv = inv;
    bins[*count].building = building;
    bins[*count].resource = resource;
    *count += 1;
}

void ConsiderBuilding(Building* building, TownBase* town, Bin* bins, int* count)
{
    if (!building)
    {
        return;
    }
    std::string name;
    const char* label = BuildingLabel(building, &name);
    BuildingFunction function = building->getSpecialFunction();
    int player = building->isThePlayer() ? 1 : 0;
    TownBase* here = building->getCurrentTownLocation();
    int sameTown = (!town || !here || here == town) ? 1 : 0;
    int built = BuildingFinished(building) ? 1 : 0;
    bool resource = function == BF_RESOURCE_STORAGE;
    bool general = function == BF_GENERAL_STORAGE;
    const char* why = "kept";
    bool keep = true;
    if (!player)
    {
        why = "not player-owned";
        keep = false;
    }
    else if (!sameTown)
    {
        why = "different town";
        keep = false;
    }
    else if (!built)
    {
        why = "unfinished";
        keep = false;
    }
    else if (!resource && !general)
    {
        why = "not storage";
        keep = false;
    }
    else if (!building->getInventory())
    {
        why = "no inventory";
        keep = false;
    }
    else if (*count >= kMaxBins)
    {
        why = "storage list is full";
        keep = false;
    }
    if (keep)
    {
        AddBin(bins, count, building->getInventory(), building, resource);
    }
    ksm::Logf(ksm::LOG_DEBUG, "Unload: building '%s' function=%s (%d) player=%d sameTown=%d built=%d kept=%d (%s).",
        label, FunctionLabel(function), (int)function, player, sameTown, built, keep ? 1 : 0, why);
}

void CopyTownBuildings(TownBase* town, Character* who, BuildingFunction function, Bin* bins, int* count)
{
    lektor<Building*>* list = town->findAllBuildingsWithFunction(function, who);
    if (!list)
    {
        return;
    }
    ksm::LektorView<Building*> view = ksm::ViewLektor<Building*>(list);
    if (!view.data || view.count == 0 || view.count > 512)
    {
        return;
    }
    Building* local[64];
    int localCount = 0;
    unsigned int seen = view.count;
    if (seen > 64)
    {
        seen = 64;
    }
    for (unsigned int i = 0; i < seen; ++i)
    {
        local[localCount] = view.data[i];
        localCount += 1;
    }
    for (int i = 0; i < localCount; ++i)
    {
        ConsiderBuilding(local[i], town, bins, count);
    }
}

lektor<RootObject*>* BuildingList()
{
    // Process lifetime, same reason as the loot sphere list: the game fills
    // this buffer and the header lektor does not free it.
    static lektor<RootObject*> list;
    return &list;
}

void CollectSphere(TownBase* town, const Ogre::Vector3& position, float radius, Bin* bins, int* count)
{
    if (!ou || radius <= 0.0f)
    {
        return;
    }
    lektor<RootObject*>* list = BuildingList();
    if (!list)
    {
        return;
    }
    list->count = 0;
    ou->getObjectsWithinSphere(*list, position, radius, BUILDING, 160, 0);
    ksm::LektorView<RootObject*> view = ksm::ViewLektor<RootObject*>(list);
    unsigned int seen = view.count;
    if (seen > 160)
    {
        seen = 160;
    }
    for (unsigned int i = 0; i < seen; ++i)
    {
        RootObject* obj = view.data[i];
        if (!obj || obj->getDataType() != BUILDING)
        {
            continue;
        }
        ConsiderBuilding(static_cast<Building*>(obj), town, bins, count);
    }
}

void CollectStorage(TownBase* town, Character* who, Bin* bins, int* count)
{
    CopyTownBuildings(town, who, BF_RESOURCE_STORAGE, bins, count);
    CopyTownBuildings(town, who, BF_GENERAL_STORAGE, bins, count);
    if (*count > 0)
    {
        return;
    }
    float radius = town->getRadius();
    if (radius < 80.0f)
    {
        radius = 120.0f;
    }
    if (radius > 400.0f)
    {
        radius = 400.0f;
    }
    CollectSphere(town, who->getPosition(), radius, bins, count);
}

bool HasRoom(Inventory* inv, Item* item)
{
    GameData* data = item ? item->getGameData() : 0;
    return inv && data && inv->hasRoomForItem(data);
}

void SectionFacts(Inventory* inv, Item* item, bool* compatible, bool* freeSpace)
{
    if (compatible)
    {
        *compatible = false;
    }
    if (freeSpace)
    {
        *freeSpace = false;
    }
    if (!inv || !item)
    {
        return;
    }
    GameData* data = item->getGameData();
    lektor<InventorySection*>& sections = inv->getAllSections();
    ksm::LektorView<InventorySection*> view = ksm::ViewLektor<InventorySection*>(&sections);
    unsigned int seen = view.count;
    if (seen > 32)
    {
        seen = 32;
    }
    for (unsigned int i = 0; i < seen; ++i)
    {
        InventorySection* section = view.data ? view.data[i] : 0;
        if (!section || !section->getEnabled() || !SectionIsLimited(section))
        {
            continue;
        }
        if (!section->isLimitedSlotCompatible(item))
        {
            continue;
        }
        if (compatible)
        {
            *compatible = true;
        }
        bool room = !section->getItemsLimitReached();
        if (room && data)
        {
            room = section->hasRoomForItem(data, 1);
        }
        if (room && freeSpace)
        {
            *freeSpace = true;
        }
    }
}

struct DestPick
{
    Inventory* inv;
    Building* building;
    const char* how;
    int binIndex;
};

int g_binCursor = 0;

void LogBoxes(Bin* bins, int count, Item* item, const char* itemLabel)
{
    GameData* data = item ? item->getGameData() : 0;
    for (int i = 0; i < count; ++i)
    {
        bool compatible = false;
        bool freeSpace = false;
        if (bins[i].resource)
        {
            SectionFacts(bins[i].inv, item, &compatible, &freeSpace);
        }
        else
        {
            freeSpace = HasRoom(bins[i].inv, item);
        }
        int held = 0;
        if (bins[i].inv && data)
        {
            held = bins[i].inv->countItems(data);
            if (held < 0)
            {
                held = 0;
            }
        }
        std::string name;
        const char* label = BuildingLabel(bins[i].building, &name);
        ksm::Logf(ksm::LOG_DEBUG, "Unload: box '%s' for '%s' kind=%s accepts=%d room=%d holds=%d.",
            label,
            itemLabel ? itemLabel : "item",
            bins[i].resource ? "resource" : "general",
            compatible ? 1 : 0,
            freeSpace ? 1 : 0,
            held);
    }
}

DestPick PickDestination(Bin* bins, int count, Item* item, bool allowGeneral, int start)
{
    DestPick pick;
    pick.inv = 0;
    pick.building = 0;
    pick.how = "no storage";
    pick.binIndex = -1;
    Inventory* specialized = 0;
    Building* specializedBuilding = 0;
    int specializedIndex = -1;
    Inventory* general = 0;
    Building* generalBuilding = 0;
    int generalIndex = -1;
    bool anyCompatible = false;
    if (count < 1)
    {
        return pick;
    }
    if (start < 0)
    {
        start = 0;
    }
    for (int n = 0; n < count; ++n)
    {
        int i = start + n;
        while (i >= count)
        {
            i -= count;
        }
        if (bins[i].resource)
        {
            bool compatible = false;
            bool freeSpace = false;
            SectionFacts(bins[i].inv, item, &compatible, &freeSpace);
            if (!compatible)
            {
                continue;
            }
            anyCompatible = true;
            if (freeSpace && !specialized)
            {
                specialized = bins[i].inv;
                specializedBuilding = bins[i].building;
                specializedIndex = i;
            }
        }
        else if (allowGeneral && HasRoom(bins[i].inv, item) && !general)
        {
            general = bins[i].inv;
            generalBuilding = bins[i].building;
            generalIndex = i;
        }
    }
    ksm::StorageChoice choice = ksm::ChooseStorage(anyCompatible, specialized != 0, general != 0, allowGeneral);
    if (choice == ksm::STORAGE_SPECIALIZED)
    {
        pick.inv = specialized;
        pick.building = specializedBuilding;
        pick.binIndex = specializedIndex;
        pick.how = "specialized";
        return pick;
    }
    if (choice == ksm::STORAGE_GENERAL)
    {
        pick.inv = general;
        pick.building = generalBuilding;
        pick.binIndex = generalIndex;
        pick.how = "general";
        return pick;
    }
    if (anyCompatible)
    {
        pick.how = "a matching box exists but has no free space";
    }
    else if (!allowGeneral)
    {
        pick.how = "no matching box, and general storage fallback is off";
    }
    else
    {
        pick.how = "no matching box, and general storage has no room";
    }
    return pick;
}

bool NotedType(TypeNote* notes, GameData* data)
{
    if (!notes || !data)
    {
        return false;
    }
    for (int i = 0; i < notes->count; ++i)
    {
        if (notes[i].data == data)
        {
            return true;
        }
    }
    if (notes->count < 16)
    {
        notes[notes->count].data = data;
        notes->count += 1;
    }
    return false;
}

bool Deposit(Character* from, Inventory* holder, Item* item, Inventory* dest, int howMany)
{
    if (!from || !holder || !item || !dest || !from->isValid() || howMany < 1)
    {
        return false;
    }
    if (ksm::TransfersHalted(ksm::XFER_UNLOAD))
    {
        return false;
    }
    return ksm::MoveIntoInventory(from, holder, item, dest, howMany, ksm::XFER_UNLOAD);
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

int UnloadMember(Character* who, bool animal, bool skeleton, const UnloadSettings& settings, const FeedingSettings& feeding, Bin* bins, int binCount, int budget, int cursor, TypeNote* notes)
{
    if (!who || !who->isValid() || budget <= 0)
    {
        return 0;
    }
    CargoScan scan;
    scan.count = 0;
    ksm::VisitCharacterItems(who, &CargoVisit, &scan);
    if (scan.count <= 0)
    {
        return 0;
    }

    bool eats = EatsFood(who, skeleton);
    bool pack = animal && ksm::IsPackAnimal(who);
    int keepFood = ksm::CarryFoodKeep(pack, eats, HungerOf(who), feeding.hungerThreshold, feeding.humanDonorReserve, feeding.targetFoodCount);
    int keptFood = 0;
    int moved = 0;
    int attempts = 0;
    int offset = cursor % scan.count;
    if (offset < 0)
    {
        offset = 0;
    }

    for (int n = 0; n < scan.count && moved < budget && attempts < kMaxAttempts; ++n)
    {
        Cargo* cargo = &scan.cargo[(offset + n) % scan.count];
        Item* item = cargo->item;
        if (!item || !cargo->holder)
        {
            continue;
        }
        if (ksm::ItemIsWorn(who, item))
        {
            continue;
        }
        int function = ksm::ReadI32(item, ksm::kItemFunction);
        if (function == (int)ITEM_FIRSTAID || function == (int)ITEM_MEDRIGGING || function == (int)ITEM_ROBOTREPAIR)
        {
            continue;
        }
        if (function == (int)ITEM_CONTAINER || function == (int)ITEM_MONEY || function == (int)ITEM_BOOK
            || function == (int)ITEM_BLUEPRINT || function == (int)ITEM_SEVERED_LIMB || function == (int)ITEM_NARCOTIC)
        {
            continue;
        }

        CargoKind kind = CARGO_SKIP;
        bool gear = ksm::IsWeaponItem(item) || ksm::IsArmorItem(item) || function == (int)ITEM_AMMO
            || function == (int)ITEM_WEAPON || function == (int)ITEM_CLOTHING;
        bool food = function == (int)ITEM_FOOD || function == (int)ITEM_FOOD_RESTRICTED;
        if (gear)
        {
            kind = settings.gear ? CARGO_GEAR : CARGO_SKIP;
        }
        else if (food)
        {
            kind = settings.food ? CARGO_FOOD : CARGO_SKIP;
        }
        else if (settings.food && (function == (int)ITEM_TOOL || function == (int)ITEM_NO_FUNCTION || function == (int)ITEM_ANYTHING))
        {
            kind = CARGO_INGREDIENT;
        }
        if (kind == CARGO_SKIP)
        {
            continue;
        }

        int quantity = StackQuantity(item);
        int howMany = quantity;
        int reserveOnThis = 0;
        if (kind == CARGO_FOOD && ksm::IsCookedFood(item, who))
        {
            int room = keepFood - keptFood;
            if (room < 0)
            {
                room = 0;
            }
            if (quantity <= room)
            {
                keptFood += quantity;
                continue;
            }
            reserveOnThis = room;
            howMany = quantity - room;
        }

        bool allowGeneral = kind == CARGO_GEAR ? settings.allowGeneralGear : settings.allowGeneralFood;
        std::string itemName;
        const char* itemLabel = "item";
        if (item)
        {
            itemName = item->getName();
            if (!itemName.empty())
            {
                itemLabel = itemName.c_str();
            }
        }
        GameData* itemData = item->getGameData();
        bool firstOfType = !NotedType(notes, itemData);
        if (firstOfType)
        {
            LogBoxes(bins, binCount, item, itemLabel);
        }
        DestPick dest = PickDestination(bins, binCount, item, allowGeneral, g_binCursor);
        if (!dest.inv)
        {
            if (firstOfType)
            {
                ksm::Logf(ksm::LOG_DEBUG, "Unload: '%s' stayed put. %s.", itemLabel, dest.how);
            }
            attempts += 1;
            continue;
        }
        std::string destName;
        const char* destLabel = BuildingLabel(dest.building, &destName);
        if (firstOfType)
        {
            ksm::Logf(ksm::LOG_DEBUG, "Unload: '%s' -> '%s' (%s).", itemLabel, destLabel, dest.how);
        }
        attempts += 1;
        if (!Deposit(who, cargo->holder, item, dest.inv, howMany))
        {
            if (ksm::TransfersHalted(ksm::XFER_UNLOAD))
            {
                break;
            }
            ksm::Logf(ksm::LOG_DEBUG, "Unload: left '%s' in place. '%s' did not take it.", itemLabel, destLabel);
            continue;
        }
        if (dest.binIndex >= 0)
        {
            g_binCursor = dest.binIndex + 1;
        }
        keptFood += reserveOnThis;
        moved += 1;
        const char* what = "item";
        if (kind == CARGO_FOOD)
        {
            what = "food";
        }
        else if (kind == CARGO_INGREDIENT)
        {
            what = "an ingredient";
        }
        else
        {
            what = "a weapon or armour";
        }
        ksm::Logf(ksm::LOG_DEBUG, "Unload: moved %s into player storage.", what);
    }
    return moved;
}

}

UnloadModule::UnloadModule()
    : lastCheckMs_(0)
    , cursor_(0)
{
}

const char* UnloadModule::id() const
{
    return "unload";
}

void UnloadModule::onConfigLoaded(const PluginConfig&)
{
}

void UnloadModule::tick(const TickContext& ctx)
{
    if (!ctx.squad || !ctx.config || !ctx.config->unload.enabled)
    {
        return;
    }
    const UnloadSettings& settings = ctx.config->unload;
    if (!settings.food && !settings.gear)
    {
        return;
    }
    if (lastCheckMs_ != 0 && ctx.nowMs - lastCheckMs_ < (unsigned int)kCheckMs)
    {
        return;
    }
    lastCheckMs_ = ctx.nowMs;
    if (ksm::TransfersHalted(ksm::XFER_UNLOAD))
    {
        return;
    }
    ksm::ResetTransferLog(ksm::XFER_UNLOAD);

    const SquadSnapshot& squad = *ctx.squad;
    TownBase* town = 0;
    Character* anchor = 0;
    bool sawOtherTown = false;
    for (int i = 0; i < squad.memberCount; ++i)
    {
        Character* who = squad.members[i].character;
        if (!who || squad.members[i].dead || !who->isValid())
        {
            continue;
        }
        TownBase* here = who->getCurrentTownLocation();
        if (IsOutpostTown(here))
        {
            town = here;
            anchor = who;
            break;
        }
        if (here)
        {
            sawOtherTown = true;
        }
    }
    if (!town || !anchor)
    {
        if (sawOtherTown)
        {
            ksm::Logf(ksm::LOG_DEBUG, "Unload: the squad is not inside a player outpost, so nothing was stored.");
        }
        return;
    }

    Bin bins[kMaxBins];
    int binCount = 0;
    CollectStorage(town, anchor, bins, &binCount);
    if (binCount <= 0)
    {
        ksm::Logf(ksm::LOG_DEBUG, "Unload: inside a player outpost, but no player-owned storage was found.");
        return;
    }

    TypeNote notes[17];
    notes[0].data = 0;
    notes[0].count = 0;
    for (int i = 1; i < 17; ++i)
    {
        notes[i].data = 0;
        notes[i].count = 0;
    }

    int budget = kMaxMoves;
    int memberCount = squad.memberCount;
    int start = memberCount > 0 ? cursor_ % memberCount : 0;
    if (start < 0)
    {
        start = 0;
    }
    for (int n = 0; n < memberCount && budget > 0; ++n)
    {
        int index = (start + n) % memberCount;
        const SquadMember& member = squad.members[index];
        Character* who = member.character;
        if (!who || member.dead || !who->isValid())
        {
            continue;
        }
        TownBase* here = who->getCurrentTownLocation();
        if (here && here != town)
        {
            continue;
        }
        int moved = UnloadMember(who, member.animal, member.skeleton, settings, ctx.config->feeding, bins, binCount, budget, cursor_, notes);
        budget -= moved;
        if (ksm::TransfersHalted(ksm::XFER_UNLOAD))
        {
            break;
        }
    }
    cursor_ += 1;
    ksm::LogTransferTick(ksm::XFER_UNLOAD);
}
