#include "msvc_compat.h"

#include "modules/healing.h"

#include "config.h"
#include "items.h"
#include "kits.h"
#include "log.h"
#include "squad.h"

#include <kenshi/CharBody.h>
#include <kenshi/Character.h>
#include <kenshi/Item.h>
#include <kenshi/Tasker.h>
#include <ogre/OgreVector3.h>

namespace
{

struct PatientRank
{
    int memberIndex;
    ItemFunction kit;
    int bleedBucket;
    int dying;
    float aid;
    float bloodFraction;
};

bool TreatBefore(const PatientRank& a, const PatientRank& b)
{
    if (a.bleedBucket != b.bleedBucket)
    {
        return a.bleedBucket > b.bleedBucket;
    }
    if (a.dying != b.dying)
    {
        return a.dying > b.dying;
    }
    if (a.aid != b.aid)
    {
        return a.aid > b.aid;
    }
    return a.bloodFraction < b.bloodFraction;
}

bool ChoosePatient(const SquadMember& member, const HealingSettings& settings, ItemFunction* kit)
{
    if (!member.character || member.dead)
    {
        return false;
    }

    bool bleeding = member.bloodloss || member.bleedRate > 0.001f;
    if (member.skeleton)
    {
        if (!settings.shareRobotKits)
        {
            return false;
        }
        if (!member.injured && member.aidRobot < settings.minAidScore && !member.probablyDying)
        {
            return false;
        }
        *kit = ITEM_ROBOTREPAIR;
        return true;
    }

    if (bleeding || member.probablyDying)
    {
        *kit = ITEM_FIRSTAID;
        return true;
    }
    if (settings.shareRobotKits && member.aidRobot > member.aidFlesh && member.aidRobot >= settings.minAidScore)
    {
        *kit = ITEM_ROBOTREPAIR;
        return true;
    }
    if (member.injured || member.aidFlesh >= settings.minAidScore)
    {
        *kit = ITEM_FIRSTAID;
        return true;
    }
    return false;
}

bool MedicIsBusy(Character* medic)
{
    CharBody* body = medic->getBody();
    if (!body)
    {
        return false;
    }
    Tasker* action = body->getCurrentAction();
    if (!action)
    {
        return false;
    }
    TaskType key = action->key();
    return key == FIRST_AID_ORDER || key == FIRST_AID_ROBOT || key == JOB_MEDIC || key == JOB_REPAIR_ROBOT;
}

bool CanMedic(const SquadMember& member)
{
    if (!member.character || member.dead || member.animal || member.beingCarried)
    {
        return false;
    }
    if (member.unconscious || member.downed || member.proneKo || member.carryingCharacter)
    {
        return false;
    }
    if (!member.hasArm || !member.canTakeOrders || member.inCombat || member.beingAttacked)
    {
        return false;
    }
    if (MedicIsBusy(member.character))
    {
        return false;
    }
    return true;
}

int MedicScore(const SquadMember& member, int kitCount)
{
    int score = 10;
    if (kitCount > 0)
    {
        score += 80;
    }
    if (!(member.bloodloss || member.bleedRate > 0.001f))
    {
        score += 20;
    }
    return score;
}

int BestDonorIndex(const SquadSnapshot& squad, const int* kitCounts, int keepMin, int medicIndex)
{
    int best = -1;
    int bestCount = keepMin;
    for (int i = 0; i < squad.memberCount; ++i)
    {
        if (i == medicIndex || !squad.members[i].character || squad.members[i].dead)
        {
            continue;
        }
        if (kitCounts[i] > bestCount)
        {
            best = i;
            bestCount = kitCounts[i];
        }
    }
    return best;
}

void IssueHeal(Character* medic, Character* patient, ItemFunction kit)
{
    Ogre::Vector3 position = patient->_NV_getPosition();
    TaskType task = kit == ITEM_ROBOTREPAIR ? FIRST_AID_ROBOT : FIRST_AID_ORDER;
    medic->addOrder(0, task, patient, false, true, position);
}

}

HealingModule::HealingModule()
    : safeLatched_(false)
    , safeSinceMs_(0)
{
    for (int i = 0; i < 64; ++i)
    {
        memory_[i].patient = 0;
        memory_[i].medic = 0;
        memory_[i].timeMs = 0;
    }
}

const char* HealingModule::id() const
{
    return "healing";
}

void HealingModule::onConfigLoaded(const PluginConfig&)
{
}

void HealingModule::tick(const TickContext& ctx)
{
    if (!ctx.squad || !ctx.config || !ctx.config->healing.enabled)
    {
        return;
    }

    const SquadSnapshot& squad = *ctx.squad;
    const HealingSettings& settings = ctx.config->healing;
    if (ksm::HealingBlocked(squad, (float)settings.hostileClearRadiusM))
    {
        safeLatched_ = false;
        return;
    }

    if (!safeLatched_)
    {
        safeLatched_ = true;
        safeSinceMs_ = ctx.nowMs;
        if (settings.postCombatCooldownMs > 0)
        {
            return;
        }
    }
    if (ctx.nowMs - safeSinceMs_ < (unsigned int)settings.postCombatCooldownMs)
    {
        return;
    }

    int fleshKits[kMaxSquadMembers];
    int robotKits[kMaxSquadMembers];
    for (int i = 0; i < squad.memberCount; ++i)
    {
        fleshKits[i] = ksm::CountKits(squad.members[i].character, ITEM_FIRSTAID);
        robotKits[i] = settings.shareRobotKits ? ksm::CountKits(squad.members[i].character, ITEM_ROBOTREPAIR) : 0;
    }
    ksm::ResetTransferLog(ksm::XFER_HEAL);

    PatientRank patients[kMaxSquadMembers];
    int patientCount = 0;
    for (int i = 0; i < squad.memberCount; ++i)
    {
        ItemFunction kit = ITEM_FIRSTAID;
        if (!ChoosePatient(squad.members[i], settings, &kit))
        {
            continue;
        }
        PatientRank* rank = &patients[patientCount];
        rank->memberIndex = i;
        rank->kit = kit;
        rank->bleedBucket = squad.members[i].bloodloss ? 2 : (squad.members[i].bleedRate > 0.001f ? 1 : 0);
        rank->dying = squad.members[i].probablyDying ? 1 : 0;
        rank->aid = kit == ITEM_ROBOTREPAIR ? squad.members[i].aidRobot : squad.members[i].aidFlesh;
        rank->bloodFraction = squad.members[i].bloodFraction;
        patientCount += 1;

        int slot = patientCount - 1;
        while (slot > 0 && TreatBefore(patients[slot], patients[slot - 1]))
        {
            PatientRank swap = patients[slot - 1];
            patients[slot - 1] = patients[slot];
            patients[slot] = swap;
            slot -= 1;
        }
    }

    bool medicUsed[kMaxSquadMembers];
    for (int i = 0; i < kMaxSquadMembers; ++i)
    {
        medicUsed[i] = false;
    }

    int orders = 0;
    for (int p = 0; p < patientCount; ++p)
    {
        if (orders >= settings.maxOrdersPerTick)
        {
            break;
        }

        const SquadMember& patient = squad.members[patients[p].memberIndex];
        bool recent = false;
        for (int m = 0; m < 64; ++m)
        {
            if (memory_[m].patient == patient.character)
            {
                unsigned int elapsed = ctx.nowMs - memory_[m].timeMs;
                if (elapsed < (unsigned int)settings.orderReissueMs)
                {
                    recent = true;
                }
                break;
            }
        }
        if (recent)
        {
            continue;
        }

        int medicIndex = -1;
        int bestScore = -1;
        for (int i = 0; i < squad.memberCount; ++i)
        {
            if (medicUsed[i] || i == patients[p].memberIndex || !CanMedic(squad.members[i]))
            {
                continue;
            }
            int owned = patients[p].kit == ITEM_ROBOTREPAIR ? robotKits[i] : fleshKits[i];
            int score = MedicScore(squad.members[i], owned);
            if (score > bestScore)
            {
                bestScore = score;
                medicIndex = i;
            }
        }
        if (medicIndex < 0)
        {
            continue;
        }

        Character* medic = squad.members[medicIndex].character;
        int* kitCounts = patients[p].kit == ITEM_ROBOTREPAIR ? robotKits : fleshKits;
        if (kitCounts[medicIndex] <= 0)
        {
            int donorIndex = BestDonorIndex(squad, kitCounts, settings.keepKitsOnDonor, medicIndex);
            if (donorIndex < 0)
            {
                ksm::Logf(ksm::LOG_DEBUG, "No spare medical kit for a patient (robot=%d).", patients[p].kit == ITEM_ROBOTREPAIR ? 1 : 0);
                continue;
            }
            Character* donor = squad.members[donorIndex].character;
            if (ksm::TransfersHalted(ksm::XFER_HEAL))
            {
                continue;
            }
            Item* taken = ksm::TakeOneSpareKit(donor, patients[p].kit, settings.keepKitsOnDonor);
            if (!taken)
            {
                continue;
            }
            Inventory* holder = ksm::InventoryHolding(donor, taken);
            if (!holder || !ksm::MoveItem(donor, holder, taken, medic, 1, ksm::XFER_HEAL))
            {
                ksm::Logf(ksm::LOG_DEBUG, "Could not hand a spare medical kit to the medic.");
                continue;
            }
            kitCounts[medicIndex] += 1;
            if (kitCounts[donorIndex] > 0)
            {
                kitCounts[donorIndex] -= 1;
            }
            ksm::Logf(ksm::LOG_DEBUG, "Moved a spare medical kit to the medic (robot=%d).", patients[p].kit == ITEM_ROBOTREPAIR ? 1 : 0);
        }

        IssueHeal(medic, patient.character, patients[p].kit);
        medicUsed[medicIndex] = true;
        orders += 1;

        int slot = -1;
        int oldest = 0;
        for (int m = 0; m < 64; ++m)
        {
            if (memory_[m].patient == patient.character)
            {
                slot = m;
                break;
            }
            if (!memory_[m].patient && slot < 0)
            {
                slot = m;
            }
            if (memory_[m].timeMs < memory_[oldest].timeMs)
            {
                oldest = m;
            }
        }
        if (slot < 0)
        {
            slot = oldest;
        }
        memory_[slot].patient = patient.character;
        memory_[slot].medic = medic;
        memory_[slot].timeMs = ctx.nowMs;
        ksm::Logf(ksm::LOG_DEBUG, "Ordered a medic to treat a squadmate (robot=%d).", patients[p].kit == ITEM_ROBOTREPAIR ? 1 : 0);
    }
    ksm::LogTransferTick(ksm::XFER_HEAL);
}
