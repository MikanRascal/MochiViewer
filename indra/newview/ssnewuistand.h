// #703 The Stand up / Stop flying pill's rules (decision 5, rule 2.1; board 1): when it shows, what
// it says, when it is greyed, and where it sits. Standard C++ only (scripts/check/test_newui_stand.cpp
// tests it on the host); SSNewUITools draws it (ssnewuitools.cpp, the tools document).
//
// It shows exactly while the classic Stand / Stop flying panel (LLPanelStandStopFlying, hidden with
// the classic bottom chrome) would show its button, in world, never in mouselook. It sits 8 dp above
// the edge of the bar below it: today the tool grid's tab while folded and the grid while out, later
// the bottom pin bar, the same one input either way.
#pragma once

#include <algorithm>
#include <cmath>

namespace ssstand
{
enum class Pill
{
    None,
    StandUp,
    StopFlying
};

// `standShown` / `stopFlyingShown`: the classic panel's buttons. Sitting is the trap (the first
// in-game test), so Stand up wins if both were up.
inline Pill pillFor(bool inWorld, bool standShown, bool stopFlyingShown, bool mouselook)
{
    if (!inWorld || mouselook)
        return Pill::None;
    return standShown ? Pill::StandUp : stopFlyingShown ? Pill::StopFlying : Pill::None;
}

// Its label, a strings.xml name ("" while hidden).
inline const char* labelKey(Pill p)
{
    return p == Pill::StandUp ? "NewUIStandUp" : p == Pill::StopFlying ? "NewUIStopFlying" : "";
}

// Greyed while RLVa refuses standing (the click runs the classic button's action, which refuses
// the same way).
inline bool refused(Pill p, bool standForbidden)
{
    return p == Pill::StandUp && standForbidden;
}

constexpr float kGapDp = 8.f; // above the bar below it (or the window's edge)

// What is below the pill, in dp above the window's bottom edge: the tool grid (`grid`: it has
// buttons; `out`: open) with its top edge and its folded tab's top edge, and the floor when there
// is no grid (the window's edge, or the main bar's top when the main bar is at the bottom). In dp,
// not rounded: at a UI scale of 1.5 a whole dp is not a whole pixel.
struct Below
{
    bool  grid = false, out = false;
    float gridTopDp = 0.f, tabTopDp = 0.f, floorDp = 0.f;
};

inline float edgeDp(const Below& b)
{
    return !b.grid ? b.floorDp : b.out ? b.gridTopDp : b.tabTopDp;
}

// The pill's bottom, dp above the window's bottom edge.
inline float pillBottomDp(float edge)
{
    return std::max(edge, 0.f) + kGapDp;
}

// The pointer keeps the bar out over its tab or grid, and over the pill while the bar is out (the
// pill rides on the bar: it must not run from the pointer on its way to it). The pill never brings
// the bar out.
inline bool keepsOut(bool overBar, bool overPill, bool out)
{
    return overBar || (overPill && out);
}

// A move of a shown, already placed pill glides with the bar's own slide; otherwise it just goes there.
inline bool glides(bool placed, bool shown, float fromDp, float toDp)
{
    return placed && shown && std::fabs(fromDp - toDp) > 0.01f;
}
} // namespace ssstand
