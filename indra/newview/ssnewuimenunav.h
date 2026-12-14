// #703 The Menu's structure, columns and keyboard (board 3), std-only so the newui-menu check tests it
// on the host (scripts/check/test_newui_menu_nav.cpp); the Menu itself is ssnewuimenus.cpp.
//
// The Menu is generated each time it opens from the classic menu bar (decision 1). Its left column:
// Settings (the gear, the word, its key), a line, the menu bar's top-level menus in their order
// (those the classic viewer shows now: Advanced, Develop, RLVa, Combat while shown), a line, Windows,
// Status bar, the Auto-hide bars switch, then at the bottom, under a line, "Reset the layout" and
// "Use the classic interface". On the right the open menu's live items, one line each (classic
// labels as they are, rule 4.4), flowing into a second column when long (a longer menu is taller,
// then wider; at most a few columns show, the wheel or the keys bring the others). Keys:
//  - Up / Down move in the current column over lines and disabled rows, wrapping; on the left the
//    menu under the selection shows on the right at once;
//  - Right (or Enter) on a left row that opens a menu goes into its items; in the items, Right and
//    Left move between columns at the same height (the nearest row that can be chosen);
//  - Left from the first column goes back out of a submenu, else to the left column;
//  - Enter runs the selection (a left row that runs, an item; a submenu is the caller's to open);
//  - Esc goes back out of a submenu, else closes the Menu.
#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace ssmenu
{
// The first selectable row in [begin, end) (end < 0: to the end), -1 when there is none.
inline int first(const std::vector<bool>& selectable, int begin = 0, int end = -1)
{
    const int n = end < 0 ? int(selectable.size()) : std::min(end, int(selectable.size()));
    for (int i = std::max(0, begin); i < n; ++i)
        if (selectable[size_t(i)])
            return i;
    return -1;
}

// The next selectable row from `current` by `delta` (+1 down, -1 up), wrapping round; with nothing
// selected (-1), Down takes the first and Up the last. -1 when no row can be chosen.
inline int move(const std::vector<bool>& selectable, int current, int delta)
{
    const int n = int(selectable.size());
    if (n == 0 || delta == 0)
        return n == 0 ? -1 : current;
    const int step = delta > 0 ? 1 : -1;
    int       i    = current < 0 || current >= n ? (step > 0 ? -1 : n) : current;
    for (int k = 0; k < n; ++k)
    {
        i = ((i + step) % n + n) % n;
        if (selectable[size_t(i)])
            return i;
    }
    return -1;
}

// Rows per column for `count` rows: at least `minRows`, half the menu when that is more (two
// columns), at most `maxRows` (the window's room); past that, more columns.
inline int rowsFor(int count, int minRows, int maxRows)
{
    const int rows = std::max(minRows, (count + 1) / 2);
    return std::max(1, std::min(rows, maxRows));
}

// The first column shown, `shown` at a time of `cols`, so that `col` (the selection; -1: none)
// is in view.
inline int firstColumn(int col, int first, int shown, int cols)
{
    shown = std::max(1, shown);
    if (col >= 0 && col < first)
        first = col;
    else if (col >= first + shown)
        first = col - shown + 1;
    return std::max(0, std::min(first, cols - shown));
}

// The wheel: one column along per notch (`delta` > 0: to the right).
inline int scroll(int first, int delta, int shown, int cols)
{
    return firstColumn(-1, first + (delta > 0 ? 1 : delta < 0 ? -1 : 0), shown, cols);
}

// Which column each row is in (-1: a separator not shown, at a column's top or bottom), and how
// many columns. Separators count as rows.
struct Layout
{
    std::vector<int> col;
    int              cols = 0;
};
inline Layout layout(const std::vector<bool>& sep, int rows)
{
    Layout l;
    l.col.assign(sep.size(), -1);
    rows   = std::max(1, rows);
    int c  = 0, n = 0;
    bool any = false;
    for (size_t i = 0; i < sep.size(); ++i)
    {
        if (sep[i])
        {
            if (n == 0 || n >= rows)
                continue; // never leads a column, nor starts the next one
            l.col[i] = c;
            ++n;
            continue;
        }
        if (n >= rows)
        {
            ++c;
            n = 0;
        }
        l.col[i] = c;
        ++n;
        any = true;
    }
    // No column ends with a separator.
    for (size_t i = sep.size(); i-- > 0;)
        if (sep[i] && l.col[i] >= 0 && (i + 1 == sep.size() || l.col[i + 1] != l.col[i]))
        {
            // the next shown row is in another column (or there is none)
            size_t j = i + 1;
            while (j < sep.size() && l.col[j] < 0)
                ++j;
            if (j == sep.size() || l.col[j] != l.col[i])
                l.col[i] = -1;
        }
    l.cols = any ? c + 1 : 0;
    return l;
}

// ---- sizes (dp; the kit's, board 3) ----
constexpr int kRowDp    = 28;  // a row (the kit's kRowDp)
constexpr int kLineDp   = 11;  // a line between groups: 1 dp and 5 dp either side
constexpr int kMinRows  = 15;  // rows a column holds before a second (board 3: World, 2 x 15)
constexpr int kColumnDp = 240; // an item column
constexpr int kGapDp    = 6;   // between columns, and the Menu's padding
constexpr int kLeftDp   = 200; // the left column with its 6 dp padding and its 1 dp line
constexpr int kMaxShown = 4;   // item columns shown at once

// An actions' menu (a pin's or a bar's, board 1b): its rows, a 9 dp line before each group, and
// 14 dp of padding.
inline int actionsHeight(int rows, int lines)
{
    return rows * kRowDp + lines * 9 + 14;
}

// A menu's top kept inside a view `viewH` dp high with 8 dp to spare, from its real height.
inline int clampTop(int top, int menuH, int viewH)
{
    const int lowest = viewH - 8 - menuH;
    return top > lowest ? (lowest < 8 ? 8 : lowest) : (top < 8 ? 8 : top);
}

// Rows per item column: as tall as the left column (at least board 3's fifteen) before a second
// column, half the menu when that is taller, at most the room below the Menu's top (`roomDp`).
inline int columnRows(int count, int leftDp, int roomDp)
{
    return rowsFor(std::max(0, count), std::max(kMinRows, std::max(0, leftDp) / kRowDp), std::max(0, roomDp) / kRowDp);
}

// Item columns that fit beside the left column in a window `widthDp` wide (4 dp kept at each edge).
inline int shownColumns(int widthDp)
{
    const int chrome = 2 + 2 * kGapDp + kLeftDp + kGapDp + 8; // borders, padding, the left column, gap, edges
    const int n      = (widthDp - chrome + kGapDp) / (kColumnDp + kGapDp);
    return std::max(1, std::min(kMaxShown, n));
}

// ---- the left column ----
enum class Left : unsigned char
{
    Settings,  // runs: opens Settings (Ctrl+P)
    Menu,      // opens: a top-level menu of the classic menu bar (`menu`: its place in the bar)
    Windows,   // opens: every window by name
    StatusBar, // opens: which parts the status area shows
    AutoHide,  // runs: the Auto-hide bars switch (the Menu stays open)
    Reset,     // runs: "Reset the layout" (the bad colour)
    Classic,   // runs: "Use the classic interface" (asks first; at the next login)
    Line,      // a line between groups
    Space      // the room that keeps Reset and Classic at the bottom
};
struct LeftRow
{
    Left kind = Left::Line;
    int  menu = -1;
};
inline bool opens(Left k) { return k == Left::Menu || k == Left::Windows || k == Left::StatusBar; }
inline bool selectable(Left k) { return k != Left::Line && k != Left::Space; }

// The left column for a menu bar whose top-level menus are shown or not (`shown`, in the bar's
// order); `classic`: the switch to the classic interface can be offered.
inline std::vector<LeftRow> leftColumn(const std::vector<bool>& shown, bool classic)
{
    std::vector<LeftRow> rows;
    rows.push_back({ Left::Settings, -1 });
    rows.push_back({ Left::Line, -1 });
    bool any = false;
    for (size_t i = 0; i < shown.size(); ++i)
        if (shown[i])
        {
            rows.push_back({ Left::Menu, int(i) });
            any = true;
        }
    if (any)
        rows.push_back({ Left::Line, -1 });
    rows.push_back({ Left::Windows, -1 });
    rows.push_back({ Left::StatusBar, -1 });
    rows.push_back({ Left::AutoHide, -1 });
    rows.push_back({ Left::Space, -1 });
    rows.push_back({ Left::Line, -1 });
    rows.push_back({ Left::Reset, -1 });
    if (classic)
        rows.push_back({ Left::Classic, -1 });
    return rows;
}

// Its natural height (the space adds nothing).
inline int leftHeightDp(const std::vector<LeftRow>& rows)
{
    int h = 0;
    for (const LeftRow& r : rows)
        h += r.kind == Left::Line ? kLineDp : r.kind == Left::Space ? 0 : kRowDp;
    return h;
}

// ---- a classic menu's items as the right column's rows ----
// One item of a classic menu, as its own callbacks left it (visible, enabled, checked).
struct TreeItem
{
    enum class Type : unsigned char
    {
        Call,      // an item that runs
        Check,     // ... with a check mark
        Branch,    // a submenu
        Separator,
        Other      // a tear-off and the like: not a row
    };
    Type        type = Type::Other;
    std::string name, label, keys;
    bool        visible = true, enabled = true, checked = false;
};
struct ItemRow
{
    std::string label, keys;
    std::string id;   // the command index's id (an item), "submenu:" + its path (a submenu)
    std::string path; // a submenu: its stable path, for its own items' ids
    int         source = -1; // the item it came from
    bool        branch = false, check = false, on = false, off = false;
};

// A label as the command index cleans it (llcommandindex.cpp cleanLabel): whitespace collapsed and
// trimmed, trailing dots, colons and spaces gone.
inline std::string indexLabel(const std::string& label)
{
    std::string out;
    for (char ch : label)
    {
        const bool space = std::isspace(static_cast<unsigned char>(ch)) != 0;
        if (space && (out.empty() || out.back() == ' '))
            continue;
        out += space ? ' ' : ch;
    }
    while (!out.empty() && (out.back() == '.' || out.back() == ':' || out.back() == ' '))
        out.pop_back();
    return out;
}

// One step of an item's stable path: its name, else its clean label (llcommandindex.cpp walkMenu).
inline std::string menuStep(const std::string& name, const std::string& label)
{
    return "/" + (name.empty() ? indexLabel(label) : name);
}
// The command index's id of the item `name` / `label` in the menu at `stablePath` ("" the bar).
inline std::string menuId(const std::string& stablePath, const std::string& name, const std::string& label)
{
    return "menu:" + stablePath + menuStep(name, label);
}

// The rows of a menu whose stable path is `stablePath`: its visible items with a label, in its
// order, one line each; separators are not rows (board 3: the columns flow); classic labels as they
// are, only their outer whitespace trimmed.
inline std::vector<ItemRow> itemRows(const std::vector<TreeItem>& items, const std::string& stablePath)
{
    std::vector<ItemRow> rows;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const TreeItem& t = items[i];
        if (!t.visible || t.type == TreeItem::Type::Separator || t.type == TreeItem::Type::Other || indexLabel(t.label).empty())
            continue;
        ItemRow r;
        const size_t b = t.label.find_first_not_of(" \t\r\n"), e = t.label.find_last_not_of(" \t\r\n");
        r.label  = t.label.substr(b, e - b + 1);
        r.source = int(i);
        r.off    = !t.enabled;
        if (t.type == TreeItem::Type::Branch)
        {
            r.branch = true;
            r.path   = stablePath + menuStep(t.name, t.label);
            r.id     = "submenu:" + r.path;
        }
        else
        {
            r.keys  = t.keys;
            r.id    = menuId(stablePath, t.name, t.label);
            r.check = t.type == TreeItem::Type::Check;
            r.on    = r.check && t.checked;
        }
        rows.push_back(std::move(r));
    }
    return rows;
}

// Typing in the Menu: the first row that can be chosen whose label starts with `prefix` (ASCII
// case-insensitive), -1 when none (or nothing typed).
inline int typeahead(const std::vector<std::string>& labels, const std::vector<bool>& selectable, const std::string& prefix)
{
    if (prefix.empty() || labels.size() != selectable.size())
        return -1;
    auto lower = [](char c) { return char(std::tolower(static_cast<unsigned char>(c))); };
    for (size_t i = 0; i < labels.size(); ++i)
    {
        if (!selectable[i] || labels[i].size() < prefix.size())
            continue;
        bool match = true;
        for (size_t k = 0; k < prefix.size() && match; ++k)
            match = lower(labels[i][k]) == lower(prefix[k]);
        if (match)
            return int(i);
    }
    return -1;
}

enum class Key
{
    Up,
    Down,
    Left,
    Right,
    Enter,
    Escape
};
enum class Do
{
    Nothing, // moved (or nothing to do)
    Show,    // the left selection changed to a row that opens: show its items on the right
    Run,     // run the selection (`inRight`: the item; else the left row)
    Back,    // out of the submenu on the right (the caller pops it and selects again)
    Close    // close the Menu
};

// Where the keyboard is: the left row, and while `inRight` the item on the right (-1: none).
struct Nav
{
    bool inRight = false;
    int  left    = -1;
    int  item    = -1;
};
// What the Menu shows now.
struct Shape
{
    std::vector<bool> left;      // the left column's rows that can be chosen (empty: none)
    std::vector<bool> leftOpens; // ... of those, the ones that open a menu on the right (else they run)
    std::vector<bool> items;     // the right column's rows that can be chosen (not separators or disabled)
    std::vector<int>  col;       // each right row's column (layout(); -1: not shown)
    int               depth = 0; // submenus opened on the right
};

namespace detail
{
inline std::vector<bool> shown(const Shape& s)
{
    std::vector<bool> out(s.items.size(), false);
    for (size_t i = 0; i < s.items.size(); ++i)
        out[i] = s.items[i] && i < s.col.size() && s.col[i] >= 0;
    return out;
}

// The row at the same height in column `to` (or that column's last), then the nearest that can
// be chosen in it, downwards first; -1 when the column does not exist or has none.
inline int across(const Shape& s, int item, int to)
{
    if (item < 0 || item >= int(s.col.size()) || to < 0)
        return -1;
    const int from = s.col[size_t(item)];
    int       row  = 0;
    for (int i = 0; i < item; ++i)
        if (s.col[size_t(i)] == from)
            ++row;
    std::vector<int> rows;
    for (int i = 0; i < int(s.col.size()); ++i)
        if (s.col[size_t(i)] == to)
            rows.push_back(i);
    if (rows.empty())
        return -1;
    const int at = std::min(row, int(rows.size()) - 1);
    for (int k = at; k < int(rows.size()); ++k)
        if (s.items[size_t(rows[size_t(k)])])
            return rows[size_t(k)];
    for (int k = at - 1; k >= 0; --k)
        if (s.items[size_t(rows[size_t(k)])])
            return rows[size_t(k)];
    return -1;
}
} // namespace detail

inline Do key(Nav& nav, Key k, const Shape& s)
{
    const bool               hasLeft = !s.left.empty();
    const std::vector<bool>  items   = detail::shown(s);
    auto opens = [&](int i) { return i >= 0 && i < int(s.leftOpens.size()) && s.leftOpens[size_t(i)]; };
    auto goIn  = [&]()
    {
        const int f = first(items);
        if (f < 0)
            return;
        nav.inRight = true;
        nav.item    = f;
    };
    if (!hasLeft)
        nav.inRight = true;
    switch (k)
    {
        case Key::Up:
        case Key::Down:
        {
            const int d = k == Key::Down ? 1 : -1;
            if (nav.inRight)
            {
                nav.item = move(items, nav.item, d);
                return Do::Nothing;
            }
            nav.left = move(s.left, nav.left, d);
            return opens(nav.left) ? Do::Show : Do::Nothing;
        }
        case Key::Right:
            if (!nav.inRight)
            {
                if (opens(nav.left))
                    goIn();
                return Do::Nothing;
            }
            if (nav.item >= 0 && nav.item < int(s.col.size()))
                if (const int to = detail::across(s, nav.item, s.col[size_t(nav.item)] + 1); to >= 0)
                    nav.item = to;
            return Do::Nothing;
        case Key::Left:
            if (!nav.inRight)
                return Do::Nothing;
            if (nav.item >= 0 && nav.item < int(s.col.size()) && s.col[size_t(nav.item)] > 0)
            {
                if (const int to = detail::across(s, nav.item, s.col[size_t(nav.item)] - 1); to >= 0)
                    nav.item = to;
                return Do::Nothing;
            }
            if (s.depth > 0)
                return Do::Back;
            if (hasLeft)
                nav.inRight = false;
            return Do::Nothing;
        case Key::Enter:
            if (nav.inRight)
                return nav.item >= 0 && nav.item < int(items.size()) && items[size_t(nav.item)] ? Do::Run : Do::Nothing;
            if (nav.left < 0)
                return Do::Nothing;
            if (opens(nav.left))
            {
                goIn();
                return Do::Nothing;
            }
            return Do::Run;
        case Key::Escape:
            return s.depth > 0 ? Do::Back : Do::Close;
    }
    return Do::Nothing;
}
} // namespace ssmenu
