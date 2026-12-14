// #703 The window parts' rules (decision 26, board 26): what every kit window's shared parts decide, std only so the
// rule tests (scripts/check/test_newui_parts.cpp) and the lab use them as the viewer does.
// - the context menu (SSNewUIWindow::showMenu): where it opens, on the windows' screen clear of the bars (it may spill past
//   its window), its submenus beside it;
// - the list: how many whole rows fit, one measure for every window;
// - the Esc ladder (rule 2.7): an open question answers first, then a menu closes, then a popover of the window's own,
//   then the typed search empties,
//   then the field lets go, then the window lets go; Esc never closes a window;
// - a window question's keys (SSNewUIWindow::ask): Enter the plan's default after the guard, never a destructive
//   answer (ssdialog::plan), Esc the safe answer.
#pragma once

#include "ssnewuidialogrules.h"
#include "ssnewuikitvalues.h"
#include "ssnewuiwindowdock.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace ssparts
{
// A row of a window's context menu: a label, its keys (a muted hint), a separator before it, a check mark (on or
// off), greyed, or an answer that destroys (the bad colour).
struct MenuRow
{
    std::string label, keys;
    bool        sep = false, check = false, on = false, off = false, bad = false;
    std::string icon; // an icon before the label: its element's classes (the gesture window's "gic snd"); "" none
    std::string note; // a value the row shows at its right, muted (Profile's Copy rows: what they copy); not a key
    // stage 2: what picking the row does (else the menu's pick gets its index), and the rows of its submenu (a branch:
    // it opens them beside it and runs nothing). `branch` is set from `sub` when the menu shows it (bound for its chevron).
    std::function<void()> run;
    std::vector<MenuRow>  sub;
    bool                  branch = false;
};

constexpr float kMenuWidthDp = 190.f;
constexpr float kMenuSepDp   = 9.f; // a separator line: 1 dp with 4 dp above and below (the kit's .menu .sep)

inline float rowHeight(const MenuRow& r)
{
    return float(sskit::kRowDp) + (r.sep ? kMenuSepDp : 0.f);
}

inline float menuHeight(const std::vector<MenuRow>& rows)
{
    float h = float(2 * sskit::kMenuInsetDp + 2);
    for (const MenuRow& r : rows)
        h += rowHeight(r);
    return h;
}

// The most a menu level may take of a body `bodyH` dp tall (it scrolls past that).
inline float menuCap(float bodyH)
{
    return std::max(0.f, bodyH - 8.f);
}

// A menu `w` x `h` dp's top left in the body (dp) for a press at x, y: kept inside the body's width, and opened above
// the press when it would pass the bottom (at the top when it is taller than the body).
inline void placeMenu(float x, float y, float w, float bodyW, float bodyH, float h, float& outX, float& outY)
{
    outX = std::clamp(x, 0.f, std::max(0.f, bodyW - w));
    outY = y + h > bodyH ? std::max(0.f, y - h) : y;
}

// Whole rows of `rowDp` a viewport of `viewportDp` shows: at least one, at most `most` (at least one).
inline int listRows(float viewportDp, float rowDp, int most)
{
    const int fit = rowDp > 0.f ? int(std::floor(viewportDp / rowDp)) : 1;
    return std::clamp(fit, 1, std::max(1, most));
}

inline float listHeight(int rows, float rowDp)
{
    return float(rows) * rowDp;
}

// A list whose lines are not all one height (a section line 28 dp, a dense row 22): `height(line)` gives each.
// How many lines from `first` show whole in `h` dp (at least one while there is one).
template <class L, class H> int fitFrom(const std::vector<L>& ls, int first, float h, H height)
{
    int   n    = 0;
    float used = 0.f;
    for (size_t i = size_t(first < 0 ? 0 : first); i < ls.size(); ++i)
    {
        if (n > 0 && used + height(ls[i]) > h)
            break;
        used += height(ls[i]);
        ++n;
    }
    return n;
}

// The furthest the list scrolls: the first line from which the last still shows.
template <class L, class H> int lastFirst(const std::vector<L>& ls, float h, H height)
{
    size_t first = ls.size();
    float  used  = 0.f;
    while (first > 0 && used + height(ls[first - 1]) <= h)
        used += height(ls[--first]);
    return int(first == ls.size() && first > 0 ? first - 1 : first);
}

// The first line to show so that line `i` shows, scrolling as little as it takes.
template <class L, class H> int revealFirst(const std::vector<L>& ls, int first, int i, float h, H height)
{
    if (i < first)
        return i;
    while (first < i)
    {
        float used = 0.f;
        for (int k = first; k <= i && size_t(k) < ls.size(); ++k)
            used += height(ls[size_t(k)]);
        if (used <= h)
            break;
        ++first;
    }
    return first;
}

// What Esc does in a window now (rule 2.7), most local first.
enum class Esc
{
    Answer,     // a question shows: its safe answer (dialogKey)
    CloseMenu,  // a context menu is open: it closes, nothing else
    ClosePopover, // a popover of the window's own (Chat's emoji picker, its suggestions): it closes (closePopover)
    ClearField, // a search field holds text: it empties
    LeaveField, // an empty field: it lets go, and the window with it
    LetGo       // no field: the window lets go (never closes)
};

inline Esc escStep(bool menuOpen, bool dialogOpen, bool inField, bool fieldHasText, bool popoverOpen = false)
{
    if (dialogOpen)
        return Esc::Answer;
    if (menuOpen)
        return Esc::CloseMenu;
    if (popoverOpen)
        return Esc::ClosePopover;
    if (inField)
        return fieldHasText ? Esc::ClearField : Esc::LeaveField;
    return Esc::LetGo;
}

// A window question's key: the answer (an index into its buttons) Enter or Esc gives, or -1. Enter waits out the
// guard after the question showed (a key meant for the window does not answer it) and is never a destructive answer
// (the plan's enter is -1 then); Esc is the safe answer at once.
constexpr double kDialogGuardSec = 0.5;

inline int dialogKey(const ssdialog::Plan& plan, bool enter, double secondsOpen)
{
    if (!enter)
        return plan.esc;
    return secondsOpen < kDialogGuardSec ? -1 : plan.enter;
}
// A question a window asks over its own body (SSNewUIWindow::ask): a title, a message, its answers in form order
// (ssdialog::plan lays them out: the filled one last, Enter never a destructive answer), and what to do with the
// answer (an index into `buttons`, or -1 when nothing safe answers it).
struct Question
{
    std::string                   title, message;
    std::vector<ssdialog::Button> buttons;
    std::function<void(int)>      answer;
};

// A window's questions, one showing at a time, each answered exactly once. An answer is taken off the queue before
// its callback runs, so the callback may ask again or close the window.
class QuestionQueue
{
public:
    void push(Question q)
    {
        mQueue.push_back({ std::move(q), {} });
        mQueue.back().plan = ssdialog::plan(mQueue.back().q.buttons, false);
    }
    bool                  empty() const { return mQueue.empty(); }
    const Question&       front() const { return mQueue.front().q; }
    const ssdialog::Plan& plan() const { return mQueue.front().plan; }
    // Answers the question showing with its button `index`; false (nothing answered) when none shows or the index
    // is not one of its buttons.
    bool answer(int index)
    {
        if (mQueue.empty() || index < 0 || index >= int(mQueue.front().q.buttons.size()))
            return false;
        std::function<void(int)> cb = std::move(mQueue.front().q.answer);
        mQueue.erase(mQueue.begin());
        if (cb)
            cb(index);
        return true;
    }
    // The window closes: every question still waiting gets its safe answer (its plan's esc), each once.
    void closeAll()
    {
        std::vector<Entry> all;
        all.swap(mQueue);
        for (Entry& e : all)
            if (e.q.answer)
                e.q.answer(e.plan.esc);
    }

private:
    struct Entry
    {
        Question       q;
        ssdialog::Plan plan;
    };
    std::vector<Entry> mQueue;
};
// What the question's card shows (bound by ssparts::bindQuestion, ssnewuipartsbind.h): its answers as the plan lays
// them out, the filled one (Enter's) last, an answer that destroys drawn plain in the bad colour.
struct DlgButton
{
    std::string label;
    bool        primary = false, bad = false;
    int         index = -1; // into the question's buttons
};
struct QuestionView
{
    bool                   on = false;
    std::string            title, message;
    std::vector<DlgButton> buttons;
    int                    hot = -1; // the answer the keyboard ring is on (its index), -1 none: Enter gives the default
};

inline void viewOf(const QuestionQueue& queue, QuestionView& v)
{
    v.on = !queue.empty();
    v.buttons.clear();
    if (!v.on)
        return;
    const Question&       q = queue.front();
    const ssdialog::Plan& p = queue.plan();
    v.hot                   = -1;
    v.title                 = q.title;
    v.message               = q.message;
    for (int i : p.order)
        v.buttons.push_back({ q.buttons[size_t(i)].label, i == p.enter, q.buttons[size_t(i)].destructive, i });
}

// Tab / Shift+Tab or Right / Left over a question's answers (dir +1 / -1), in the order they are laid out, wrapping;
// from none, forward is the first and back the last. The answer the ring is on after the move (its index), -1 for none.
inline int answerStep(QuestionView& v, int dir)
{
    const int n = int(v.buttons.size());
    if (!v.on || n == 0)
        return v.hot = -1;
    int at = -1;
    for (int i = 0; i < n; ++i)
        if (v.buttons[size_t(i)].index == v.hot)
            at = i;
    at = at < 0 ? (dir > 0 ? 0 : n - 1) : (at + (dir > 0 ? 1 : n - 1)) % n;
    return v.hot = v.buttons[size_t(at)].index;
}

// Puts the framework's parts (the kit's <wdlg/> question card and <wmenu/> context menu templates) first in the
// document's model element, so their bindings are the window's model's. False when the document has no element for
// that model (no parts: the caller says so).
inline bool withWindowParts(std::string& rml, const std::string& model)
{
    const std::string attr = "data-model=\"" + model + "\"";
    const size_t      at   = rml.find(attr);
    const size_t      gt   = at == std::string::npos ? std::string::npos : rml.find('>', at);
    if (gt == std::string::npos)
        return false;
    rml.insert(gt + 1, "<wdlg/><wmenu/>");
    return true;
}

// What a window's context menu shows (bound by ssparts::bindMenu): its levels, the menu and each submenu open from it,
// in the window (dp from its top left), each with the row the keys are on (-1: none) and the branch it opened (-1).
struct MenuLevel
{
    std::vector<MenuRow> rows;
    float                x = 0.f, y = 0.f, w = kMenuWidthDp, h = 0.f; // h: its height, capped to the body (it scrolls)
    int                  hot = -1, open = -1, depth = 0;
    bool                 keyed = false; // the keys chose `hot` (not the pointer resting on it): Enter may pick it
    float                scroll = 0.f;  // how far it is scrolled (dp), as last read: a submenu opens level with its row as shown
    bool                 checks = false; // a row of it can carry a tick: every row keeps the tick's room (the labels line up)
};
// Where a window's menu may go, in the window's own coordinates (dp from its top left): the screen in the main window (the
// owner, 2026-11-30: a menu spills past its window, as the old ones did); the window itself once it is out on its own.
struct MenuBounds
{
    float left = 0.f, top = 0.f, right = 0.f, bottom = 0.f;
};
// A menu's room: the windows' screen (under the top bar) less the bars kept clear of it (the pin bars at the sides and
// the bottom, the top bar placed at the bottom: SSNewUIWindows::setKeepClear), `inset` dp in, in the coordinates of a
// window whose top left is at x0, y0 (dp), so the ends of a tall menu never sit under a bar.
inline MenuBounds roomOn(const sswin::Screen& screen, const std::vector<sswin::Clear>& clear, float x0, float y0, float inset = 4.f)
{
    MenuBounds b{ screen.left, screen.top, screen.right, screen.bottom };
    for (const sswin::Clear& c : clear)
        switch (c.side)
        {
            case sswin::Side::Left: b.left = std::max(b.left, c.r.x + c.r.w); break;
            case sswin::Side::Right: b.right = std::min(b.right, c.r.x); break;
            case sswin::Side::Bottom: b.bottom = std::min(b.bottom, c.r.y); break;
        }
    b.left += inset - x0;
    b.top += inset - y0;
    b.right  = std::max(b.left, b.right - inset - x0);
    b.bottom = std::max(b.top, b.bottom - inset - y0);
    return b;
}

struct MenuView
{
    bool                   on = false;
    std::vector<MenuLevel> levels;
    MenuBounds             bounds; // what it opened in: its submenus keep to it
};

inline bool pickable(const MenuRow& r)
{
    return !r.off;
}

inline int firstPickable(const std::vector<MenuRow>& rows)
{
    for (size_t i = 0; i < rows.size(); ++i)
        if (pickable(rows[i]))
            return int(i);
    return -1;
}

// A classic tick item that names both its states ("Block/Unblock") is an action, not an option (the design owner,
// 2026-12-01): it shows the one it does now ("Block", or "Unblock" while it is on), without a tick. True when it was one.
inline bool asAction(MenuRow& r)
{
    const size_t slash = r.label.find('/');
    if (!r.check || slash == std::string::npos || r.label.find('/', slash + 1) != std::string::npos)
        return false;
    auto trim = [](std::string s)
    {
        const size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
        return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
    };
    const std::string off = trim(r.label.substr(0, slash)), on = trim(r.label.substr(slash + 1));
    if (off.empty() || on.empty())
        return false;
    r.label = r.on ? on : off;
    r.check = r.on = false;
    return true;
}

// A classic menu's entry that destroys, by its name (the menus' XML): Block, Block/Unblock and Remove friend, in the bad
// colour as the viewer's own menus have them (decision 7, rule 6.5).
inline bool classicDestroys(std::string name)
{
    for (char& c : name)
        c = c == ' ' ? '_' : char(std::tolower(static_cast<unsigned char>(c)));
    return name == "block" || name == "block_unblock" || name == "remove_friend" || name == "remove_friends";
}

inline MenuLevel levelOf(std::vector<MenuRow> rows, int depth, float w, float bodyH)
{
    MenuLevel l;
    for (MenuRow& r : rows)
        r.branch = !r.sub.empty();
    l.rows   = std::move(rows);
    l.checks = std::any_of(l.rows.begin(), l.rows.end(), [](const MenuRow& r) { return r.check; });
    l.w      = w;
    l.h     = std::min(menuHeight(l.rows), menuCap(bodyH));
    l.depth = depth;
    return l;
}

// Row `row`'s top in its level (dp from the level's top), its separator above it included.
inline float rowTop(const MenuLevel& l, int row)
{
    float y = float(sskit::kMenuInsetDp + 1);
    for (int i = 0; i < row && size_t(i) < l.rows.size(); ++i)
        y += rowHeight(l.rows[size_t(i)]);
    if (row >= 0 && size_t(row) < l.rows.size() && l.rows[size_t(row)].sep)
        y += kMenuSepDp;
    return y;
}

// A submenu `subH` dp tall for row `row` of `parent`, inside `b`: right of its parent, overlapping it by the inset; to its
// left when it would pass the right edge; its first row level with the branch row, kept inside. (Room on neither side
// moves the parent first: openSub.)
inline void placeSub(const MenuLevel& parent, int row, float subH, const MenuBounds& b, float& outX, float& outY)
{
    const float inset = float(sskit::kMenuInsetDp);
    outX              = parent.x + parent.w - inset;
    if (outX + parent.w > b.right)
        outX = parent.x - parent.w + inset;
    outX = std::clamp(outX, b.left, std::max(b.left, b.right - parent.w));
    outY = parent.y + rowTop(parent, row) - parent.scroll - (inset + 1.f);
    outY = std::max(b.top, std::min(outY, b.bottom - subH));
}

// The menu opened for a press at x, y inside `b`: placed inside it, `widthDp` wide and no taller than it (menuCap). Opened
// by the pointer no row is hot until a key moves (nothing looks keyboard-focused); by the keys (`byKeys`: Shift+F10, a
// More from the keyboard) the first row that can be picked is. No rows: it does not open.
inline void menuViewOf(const std::vector<MenuRow>& rows, float x, float y, const MenuBounds& b, MenuView& v,
                       float widthDp = kMenuWidthDp, bool byKeys = false)
{
    v.levels.clear();
    v.bounds = b;
    v.on     = !rows.empty();
    if (!v.on)
        return;
    MenuLevel l = levelOf(rows, 0, widthDp, b.bottom - b.top);
    placeMenu(x - b.left, y - b.top, widthDp, b.right - b.left, b.bottom - b.top, l.h, l.x, l.y);
    l.x += b.left;
    l.y += b.top;
    l.hot   = byKeys ? firstPickable(l.rows) : -1;
    l.keyed = byKeys;
    v.levels.push_back(std::move(l));
}
// The same inside a window of w x h dp whose body starts `top` dp down (the menu kept in the body, never over the header).
inline void menuViewOf(const std::vector<MenuRow>& rows, float x, float y, float w, float h, MenuView& v, float top = 0.f,
                       float widthDp = kMenuWidthDp, bool byKeys = false)
{
    menuViewOf(rows, x, y, MenuBounds{ 0.f, top, w, std::max(top, h) }, v, widthDp, byKeys);
}

inline void closeMenuView(MenuView& v)
{
    v.on = false;
    v.levels.clear();
}

// Up (-1) or Down (+1) in the deepest level: the next row that can be picked, staying put at the ends (the first key
// from none: Down the first row, Up the last); the hot row after the move.
inline int menuStep(MenuView& v, int dir)
{
    if (v.levels.empty())
        return -1;
    MenuLevel& l = v.levels.back();
    const int  n = int(l.rows.size());
    for (int i = l.hot < 0 ? (dir > 0 ? 0 : n - 1) : l.hot + dir; i >= 0 && i < n; i += dir)
        if (pickable(l.rows[size_t(i)]))
        {
            l.keyed = true;
            return l.hot = i;
        }
    l.keyed = l.hot >= 0; // (at an end: the keys keep the row they are on)
    return l.hot;
}

// The row Enter picks: the deepest level's hot row when the keys chose it, else -1 (a row the pointer only rests on is
// not Enter's: the key goes on, to a field that is typing; final review I2).
inline int keyedHot(const MenuView& v)
{
    if (v.levels.empty())
        return -1;
    const MenuLevel& l = v.levels.back();
    return l.keyed ? l.hot : -1;
}

namespace detail
{
inline void openSub(MenuView& v, size_t at, int row, bool byKeys)
{
    const MenuBounds& b = v.bounds;
    v.levels.resize(at + 1);
    MenuLevel& p = v.levels[at];
    p.open       = row;
    // room on neither side for the submenu: the menu moves left so it opens beside it (as far as the room allows),
    // neither covering the other
    const float inset = float(sskit::kMenuInsetDp);
    if (p.x + 2.f * p.w - inset > b.right && p.x - p.w + inset < b.left)
        p.x = std::max(b.left, b.right - 2.f * p.w + inset);
    MenuLevel l = levelOf(p.rows[size_t(row)].sub, int(at) + 1, p.w, b.bottom - b.top);
    placeSub(p, row, l.h, b, l.x, l.y);
    l.hot   = byKeys ? firstPickable(l.rows) : -1;
    l.keyed = byKeys;
    v.levels.push_back(std::move(l));
}
} // namespace detail

// Right or Enter on the deepest level's hot row: a branch opens its submenu, its first row hot. False: not a branch.
inline bool menuOpenSub(MenuView& v, bool byKeys = true)
{
    if (v.levels.empty())
        return false;
    const size_t at  = v.levels.size() - 1;
    const int    hot = v.levels[at].hot;
    if (hot < 0 || size_t(hot) >= v.levels[at].rows.size())
        return false;
    const MenuRow& r = v.levels[at].rows[size_t(hot)];
    if (!r.branch || !pickable(r))
        return false;
    detail::openSub(v, at, hot, byKeys);
    return true;
}

// The pointer over row `row` of level `depth`: the deeper levels close, it is hot, and a branch opens its submenu (no
// row hot in it).
inline void menuHover(MenuView& v, int depth, int row)
{
    if (depth < 0 || size_t(depth) >= v.levels.size())
        return;
    MenuLevel& l = v.levels[size_t(depth)];
    if (row < 0 || size_t(row) >= l.rows.size())
        return;
    if (l.open == row && v.levels.size() > size_t(depth) + 1)
        return; // (its submenu already shows)
    v.levels.resize(size_t(depth) + 1);
    v.levels[size_t(depth)].open  = -1;
    v.levels[size_t(depth)].hot   = pickable(v.levels[size_t(depth)].rows[size_t(row)]) ? row : -1;
    v.levels[size_t(depth)].keyed = false;
    const MenuRow& r = v.levels[size_t(depth)].rows[size_t(row)];
    if (r.branch && pickable(r))
        detail::openSub(v, size_t(depth), row, false);
}
// (the window-sized forms: as opened, inside a window of w x h dp whose body starts `top` dp down)
inline bool menuOpenSub(MenuView& v, float winW, float winH, float top, bool byKeys = true)
{
    v.bounds = MenuBounds{ 0.f, top, winW, std::max(top, winH) };
    return menuOpenSub(v, byKeys);
}
inline void menuHover(MenuView& v, int depth, int row, float winW, float winH, float top)
{
    v.bounds = MenuBounds{ 0.f, top, winW, std::max(top, winH) };
    menuHover(v, depth, row);
}

// Left, or Esc with a submenu open: the deepest submenu closes, its parent keeps its row. False: none open.
inline bool menuCloseSub(MenuView& v)
{
    if (v.levels.size() < 2)
        return false;
    v.levels.pop_back();
    v.levels.back().open = -1;
    return true;
}
} // namespace ssparts
