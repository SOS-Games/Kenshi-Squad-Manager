#pragma once

// Runtime settings loaded from mod-config.json. Missing keys keep defaults.
// Phase 2 can add another settings struct and a JSON section without changing
// the object walker.

struct CombatSettings
{
    bool enabled;
    bool skipDowned;
    bool skipUnconscious;
    bool skipIncapacitated;
    bool skipCarriers;
    bool skipNearDeath;
    bool includeAnimals;
    bool restorePassiveAfterCombat;
    double nearDeathHealthFraction;
    int orderReissueMs;
};

struct HealingSettings
{
    bool enabled;
    int postCombatCooldownMs;
    double hostileClearRadiusM;
    int keepKitsOnDonor;
    bool shareRobotKits;
    double minAidScore;
    int maxOrdersPerTick;
    int orderReissueMs;
};

struct PluginConfig
{
    bool enabled;
    bool debugLogging;
    int tickIntervalMs;
    CombatSettings combat;
    HealingSettings healing;
};

namespace ksm
{

void ApplyDefaultConfig(PluginConfig* config);
bool LoadConfigFromText(const char* text, PluginConfig* config, const char** error);
bool LoadConfigFile(const char* path, PluginConfig* config, const char** error);
// Combines mtime and size. *exists is false when the file cannot be stat'd.
bool ConfigStamp(const char* path, long long* stamp, bool* exists);

}
