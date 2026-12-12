#include "msvc_compat.h"

#define BOOST_ALL_NO_LIB
#define BOOST_SYSTEM_NO_DEPRECATED

#include "jobs.h"
#include "offsets.h"

#include <kenshi/AI/AITaskSystem.h>
#include <kenshi/Character.h>

// Do not include Tasker.h in this file. The examples-deps copy defines
// enum taskPriority here (AITaskSystem.h) and again in Tasker.h.
// Tasker::key() is a non-virtual import (RVA 0x2680D0). Declaring it on
// Tasker is enough to call the same symbol healing.cpp gets from Tasker.h.
// The hand subject is the member at offset 0x10, which offsets.h records.
class Tasker
{
public:
    TaskType key() const;
};

// Do not include AI.h either. In this header set it uses class AI before
// declaring it, and it forward-declares CharacterMessage as a class while
// Character.h defines that name as an enum. getTaskSystem is the same kind
// of non-virtual import (RVA 0x268290).
class AI
{
public:
    AITaskSytem* getTaskSystem() const;
};

namespace ksm
{

static const hand* TaskerSubject(const Tasker* job)
{
    if (!job)
    {
        return 0;
    }
    return reinterpret_cast<const hand*>(reinterpret_cast<const unsigned char*>(job) + kTaskerSubject);
}

int CurrentTaskType(Character* who)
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

bool CharacterHasWork(Character* who)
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

bool AssignedToBench(Character* who, Building* bench)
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
        const hand* subject = TaskerSubject(job);
        if (!subject || subject->isNull())
        {
            continue;
        }
        if (subject->getBuilding() == bench)
        {
            return true;
        }
    }
    return false;
}

void NudgeIdleCook(Character* who)
{
    if (!who)
    {
        return;
    }
    OrdersReceiver* orders = who->getOrdersReciever();
    if (orders)
    {
        orders->setNeedGOAP();
    }
    AI* ai = who->getAI();
    if (!ai)
    {
        return;
    }
    AITaskSytem* tasks = ai->getTaskSystem();
    if (tasks)
    {
        tasks->callForUpdate(true);
    }
}

}
