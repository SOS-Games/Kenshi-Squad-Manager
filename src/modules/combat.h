#pragma once

#include "module.h"

class Character;

class CombatModule : public IModule
{
public:
    CombatModule();
    virtual const char* id() const;
    virtual void onConfigLoaded(const PluginConfig& config);
    virtual void tick(const TickContext& ctx);

private:
    Character* forcedPassive_[64];
    int forcedCount_;

    struct OrderMemory
    {
        Character* who;
        Character* target;
        unsigned int timeMs;
    };
    OrderMemory orders_[64];
};
