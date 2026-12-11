#include "msvc_compat.h"

#include "catalog.h"

#include "log.h"

#include <kenshi/Enums.h>
#include <kenshi/GameData.h>
#include <kenshi/GameDataManager.h>
#include <kenshi/GameWorld.h>
#include <kenshi/Globals.h>

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

namespace ksm
{
namespace
{

struct StoredItem
{
    std::string id;
    std::string title;
    std::string label;
};

std::vector<StoredItem> g_items;
std::vector<std::string> g_ids;
int g_sourceCount = -1;
bool g_logged = false;

std::string CopyGame(const std::string& value, size_t cap)
{
    const char* text = value.c_str();
    if (!text || !text[0] || cap == 0)
    {
        return std::string();
    }
    size_t length = 0;
    while (length < 512 && text[length] != 0)
    {
        ++length;
    }
    if (length >= 512)
    {
        return std::string();
    }
    if (length > cap)
    {
        length = cap;
    }
    return std::string(text, length);
}

std::string CleanTitle(const std::string& raw)
{
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size() && out.size() < 160; ++i)
    {
        unsigned char c = (unsigned char)raw[i];
        if (c == '\n' || c == '\r' || c == '\t')
        {
            out.push_back(' ');
        }
        else if (c >= 32)
        {
            out.push_back((char)c);
        }
    }
    size_t start = 0;
    while (start < out.size() && out[start] == ' ')
    {
        ++start;
    }
    size_t end = out.size();
    while (end > start && out[end - 1] == ' ')
    {
        --end;
    }
    if (start > 0 || end < out.size())
    {
        out = out.substr(start, end - start);
    }
    if (out.empty())
    {
        return std::string("Unnamed item");
    }
    return out;
}

bool IsLootType(itemType kind)
{
    return kind == ITEM || kind == WEAPON || kind == ARMOUR || kind == CROSSBOW || kind == LIMB_REPLACEMENT;
}

bool RecordLess(const StoredItem& a, const StoredItem& b)
{
    int cmp = strcmp(a.title.c_str(), b.title.c_str());
    if (cmp != 0)
    {
        return cmp < 0;
    }
    return a.id < b.id;
}

bool ReservedLabel(const std::string& label)
{
    // MCM identifies a row by its caption. These are the static page captions,
    // so an item title that matches one is given a suffix before it is shown.
    static const char* kReserved[] = {
        "General",
        "Enabled",
        "Tick interval",
        "Combat",
        "Combat enabled",
        "Skip downed",
        "Skip unconscious",
        "Skip incapacitated",
        "Skip carriers",
        "Skip near death",
        "Include animals",
        "Restore passive",
        "Near-death blood",
        "Attack order pause",
        "Healing",
        "Healing enabled",
        "Post-combat cooldown",
        "Hostile clear radius",
        "Kits kept on donor",
        "Share robotics kits",
        "Minimum aid score",
        "Max heal orders",
        "Heal order pause",
        "Feeding",
        "Feeding enabled",
        "Hunger threshold",
        "Target food count",
        "Pull from squad",
        "Pull from pack animals",
        "Human donor reserve",
        "Feeding interval",
        "Looting and gear",
        "Looting enabled",
        "Always loot",
        "Auto-equip weapons",
        "Auto-equip armour",
        "Stockpile to pack animals",
        "Stockpile always-loot items",
        "Minimum stockpile grade",
        "Loot radius",
        "Looting interval",
        "Always-loot items",
        "Search",
        "Whitelisted only",
        "Previous page",
        "Next page",
        "Logging",
        "Debug logging"
    };
    for (int i = 0; i < (int)(sizeof(kReserved) / sizeof(kReserved[0])); ++i)
    {
        if (label == kReserved[i])
        {
            return true;
        }
    }
    return false;
}

void AssignLabels()
{
    const int count = (int)g_items.size();
    int index = 0;
    while (index < count)
    {
        int next = index + 1;
        while (next < count && g_items[(size_t)next].title == g_items[(size_t)index].title)
        {
            ++next;
        }
        int group = next - index;
        for (int k = index; k < next; ++k)
        {
            g_items[(size_t)k].label = g_items[(size_t)k].title;
            if (group > 1)
            {
                char suffix[32];
                sprintf(suffix, " (%d)", k - index + 1);
                g_items[(size_t)k].label.append(suffix);
            }
            if (ReservedLabel(g_items[(size_t)k].label))
            {
                g_items[(size_t)k].label.append(" (item)");
            }
        }
        index = next;
    }

    for (int pass = 0; pass < 3; ++pass)
    {
        bool changed = false;
        for (int i = 1; i < count; ++i)
        {
            if (g_items[(size_t)i].label != g_items[(size_t)i - 1].label)
            {
                continue;
            }
            char suffix[32];
            sprintf(suffix, " (%d)", i + 1);
            g_items[(size_t)i].label.append(suffix);
            changed = true;
        }
        if (!changed)
        {
            break;
        }
        std::sort(g_items.begin(), g_items.end(), RecordLess);
    }
}

bool BuildCatalog()
{
    g_items.clear();
    g_ids.clear();
    if (!ou || !ou->initialized)
    {
        g_sourceCount = -1;
        return false;
    }

    typedef ogre_unordered_map<int, GameData*>::type GameDataMap;
    const GameDataMap& all = ou->gamedata._getAllData();
    const int sourceCount = (int)all.size();
    if (sourceCount <= 0)
    {
        g_sourceCount = 0;
        return false;
    }

    GameDataMap::const_iterator it = all.begin();
    GameDataMap::const_iterator end = all.end();
    for (; it != end; ++it)
    {
        GameData* data = it->second;
        if (!data || !data->isValid() || !IsLootType(data->type))
        {
            continue;
        }
        std::string id = CopyGame(data->stringID, 200);
        if (id.empty())
        {
            continue;
        }
        std::string name = CopyGame(data->name, 180);
        if (name == id)
        {
            name.clear();
        }
        StoredItem item;
        item.id = id;
        item.title = CleanTitle(name);
        g_items.push_back(item);
        if (g_items.size() >= 80000)
        {
            break;
        }
    }

    std::sort(g_items.begin(), g_items.end(), RecordLess);
    AssignLabels();
    g_ids.reserve(g_items.size());
    for (size_t i = 0; i < g_items.size(); ++i)
    {
        g_ids.push_back(g_items[i].id);
    }
    std::sort(g_ids.begin(), g_ids.end());
    g_ids.erase(std::unique(g_ids.begin(), g_ids.end()), g_ids.end());
    g_sourceCount = sourceCount;
    if (!g_logged)
    {
        g_logged = true;
        Logf(LOG_INFO, "Loot catalog cached %d item titles.", (int)g_items.size());
    }
    return !g_items.empty();
}

}

bool EnsureItemCatalog()
{
    if (!ou || !ou->initialized)
    {
        return false;
    }
    typedef ogre_unordered_map<int, GameData*>::type GameDataMap;
    const int sourceCount = (int)ou->gamedata._getAllData().size();
    if (sourceCount > 0 && sourceCount == g_sourceCount && !g_items.empty())
    {
        return true;
    }
    return BuildCatalog();
}

int CatalogSize()
{
    return (int)g_items.size();
}

CatalogEntry CatalogAt(int index)
{
    CatalogEntry entry;
    entry.id = 0;
    entry.title = 0;
    entry.label = 0;
    if (index < 0 || index >= (int)g_items.size())
    {
        return entry;
    }
    entry.id = g_items[(size_t)index].id.c_str();
    entry.title = g_items[(size_t)index].title.c_str();
    entry.label = g_items[(size_t)index].label.c_str();
    return entry;
}

bool CatalogHasId(const char* id)
{
    if (!id || !id[0] || g_ids.empty())
    {
        return false;
    }
    int lo = 0;
    int hi = (int)g_ids.size() - 1;
    while (lo <= hi)
    {
        int mid = lo + (hi - lo) / 2;
        int cmp = strcmp(g_ids[(size_t)mid].c_str(), id);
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

int CatalogMissingIds(const char* const* ids, int idCount)
{
    if (!ids || idCount <= 0)
    {
        return 0;
    }
    int missing = 0;
    for (int i = 0; i < idCount; ++i)
    {
        if (!CatalogHasId(ids[i]))
        {
            missing += 1;
        }
    }
    return missing;
}

}
