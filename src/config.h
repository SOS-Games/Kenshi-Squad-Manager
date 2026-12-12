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

// minStockpileGrade is an index into Kenshi's level_0_100 bands:
// 0 Prototype (0-15), 1 Shoddy (16-35), 2 Standard (36-50),
// 3 High (51-65), 4 Specialist (66-80), 5 Masterwork (81+).
// Weapons and armour use the same bands. A chosen grade also keeps every
// grade above it.
struct LootingSettings
{
    bool enabled;
    bool alwaysLoot;
    bool autoEquipWeapons;
    bool autoEquipArmor;
    bool stockpileToPackAnimals;
    bool stockpileAlwaysLoot;
    int minStockpileGrade;
    // Average of cut and blunt resistance. Armour below this is not
    // stockpiled and is not auto-equipped, whatever its grade. 0 disables it.
    double minArmorResistance;
    int lootRadiusM;
    int checkIntervalMs;
    std::vector<std::string> alwaysLootIds;
};

// Runs only while the selected squad is inside one of the player's outposts.
// A house owned in an NPC town is not an outpost and is left alone.
struct UnloadSettings
{
    bool enabled;
    bool food;
    bool gear;
    // Food and ingredients use a matching box (meat barrel, foul-raw-meat
    // storage). General storage is used only when no such box exists.
    bool allowGeneralFood;
    // Weapons and armour use general storage when no weapon or armour box
    // accepts that piece.
    bool allowGeneralGear;
};

// Collects finished cooked food from player campfires and stoves into the
// squad. It does not cook, and it does not take raw input.
struct CookingSettings
{
    bool enabled;
    int targetFoodCount;
};

struct PluginConfig
{
    bool enabled;
    bool debugLogging;
    // Written as settings_version. Absent on 0.2.2 files, which saved
    // debug_logging false because that was the default.
    int settingsVersion;
    // True only for this load, when debug was turned on from that old default.
    // Not written to the file.
    bool migratedDebug;
    int tickIntervalMs;
    CombatSettings combat;
    HealingSettings healing;
    FeedingSettings feeding;
    LootingSettings looting;
    UnloadSettings unload;
    CookingSettings cooking;
};

namespace ksm
{

void ApplyDefaultConfig(PluginConfig* config);
void NormalizeConfig(PluginConfig* config);
bool LoadConfigFromText(const char* text, PluginConfig* config, const char** error);
bool LoadConfigFile(const char* path, PluginConfig* config, const char** error);
bool SaveConfigFile(const char* path, const PluginConfig& config);
// always-loot.json, next to mod-config.json. Only this plugin writes it.
bool SaveWhitelistFile(const char* path, const std::vector<std::string>& ids);
bool LoadWhitelistFile(const char* path, std::vector<std::string>* ids, const char** error);
// Combines mtime and size. *exists is false when the file cannot be stat'd.
bool ConfigStamp(const char* path, long long* stamp, bool* exists);

// Sorted unique ids. Binary search, no allocation.
bool WhitelistContains(const std::vector<std::string>& ids, const char* id);

}
