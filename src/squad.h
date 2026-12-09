#pragma once

class Character;
class PlayerInterface;

static const int kMaxSquadMembers = 64;
static const int kMaxHostiles = 64;

struct Vec3
{
    float x;
    float y;
    float z;
};

struct SquadMember
{
    Character* character;
    bool animal;
    bool skeleton;
    bool dead;
    bool downed;
    bool unconscious;
    bool crippled;
    bool proneKo;
    bool hasArm;
    bool carryingCharacter;
    bool beingCarried;
    bool passive;
    bool inCombat;
    bool beingAttacked;
    bool idle;
    bool canTakeOrders;
    bool ranged;
    bool injured;
    bool bloodloss;
    bool probablyDying;
    Character* attackTarget;
    Character* primaryAttacker;
    float bloodFraction;
    float bleedRate;
    float aidFlesh;
    float aidRobot;
    float healthRating;
    Vec3 position;
};

struct KnownHostile
{
    Character* character;
    Vec3 position;
    bool activeFight;
};

struct SquadSnapshot
{
    SquadMember members[kMaxSquadMembers];
    int memberCount;
    KnownHostile hostiles[kMaxHostiles];
    int hostileCount;
    bool inFight;
};

namespace ksm
{

float DistanceSquared(const Vec3& a, const Vec3& b);
// False when there is no player or no active platoon.
bool BuildSquadSnapshot(PlayerInterface* player, SquadSnapshot* out);
// Active fights block at any distance. Other known hostiles block inside radius.
// A radius of 0 blocks on any known hostile.
bool HealingBlocked(const SquadSnapshot& squad, float radiusMetres);

}
