#pragma once

#include "module.h"

class FeedingModule : public IModule
{
public:
    FeedingModule();
    virtual const char* id() const;
    virtual void onConfigLoaded(const PluginConfig& config);
    virtual void tick(const TickContext& ctx);

private:
    unsigned int lastCheckMs_;
};
