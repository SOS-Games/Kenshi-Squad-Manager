#include "msvc_compat.h"

#include "squad.h"

#include <string.h>

#include "game_read.h"
#include "offsets.h"

#include <kenshi/Character.h>
#include <kenshi/CharBody.h>
#include <kenshi/MedicalSystem.h>
#include <kenshi/PlayerInterface.h>
#include <kenshi/RaceData.h>
#include <kenshi/RootObject.h>
#include <kenshi/combat/CombatClass.h>
#include <kenshi/util/hand.h>

namespace ksm
{
namespace
{

static_assert(sizeof(hand) == 0x20, "Kenshi hand must stay 32 bytes so attacker lists stride correctly");

bool IsSquadMember(const SquadSnapshot& squad, const Character* who)
{
    if (!who)
    {
        return false;
    }
    for (int i = 0; i < squad.memberCount; ++i)
    {
        if (squad.members[i].character == who)
        {
            return true;
        }
    }
    return false;
}

void AddHostile(SquadSnapshot* squad, Character* who, bool activeFight)
{
    if (!squad || !who)
    {
        return;
    }
    for (int i = 0; i < squad->hostileCount; ++i)
    {
        if (squad->hostiles[i].character == who)
        {
            if (activeFight)
            {
                squad->hostiles[i].activeFight = true;
            }
            return;
        }
    }
    if (squad->hostileCount >= kMaxHostiles)
    {
        return;
    }
    if (!who->isValid() || who->isDead())
    {
        return;
    }

    KnownHostile* hostile = &squad->hostiles[squad->hostileCount];
    hostile->character = who;
    hostile->activeFight = activeFight;
    Ogre::Vector3 position = who->_NV_getPosition();
    hostile->position.x = position.x;
    hostile->position.y = position.y;
    hostile->position.z = position.z;
    squad->hostileCount += 1;
}

void ReadAttackers(Character* character, SquadSnapshot* squad, SquadMember* member)
{
    CombatClass* combat = character->getCombatClass();
    if (!combat)
    {
        return;
    }

    const char* bytes = reinterpret_cast<const char*>(combat);
    LektorView<hand> attackers = ViewLektor<hand>(bytes + kCombatAttackers);
    for (unsigned int i = 0; i < attackers.count; ++i)
    {
        if (attackers.data[i].isNull())
        {
            continue;
        }
        Character* who = attackers.data[i].getCharacter();
        if (!who || who == character || IsSquadMember(*squad, who))
        {
            continue;
        }
        if (!member->primaryAttacker)
        {
            member->primaryAttacker = who;
        }
        member->beingAttacked = true;
        AddHostile(squad, who, true);
    }

    LektorView<Character*> threats = ViewLektor<Character*>(bytes + kCombatThreats);
    for (unsigned int i = 0; i < threats.count; ++i)
    {
        Character* who = threats.data[i];
        if (!who || who == character || IsSquadMember(*squad, who))
        {
            continue;
        }
        if (!who->isValid() || who->isDead())
        {
            continue;
        }
        if (!character->_NV_isEnemy(who, false) && !who->_NV_isEnemy(character, false))
        {
            continue;
        }
        AddHostile(squad, who, false);
    }
}

void ReadMember(Character* character, SquadSnapshot* squad)
{
    if (squad->memberCount >= kMaxSquadMembers)
    {
        return;
    }

    SquadMember* member = &squad->members[squad->memberCount];
    memset(member, 0, sizeof(*member));
    member->character = character;
    member->hasArm = true;
    member->bloodFraction = 1.0f;
    member->canTakeOrders = true;

    member->animal = character->_NV_isAnimal() != 0;
    member->dead = character->isDead();
    member->downed = character->isDown();
    member->unconscious = character->_NV_isUnconcious();
    member->crippled = character->_NV_isCrippled();
    ProneState prone = character->_NV_getProneState();
    member->proneKo = prone == PS_KO || prone == PS_CRIPPLED;
    member->beingCarried = character->isBeingCarried();
    member->passive = character->getStandingOrder(MessageForB::M_SET_ORDER_PASSIVE);
    member->inCombat = character->isInCombatMode(true, true);
    member->beingAttacked = character->isLiterallyUnderMeleeAttackRightNowForSure() || character->getAllAttackersCount() > 0;
    member->canTakeOrders = character->canTakePlayerOrdersAtThisTime();
    member->ranged = character->shouldUseRangedWeapons();
    member->injured = character->isInjured(false) || character->isInjured(true);

    CharBody* body = character->getBody();
    member->idle = body && body->isIdle();

    RaceData* race = character->_NV_getRace();
    member->skeleton = race && ReadU8(race, kRaceRobot) != 0;

    if (ReadU8(character, kCharacterCarrying) != 0)
    {
        hand carried = character->getCarryingObject();
        if (!carried.isNull() && carried.getCharacter() != 0)
        {
            member->carryingCharacter = true;
        }
    }

    Ogre::Vector3 position = character->_NV_getPosition();
    member->position.x = position.x;
    member->position.y = position.y;
    member->position.z = position.z;

    MedicalSystem* medical = character->getMedical();
    if (medical)
    {
        float maxBlood = medical->getMaxBlood();
        float blood = ReadFloat(medical, kMedicalBlood);
        if (blood < 0.0f)
        {
            blood = 0.0f;
        }
        if (maxBlood > 1.0f)
        {
            member->bloodFraction = blood / maxBlood;
        }
        member->bleedRate = medical->calculateBleedRateForFX();
        member->bloodloss = medical->isInBloodlossTrauma();
        member->probablyDying = medical->isProbablyDying();
        member->aidFlesh = medical->scoreFirstAidNeed(false);
        member->aidRobot = medical->scoreFirstAidNeed(true);
        member->healthRating = medical->getOverallHealthRating();
        member->hasArm = medical->hasAnArmToFightWith();
    }

    squad->memberCount += 1;
}

void CollectHostiles(SquadSnapshot* squad, SquadMember* member)
{
    if (!member->character || member->dead)
    {
        return;
    }

    Character* character = member->character;
    hand attack = character->getAttackTarget();
    if (!attack.isNull())
    {
        Character* target = attack.getCharacter();
        if (target && target != character && target->isValid() && !target->isDead() && !IsSquadMember(*squad, target))
        {
            if (character->_NV_isEnemy(target, false) || target->_NV_isEnemy(character, false))
            {
                member->attackTarget = target;
                AddHostile(squad, target, true);
                member->inCombat = true;
            }
        }
    }

    ReadAttackers(character, squad, member);
    if (member->beingAttacked || member->inCombat)
    {
        squad->inFight = true;
    }
}

}

float DistanceSquared(const Vec3& a, const Vec3& b)
{
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    float dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

bool BuildSquadSnapshot(PlayerInterface* player, SquadSnapshot* out)
{
    if (!out)
    {
        return false;
    }
    memset(out, 0, sizeof(*out));
    if (!player)
    {
        return false;
    }

    RootObjectContainer* platoon = player->getCurrentActivePlatoon();
    if (!platoon)
    {
        return false;
    }

    lektor<RootObject*>* things = platoon->getThings();
    LektorView<RootObject*> view = ViewLektor<RootObject*>(things);
    for (unsigned int i = 0; i < view.count; ++i)
    {
        RootObject* object = view.data[i];
        if (!object || !object->isValid())
        {
            continue;
        }
        if (object->getDataType() != CHARACTER)
        {
            continue;
        }
        ReadMember(static_cast<Character*>(object), out);
    }
    for (int i = 0; i < out->memberCount; ++i)
    {
        CollectHostiles(out, &out->members[i]);
    }
    return true;
}

bool HealingBlocked(const SquadSnapshot& squad, float radiusMetres)
{
    if (squad.inFight)
    {
        return true;
    }
    if (squad.hostileCount <= 0)
    {
        return false;
    }
    if (radiusMetres <= 0.0f)
    {
        return true;
    }

    float radiusSquared = (float)(radiusMetres * radiusMetres);
    for (int h = 0; h < squad.hostileCount; ++h)
    {
        if (squad.hostiles[h].activeFight)
        {
            return true;
        }
        for (int m = 0; m < squad.memberCount; ++m)
        {
            if (squad.members[m].dead)
            {
                continue;
            }
            if (DistanceSquared(squad.members[m].position, squad.hostiles[h].position) <= radiusSquared)
            {
                return true;
            }
        }
    }
    return false;
}

}
