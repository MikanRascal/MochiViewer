// Tests for indra/newview/ssnewuimenunav.h: the Menu's structure, columns and keyboard (#703, board 3).
// The left column is Settings, a line, the classic menu bar's top-level menus in their order (those
// shown), a line, Windows, Status bar, Auto-hide bars, then "Reset the layout" and "Use the classic
// interface" at the bottom; the right column the open menu's items, one line each, flowing into a
// second column when long. Up / Down move (wrapping, over lines and disabled rows), Left / Right
// switch columns, Enter runs or goes in, Esc goes back or closes. Built and run by
// scripts/check/checks/newui_menu.py.
#include "ssnewuimenunav.h"

#include <cstdio>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using ssmenu::Do;
using ssmenu::Key;
using ssmenu::Left;
using Type = ssmenu::TreeItem::Type;

// ---- the left column (board 3) ----
static std::vector<Left> kinds(const std::vector<ssmenu::LeftRow>& rows)
{
    std::vector<Left> out;
    for (const auto& r : rows)
        out.push_back(r.kind);
    return out;
}

static void leftColumnLikeBoard3()
{
    // The menu bar as menu_viewer.xml has it: Me, Avatar, Communicate, World, Combat, Build, Help,
    // RLVa, Advanced, Develop, Admin, Deprecated; board 3 shows Combat, the others gated are hidden.
    const std::vector<bool> shown = { true, true, true, true, true, true, true, false, false, false, false, false };
    const auto rows = ssmenu::leftColumn(shown, true);
    const std::vector<Left> want = { Left::Settings, Left::Line, Left::Menu, Left::Menu, Left::Menu, Left::Menu, Left::Menu,
                                     Left::Menu, Left::Menu, Left::Line, Left::Windows, Left::StatusBar, Left::AutoHide,
                                     Left::Space, Left::Line, Left::Reset, Left::Classic };
    CHECK(kinds(rows) == want);
    // The menus keep the menu bar's order and point at their place in it.
    CHECK(rows[2].menu == 0 && rows[5].menu == 3 && rows[8].menu == 6);
    CHECK(rows[0].menu == -1 && rows[10].menu == -1);
    // Settings is first and the classic switch last (rule 1.3: classic is the last row).
    CHECK(rows.front().kind == Left::Settings && rows.back().kind == Left::Classic);

    // RLVa, Advanced and Develop while shown, in the menu bar's order, before Windows.
    const std::vector<bool> more = { true, true, true, true, false, true, true, true, true, true, false, false };
    const auto r2 = ssmenu::leftColumn(more, true);
    std::vector<int> menus;
    for (const auto& r : r2)
        if (r.kind == Left::Menu)
            menus.push_back(r.menu);
    CHECK((menus == std::vector<int>{ 0, 1, 2, 3, 5, 6, 7, 8, 9 })); // Combat (4) hidden here
    // No classic switch to offer: the column ends with Reset.
    const auto r3 = ssmenu::leftColumn(shown, false);
    CHECK(r3.back().kind == Left::Reset);
    // No menus at all (before login, a broken bar): no doubled line between Settings and Windows.
    const auto r4 = ssmenu::leftColumn({}, true);
    CHECK((kinds(r4) == std::vector<Left>{ Left::Settings, Left::Line, Left::Windows, Left::StatusBar, Left::AutoHide,
                                           Left::Space, Left::Line, Left::Reset, Left::Classic }));
}

static void leftRowsOpenOrRun()
{
    CHECK(ssmenu::opens(Left::Menu) && ssmenu::opens(Left::Windows) && ssmenu::opens(Left::StatusBar));
    CHECK(!ssmenu::opens(Left::Settings) && !ssmenu::opens(Left::AutoHide) && !ssmenu::opens(Left::Reset) && !ssmenu::opens(Left::Classic));
    CHECK(!ssmenu::selectable(Left::Line) && !ssmenu::selectable(Left::Space) && ssmenu::selectable(Left::Reset));
    // Board 3's left column: 13 rows of 28 dp and 3 lines of 11 dp (the space adds nothing).
    CHECK(ssmenu::leftHeightDp(ssmenu::leftColumn({ true, true, true, true, true, true, true }, true)) == 13 * 28 + 3 * 11);
}

// ---- a classic menu's items as rows (the right column) ----
static ssmenu::TreeItem item(Type t, const char* name, const char* label, const char* keys = "", bool visible = true,
                             bool enabled = true, bool checked = false)
{
    ssmenu::TreeItem i;
    i.type    = t;
    i.name    = name;
    i.label   = label;
    i.keys    = keys;
    i.visible = visible;
    i.enabled = enabled;
    i.checked = checked;
    return i;
}

static void itemRowsFromTree()
{
    const std::vector<ssmenu::TreeItem> world = {
        item(Type::Call, "Resync Animations", "Resync Animations", "Ctrl+S"),
        item(Type::Separator, "", ""),
        item(Type::Call, "Create Landmark Here", "Landmark This Place"),
        item(Type::Call, "Destinations", "Destinations..."),
        item(Type::Call, "My Linden Home", "My Linden Home...", "", false), // hidden: not a row
        item(Type::Check, "Mini-Map", "Mini-map", "Ctrl+Shift+M", true, true, true),
        item(Type::Call, "Buy Land", "Buy this land", "", true, false), // greyed
        item(Type::Branch, "Show", "Show"),
        item(Type::Call, "", "  Weather...  "), // no name: the index's id falls back to its clean label
        item(Type::Call, "Nameless", "   "),   // no label: the index skips it, so does the Menu
        item(Type::Other, "tearoff", "Tear off"),
    };
    const auto rows = ssmenu::itemRows(world, "/World");
    CHECK(rows.size() == 7);
    if (rows.size() != 7)
        return;
    // Classic labels as they are (rule 4.4): the dots stay.
    CHECK(rows[0].label == "Resync Animations" && rows[0].keys == "Ctrl+S");
    CHECK(rows[2].label == "Destinations...");
    // No separators: one line each, the columns flow (board 3).
    for (const auto& r : rows)
        CHECK(!r.label.empty());
    // Ids as the command index makes them (llcommandindex.cpp walkMenu): pins and runs by identity.
    CHECK(rows[0].id == "menu:/World/Resync Animations");
    CHECK(rows[1].id == "menu:/World/Create Landmark Here");
    CHECK(rows[3].id == "menu:/World/Mini-Map" && rows[3].check && rows[3].on);
    CHECK(rows[4].off && !rows[4].branch);
    CHECK(rows[5].branch && rows[5].path == "/World/Show" && rows[5].id == "submenu:/World/Show");
    CHECK(rows[6].label == "Weather..." && rows[6].id == "menu:/World/Weather");
    // Each row says which item it came from.
    CHECK(rows[0].source == 0 && rows[3].source == 5 && rows[6].source == 8);
    CHECK(ssmenu::menuId("", "Me", "Me") == "menu:/Me");
    CHECK(ssmenu::indexLabel("  Snapshot \t to   disk... ") == "Snapshot to disk");
}

// ---- rows per column: one column for a short menu, a second when long, more past the room ----
static void columnRowsLikeBoard3()
{
    const int left = 13 * 28 + 3 * 11; // board 3's left column
    CHECK(ssmenu::columnRows(30, left, 640) == 15); // World on board 3: two columns of fifteen
    CHECK(ssmenu::columnRows(10, left, 640) == 15); // Help: one column
    CHECK(ssmenu::columnRows(15, left, 640) == 15); // just fits one
    CHECK(ssmenu::columnRows(16, left, 640) == 15); // one more: a second column
    CHECK(ssmenu::columnRows(36, left, 640) == 18); // Me: two columns, taller
    CHECK(ssmenu::columnRows(60, left, 560) == 20); // no room for 30: a third column
    CHECK(ssmenu::columnRows(150, left, 560) == 20); // every window: as tall as the room, then columns
    // A taller left column (RLVa, Advanced, Develop shown): columns as tall as it before a second.
    CHECK(ssmenu::columnRows(17, 16 * 28 + 3 * 11, 640) == 17);
    CHECK(ssmenu::columnRows(5, left, 140) == 5); // a low window: the room, not the minimum
    CHECK(ssmenu::columnRows(4, left, 0) == 1);
    CHECK(ssmenu::columnRows(0, left, 640) == 15);
    // Garbage in (a window not laid out yet): still one row.
    CHECK(ssmenu::columnRows(-3, -1, -100) == 1);
}

static void secondColumnOverflow()
{
    // Board 3's World: thirty rows, no lines, fifteen a column: two columns.
    const ssmenu::Layout l = ssmenu::layout(std::vector<bool>(30, false), 15);
    CHECK(l.cols == 2 && l.col[14] == 0 && l.col[15] == 1 && l.col[29] == 1);
    const ssmenu::Layout one = ssmenu::layout(std::vector<bool>(10, false), 15);
    CHECK(one.cols == 1);
    // Columns that fit beside the left column: four on a wide window, fewer on a narrow one.
    CHECK(ssmenu::shownColumns(1280) == 4);
    CHECK(ssmenu::shownColumns(800) == 2);
    CHECK(ssmenu::shownColumns(300) == 1);
    CHECK(ssmenu::shownColumns(-5) == 1);
}

static void moveSkipsAndWraps()
{
    const std::vector<bool> sel = { true, false, true, true, false };
    CHECK(ssmenu::move(sel, 0, 1) == 2);   // over the line
    CHECK(ssmenu::move(sel, 3, 1) == 0);   // past the end (a disabled row last): wraps to the top
    CHECK(ssmenu::move(sel, 0, -1) == 3);  // and up from the top to the last selectable
    CHECK(ssmenu::move(sel, -1, 1) == 0);  // nothing selected: Down takes the first
    CHECK(ssmenu::move(sel, -1, -1) == 3); // and Up the last
    CHECK(ssmenu::move({ false, false }, 0, 1) == -1);
    CHECK(ssmenu::move({}, -1, 1) == -1);
    CHECK(ssmenu::first(sel) == 0);
    CHECK(ssmenu::first({ false, false, true }) == 2);
    CHECK(ssmenu::first({ false }) == -1);
}

static void columnsScrollIntoView()
{
    CHECK(ssmenu::firstColumn(0, 0, 4, 9) == 0);
    CHECK(ssmenu::firstColumn(4, 0, 4, 9) == 1); // one past the shown four: one along
    CHECK(ssmenu::firstColumn(8, 0, 4, 9) == 5); // the last
    CHECK(ssmenu::firstColumn(2, 5, 4, 9) == 2); // back to the left
    CHECK(ssmenu::firstColumn(-1, 7, 4, 9) == 5); // nothing selected: clamped to the columns there are
    CHECK(ssmenu::firstColumn(-1, 3, 4, 2) == 0);
    CHECK(ssmenu::scroll(0, 1, 4, 9) == 1);
    CHECK(ssmenu::scroll(5, 1, 4, 9) == 5); // the last four already show
    CHECK(ssmenu::scroll(0, -1, 4, 9) == 0);
}

// The layout still keeps a separator off a column's edge (the item rows have none, but the rule
// holds for any list it is given).
static void layoutDropsEdgeSeparators()
{
    const std::vector<bool> sep = { true, false, false, true, false, false, true, false };
    const ssmenu::Layout l = ssmenu::layout(sep, 4);
    CHECK(l.col[0] == -1);
    CHECK(l.col[1] == 0 && l.col[2] == 0 && l.col[3] == 0 && l.col[4] == 0);
    CHECK(l.col[5] == 1 && l.col[6] == 1 && l.col[7] == 1);
    CHECK(l.cols == 2);
    const ssmenu::Layout t = ssmenu::layout({ false, false, true, false }, 2);
    CHECK(t.col[2] == -1 && t.col[3] == 1 && t.cols == 2);
    CHECK(ssmenu::layout({}, 4).cols == 0);
}

// A shape: left Settings (runs), [line], Me, Avatar, World (menus), [line], Windows, Auto-hide (runs);
// right 6 items in two columns of 3 (row 4 disabled).
static ssmenu::Shape board()
{
    ssmenu::Shape s;
    s.left      = { true, false, true, true, true, false, true, true };
    s.leftOpens = { false, false, true, true, true, false, true, false };
    s.items     = { true, true, true, true, false, true };
    s.col       = { 0, 0, 0, 1, 1, 1 };
    return s;
}

static void upDownLeftColumnShows()
{
    ssmenu::Nav n;
    n.left = 2;
    const ssmenu::Shape s = board();
    CHECK(ssmenu::key(n, Key::Down, s) == Do::Show && n.left == 3);
    CHECK(ssmenu::key(n, Key::Down, s) == Do::Show && n.left == 4);
    CHECK(ssmenu::key(n, Key::Down, s) == Do::Show && n.left == 6);    // over the line
    CHECK(ssmenu::key(n, Key::Down, s) == Do::Nothing && n.left == 7); // a row that runs: nothing to show
    CHECK(ssmenu::key(n, Key::Down, s) == Do::Nothing && n.left == 0); // wraps to Settings
    CHECK(ssmenu::key(n, Key::Down, s) == Do::Show && n.left == 2);    // over the line under Settings
    CHECK(ssmenu::key(n, Key::Up, s) == Do::Nothing && n.left == 0);
    CHECK(!n.inRight);
}

static void rightAndEnterGoIn()
{
    const ssmenu::Shape s = board();
    ssmenu::Nav n;
    n.left = 4;
    CHECK(ssmenu::key(n, Key::Right, s) == Do::Nothing);
    CHECK(n.inRight && n.item == 0);
    ssmenu::Nav m;
    m.left = 3;
    CHECK(ssmenu::key(m, Key::Enter, s) == Do::Nothing);
    CHECK(m.inRight && m.item == 0);
    // A row that runs (Settings, Auto-hide bars): Enter runs it, Right does nothing.
    ssmenu::Nav r;
    r.left = 0;
    CHECK(ssmenu::key(r, Key::Right, s) == Do::Nothing && !r.inRight);
    CHECK(ssmenu::key(r, Key::Enter, s) == Do::Run && !r.inRight);
    ssmenu::Shape empty = board();
    empty.items.clear();
    empty.col.clear();
    ssmenu::Nav e;
    e.left = 2;
    CHECK(ssmenu::key(e, Key::Right, empty) == Do::Nothing && !e.inRight);
}

static void rightColumnMovesAndRuns()
{
    const ssmenu::Shape s = board();
    ssmenu::Nav n;
    n.left    = 2;
    n.inRight = true;
    n.item    = 0;
    CHECK(ssmenu::key(n, Key::Down, s) == Do::Nothing && n.item == 1);
    // Row 1 of column 1 is disabled: the nearest selectable of that column, downwards first.
    CHECK(ssmenu::key(n, Key::Right, s) == Do::Nothing && n.item == 5);
    CHECK(ssmenu::key(n, Key::Left, s) == Do::Nothing && n.item == 2); // row 2 of column 0
    CHECK(ssmenu::key(n, Key::Up, s) == Do::Nothing && n.item == 1);
    CHECK(ssmenu::key(n, Key::Enter, s) == Do::Run && n.inRight);
    // Left from the first column: back to the left column (nothing drilled).
    n.item = 0;
    CHECK(ssmenu::key(n, Key::Left, s) == Do::Nothing && !n.inRight && n.left == 2);
    // Right from the last column: stays.
    n.inRight = true;
    n.item    = 3;
    CHECK(ssmenu::key(n, Key::Right, s) == Do::Nothing && n.item == 3);
    // Down over the disabled row and past the end: wraps to the top.
    n.item = 5;
    CHECK(ssmenu::key(n, Key::Down, s) == Do::Nothing && n.item == 0);
}

static void escapeAndLeftGoBack()
{
    ssmenu::Shape s = board();
    ssmenu::Nav   n;
    n.left    = 2;
    n.inRight = true;
    n.item    = 0;
    s.depth   = 1; // inside a submenu
    CHECK(ssmenu::key(n, Key::Escape, s) == Do::Back);
    CHECK(ssmenu::key(n, Key::Left, s) == Do::Back);
    s.depth = 0;
    CHECK(ssmenu::key(n, Key::Escape, s) == Do::Close);
    ssmenu::Nav l;
    l.left = 2;
    CHECK(ssmenu::key(l, Key::Escape, s) == Do::Close);
}

// Typing jumps to the first row that starts with what was typed (case-insensitive, over rows that
// cannot be chosen).
static void typeaheadJumps()
{
    const std::vector<std::string> labels = { "Resync Animations", "Landmark This Place", "Destinations...", "World map", "Weather..." };
    const std::vector<bool>        sel    = { true, true, true, false, true };
    CHECK(ssmenu::typeahead(labels, sel, "w") == 4); // World map is greyed
    CHECK(ssmenu::typeahead(labels, sel, "DEST") == 2);
    CHECK(ssmenu::typeahead(labels, sel, "zz") == -1);
    CHECK(ssmenu::typeahead(labels, sel, "") == -1);
    CHECK(ssmenu::typeahead({ "a" }, {}, "a") == -1); // mismatched lists: nothing
}

// A pin's menu opened upward from a pointer on the bottom bar sits right above the pointer: the
// keep-inside clamp uses the menu's real height, not the classic menus' 32 dp-per-row guess.
static void actionsMenuSitsAtPointer()
{
    // board 1b's pin menu: 7 rows, a line above Unpin
    const int h = ssmenu::actionsHeight(7, 1);
    CHECK(h == 7 * 28 + 9 + 14);
    const int viewH = 720, pointerY = 703;
    const int top = ssmenu::clampTop(pointerY - 4 - h, h, viewH);
    CHECK(top == pointerY - 4 - h);          // not pushed up
    CHECK(top + h <= viewH - 8);             // and still inside the window
    // too low for the menu: it moves up just enough, and never above 8 dp
    CHECK(ssmenu::clampTop(700, h, viewH) == viewH - 8 - h);
    CHECK(ssmenu::clampTop(-50, h, viewH) == 8);
    CHECK(ssmenu::clampTop(100, 900, viewH) == 8); // taller than the window: from the top
}

int main()
{
    leftColumnLikeBoard3();
    leftRowsOpenOrRun();
    itemRowsFromTree();
    columnRowsLikeBoard3();
    secondColumnOverflow();
    moveSkipsAndWraps();
    columnsScrollIntoView();
    layoutDropsEdgeSeparators();
    upDownLeftColumnShows();
    rightAndEnterGoIn();
    rightColumnMovesAndRuns();
    escapeAndLeftGoBack();
    typeaheadJumps();
    actionsMenuSitsAtPointer();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("newui menu nav: all tests pass\n");
    return 0;
}
