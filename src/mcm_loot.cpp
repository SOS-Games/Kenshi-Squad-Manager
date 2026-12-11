#include "msvc_compat.h"

#include "mcm_loot.h"

#include "ModConfigMenu.h"
#include "catalog.h"
#include "config.h"
#include "runtime.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include <mygui/MyGUI_Button.h>
#include <mygui/MyGUI_EditBox.h>
#include <mygui/MyGUI_Gui.h>
#include <mygui/MyGUI_ListBox.h>
#include <mygui/MyGUI_TextBox.h>

// Second MCM page. The item picker lives here so the main settings page
// stays a normal list of options. MCM v4 gives this page a custom area;
// older builds get a note and the ids stay in mod-config.json.

namespace
{

static const int kVisibleCap = 400;

MyGUI::Widget* g_parent = 0;
MyGUI::Widget* g_root = 0;
MyGUI::EditBox* g_searchBox = 0;
MyGUI::TextBox* g_availableHeader = 0;
MyGUI::TextBox* g_selectedHeader = 0;
MyGUI::ListBox* g_available = 0;
MyGUI::ListBox* g_selected = 0;
std::vector<std::string> g_availableIds;
std::vector<std::string> g_selectedIds;
std::string g_search;
int g_width = 0;
int g_height = 0;
bool g_frameHooked = false;
bool g_filling = false;
bool g_closing = false;
bool g_dirty = false;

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

int CompareFold(const std::string& a, const std::string& b)
{
    size_t n = a.size() < b.size() ? a.size() : b.size();
    for (size_t i = 0; i < n; ++i)
    {
        unsigned char ca = (unsigned char)Fold(a[i]);
        unsigned char cb = (unsigned char)Fold(b[i]);
        if (ca < cb)
        {
            return -1;
        }
        if (ca > cb)
        {
            return 1;
        }
    }
    if (a.size() < b.size())
    {
        return -1;
    }
    if (a.size() > b.size())
    {
        return 1;
    }
    return 0;
}

struct SelectedRow
{
    std::string title;
    std::string id;
    std::string label;
};

bool SelectedLess(const SelectedRow& a, const SelectedRow& b)
{
    int title = CompareFold(a.title, b.title);
    if (title != 0)
    {
        return title < 0;
    }
    return a.id < b.id;
}

void SetCaption(MyGUI::TextBox* box, const char* text)
{
    if (box && text)
    {
        box->setCaption(text);
    }
}

void ClearList(MyGUI::ListBox* list)
{
    if (list)
    {
        list->removeAllItems();
    }
}

bool AddId(const std::string& id)
{
    if (id.empty())
    {
        return false;
    }
    PluginConfig* config = ksm::LiveConfig();
    if (!config)
    {
        return false;
    }
    if (ksm::WhitelistContains(config->looting.alwaysLootIds, id.c_str()))
    {
        return false;
    }
    config->looting.alwaysLootIds.push_back(id);
    ksm::CommitLiveConfig();
    return true;
}

bool RemoveId(const std::string& id)
{
    PluginConfig* config = ksm::LiveConfig();
    if (!config || id.empty())
    {
        return false;
    }
    std::vector<std::string>& ids = config->looting.alwaysLootIds;
    for (size_t i = 0; i < ids.size(); ++i)
    {
        if (ids[i] == id)
        {
            std::vector<std::string>::iterator it = ids.begin();
            for (size_t step = 0; step < i; ++step)
            {
                ++it;
            }
            ids.erase(it);
            ksm::CommitLiveConfig();
            return true;
        }
    }
    return false;
}

void LookupTitle(const std::string& id, std::string* title, std::string* label)
{
    int count = ksm::CatalogSize();
    for (int i = 0; i < count; ++i)
    {
        ksm::CatalogEntry entry = ksm::CatalogAt(i);
        if (!entry.id || id != entry.id)
        {
            continue;
        }
        if (entry.title && entry.title[0])
        {
            *title = entry.title;
        }
        if (entry.label && entry.label[0])
        {
            *label = entry.label;
        }
        else
        {
            *label = *title;
        }
        return;
    }
    *title = "Not loaded";
    *label = "Not loaded";
}

void FillLists()
{
    if (g_closing || !g_available || !g_selected)
    {
        return;
    }
    g_filling = true;
    bool loaded = ksm::EnsureItemCatalog();
    int catalogCount = loaded ? ksm::CatalogSize() : 0;
    PluginConfig* config = ksm::LiveConfig();

    g_availableIds.clear();
    ClearList(g_available);
    int matched = 0;
    int shown = 0;
    for (int i = 0; i < catalogCount; ++i)
    {
        ksm::CatalogEntry entry = ksm::CatalogAt(i);
        if (!entry.id || !entry.id[0] || !entry.title)
        {
            continue;
        }
        if (config && ksm::WhitelistContains(config->looting.alwaysLootIds, entry.id))
        {
            continue;
        }
        if (!ContainsFold(entry.title, g_search.c_str()))
        {
            continue;
        }
        matched += 1;
        if (shown >= kVisibleCap)
        {
            continue;
        }
        const char* label = (entry.label && entry.label[0]) ? entry.label : entry.title;
        if (!label || !label[0])
        {
            continue;
        }
        g_available->addItem(label);
        g_availableIds.push_back(entry.id);
        shown += 1;
    }

    char line[128];
    if (!loaded || catalogCount <= 0)
    {
        sprintf(line, "Available items (titles are not loaded yet)");
    }
    else if (matched > shown)
    {
        sprintf(line, "Available items (showing %d of %d)", shown, matched);
    }
    else
    {
        sprintf(line, "Available items (%d)", matched);
    }
    SetCaption(g_availableHeader, line);

    std::vector<SelectedRow> rows;
    if (config)
    {
        rows.reserve(config->looting.alwaysLootIds.size());
        for (size_t i = 0; i < config->looting.alwaysLootIds.size(); ++i)
        {
            SelectedRow row;
            row.id = config->looting.alwaysLootIds[i];
            LookupTitle(row.id, &row.title, &row.label);
            rows.push_back(row);
        }
    }
    std::sort(rows.begin(), rows.end(), SelectedLess);

    g_selectedIds.clear();
    ClearList(g_selected);
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const char* label = rows[i].label.empty() ? "Not loaded" : rows[i].label.c_str();
        g_selected->addItem(label);
        g_selectedIds.push_back(rows[i].id);
    }
    sprintf(line, "All selected items (%d)", (int)rows.size());
    SetCaption(g_selectedHeader, line);
    g_filling = false;
}

void OnSearch(MyGUI::EditBox* box)
{
    if (g_filling || g_closing || !box)
    {
        return;
    }
    g_search = box->getOnlyText().asUTF8();
    FillLists();
}

void OnAvailableActivate(MyGUI::ListBox*, size_t index)
{
    if (g_filling || g_closing || index == MyGUI::ITEM_NONE || index >= g_availableIds.size())
    {
        return;
    }
    std::string id = g_availableIds[index];
    if (AddId(id))
    {
        g_dirty = true;
    }
}

void OnSelectedActivate(MyGUI::ListBox*, size_t index)
{
    if (g_filling || g_closing || index == MyGUI::ITEM_NONE || index >= g_selectedIds.size())
    {
        return;
    }
    std::string id = g_selectedIds[index];
    if (RemoveId(id))
    {
        g_dirty = true;
    }
}

void OnAdd(MyGUI::Widget*)
{
    if (g_closing || !g_available)
    {
        return;
    }
    size_t index = g_available->getIndexSelected();
    if (index == MyGUI::ITEM_NONE || index >= g_availableIds.size())
    {
        return;
    }
    std::string id = g_availableIds[index];
    if (AddId(id))
    {
        g_dirty = false;
        FillLists();
    }
}

void OnRemove(MyGUI::Widget*)
{
    if (g_closing || !g_selected)
    {
        return;
    }
    size_t index = g_selected->getIndexSelected();
    if (index == MyGUI::ITEM_NONE || index >= g_selectedIds.size())
    {
        return;
    }
    std::string id = g_selectedIds[index];
    if (RemoveId(id))
    {
        g_dirty = false;
        FillLists();
    }
}

void DestroyWidgets()
{
    g_searchBox = 0;
    g_availableHeader = 0;
    g_selectedHeader = 0;
    g_available = 0;
    g_selected = 0;
    g_availableIds.clear();
    g_selectedIds.clear();
    if (g_root && MyGUI::Gui::getInstancePtr())
    {
        MyGUI::Gui::getInstancePtr()->destroyWidget(g_root);
    }
    g_root = 0;
}

MyGUI::TextBox* MakeLabel(MyGUI::Widget* parent, int left, int top, int width, int height)
{
    MyGUI::TextBox* label = parent->createWidget<MyGUI::TextBox>(
        "Kenshi_TextboxStandardText", left, top, width, height, MyGUI::Align::Default);
    if (label)
    {
        label->setTextAlign(MyGUI::Align::Left | MyGUI::Align::VCenter);
        label->setNeedMouseFocus(false);
    }
    return label;
}

void Build(MyGUI::Widget* parent)
{
    DestroyWidgets();
    if (!parent)
    {
        return;
    }
    int width = parent->getWidth();
    int height = parent->getHeight();
    g_width = width;
    g_height = height;
    if (width < 80 || height < 80)
    {
        return;
    }

    g_root = parent->createWidget<MyGUI::Widget>(
        "PanelEmpty", 0, 0, width, height, MyGUI::Align::Stretch);
    if (!g_root)
    {
        return;
    }

    int pad = 8;
    int gap = 8;
    int searchH = 26;
    int labelH = 22;
    int buttonH = 28;
    int searchLabelW = 72;
    int innerW = width - pad * 2;
    int colW = (innerW - gap) / 2;
    int listTop = pad + searchH + 4 + labelH;
    int listH = height - listTop - gap - buttonH - pad;
    if (colW < 40)
    {
        colW = 40;
    }
    if (listH < 40)
    {
        listH = 40;
    }
    int rightX = pad + colW + gap;

    MyGUI::TextBox* searchLabel = MakeLabel(g_root, pad, pad, searchLabelW, searchH);
    SetCaption(searchLabel, "Search");
    g_searchBox = g_root->createWidget<MyGUI::EditBox>(
        "Kenshi_EditBox", pad + searchLabelW, pad, innerW - searchLabelW, searchH, MyGUI::Align::Default);
    g_availableHeader = MakeLabel(g_root, pad, pad + searchH + 4, colW, labelH);
    g_selectedHeader = MakeLabel(g_root, rightX, pad + searchH + 4, colW, labelH);
    g_available = g_root->createWidget<MyGUI::ListBox>(
        "ListBox", pad, listTop, colW, listH, MyGUI::Align::Default);
    g_selected = g_root->createWidget<MyGUI::ListBox>(
        "ListBox", rightX, listTop, colW, listH, MyGUI::Align::Default);
    MyGUI::Button* add = g_root->createWidget<MyGUI::Button>(
        "Kenshi_Button1Skin", pad, listTop + listH + gap, colW, buttonH, MyGUI::Align::Default);
    MyGUI::Button* remove = g_root->createWidget<MyGUI::Button>(
        "Kenshi_Button1Skin", rightX, listTop + listH + gap, colW, buttonH, MyGUI::Align::Default);

    if (!g_searchBox || !g_available || !g_selected || !add || !remove)
    {
        DestroyWidgets();
        return;
    }

    g_available->setScrollVisible(true);
    g_selected->setScrollVisible(true);
    add->setCaption("Add");
    remove->setCaption("Remove");

    g_searchBox->eventEditTextChange += MyGUI::newDelegate(OnSearch);
    g_available->eventListMouseItemActivate += MyGUI::newDelegate(OnAvailableActivate);
    g_available->eventListSelectAccept += MyGUI::newDelegate(OnAvailableActivate);
    g_selected->eventListMouseItemActivate += MyGUI::newDelegate(OnSelectedActivate);
    g_selected->eventListSelectAccept += MyGUI::newDelegate(OnSelectedActivate);
    add->eventMouseButtonClick += MyGUI::newDelegate(OnAdd);
    remove->eventMouseButtonClick += MyGUI::newDelegate(OnRemove);

    g_filling = true;
    g_searchBox->setOnlyText(g_search);
    g_filling = false;
    FillLists();
}

void OnFrame(float)
{
    if (g_closing || g_filling || !g_parent)
    {
        return;
    }
    int width = g_parent->getWidth();
    int height = g_parent->getHeight();
    if (width != g_width || height != g_height)
    {
        if (width >= 80 && height >= 80)
        {
            Build(g_parent);
        }
        return;
    }
    if (!g_root)
    {
        return;
    }
    if (g_dirty)
    {
        g_dirty = false;
        FillLists();
    }
}

void __cdecl Attach(void*, void* parent)
{
    g_parent = static_cast<MyGUI::Widget*>(parent);
    MyGUI::Gui* gui = MyGUI::Gui::getInstancePtr();
    if (gui && !g_frameHooked)
    {
        gui->eventFrameStart += MyGUI::newDelegate(OnFrame);
        g_frameHooked = true;
    }
    Build(g_parent);
}

void __cdecl Detach(void*)
{
    g_closing = true;
    DestroyWidgets();
    MyGUI::Gui* gui = MyGUI::Gui::getInstancePtr();
    if (gui && g_frameHooked)
    {
        gui->eventFrameStart -= MyGUI::newDelegate(OnFrame);
        g_frameHooked = false;
    }
    g_parent = 0;
    g_dirty = false;
    g_closing = false;
}

}

namespace ksm
{

void DescribeAlwaysLootPage(MCM_Api* api)
{
    if (!api || !api->beginMod || api->version < 3)
    {
        return;
    }
    api->beginMod(api, "KenshiSquadManagerLoot", "Kenshi Squad Manager: Always-Loot", 0, 0);
    if (api->version >= 2 && api->info)
    {
        api->info(api, "Choose items the squad always picks up. The names are the in-game titles.");
    }
    if (api->version >= 4 && api->customArea)
    {
        api->customArea(api, &Attach, &Detach, 0, 90);
    }
    else if (api->section)
    {
        api->section(api, "This page needs Mod Config Menu 4 or newer. Edit always_loot_ids in mod-config.json.");
    }
}

}
