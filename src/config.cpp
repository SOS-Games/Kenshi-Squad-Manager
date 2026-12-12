#include "config.h"

#include "json_mini.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <string>
#include <vector>

namespace ksm
{
namespace
{

int ClampInt(int value, int minValue, int maxValue)
{
    if (value < minValue)
    {
        return minValue;
    }
    if (value > maxValue)
    {
        return maxValue;
    }
    return value;
}

double ClampDouble(double value, double minValue, double maxValue)
{
    if (value < minValue)
    {
        return minValue;
    }
    if (value > maxValue)
    {
        return maxValue;
    }
    return value;
}

bool ReadBool(const char* begin, const char* end, const char* key, bool* dest, const char** error)
{
    const char* valueBegin = 0;
    const char* valueEnd = 0;
    if (!FindField(begin, end, key, &valueBegin, &valueEnd))
    {
        return true;
    }
    if (!ParseBool(valueBegin, valueEnd, dest))
    {
        *error = key;
        return false;
    }
    return true;
}

bool ReadNumber(const char* begin, const char* end, const char* key, double* dest, const char** error)
{
    const char* valueBegin = 0;
    const char* valueEnd = 0;
    if (!FindField(begin, end, key, &valueBegin, &valueEnd))
    {
        return true;
    }
    if (!ParseNumber(valueBegin, valueEnd, dest))
    {
        *error = key;
        return false;
    }
    return true;
}

bool ReadSection(const char* begin, const char* end, const char* key, const char** sectionBegin, const char** sectionEnd, bool* present, const char** error)
{
    *present = false;
    *sectionBegin = 0;
    *sectionEnd = 0;
    const char* valueBegin = 0;
    const char* valueEnd = 0;
    if (!FindField(begin, end, key, &valueBegin, &valueEnd))
    {
        return true;
    }
    if (!ParseObject(valueBegin, valueEnd))
    {
        *error = key;
        return false;
    }
    *present = true;
    *sectionBegin = valueBegin;
    *sectionEnd = valueEnd;
    return true;
}

void ClampConfig(PluginConfig* config)
{
    config->tickIntervalMs = ClampInt(config->tickIntervalMs, 100, 5000);
    config->combat.orderReissueMs = ClampInt(config->combat.orderReissueMs, 0, 60000);
    config->combat.nearDeathHealthFraction = ClampDouble(config->combat.nearDeathHealthFraction, 0.0, 1.0);
    config->healing.postCombatCooldownMs = ClampInt(config->healing.postCombatCooldownMs, 0, 120000);
    config->healing.hostileClearRadiusM = ClampDouble(config->healing.hostileClearRadiusM, 0.0, 500.0);
    config->healing.keepKitsOnDonor = ClampInt(config->healing.keepKitsOnDonor, 0, 50);
    config->healing.maxOrdersPerTick = ClampInt(config->healing.maxOrdersPerTick, 1, 8);
    config->healing.orderReissueMs = ClampInt(config->healing.orderReissueMs, 0, 60000);
    if (config->healing.minAidScore < 0.0)
    {
        config->healing.minAidScore = 0.0;
    }
    config->feeding.hungerThreshold = ClampInt(config->feeding.hungerThreshold, 0, 300);
    config->feeding.targetFoodCount = ClampInt(config->feeding.targetFoodCount, 1, 30);
    config->feeding.humanDonorReserve = ClampInt(config->feeding.humanDonorReserve, 0, 30);
    config->feeding.checkIntervalMs = ClampInt(config->feeding.checkIntervalMs, 100, 60000);
    config->looting.minStockpileGrade = ClampInt(config->looting.minStockpileGrade, 0, 5);
    config->looting.minArmorResistance = ClampDouble(config->looting.minArmorResistance, 0.0, 100.0);
    config->looting.lootRadiusM = ClampInt(config->looting.lootRadiusM, 1, 250);
    config->looting.checkIntervalMs = ClampInt(config->looting.checkIntervalMs, 100, 60000);
    config->cooking.targetFoodCount = ClampInt(config->cooking.targetFoodCount, 1, 30);

    std::vector<std::string> kept;
    for (size_t i = 0; i < config->looting.alwaysLootIds.size(); ++i)
    {
        const std::string& id = config->looting.alwaysLootIds[i];
        if (id.empty() || id.size() > 200)
        {
            continue;
        }
        bool control = false;
        for (size_t c = 0; c < id.size(); ++c)
        {
            unsigned char ch = (unsigned char)id[c];
            if (ch < 32 || ch == 127)
            {
                control = true;
                break;
            }
        }
        if (!control)
        {
            kept.push_back(id);
        }
    }
    std::sort(kept.begin(), kept.end());
    kept.erase(std::unique(kept.begin(), kept.end()), kept.end());
    config->looting.alwaysLootIds.swap(kept);
}

bool ApplyText(const char* text, PluginConfig* config, const char** error)
{
    if (!text)
    {
        *error = "empty";
        return false;
    }
    if ((unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
    {
        text += 3;
    }

    const char* begin = text;
    const char* end = text + strlen(text);
    if (!IsJsonObject(begin, end) || !ParseObject(begin, end))
    {
        *error = "the file is not a JSON object";
        return false;
    }

    if (!ReadBool(begin, end, "enabled", &config->enabled, error))
    {
        return false;
    }
    if (!ReadBool(begin, end, "debug_logging", &config->debugLogging, error))
    {
        return false;
    }
    const char* versionBegin = 0;
    const char* versionEnd = 0;
    if (!FindField(begin, end, "settings_version", &versionBegin, &versionEnd))
    {
        // 0.2.2 wrote debug_logging false because that was the shipped default.
        // A file that already has settings_version keeps the saved choice.
        if (!config->debugLogging)
        {
            config->debugLogging = true;
            config->migratedDebug = true;
        }
    }
    else
    {
        double version = config->settingsVersion;
        if (!ReadNumber(begin, end, "settings_version", &version, error))
        {
            return false;
        }
        config->settingsVersion = (int)version;
    }
    double tick = config->tickIntervalMs;
    if (!ReadNumber(begin, end, "tick_interval_ms", &tick, error))
    {
        return false;
    }
    config->tickIntervalMs = (int)tick;

    const char* sectionBegin = 0;
    const char* sectionEnd = 0;
    bool present = false;
    if (!ReadSection(begin, end, "combat", &sectionBegin, &sectionEnd, &present, error))
    {
        return false;
    }
    if (present)
    {
        if (!ReadBool(sectionBegin, sectionEnd, "enabled", &config->combat.enabled, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "skip_downed", &config->combat.skipDowned, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "skip_unconscious", &config->combat.skipUnconscious, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "skip_incapacitated", &config->combat.skipIncapacitated, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "skip_carriers", &config->combat.skipCarriers, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "skip_near_death", &config->combat.skipNearDeath, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "include_animals", &config->combat.includeAnimals, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "restore_passive_after_combat", &config->combat.restorePassiveAfterCombat, error))
        {
            return false;
        }
        double fraction = config->combat.nearDeathHealthFraction;
        if (!ReadNumber(sectionBegin, sectionEnd, "near_death_health_fraction", &fraction, error))
        {
            return false;
        }
        config->combat.nearDeathHealthFraction = fraction;
        double reissue = config->combat.orderReissueMs;
        if (!ReadNumber(sectionBegin, sectionEnd, "order_reissue_ms", &reissue, error))
        {
            return false;
        }
        config->combat.orderReissueMs = (int)reissue;
    }

    if (!ReadSection(begin, end, "healing", &sectionBegin, &sectionEnd, &present, error))
    {
        return false;
    }
    if (present)
    {
        if (!ReadBool(sectionBegin, sectionEnd, "enabled", &config->healing.enabled, error))
        {
            return false;
        }
        double number = config->healing.postCombatCooldownMs;
        if (!ReadNumber(sectionBegin, sectionEnd, "post_combat_cooldown_ms", &number, error))
        {
            return false;
        }
        config->healing.postCombatCooldownMs = (int)number;
        number = config->healing.hostileClearRadiusM;
        if (!ReadNumber(sectionBegin, sectionEnd, "hostile_clear_radius_m", &number, error))
        {
            return false;
        }
        config->healing.hostileClearRadiusM = number;
        number = config->healing.keepKitsOnDonor;
        if (!ReadNumber(sectionBegin, sectionEnd, "keep_kits_on_donor", &number, error))
        {
            return false;
        }
        config->healing.keepKitsOnDonor = (int)number;
        if (!ReadBool(sectionBegin, sectionEnd, "share_robot_kits", &config->healing.shareRobotKits, error))
        {
            return false;
        }
        number = config->healing.minAidScore;
        if (!ReadNumber(sectionBegin, sectionEnd, "min_aid_score", &number, error))
        {
            return false;
        }
        config->healing.minAidScore = number;
        number = config->healing.maxOrdersPerTick;
        if (!ReadNumber(sectionBegin, sectionEnd, "max_orders_per_tick", &number, error))
        {
            return false;
        }
        config->healing.maxOrdersPerTick = (int)number;
        number = config->healing.orderReissueMs;
        if (!ReadNumber(sectionBegin, sectionEnd, "order_reissue_ms", &number, error))
        {
            return false;
        }
        config->healing.orderReissueMs = (int)number;
    }

    if (!ReadSection(begin, end, "feeding", &sectionBegin, &sectionEnd, &present, error))
    {
        return false;
    }
    if (present)
    {
        if (!ReadBool(sectionBegin, sectionEnd, "enabled", &config->feeding.enabled, error))
        {
            return false;
        }
        double number = config->feeding.hungerThreshold;
        if (!ReadNumber(sectionBegin, sectionEnd, "hunger_threshold", &number, error))
        {
            return false;
        }
        config->feeding.hungerThreshold = (int)number;
        number = config->feeding.targetFoodCount;
        if (!ReadNumber(sectionBegin, sectionEnd, "target_food_count", &number, error))
        {
            return false;
        }
        config->feeding.targetFoodCount = (int)number;
        if (!ReadBool(sectionBegin, sectionEnd, "pull_from_squad", &config->feeding.pullFromSquad, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "pull_from_pack_animals", &config->feeding.pullFromPackAnimals, error))
        {
            return false;
        }
        number = config->feeding.humanDonorReserve;
        if (!ReadNumber(sectionBegin, sectionEnd, "human_donor_reserve", &number, error))
        {
            return false;
        }
        config->feeding.humanDonorReserve = (int)number;
        number = config->feeding.checkIntervalMs;
        if (!ReadNumber(sectionBegin, sectionEnd, "check_interval_ms", &number, error))
        {
            return false;
        }
        config->feeding.checkIntervalMs = (int)number;
    }

    if (!ReadSection(begin, end, "looting", &sectionBegin, &sectionEnd, &present, error))
    {
        return false;
    }
    if (present)
    {
        if (!ReadBool(sectionBegin, sectionEnd, "enabled", &config->looting.enabled, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "always_loot", &config->looting.alwaysLoot, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "auto_equip_weapons", &config->looting.autoEquipWeapons, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "auto_equip_armor", &config->looting.autoEquipArmor, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "stockpile_to_pack_animals", &config->looting.stockpileToPackAnimals, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "stockpile_always_loot", &config->looting.stockpileAlwaysLoot, error))
        {
            return false;
        }
        double number = config->looting.minStockpileGrade;
        if (!ReadNumber(sectionBegin, sectionEnd, "min_stockpile_grade", &number, error))
        {
            return false;
        }
        config->looting.minStockpileGrade = (int)number;
        number = config->looting.minArmorResistance;
        if (!ReadNumber(sectionBegin, sectionEnd, "min_armor_resistance", &number, error))
        {
            return false;
        }
        config->looting.minArmorResistance = number;
        number = config->looting.lootRadiusM;
        if (!ReadNumber(sectionBegin, sectionEnd, "loot_radius_m", &number, error))
        {
            return false;
        }
        config->looting.lootRadiusM = (int)number;
        number = config->looting.checkIntervalMs;
        if (!ReadNumber(sectionBegin, sectionEnd, "check_interval_ms", &number, error))
        {
            return false;
        }
        config->looting.checkIntervalMs = (int)number;

        const char* listBegin = 0;
        const char* listEnd = 0;
        if (FindField(sectionBegin, sectionEnd, "always_loot_ids", &listBegin, &listEnd))
        {
            if (!ParseStringArray(listBegin, listEnd, &config->looting.alwaysLootIds))
            {
                *error = "always_loot_ids";
                return false;
            }
        }
    }

    // The picker used to be rows on the main page. Some saves still have the
    // ids under alwaysLootIds, inside looting or at the top of the file.
    // An empty always_loot_ids must not hide them. FindField only sees the
    // object it is given, so both places are checked.
    if (config->looting.alwaysLootIds.empty())
    {
        const char* legacyBegin = 0;
        const char* legacyEnd = 0;
        bool foundLegacy = false;
        if (present && sectionBegin && FindField(sectionBegin, sectionEnd, "alwaysLootIds", &legacyBegin, &legacyEnd))
        {
            foundLegacy = true;
        }
        if (!foundLegacy && FindField(begin, end, "alwaysLootIds", &legacyBegin, &legacyEnd))
        {
            foundLegacy = true;
        }
        if (foundLegacy)
        {
            std::vector<std::string> legacy;
            if (ParseStringArray(legacyBegin, legacyEnd, &legacy) && !legacy.empty())
            {
                config->looting.alwaysLootIds.swap(legacy);
            }
        }
    }

    // always-loot.json keeps the list at the top of its own file, so a
    // rewrite of mod-config.json cannot drop it. A nested list already read
    // above wins.
    if (config->looting.alwaysLootIds.empty())
    {
        const char* topBegin = 0;
        const char* topEnd = 0;
        if (FindField(begin, end, "always_loot_ids", &topBegin, &topEnd))
        {
            if (!ParseStringArray(topBegin, topEnd, &config->looting.alwaysLootIds))
            {
                *error = "always_loot_ids";
                return false;
            }
        }
    }

    if (!ReadSection(begin, end, "unload", &sectionBegin, &sectionEnd, &present, error))
    {
        return false;
    }
    if (present)
    {
        if (!ReadBool(sectionBegin, sectionEnd, "enabled", &config->unload.enabled, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "food", &config->unload.food, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "gear", &config->unload.gear, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "allow_general_food", &config->unload.allowGeneralFood, error))
        {
            return false;
        }
        if (!ReadBool(sectionBegin, sectionEnd, "allow_general_gear", &config->unload.allowGeneralGear, error))
        {
            return false;
        }
    }

    if (!ReadSection(begin, end, "cooking", &sectionBegin, &sectionEnd, &present, error))
    {
        return false;
    }
    if (present)
    {
        if (!ReadBool(sectionBegin, sectionEnd, "enabled", &config->cooking.enabled, error))
        {
            return false;
        }
        double number = config->cooking.targetFoodCount;
        if (!ReadNumber(sectionBegin, sectionEnd, "target_food_count", &number, error))
        {
            return false;
        }
        config->cooking.targetFoodCount = (int)number;
    }

    ClampConfig(config);
    return true;
}

}

void ApplyDefaultConfig(PluginConfig* config)
{
    if (!config)
    {
        return;
    }
    config->enabled = true;
    config->debugLogging = true;
    config->settingsVersion = -1;
    config->migratedDebug = false;
    config->tickIntervalMs = 750;

    config->combat.enabled = true;
    config->combat.skipDowned = true;
    config->combat.skipUnconscious = true;
    config->combat.skipIncapacitated = true;
    config->combat.skipCarriers = true;
    config->combat.skipNearDeath = true;
    config->combat.includeAnimals = true;
    config->combat.restorePassiveAfterCombat = true;
    config->combat.nearDeathHealthFraction = 0.2;
    config->combat.orderReissueMs = 2500;

    config->healing.enabled = true;
    config->healing.postCombatCooldownMs = 4000;
    config->healing.hostileClearRadiusM = 45.0;
    config->healing.keepKitsOnDonor = 1;
    config->healing.shareRobotKits = true;
    config->healing.minAidScore = 0.01;
    config->healing.maxOrdersPerTick = 3;
    config->healing.orderReissueMs = 3000;

    config->feeding.enabled = true;
    config->feeding.hungerThreshold = 220;
    config->feeding.targetFoodCount = 2;
    config->feeding.pullFromSquad = true;
    config->feeding.pullFromPackAnimals = true;
    config->feeding.humanDonorReserve = 1;
    config->feeding.checkIntervalMs = 2000;

    config->looting.enabled = true;
    config->looting.alwaysLoot = true;
    config->looting.autoEquipWeapons = true;
    config->looting.autoEquipArmor = true;
    config->looting.stockpileToPackAnimals = true;
    config->looting.stockpileAlwaysLoot = true;
    config->looting.minStockpileGrade = 2;
    config->looting.minArmorResistance = 10.0;
    config->looting.lootRadiusM = 30;
    config->looting.checkIntervalMs = 1500;
    config->looting.alwaysLootIds.clear();

    config->unload.enabled = true;
    config->unload.food = true;
    config->unload.gear = true;
    config->unload.allowGeneralFood = false;
    config->unload.allowGeneralGear = true;

    config->cooking.enabled = true;
    config->cooking.targetFoodCount = 5;
}

bool LoadConfigFromText(const char* text, PluginConfig* config, const char** error)
{
    if (!config)
    {
        if (error)
        {
            *error = "missing config";
        }
        return false;
    }
    const char* localError = 0;
    if (!error)
    {
        error = &localError;
    }
    *error = 0;

    PluginConfig next;
    ApplyDefaultConfig(&next);
    if (!ApplyText(text, &next, error))
    {
        if (*error == 0)
        {
            *error = "could not read settings";
        }
        return false;
    }
    *config = next;
    return true;
}

bool LoadConfigFile(const char* path, PluginConfig* config, const char** error)
{
    const char* localError = 0;
    if (!error)
    {
        error = &localError;
    }
    *error = 0;
    if (!path || !path[0])
    {
        *error = "mod-config.json path is empty";
        return false;
    }

    FILE* file = fopen(path, "rb");
    if (!file)
    {
        *error = "mod-config.json was not found";
        return false;
    }
    if (fseek(file, 0, SEEK_END) != 0)
    {
        fclose(file);
        *error = "could not read mod-config.json";
        return false;
    }
    long size = ftell(file);
    if (size < 0 || size > 1048576)
    {
        fclose(file);
        *error = "mod-config.json is empty or larger than 1 MB";
        return false;
    }
    if (fseek(file, 0, SEEK_SET) != 0)
    {
        fclose(file);
        *error = "could not read mod-config.json";
        return false;
    }

    std::string text;
    text.resize((size_t)size + 1);
    size_t read = fread(&text[0], 1, (size_t)size, file);
    fclose(file);
    if (read != (size_t)size)
    {
        *error = "could not read mod-config.json";
        return false;
    }
    text[(size_t)size] = 0;
    return LoadConfigFromText(text.c_str(), config, error);
}

bool ConfigStamp(const char* path, long long* stamp, bool* exists)
{
    if (!stamp || !exists)
    {
        return false;
    }
    *exists = false;
    *stamp = 0;
    if (!path || !path[0])
    {
        return false;
    }

    struct stat info;
    if (stat(path, &info) != 0)
    {
        return true;
    }
    *exists = true;
    *stamp = ((long long)info.st_mtime * 1000003LL) ^ (long long)info.st_size;
    return true;
}

void NormalizeConfig(PluginConfig* config)
{
    if (!config)
    {
        return;
    }
    ClampConfig(config);
}

void AppendEscaped(std::string* out, const std::string& text)
{
    out->push_back('"');
    for (size_t i = 0; i < text.size(); ++i)
    {
        char c = text[i];
        if (c == '\\' || c == '"')
        {
            out->push_back('\\');
            out->push_back(c);
        }
        else if (c == '\n')
        {
            out->append("\\n");
        }
        else if (c == '\r')
        {
            out->append("\\r");
        }
        else if (c == '\t')
        {
            out->append("\\t");
        }
        else
        {
            out->push_back(c);
        }
    }
    out->push_back('"');
}

void AppendBool(std::string* out, bool value)
{
    out->append(value ? "true" : "false");
}

void AppendInt(std::string* out, int value)
{
    char buf[32];
    sprintf(buf, "%d", value);
    out->append(buf);
}

void AppendNumber(std::string* out, double value)
{
    char buf[64];
    sprintf(buf, "%.4f", value);
    char* dot = strchr(buf, '.');
    if (dot)
    {
        char* end = buf + strlen(buf) - 1;
        while (end > dot && *end == '0')
        {
            *end = 0;
            --end;
        }
        if (end == dot)
        {
            *end = 0;
        }
    }
    out->append(buf);
}

bool WriteTextFile(const char* path, const std::string& text);

bool SaveConfigFile(const char* path, const PluginConfig& config)
{
    if (!path || !path[0])
    {
        return false;
    }

    std::string text;
    text.reserve(4096 + config.looting.alwaysLootIds.size() * 48);
    text.append("{\n");
    text.append("    \"_comment\": \"Kenshi Squad Manager. Edits apply on the next tick. Only the currently selected squad is automated. MCM writes this file.\",\n");
    text.append("    \"enabled\": ");
    AppendBool(&text, config.enabled);
    text.append(",\n    \"debug_logging\": ");
    AppendBool(&text, config.debugLogging);
    text.append(",\n    \"settings_version\": 1");
    text.append(",\n    \"tick_interval_ms\": ");
    AppendInt(&text, config.tickIntervalMs);
    text.append(",\n    \"combat\": {\n");
    text.append("        \"enabled\": ");
    AppendBool(&text, config.combat.enabled);
    text.append(",\n        \"skip_downed\": ");
    AppendBool(&text, config.combat.skipDowned);
    text.append(",\n        \"skip_unconscious\": ");
    AppendBool(&text, config.combat.skipUnconscious);
    text.append(",\n        \"skip_incapacitated\": ");
    AppendBool(&text, config.combat.skipIncapacitated);
    text.append(",\n        \"skip_carriers\": ");
    AppendBool(&text, config.combat.skipCarriers);
    text.append(",\n        \"skip_near_death\": ");
    AppendBool(&text, config.combat.skipNearDeath);
    text.append(",\n        \"include_animals\": ");
    AppendBool(&text, config.combat.includeAnimals);
    text.append(",\n        \"restore_passive_after_combat\": ");
    AppendBool(&text, config.combat.restorePassiveAfterCombat);
    text.append(",\n        \"near_death_health_fraction\": ");
    AppendNumber(&text, config.combat.nearDeathHealthFraction);
    text.append(",\n        \"order_reissue_ms\": ");
    AppendInt(&text, config.combat.orderReissueMs);
    text.append("\n    },\n    \"healing\": {\n");
    text.append("        \"enabled\": ");
    AppendBool(&text, config.healing.enabled);
    text.append(",\n        \"post_combat_cooldown_ms\": ");
    AppendInt(&text, config.healing.postCombatCooldownMs);
    text.append(",\n        \"hostile_clear_radius_m\": ");
    AppendNumber(&text, config.healing.hostileClearRadiusM);
    text.append(",\n        \"keep_kits_on_donor\": ");
    AppendInt(&text, config.healing.keepKitsOnDonor);
    text.append(",\n        \"share_robot_kits\": ");
    AppendBool(&text, config.healing.shareRobotKits);
    text.append(",\n        \"min_aid_score\": ");
    AppendNumber(&text, config.healing.minAidScore);
    text.append(",\n        \"max_orders_per_tick\": ");
    AppendInt(&text, config.healing.maxOrdersPerTick);
    text.append(",\n        \"order_reissue_ms\": ");
    AppendInt(&text, config.healing.orderReissueMs);
    text.append("\n    },\n    \"feeding\": {\n");
    text.append("        \"_comment\": \"Hunger falls from 300 (full). Restock cooked food before the raw-meat line near 200. A human donor keeps human_donor_reserve even when hungry. The hungriest member is fed first.\",\n");
    text.append("        \"enabled\": ");
    AppendBool(&text, config.feeding.enabled);
    text.append(",\n        \"hunger_threshold\": ");
    AppendInt(&text, config.feeding.hungerThreshold);
    text.append(",\n        \"target_food_count\": ");
    AppendInt(&text, config.feeding.targetFoodCount);
    text.append(",\n        \"pull_from_squad\": ");
    AppendBool(&text, config.feeding.pullFromSquad);
    text.append(",\n        \"pull_from_pack_animals\": ");
    AppendBool(&text, config.feeding.pullFromPackAnimals);
    text.append(",\n        \"human_donor_reserve\": ");
    AppendInt(&text, config.feeding.humanDonorReserve);
    text.append(",\n        \"check_interval_ms\": ");
    AppendInt(&text, config.feeding.checkIntervalMs);
    text.append("\n    },\n    \"looting\": {\n");
    text.append("        \"_comment\": \"min_stockpile_grade uses level_0_100 bands: 0 Prototype 0-15, 1 Shoddy 16-35, 2 Standard 36-50, 3 High 51-65, 4 Specialist 66-80, 5 Masterwork 81+. min_armor_resistance is the average of cut and blunt. Armour below it is not stockpiled or auto-equipped. always_loot_ids are GameData stringIDs. alwaysLootIds is read once if the snake_case list is empty.\",\n");
    text.append("        \"enabled\": ");
    AppendBool(&text, config.looting.enabled);
    text.append(",\n        \"always_loot\": ");
    AppendBool(&text, config.looting.alwaysLoot);
    text.append(",\n        \"auto_equip_weapons\": ");
    AppendBool(&text, config.looting.autoEquipWeapons);
    text.append(",\n        \"auto_equip_armor\": ");
    AppendBool(&text, config.looting.autoEquipArmor);
    text.append(",\n        \"stockpile_to_pack_animals\": ");
    AppendBool(&text, config.looting.stockpileToPackAnimals);
    text.append(",\n        \"stockpile_always_loot\": ");
    AppendBool(&text, config.looting.stockpileAlwaysLoot);
    text.append(",\n        \"min_stockpile_grade\": ");
    AppendInt(&text, config.looting.minStockpileGrade);
    text.append(",\n        \"min_armor_resistance\": ");
    AppendNumber(&text, config.looting.minArmorResistance);
    text.append(",\n        \"loot_radius_m\": ");
    AppendInt(&text, config.looting.lootRadiusM);
    text.append(",\n        \"check_interval_ms\": ");
    AppendInt(&text, config.looting.checkIntervalMs);
    text.append(",\n        \"always_loot_ids\": [");
    for (size_t i = 0; i < config.looting.alwaysLootIds.size(); ++i)
    {
        if (i)
        {
            text.append(", ");
        }
        AppendEscaped(&text, config.looting.alwaysLootIds[i]);
    }
    text.append("]\n    },\n    \"unload\": {\n");
    text.append("        \"_comment\": \"Only while the selected squad is inside one of your outposts. Owned houses in NPC towns are not outposts. Equipped gear, cooked food, and healing items stay. Members with a job are left alone.\",\n");
    text.append("        \"enabled\": ");
    AppendBool(&text, config.unload.enabled);
    text.append(",\n        \"food\": ");
    AppendBool(&text, config.unload.food);
    text.append(",\n        \"gear\": ");
    AppendBool(&text, config.unload.gear);
    text.append(",\n        \"allow_general_food\": ");
    AppendBool(&text, config.unload.allowGeneralFood);
    text.append(",\n        \"allow_general_gear\": ");
    AppendBool(&text, config.unload.allowGeneralGear);
    text.append("\n    },\n    \"cooking\": {\n");
    text.append("        \"_comment\": \"Collect finished cooked food from your campfires and stoves into the squad. Raw input and anything still cooking stay on the fire. A full output is emptied so the cook keeps working.\",\n");
    text.append("        \"enabled\": ");
    AppendBool(&text, config.cooking.enabled);
    text.append(",\n        \"target_food_count\": ");
    AppendInt(&text, config.cooking.targetFoodCount);
    text.append("\n    }\n}\n");

    return WriteTextFile(path, text);
}

bool WriteTextFile(const char* path, const std::string& text)
{
    if (!path || !path[0] || text.empty())
    {
        return false;
    }
    std::string tempPath = std::string(path) + ".tmp";
    FILE* file = fopen(tempPath.c_str(), "wb");
    if (!file)
    {
        return false;
    }
    size_t wrote = fwrite(&text[0], 1, text.size(), file);
    int flushed = fflush(file);
    int closed = fclose(file);
    if (flushed != 0 || closed != 0 || wrote != text.size())
    {
        remove(tempPath.c_str());
        return false;
    }
    // Replace the real file in one step. Deleting it first would leave
    // nothing on disk if the game crashes before the new name is in place,
    // and the next launch would load an empty always-loot list.
#ifdef _WIN32
    if (!MoveFileExA(tempPath.c_str(), path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        remove(tempPath.c_str());
        return false;
    }
#else
    if (rename(tempPath.c_str(), path) != 0)
    {
        remove(tempPath.c_str());
        return false;
    }
#endif
    return true;
}

bool SaveWhitelistFile(const char* path, const std::vector<std::string>& ids)
{
    std::string text;
    text.append("{\n    \"always_loot_ids\": [");
    for (size_t i = 0; i < ids.size(); ++i)
    {
        if (i)
        {
            text.append(", ");
        }
        AppendEscaped(&text, ids[i]);
    }
    text.append("]\n}\n");
    return WriteTextFile(path, text);
}

bool LoadWhitelistFile(const char* path, std::vector<std::string>* ids, const char** error)
{
    if (!ids)
    {
        return false;
    }
    ids->clear();
    PluginConfig loaded;
    ApplyDefaultConfig(&loaded);
    if (!LoadConfigFile(path, &loaded, error))
    {
        return false;
    }
    ids->swap(loaded.looting.alwaysLootIds);
    return true;
}

bool WhitelistContains(const std::vector<std::string>& ids, const char* id)
{
    if (!id || !id[0] || ids.empty())
    {
        return false;
    }
    int lo = 0;
    int hi = (int)ids.size() - 1;
    while (lo <= hi)
    {
        int mid = lo + (hi - lo) / 2;
        int cmp = strcmp(ids[(size_t)mid].c_str(), id);
        if (cmp == 0)
        {
            return true;
        }
        if (cmp < 0)
        {
            lo = mid + 1;
        }
        else
        {
            hi = mid - 1;
        }
    }
    return false;
}

}
