#include "config.h"

#include "json_mini.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <string>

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
    config->debugLogging = false;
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
    if (size < 0 || size > 262144)
    {
        fclose(file);
        *error = "mod-config.json is empty or larger than 256 KB";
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

}
