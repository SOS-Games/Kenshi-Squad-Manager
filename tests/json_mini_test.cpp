#include "config.h"
#include "grade.h"
#include "json_mini.h"
#include "squad_rules.h"

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

namespace
{

int g_failures = 0;

void Expect(bool condition, const char* name)
{
    if (!condition)
    {
        printf("FAIL %s\n", name);
        g_failures += 1;
    }
}

void TestParser()
{
    const char* text = "{\"enabled\": true, \"nested\": { \"enabled\": false, \"n\": 1.5 }, \"enabled\": false}";
    const char* end = text + strlen(text);
    Expect(ksm::IsJsonObject(text, end), "object shape");
    Expect(ksm::ParseObject(text, end), "object walk");

    const char* valueBegin = 0;
    const char* valueEnd = 0;
    Expect(ksm::FindField(text, end, "enabled", &valueBegin, &valueEnd), "first enabled");
    bool enabled = false;
    Expect(ksm::ParseBool(valueBegin, valueEnd, &enabled) && enabled, "first bool wins");

    Expect(ksm::FindField(text, end, "nested", &valueBegin, &valueEnd), "nested span");
    Expect(ksm::ParseObject(valueBegin, valueEnd), "nested object");
    const char* innerBegin = 0;
    const char* innerEnd = 0;
    Expect(ksm::FindField(valueBegin, valueEnd, "enabled", &innerBegin, &innerEnd), "nested enabled");
    bool nested = true;
    Expect(ksm::ParseBool(innerBegin, innerEnd, &nested) && !nested, "nested bool");
    Expect(ksm::FindField(valueBegin, valueEnd, "n", &innerBegin, &innerEnd), "nested number");
    double number = 0.0;
    Expect(ksm::ParseNumber(innerBegin, innerEnd, &number) && number > 1.49 && number < 1.51, "number value");

    const char* junk = "{ not json }";
    Expect(!ksm::ParseObject(junk, junk + strlen(junk)), "reject junk");
    const char* trailing = "{\"enabled\": true} trailing";
    Expect(!ksm::IsJsonObject(trailing, trailing + strlen(trailing)), "reject trailing junk");
}

void TestDefaultsAndOverrides()
{
    PluginConfig config;
    const char* error = 0;
    const char* text =
        "{\n"
        "  \"tick_interval_ms\": 50,\n"
        "  \"debug_logging\": true,\n"
        "  \"_comment\": \"ignored\",\n"
        "  \"combat\": { \"enabled\": false, \"near_death_health_fraction\": 2 },\n"
        "  \"healing\": { \"keep_kits_on_donor\": 0, \"hostile_clear_radius_m\": 12.5 }\n"
        "}";
    Expect(ksm::LoadConfigFromText(text, &config, &error), "partial config loads");
    Expect(config.enabled, "missing enabled stays on");
    Expect(config.debugLogging, "debug flag");
    Expect(config.tickIntervalMs == 100, "tick interval is clamped");
    Expect(!config.combat.enabled, "combat can be disabled");
    Expect(config.combat.skipDowned, "missing combat guard stays on");
    Expect(config.combat.nearDeathHealthFraction == 1.0, "health fraction is clamped");
    Expect(config.healing.keepKitsOnDonor == 0, "donor reserve can be zero");
    Expect(config.healing.hostileClearRadiusM > 12.0 && config.healing.hostileClearRadiusM < 13.0, "radius");
    Expect(config.healing.postCombatCooldownMs == 4000, "missing cooldown stays default");

    Expect(!ksm::LoadConfigFromText("{\"enabled\": 1}", &config, &error), "wrong bool type fails");
    Expect(error && strcmp(error, "enabled") == 0, "wrong bool names the key");
    Expect(!ksm::LoadConfigFromText("[1, 2]", &config, &error), "array is not a config");
}

void TestShippedConfig()
{
#ifdef KSM_TEST_CONFIG_PATH
    PluginConfig config;
    const char* error = 0;
    Expect(ksm::LoadConfigFile(KSM_TEST_CONFIG_PATH, &config, &error), error ? error : "shipped config");
    Expect(config.enabled && config.combat.enabled && config.healing.enabled, "shipped modules on");
    Expect(config.debugLogging, "shipped debug on");
    Expect(config.settingsVersion == 1, "shipped settings version");
    Expect(!config.migratedDebug, "shipped file is not a migration");
    Expect(config.tickIntervalMs == 750, "shipped tick");
    Expect(config.combat.orderReissueMs == 2500, "shipped combat reissue");
    Expect(config.combat.nearDeathHealthFraction > 0.19 && config.combat.nearDeathHealthFraction < 0.21, "shipped health fraction");
    Expect(config.healing.postCombatCooldownMs == 4000, "shipped cooldown");
    Expect(config.healing.hostileClearRadiusM == 45.0, "shipped radius");
    Expect(config.healing.keepKitsOnDonor == 1, "shipped donor reserve");
    Expect(config.healing.shareRobotKits, "shipped robot kits");
    Expect(config.healing.maxOrdersPerTick == 3, "shipped order cap");
    Expect(config.feeding.enabled, "shipped feeding on");
    Expect(config.feeding.hungerThreshold == 220, "shipped hunger");
    Expect(config.feeding.targetFoodCount == 2, "shipped food count");
    Expect(config.feeding.pullFromPackAnimals, "shipped pack feeding");
    Expect(config.feeding.humanDonorReserve == 1, "shipped food reserve");
    Expect(config.feeding.checkIntervalMs == 2000, "shipped feeding interval");
    Expect(config.looting.enabled && config.looting.alwaysLoot, "shipped looting on");
    Expect(config.looting.autoEquipWeapons && config.looting.autoEquipArmor, "shipped auto equip");
    Expect(config.looting.stockpileToPackAnimals && config.looting.stockpileAlwaysLoot, "shipped stockpile");
    Expect(config.looting.minStockpileGrade == 2, "shipped grade");
    Expect(config.looting.minArmorResistance == 10.0, "shipped armour floor");
    Expect(config.unload.enabled && config.unload.food && config.unload.gear, "shipped unload on");
    Expect(!config.unload.allowGeneralFood, "food does not fall back to general storage");
    Expect(config.unload.allowGeneralGear, "gear may use general storage");
    Expect(config.cooking.enabled, "shipped cooking on");
    Expect(config.cooking.targetFoodCount == 5, "shipped cooked food target");
    Expect(config.looting.lootRadiusM == 30, "shipped loot radius");
    Expect(config.looting.checkIntervalMs == 1500, "shipped loot interval");
    Expect(config.looting.alwaysLootIds.empty(), "shipped whitelist empty");
#else
    Expect(false, "test config path was not set");
#endif
}

void TestStringArray()
{
    const char* text = "[\"alpha\", \"b\\\"c\", \"\"]";
    std::vector<std::string> values;
    Expect(ksm::ParseStringArray(text, text + strlen(text), &values), "string array");
    Expect(values.size() == 3, "three strings");
    Expect(values.size() == 3 && values[0] == "alpha", "first string");
    Expect(values.size() == 3 && values[1] == "b\"c", "escaped quote");
    Expect(values.size() == 3 && values[2].empty(), "empty string");

    const char* trailing = "[\"alpha\",]";
    Expect(!ksm::ParseStringArray(trailing, trailing + strlen(trailing), &values), "trailing comma");
    const char* numbers = "[1, 2]";
    Expect(!ksm::ParseStringArray(numbers, numbers + strlen(numbers), &values), "numbers are not strings");
}

void TestFeedingLootingConfig()
{
    PluginConfig config;
    const char* error = 0;
    const char* text =
        "{\n"
        "  \"feeding\": { \"hunger_threshold\": 900, \"target_food_count\": 0, \"human_donor_reserve\": 4, \"enabled\": false },\n"
        "  \"looting\": {\n"
        "    \"min_stockpile_grade\": 9,\n"
        "    \"loot_radius_m\": 0,\n"
        "    \"always_loot_ids\": [\"pearls\", \"teeth\", \"pearls\", \"\"],\n"
        "    \"auto_equip_weapons\": false\n"
        "  }\n"
        "}";
    Expect(ksm::LoadConfigFromText(text, &config, &error), "phase 2 partial");
    Expect(!config.feeding.enabled, "feeding can be disabled");
    Expect(config.feeding.hungerThreshold == 300, "hunger is clamped");
    Expect(config.feeding.targetFoodCount == 1, "food count is clamped");
    Expect(config.feeding.humanDonorReserve == 4, "donor reserve");
    Expect(config.feeding.pullFromSquad, "missing pull flag stays on");
    Expect(!config.looting.autoEquipWeapons, "weapon equip can be disabled");
    Expect(config.looting.autoEquipArmor, "missing armour flag stays on");
    Expect(config.looting.minStockpileGrade == 5, "grade is clamped");
    Expect(config.looting.lootRadiusM == 1, "radius is clamped");
    Expect(config.looting.alwaysLootIds.size() == 2, "ids are unique and empty is dropped");
    Expect(ksm::WhitelistContains(config.looting.alwaysLootIds, "pearls"), "pearls kept");
    Expect(ksm::WhitelistContains(config.looting.alwaysLootIds, "teeth"), "teeth kept");
    Expect(!ksm::WhitelistContains(config.looting.alwaysLootIds, "raw"), "missing id");

    Expect(!ksm::LoadConfigFromText("{\"looting\": { \"always_loot_ids\": {\"nope\": true} }}", &config, &error), "object is not an id list");
    Expect(error && strcmp(error, "always_loot_ids") == 0, "bad id list names the key");

    PluginConfig round;
    ksm::ApplyDefaultConfig(&round);
    round.looting.alwaysLootIds.push_back(std::string("hide-id"));
    round.looting.alwaysLootIds.push_back(std::string("meat-id"));
    round.feeding.hungerThreshold = 180;
    round.debugLogging = true;
    const char* path = "ksm-config-roundtrip.json";
    Expect(ksm::SaveConfigFile(path, round), "save config");
    PluginConfig loaded;
    Expect(ksm::LoadConfigFile(path, &loaded, &error), error ? error : "reload saved config");
    Expect(loaded.debugLogging, "saved debug");
    Expect(loaded.settingsVersion == 1, "save writes a settings version");
    Expect(!loaded.migratedDebug, "a versioned save is not migrated");
    Expect(loaded.feeding.hungerThreshold == 180, "saved hunger");
    Expect(loaded.looting.alwaysLootIds.size() == 2, "saved two ids");
    Expect(ksm::WhitelistContains(loaded.looting.alwaysLootIds, "hide-id"), "saved hide id");
    Expect(ksm::WhitelistContains(loaded.looting.alwaysLootIds, "meat-id"), "saved meat id");
    Expect(loaded.combat.orderReissueMs == 2500, "save keeps combat defaults");
    Expect(loaded.looting.minArmorResistance == 10.0, "save keeps armour floor");
    Expect(loaded.unload.enabled && loaded.unload.food && loaded.unload.gear, "save keeps unload");
    Expect(!loaded.unload.allowGeneralFood && loaded.unload.allowGeneralGear, "save keeps storage fallback");
    Expect(loaded.cooking.enabled && loaded.cooking.targetFoodCount == 5, "save keeps cooking");
    FILE* saved = fopen(path, "rb");
    Expect(saved != 0, "saved file can be opened");
    if (saved)
    {
        char raw[8192];
        size_t n = fread(raw, 1, sizeof(raw) - 1, saved);
        fclose(saved);
        raw[n] = 0;
        Expect(strstr(raw, "\"always_loot_ids\": [") != 0, "saved file writes the always_loot_ids key");
        Expect(strstr(raw, "hide-id") != 0 && strstr(raw, "meat-id") != 0, "saved file contains both clicked ids");
    }
    remove(path);

    std::vector<std::string> picked;
    picked.push_back(std::string("hide-id"));
    picked.push_back(std::string("meat-id"));
    const char* lootPath = "always-loot-roundtrip.json";
    Expect(ksm::SaveWhitelistFile(lootPath, picked), "save always-loot.json");
    std::vector<std::string> lootIds;
    Expect(ksm::LoadWhitelistFile(lootPath, &lootIds, &error), error ? error : "reload always-loot.json");
    Expect(lootIds.size() == 2, "always-loot.json has two ids");
    Expect(ksm::WhitelistContains(lootIds, "hide-id") && ksm::WhitelistContains(lootIds, "meat-id"), "always-loot.json round-trips both ids");
    FILE* lootFile = fopen(lootPath, "rb");
    Expect(lootFile != 0, "always-loot.json can be opened");
    if (lootFile)
    {
        char raw[1024];
        size_t n = fread(raw, 1, sizeof(raw) - 1, lootFile);
        fclose(lootFile);
        raw[n] = 0;
        Expect(strstr(raw, "\"always_loot_ids\": [") != 0, "always-loot.json uses the always_loot_ids key");
    }
    PluginConfig wiped;
    Expect(ksm::LoadConfigFromText("{\"looting\": {\"enabled\": true}}", &wiped, &error), "a settings file without the list loads");
    Expect(wiped.looting.alwaysLootIds.empty(), "a settings rewrite without the key does not invent ids");
    remove(lootPath);

    const char* legacy =
        "{\n"
        "  \"looting\": {\n"
        "    \"always_loot_ids\": [],\n"
        "    \"alwaysLootIds\": [\"raw-meat-id\", \"raw-meat-id\"]\n"
        "  }\n"
        "}";
    PluginConfig migrated;
    Expect(ksm::LoadConfigFromText(legacy, &migrated, &error), "legacy whitelist loads");
    Expect(migrated.looting.alwaysLootIds.size() == 1, "legacy id is kept once");
    Expect(ksm::WhitelistContains(migrated.looting.alwaysLootIds, "raw-meat-id"), "legacy raw meat id");

    const char* currentWins =
        "{\n"
        "  \"looting\": {\n"
        "    \"always_loot_ids\": [\"hide-id\"],\n"
        "    \"alwaysLootIds\": [\"raw-meat-id\"]\n"
        "  }\n"
        "}";
    PluginConfig current;
    Expect(ksm::LoadConfigFromText(currentWins, &current, &error), "current whitelist loads");
    Expect(ksm::WhitelistContains(current.looting.alwaysLootIds, "hide-id"), "snake_case id wins");
    Expect(!ksm::WhitelistContains(current.looting.alwaysLootIds, "raw-meat-id"), "legacy id is not mixed in");

    PluginConfig floor;
    Expect(ksm::LoadConfigFromText("{\"looting\": {\"min_armor_resistance\": 250}}", &floor, &error), "load armour floor");
    Expect(floor.looting.minArmorResistance == 100.0, "armour floor clamps high");
    Expect(ksm::LoadConfigFromText("{\"unload\": {\"enabled\": false, \"food\": false}}", &floor, &error), "load unload");
    Expect(!floor.unload.enabled && !floor.unload.food && floor.unload.gear, "unload toggles load and the missing one stays on");
    Expect(floor.cooking.enabled && floor.cooking.targetFoodCount == 5, "missing cooking settings stay on");
    Expect(ksm::LoadConfigFromText("{\"cooking\": {\"enabled\": false, \"target_food_count\": 99}}", &floor, &error), "load cooking");
    Expect(!floor.cooking.enabled && floor.cooking.targetFoodCount == 30, "cooking target clamps high");
}

void TestGradeBands()
{
    Expect(ksm::GradeFloor(0) == 0, "prototype floor");
    Expect(ksm::GradeFloor(1) == 16, "shoddy floor");
    Expect(ksm::GradeFloor(2) == 36, "standard floor");
    Expect(ksm::GradeFloor(3) == 51, "high floor");
    Expect(ksm::GradeFloor(4) == 66, "specialist floor");
    Expect(ksm::GradeFloor(5) == 81, "masterwork floor");
    Expect(ksm::GradeFloor(-1) == 0, "grade clamps low");
    Expect(ksm::GradeFloor(9) == 81, "grade clamps high");

    Expect(ksm::GradeIndexFromLevel(0) == 0, "level 0 is prototype");
    Expect(ksm::GradeIndexFromLevel(15) == 0, "level 15 is prototype");
    Expect(ksm::GradeIndexFromLevel(16) == 1, "level 16 is shoddy");
    Expect(ksm::GradeIndexFromLevel(35) == 1, "level 35 is shoddy");
    Expect(ksm::GradeIndexFromLevel(36) == 2, "level 36 is standard");
    Expect(ksm::GradeIndexFromLevel(39) == 2, "level 39 is still standard");
    Expect(ksm::GradeIndexFromLevel(50) == 2, "level 50 is standard");
    Expect(ksm::GradeIndexFromLevel(51) == 3, "level 51 is high");
    Expect(ksm::GradeIndexFromLevel(65) == 3, "level 65 is high");
    Expect(ksm::GradeIndexFromLevel(66) == 4, "level 66 is specialist");
    Expect(ksm::GradeIndexFromLevel(80) == 4, "level 80 is specialist");
    Expect(ksm::GradeIndexFromLevel(81) == 5, "level 81 is masterwork");
    Expect(ksm::GradeIndexFromLevel(100) == 5, "level 100 is masterwork");
    Expect(ksm::GradeIndexFromLevel(-1) == -1, "missing level");

    Expect(ksm::LevelMeetsGrade(36, 2), "standard 36 meets standard");
    Expect(ksm::LevelMeetsGrade(39, 2), "standard 39 meets standard");
    Expect(!ksm::LevelMeetsGrade(35, 2), "shoddy does not meet standard");
    Expect(ksm::LevelMeetsGrade(81, 2), "masterwork meets standard");
    Expect(!ksm::LevelMeetsGrade(50, 3), "standard does not meet high");
    Expect(ksm::LevelMeetsGrade(51, 3), "high 51 meets high");
    Expect(!ksm::LevelMeetsGrade(-1, 0), "missing level never meets a grade");
    Expect(strcmp(ksm::GradeName(2), "Standard") == 0, "standard name");
    Expect(strcmp(ksm::GradeName(5), "Masterwork") == 0, "masterwork name");
}

void TestSquadRules()
{
    Expect(ksm::NeedsCookedFood(186.0f, 0, 220, 2), "hunger 186 with no food needs some");
    Expect(!ksm::NeedsCookedFood(220.0f, 0, 220, 2), "hunger at the threshold is not fed");
    Expect(!ksm::NeedsCookedFood(186.0f, 2, 220, 2), "enough food is not restocked");
    Expect(!ksm::NeedsCookedFood(300.0f, 0, 220, 2), "missing hunger is treated as full");
    Expect(ksm::NeedsCookedFood(219.0f, 1, 220, 2), "one short of the target still needs food");

    Expect(ksm::DonorFoodReserve(false, true, 250.0f, 220, 1, 2) == 1, "a full human keeps the reserve");
    Expect(ksm::DonorFoodReserve(false, true, 180.0f, 220, 1, 2) == 1, "a hungry human still keeps only the reserve");
    Expect(ksm::DonorFoodReserve(true, true, 250.0f, 220, 1, 2) == 0, "a full pack animal keeps nothing");
    Expect(ksm::DonorFoodReserve(true, true, 180.0f, 220, 1, 2) == 2, "a hungry pack animal keeps the target");
    Expect(ksm::DonorFoodReserve(false, false, 100.0f, 220, 1, 2) == 1, "a human who does not eat still keeps the reserve");
    Expect(ksm::TaskIsWork(ksm::TASK_OPERATE_MACHINERY), "operating a machine is work");
    Expect(ksm::TaskIsWork(ksm::TASK_DELIVER_RESOURCES), "hauling resources is work");
    Expect(!ksm::TaskIsWork(14), "standing idle is not a job");
    Expect(ksm::BlocksUnload(1, 14), "an assigned job blocks unloading");
    Expect(!ksm::BlocksUnload(0, 14), "idle with no job can be unloaded");
    Expect(ksm::BlocksUnload(0, ksm::TASK_PICKUP), "carrying for a job blocks unloading");
    Expect(!ksm::ShouldUnloadItem(true, false, true, false, true, true), "a worker's raw meat stays");
    Expect(!ksm::ShouldUnloadItem(false, true, true, false, true, true), "cooked food stays on hand");
    Expect(ksm::ShouldUnloadItem(false, false, true, false, true, true), "raw meat from someone without a job is stored");
    Expect(!ksm::ShouldUnloadItem(false, false, false, true, true, false), "gear stays when gear unloading is off");
    Expect(!ksm::FeedingMayTake(true, true), "feeding does not take raw food from a worker");
    Expect(ksm::FeedingMayTake(true, false), "feeding can still share cooked food from a worker");
    Expect(ksm::FeedingMayTake(false, true), "raw food from someone without a job is not a worker meal");
    int cookFood[3] = { 4, 0, 5 };
    int cookRole[3] = { 0, 0, 1 };
    int cookRoom[3] = { 1, 1, 1 };
    Expect(ksm::PickCookRecipient(cookFood, cookRole, cookRoom, 3, 5, false) == 1, "cooked food goes to the member with the least");
    cookFood[0] = 5;
    cookFood[1] = 5;
    Expect(ksm::PickCookRecipient(cookFood, cookRole, cookRoom, 3, 5, false) == -1, "a campfire that is not full stays when everyone has enough");
    Expect(ksm::PickCookRecipient(cookFood, cookRole, cookRoom, 3, 5, true) == 2, "a full campfire overflows onto a pack animal");
    cookRole[2] = 2;
    Expect(ksm::PickCookRecipient(cookFood, cookRole, cookRoom, 3, 5, true) == 2, "a full campfire overflows onto the cook when no pack animal has room");

    Expect(!ksm::ArmorMeetsMinimum(0.0f, 4.0f, 10.0f), "a bandana is under the armour floor");
    Expect(!ksm::ArmorMeetsMinimum(8.0f, 4.0f, 10.0f), "a rag shirt is under the armour floor");
    Expect(!ksm::ArmorMeetsMinimum(12.0f, 6.0f, 10.0f), "a cloth shirt is under the armour floor");
    Expect(ksm::ArmorMeetsMinimum(30.0f, 15.0f, 10.0f), "leather armour clears the floor");
    Expect(ksm::ArmorMeetsMinimum(8.0f, 4.0f, 0.0f), "a floor of 0 keeps every piece");
    Expect(ksm::ArmorMeetsMinimum(-2.0f, 4.0f, 2.0f), "a negative resistance counts as zero");

    Expect(ksm::SpareFoodStacks(5, 0, 0) == 5, "pack food the animal cannot eat is all spare");
    Expect(ksm::SpareFoodStacks(2, 2, 1) == 1, "a human reserve locks one shared piece");
    Expect(ksm::SpareFoodStacks(2, 2, 2) == 0, "keeping two leaves no spare");
    Expect(ksm::SpareFoodStacks(3, 0, 1) == 3, "reserve does not lock food the donor cannot eat");

    Expect(ksm::WeaponSlotToReplace(50, 1, -1, -1, -1, -1) == 0, "empty hands stay empty");
    Expect(ksm::WeaponSlotToReplace(50, 1, 10, 2, -1, -1) == 0, "a different weapon type is not taken");
    Expect(ksm::WeaponSlotToReplace(50, 1, 10, 1, -1, -1) == 1, "a higher primary of the same type replaces it");
    Expect(ksm::WeaponSlotToReplace(50, 1, 50, 1, -1, -1) == 0, "an equal level is not an upgrade");
    Expect(ksm::WeaponSlotToReplace(50, 1, 40, 1, 10, 1) == 2, "both worse replaces the lower secondary");
    Expect(ksm::WeaponSlotToReplace(50, 1, 10, 1, 40, 1) == 1, "both worse replaces the lower primary");
    Expect(ksm::WeaponSlotToReplace(50, 1, 10, 2, 10, 1) == 2, "only the matching secondary is replaced");
    Expect(ksm::WeaponSlotToReplace(-1, 1, 10, 1, -1, -1) == 0, "a missing candidate level is not an upgrade");

    Expect(ksm::ArmorIsUpgrade(-1.0f, 10.0f), "an empty armour slot takes a positive score");
    Expect(!ksm::ArmorIsUpgrade(10.0f, 10.0f), "an equal armour score is not an upgrade");
    Expect(ksm::ArmorIsUpgrade(10.0f, 11.0f), "a higher armour score is an upgrade");
    Expect(!ksm::ArmorIsUpgrade(10.0f, 0.0f), "a zero armour score fills nothing");
    Expect(!ksm::ArmorIsUpgrade(-1.0f, 0.0f), "a zero score does not fill an empty slot");

    Expect(ksm::JudgeTransfer(25, 0, 0, 25, 25) == ksm::TRANSFER_KEPT, "a stack that left one inventory and entered another is kept");
    Expect(ksm::JudgeTransfer(25, 25, 0, 50, 25) == ksm::TRANSFER_KEPT, "a stack that merged into an existing stack is kept");
    Expect(ksm::JudgeTransfer(25, 0, 0, 0, 25) == ksm::TRANSFER_UNCHANGED, "a stack that left and was not stored can be put back once");
    Expect(ksm::JudgeTransfer(25, 0, 25, 0, 25) == ksm::TRANSFER_UNCHANGED, "counts that did not change are not a move");
    Expect(ksm::JudgeTransfer(44, 0, 39, 9, 5) == ksm::TRANSFER_CREATED, "five meat becoming nine is a copy");
    Expect(ksm::JudgeTransfer(4, 1849, 0, 1856, 4) == ksm::TRANSFER_CREATED, "four loot becoming seven is a copy");
    Expect(ksm::JudgeTransfer(25, 0, 0, 49, 25) == ksm::TRANSFER_CREATED, "twenty five meat becoming forty nine is a copy");
    Expect(ksm::JudgeTransfer(25, 25, 0, 75, 25) == ksm::TRANSFER_CREATED, "extra units arriving with a real move are a copy");
    Expect(ksm::JudgeTransfer(25, 0, 25, 25, 25) == ksm::TRANSFER_CREATED, "a source that kept its stack while the destination gained one created items");
    Expect(ksm::JudgeTransfer(25, 0, 23, 5, 5) == ksm::TRANSFER_CREATED, "moving more than the source lost is a copy");
    Expect(ksm::AddedByQuantityCall(25, 25) == 49, "passing the stack size stores 2N-1");
    Expect(ksm::AddedByQuantityCall(5, 5) == 9, "passing five stores nine");
    Expect(ksm::AddedByQuantityCall(4, 4) == 7, "passing four stores seven");
    Expect(ksm::AddedByQuantityCall(7, 7) == 13, "passing seven stores thirteen");
    Expect(ksm::StoredUnitsAfterAdd(25) == 25, "setting the object to one stores the stack");
    Expect(ksm::StoredUnitsAfterAdd(5) == 5, "setting a stack of five stores five");
    Expect(ksm::StoredUnitsAfterAdd(1) == 1, "a single item stays one");
    Expect(ksm::ExcessUnits(25, 49) == 24, "twenty five stored as forty nine leaves twenty four extra");
    Expect(ksm::ExcessUnits(5, 9) == 4, "five stored as nine leaves four extra");
    Expect(ksm::ExcessUnits(25, 25) == 0, "an equal move has no extra");
    Expect(ksm::JudgeTransfer(25, 0, 0, 25, 0) == ksm::TRANSFER_UNCHANGED, "a move of nothing is not a new item");
    Expect(ksm::JudgeTransfer(50, 0, 0, 50, 25) == ksm::TRANSFER_KEPT, "a repack that keeps the same total is not a new item");
    Expect(ksm::JudgeSettled(25, 0, 25, 0, 0, 25, 0, 50, 25) == ksm::TRANSFER_KEPT, "a meat pot whose game count jumps still kept the stack the sections show");
    Expect(ksm::JudgeSettled(25, 0, 25, 0, 0, 50, 0, 50, 25) == ksm::TRANSFER_CREATED, "a section that gained more than the source lost is a copy");
    Expect(ksm::JudgeSettled(25, 25, 25, 25, 0, 25, 0, 25, 25) == ksm::TRANSFER_CREATED, "a section gain with no source drop is a copy");
    Expect(ksm::JudgeSettled(0, 0, 25, 0, 0, 0, 0, 25, 25) == ksm::TRANSFER_KEPT, "a container the section walk cannot see uses the game count");
    Expect(ksm::JudgeSettled(0, 0, 25, 0, 0, 0, 0, 50, 25) == ksm::TRANSFER_CREATED, "a game count that gained more than the source lost is a copy");
    Expect(ksm::JudgeSettled(0, 0, 25, 25, 0, 0, 0, 25, 25) == ksm::TRANSFER_CREATED, "a game count gain with no source drop is a copy");
    Expect(ksm::ChooseStorage(true, true, true, false) == ksm::STORAGE_SPECIALIZED, "a matching box is used");
    Expect(ksm::ChooseStorage(true, false, true, true) == ksm::STORAGE_NONE, "a full matching box is not replaced by general storage");
    Expect(ksm::ChooseStorage(false, false, true, false) == ksm::STORAGE_NONE, "food does not fall back to general storage");
    Expect(ksm::ChooseStorage(false, false, true, true) == ksm::STORAGE_GENERAL, "gear may use general storage when nothing matches");

    PluginConfig oldDebug;
    const char* error = 0;
    Expect(ksm::LoadConfigFromText("{\"debug_logging\": false}", &oldDebug, &error), "old config loads");
    Expect(oldDebug.debugLogging, "debug that was only the old default is turned on");
    Expect(oldDebug.migratedDebug, "that turn-on is marked so the file can be saved once");
    PluginConfig chosenOff;
    Expect(ksm::LoadConfigFromText("{\"debug_logging\": false, \"settings_version\": 1}", &chosenOff, &error), "versioned debug off loads");
    Expect(!chosenOff.debugLogging, "a saved debug off stays off");
    Expect(!chosenOff.migratedDebug, "a versioned file is not migrated again");

    Expect(!ksm::KeepGearAfterTransfer(true, false), "a failed equip is not kept");
    Expect(ksm::KeepGearAfterTransfer(true, true), "a worn piece is kept");
    Expect(ksm::KeepGearAfterTransfer(false, false), "a plain transfer does not need to equip");
}

void TestGradeSettingUpdates()
{
    PluginConfig high;
    const char* error = 0;
    Expect(ksm::LoadConfigFromText("{\"looting\": {\"min_stockpile_grade\": 3}}", &high, &error), "load high grade");
    Expect(high.looting.minStockpileGrade == 3, "saved grade is high");
    PluginConfig standard;
    Expect(ksm::LoadConfigFromText("{\"looting\": {\"min_stockpile_grade\": 2}}", &standard, &error), "load standard grade");
    Expect(standard.looting.minStockpileGrade == 2, "saved grade is standard");
    Expect(ksm::LevelMeetsGrade(39, standard.looting.minStockpileGrade), "reloaded standard keeps level 39");
    Expect(!ksm::LevelMeetsGrade(39, high.looting.minStockpileGrade), "reloaded high still skips level 39");
}

}

int main()
{
    TestParser();
    TestDefaultsAndOverrides();
    TestShippedConfig();
    TestStringArray();
    TestFeedingLootingConfig();
    TestGradeBands();
    TestGradeSettingUpdates();
    TestSquadRules();
    if (g_failures == 0)
    {
        printf("json_mini_test passed\n");
        return 0;
    }
    printf("%d failed\n", g_failures);
    return 1;
}
