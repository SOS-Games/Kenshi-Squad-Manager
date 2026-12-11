#include "msvc_compat.h"

#include "modules/feeding.h"

#include "config.h"
#include "game_read.h"
#include "items.h"
#include "log.h"
#include "offsets.h"
#include "squad.h"
#include "squad_rules.h"

#include <kenshi/Character.h>
#include <kenshi/Inventory.h>
#include <kenshi/Item.h>
#include <kenshi/MedicalSystem.h>
#include <kenshi/RaceData.h>

namespace
{

static const int kMaxMoves = 4;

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
    RaceData* race = member.character->getRace();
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

void LogDonorMiss(float hunger, const ksm::CookedPick& pick)
{
    if (pick.rejected > 0)
    {
        ksm::Logf(ksm::LOG_DEBUG, "Feeding: skipped a donor for hunger %.0f. Cooked food is there, but this race cannot eat it.", hunger);
    }
    else if (pick.raw > 0)
    {
        ksm::Logf(ksm::LOG_DEBUG, "Feeding: skipped a donor for hunger %.0f. The food found is raw, not cooked.", hunger);
    }
    else
    {
        ksm::Logf(ksm::LOG_DEBUG, "Feeding: skipped a donor for hunger %.0f. No cooked food in that inventory or backpack.", hunger);
    }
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
        if (squad.members[i].character && !squad.members[i].dead && squad.members[i].character->isValid())
        {
            hunger[i] = HungerOf(squad.members[i].character);
        }
        if (!EatsFood(squad.members[i]))
        {
            if (hunger[i] < (float)settings.hungerThreshold)
            {
                ksm::Logf(ksm::LOG_DEBUG, "Feeding: skipped hunger %.0f because this member does not eat.", hunger[i]);
            }
            continue;
        }
        food[i] = ksm::CountCookedFood(squad.members[i].character);
        if (ksm::NeedsCookedFood(hunger[i], food[i], settings.hungerThreshold, settings.targetFoodCount))
        {
            ksm::Logf(ksm::LOG_DEBUG, "Feeding: hunger %.0f with %d cooked food (wants %d).", hunger[i], food[i], settings.targetFoodCount);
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
        while (ksm::NeedsCookedFood(hunger[hungry], food[hungry], settings.hungerThreshold, settings.targetFoodCount) && moves < kMaxMoves)
        {
            int donor = -1;
            ksm::CookedPick best;
            best.item = 0;
            best.holder = 0;
            best.spare = 0;
            best.raw = 0;
            best.rejected = 0;
            best.usedGameList = false;
            ksm::CookedPick miss;
            miss.item = 0;
            miss.holder = 0;
            miss.spare = 0;
            miss.raw = 0;
            miss.rejected = 0;
            miss.usedGameList = false;
            bool sawDonor = false;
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
                sawDonor = true;
                int keep = ksm::DonorFoodReserve(
                    squad.members[i].animal,
                    EatsFood(squad.members[i]),
                    hunger[i],
                    settings.hungerThreshold,
                    settings.humanDonorReserve,
                    settings.targetFoodCount);
                ksm::CookedPick pick;
                ksm::PickSpareCooked(squad.members[i].character, who, keep, &pick);
                if (pick.raw > miss.raw)
                {
                    miss.raw = pick.raw;
                }
                if (pick.rejected > miss.rejected)
                {
                    miss.rejected = pick.rejected;
                }
                if (pick.spare > best.spare && pick.item)
                {
                    donor = i;
                    best = pick;
                }
            }
            if (donor < 0 || !best.item)
            {
                if (sawDonor)
                {
                    LogDonorMiss(hunger[hungry], miss);
                }
                ksm::Logf(ksm::LOG_DEBUG, "Feeding: hunger %.0f, no spare cooked food on the squad or pack animals.", hunger[hungry]);
                break;
            }
            if (best.usedGameList)
            {
                ksm::Logf(ksm::LOG_DEBUG, "Feeding: inventory walk missed cooked food for hunger %.0f; using the game food list.", hunger[hungry]);
            }
            if (!ksm::HasRoomFor(who, best.item))
            {
                ksm::Logf(ksm::LOG_DEBUG, "Feeding: hunger %.0f has no room for cooked food.", hunger[hungry]);
                break;
            }
            if (!ksm::MoveItem(squad.members[donor].character, best.holder, best.item, who, 1))
            {
                ksm::Logf(ksm::LOG_DEBUG, "Feeding: could not move cooked food to hunger %.0f.", hunger[hungry]);
                if (skippedCount < kMaxSquadMembers)
                {
                    skipped[skippedCount] = donor;
                    skippedCount += 1;
                }
                continue;
            }
            food[hungry] += 1;
            moves += 1;
            ksm::Logf(ksm::LOG_DEBUG, "Feeding: moved cooked food to hunger %.0f (now %d).", hunger[hungry], food[hungry]);
        }
    }
}
