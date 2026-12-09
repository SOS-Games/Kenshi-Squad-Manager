#pragma once

#include "module.h"

class Character;

class HealingModule : public IModule
{
public:
    HealingModule();
    virtual const char* id() const;
    virtual void onConfigLoaded(const PluginConfig& config);
    virtual void tick(const TickContext& ctx);

private:
    bool safeLatched_;
    unsigned int safeSinceMs_;

    struct HealMemory
    {
        Character* patient;
        Character* medic;
        unsigned int timeMs;
    };
    HealMemory memory_[64];
};
