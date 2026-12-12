#pragma once

// Job queries used by unloading, feeding, and campfire collection.
// The decisions themselves live in squad_rules.h so the unit test can
// lock them without a Kenshi type.

#include "squad_rules.h"

#include <kenshi/AI/AITaskSystem.h>
#include <kenshi/Character.h>
#include <kenshi/Tasker.h>

class Building;

namespace ksm
{

inline int CurrentTaskType(Character* who)
{
    if (!who)
    {
        return 0;
    }
    OrdersReceiver* orders = who->getOrdersReciever();
    if (!orders)
    {
        return 0;
    }
    const TaskMatch& goal = orders->getCurrentGoal();
    int task = (int)goal.key();
    if (task != 0)
    {
        return task;
    }
    Tasker* first = orders->getFirstOrder();
    if (!first)
    {
        return 0;
    }
    return (int)first->key();
}

inline bool CharacterHasWork(Character* who)
{
    if (!who || !who->isValid())
    {
        return false;
    }
    int jobs = who->getPermajobCount();
    if (jobs < 0)
    {
        jobs = 0;
    }
    return BlocksUnload(jobs, CurrentTaskType(who));
}

inline bool AssignedToBench(Character* who, Building* bench)
{
    if (!who || !bench || !who->isValid())
    {
        return false;
    }
    int count = who->getPermajobCount();
    if (count > 8)
    {
        count = 8;
    }
    for (int slot = 0; slot < count; ++slot)
    {
        const Tasker* job = who->getPermajobData(slot);
        if (!job || job->subject.isNull())
        {
            continue;
        }
        if (job->subject.getBuilding() == bench)
        {
            return true;
        }
    }
    return false;
}

}
