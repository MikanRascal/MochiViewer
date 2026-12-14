// #703 Tests for the card column's placement (indra/newview/ssnewuicolumn.h): the column's top under
// the top bar, new items below the lowest in arrival order, a closed one's gap kept, a moved one out of
// the stack, and a resize keeping everything on the screen.
#include "ssnewuicolumn.h"

#include <cmath>
#include <cstdio>

namespace
{
int gFailures = 0;
void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++gFailures;
    }
}
bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }
} // namespace

int main()
{
    using namespace sscol;
    const float W = 1280.f, H = 720.f;

    // ---- the column's top: 8 dp under the bar (bottomDp holds 4 of them); the window's top at the bottom edge ----
    expect(near(columnTop(32.f, false), 36.f), "top: bar bottom 28 + 4 gap -> 8 dp under the bar");
    expect(near(columnTop(60.f, false), 64.f), "top: the status area folded under the bar pushes it down");
    expect(near(columnTop(0.f, false), kEdge), "top: no bar shown: the edge gap");
    expect(near(columnTop(32.f, true), kEdge), "top: bar at the bottom edge: the column starts at the window's top");
    expect(near(columnTop(1e30f, false), kEdge), "top: a garbage inset is no inset");

    // ---- the first item: top right, 24 dp from the edge ----
    const float top = columnTop(32.f, false);
    Box a = place(nullptr, 0, W, H, top, 300.f, 200.f);
    expect(near(a.x, W - kRight - 300.f) && near(a.y, top), "first: top right under the bar");
    expect(near(a.right(), W - kRight), "first: 24 dp from the right edge");

    // ---- arrival order: each new one below the last, a gap of 6 ----
    Box col[4];
    col[0] = a;
    col[1] = place(col, 1, W, H, top, 300.f, 100.f);
    expect(near(col[1].y, a.bottom() + kGap), "stack: second below the first with the gap");
    col[2] = place(col, 2, W, H, top, 300.f, 100.f);
    expect(near(col[2].y, col[1].bottom() + kGap), "stack: third below the second");
    expect(col[0].y < col[1].y && col[1].y < col[2].y, "stack: arrival order down the column");

    // ---- one closes: nothing moves, the next newcomer goes below the lowest, never into the gap ----
    Box after[2] = { col[0], col[2] }; // the second closed
    Box next = place(after, 2, W, H, top, 300.f, 100.f);
    expect(near(next.y, col[2].bottom() + kGap), "closed: a newcomer goes below the lowest, not into the gap");
    expect(near(after[1].y, col[2].y), "closed: the one below did not move");

    // ---- a moved dialog leaves the stack ----
    Box moved = col[1];
    moved.x = 100.f; // the person dragged it left
    Box stack[3] = { col[0], moved, col[2] };
    expect(!inColumn(moved, W), "moved: no longer in the column");
    Box n2 = place(stack, 3, W, H, top, 300.f, 100.f);
    expect(near(n2.y, col[2].bottom() + kGap), "moved: it takes no room in the stack");
    Box onlyMoved[1] = { moved };
    Box n3 = place(onlyMoved, 1, W, H, top, 300.f, 100.f);
    expect(near(n3.y, top), "moved: with only a moved one the column starts at the top");

    // ---- never under the top bar ----
    expect(place(nullptr, 0, W, H, top, 300.f, 100.f).y >= top, "bar: never above the column's top");
    expect(place(nullptr, 0, W, H, -50.f, 300.f, 100.f).y >= 0.f, "bar: a negative top is the window's top");

    // ---- a full column cascades from the top and stays on screen ----
    Box tall[2] = { place(nullptr, 0, W, H, top, 300.f, 300.f), Box() };
    tall[1] = place(tall, 1, W, H, top, 300.f, 300.f);
    Box full = place(tall, 2, W, H, top, 300.f, 300.f);
    expect(full.bottom() <= H, "full: on screen");
    expect(full.y >= top, "full: not above the column's top");
    expect(near(full.y, top + kCascade * 2.f), "full: cascaded by its count");
    Box huge = place(nullptr, 0, W, 200.f, top, 300.f, 900.f);
    expect(huge.y >= 0.f && huge.y <= 200.f, "full: a dialog taller than the window still has a top on screen");

    // ---- a small window ----
    Box tiny = place(nullptr, 0, 200.f, 150.f, top, 300.f, 100.f);
    expect(tiny.x >= 0.f, "small: never off the left edge");

    // ---- resize keeps things on screen ----
    Box r = onResize(col[1], W, 1000.f, 600.f);
    expect(near(r.right(), 1000.f - kRight), "resize: a column item keeps its distance from the right edge");
    expect(inColumn(r, 1000.f), "resize: and stays in the column");
    Box rm = onResize(moved, W, 1000.f, 600.f);
    expect(near(rm.x, moved.x), "resize: a moved one keeps its place");
    Box rs = onResize(col[2], W, 400.f, 300.f);
    expect(rs.x >= 0.f && rs.right() <= 400.f && rs.bottom() <= 300.f + 0.01f, "resize: shrunk, on screen");
    Box wide = onResize(col[1], W, 1920.f, 1080.f);
    expect(near(wide.right(), 1920.f - kRight), "resize: grown, the column follows the right edge");
    Box edge = moved;
    edge.x = 900.f;
    Box re = onResize(edge, W, 600.f, 720.f);
    expect(re.right() <= 600.f, "resize: a moved one pulled back on screen");

    // ---- panels docked (task 17a): the column moves clear of a right dock, never off screen ----
    expect(near(columnInset(1280.f, 0.f, 0.f), kRight), "no bar, no dock: 24 dp from the edge");
    expect(near(columnInset(1280.f, 0.f, 320.f), 328.f), "a 320 dp right dock: the column beside it, 8 dp apart");
    expect(near(columnInset(1280.f, 52.f, 320.f), 328.f), "the wider of the bar and the dock");
    expect(near(columnInset(1280.f, 52.f, 0.f), 60.f), "the bar alone as before");
    expect(near(columnInset(640.f, 0.f, 320.f), kRight), "no room beside the dock: over it at its own place, never off screen");
    expect(near(columnInset(640.f, 52.f, 320.f), 60.f), "no room beside the dock: clear of the bar still");
    expect(near(columnInset(1280.f, 0.f, 924.f), 932.f), "beside a dock with exactly 8 dp left of the column");
    expect(near(columnInset(1280.f, 0.f, 925.f), kRight), "one dp less room: over the dock");
    expect(near(columnInset(1280.f, NAN, NAN), kRight), "nan: as with nothing there");
    // task 17b: beside a right dock only while that keeps the column clear of the left docks (a bottom dock
    // that reaches the right edge would otherwise push it over a panel docked on the left)
    expect(near(columnInset(1280.f, 0.f, 600.f, 400.f), kRight), "beside the dock would lie over a left dock: over the right dock instead");
    expect(near(columnInset(1280.f, 0.f, 600.f, 300.f), 608.f), "clear of the left dock: beside the right one");
    expect(near(columnInset(1280.f, 52.f, 600.f, 400.f), 60.f), "over the right dock: clear of the bar still");
    expect(near(columnInset(1280.f, 0.f, 320.f, 0.f), 328.f), "no left dock: as before");
    expect(near(columnInset(1280.f, 0.f, 600.f, NAN), 608.f), "nan left dock: as none");
    // the notes keep clear of a dock on the left
    {
        const NoteSpan wide = noteSpan(1920.f, kRight, 320.f);
        expect(wide.left >= 328.f && near(wide.right, wide.left), "wide window: centred, clear of a left dock");
        const NoteSpan narrow = noteSpan(960.f, kRight, 320.f);
        expect(near(narrow.left, 328.f), "narrow window: from the left dock to the column");
        const NoteSpan none = noteSpan(960.f, kRight, 0.f);
        expect(near(none.left, kNoteGap), "no left dock: as before");
        const NoteSpan tight = noteSpan(800.f, kRight, 320.f);
        expect(800.f - tight.left - tight.right >= kNoteMin || near(tight.left, kNoteGap), "no room clear of the dock: as before (over it)");
        const NoteSpan bad = noteSpan(960.f, kRight, NAN);
        expect(near(bad.left, kNoteGap), "nan left dock: as before");
    }

    // ---- garbage in: no nan ----
    Box g = place(nullptr, 0, 1e30f, H, top, 300.f, 100.f);
    expect(std::isfinite(g.x) && std::isfinite(g.y), "garbage: finite out");

    if (gFailures)
        return 1;
    std::printf("ok\n");
    return 0;
}
