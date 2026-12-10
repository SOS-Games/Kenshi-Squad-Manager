#pragma once

#include "module.h"

class LootingModule : public IModule
{
public:
    LootingModule();
    virtual const char* id() const;
    virtual void onConfigLoaded(const PluginConfig& config);
    virtual void tick(const TickContext& ctx);

private:
    unsigned int lastCheckMs_;
    int scanCursor_;
};
