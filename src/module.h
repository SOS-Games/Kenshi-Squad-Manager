#pragma once

struct PluginConfig;
struct SquadSnapshot;

// One automation feature. Phase 2 modules (feeding, looting) implement this
// and are added to the list in plugin.cpp. They only see the squad snapshot
// the core already limited to the player's current squad.
struct TickContext
{
    const SquadSnapshot* squad;
    const PluginConfig* config;
    unsigned int nowMs;
    bool debug;
};

class IModule
{
public:
    virtual ~IModule() {}
    virtual const char* id() const = 0;
    virtual void onConfigLoaded(const PluginConfig& config) = 0;
    virtual void tick(const TickContext& ctx) = 0;
};
