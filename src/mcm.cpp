#include "msvc_compat.h"

#include "ModConfigMenu.h"

#include "catalog.h"
#include "config.h"
#include "log.h"
#include "runtime.h"

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

// Optional Mod Config Menu page. MCM finds MCM_Describe if it is installed.
// The plugin still reads and writes mod-config.json when MCM is absent.
// Callback rows (API v3) and defaultValue (v5) keep the values in memory and
// in that JSON file. The always-loot list (API v6) is rebuilt when the page
// is shown. Previous / Next also rebuild, which is how a new search applies.

namespace
{

static const int kPageSize = 16;

enum Bind
{
    B_ENABLED = 0,
    B_DEBUG,
    B_TICK,
    B_COMBAT,
    B_SKIP_DOWNED,
    B_SKIP_UNCONSCIOUS,
    B_SKIP_INCAPACITATED,
    B_SKIP_CARRIERS,
    B_SKIP_NEAR_DEATH,
    B_INCLUDE_ANIMALS,
    B_RESTORE_PASSIVE,
    B_NEAR_DEATH,
    B_COMBAT_REISSUE,
    B_HEALING,
    B_HEAL_COOLDOWN,
    B_HEAL_RADIUS,
    B_KEEP_KITS,
    B_SHARE_ROBOT,
    B_MIN_AID,
    B_MAX_ORDERS,
    B_HEAL_REISSUE,
    B_FEEDING,
    B_HUNGER,
    B_TARGET_FOOD,
    B_PULL_SQUAD,
    B_PULL_PACK,
    B_HUMAN_RESERVE,
    B_FEED_INTERVAL,
    B_LOOTING,
    B_ALWAYS_LOOT,
    B_AUTO_WEAPONS,
    B_AUTO_ARMOR,
    B_STOCKPILE,
    B_STOCKPILE_LOOT,
    B_GRADE,
    B_LOOT_RADIUS,
    B_LOOT_INTERVAL,
    B_COUNT
};

int g_id[B_COUNT];
bool g_idsReady = false;

char g_search[96];
int g_whitelistOnly = 0;
int g_page = 0;

struct LootRow
{
    std::string id;
    std::string label;
};

LootRow g_rows[kPageSize];

void ReadyIds()
{
    if (g_idsReady)
    {
        return;
    }
    for (int i = 0; i < B_COUNT; ++i)
    {
        g_id[i] = i;
    }
    g_idsReady = true;
}

int BindId(void* ud)
{
    if (!ud)
    {
        return -1;
    }
    return *static_cast<int*>(ud);
}

PluginConfig* Config()
{
    return ksm::LiveConfig();
}

int __cdecl GetBool(void* ud, int* out)
{
    PluginConfig* config = Config();
    if (!config || !out)
    {
        return 1;
    }
    bool value = false;
    switch (BindId(ud))
    {
    case B_ENABLED: value = config->enabled; break;
    case B_DEBUG: value = config->debugLogging; break;
    case B_COMBAT: value = config->combat.enabled; break;
    case B_SKIP_DOWNED: value = config->combat.skipDowned; break;
    case B_SKIP_UNCONSCIOUS: value = config->combat.skipUnconscious; break;
    case B_SKIP_INCAPACITATED: value = config->combat.skipIncapacitated; break;
    case B_SKIP_CARRIERS: value = config->combat.skipCarriers; break;
    case B_SKIP_NEAR_DEATH: value = config->combat.skipNearDeath; break;
    case B_INCLUDE_ANIMALS: value = config->combat.includeAnimals; break;
    case B_RESTORE_PASSIVE: value = config->combat.restorePassiveAfterCombat; break;
    case B_HEALING: value = config->healing.enabled; break;
    case B_SHARE_ROBOT: value = config->healing.shareRobotKits; break;
    case B_FEEDING: value = config->feeding.enabled; break;
    case B_PULL_SQUAD: value = config->feeding.pullFromSquad; break;
    case B_PULL_PACK: value = config->feeding.pullFromPackAnimals; break;
    case B_LOOTING: value = config->looting.enabled; break;
    case B_ALWAYS_LOOT: value = config->looting.alwaysLoot; break;
    case B_AUTO_WEAPONS: value = config->looting.autoEquipWeapons; break;
    case B_AUTO_ARMOR: value = config->looting.autoEquipArmor; break;
    case B_STOCKPILE: value = config->looting.stockpileToPackAnimals; break;
    case B_STOCKPILE_LOOT: value = config->looting.stockpileAlwaysLoot; break;
    default: return 1;
    }
    *out = value ? 1 : 0;
    return 0;
}

int __cdecl SetBool(void* ud, int value, char* err, unsigned errSize)
{
    PluginConfig* config = Config();
    if (!config)
    {
        return 1;
    }
    bool flag = value != 0;
    switch (BindId(ud))
    {
    case B_ENABLED: config->enabled = flag; break;
    case B_DEBUG: config->debugLogging = flag; break;
    case B_COMBAT: config->combat.enabled = flag; break;
    case B_SKIP_DOWNED: config->combat.skipDowned = flag; break;
    case B_SKIP_UNCONSCIOUS: config->combat.skipUnconscious = flag; break;
    case B_SKIP_INCAPACITATED: config->combat.skipIncapacitated = flag; break;
    case B_SKIP_CARRIERS: config->combat.skipCarriers = flag; break;
    case B_SKIP_NEAR_DEATH: config->combat.skipNearDeath = flag; break;
    case B_INCLUDE_ANIMALS: config->combat.includeAnimals = flag; break;
    case B_RESTORE_PASSIVE: config->combat.restorePassiveAfterCombat = flag; break;
    case B_HEALING: config->healing.enabled = flag; break;
    case B_SHARE_ROBOT: config->healing.shareRobotKits = flag; break;
    case B_FEEDING: config->feeding.enabled = flag; break;
    case B_PULL_SQUAD: config->feeding.pullFromSquad = flag; break;
    case B_PULL_PACK: config->feeding.pullFromPackAnimals = flag; break;
    case B_LOOTING: config->looting.enabled = flag; break;
    case B_ALWAYS_LOOT: config->looting.alwaysLoot = flag; break;
    case B_AUTO_WEAPONS: config->looting.autoEquipWeapons = flag; break;
    case B_AUTO_ARMOR: config->looting.autoEquipArmor = flag; break;
    case B_STOCKPILE: config->looting.stockpileToPackAnimals = flag; break;
    case B_STOCKPILE_LOOT: config->looting.stockpileAlwaysLoot = flag; break;
    default:
        if (err && errSize > 0)
        {
            strncpy(err, "Unknown setting", errSize - 1);
            err[errSize - 1] = 0;
        }
        return 1;
    }
    ksm::CommitLiveConfig();
    return 0;
}

int __cdecl GetInt(void* ud, int* out)
{
    PluginConfig* config = Config();
    if (!config || !out)
    {
        return 1;
    }
    switch (BindId(ud))
    {
    case B_TICK: *out = config->tickIntervalMs; break;
    case B_COMBAT_REISSUE: *out = config->combat.orderReissueMs; break;
    case B_HEAL_COOLDOWN: *out = config->healing.postCombatCooldownMs; break;
    case B_KEEP_KITS: *out = config->healing.keepKitsOnDonor; break;
    case B_MAX_ORDERS: *out = config->healing.maxOrdersPerTick; break;
    case B_HEAL_REISSUE: *out = config->healing.orderReissueMs; break;
    case B_HUNGER: *out = config->feeding.hungerThreshold; break;
    case B_TARGET_FOOD: *out = config->feeding.targetFoodCount; break;
    case B_HUMAN_RESERVE: *out = config->feeding.humanDonorReserve; break;
    case B_FEED_INTERVAL: *out = config->feeding.checkIntervalMs; break;
    case B_GRADE: *out = config->looting.minStockpileGrade; break;
    case B_LOOT_RADIUS: *out = config->looting.lootRadiusM; break;
    case B_LOOT_INTERVAL: *out = config->looting.checkIntervalMs; break;
    default: return 1;
    }
    return 0;
}

int __cdecl SetInt(void* ud, int value, char* err, unsigned errSize)
{
    PluginConfig* config = Config();
    if (!config)
    {
        return 1;
    }
    switch (BindId(ud))
    {
    case B_TICK: config->tickIntervalMs = value; break;
    case B_COMBAT_REISSUE: config->combat.orderReissueMs = value; break;
    case B_HEAL_COOLDOWN: config->healing.postCombatCooldownMs = value; break;
    case B_KEEP_KITS: config->healing.keepKitsOnDonor = value; break;
    case B_MAX_ORDERS: config->healing.maxOrdersPerTick = value; break;
    case B_HEAL_REISSUE: config->healing.orderReissueMs = value; break;
    case B_HUNGER: config->feeding.hungerThreshold = value; break;
    case B_TARGET_FOOD: config->feeding.targetFoodCount = value; break;
    case B_HUMAN_RESERVE: config->feeding.humanDonorReserve = value; break;
    case B_FEED_INTERVAL: config->feeding.checkIntervalMs = value; break;
    case B_GRADE: config->looting.minStockpileGrade = value; break;
    case B_LOOT_RADIUS: config->looting.lootRadiusM = value; break;
    case B_LOOT_INTERVAL: config->looting.checkIntervalMs = value; break;
    default:
        if (err && errSize > 0)
        {
            strncpy(err, "Unknown setting", errSize - 1);
            err[errSize - 1] = 0;
        }
        return 1;
    }
    ksm::CommitLiveConfig();
    return 0;
}

int __cdecl GetFloat(void* ud, float* out)
{
    PluginConfig* config = Config();
    if (!config || !out)
    {
        return 1;
    }
    switch (BindId(ud))
    {
    case B_NEAR_DEATH: *out = (float)config->combat.nearDeathHealthFraction; break;
    case B_HEAL_RADIUS: *out = (float)config->healing.hostileClearRadiusM; break;
    case B_MIN_AID: *out = (float)config->healing.minAidScore; break;
    default: return 1;
    }
    return 0;
}

int __cdecl SetFloat(void* ud, float value, char* err, unsigned errSize)
{
    PluginConfig* config = Config();
    if (!config)
    {
        return 1;
    }
    switch (BindId(ud))
    {
    case B_NEAR_DEATH: config->combat.nearDeathHealthFraction = value; break;
    case B_HEAL_RADIUS: config->healing.hostileClearRadiusM = value; break;
    case B_MIN_AID: config->healing.minAidScore = value; break;
    default:
        if (err && errSize > 0)
        {
            strncpy(err, "Unknown setting", errSize - 1);
            err[errSize - 1] = 0;
        }
        return 1;
    }
    ksm::CommitLiveConfig();
    return 0;
}

void AddDefault(MCM_Api* api, const char* value)
{
    if (api && api->version >= 5 && api->defaultValue && value)
    {
        api->defaultValue(api, value);
    }
}

void AddToggle(MCM_Api* api, const char* label, const char* tip, Bind bind, const char* def)
{
    api->toggleFn(api, label, tip, &GetBool, &SetBool, &g_id[bind], 0);
    AddDefault(api, def);
}

void AddInt(MCM_Api* api, const char* label, const char* tip, Bind bind, int minValue, int maxValue, const char* def)
{
    api->integerFn(api, label, tip, &GetInt, &SetInt, &g_id[bind], minValue, maxValue, 0);
    AddDefault(api, def);
}

void AddNumber(MCM_Api* api, const char* label, const char* tip, Bind bind, float minValue, float maxValue, int decimals, const char* def)
{
    api->numberFn(api, label, tip, &GetFloat, &SetFloat, &g_id[bind], minValue, maxValue, decimals, 0);
    AddDefault(api, def);
}

char Fold(char c)
{
    if (c >= 'A' && c <= 'Z')
    {
        return (char)(c - 'A' + 'a');
    }
    return c;
}

bool ContainsFold(const char* hay, const char* needle)
{
    if (!needle || !needle[0])
    {
        return true;
    }
    if (!hay)
    {
        return false;
    }
    for (const char* start = hay; *start; ++start)
    {
        const char* a = start;
        const char* b = needle;
        while (*a && *b && Fold(*a) == Fold(*b))
        {
            ++a;
            ++b;
        }
        if (!*b)
        {
            return true;
        }
    }
    return false;
}

int __cdecl GetSearch(void*, char* out, unsigned outSize)
{
    if (!out || outSize == 0)
    {
        return 1;
    }
    strncpy(out, g_search, outSize - 1);
    out[outSize - 1] = 0;
    return 0;
}

int __cdecl SetSearch(void*, const char* value, char*, unsigned)
{
    g_search[0] = 0;
    if (value)
    {
        strncpy(g_search, value, sizeof(g_search) - 1);
        g_search[sizeof(g_search) - 1] = 0;
    }
    g_page = 0;
    return 0;
}

int __cdecl GetWhitelistOnly(void*, int* out)
{
    if (!out)
    {
        return 1;
    }
    *out = g_whitelistOnly ? 1 : 0;
    return 0;
}

int __cdecl SetWhitelistOnly(void*, int value, char*, unsigned)
{
    g_whitelistOnly = value != 0 ? 1 : 0;
    g_page = 0;
    return 0;
}

int __cdecl PrevPage(void*, char*, unsigned)
{
    if (g_page > 0)
    {
        g_page -= 1;
    }
    return 0;
}

int __cdecl NextPage(void*, char*, unsigned)
{
    g_page += 1;
    return 0;
}

int __cdecl GetLootRow(void* ud, int* out)
{
    LootRow* row = static_cast<LootRow*>(ud);
    PluginConfig* config = Config();
    if (!row || row->id.empty() || !config || !out)
    {
        return 1;
    }
    *out = ksm::WhitelistContains(config->looting.alwaysLootIds, row->id.c_str()) ? 1 : 0;
    return 0;
}

int __cdecl SetLootRow(void* ud, int value, char*, unsigned)
{
    LootRow* row = static_cast<LootRow*>(ud);
    PluginConfig* config = Config();
    if (!row || row->id.empty() || !config)
    {
        return 1;
    }
    std::vector<std::string>& ids = config->looting.alwaysLootIds;
    size_t found = ids.size();
    for (size_t i = 0; i < ids.size(); ++i)
    {
        if (ids[i] == row->id)
        {
            found = i;
            break;
        }
    }
    if (value)
    {
        if (found == ids.size())
        {
            ids.push_back(row->id);
        }
    }
    else if (found < ids.size())
    {
        std::vector<std::string>::iterator it = ids.begin();
        for (size_t i = 0; i < found; ++i)
        {
            ++it;
        }
        ids.erase(it);
    }
    ksm::CommitLiveConfig();
    return 0;
}

void __cdecl BuildLootRows(MCM_Api* api, void*)
{
    if (!api || api->version < 3 || !api->section || !api->toggleFn)
    {
        return;
    }

    bool loaded = ksm::EnsureItemCatalog();
    int catalogCount = loaded ? ksm::CatalogSize() : 0;
    std::vector<int> matches;
    if (catalogCount > 0)
    {
        matches.reserve((size_t)catalogCount);
    }
    PluginConfig* config = Config();
    for (int i = 0; i < catalogCount; ++i)
    {
        ksm::CatalogEntry entry = ksm::CatalogAt(i);
        if (!entry.id || !entry.id[0] || !entry.title)
        {
            continue;
        }
        if (g_whitelistOnly)
        {
            if (!config || !ksm::WhitelistContains(config->looting.alwaysLootIds, entry.id))
            {
                continue;
            }
        }
        if (!ContainsFold(entry.title, g_search))
        {
            continue;
        }
        matches.push_back(i);
    }

    int matchCount = (int)matches.size();
    int pages = matchCount > 0 ? (matchCount + kPageSize - 1) / kPageSize : 1;
    if (g_page >= pages)
    {
        g_page = pages - 1;
    }
    if (g_page < 0)
    {
        g_page = 0;
    }

    int missing = 0;
    if (loaded && config)
    {
        for (size_t i = 0; i < config->looting.alwaysLootIds.size(); ++i)
        {
            if (!ksm::CatalogHasId(config->looting.alwaysLootIds[i].c_str()))
            {
                missing += 1;
            }
        }
    }

    char line[160];
    if (!loaded || catalogCount <= 0)
    {
        sprintf(line, "Item titles are not loaded yet");
    }
    else if (missing > 0)
    {
        sprintf(line, "Page %d / %d (%d items, %d not loaded)", g_page + 1, pages, matchCount, missing);
    }
    else
    {
        sprintf(line, "Page %d / %d (%d items)", g_page + 1, pages, matchCount);
    }
    api->section(api, line);

    if (!loaded || catalogCount <= 0)
    {
        return;
    }

    int start = g_page * kPageSize;
    for (int slot = 0; slot < kPageSize; ++slot)
    {
        int index = start + slot;
        g_rows[slot].id.clear();
        g_rows[slot].label.clear();
        if (index >= matchCount)
        {
            continue;
        }
        ksm::CatalogEntry entry = ksm::CatalogAt(matches[(size_t)index]);
        if (!entry.id || !entry.label || !entry.label[0])
        {
            continue;
        }
        g_rows[slot].id = entry.id;
        g_rows[slot].label = entry.label;
        for (int prev = 0; prev < slot; ++prev)
        {
            if (g_rows[prev].label == g_rows[slot].label)
            {
                g_rows[slot].label.append(" (item)");
                break;
            }
        }
        api->toggleFn(api, g_rows[slot].label.c_str(),
            "Always loot this item. The name is the in-game title.",
            &GetLootRow, &SetLootRow, &g_rows[slot], 0);
        AddDefault(api, "0");
    }
}

}

extern "C" __declspec(dllexport) void MCM_Describe(MCM_Api* api)
{
    if (!api || api->version < 3 || !api->beginMod || !api->section || !api->toggleFn
        || !api->integerFn || !api->numberFn || !api->choiceFn || !api->textFn || !api->action)
    {
        return;
    }
    ReadyIds();

    api->beginMod(api, "KenshiSquadManager", "Kenshi Squad Manager", 0, 0);
    if (api->version >= 2 && api->info)
    {
        api->info(api, "Automates the squad you currently have selected: combat, healing, feeding, and looting. Settings save to mod-config.json.");
    }

    api->section(api, "General");
    AddToggle(api, "Enabled", "Master switch for every module.", B_ENABLED, "1");
    AddInt(api, "Tick interval", "How often the squad is checked, in milliseconds.", B_TICK, 100, 5000, "750");

    api->section(api, "Combat");
    AddToggle(api, "Combat enabled", "Order capable squad members onto hostiles.", B_COMBAT, "1");
    AddToggle(api, "Skip downed", "Do not order downed members to attack.", B_SKIP_DOWNED, "1");
    AddToggle(api, "Skip unconscious", "Do not order unconscious members to attack.", B_SKIP_UNCONSCIOUS, "1");
    AddToggle(api, "Skip incapacitated", "Do not order crippled humanoids, or humanoids with no arm.", B_SKIP_INCAPACITATED, "1");
    AddToggle(api, "Skip carriers", "Do not make someone drop an ally they are carrying.", B_SKIP_CARRIERS, "1");
    AddToggle(api, "Skip near death", "Do not order members who are about to die.", B_SKIP_NEAR_DEATH, "1");
    AddToggle(api, "Include animals", "Animals in the squad can be sent into the fight.", B_INCLUDE_ANIMALS, "1");
    AddToggle(api, "Restore passive", "Turn passive back on after the fight for members this plugin cleared.", B_RESTORE_PASSIVE, "1");
    AddNumber(api, "Near-death blood", "Blood divided by max blood. Members under this are left out of attack orders.", B_NEAR_DEATH, 0.0f, 1.0f, 2, "0.2");
    AddInt(api, "Attack order pause", "Milliseconds before repeating an attack order.", B_COMBAT_REISSUE, 0, 60000, "2500");

    api->section(api, "Healing");
    AddToggle(api, "Healing enabled", "Treat injuries after the fight has been quiet.", B_HEALING, "1");
    AddInt(api, "Post-combat cooldown", "Quiet time, in milliseconds, before the first heal order.", B_HEAL_COOLDOWN, 0, 120000, "4000");
    AddNumber(api, "Hostile clear radius", "A hostile who has not swung still blocks healing inside this distance. 0 blocks on any known hostile.", B_HEAL_RADIUS, 0.0f, 500.0f, 1, "45");
    AddInt(api, "Kits kept on donor", "Leave this many kits with the donor. 0 allows giving away the last kit.", B_KEEP_KITS, 0, 50, "1");
    AddToggle(api, "Share robotics kits", "Use robotics kits for skeletons and robotic injuries.", B_SHARE_ROBOT, "1");
    AddNumber(api, "Minimum aid score", "Kenshi's first-aid score required before a quiet injury is treated.", B_MIN_AID, 0.0f, 100.0f, 3, "0.01");
    AddInt(api, "Max heal orders", "How many new heal orders one tick may issue.", B_MAX_ORDERS, 1, 8, "3");
    AddInt(api, "Heal order pause", "Milliseconds before ordering the same patient again.", B_HEAL_REISSUE, 0, 60000, "3000");

    api->section(api, "Feeding");
    AddToggle(api, "Feeding enabled", "Restock cooked food before hunger reaches the raw-meat line.", B_FEEDING, "1");
    AddInt(api, "Hunger threshold", "Restock when hunger falls below this. 300 is full. Raw meat is eaten near 200.", B_HUNGER, 0, 300, "220");
    AddInt(api, "Target food count", "Cooked food to keep on each character who eats.", B_TARGET_FOOD, 1, 30, "2");
    AddToggle(api, "Pull from squad", "Take cooked food from other squad members, leaving the human reserve.", B_PULL_SQUAD, "1");
    AddToggle(api, "Pull from pack animals", "Take cooked food from pack animals in this squad.", B_PULL_PACK, "1");
    AddInt(api, "Human donor reserve", "Cooked food a human donor keeps. Hungry donors also keep the target count.", B_HUMAN_RESERVE, 0, 30, "1");
    AddInt(api, "Feeding interval", "Milliseconds between feeding checks.", B_FEED_INTERVAL, 100, 60000, "2000");

    api->section(api, "Looting and gear");
    AddToggle(api, "Looting enabled", "Loot and equip for the current squad while it is not in combat.", B_LOOTING, "1");
    AddToggle(api, "Always loot", "Pick up items on the always-loot list.", B_ALWAYS_LOOT, "1");
    AddToggle(api, "Auto-equip weapons", "Replace a weapon only with the same type at a higher grade. Empty hands stay empty.", B_AUTO_WEAPONS, "1");
    AddToggle(api, "Auto-equip armour", "Equip the highest coverage and resistance for each armour slot. Stealth is ignored.", B_AUTO_ARMOR, "1");
    AddToggle(api, "Stockpile to pack animals", "Move spare gear of the chosen grade onto pack animals.", B_STOCKPILE, "1");
    AddToggle(api, "Stockpile always-loot items", "Also move always-loot items onto pack animals.", B_STOCKPILE_LOOT, "1");
    static const int kGrades[6] = { 0, 1, 2, 3, 4, 5 };
    static const char* kGradeLabels[6] = {
        "Prototype", "Shoddy", "Standard", "High", "Specialist", "Masterwork"
    };
    api->choiceFn(api, "Minimum stockpile grade",
        "Unequipped weapons and armour below this grade stay put. Standard is 40 and above.",
        &GetInt, &SetInt, &g_id[B_GRADE], kGrades, kGradeLabels, 6, 0);
    AddDefault(api, "2");
    AddInt(api, "Loot radius", "Metres around a squad member. Downed or dead enemies and loose items inside it can be looted.", B_LOOT_RADIUS, 1, 250, "30");
    AddInt(api, "Looting interval", "Milliseconds between looting checks.", B_LOOT_INTERVAL, 100, 60000, "1500");

    api->section(api, "Always-loot items");
    if (api->version >= 6 && api->rows)
    {
        api->textFn(api, "Search",
            "Filter by the in-game item title. Previous or Next page applies the text.",
            &GetSearch, &SetSearch, 0, 0);
        AddDefault(api, "");
        api->toggleFn(api, "Whitelisted only",
            "Show only items already on the always-loot list. Previous or Next page applies this.",
            &GetWhitelistOnly, &SetWhitelistOnly, 0, 0);
        AddDefault(api, "0");
        api->action(api, "Previous page", "Previous page of item titles. Also applies the search.", &PrevPage, 0, 0);
        api->action(api, "Next page", "Next page of item titles. Also applies the search.", &NextPage, 0, 0);
        api->rows(api, &BuildLootRows, 0);
    }
    else
    {
        api->section(api, "Item list needs a newer Mod Config Menu. Edit always_loot_ids in mod-config.json.");
    }

    api->section(api, "Logging");
    AddToggle(api, "Debug logging", "Extra lines in RE_Kenshi_log.txt.", B_DEBUG, "0");
}
