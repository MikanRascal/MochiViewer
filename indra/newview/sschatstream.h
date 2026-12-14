/**
 * @file sschatstream.h
 * @brief The stream's rules (#703, decision 6.6, rules 2.6, 8.6, 8.8 and 9.4), pure and host-tested
 *        (scripts/check/test_newui_stream.cpp, the newui-stream check). Shared by camera mode's chat
 *        line (sscamerachat.h, decision 9.2) and the new interface's stream over the world
 *        (ssnewuistream.h):
 *         - the lines: the newest five, each about 15 s, fading over its last second; a burst (the
 *           same sender saying the same words again within 10 s) folds into its line with a count
 *           ("x 6"), in its place, its life renewed;
 *         - the pause in place (pointing at it): nothing fades, moves or comes in; what arrives waits
 *           and is counted for the pill, and comes in once the pointer has left (after a short grace,
 *           so the gaps between lines do not let go);
 *         - where it sits: following the Chat panel (beside it on a side edge, level with its bottom;
 *           above it docked at the bottom or floating; below it docked at the top; in its place while
 *           it is closed; 24 dp in and 48 dp above the bottom edge by default), or where its grip put it
 *           (saved per account as "left bottom" in dp, kept on the window);
 *         - the online line's text ("X is online", sentence case).
 *        Standard headers only; nothing here touches the viewer. Sizes in dp, y down from the window's
 *        top unless named "bottom".
 */

#ifndef SL_CHATSTREAM_H
#define SL_CHATSTREAM_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ssstream
{
constexpr double      kLife      = 15.0; // a line fades out after about 15 seconds (decision 6.6)
constexpr double      kFade      = 1.0;  // ...over the last second
constexpr std::size_t kMaxLines  = 5;    // the newest few; older ones are in the Chat panel
constexpr double      kFoldSec   = 10.0; // a repeat this soon after its line's last one folds into it (rule 9.6: only rapid repeats)
constexpr double      kLetGoSec  = 0.3;  // the pointer off the stream this long lets it go (a gap between lines does not)

// Finite without isfinite (the viewer builds with /fp:fast, where it may be folded away).
inline bool finite(double d)
{
    std::uint64_t b;
    std::memcpy(&b, &d, sizeof b);
    return ((b >> 52) & 0x7ffu) != 0x7ffu;
}
inline bool finite(float f)
{
    std::uint32_t b;
    std::memcpy(&b, &f, sizeof b);
    return ((b >> 23) & 0xffu) != 0xffu;
}

inline float alphaOf(double age)
{
    if (!(age < kLife - kFade))
        return age < kLife ? static_cast<float>((kLife - age) / kFade) : 0.f;
    return 1.f;
}

// An opacity as a style value, in twentieths (the fade is a handful of steps, not a change every
// frame): "1" at full, "0.50", never "nan".
inline std::string alphaText(float a)
{
    if (!finite(a) || a <= 0.f)
        return "0.00";
    const int step = static_cast<int>(std::min(a, 1.f) * 20.f + 0.5f);
    if (step >= 20)
        return "1";
    char buf[8];
    std::snprintf(buf, sizeof buf, "%.2f", step / 20.0);
    return buf;
}

// "x 6" after a folded line (board 8); nothing for a line said once.
inline std::string foldLabel(int count) { return count > 1 ? "\xC3\x97 " + std::to_string(count) : std::string(); }

// The lines on show, oldest first. Ageing stops while `paused` is given to tick (camera mode: while
// pointed at or typing; nothing vanishes under the pointer, rule 9.4). The stream over the world also
// holds them in place (hold): then what arrives waits, counted, until it is let go.
class Stream
{
public:
    struct Shown
    {
        std::uint64_t id;
        float         alpha;
        int           count; // said this many times (folded); 1 for a line said once
    };
    // A line `id` arrives. With a `key` (sender and words), a repeat of a line still showing, its last
    // repeat under kFoldSec ago, folds into it instead (no key: never folds).
    void add(std::uint64_t id, const std::string& key = std::string())
    {
        if (mHold)
        {
            if (!fold(mWaiting, key))
            {
                ++mArrived;
                mWaiting.push_back({ id, 0.0, 1, key });
                cap(mWaiting);
            }
            return;
        }
        if (fold(mLines, key))
            return;
        mLines.push_back({ id, 0.0, 1, key });
        cap(mLines);
    }
    void tick(double dt, bool paused)
    {
        if (paused || mHold || !finite(dt) || dt <= 0.0)
            return;
        if (dt > kLife + 1.0)
            dt = kLife + 1.0;
        for (Line& l : mLines)
            l.age += dt;
        std::size_t keep = 0;
        for (std::size_t i = 0; i < mLines.size(); ++i)
            if (mLines[i].age < kLife)
                mLines[keep++] = mLines[i];
        mLines.resize(keep);
    }
    // Pointing at it holds it in place (true); let go (false), what waited comes in, in order, each
    // with its full life; the lines on show keep the life they had left.
    void hold(bool on)
    {
        if (on == mHold)
            return;
        mHold = on;
        if (on)
            return;
        for (const Line& l : mWaiting)
            mLines.push_back(l);
        cap(mLines);
        mWaiting.clear();
        mArrived = 0;
    }
    bool held() const { return mHold; }
    // The pill's count: the lines that arrived while held (a burst is one line), even past what can show.
    int  waiting() const { return mArrived; }
    std::vector<Shown> shown() const
    {
        std::vector<Shown> v;
        for (const Line& l : mLines)
            v.push_back({ l.id, alphaOf(l.age), l.count });
        return v;
    }
    // The lines `drop` says go (shown or waiting); the rest keep their life. (While the panel shows Nearby
    // chat its lines go and an IM's stays; an IM's goes once its conversation shows.)
    template <class Drop> void erase(Drop drop)
    {
        for (std::vector<Line>* v : { &mLines, &mWaiting })
        {
            std::size_t keep = 0;
            for (std::size_t i = 0; i < v->size(); ++i)
                if (!drop((*v)[i].id))
                    (*v)[keep++] = (*v)[i];
            v->resize(keep);
        }
        if (mWaiting.empty())
            mArrived = 0;
    }
    // Nothing shows and nothing waits (the panel shows Nearby chat, rule 8.6).
    void clear()
    {
        mLines.clear();
        mWaiting.clear();
        mArrived = 0;
    }
    bool empty() const { return mLines.empty() && mWaiting.empty(); }

private:
    struct Line
    {
        std::uint64_t id;
        double        age;
        int           count;
        std::string   key;
    };
    static bool fold(std::vector<Line>& in, const std::string& key)
    {
        if (key.empty())
            return false;
        for (auto it = in.rbegin(); it != in.rend(); ++it)
            if (it->key == key && it->age < kFoldSec)
            {
                ++it->count;
                it->age = 0.0;
                return true;
            }
        return false;
    }
    static void cap(std::vector<Line>& v)
    {
        if (v.size() > kMaxLines)
            v.erase(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(v.size() - kMaxLines));
    }
    std::vector<Line> mLines, mWaiting;
    bool              mHold    = false;
    int               mArrived = 0;
};

// How many of the log's lines are new since `seen` (its revision then), given its revision now and
// how many lines it keeps: never more than `most`, none when it went backwards.
inline std::size_t newCount(std::uint64_t seen, std::uint64_t now, std::size_t kept, std::size_t most = kMaxLines)
{
    if (now <= seen)
        return 0;
    std::uint64_t n = now - seen;
    if (n > kept)
        n = kept;
    if (n > most)
        n = most;
    return static_cast<std::size_t>(n);
}

// Pointing at the stream: held at once, let go kLetGoSec after the pointer left it.
class Pointing
{
public:
    bool update(bool over, double now)
    {
        if (!finite(now))
        {
            mHeld = false;
            return false;
        }
        if (over)
        {
            mHeld = true;
            mLeft = -1.0;
            return true;
        }
        if (!mHeld)
            return false;
        if (mLeft < 0.0 || now < mLeft)
            mLeft = now;
        if (now - mLeft >= kLetGoSec)
            mHeld = false;
        return mHeld;
    }
    bool held() const { return mHeld; }

private:
    bool   mHeld = false;
    double mLeft = -1.0;
};

// ---- where it sits ----
constexpr float kGapDp        = 12.f;  // from the panel (board 7a: 464 = 24 + 428 + 12)
constexpr float kLeftDp       = 24.f;  // the first place: 24 dp in ...
constexpr float kBottomDp     = 48.f;  // ... and 48 dp above the bottom edge, as the Chat panel (decision 6.6)
constexpr float kNearSideDp   = 48.f;  // a floating panel this near a side edge stands on it: beside it
constexpr float kBesideMinDp  = 240.f; // beside the panel only with this much room
constexpr float kAboveMinDp   = 80.f;  // above (or below) only with three lines' room
constexpr float kKeepDp       = 48.f;  // this much of it stays on the window

// The window, dp: its width and height, and the top edge of the area under the top bar.
struct Area
{
    float w = 0.f, h = 0.f, top = 0.f;
};
// The Chat panel's rect, dp, y down from the window's top.
struct Box
{
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
};
enum class Dock
{
    Closed,   // not showing: the stream takes its place
    Floating,
    Left,     // a side edge (its corners too)
    Right,
    Bottom,
    Top
};
// The stream's anchor: `x` from the left edge to its left (`right`: from the right edge to its right,
// the lines aligned right), `y` from the bottom edge to its bottom (`top`: from the top edge to its top,
// the lines then grow down).
struct Spot
{
    float x = kLeftDp, y = kBottomDp;
    bool  right = false, top = false;
};
// Where the grip put it: its left and its bottom, dp.
struct Moved
{
    float x = 0.f, y = 0.f;
};

namespace detail
{
// On the window: at least kKeepDp of its width, and its whole height `h` (measured; 0 unknown: kKeepDp).
inline Spot kept(const Area& a, Spot s, float h = 0.f)
{
    h   = finite(h) ? std::max(h, kKeepDp) : kKeepDp;
    s.x = std::max(0.f, std::min(s.x, a.w - kKeepDp));
    s.y = std::max(0.f, std::min(s.y, a.h - h));
    return s;
}
inline Spot first() { return Spot{}; }
} // namespace detail

// Following the Chat panel (decision 6.6). `known`: the panel's rect is known (its place even while it
// is closed); unknown, or a broken rect: the first place. `h`: the stream's height (kept on the window).
inline Spot follow(const Area& a, Dock dock, const Box& p, bool known, float h = 0.f)
{
    if (!finite(a.w) || !finite(a.h) || !finite(a.top) || a.w <= 0.f || a.h <= 0.f)
        return detail::first();
    if (!known || !finite(p.x) || !finite(p.y) || !finite(p.w) || !finite(p.h) || p.w <= 0.f || p.h <= 0.f)
        return detail::kept(a, detail::first(), h);
    Spot s;
    const float bottom = a.h - (p.y + p.h); // the panel's bottom, from the bottom edge
    const auto  beside = [&](bool onLeft, Spot& out)
    {
        if (onLeft)
        {
            if (a.w - (p.x + p.w + kGapDp) - kGapDp < kBesideMinDp)
                return false;
            out.x = p.x + p.w + kGapDp;
        }
        else
        {
            if (p.x - kGapDp - kGapDp < kBesideMinDp)
                return false;
            out.x     = a.w - p.x + kGapDp;
            out.right = true;
        }
        out.y = bottom;
        return true;
    };
    const auto above = [&](Spot& out)
    {
        if (p.y - kGapDp - a.top < kAboveMinDp)
            return false;
        out.x = std::max(p.x, kLeftDp);
        out.y = a.h - p.y + kGapDp;
        return true;
    };
    const auto below = [&](Spot& out)
    {
        out.x   = std::max(p.x, kLeftDp);
        out.y   = p.y + p.h + kGapDp;
        out.top = true;
    };
    switch (dock)
    {
        case Dock::Closed:
            s.x = p.x;
            s.y = bottom;
            break;
        case Dock::Left:
        case Dock::Right:
            if (!beside(dock == Dock::Left, s) && !above(s))
                below(s);
            break;
        case Dock::Floating:
        {
            const bool nearLeft = p.x <= kNearSideDp, nearRight = a.w - (p.x + p.w) <= kNearSideDp;
            if ((nearLeft || nearRight) && beside(nearLeft, s))
                break;
            if (!above(s))
                below(s);
            break;
        }
        case Dock::Bottom:
            if (!above(s) && !beside(true, s))
                below(s);
            break;
        case Dock::Top:
            below(s);
            break;
    }
    return detail::kept(a, s, h);
}

// Where its grip put it, kept on the window with its whole height `h` (a smaller window since, more lines).
inline Spot at(const Area& a, const Moved& m, float h = 0.f) { return detail::kept(a, Spot{ m.x, m.y, false, false }, h); }

// The saved place (UINewStreamPlace): "left bottom" in whole dp. Empty or anything else follows the panel
// (and the setting is left as it is).
inline bool parseMoved(const std::string& text, Moved& out)
{
    float x = 0.f, y = 0.f;
    int   used = 0;
    if (std::sscanf(text.c_str(), "%f %f%n", &x, &y, &used) != 2 || text.find_first_not_of(" \t", static_cast<std::size_t>(used)) != std::string::npos)
        return false;
    if (!finite(x) || !finite(y) || x < 0.f || y < 0.f || x > 100000.f || y > 100000.f)
        return false;
    out = { x, y };
    return true;
}
inline std::string formatMoved(const Moved& m)
{
    const long x = std::lround(std::max(0.f, finite(m.x) ? m.x : 0.f));
    const long y = std::lround(std::max(0.f, finite(m.y) ? m.y : 0.f));
    return std::to_string(x) + " " + std::to_string(y);
}

// The grip's drag: past 3 dp the stream follows the pointer (y down: moving up raises its bottom).
struct Drag
{
    float px = 0.f, py = 0.f;  // the press
    float x = 0.f, y = 0.f;    // the pointer now
    float left = 0.f, bottom = 0.f; // the stream's left and bottom at the press
    bool  dragging = false;

    // `from` where it showed, `w` x `h` its size (a right- or top-anchored stream starts where it showed).
    void press(float pointerX, float pointerY, const Spot& from, const Area& a, float w = 0.f, float h = 0.f)
    {
        px = x = pointerX;
        py = y = pointerY;
        w      = finite(w) ? std::max(0.f, w) : 0.f;
        h      = finite(h) ? std::max(0.f, h) : 0.f;
        left   = from.right ? a.w - from.x - w : from.x;
        bottom = from.top ? a.h - from.y - h : from.y;
        dragging = false;
    }
    // The pointer moved: true when this move starts the drag.
    bool move(float pointerX, float pointerY)
    {
        if (!finite(pointerX) || !finite(pointerY) || std::fabs(pointerX) > 1e6f || std::fabs(pointerY) > 1e6f)
            return false;
        x = pointerX;
        y = pointerY;
        if (dragging)
            return false;
        const float dx = x - px, dy = y - py;
        dragging       = dx * dx + dy * dy > 9.f;
        return dragging;
    }
    Moved at(const Area& a, float h = 0.f) const
    {
        const Spot s = detail::kept(a, Spot{ left + (x - px), bottom - (y - py), false, false }, h);
        return { s.x, s.y };
    }
};

// The online line shows where the classic interface would have shown the notice: its line in nearby chat
// (`chat`) always; its toast (`toast`) only once the startup toast has shown and not in Do Not Disturb (the
// classic channel holds a toast back then: friends already online at login make no line).
inline bool presenceShown(bool toast, bool chat, bool startupShown, bool doNotDisturb)
{
    return chat || (toast && startupShown && !doNotDisturb);
}

// What the log gained meanwhile is skipped (it stays in the panel): before the first sync, outside the
// world, while a panel shows Nearby chat, and after play was away (camera mode, Video Studio, the document
// hidden). Never for a long frame: a slow teleport loses no line.
inline bool skipBacklog(bool started, bool inWorld, bool panelShowsNearby, bool wasAway)
{
    return !started || !inWorld || panelShowsNearby || wasAway;
}

// The online line's text (sentence case; "Second Life" is its sender): "Aria Moonbeam is online".
inline std::string presenceText(const std::string& name, bool online)
{
    if (name.empty())
        return std::string();
    return name + (online ? " is online" : " is offline");
}
} // namespace ssstream

#endif // SL_CHATSTREAM_H
