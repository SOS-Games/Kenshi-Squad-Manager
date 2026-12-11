#pragma once

#include "module.h"

class UnloadModule : public IModule
{
public:
    UnloadModule();
    virtual const char* id() const;
    virtual void onConfigLoaded(const PluginConfig& config);
    virtual void tick(const TickContext& ctx);

private:
    unsigned int lastCheckMs_;
    int cursor_;
};
