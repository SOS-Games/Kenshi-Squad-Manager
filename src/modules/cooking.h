#pragma once

#include "module.h"

class CookingModule : public IModule
{
public:
    CookingModule();
    virtual const char* id() const;
    virtual void onConfigLoaded(const PluginConfig& config);
    virtual void tick(const TickContext& ctx);
};
