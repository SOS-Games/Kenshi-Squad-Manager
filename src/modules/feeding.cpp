#include "msvc_compat.h"

#include "modules/feeding.h"

#include "config.h"
#include "game_read.h"
#include "items.h"
#include "jobs.h"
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

struct FeedSkip
{
    int recipient;
    int donor;
    int hungerR;
    int hungerD;
    int edible;
    int keep;
    int spare;
    const char* reason;
    bool used;
};

FeedSkip g_feedSkips[48];
int g_feedSkipCursor = 0;
int g_seenHunger[kMaxSquadMembers];
int g_seenFood[kMaxSquadMembers];
bool g_seenNeed[kMaxSquadMembers];
bool g_seenNoSpare[kMaxSquadMembers];
int g_seenNoSpareHunger[kMaxSquadMembers];

void LogDonorSkip(int recipient, int donor, float recipientHunger, float donorHunger, const char* reason, int edible, int keep, int spare)
{
    int hungerR = (int)recipientHunger;
    int hungerD = (int)donorHunger;
    for (int i = 0; i < 48; ++i)
    {
        if (!g_feedSkips[i].used)
        {
            continue;
        }
        if (g_feedSkips[i].recipient == recipient && g_feedSkips[i].donor == donor
            && g_feedSkips[i].reason == reason && g_feedSkips[i].hungerR == hungerR
            && g_feedSkips[i].hungerD == hungerD && g_feedSkips[i].edible == edible
            && g_feedSkips[i].keep == keep && g_feedSkips[i].spare == spare)
        {
            return;
        }
    }
    FeedSkip* slot = &g_feedSkips[g_feedSkipCursor];
    g_feedSkipCursor += 1;
    if (g_feedSkipCursor >= 48)
    {
        g_feedSkipCursor = 0;
    }
    slot->used = true;
    slot->recipient = recipient;
    slot->donor = donor;
    slot->hungerR = hungerR;
    slot->hungerD = hungerD;
    slot->edible = edible;
    slot->keep = keep;
    slot->spare = spare;
    slot->reason = reason;
    ksm::Logf(ksm::LOG_DEBUG,
        "Feeding: skipped a donor at hunger %.0f for recipient hunger %.0f. %s Edible %d, reserve %d, spare %d.",
        donorHunger, recipientHunger, reason, edible, keep, spare);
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
    if (ksm::TransfersHalted(ksm::XFER_FEED))
    {
        return;
    }
    ksm::ResetTransferLog(ksm::XFER_FEED);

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
            if (hunger[i] < (float)settings.hungerThreshold && !g_seenNeed[i])
            {
                ksm::Logf(ksm::LOG_DEBUG, "Feeding: skipped hunger %.0f because this member does not eat.", hunger[i]);
                g_seenNeed[i] = true;
            }
            continue;
        }
        food[i] = ksm::CountCookedFood(squad.members[i].character);
        if (ksm::NeedsCookedFood(hunger[i], food[i], settings.hungerThreshold, settings.targetFoodCount))
        {
            int hungerNow = (int)hunger[i];
            if (!g_seenNeed[i] || g_seenHunger[i] != hungerNow || g_seenFood[i] != food[i])
            {
                ksm::Logf(ksm::LOG_DEBUG, "Feeding: hunger %.0f with %d cooked food (wants %d).", hunger[i], food[i], settings.targetFoodCount);
                g_seenNeed[i] = true;
                g_seenHunger[i] = hungerNow;
                g_seenFood[i] = food[i];
            }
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
    for (int n = 0; n < orderCount && moves < kMaxMoves && !ksm::TransfersHalted(ksm::XFER_FEED); ++n)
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
            best.edible = 0;
            best.ownerEdible = 0;
            best.raw = 0;
            best.rejected = 0;
            best.usedGameList = false;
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
                if (alreadySkipped || i == hungry || !squad.members[i].character || squad.members[i].dead)
                {
                    continue;
                }
                if (!CanDonate(squad.members[i], settings))
                {
                    bool pack = squad.members[i].animal && ksm::IsPackAnimal(squad.members[i].character);
                    LogDonorSkip(hungry, i, hunger[hungry], hunger[i],
                        pack ? "Pull from pack animals is off." : "Pull from squad is off.",
                        0, 0, 0);
                    continue;
                }
                // A lower hunger number is hungrier. Do not strip that donor
                // to feed someone who is doing better.
                if (hunger[i] + 0.5f < hunger[hungry])
                {
                    LogDonorSkip(hungry, i, hunger[hungry], hunger[i], "The donor is hungrier than the recipient.", 0, 0, 0);
                    continue;
                }
                int keep = ksm::DonorFoodReserve(
                    squad.members[i].animal,
                    EatsFood(squad.members[i]),
                    hunger[i],
                    settings.hungerThreshold,
                    settings.humanDonorReserve,
                    settings.targetFoodCount);
                ksm::CookedPick pick;
                ksm::PickSpareCooked(squad.members[i].character, who, keep, &pick);
                if (!(pick.spare > 0 && pick.item))
                {
                    const char* reason = "No cooked food in that inventory or backpack.";
                    if (pick.rejected > 0 && pick.edible <= 0)
                    {
                        reason = "Cooked food is there, but this race cannot eat it.";
                    }
                    else if (pick.raw > 0 && pick.edible <= 0)
                    {
                        reason = "The food found is raw, not cooked.";
                    }
                    else if (pick.edible > 0)
                    {
                        reason = "The reserve holds the edible food.";
                    }
                    LogDonorSkip(hungry, i, hunger[hungry], hunger[i], reason, pick.edible, keep, pick.spare);
                    continue;
                }
                if (pick.spare > best.spare)
                {
                    donor = i;
                    best = pick;
                }
                else
                {
                    LogDonorSkip(hungry, i, hunger[hungry], hunger[i], "Another donor was chosen.", pick.edible, keep, pick.spare);
                }
            }
            if (donor < 0 || !best.item)
            {
                int hungerNow = (int)hunger[hungry];
                if (!g_seenNoSpare[hungry] || g_seenNoSpareHunger[hungry] != hungerNow)
                {
                    ksm::Logf(ksm::LOG_DEBUG, "Feeding: hunger %.0f, no spare cooked food on the squad or pack animals.", hunger[hungry]);
                    g_seenNoSpare[hungry] = true;
                    g_seenNoSpareHunger[hungry] = hungerNow;
                }
                break;
            }
            g_seenNoSpare[hungry] = false;
            if (!ksm::IsCookedFood(best.item, who))
            {
                bool job = ksm::CharacterHasWork(squad.members[donor].character);
                const char* reason = "The food found is raw, not cooked.";
                if (!ksm::FeedingMayTake(job, true))
                {
                    reason = "That member has a job, so raw food stays with them.";
                }
                LogDonorSkip(hungry, donor, hunger[hungry], hunger[donor], reason, best.edible, 0, best.spare);
                if (skippedCount < kMaxSquadMembers)
                {
                    skipped[skippedCount] = donor;
                    skippedCount += 1;
                }
                continue;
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
            if (!ksm::MoveItem(squad.members[donor].character, best.holder, best.item, who, 1, ksm::XFER_FEED))
            {
                if (ksm::TransfersHalted(ksm::XFER_FEED))
                {
                    break;
                }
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
            if (ksm::TransfersHalted(ksm::XFER_FEED))
            {
                break;
            }
        }
    }
    ksm::LogTransferTick(ksm::XFER_FEED);
}
