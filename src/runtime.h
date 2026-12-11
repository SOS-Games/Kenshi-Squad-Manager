#pragma once

struct PluginConfig;

namespace ksm
{

PluginConfig* LiveConfig();
const char* ConfigPath();
void SetConfigPath(const char* path);
// Clamp, write mod-config.json, and tell modules the settings changed.
void CommitLiveConfig();

}
