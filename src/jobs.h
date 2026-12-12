#pragma once

// Job queries used by unloading, feeding, and campfire collection.
// The decisions themselves live in squad_rules.h so the unit test can
// lock them without a Kenshi type.
//
// The bodies are in jobs.cpp. That file includes AI/AITaskSystem.h and not
// Tasker.h. In the KenshiLib_Examples_deps headers both of those headers
// define enum taskPriority, so one translation unit cannot include both.
// healing.cpp is the file that includes Tasker.h.

#include "squad_rules.h"

class Building;
class Character;

namespace ksm
{

int CurrentTaskType(Character* who);
bool CharacterHasWork(Character* who);
bool AssignedToBench(Character* who, Building* bench);

// OrdersReceiver::setNeedGOAP and AITaskSytem::callForUpdate. Cooking calls
// this after reThinkCurrentAIAction when the cook is still idle.
void NudgeIdleCook(Character* who);

}
