#pragma once

// Runtime settings loaded from mod-config.json. Missing keys keep defaults.
// A wrong type keeps the previous settings. MCM writes this file back.

#include <string>
#include <vector>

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

struct FeedingSettings
{
    bool enabled;
    // Kenshi's hunger bar runs from 300 (full) down toward 0. Raw meat is
    // eaten around 200 and the starving label is around 100. Restock when
    // hunger has fallen below this value.
    int hungerThreshold;
    int targetFoodCount;
    bool pullFromSquad;
    bool pullFromPackAnimals;
    int humanDonorReserve;
    int checkIntervalMs;
};

// minStockpileGrade uses Kenshi's level bands:
// 0 Prototype (0), 1 Shoddy (20), 2 Standard (40), 3 High (60),
// 4 Specialist (80), 5 Masterwork (95).
struct LootingSettings
{
    bool enabled;
    bool alwaysLoot;
    bool autoEquipWeapons;
    bool autoEquipArmor;
    bool stockpileToPackAnimals;
    bool stockpileAlwaysLoot;
    int minStockpileGrade;
    int lootRadiusM;
    int checkIntervalMs;
    std::vector<std::string> alwaysLootIds;
};

struct PluginConfig
{
    bool enabled;
    bool debugLogging;
    int tickIntervalMs;
    CombatSettings combat;
    HealingSettings healing;
    FeedingSettings feeding;
    LootingSettings looting;
};

namespace ksm
{

void ApplyDefaultConfig(PluginConfig* config);
void NormalizeConfig(PluginConfig* config);
bool LoadConfigFromText(const char* text, PluginConfig* config, const char** error);
bool LoadConfigFile(const char* path, PluginConfig* config, const char** error);
bool SaveConfigFile(const char* path, const PluginConfig& config);
// Combines mtime and size. *exists is false when the file cannot be stat'd.
bool ConfigStamp(const char* path, long long* stamp, bool* exists);

// Sorted unique ids. Binary search, no allocation.
bool WhitelistContains(const std::vector<std::string>& ids, const char* id);

}
