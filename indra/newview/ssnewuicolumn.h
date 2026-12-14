// #703 The card column's placement (board 2, decision 4, rules 8.8, 9.7, 9.8): the top-right column
// that the notification cards (task 14) and the script dialogs share. Pure and host-tested
// (scripts/check/test_newui_column.cpp, the newui-column check). Standard headers only.
//
// The column is 340 dp wide, 24 dp from the window's right edge, 8 dp under the top bar (the status
// area included, when it folds under the bar), and its items stand kGap (6 dp) apart. At the bottom
// edge the bar is not at the top: the column starts kEdge from the window's top. Items keep arrival
// order and keep still: a new one goes below the lowest item in the column and nothing moves for it
// (9.8); one that closes leaves a gap, which closes after a short pause (kPause), sliding the items
// below up (kSlide), and never while the pointer is over the column (Column); one the person closed
// themselves (dismissed, answered) leaves no gap: what is below moves up at once. An item the person
// dragged leaves the column and stays where it was put (8.8, 9.7). A right pin bar that is out for
// good keeps the column clear of it (rightInset). All lengths dp from the window's top left (UI
// units); the classic floaters convert (LLView's y is up).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace sscol
{
constexpr float kWidth   = 340.f; // the cards' width (board 2)
constexpr float kRight   = 24.f;  // from the window's right edge (board 2)
constexpr float kGap     = 6.f;   // between items (board 2)
constexpr float kBelow   = 8.f;   // under the top bar (board 2)
constexpr float kBarGap  = 4.f;   // the gap the status area's bottomDp already holds
constexpr float kEdge    = 4.f;   // from the window's top while no bar is there
constexpr float kCascade = 24.f;  // each further item of a full column, shifted down by this
constexpr float kListRow = 36.f;  // the list row ("N more waiting": 28 dp, its padding and border), kept on the window
constexpr double kPause  = 0.6;   // a closed item's gap holds this long after it closed or the pointer left
constexpr double kSlide  = 0.2;   // then closes over this long (cubic, out)

struct Box
{
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f; // left and top edge, size
    float bottom() const { return y + h; }
    float right() const { return x + w; }
};

// A length as given, or `fallback` when it is not a finite one: tested on the bits, since the Windows
// build's /fp:fast may fold `v == v` away (no "nan" anywhere).
inline float sane(float v, float fallback = 0.f)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof bits);
    if ((bits & 0x7f800000u) == 0x7f800000u || v < -1e6f || v > 1e6f)
        return fallback;
    return v;
}

// The column's top edge: `barBottom` is the top bar's bottom edge plus its own 4 dp gap, the status
// area's row included (SSNewUIStatus::bottomDp, 0 while the bar is hidden or at the bottom edge).
inline float columnTop(float barBottom, bool barAtBottom)
{
    barBottom = sane(barBottom);
    return barAtBottom || barBottom <= 0.f ? kEdge : barBottom + (kBelow - kBarGap);
}

// Whether `b` stands in the column of a window `windowW` wide: its right edge is the column's.
inline bool inColumn(const Box& b, float windowW)
{
    return std::fabs(b.right() - (windowW - kRight)) <= 1.f;
}

// Where a new item `w` by `h` goes: below the lowest item of `column` (those in the column, any
// order), else at the top; when that would run off the window's bottom, cascaded from the top by
// kCascade for each item there (a full column still opens on screen, never out of sight).
inline Box place(const Box* column, int n, float windowW, float windowH, float top, float w, float h)
{
    windowW = sane(windowW);
    windowH = sane(windowH);
    w       = std::max(0.f, sane(w));
    h       = std::max(0.f, sane(h));
    top     = std::max(0.f, sane(top, kEdge));
    Box   out;
    out.w = w;
    out.h = h;
    out.x = std::max(0.f, windowW - kRight - w);
    float y = top;
    int   inCol = 0;
    for (int i = 0; i < n; ++i)
    {
        if (!column || !inColumn(column[i], windowW))
            continue;
        ++inCol;
        y = std::max(y, column[i].bottom() + kGap);
    }
    if (y + h > windowH - kEdge && inCol > 0) // full
        y = top + kCascade * float(inCol % 8);
    out.y = std::min(y, std::max(0.f, windowH - h));
    return out;
}

// A window resize from `oldW` wide: an item in the column keeps its distance from the right edge, any
// other keeps its place; then kept on the screen (a moved one may go anywhere on it, 8.8).
inline Box onResize(Box b, float oldW, float newW, float newH)
{
    oldW = sane(oldW);
    newW = sane(newW);
    newH = sane(newH);
    if (inColumn(b, oldW))
        b.x += newW - oldW;
    b.x = std::max(0.f, std::min(b.x, newW - b.w));
    b.y = std::max(0.f, std::min(b.y, newH - b.h));
    return b;
}
// The column's right inset from the window's right edge: 24 dp, or clear of a right pin bar out for
// good `barOuterDp` deep (its edge gap and its width; 0 when none) by kBelow.
inline float rightInset(float barOuterDp)
{
    barOuterDp = sane(barOuterDp);
    return std::max(kRight, barOuterDp > 0.f ? barOuterDp + kBelow : 0.f);
}

// The room left under the column's items (`bottom`: its top plus Column::extent) for one more, with the
// list row still on the window (decision 4: the list is always reachable) and clear of the bottom bar's
// strip (`bottomInset`, dp from the window's bottom; final review B-M6), dp.
inline float room(float bottom, float windowH, float bottomInset = 0.f)
{
    return sane(windowH) - std::max(0.f, sane(bottomInset)) - kEdge - kListRow - kGap - sane(bottom, 1e6f);
}
// Whether an item `h` tall fits there.
inline bool fits(float bottom, float h, float windowH, float bottomInset = 0.f)
{
    h = sane(h, -1.f);
    return h >= 0.f && h <= room(bottom, windowH, bottomInset);
}
// The column's height at most (its items clip there, never its list row): from its top `top` to kEdge
// above the bottom bar's strip (`bottomInset`), never negative.
inline float maxHeight(float windowH, float top, float bottomInset)
{
    return std::max(0.f, sane(windowH) - std::max(0.f, sane(top)) - kEdge - std::max(0.f, sane(bottomInset)));
}

// The notes' left inset with an open popover at the left (the place list under the left pill, final
// review B-M3) that reaches into their band (kNotesBand under `top`): past its right edge; else as
// given (`leftDp`, a left dock's reach). noteSpan adds its own gap.
constexpr float kNotesBand = 64.f; // two notes (28 dp) and their gaps
inline float clearOf(float leftDp, const Box& popover, float top)
{
    leftDp = std::max(0.f, sane(leftDp));
    const float x = sane(popover.x, -1.f), y = sane(popover.y, -1.f), w = sane(popover.w, -1.f), h = sane(popover.h, -1.f);
    top           = sane(top);
    if (x < 0.f || y < 0.f || w <= 0.f || h <= 0.f || y >= top + kNotesBand || y + h <= top)
        return leftDp;
    return std::max(leftDp, x + w);
}

// The notes' span across the window (left and right insets, dp): centred and clear of the column on
// both sides while that leaves kNoteMin, else from the left edge to the column. A long note shortens
// with an ellipsis inside it, never runs under the column (they share the top).
constexpr float kNoteGap = 8.f, kNoteMin = 240.f;
struct NoteSpan
{
    float left = 0.f, right = 0.f;
};
// `leftDp`: how far panels docked at the left edge reach in (task 17a): the notes start past them
// while that still leaves kNoteMin, else as before (over them).
inline NoteSpan noteSpan(float windowW, float rightDp, float leftDp = 0.f)
{
    windowW            = std::max(0.f, sane(windowW));
    const float column = std::max(0.f, sane(rightDp, kRight)) + kWidth + kNoteGap;
    const NoteSpan base = windowW - 2.f * column >= kNoteMin ? NoteSpan{ column, column } : NoteSpan{ kNoteGap, column };
    leftDp = std::max(0.f, sane(leftDp));
    if (leftDp <= 0.f || base.left >= leftDp + kNoteGap || windowW - (leftDp + kNoteGap) - base.right < kNoteMin)
        return base;
    return { leftDp + kNoteGap, base.right };
}

// The column's inset from the right edge with a right pin bar out for good (`barDp`) and panels docked at
// the right edge reaching `dockDp` in (task 17a): beside the wider, while that leaves the column 8 dp
// from the left edge, and 8 dp clear of the panels docked at the left edge reaching `leftDp` in (task
// 17b: a bottom dock that reaches the right edge must not push the column over a left dock); else beside
// the bar alone, over the dock (never off screen).
constexpr float kColumnMinLeft = 8.f;
inline float columnInset(float windowW, float barDp, float dockDp, float leftDp = 0.f)
{
    const float bar  = rightInset(barDp);
    const float dock = rightInset(std::max(std::max(0.f, sane(barDp)), std::max(0.f, sane(dockDp))));
    return sane(windowW) - dock - kWidth >= std::max(0.f, sane(leftDp)) + kColumnMinLeft ? dock : bar;
}

// What stands in the column, in the order it came: the cards (task 14) and the script dialogs' places.
enum class Kind
{
    Card,
    Dialog
};
struct Item
{
    std::string key;
    Kind        kind = Kind::Card;
    float       h    = 0.f;     // its height as last laid out (dp)
    bool        gap  = false;   // closed: its place held, then closing
    double      closedAt = 0.0; // when it closed
    float       progress = 0.f; // how far its gap has closed (0..1)
};

// The items in arrival order, and the gaps the closed ones leave: a gap holds the item's height and its
// spacing for kPause after it closed and after the pointer last left the column, then closes over kSlide
// (the items below slide up); while the pointer is over the column it holds where it is (rule 9.8).
class Column
{
public:
    // A new item at the column's end. False when `key` stands there already.
    bool add(const std::string& key, Kind kind, float h)
    {
        if (key.empty() || live(key))
            return false;
        Item it;
        it.key  = key;
        it.kind = kind;
        it.h    = std::max(0.f, sane(h));
        mItems.push_back(it);
        return true;
    }
    // Its height as laid out. False for garbage, or when nothing changed.
    bool setHeight(const std::string& key, float h)
    {
        if (sane(h, -1.f) < 0.f)
            return false;
        for (Item& it : mItems)
            if (!it.gap && it.key == key && std::fabs(it.h - h) > 0.01f)
            {
                it.h = h;
                return true;
            }
        return false;
    }
    // `key` closed or left the column at `now`: a gap where it stood. False when it was not there.
    // `own`: the person closed it themselves (dismissed or answered it on its card): its place closes at
    // once, the pointer over the column or not, so the next card comes in under the pointer (in-game
    // round 2); the hold is only for what the person did not cause (an arrival, an expiry, an answer
    // elsewhere).
    bool close(const std::string& key, double now, bool own = false)
    {
        if (own)
            return withdraw(key);
        for (Item& it : mItems)
            if (!it.gap && it.key == key)
            {
                it.gap      = true;
                it.closedAt = clock(now) ? now : mLast;
                it.progress = 0.f;
                return true;
            }
        return false;
    }
    // A newcomer `key` takes the place of the closed item `gapKey` while its gap still holds whole (the
    // next dialog of the object whose last one closed): it stands where that one stood and nothing
    // below moves. False once the gap slides (taking it back would push what is below down again), or
    // when `gapKey` is no gap here.
    bool refill(const std::string& gapKey, const std::string& key, float h)
    {
        if (key.empty() || (key != gapKey && live(key)))
            return false;
        for (Item& it : mItems)
            if (it.gap && it.key == gapKey && it.progress <= 0.f)
            {
                it.key      = key;
                it.gap      = false;
                it.closedAt = 0.0;
                it.h        = std::max(0.f, sane(h, it.h));
                return true;
            }
        return false;
    }
    // A live item taken out without a gap: a dialog sent back to the list on its first layout (it was
    // taller than its estimate and no longer fits). False for a gap or an unknown key.
    bool withdraw(const std::string& key)
    {
        for (size_t i = 0; i < mItems.size(); ++i)
            if (!mItems[i].gap && mItems[i].key == key)
            {
                mItems.erase(mItems.begin() + long(i));
                return true;
            }
        return false;
    }
    bool live(const std::string& key) const
    {
        for (const Item& it : mItems)
            if (!it.gap && it.key == key)
                return true;
        return false;
    }
    bool gapAt(size_t i) const { return i < mItems.size() && mItems[i].gap; }
    // Each frame: the gaps close after the pause, never while `pointerOver` the column. True when a gap's
    // height changed or one went. A clock gone backwards or garbage moves nothing.
    bool tick(double now, bool pointerOver)
    {
        if (!clock(now) || now < mLast)
            return false;
        const double step = mStarted ? now - mLast : 0.0;
        mLast    = now;
        mStarted = true;
        if (pointerOver || mWasOver)
            mOver = now; // over, or seen leaving now: the pause runs from here
        mWasOver = pointerOver;
        if (pointerOver)
            return false;
        bool changed = false;
        for (size_t i = 0; i < mItems.size();)
        {
            Item& it = mItems[i];
            if (!it.gap)
            {
                ++i;
                continue;
            }
            // closing from the moment both the pause after it closed and the pause after the pointer
            // left have run, at most `step` of it this frame
            const double from = std::max(it.closedAt, mOver) + kPause;
            const double run  = std::min(step, now - from);
            if (run > 0.0)
            {
                it.progress = std::min(1.f, it.progress + float(run / kSlide));
                changed     = true;
            }
            if (it.progress >= 1.f)
            {
                mItems.erase(mItems.begin() + i);
                continue;
            }
            ++i;
        }
        return changed;
    }
    // A gap's height now: the item's and its spacing, closing (cubic, out).
    static float gapHeight(const Item& it)
    {
        const float t = std::max(0.f, std::min(1.f, it.progress));
        const float u = 1.f - t;
        return (it.h + kGap) * u * u * u;
    }
    const std::vector<Item>& items() const { return mItems; }
    // How tall its items stand, each with its spacing (a gap as it is now), dp.
    float extent() const
    {
        float h = 0.f;
        for (const Item& it : mItems)
            h += it.gap ? gapHeight(it) : it.h + kGap;
        return h;
    }

private:
    static bool clock(double t)
    {
        std::uint64_t b;
        std::memcpy(&b, &t, sizeof b);
        return ((b >> 52) & 0x7FF) != 0x7FF && t >= 0.0;
    }
    std::vector<Item> mItems;
    double            mLast = 0.0, mOver = -1e9;
    bool              mStarted = false, mWasOver = false;
};
} // namespace sscol
