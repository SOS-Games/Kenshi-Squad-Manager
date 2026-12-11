#include "msvc_compat.h"

#include "mcm_loot.h"

#include "ModConfigMenu.h"
#include "catalog.h"
#include "config.h"
#include "runtime.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include <mygui/MyGUI_Button.h>
#include <mygui/MyGUI_EditBox.h>
#include <mygui/MyGUI_Gui.h>
#include <mygui/MyGUI_ScrollView.h>
#include <mygui/MyGUI_TextBox.h>

// Second MCM page. Kenshi's theme has no working stock "ListBox" (its item
// subwidgets come out at zero height, which is the blank list in the
// screenshot). Rows are Kenshi_Button1Skin buttons in a Kenshi_ScrollViewEmpty,
// the same arrangement Mod Config Menu uses for its own mod list. The custom
// area is a transparent PanelEmpty, so this page paints its own backdrop.

namespace
{

static const int kVisibleCap = 400;
static const int kRowStep = 28;
static const int kRowHeight = 24;

MyGUI::Widget* g_parent = 0;
MyGUI::Widget* g_root = 0;
MyGUI::EditBox* g_searchBox = 0;
MyGUI::TextBox* g_availableHeader = 0;
MyGUI::TextBox* g_selectedHeader = 0;
MyGUI::ScrollView* g_available = 0;
MyGUI::ScrollView* g_selected = 0;
std::vector<MyGUI::Button*> g_availableRows;
std::vector<MyGUI::Button*> g_selectedRows;
std::vector<std::string> g_availableIds;
std::vector<std::string> g_selectedIds;
std::string g_search;
int g_availablePick = -1;
int g_selectedPick = -1;
int g_width = 0;
int g_height = 0;
int g_catalogCount = -1;
int g_raiseFrames = 0;
int g_fillRetries = 0;
bool g_frameHooked = false;
bool g_filling = false;
bool g_closing = false;
bool g_dirty = false;

MyGUI::Colour Ink()
{
    return MyGUI::Colour(0.93f, 0.86f, 0.62f);
}

MyGUI::Colour TitleInk()
{
    return MyGUI::Colour(0.96f, 0.91f, 0.72f);
}

MyGUI::Colour PickInk()
{
    return MyGUI::Colour(1.0f, 0.97f, 0.82f);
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

void ClearRows(std::vector<MyGUI::Button*>* rows)
{
    if (!rows)
    {
        return;
    }
    MyGUI::Gui* gui = MyGUI::Gui::getInstancePtr();
    for (size_t i = rows->size(); i > 0; --i)
    {
        MyGUI::Button* button = (*rows)[i - 1];
        if (button && gui)
        {
            gui->destroyWidget(button);
        }
    }
    rows->clear();
}

void PaintRows(const std::vector<MyGUI::Button*>& rows, int selected)
{
    for (size_t i = 0; i < rows.size(); ++i)
    {
        MyGUI::Button* button = rows[i];
        if (!button)
        {
            continue;
        }
        bool on = (int)i == selected;
        button->setStateSelected(on);
        button->setTextColour(on ? PickInk() : Ink());
    }
}

void OnRow(MyGUI::Widget* sender);

void FinishCanvas(MyGUI::ScrollView* view, int rowCount)
{
    if (!view)
    {
        return;
    }
    int width = view->getWidth();
    if (width < 40)
    {
        width = 40;
    }
    int height = 8 + rowCount * kRowStep;
    int viewH = view->getViewCoord().height;
    if (viewH < 1)
    {
        viewH = view->getHeight();
    }
    if (height < viewH)
    {
        height = viewH;
    }
    view->setCanvasSize(width, height);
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
    ksm::AllowEmptyWhitelist(false);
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
            ksm::AllowEmptyWhitelist(ids.empty());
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

bool AddRow(MyGUI::ScrollView* view, std::vector<MyGUI::Button*>* rows, const char* listName, const char* label)
{
    if (!view || !rows || !listName || !label || !label[0])
    {
        return false;
    }
    int index = (int)rows->size();
    int width = view->getWidth();
    if (width > 28)
    {
        width -= 22;
    }
    if (width < 40)
    {
        width = 40;
    }
    int top = 4 + index * kRowStep;
    MyGUI::Button* button = view->createWidget<MyGUI::Button>(
        "Kenshi_Button1Skin", 2, top, width, kRowHeight, MyGUI::Align::Default);
    if (!button)
    {
        return false;
    }
    button->setCaption(label);
    button->setFontName("Kenshi_PaintedTextFont_Medium");
    button->setTextColour(Ink());
    button->setTextAlign(MyGUI::Align::Left | MyGUI::Align::VCenter);
    button->setNeedKeyFocus(false);
    char indexText[16];
    sprintf(indexText, "%d", index);
    button->setUserString("ksm_row", "1");
    button->setUserString("ksm_list", listName);
    button->setUserString("ksm_index", indexText);
    button->eventMouseButtonClick += MyGUI::newDelegate(OnRow);
    rows->push_back(button);
    return true;
}

void FillLists()
{
    if (g_closing || !g_available || !g_selected)
    {
        return;
    }
    g_filling = true;
    g_availablePick = -1;
    g_selectedPick = -1;
    bool loaded = ksm::EnsureItemCatalog();
    int catalogCount = loaded ? ksm::CatalogSize() : 0;
    PluginConfig* config = ksm::LiveConfig();

    g_availableIds.clear();
    ClearRows(&g_availableRows);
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
        if (!AddRow(g_available, &g_availableRows, "available", label))
        {
            continue;
        }
        g_availableIds.push_back(entry.id);
        shown += 1;
    }
    FinishCanvas(g_available, shown);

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
    ClearRows(&g_selectedRows);
    int selectedShown = 0;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const char* label = rows[i].label.empty() ? "Not loaded" : rows[i].label.c_str();
        if (!AddRow(g_selected, &g_selectedRows, "selected", label))
        {
            continue;
        }
        g_selectedIds.push_back(rows[i].id);
        selectedShown += 1;
    }
    FinishCanvas(g_selected, selectedShown);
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

void OnAdd(MyGUI::Widget*)
{
    if (g_closing || g_availablePick < 0 || g_availablePick >= (int)g_availableIds.size())
    {
        return;
    }
    std::string id = g_availableIds[g_availablePick];
    if (AddId(id))
    {
        g_availablePick = -1;
        g_dirty = true;
    }
}

void OnRemove(MyGUI::Widget*)
{
    if (g_closing || g_selectedPick < 0 || g_selectedPick >= (int)g_selectedIds.size())
    {
        return;
    }
    std::string id = g_selectedIds[g_selectedPick];
    if (RemoveId(id))
    {
        g_selectedPick = -1;
        g_dirty = true;
    }
}

void OnRow(MyGUI::Widget* sender)
{
    if (g_filling || g_closing || !sender)
    {
        return;
    }
    const std::string& list = sender->getUserString("ksm_list");
    int index = atoi(sender->getUserString("ksm_index").c_str());
    bool available = list == "available";
    int* pick = available ? &g_availablePick : &g_selectedPick;
    std::vector<MyGUI::Button*>& rows = available ? g_availableRows : g_selectedRows;
    if (*pick == index)
    {
        if (available)
        {
            OnAdd(0);
        }
        else
        {
            OnRemove(0);
        }
        return;
    }
    *pick = index;
    PaintRows(rows, index);
}

void DestroyWidgets()
{
    g_searchBox = 0;
    g_availableHeader = 0;
    g_selectedHeader = 0;
    g_available = 0;
    g_selected = 0;
    g_availableRows.clear();
    g_selectedRows.clear();
    g_availableIds.clear();
    g_selectedIds.clear();
    g_availablePick = -1;
    g_selectedPick = -1;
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
        label->setFontName("Kenshi_PaintedTextFont_Medium");
        label->setTextColour(TitleInk());
        label->setNeedMouseFocus(false);
    }
    return label;
}

void MakeFrame(MyGUI::Widget* parent, int left, int top, int width, int height)
{
    MyGUI::Widget* border = parent->createWidget<MyGUI::Widget>(
        "WhiteSkin", left, top, width, height, MyGUI::Align::Default);
    if (border)
    {
        border->setColour(MyGUI::Colour(0.45f, 0.36f, 0.24f));
        border->setNeedMouseFocus(false);
    }
    int innerW = width - 4;
    int innerH = height - 4;
    if (innerW < 1)
    {
        innerW = 1;
    }
    if (innerH < 1)
    {
        innerH = 1;
    }
    MyGUI::Widget* well = parent->createWidget<MyGUI::Widget>(
        "WhiteSkin", left + 2, top + 2, innerW, innerH, MyGUI::Align::Default);
    if (well)
    {
        well->setColour(MyGUI::Colour(0.07f, 0.06f, 0.05f));
        well->setNeedMouseFocus(false);
    }
}

void RaiseToFront(MyGUI::Widget* widget)
{
    if (!widget)
    {
        return;
    }
    MyGUI::Widget* parent = widget->getParent();
    if (!parent)
    {
        return;
    }
    // Later siblings paint over earlier ones. RE_Kenshi's settings buttons are
    // created on this pane after the custom area, so the area has to move to
    // the front or those labels show through the selected-items header.
    widget->detachFromWidget();
    widget->attachToWidget(parent);
    widget->setVisible(true);
}

void PrepareScroll(MyGUI::ScrollView* view)
{
    if (!view)
    {
        return;
    }
    view->setVisibleHScroll(false);
    view->setVisibleVScroll(true);
    view->setCanvasAlign(MyGUI::Align::Left | MyGUI::Align::Top);
    int width = view->getWidth();
    int height = view->getHeight();
    if (width < 40)
    {
        width = 40;
    }
    if (height < 40)
    {
        height = 40;
    }
    view->setCanvasSize(width, height);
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
    // Do not remember a size we did not build for. The page is often attached
    // before the pane has a real layout, and latching that size meant the
    // next frames never tried again.
    if (width < 80 || height < 80)
    {
        g_width = 0;
        g_height = 0;
        return;
    }

    g_root = parent->createWidget<MyGUI::Widget>(
        "PanelEmpty", 0, 0, width, height, MyGUI::Align::Stretch);
    if (!g_root)
    {
        return;
    }

    MyGUI::Widget* backdrop = g_root->createWidget<MyGUI::Widget>(
        "WhiteSkin", 0, 0, width, height, MyGUI::Align::Stretch);
    if (backdrop)
    {
        backdrop->setColour(MyGUI::Colour(0.11f, 0.09f, 0.08f));
        backdrop->setNeedMouseFocus(true);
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

    MakeFrame(g_root, pad, listTop, colW, listH);
    MakeFrame(g_root, rightX, listTop, colW, listH);
    int scrollW = colW - 4;
    int scrollH = listH - 4;
    if (scrollW < 8)
    {
        scrollW = 8;
    }
    if (scrollH < 8)
    {
        scrollH = 8;
    }
    g_available = g_root->createWidget<MyGUI::ScrollView>(
        "Kenshi_ScrollViewEmpty", pad + 2, listTop + 2, scrollW, scrollH, MyGUI::Align::Default);
    g_selected = g_root->createWidget<MyGUI::ScrollView>(
        "Kenshi_ScrollViewEmpty", rightX + 2, listTop + 2, scrollW, scrollH, MyGUI::Align::Default);

    MyGUI::Button* add = g_root->createWidget<MyGUI::Button>(
        "Kenshi_Button1Skin", pad, listTop + listH + gap, colW, buttonH, MyGUI::Align::Default);
    MyGUI::Button* remove = g_root->createWidget<MyGUI::Button>(
        "Kenshi_Button1Skin", rightX, listTop + listH + gap, colW, buttonH, MyGUI::Align::Default);

    if (!g_searchBox || !g_available || !g_selected || !add || !remove)
    {
        DestroyWidgets();
        return;
    }

    if (g_searchBox)
    {
        g_searchBox->setFontName("Kenshi_PaintedTextFont_Medium");
        g_searchBox->setTextColour(Ink());
    }
    PrepareScroll(g_available);
    PrepareScroll(g_selected);
    add->setCaption("Add");
    remove->setCaption("Remove");
    add->setFontName("Kenshi_PaintedTextFont_Medium");
    remove->setFontName("Kenshi_PaintedTextFont_Medium");
    add->setTextColour(Ink());
    remove->setTextColour(Ink());

    g_searchBox->eventEditTextChange += MyGUI::newDelegate(OnSearch);
    add->eventMouseButtonClick += MyGUI::newDelegate(OnAdd);
    remove->eventMouseButtonClick += MyGUI::newDelegate(OnRemove);

    g_filling = true;
    g_searchBox->setOnlyText(g_search);
    g_filling = false;
    g_width = width;
    g_height = height;
    g_catalogCount = -1;
    g_fillRetries = 0;
    g_raiseFrames = 4;
    FillLists();
    RaiseToFront(parent);
    RaiseToFront(g_root);
}

void OnFrame(float)
{
    if (g_closing || g_filling || !g_parent)
    {
        return;
    }
    int width = g_parent->getWidth();
    int height = g_parent->getHeight();
    if (!g_root)
    {
        if (width >= 80 && height >= 80)
        {
            Build(g_parent);
        }
        return;
    }
    if (width != g_width || height != g_height)
    {
        int widthDelta = width - g_width;
        int heightDelta = height - g_height;
        if (widthDelta < 0)
        {
            widthDelta = -widthDelta;
        }
        if (heightDelta < 0)
        {
            heightDelta = -heightDelta;
        }
        // Bringing the panel forward can nudge the reported size. A real
        // resize still rebuilds. A one-pixel nudge must not, or the page
        // would be destroyed and created on every frame.
        if (widthDelta > 8 || heightDelta > 8)
        {
            if (width >= 80 && height >= 80)
            {
                Build(g_parent);
            }
            return;
        }
        g_width = width;
        g_height = height;
    }
    if (g_raiseFrames > 0)
    {
        g_raiseFrames -= 1;
        RaiseToFront(g_parent);
        if (g_root)
        {
            RaiseToFront(g_root);
        }
    }
    int catalogCount = 0;
    if (ksm::EnsureItemCatalog())
    {
        catalogCount = ksm::CatalogSize();
    }
    if (catalogCount != g_catalogCount)
    {
        g_catalogCount = catalogCount;
        g_dirty = true;
        g_fillRetries = 0;
    }
    PluginConfig* config = ksm::LiveConfig();
    bool expectSelected = config && !config->looting.alwaysLootIds.empty();
    bool expectAvailable = catalogCount > 0 && g_search.empty();
    if (g_fillRetries < 8 && ((expectSelected && g_selectedRows.empty()) || (expectAvailable && g_availableRows.empty())))
    {
        g_fillRetries += 1;
        g_dirty = true;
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
    g_width = 0;
    g_height = 0;
    g_catalogCount = -1;
    g_raiseFrames = 0;
    g_fillRetries = 0;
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
