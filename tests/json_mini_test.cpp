#include "config.h"
#include "json_mini.h"

#include <stdio.h>
#include <string.h>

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
    Expect(!config.debugLogging, "shipped debug off");
    Expect(config.tickIntervalMs == 750, "shipped tick");
    Expect(config.combat.orderReissueMs == 2500, "shipped combat reissue");
    Expect(config.combat.nearDeathHealthFraction > 0.19 && config.combat.nearDeathHealthFraction < 0.21, "shipped health fraction");
    Expect(config.healing.postCombatCooldownMs == 4000, "shipped cooldown");
    Expect(config.healing.hostileClearRadiusM == 45.0, "shipped radius");
    Expect(config.healing.keepKitsOnDonor == 1, "shipped donor reserve");
    Expect(config.healing.shareRobotKits, "shipped robot kits");
    Expect(config.healing.maxOrdersPerTick == 3, "shipped order cap");
#else
    Expect(false, "test config path was not set");
#endif
}

}

int main()
{
    TestParser();
    TestDefaultsAndOverrides();
    TestShippedConfig();
    if (g_failures == 0)
    {
        printf("json_mini_test passed\n");
        return 0;
    }
    printf("%d failed\n", g_failures);
    return 1;
}
