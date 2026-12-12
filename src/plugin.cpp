#include "msvc_compat.h"

#include "config.h"
#include "log.h"
#include "module.h"
#include "modules/combat.h"
#include "modules/cooking.h"
#include "modules/feeding.h"
#include "modules/healing.h"
#include "modules/looting.h"
#include "modules/unload.h"
#include "runtime.h"
#include "squad.h"

#include <kenshi/GameWorld.h>
#include <kenshi/Globals.h>
#include <kenshi/Kenshi.h>
#include <kenshi/PlayerInterface.h>
#include <core/Functions.h>

#include <windows.h>

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

namespace
{

char g_configPath[MAX_PATH];
char g_lootPath[MAX_PATH];
bool g_lootFromFile = false;
PluginConfig g_config;
bool g_haveConfig = false;
bool g_allowEmptyWhitelist = false;
std::vector<std::string> g_keptWhitelist;
long long g_configStamp = -1;
unsigned int g_lastTickMs = 0;
int g_lastSquadCount = -1;

CombatModule g_combat;
HealingModule g_healing;
FeedingModule g_feeding;
LootingModule g_looting;
UnloadModule g_unload;
CookingModule g_cooking;
IModule* g_modules[6] = { &g_combat, &g_healing, &g_feeding, &g_looting, &g_unload, &g_cooking };
static const int kModuleCount = 6;

typedef void (*UpdateFn)(PlayerInterface*);
UpdateFn g_originalUpdate = 0;

void RememberLootPath();
void OverlayWhitelist(PluginConfig* config);

void RememberConfigPath(HMODULE module)
{
    g_configPath[0] = 0;
    char modulePath[MAX_PATH];
    DWORD length = GetModuleFileNameA(module, modulePath, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
    {
        return;
    }

    int lastSlash = -1;
    for (DWORD i = 0; i < length; ++i)
    {
        if (modulePath[i] == '\\' || modulePath[i] == '/')
        {
            lastSlash = (int)i;
        }
    }
    const char* fileName = "mod-config.json";
    int nameLength = (int)strlen(fileName);
    if (lastSlash < 0 || lastSlash + 1 + nameLength >= MAX_PATH)
    {
        return;
    }
    memcpy(g_configPath, modulePath, (size_t)lastSlash + 1);
    memcpy(g_configPath + lastSlash + 1, fileName, (size_t)nameLength + 1);
    RememberLootPath();
}

void RememberLootPath()
{
    g_lootPath[0] = 0;
    int lastSlash = -1;
    for (int i = 0; g_configPath[i]; ++i)
    {
        if (g_configPath[i] == '\\' || g_configPath[i] == '/')
        {
            lastSlash = i;
        }
    }
    const char* fileName = "always-loot.json";
    int nameLength = (int)strlen(fileName);
    if (lastSlash < 0 || lastSlash + 1 + nameLength >= MAX_PATH)
    {
        return;
    }
    memcpy(g_lootPath, g_configPath, (size_t)lastSlash + 1);
    memcpy(g_lootPath + lastSlash + 1, fileName, (size_t)nameLength + 1);
}

void OverlayWhitelist(PluginConfig* config)
{
    g_lootFromFile = false;
    if (!config || !g_lootPath[0])
    {
        return;
    }
    long long stamp = 0;
    bool exists = false;
    if (!ksm::ConfigStamp(g_lootPath, &stamp, &exists))
    {
        return;
    }
    if (exists)
    {
        std::vector<std::string> ids;
        const char* error = 0;
        if (!ksm::LoadWhitelistFile(g_lootPath, &ids, &error))
        {
            ksm::Logf(ksm::LOG_ERROR, "Always-Loot: could not read %s (%s).", g_lootPath, error ? error : "unknown");
            return;
        }
        config->looting.alwaysLootIds.swap(ids);
        g_lootFromFile = true;
        return;
    }
    if (config->looting.alwaysLootIds.empty())
    {
        return;
    }
    if (ksm::SaveWhitelistFile(g_lootPath, config->looting.alwaysLootIds))
    {
        g_lootFromFile = true;
        ksm::Logf(ksm::LOG_INFO, "Always-Loot: migrated %d ids to %s.", (int)config->looting.alwaysLootIds.size(), g_lootPath);
    }
    else
    {
        ksm::Logf(ksm::LOG_ERROR, "Always-Loot: could not migrate ids to %s.", g_lootPath);
    }
}

void ApplyLoadedConfig(PluginConfig config)
{
    if (!g_allowEmptyWhitelist && config.looting.alwaysLootIds.empty() && g_haveConfig && !g_config.looting.alwaysLootIds.empty())
    {
        config.looting.alwaysLootIds = g_config.looting.alwaysLootIds;
        ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: kept %d saved ids. A settings load listed none.", (int)config.looting.alwaysLootIds.size());
    }
    else if (!g_allowEmptyWhitelist && config.looting.alwaysLootIds.empty() && !g_keptWhitelist.empty())
    {
        config.looting.alwaysLootIds = g_keptWhitelist;
        ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: kept %d saved ids. A settings load listed none.", (int)config.looting.alwaysLootIds.size());
    }
    g_config = config;
    g_keptWhitelist = g_config.looting.alwaysLootIds;
    g_haveConfig = true;
    ksm::SetDebugLogging(g_config.debugLogging);
    for (int i = 0; i < kModuleCount; ++i)
    {
        g_modules[i]->onConfigLoaded(g_config);
    }
    ksm::Logf(ksm::LOG_INFO, "Settings loaded. enabled=%d tick=%dms combat=%d healing=%d feeding=%d looting=%d unload=%d cooking=%d debug=%d.",
        g_config.enabled ? 1 : 0,
        g_config.tickIntervalMs,
        g_config.combat.enabled ? 1 : 0,
        g_config.healing.enabled ? 1 : 0,
        g_config.feeding.enabled ? 1 : 0,
        g_config.looting.enabled ? 1 : 0,
        g_config.unload.enabled ? 1 : 0,
        g_config.cooking.enabled ? 1 : 0,
        g_config.debugLogging ? 1 : 0);
    const char* lootShown = (g_lootFromFile && g_lootPath[0]) ? g_lootPath : (g_configPath[0] ? g_configPath : "(no path)");
    ksm::Logf(ksm::LOG_INFO, "Always-Loot: loaded %d saved items from %s.",
        (int)g_config.looting.alwaysLootIds.size(),
        lootShown);
    if (g_config.migratedDebug && g_configPath[0])
    {
        g_config.settingsVersion = 1;
        if (ksm::SaveConfigFile(g_configPath, g_config))
        {
            g_config.migratedDebug = false;
            ksm::Logf(ksm::LOG_INFO, "Debug logging was off because that used to be the default. It is on now. Turn it off in Mod Config Menu if you want it quiet.");
        }
        else
        {
            ksm::Logf(ksm::LOG_ERROR, "Debug logging was turned on from the old default, but mod-config.json could not be updated.");
        }
    }
}

void ReloadConfig()
{
    long long stamp = 0;
    bool exists = false;
    if (!ksm::ConfigStamp(g_configPath, &stamp, &exists) || stamp == g_configStamp)
    {
        if (!g_haveConfig)
        {
            PluginConfig defaults;
            ksm::ApplyDefaultConfig(&defaults);
            ApplyLoadedConfig(defaults);
            ksm::Logf(ksm::LOG_WARN, "mod-config.json path is not available. Using defaults.");
        }
        return;
    }

    g_configStamp = stamp;
    if (!exists)
    {
        PluginConfig defaults;
        ksm::ApplyDefaultConfig(&defaults);
        OverlayWhitelist(&defaults);
        ApplyLoadedConfig(defaults);
        ksm::Logf(ksm::LOG_WARN, "mod-config.json was not found next to the plugin. Using defaults.");
        return;
    }

    PluginConfig loaded;
    const char* error = 0;
    if (!ksm::LoadConfigFile(g_configPath, &loaded, &error))
    {
        ksm::Logf(ksm::LOG_ERROR, "Could not read mod-config.json (%s). Keeping the previous settings.", error ? error : "unknown");
        if (!g_haveConfig)
        {
            ksm::ApplyDefaultConfig(&loaded);
            ApplyLoadedConfig(loaded);
        }
        return;
    }
    OverlayWhitelist(&loaded);
    ApplyLoadedConfig(loaded);
}

void OnTick(PlayerInterface* player)
{
    ReloadConfig();
    if (!g_config.enabled || !player)
    {
        return;
    }

    unsigned int now = GetTickCount();
    if (g_lastTickMs != 0 && now - g_lastTickMs < (unsigned int)g_config.tickIntervalMs)
    {
        return;
    }
    g_lastTickMs = now;

    if (!ou || ou->isPaused() || ou->isLoadingFromASaveGame())
    {
        return;
    }

    SquadSnapshot squad;
    if (!ksm::BuildSquadSnapshot(player, &squad))
    {
        return;
    }
    if (squad.memberCount != g_lastSquadCount)
    {
        if (g_lastSquadCount < 0)
        {
            ksm::Logf(ksm::LOG_INFO, "Watching the current squad (%d members).", squad.memberCount);
        }
        else
        {
            ksm::Logf(ksm::LOG_DEBUG, "Current squad size is now %d.", squad.memberCount);
        }
        g_lastSquadCount = squad.memberCount;
    }

    TickContext ctx;
    ctx.squad = &squad;
    ctx.config = &g_config;
    ctx.nowMs = now;
    ctx.debug = g_config.debugLogging;
    for (int i = 0; i < kModuleCount; ++i)
    {
        g_modules[i]->tick(ctx);
    }
}

void UpdateHook(PlayerInterface* self)
{
    if (g_originalUpdate)
    {
        g_originalUpdate(self);
    }
    OnTick(self);
}

bool VersionIsSupported()
{
    KenshiLib::BinaryVersion version = KenshiLib::GetKenshiVersion();
    if (version.GetPlatform() == KenshiLib::BinaryVersion::UNKNOWN)
    {
        return false;
    }
    const std::string text = version.GetVersion();
    return text == "1.0.65" || text == "1.0.68";
}

}

namespace ksm
{

PluginConfig* LiveConfig()
{
    return &g_config;
}

const char* ConfigPath()
{
    return g_configPath;
}

void SetConfigPath(const char* path)
{
    g_configPath[0] = 0;
    if (!path || !path[0])
    {
        return;
    }
    size_t length = strlen(path);
    if (length >= MAX_PATH)
    {
        length = MAX_PATH - 1;
    }
    memcpy(g_configPath, path, length);
    g_configPath[length] = 0;
    RememberLootPath();
}

void AllowEmptyWhitelist(bool allow)
{
    g_allowEmptyWhitelist = allow;
}

void CommitLiveConfig()
{
    if (!g_haveConfig)
    {
        return;
    }
    // Opening the always-loot page before the item list is ready must not
    // write an empty selection over ids that are already in the file.
    if (!g_allowEmptyWhitelist && g_config.looting.alwaysLootIds.empty())
    {
        bool restored = false;
        if (g_lootPath[0])
        {
            std::vector<std::string> saved;
            const char* lootError = 0;
            if (LoadWhitelistFile(g_lootPath, &saved, &lootError) && !saved.empty())
            {
                g_config.looting.alwaysLootIds.swap(saved);
                restored = true;
            }
        }
        if (!restored && g_configPath[0])
        {
            PluginConfig disk;
            const char* error = 0;
            if (LoadConfigFile(g_configPath, &disk, &error) && !disk.looting.alwaysLootIds.empty())
            {
                g_config.looting.alwaysLootIds = disk.looting.alwaysLootIds;
                restored = true;
            }
        }
        if (!restored && !g_keptWhitelist.empty())
        {
            g_config.looting.alwaysLootIds = g_keptWhitelist;
            restored = true;
        }
        if (restored)
        {
            Logf(LOG_DEBUG, "Always-Loot: kept %d saved ids. An empty list was not written over them.", (int)g_config.looting.alwaysLootIds.size());
        }
    }
    NormalizeConfig(&g_config);
    if (g_configPath[0] && !SaveConfigFile(g_configPath, g_config))
    {
        Logf(LOG_ERROR, "Could not write mod-config.json.");
    }
    g_keptWhitelist = g_config.looting.alwaysLootIds;
    const char* lootPath = g_lootPath[0] ? g_lootPath : g_configPath;
    int wrote = (int)g_config.looting.alwaysLootIds.size();
    bool savedList = false;
    if (g_lootPath[0])
    {
        savedList = SaveWhitelistFile(g_lootPath, g_config.looting.alwaysLootIds);
    }
    if (lootPath && lootPath[0])
    {
        std::vector<std::string> check;
        const char* checkError = 0;
        int readBack = -1;
        if (g_lootPath[0])
        {
            if (savedList && LoadWhitelistFile(g_lootPath, &check, &checkError))
            {
                readBack = (int)check.size();
            }
        }
        else
        {
            PluginConfig fromConfig;
            if (LoadConfigFile(g_configPath, &fromConfig, &checkError))
            {
                readBack = (int)fromConfig.looting.alwaysLootIds.size();
            }
        }
        if (readBack != wrote)
        {
            Logf(LOG_ERROR, "Always-Loot: wrote %d ids but read back %d from %s.", wrote, readBack, lootPath);
        }
        else
        {
            Logf(LOG_DEBUG, "Always-Loot: wrote %d ids to %s.", wrote, lootPath);
        }
    }
    g_allowEmptyWhitelist = false;
    long long stamp = 0;
    bool exists = false;
    if (ConfigStamp(g_configPath, &stamp, &exists))
    {
        g_configStamp = stamp;
    }
    SetDebugLogging(g_config.debugLogging);
    for (int i = 0; i < kModuleCount; ++i)
    {
        g_modules[i]->onConfigLoaded(g_config);
    }
}

}

extern "C" BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(instance);
        RememberConfigPath(instance);
    }
    return TRUE;
}

__declspec(dllexport) void startPlugin()
{
    ksm::Logf(ksm::LOG_INFO, "Kenshi Squad Manager 0.2.8 loading.");
    if (!VersionIsSupported())
    {
        ksm::Logf(ksm::LOG_ERROR, "This plugin supports Kenshi 1.0.65 and 1.0.68 (Steam or GOG) with RE_Kenshi 0.3.x. It will stay inactive.");
        return;
    }

    ReloadConfig();
    if (KenshiLib::AddHook(KenshiLib::GetRealAddress(&PlayerInterface::updateUT), (void*)&UpdateHook, (void**)&g_originalUpdate) != KenshiLib::SUCCESS)
    {
        ksm::Logf(ksm::LOG_ERROR, "Could not hook the player update. Squad automation will stay inactive.");
        return;
    }
    ksm::Logf(ksm::LOG_INFO, "Watching the selected squad. Combat, healing, feeding, looting, outpost unloading, and campfire collection run on a timer. No hotkeys.");
}
