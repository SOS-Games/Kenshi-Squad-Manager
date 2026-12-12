#include "msvc_compat.h"

#include "ModConfigMenu.h"

#include "config.h"
#include "log.h"
#include "mcm_loot.h"
#include "runtime.h"

#include <string.h>

// Optional Mod Config Menu pages. MCM finds MCM_Describe if it is installed.
// The plugin still reads and writes mod-config.json when MCM is absent.
// Callback rows (API v3) and defaultValue (v5) keep the values in memory and
// in that JSON file. The always-loot picker is a second page.

namespace
{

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
    B_MIN_ARMOR,
    B_LOOT_RADIUS,
    B_LOOT_INTERVAL,
    B_UNLOAD,
    B_UNLOAD_FOOD,
    B_UNLOAD_GEAR,
    B_UNLOAD_GENERAL_FOOD,
    B_COOKING,
    B_COOK_TARGET,
    B_COUNT
};

int g_id[B_COUNT];
bool g_idsReady = false;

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
    case B_UNLOAD: value = config->unload.enabled; break;
    case B_UNLOAD_FOOD: value = config->unload.food; break;
    case B_UNLOAD_GEAR: value = config->unload.gear; break;
    case B_UNLOAD_GENERAL_FOOD: value = config->unload.allowGeneralFood; break;
    case B_COOKING: value = config->cooking.enabled; break;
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
    case B_UNLOAD: config->unload.enabled = flag; break;
    case B_UNLOAD_FOOD: config->unload.food = flag; break;
    case B_UNLOAD_GEAR: config->unload.gear = flag; break;
    case B_UNLOAD_GENERAL_FOOD: config->unload.allowGeneralFood = flag; break;
    case B_COOKING: config->cooking.enabled = flag; break;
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
    case B_COOK_TARGET: *out = config->cooking.targetFoodCount; break;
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
    case B_COOK_TARGET: config->cooking.targetFoodCount = value; break;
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
    case B_MIN_ARMOR: *out = (float)config->looting.minArmorResistance; break;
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
    case B_MIN_ARMOR: config->looting.minArmorResistance = value; break;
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
        api->info(api, "Automates the squad you currently have selected: combat, healing, feeding, looting, unloading at your outposts, and collecting cooked food from campfires. Settings save to mod-config.json.");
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
    AddInt(api, "Human donor reserve", "Cooked food a human donor keeps, including when that donor is hungry. The hungriest member is fed first. A hungrier donor is not stripped.", B_HUMAN_RESERVE, 0, 30, "1");
    AddInt(api, "Feeding interval", "Milliseconds between feeding checks.", B_FEED_INTERVAL, 100, 60000, "2000");

    api->section(api, "Looting and gear");
    AddToggle(api, "Looting enabled", "Loot downed, unconscious, and dead enemies, including while a fight is still going.", B_LOOTING, "1");
    AddToggle(api, "Always loot", "Pick up items chosen on the Kenshi Squad Manager: Always-Loot page.", B_ALWAYS_LOOT, "1");
    AddToggle(api, "Auto-equip weapons", "Replace a weapon only with the same type at a higher grade. Empty hands stay empty.", B_AUTO_WEAPONS, "1");
    AddToggle(api, "Auto-equip armour", "Equip the highest coverage and resistance for each armour slot. Stealth is ignored.", B_AUTO_ARMOR, "1");
    AddToggle(api, "Stockpile to pack animals", "Move spare gear of the chosen grade onto pack animals.", B_STOCKPILE, "1");
    AddToggle(api, "Stockpile always-loot items", "Also move always-loot items onto pack animals.", B_STOCKPILE_LOOT, "1");
    static const int kGrades[6] = { 0, 1, 2, 3, 4, 5 };
    static const char* kGradeLabels[6] = {
        "Prototype", "Shoddy", "Standard", "High", "Specialist", "Masterwork"
    };
    api->choiceFn(api, "Minimum stockpile grade",
        "Spare weapons and armour below this grade stay put. Standard is level 36 through 50. Higher grades are kept too.",
        &GetInt, &SetInt, &g_id[B_GRADE], kGrades, kGradeLabels, 6, 0);
    AddDefault(api, "2");
    AddNumber(api, "Minimum armour resistance", "Average of cut and blunt resistance. Armour below this is never stockpiled or auto-equipped, at any grade. 10 drops bandanas, rag shirts, and cloth shirts. Leather and metal armour stay. 0 keeps every piece. Whitelist items are still picked up.", B_MIN_ARMOR, 0.0f, 100.0f, 1, "10");
    AddInt(api, "Loot radius", "Metres around a squad member. Downed, unconscious, or dead enemies and loose items inside it can be looted.", B_LOOT_RADIUS, 1, 250, "30");
    AddInt(api, "Looting interval", "Milliseconds between looting checks.", B_LOOT_INTERVAL, 100, 60000, "1500");

    api->section(api, "Outpost unloading");
    AddToggle(api, "Unload at outposts", "When this squad is inside one of your outposts, move items into your storage there. Houses you own in NPC towns are left alone.", B_UNLOAD, "1");
    AddToggle(api, "Unload food and ingredients", "Raw meat and crafting ingredients from pack animals and members with no job go into a matching box, such as a meat barrel. Cooked food stays on the squad. Anyone with a job is left alone.", B_UNLOAD_FOOD, "1");
    AddToggle(api, "Unload weapons and armour", "Unequipped weapons and armour go into a matching box, or into general storage when no box accepts them.", B_UNLOAD_GEAR, "1");
    AddToggle(api, "Allow general storage fallback", "Off: food and ingredients stay on the animal unless a matching box accepts them. A full matching box is not a reason to use the camp chest. On: food with no matching box may use general storage. Weapons and armour still use general storage when no weapon or armour box accepts them.", B_UNLOAD_GENERAL_FOOD, "0");

    api->section(api, "Cooking");
    AddToggle(api, "Collect cooked food", "Take finished food from your campfires and stoves and put it on squad members. Raw meat and anything still cooking stay on the fire. A full output is emptied so the cook keeps working.", B_COOKING, "1");
    AddInt(api, "Cooked food target", "Cooked food to keep on each member who eats. Extra from a full campfire goes to a pack animal or the cook.", B_COOK_TARGET, 1, 30, "5");

    api->section(api, "Logging");
    AddToggle(api, "Debug logging", "Extra lines in RE_Kenshi_log.txt.", B_DEBUG, "0");

    ksm::DescribeAlwaysLootPage(api);
}
