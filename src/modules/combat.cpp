#include "msvc_compat.h"

#include "modules/combat.h"

#include "config.h"
#include "log.h"
#include "squad.h"

#include <kenshi/Character.h>
#include <ogre/OgreVector3.h>

namespace
{

bool CanBeOrdered(const SquadMember& member, const CombatSettings& settings)
{
    if (!member.character || member.dead || member.beingCarried || !member.canTakeOrders)
    {
        return false;
    }
    if (!settings.includeAnimals && member.animal)
    {
        return false;
    }
    if (settings.skipDowned && (member.downed || member.proneKo))
    {
        return false;
    }
    if (settings.skipUnconscious && member.unconscious)
    {
        return false;
    }
    if (settings.skipIncapacitated && !member.animal && (member.crippled || !member.hasArm))
    {
        return false;
    }
    if (settings.skipCarriers && member.carryingCharacter)
    {
        return false;
    }
    if (settings.skipNearDeath && (member.probablyDying || member.bloodFraction < settings.nearDeathHealthFraction))
    {
        return false;
    }
    return true;
}

bool HostileKnown(const SquadSnapshot& squad, const Character* who)
{
    for (int i = 0; i < squad.hostileCount; ++i)
    {
        if (squad.hostiles[i].character == who)
        {
            return true;
        }
    }
    return false;
}

Character* NearestHostile(const SquadMember& member, const SquadSnapshot& squad)
{
    Character* best = 0;
    float bestDistance = 0.0f;
    for (int i = 0; i < squad.hostileCount; ++i)
    {
        Character* hostile = squad.hostiles[i].character;
        if (!hostile)
        {
            continue;
        }
        float distance = ksm::DistanceSquared(member.position, squad.hostiles[i].position);
        if (!best || distance < bestDistance)
        {
            best = hostile;
            bestDistance = distance;
        }
    }
    return best;
}

bool StillPresent(const SquadSnapshot& squad, const Character* who)
{
    for (int i = 0; i < squad.memberCount; ++i)
    {
        if (squad.members[i].character == who && !squad.members[i].dead)
        {
            return true;
        }
    }
    return false;
}

void IssueAttack(Character* who, Character* target, bool ranged)
{
    Ogre::Vector3 position = target->_NV_getPosition();
    TaskType task = ranged ? RANGED_ATTACK : MELEE_ATTACK;
    who->addOrder(0, task, target, false, true, position);
    who->attackTarget(target);
}

}

CombatModule::CombatModule()
    : forcedCount_(0)
{
    for (int i = 0; i < 64; ++i)
    {
        forcedPassive_[i] = 0;
        orders_[i].who = 0;
        orders_[i].target = 0;
        orders_[i].timeMs = 0;
    }
}

const char* CombatModule::id() const
{
    return "combat";
}

void CombatModule::onConfigLoaded(const PluginConfig&)
{
}

void CombatModule::tick(const TickContext& ctx)
{
    if (!ctx.squad || !ctx.config || !ctx.config->combat.enabled)
    {
        return;
    }

    const SquadSnapshot& squad = *ctx.squad;
    const CombatSettings& settings = ctx.config->combat;

    if (!squad.inFight)
    {
        if (settings.restorePassiveAfterCombat)
        {
            for (int i = 0; i < forcedCount_; ++i)
            {
                Character* who = forcedPassive_[i];
                if (!StillPresent(squad, who))
                {
                    continue;
                }
                if (!who->getStandingOrder(MessageForB::M_SET_ORDER_PASSIVE))
                {
                    who->_NV_setStandingOrder(MessageForB::M_SET_ORDER_PASSIVE, true);
                    ksm::Logf(ksm::LOG_DEBUG, "Restored passive on a squad member after combat.");
                }
            }
        }
        forcedCount_ = 0;
        return;
    }

    for (int i = 0; i < squad.memberCount; ++i)
    {
        const SquadMember& member = squad.members[i];
        if (!CanBeOrdered(member, settings))
        {
            continue;
        }

        Character* current = member.attackTarget;
        if (member.beingAttacked && member.passive)
        {
            member.character->_NV_setStandingOrder(MessageForB::M_SET_ORDER_PASSIVE, false);
            bool known = false;
            for (int forced = 0; forced < forcedCount_; ++forced)
            {
                if (forcedPassive_[forced] == member.character)
                {
                    known = true;
                    break;
                }
            }
            if (!known && forcedCount_ < 64)
            {
                forcedPassive_[forcedCount_] = member.character;
                forcedCount_ += 1;
                ksm::Logf(ksm::LOG_DEBUG, "Cleared passive on a squad member who was being attacked.");
            }
        }

        bool stuck = member.beingAttacked && !member.inCombat && (member.idle || current == 0);
        if (current && HostileKnown(squad, current) && member.inCombat && !stuck)
        {
            continue;
        }

        Character* target = 0;
        if ((stuck || member.beingAttacked) && member.primaryAttacker && HostileKnown(squad, member.primaryAttacker))
        {
            target = member.primaryAttacker;
        }
        else
        {
            target = NearestHostile(member, squad);
        }
        if (!target || target == member.character)
        {
            continue;
        }
        if (current == target && member.inCombat)
        {
            continue;
        }

        bool recentlyOrdered = false;
        int freeSlot = -1;
        int oldestSlot = 0;
        for (int order = 0; order < 64; ++order)
        {
            if (!orders_[order].who && freeSlot < 0)
            {
                freeSlot = order;
            }
            if (orders_[order].timeMs < orders_[oldestSlot].timeMs)
            {
                oldestSlot = order;
            }
            if (orders_[order].who == member.character && orders_[order].target == target)
            {
                unsigned int elapsed = ctx.nowMs - orders_[order].timeMs;
                if (elapsed < (unsigned int)settings.orderReissueMs)
                {
                    recentlyOrdered = true;
                }
                freeSlot = order;
                break;
            }
        }
        if (recentlyOrdered)
        {
            continue;
        }

        IssueAttack(member.character, target, member.ranged);
        int slot = freeSlot >= 0 ? freeSlot : oldestSlot;
        orders_[slot].who = member.character;
        orders_[slot].target = target;
        orders_[slot].timeMs = ctx.nowMs;
        ksm::Logf(ksm::LOG_DEBUG, "Ordered a squad member to attack the nearest hostile (ranged=%d).", member.ranged ? 1 : 0);
    }
}
