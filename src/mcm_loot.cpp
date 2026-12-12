#include "msvc_compat.h"

#include "mcm_loot.h"

#include "ModConfigMenu.h"
#include "catalog.h"
#include "config.h"
#include "log.h"
#include "runtime.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <exception>

#include <windows.h>

// A function with __try must not be inlined into, or itself contain, C++
// objects that need unwinding. MSVC rejects that mix.
#if defined(_MSC_VER)
#define KSM_NOINLINE __declspec(noinline)
#else
#define KSM_NOINLINE
#endif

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
int g_buildsThisOpen = 0;
int g_rootGeneration = 0;
char g_rootName[64] = "";
int g_fillRetries = 0;
bool g_frameHooked = false;
bool g_filling = false;
bool g_closing = false;
bool g_dirty = false;
int g_buildFailures = 0;
int g_loggedSaved = -1;
bool g_resetAvailableScroll = false;

static const int kFallbackWidth = 520;
static const int kFallbackHeight = 360;
static const int kMaxBuildFailures = 3;

void SafeFill();

MyGUI::Colour Ink()
{
    return MyGUI::Colour(0.93f, 0.86f, 0.62f);
}

MyGUI::Colour TitleInk()
{
    return MyGUI::Colour(0.96f, 0.91f, 0.72f);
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

MyGUI::Widget* FindNamed(const char* name)
{
    MyGUI::Gui* gui = MyGUI::Gui::getInstancePtr();
    if (!gui || !name || !name[0])
    {
        return 0;
    }
    try
    {
        return gui->findWidgetT(name, false);
    }
    catch (...)
    {
        return 0;
    }
}

KSM_NOINLINE void SehDestroy(MyGUI::Widget* widget);

void DestroyNamed(const char* name)
{
    MyGUI::Widget* widget = FindNamed(name);
    if (!widget)
    {
        return;
    }
    MyGUI::Gui* gui = MyGUI::Gui::getInstancePtr();
    if (!gui)
    {
        return;
    }
    SehDestroy(widget);
}

KSM_NOINLINE void SehDestroy(MyGUI::Widget* widget)
{
    MyGUI::Gui* gui = MyGUI::Gui::getInstancePtr();
    if (!gui || !widget)
    {
        return;
    }
#if defined(_MSC_VER)
    __try
    {
        gui->destroyWidget(widget);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        ksm::Logf(ksm::LOG_ERROR, "Always-Loot: destroy failed.");
    }
#else
    try
    {
        gui->destroyWidget(widget);
    }
    catch (...)
    {
        ksm::Logf(ksm::LOG_ERROR, "Always-Loot: destroy failed.");
    }
#endif
}

void ClearRows(std::vector<MyGUI::Button*>* rows, const char* listName)
{
    int count = rows ? (int)rows->size() : 0;
    if (rows)
    {
        rows->clear();
    }
    // MCM destroys the custom-area children when the page hides. A cached
    // pointer is then dangling, and destroyWidget on it looks up an empty
    // name and crashes. Only destroy a row that is still registered.
    if (!g_rootName[0] || !FindNamed(g_rootName))
    {
        return;
    }
    for (int i = 0; i < count; ++i)
    {
        char name[64];
        sprintf(name, "KsmLoot%d_%s_%d", g_rootGeneration, listName ? listName : "row", i);
        DestroyNamed(name);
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
    char widgetName[64];
    sprintf(widgetName, "KsmLoot%d_%s_%d", g_rootGeneration, listName, index);
    MyGUI::Button* button = view->createWidget<MyGUI::Button>(
        "Kenshi_Button1Skin", 2, top, width, kRowHeight, MyGUI::Align::Default, widgetName);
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
    MyGUI::IntPoint availableOffset(0, 0);
    MyGUI::IntPoint selectedOffset(0, 0);
    if (g_available)
    {
        availableOffset = g_available->getViewOffset();
    }
    if (g_selected)
    {
        selectedOffset = g_selected->getViewOffset();
    }
    if (g_resetAvailableScroll)
    {
        availableOffset.left = 0;
        availableOffset.top = 0;
        g_resetAvailableScroll = false;
    }
    bool loaded = ksm::EnsureItemCatalog();
    int catalogCount = loaded ? ksm::CatalogSize() : 0;
    PluginConfig* config = ksm::LiveConfig();

    g_availableIds.clear();
    ClearRows(&g_availableRows, "available");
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
    ClearRows(&g_selectedRows, "selected");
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
    if (g_available)
    {
        g_available->setViewOffset(availableOffset);
    }
    if (g_selected)
    {
        g_selected->setViewOffset(selectedOffset);
    }
    int saved = config ? (int)config->looting.alwaysLootIds.size() : 0;
    if (saved != g_loggedSaved)
    {
        ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: %d saved ids.", saved);
        g_loggedSaved = saved;
    }
    g_filling = false;
}

void OnSearch(MyGUI::EditBox* box)
{
    if (g_filling || g_closing || !box)
    {
        return;
    }
    g_search = box->getOnlyText().asUTF8();
    g_resetAvailableScroll = true;
    g_dirty = true;
    ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: step search-queued.");
}

void OnRow(MyGUI::Widget* sender)
{
    if (g_filling || g_closing || !sender)
    {
        return;
    }
    const std::string& list = sender->getUserString("ksm_list");
    int index = atoi(sender->getUserString("ksm_index").c_str());
    bool changed = false;
    if (list == "available")
    {
        if (index < 0 || index >= (int)g_availableIds.size())
        {
            return;
        }
        std::string id = g_availableIds[(size_t)index];
        changed = AddId(id);
    }
    else
    {
        if (index < 0 || index >= (int)g_selectedIds.size())
        {
            return;
        }
        std::string id = g_selectedIds[(size_t)index];
        changed = RemoveId(id);
    }
    if (changed)
    {
        g_dirty = true;
        ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: step click-queued.");
    }
}

void ForgetWidgets()
{
    // Drop the pointers and stop. MCM already destroys the custom-area
    // children, and destroyWidget on a widget it removed crashes (0xC0000005).
    g_searchBox = 0;
    g_availableHeader = 0;
    g_selectedHeader = 0;
    g_available = 0;
    g_selected = 0;
    g_root = 0;
    g_rootName[0] = 0;
    g_availableRows.clear();
    g_selectedRows.clear();
    g_availableIds.clear();
    g_selectedIds.clear();
    g_availablePick = -1;
    g_selectedPick = -1;
}

KSM_NOINLINE bool ParentAlive(MyGUI::Widget* parent)
{
    if (!parent)
    {
        return false;
    }
#if defined(_MSC_VER)
    __try
    {
        volatile int width = parent->getWidth();
        volatile int height = parent->getHeight();
        (void)width;
        (void)height;
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
#else
    try
    {
        return parent->getWidth() >= 0 && parent->getHeight() >= 0;
    }
    catch (...)
    {
        return false;
    }
#endif
}

KSM_NOINLINE bool RootStillOnParent(MyGUI::Widget* root, MyGUI::Widget* parent)
{
    if (!root || !parent)
    {
        return false;
    }
#if defined(_MSC_VER)
    __try
    {
        if (root->getParent() != parent)
        {
            return false;
        }
        if (root->getWidth() < 8 || root->getHeight() < 8)
        {
            return false;
        }
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
#else
    try
    {
        if (root->getParent() != parent)
        {
            return false;
        }
        return root->getWidth() >= 8 && root->getHeight() >= 8;
    }
    catch (...)
    {
        return false;
    }
#endif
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
    // PanelEmpty is a skin Mod Config Menu itself creates. WhiteSkin is not in
    // Kenshi's theme, and createWidget throws, which MCM reports as
    // "custom area crashed" and then leaves the page blank.
    MyGUI::Widget* border = parent->createWidget<MyGUI::Widget>(
        "PanelEmpty", left, top, width, height, MyGUI::Align::Default);
    if (border)
    {
        border->setNeedMouseFocus(false);
    }
}

void SafeFill()
{
    try
    {
        FillLists();
    }
    catch (const std::exception& ex)
    {
        g_filling = false;
        ksm::Logf(ksm::LOG_ERROR, "Always-Loot: filling the lists failed: %s", ex.what() ? ex.what() : "exception");
    }
    catch (...)
    {
        g_filling = false;
        ksm::Logf(ksm::LOG_ERROR, "Always-Loot: filling the lists failed.");
    }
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

bool Build(MyGUI::Widget* parent)
{
    ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: step destroy-old.");
    MyGUI::Widget* live = g_rootName[0] ? FindNamed(g_rootName) : 0;
    if (live && RootStillOnParent(live, parent))
    {
        SehDestroy(live);
    }
    ForgetWidgets();
    ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: step read-size.");
    if (!ParentAlive(parent))
    {
        ksm::Logf(ksm::LOG_ERROR, "Always-Loot: step read-size faulted.");
        return false;
    }
    int width = parent->getWidth();
    int height = parent->getHeight();
    const char* reason = "parent size";
    if (width < 80 || height < 80)
    {
        // The page is often attached before the pane has a layout. Drawing a
        // fixed panel still shows the lists; the next real size rebuilds.
        width = kFallbackWidth;
        height = kFallbackHeight;
        reason = "fixed fallback, parent was smaller than 80";
    }

    g_rootGeneration += 1;
    if (g_rootGeneration < 1)
    {
        g_rootGeneration = 1;
    }
    sprintf(g_rootName, "KenshiSquadManagerLootRoot%d", g_rootGeneration);
    ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: step create-root.");
    g_root = parent->createWidget<MyGUI::Widget>(
        "PanelEmpty", 0, 0, width, height, MyGUI::Align::Stretch, g_rootName);
    if (!g_root)
    {
        ksm::Logf(ksm::LOG_ERROR, "Always-Loot: PanelEmpty root was not created (%s, %d x %d).", reason, width, height);
        return false;
    }
    ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: built the page (%s, %d x %d).", reason, width, height);

    int pad = 8;
    int gap = 8;
    int searchH = 26;
    int labelH = 22;
    int searchLabelW = 72;
    int innerW = width - pad * 2;
    int colW = (innerW - gap) / 2;
    int listTop = pad + searchH + 4 + labelH;
    int listH = height - listTop - pad;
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
    ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: step create-lists.");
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

    if (!g_searchBox || !g_available || !g_selected)
    {
        ksm::Logf(ksm::LOG_ERROR, "Always-Loot: a required widget was not created.");
        ForgetWidgets();
        return false;
    }

    if (g_searchBox)
    {
        g_searchBox->setFontName("Kenshi_PaintedTextFont_Medium");
        g_searchBox->setTextColour(Ink());
    }
    PrepareScroll(g_available);
    PrepareScroll(g_selected);

    g_searchBox->eventEditTextChange += MyGUI::newDelegate(OnSearch);

    g_filling = true;
    g_searchBox->setOnlyText(g_search);
    g_filling = false;
    g_width = width;
    g_height = height;
    g_catalogCount = -1;
    g_fillRetries = 0;
    ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: step fill.");
    SafeFill();
    ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: step rebuild-done.");
    g_buildFailures = 0;
    return g_root != 0;
}

KSM_NOINLINE bool ProbeRoot(MyGUI::Widget* cachedRoot, const char* name, MyGUI::Widget** parentOut, int* widthOut, int* heightOut)
{
    if (parentOut)
    {
        *parentOut = 0;
    }
    if (widthOut)
    {
        *widthOut = 0;
    }
    if (heightOut)
    {
        *heightOut = 0;
    }
    MyGUI::Widget* root = (name && name[0]) ? FindNamed(name) : 0;
    if (!root)
    {
        root = cachedRoot;
    }
    if (!root)
    {
        return false;
    }
#if defined(_MSC_VER)
    __try
    {
        MyGUI::Widget* parent = root->getParent();
        if (!parent)
        {
            return false;
        }
        int width = parent->getWidth();
        int height = parent->getHeight();
        if (parentOut)
        {
            *parentOut = parent;
        }
        if (widthOut)
        {
            *widthOut = width;
        }
        if (heightOut)
        {
            *heightOut = height;
        }
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
#else
    try
    {
        MyGUI::Widget* parent = root->getParent();
        if (!parent)
        {
            return false;
        }
        if (parentOut)
        {
            *parentOut = parent;
        }
        if (widthOut)
        {
            *widthOut = parent->getWidth();
        }
        if (heightOut)
        {
            *heightOut = parent->getHeight();
        }
        return true;
    }
    catch (...)
    {
        return false;
    }
#endif
}

bool PageMissing()
{
    if (!ParentAlive(g_parent))
    {
        return true;
    }
    MyGUI::Widget* live = g_rootName[0] ? FindNamed(g_rootName) : 0;
    if (live)
    {
        return !RootStillOnParent(live, g_parent);
    }
    return !RootStillOnParent(g_root, g_parent);
}

void TryBuild(const char* why)
{
    if (g_buildFailures >= kMaxBuildFailures || g_buildsThisOpen >= kMaxBuildFailures)
    {
        return;
    }
    if (!ParentAlive(g_parent))
    {
        ForgetWidgets();
        g_parent = 0;
        ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: the menu pane is gone. The page will be built when it is opened again.");
        return;
    }
    g_buildsThisOpen += 1;
    ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: step rebuild-begin (%s).", why ? why : "page");
    bool built = false;
    try
    {
        built = Build(g_parent);
    }
    catch (const std::exception& ex)
    {
        g_filling = false;
        built = false;
        ksm::Logf(ksm::LOG_ERROR, "Always-Loot: build threw: %s", ex.what() ? ex.what() : "exception");
    }
    catch (...)
    {
        g_filling = false;
        built = false;
        ksm::Logf(ksm::LOG_ERROR, "Always-Loot: build threw.");
    }
    if (!built)
    {
        g_buildFailures += 1;
        ksm::Logf(ksm::LOG_ERROR, "Always-Loot: build failed (%d of %d).", g_buildFailures, kMaxBuildFailures);
    }
}

KSM_NOINLINE void OnFrameBody()
{
    if (g_closing || g_filling || !g_parent)
    {
        return;
    }
    try
    {
    MyGUI::Widget* resolved = 0;
    int width = 0;
    int height = 0;
    if (!ProbeRoot(g_root, g_rootName, &resolved, &width, &height))
    {
        ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: step root-probe failed. Leaving the menu pane alone.");
        ForgetWidgets();
        g_parent = 0;
        return;
    }
    g_parent = resolved;
    if (width >= 80 && height >= 80 && (width != g_width || height != g_height))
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
        if (widthDelta > 8 || heightDelta > 8)
        {
            ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: parent size changed from %d x %d to %d x %d.", g_width, g_height, width, height);
            TryBuild("parent resized");
            return;
        }
        g_width = width;
        g_height = height;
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
        ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: step fill.");
        SafeFill();
    }
    }
    catch (const std::exception& ex)
    {
        g_filling = false;
        g_buildFailures += 1;
        ksm::Logf(ksm::LOG_ERROR, "Always-Loot: updating the page failed: %s", ex.what() ? ex.what() : "exception");
    }
    catch (...)
    {
        g_filling = false;
        g_buildFailures += 1;
        ksm::Logf(ksm::LOG_ERROR, "Always-Loot: updating the page failed.");
    }
}

KSM_NOINLINE int SehFilter(unsigned int code)
{
    g_filling = false;
    g_buildFailures = kMaxBuildFailures;
    ksm::Logf(ksm::LOG_ERROR, "Always-Loot: system exception 0x%08X. The page will not be rebuilt until it is opened again.", code);
    return EXCEPTION_EXECUTE_HANDLER;
}

KSM_NOINLINE void OnFrame(float)
{
    __try
    {
        OnFrameBody();
    }
    __except (SehFilter(GetExceptionCode()))
    {
    }
}

KSM_NOINLINE void AttachBody(MyGUI::Widget* parent)
{
    g_parent = parent;
    g_buildFailures = 0;
    g_buildsThisOpen = 0;
    g_closing = false;
    MyGUI::Gui* gui = MyGUI::Gui::getInstancePtr();
    if (gui && !g_frameHooked)
    {
        gui->eventFrameStart += MyGUI::newDelegate(OnFrame);
        g_frameHooked = true;
    }
    ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: page shown.");
    TryBuild("page shown");
}

KSM_NOINLINE void __cdecl Attach(void*, void* parent)
{
    __try
    {
        AttachBody(static_cast<MyGUI::Widget*>(parent));
    }
    __except (SehFilter(GetExceptionCode()))
    {
    }
}

KSM_NOINLINE void DetachBody()
{
    g_closing = true;
    ksm::Logf(ksm::LOG_DEBUG, "Always-Loot: page hidden.");
    ForgetWidgets();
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
    g_fillRetries = 0;
    g_dirty = false;
    g_filling = false;
    g_closing = false;
    g_buildsThisOpen = 0;
}

KSM_NOINLINE void __cdecl Detach(void*)
{
    __try
    {
        DetachBody();
    }
    __except (SehFilter(GetExceptionCode()))
    {
        g_parent = 0;
        g_root = 0;
        g_closing = false;
        g_filling = false;
    }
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
        api->info(api, "Click an available item to add it. Click a selected item to remove it. The list is saved immediately.");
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
