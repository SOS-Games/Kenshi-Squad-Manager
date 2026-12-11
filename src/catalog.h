#pragma once

// Cached list of lootable GameData titles for the MCM whitelist.
// stringID is stored for mod-config.json. The label shown in MCM is the
// in-game title (GameData::name), never the string id.

namespace ksm
{

struct CatalogEntry
{
    const char* id;
    const char* title;
    const char* label;
};

// Rebuilds when the loaded gamedata set changes. Pointers in a CatalogEntry
// stay valid until the next rebuild.
bool EnsureItemCatalog();
int CatalogSize();
CatalogEntry CatalogAt(int index);
int CatalogMissingIds(const char* const* ids, int idCount);
bool CatalogHasId(const char* id);

}
