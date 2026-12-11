#pragma once

struct PluginConfig;

namespace ksm
{

PluginConfig* LiveConfig();
const char* ConfigPath();
void SetConfigPath(const char* path);
// Clamp, write mod-config.json, and tell modules the settings changed.
void CommitLiveConfig();
// The always-loot page sets this when the user removes the last saved id.
// Until then, a commit will not replace a saved id list with an empty one.
void AllowEmptyWhitelist(bool allow);

}
