/**
 * @file sscamerapanels.h
 * @brief #703 Panels from camera mode's own Menu (decision 9.3, boards 11 / 11b): which panels the Menu lists,
 *        the band they float in, their default home, the clamps of a move or a resize, camera mode's own saved
 *        places, play's layout put back on leaving, Esc's order and the stream keeping clear of a panel.
 *        Standard headers only (tested by scripts/check/test_camera_panels.cpp). Units: the camera document's
 *        dp from the window's top left.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#ifndef SL_CAMERAPANELS_H
#define SL_CAMERAPANELS_H

#include "ssnewuiwindowwhere.h" // the panel frame's "where it lives" rows (read only)

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace sscampanel
{
// ---- the Menu (decision 9.3) ----

// The panels camera mode's own Menu can list, in its order. Photo Studio is not one: the rail opens from its chip
// and the full window from the rail's last row, so each has one place (decision 9.3, option D turned down).
enum class Panel
{
    Inventory,
    Chat,
};

// SLOT: the Chat panel joins the Menu once the maintainer's chat is ready (decision 6) and has been checked over
// camera mode; its key here is chosen then (decision 9.3). Until then it is not listed and nothing opens it.
constexpr bool kChatReady = false;

// Why a row is greyed (rule 6.2: a greyed row says why).
enum class Why
{
    None,
    NoPanels, // no kit panels to show (the classic interface, or the new interface's RmlUi host abandoned)
    Blocked,  // RLVa (@showinv)
};

struct Row
{
    Panel panel;
    bool  off = false;
    Why   why = Why::None;
};

struct Avail
{
    bool kitPanels = false;       // the native Inventory can open (SSNewUIWindows::nativeOn)
    bool inventory = true;        // RLVa lets Inventory show
    bool chatReady = kChatReady;  // the maintainer's chat panel is ready for camera mode
    bool chat      = true;        // and may show
};

inline bool allowed(const Avail& a, Panel p)
{
    if (!a.kitPanels)
        return false;
    return p == Panel::Inventory ? a.inventory : (a.chatReady && a.chat);
}

inline std::vector<Row> menuRows(const Avail& a)
{
    std::vector<Row> rows;
    const auto row = [&a](Panel p, bool ok)
    {
        Row r{ p };
        r.off = !a.kitPanels || !ok;
        r.why = !a.kitPanels ? Why::NoPanels : !ok ? Why::Blocked : Why::None;
        return r;
    };
    rows.push_back(row(Panel::Inventory, a.inventory));
    if (a.chatReady)
        rows.push_back(row(Panel::Chat, a.chat));
    return rows;
}

// The native window kind a panel is ("inventory", "chat").
inline const char* kindOf(Panel p) { return p == Panel::Inventory ? "inventory" : "chat"; }

// A native window of this kind may show over camera mode (others wait hidden until it ends).
inline bool listedKind(const std::string& kind, bool chatReady = kChatReady)
{
    return kind == "inventory" || (chatReady && kind == "chat");
}

// A panel's smallest size (its kind's, ssnewuiinventory.cpp), dp.
inline void minSize(const std::string& kind, float& w, float& h)
{
    w = kind == "inventory" ? 280.f : 240.f;
    h = kind == "inventory" ? 260.f : 160.f;
}

// Which window of its kind a saved key is: "inventory" 0, "inventory.2" 1, ...
inline int instanceOf(const std::string& key)
{
    const size_t dot = key.rfind('.');
    if (dot == std::string::npos)
        return 0;
    const int n = std::atoi(key.c_str() + dot + 1);
    return n >= 2 && n < 100 ? n - 1 : 0;
}

// ---- geometry ----

struct Rect
{
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
};

// A float is finite, read from its bits (MSVC /fp:fast folds std::isfinite away).
inline bool finite(float v)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    return (bits & 0x7f800000u) != 0x7f800000u;
}
inline bool finite(const Rect& r) { return finite(r.x) && finite(r.y) && finite(r.w) && finite(r.h); }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

// Camera mode's layout as it is now (the camera document, dp).
struct Layout
{
    float W = 0.f, H = 0.f;   // the window
    bool  controlsOpen = false; // the value strip (and its hint row) shows
    bool  barTop       = false; // the camera bar at the top edge
    bool  barAway      = false; // the bar out of the frame (H)
    bool  railRight    = true;  // the Photo Studio rail's side
};

// Where the band's edges sit (dp from the window's edges), as the rail keeps them (sscameraview.cpp #rail).
constexpr float kTopRow      = 70.f;  // under the top row of buttons (#chips 36 + 22, and a gap)
constexpr float kAboveBar    = 100.f; // above the camera bar (28 + 58, and a gap)
constexpr float kAboveStrip  = 198.f; // above the value strip and its hint row (#hints.up 162 + 28 + 8, board 11b)
constexpr float kAboveMarks  = 56.f;  // above the bottom corner marks (bar at the top: the rail's .top bottom)
constexpr float kMargin      = 36.f;  // a home's distance from the side (the corner marks' inner edge)
constexpr float kHomeW       = 300.f; // a home's width (the rail's, board 11b frame 4)
constexpr float kStep        = 24.f;  // each further window of a kind steps in
constexpr float kStreamGap   = 12.f;  // the stream beside a panel

// The band panels float in (decision 9.3): under the top row of buttons and above the value strip, or above the
// camera bar while Controls is closed; with the bar at the top edge, under the bar (and the strip) and above the
// bottom corner marks. The full width: the corner marks sit above or below it.
inline Rect band(const Layout& l)
{
    if (!finite(l.W) || !finite(l.H) || l.W <= 0.f || l.H <= 0.f)
        return Rect{};
    const bool strip = l.controlsOpen && !l.barAway;
    float top = kTopRow, inset = strip ? kAboveStrip : kAboveBar;
    if (l.barTop)
    {
        top   = strip ? kAboveStrip : kAboveBar;
        inset = kAboveMarks;
    }
    top = std::min(top, l.H);
    return Rect{ 0.f, top, l.W, std::max(0.f, l.H - inset - top) };
}

// Kept inside the band: no bigger than it, no smaller than the minimum (unless the band is), moved in. A rect that
// is not finite is the band's top-left corner at the minimum size.
inline Rect clampTo(Rect r, const Rect& b, float minW, float minH)
{
    if (!finite(r))
        r = Rect{ b.x, b.y, minW, minH };
    const float mw = std::min(finite(minW) ? minW : 0.f, b.w), mh = std::min(finite(minH) ? minH : 0.f, b.h);
    r.w = clampf(r.w, mw, b.w);
    r.h = clampf(r.h, mh, b.h);
    r.x = clampf(r.x, b.x, b.right() - r.w);
    r.y = clampf(r.y, b.y, b.bottom() - r.h);
    return r;
}

// The default home of the n-th window of a kind (0 first): on the side the rail is not on, 36 dp in, the rail's
// width and the band's height (board 11b frame 4); a further window steps in.
inline Rect home(const Layout& l, int n)
{
    const Rect  b    = band(l);
    const float step = kStep * float(std::max(0, std::min(n, 8)));
    Rect        r;
    r.w = std::max(0.f, std::min(kHomeW, b.w - 2.f * kMargin));
    r.h = std::max(0.f, b.h - step);
    r.x = l.railRight ? kMargin + step : b.right() - kMargin - r.w - step;
    r.y = b.y + step;
    return clampTo(r, b, r.w, r.h);
}

// A move by the header: the drag stops at the band's edges.
inline Rect moved(const Rect& r0, float dx, float dy, const Rect& b, float minW, float minH)
{
    Rect r = r0;
    r.x += finite(dx) ? dx : 0.f;
    r.y += finite(dy) ? dy : 0.f;
    return clampTo(r, b, minW, minH);
}

// A resize from the bottom-right corner (the grip): the top-left stays; never past the band, never under the minimum.
inline Rect resized(const Rect& r0, float dx, float dy, const Rect& b, float minW, float minH)
{
    Rect r = clampTo(r0, b, minW, minH);
    r.w    = clampf(r.w + (finite(dx) ? dx : 0.f), std::min(minW, b.w), b.right() - r.x);
    r.h    = clampf(r.h + (finite(dy) ? dy : 0.f), std::min(minH, b.h), b.bottom() - r.y);
    return r;
}

// ---- camera mode's own places (decision 9.3: apart from play's) ----

struct Place
{
    std::string key; // the window's saved key ("inventory", "inventory.2")
    Rect        r;
};

inline const Rect* find(const std::vector<Place>& p, const std::string& key)
{
    for (const Place& e : p)
        if (e.key == key)
            return &e.r;
    return nullptr;
}

inline void upsert(std::vector<Place>& p, const std::string& key, const Rect& r)
{
    for (Place& e : p)
        if (e.key == key)
        {
            e.r = r;
            return;
        }
    p.push_back({ key, r });
}

inline void erase(std::vector<Place>& p, const std::string& key)
{
    p.erase(std::remove_if(p.begin(), p.end(), [&key](const Place& e) { return e.key == key; }), p.end());
}

// "inventory:36,70,300,452;inventory.2:...", dp rounded to whole numbers.
inline std::string encode(const std::vector<Place>& p)
{
    std::string out;
    for (const Place& e : p)
    {
        if (!finite(e.r))
            continue;
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%s%s:%d,%d,%d,%d", out.empty() ? "" : ";", e.key.c_str(), int(e.r.x + 0.5f),
                      int(e.r.y + 0.5f), int(e.r.w + 0.5f), int(e.r.h + 0.5f));
        out += buf;
    }
    return out;
}

inline bool validKey(const std::string& k)
{
    if (k.empty() || k.size() > 32)
        return false;
    for (char c : k)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_'))
            return false;
    return true;
}

// Garbage entries are left out (the saved string itself is not touched); a whole garbage string gives none.
inline std::vector<Place> decode(const std::string& s)
{
    std::vector<Place> out;
    size_t at = 0;
    while (at <= s.size())
    {
        size_t end = s.find(';', at);
        if (end == std::string::npos)
            end = s.size();
        const std::string part  = s.substr(at, end - at);
        const size_t      colon = part.find(':');
        if (colon != std::string::npos && validKey(part.substr(0, colon)))
        {
            float       v[4] = {};
            int         n    = 0;
            const char* p    = part.c_str() + colon + 1;
            bool        ok   = true;
            for (; n < 4 && ok; ++n)
            {
                char* stop = nullptr;
                const double d = std::strtod(p, &stop);
                ok = stop != p && finite(float(d)) && d > -100000.0 && d < 100000.0; // nan / inf: refused (by bits)
                v[n] = float(d);
                p    = stop;
                if (n < 3)
                    ok = ok && *p == ',' && (++p, true);
            }
            ok = ok && n == 4 && *p == '\0' && v[2] > 0.f && v[3] > 0.f;
            if (ok && !find(out, part.substr(0, colon)))
                out.push_back({ part.substr(0, colon), Rect{ v[0], v[1], v[2], v[3] } });
        }
        at = end + 1;
    }
    return out;
}

// ---- play's layout (rule 2.8: leaving puts play's layout back) ----

enum class Close
{
    Hide,  // play's own window: hidden for the rest of camera mode, back on leaving
    Close, // opened in camera mode: closed, at its play place
};

struct LeaveAct
{
    std::string key;
    bool        close = false; // opened in camera mode: closed (else play's window, put back and kept)
    Rect        play;          // where play has it (its rect in the framework's units)
};

// The windows camera mode showed, each with where play has it. A camera placement is never play's.
class Session
{
public:
    // Camera mode begins: the listed windows play has open, with their rects.
    void enter(const std::vector<std::pair<std::string, Rect>>& openInPlay)
    {
        mT.clear();
        for (const auto& [key, r] : openInPlay)
            mT.push_back({ key, true, r, false });
    }
    // Shown in camera mode; `playIfNew` is its play place when the session meets it first (where the framework
    // opened it), kept from then on.
    void shown(const std::string& key, const Rect& playIfNew)
    {
        if (Entry* e = get(key))
        {
            e->shown = true;
            return;
        }
        mT.push_back({ key, false, playIfNew, true });
    }
    bool tracked(const std::string& key) const { return getc(key) != nullptr; }
    bool openInPlay(const std::string& key) const { const Entry* e = getc(key); return e && e->playOpen; }
    bool isShown(const std::string& key) const { const Entry* e = getc(key); return e && e->shown; }
    // Closed in camera mode (its close, Esc, the Menu again): what to do, and its play place.
    Close close(const std::string& key, Rect* play = nullptr)
    {
        Entry* e = get(key);
        if (!e)
            return Close::Close;
        if (play)
            *play = e->play;
        if (e->playOpen)
        {
            e->shown = false;
            return Close::Hide;
        }
        forget(key);
        return Close::Close;
    }
    // Gone by another way (closed by the framework): forgotten.
    void forget(const std::string& key)
    {
        mT.erase(std::remove_if(mT.begin(), mT.end(), [&key](const Entry& e) { return e.key == key; }), mT.end());
    }
    std::vector<std::string> shownKeys() const
    {
        std::vector<std::string> out;
        for (const Entry& e : mT)
            if (e.shown)
                out.push_back(e.key);
        return out;
    }
    // Camera mode ends: play's windows back where play has them, the others closed there.
    std::vector<LeaveAct> leave()
    {
        std::vector<LeaveAct> out;
        for (const Entry& e : mT)
            out.push_back({ e.key, !e.playOpen, e.play });
        mT.clear();
        return out;
    }

private:
    struct Entry
    {
        std::string key;
        bool        playOpen = false;
        Rect        play;
        bool        shown = false;
    };
    Entry* get(const std::string& key)
    {
        for (Entry& e : mT)
            if (e.key == key)
                return &e;
        return nullptr;
    }
    const Entry* getc(const std::string& key) const
    {
        for (const Entry& e : mT)
            if (e.key == key)
                return &e;
        return nullptr;
    }
    std::vector<Entry> mT;
};

// ---- a press's release ----

// Who a left release belongs to after a press on a panel. A move or a resize that ends with its own release
// leaves nothing behind (the next release anywhere is camera mode's); one cancelled by a right press or Esc while
// the left is still held swallows that left's release, once. A press on a row whose item the drag tool took:
// its release is the drop's.
class Presses
{
public:
    void dragStart() { mDrag = true; mLeft = mSwallow = false; }
    bool dragging() const { return mDrag; }
    bool dragRelease()
    {
        const bool was = mDrag;
        mDrag = mLeft = mSwallow = false;
        return was;
    }
    void dragCancel()
    {
        if (mDrag)
            mSwallow = true;
        mDrag = false;
    }
    void pressLeft() { mLeft = true; }
    bool pressedLeft() const { return mLeft; }
    void swallowNextLeft() { mSwallow = true; }
    void handedToDragTool() { mLeft = mSwallow = false; }
    // The app lost focus (or the mouse) mid-press: its release will not come; nothing is pending.
    void lost() { mDrag = mLeft = mSwallow = false; }
    // A left release: the panel's (true), once; else camera mode's.
    bool releaseLeft()
    {
        const bool mine = mLeft || mSwallow;
        mLeft = mSwallow = false;
        return mine;
    }

private:
    bool mDrag = false, mLeft = false, mSwallow = false;
};

// A move or a resize went past the slop (a click on the header stores no place).
inline bool movedPast(const Rect& r0, const Rect& r, float slop)
{
    if (!finite(r0) || !finite(r))
        return false;
    const auto d = [](float a, float b) { return a > b ? a - b : b - a; };
    return d(r0.x, r.x) > slop || d(r0.y, r.y) > slop || d(r0.w, r.w) > slop || d(r0.h, r.h) > slop;
}

// The panels' raise order (each press or open raises one): Esc closes the front-most.
class Raises
{
public:
    void raise(const std::string& key)
    {
        for (auto& e : mOrder)
            if (e.first == key)
            {
                e.second = ++mSerial;
                return;
            }
        mOrder.push_back({ key, ++mSerial });
    }
    // The front-most of `keys` (one never raised counts as the back, the last such the front of those).
    std::string front(const std::vector<std::string>& keys) const
    {
        std::string   best;
        std::uint64_t at = 0;
        for (const std::string& k : keys)
        {
            std::uint64_t z = 0;
            for (const auto& e : mOrder)
                if (e.first == k)
                    z = e.second;
            if (best.empty() || z >= at)
            {
                best = k;
                at   = z;
            }
        }
        return best;
    }
    void clear() { mOrder.clear(); }

private:
    std::vector<std::pair<std::string, std::uint64_t>> mOrder;
    std::uint64_t                                      mSerial = 0;
};

// ---- play's window state (rule 2.8; merge with tasks 17b / 17c) ----

// What the window framework keeps of a window's place (ssnewuiwindow.h, its own fields): its dock spot (0 none)
// and the spot it wants, where it floats, where it shows, its spot's rect and its open rect, out beside its pin,
// folded, collapsed to its edge tab, stretched, its place among its spot's tabs and whether it is the one showing.
struct Frame
{
    int  spot = 0, want = 0;
    Rect flt, rect, dock, open;
    bool borrowed = false, minimised = false, collapsed = false, stretch = false, front = false;
    int  order = 0;
};

inline bool sameRect(const Rect& a, const Rect& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }
inline bool sameFrame(const Frame& a, const Frame& b)
{
    return a.spot == b.spot && a.want == b.want && sameRect(a.flt, b.flt) && sameRect(a.rect, b.rect) && sameRect(a.dock, b.dock)
           && sameRect(a.open, b.open) && a.borrowed == b.borrowed && a.minimised == b.minimised && a.collapsed == b.collapsed
           && a.stretch == b.stretch && a.front == b.front && a.order == b.order;
}

enum class Take
{
    Borrow, // docked: shown elsewhere for a while (the framework's "out beside its pin"); its group, spot, tab order,
            // shown tab, collapse and stretch stay as they are, so nothing at its spot moves or hands a tab on
    Float,  // floating: floats wanting no spot (the framework's relayout never docks it with a camera rect)
};
struct Taken
{
    Take  how;
    Frame f; // the frame while camera mode shows it (unfolded)
};

inline Taken take(const Frame& play)
{
    Frame f     = play;
    f.minimised = false;
    if (play.spot != 0)
    {
        f.borrowed = true;
        return { Take::Borrow, f };
    }
    f.want     = 0;
    f.borrowed = false;
    return { Take::Float, f };
}

enum class Back
{
    AtSpot, // docked at its spot: back there (its spot's rect), as the tab it was, nothing stored
    Rect,   // floating, or docked but out beside its pin in play: back at the rect it showed at
};
inline Back back(const Frame& play) { return play.spot != 0 && !play.borrowed ? Back::AtSpot : Back::Rect; }

// A window camera mode opened (it may have joined its saved spot's tabs as it opened): what it closes as, as if it
// never opened -- floating, wanting that spot at its own size, not the tab showing there (so closing it hands no
// tab on and stores what play had).
inline Frame closedState(const Frame& opened)
{
    Frame f = opened;
    if (f.spot != 0)
    {
        f.want = f.spot;
        f.rect = f.flt;
    }
    f.spot     = 0;
    f.borrowed = false;
    f.front    = false;
    return f;
}

// Play's layout as camera mode found it: every window's frame, by its saved key. On leaving, each window play still
// has gets its own back, whatever camera mode or the framework did meanwhile (a join when camera mode opened a
// window at a spot, a relayout when the window was resized); windows opened in camera mode are not in it.
class PlayBook
{
public:
    void enter(const std::vector<std::pair<std::string, Frame>>& frames) { mFrames = frames; }
    const Frame* find(const std::string& key) const
    {
        for (const auto& e : mFrames)
            if (e.first == key)
                return &e.second;
        return nullptr;
    }
    // Of the windows now (key, frame), those in the book whose frame differs from it.
    std::vector<std::string> toRestore(const std::vector<std::pair<std::string, Frame>>& now) const
    {
        std::vector<std::string> out;
        for (const auto& [key, f] : now)
            if (const Frame* b = find(key); b && !sameFrame(*b, f))
                out.push_back(key);
        return out;
    }
    void clear() { mFrames.clear(); }

private:
    std::vector<std::pair<std::string, Frame>> mFrames;
};

// ---- Esc (rule 2.7: popover, field, panel, mode) ----

enum class Esc
{
    Popup, // camera mode's popover, menu or card closes
    Field, // a panel's field lets go of the keys
    Panel, // the front panel closes
    Mode,  // camera mode ends
};

inline Esc escape(bool popupOpen, bool fieldTyping, bool panelShown)
{
    return popupOpen ? Esc::Popup : fieldTyping ? Esc::Field : panelShown ? Esc::Panel : Esc::Mode;
}

// ---- the stream beside a panel (decision 9.3: it moves to the panel's inner edge, as beside the Chat panel) ----

// The stream's distance from its edge (left, or right when `right`), dp: 36, or past a panel on its side whose
// height meets the stream's (`top` .. `bottom`, dp from the window's top).
inline float streamInset(bool right, const std::vector<Rect>& panels, float W, float top, float bottom)
{
    float inset = kMargin;
    if (!finite(W) || W <= 0.f)
        return inset;
    for (const Rect& p : panels)
    {
        if (!finite(p) || p.w <= 0.f || p.h <= 0.f || p.bottom() <= top || p.y >= bottom)
            continue;
        const float centre = p.x + p.w * 0.5f;
        if (!right && centre < W * 0.5f)
            inset = std::max(inset, p.right() + kStreamGap);
        else if (right && centre >= W * 0.5f)
            inset = std::max(inset, W - p.x + kStreamGap);
    }
    return inset;
}

// ---- the panel's "where it lives" menu in camera mode ----

struct WhereRow
{
    sswhere::Choice choice;
    std::string     label;
    bool            check = false, on = false, lineAbove = false, off = false;
};

// Play's rows (ssnewuiwindowwhere.h), floating: docking is greyed with its reason (decision 9.3: "Docking is greyed
// here, with its reason", rule 6.2), Float ticked, `firstPlace` (back to camera mode's home) after it, and the
// classic window, which cannot draw over camera mode, greyed last.
inline std::vector<WhereRow> whereRows(const std::string& kind, const std::string& notHere, const std::string& firstPlace)
{
    sswhere::Context c;
    c.kind    = kind;
    c.now     = sswhere::Placement::Floating;
    c.canDock = true;
    std::vector<WhereRow> out;
    for (const sswhere::Row& r : sswhere::rows(c))
    {
        WhereRow w{ r.choice, r.label, r.check, r.on, r.lineAbove, false };
        if (r.choice == sswhere::Choice::DockLeft || r.choice == sswhere::Choice::DockRight || r.choice == sswhere::Choice::DockBottom
            || r.choice == sswhere::Choice::Classic)
        {
            w.off   = true;
            w.on    = false;
            w.label = std::string(r.label) + " (" + notHere + ")";
        }
        out.push_back(w);
        if (r.choice == sswhere::Choice::Float)
            out.push_back({ sswhere::Choice::ResetPlace, firstPlace, false, false, false, false });
    }
    return out;
}

// A where row that does something in camera mode.
inline bool runs(sswhere::Choice c) { return c == sswhere::Choice::Float || c == sswhere::Choice::ResetPlace; }
} // namespace sscampanel

#endif // SL_CAMERAPANELS_H
