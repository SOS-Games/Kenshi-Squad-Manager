#include "msvc_compat.h"

#include "modules/feeding.h"

#include "config.h"
#include "game_read.h"
#include "items.h"
#include "log.h"
#include "offsets.h"
#include "squad.h"

#include <kenshi/Character.h>
#include <kenshi/Inventory.h>
#include <kenshi/Item.h>
#include <kenshi/MedicalSystem.h>
#include <kenshi/RaceData.h>

namespace
{

static const int kMaxMoves = 4;
static const int kMaxStacks = 24;

struct FoodStack
{
    Item* item;
    Inventory* holder;
};

struct FoodScan
{
    Character* who;
    FoodStack stacks[kMaxStacks];
    int count;
};

void CollectFood(Item* item, Inventory* holder, void* user)
{
    FoodScan* scan = static_cast<FoodScan*>(user);
    if (!scan || scan->count >= kMaxStacks || !ksm::IsCookedFood(item, scan->who))
    {
        return;
    }
    scan->stacks[scan->count].item = item;
    scan->stacks[scan->count].holder = holder;
    scan->count += 1;
}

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

bool EatsFood(const SquadMember& member)
{
    if (!member.character || member.dead || member.skeleton || !member.character->isValid())
    {
        return false;
    }
    RaceData* race = member.character->_NV_getRace();
    if (!race || ksm::ReadU8(race, ksm::kRaceRobot) != 0 || ksm::ReadFloat(race, ksm::kRaceHungerRate) <= 0.0f)
    {
        return false;
    }
    return true;
}

bool CanDonate(const SquadMember& member, const FeedingSettings& settings)
{
    if (!member.character || member.dead || !member.character->isValid())
    {
        return false;
    }
    bool pack = member.animal && ksm::IsPackAnimal(member.character);
    if (pack)
    {
        return settings.pullFromPackAnimals;
    }
    return settings.pullFromSquad;
}

int DonorKeep(const SquadMember& member, float hunger, const FeedingSettings& settings)
{
    int keep = 0;
    if (!member.animal)
    {
        keep = settings.humanDonorReserve;
    }
    if (EatsFood(member) && hunger < (float)settings.hungerThreshold && settings.targetFoodCount > keep)
    {
        keep = settings.targetFoodCount;
    }
    return keep;
}

}

FeedingModule::FeedingModule()
    : lastCheckMs_(0)
{
}

const char* FeedingModule::id() const
{
    return "feeding";
}

void FeedingModule::onConfigLoaded(const PluginConfig&)
{
}

void FeedingModule::tick(const TickContext& ctx)
{
    if (!ctx.squad || !ctx.config || !ctx.config->feeding.enabled)
    {
        return;
    }
    const FeedingSettings& settings = ctx.config->feeding;
    if (lastCheckMs_ != 0 && ctx.nowMs - lastCheckMs_ < (unsigned int)settings.checkIntervalMs)
    {
        return;
    }
    lastCheckMs_ = ctx.nowMs;

    const SquadSnapshot& squad = *ctx.squad;
    int order[kMaxSquadMembers];
    int orderCount = 0;
    float hunger[kMaxSquadMembers];
    int food[kMaxSquadMembers];
    for (int i = 0; i < squad.memberCount; ++i)
    {
        hunger[i] = 300.0f;
        food[i] = -1;
        if (!EatsFood(squad.members[i]))
        {
            continue;
        }
        hunger[i] = HungerOf(squad.members[i].character);
        food[i] = ksm::CountCookedFood(squad.members[i].character);
        if (hunger[i] < (float)settings.hungerThreshold && food[i] < settings.targetFoodCount)
        {
            order[orderCount] = i;
            orderCount += 1;
        }
    }
    for (int i = 1; i < orderCount; ++i)
    {
        int slot = i;
        while (slot > 0 && hunger[order[slot]] < hunger[order[slot - 1]])
        {
            int swap = order[slot - 1];
            order[slot - 1] = order[slot];
            order[slot] = swap;
            slot -= 1;
        }
    }

    int moves = 0;
    for (int n = 0; n < orderCount && moves < kMaxMoves; ++n)
    {
        int hungry = order[n];
        Character* who = squad.members[hungry].character;
        int skipped[kMaxSquadMembers];
        int skippedCount = 0;
        while (food[hungry] < settings.targetFoodCount && moves < kMaxMoves)
        {
            int donor = -1;
            int donorFood = 0;
            int donorKeep = 0;
            for (int i = 0; i < squad.memberCount; ++i)
            {
                bool alreadySkipped = false;
                for (int s = 0; s < skippedCount; ++s)
                {
                    if (skipped[s] == i)
                    {
                        alreadySkipped = true;
                        break;
                    }
                }
                if (alreadySkipped || i == hungry || !CanDonate(squad.members[i], settings))
                {
                    continue;
                }
                if (food[i] < 0)
                {
                    food[i] = ksm::CountCookedFood(squad.members[i].character);
                }
                int keep = DonorKeep(squad.members[i], EatsFood(squad.members[i]) ? hunger[i] : 300.0f, settings);
                if (food[i] > keep && (donor < 0 || food[i] > donorFood))
                {
                    donor = i;
                    donorFood = food[i];
                    donorKeep = keep;
                }
            }
            if (donor < 0)
            {
                break;
            }
            if (food[donor] <= donorKeep)
            {
                break;
            }
            if (food[donor] == 0)
            {
                break;
            }

            FoodScan scan;
            scan.who = who;
            scan.count = 0;
            ksm::VisitCharacterItems(squad.members[donor].character, &CollectFood, &scan);
            if (scan.count <= 0)
            {
                if (skippedCount < kMaxSquadMembers)
                {
                    skipped[skippedCount] = donor;
                    skippedCount += 1;
                }
                continue;
            }
            Item* taken = scan.stacks[0].item;
            Inventory* holder = scan.stacks[0].holder;
            if (!ksm::HasRoomFor(who, taken))
            {
                ksm::Logf(ksm::LOG_DEBUG, "A hungry squad member has no room for cooked food.");
                break;
            }
            if (!ksm::MoveItem(squad.members[donor].character, holder, taken, who, 1))
            {
                break;
            }
            food[hungry] += 1;
            if (food[donor] > 0)
            {
                food[donor] -= 1;
            }
            moves += 1;
            ksm::Logf(ksm::LOG_DEBUG, "Moved cooked food to a squad member (hunger %.0f, now %d).", hunger[hungry], food[hungry]);
        }
    }
}
