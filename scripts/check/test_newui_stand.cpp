// #703 Tests for the Stand up / Stop flying pill's rules (indra/newview/ssnewuistand.h): when it
// shows and what it says, when it is greyed, where it sits above the bar below it, and when the
// pointer on it keeps the bar out.
#include "ssnewuistand.h"

#include <cstdio>
#include <cstring>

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
} // namespace

int main()
{
    using namespace ssstand;

    // ---- what it shows: exactly the classic panel's button, in world, never in mouselook ----
    expect(pillFor(true, false, false, false) == Pill::None, "show: standing on the ground: no pill");
    expect(pillFor(true, true, false, false) == Pill::StandUp, "show: sitting: Stand up");
    expect(pillFor(true, false, true, false) == Pill::StopFlying, "show: flying: Stop flying");
    expect(pillFor(true, true, true, false) == Pill::StandUp, "show: both buttons up: standing wins (sitting is the trap)");
    expect(pillFor(true, true, false, true) == Pill::None, "show: mouselook hides it (sitting)");
    expect(pillFor(true, false, true, true) == Pill::None, "show: mouselook hides it (flying)");
    expect(pillFor(false, true, false, false) == Pill::None, "show: not before login");

    expect(std::strcmp(labelKey(Pill::StandUp), "NewUIStandUp") == 0, "label: Stand up");
    expect(std::strcmp(labelKey(Pill::StopFlying), "NewUIStopFlying") == 0, "label: Stop flying");
    expect(std::strcmp(labelKey(Pill::None), "") == 0, "label: none while hidden");

    // ---- greyed: RLVa refuses standing (classic refuses the click the same way) ----
    expect(refused(Pill::StandUp, true), "greyed: Stand up while standing is forbidden");
    expect(!refused(Pill::StandUp, false), "greyed: Stand up otherwise enabled");
    expect(!refused(Pill::StopFlying, true), "greyed: Stop flying is never refused by the stand restriction");
    expect(!refused(Pill::None, true), "greyed: nothing to grey while hidden");

    // ---- where: 8 dp above the edge of the bar below it ----
    expect(kGapDp == 8.f, "place: the gap is 8 dp (decision 5)");
    expect(pillBottomDp(0.f) == 8.f, "place: no bar below: 8 dp above the window's edge");
    expect(pillBottomDp(10.f) == 18.f, "place: above a 10 dp folded tab");
    expect(pillBottomDp(12.75f) == 20.75f, "place: not rounded to whole dp (UI scale 1.5: whole pixels are not whole dp)");
    expect(pillBottomDp(-12.f) == 8.f, "place: never below the window's edge (a bar sliding in from below it)");
    {
        // The tool grid today (later the bottom pin bar): its tab flush with the bottom edge.
        Below folded{ true, false, 0.f, 10.f, 0.f };
        expect(edgeDp(folded) == 10.f, "edge: folded: the tab's top");
        Below out{ true, true, 78.f, 10.f, 0.f };
        expect(edgeDp(out) == 78.f, "edge: out: the grid's top");
        Below none{ false, true, 78.f, 10.f, 0.f };
        expect(edgeDp(none) == 0.f, "edge: no grid (nothing on the person's toolbars): the floor");
        Below onBar{ false, false, 0.f, 0.f, 36.f };
        expect(edgeDp(onBar) == 36.f, "edge: no grid with the main bar at the bottom: the main bar's top");
        expect(pillBottomDp(edgeDp(out)) == 86.f && pillBottomDp(edgeDp(folded)) == 18.f,
               "place: rides up with the grid and back down with it, 8 dp above either");
    }

    // ---- the pointer on the pill keeps an open bar out (it never runs from the pointer), never opens it ----
    expect(keepsOut(true, false, false), "hover: the tab or the grid opens it");
    expect(keepsOut(false, true, true), "hover: on the pill while the bar is out keeps it out");
    expect(!keepsOut(false, true, false), "hover: on the pill while folded does not bring the bar out");
    expect(!keepsOut(false, false, true), "hover: elsewhere lets it fold");

    // ---- motion: moves with the bar's own slide; a first placement or a hidden pill just goes there ----
    expect(!glides(false, true, 8.f, 18.f), "motion: first placement jumps");
    expect(!glides(true, false, 18.f, 86.f), "motion: hidden: jumps (nothing to see)");
    expect(glides(true, true, 18.f, 86.f), "motion: shown and moving: glides with the bar");
    expect(!glides(true, true, 86.f, 86.f), "motion: not moving: no animation");
    expect(!glides(true, true, 86.f, 86.001f), "motion: layout noise is not a move");

    if (gFailures)
        std::printf("%d failure(s)\n", gFailures);
    return gFailures ? 1 : 0;
}
