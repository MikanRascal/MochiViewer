// #703 The panel frame's "where it lives" menu (the header's more button, decision 3, board 6, rules
// 1.3 and 8.5): which rows a panel's menu has and in what order, what each choice does, where the
// menu opens. Standard headers only (tested by scripts/check/test_newui_panel_frame.cpp).
//
// The rows are the decision's: Dock left, Dock right, Dock at the bottom, Float (and, docked to a side
// edge or in a corner, Collapse to the edge: task 17b); the classic window
// the panel stands for is the LAST row, set apart by a line (rule 1.3). Docking (task 17a,
// ssnewuiwindowdock.h) sets `canDock`; without it the menu offers only what works: Float and the way
// back to the panel's first place. A panel docked in a corner ticks none of the rows (words cannot
// say which corner); a dock row with no room for the panel there is greyed with its reason (rule 6.2).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace sswhere
{
enum class Placement { Floating, DockLeft, DockRight, DockBottom, DockCorner };
enum class Choice { DockLeft, DockRight, DockBottom, Float, ResetPlace, Classic, Collapse, OwnWindow };

struct Row
{
    Choice      choice;
    const char* label;
    bool        check;     // has a tick column entry
    bool        on;        // ticked (the current placement)
    bool        lineAbove; // a separator before it
    bool        off = false; // greyed: no room there (its label says so)
};

struct Context
{
    std::string kind;            // the panel's registered kind ("inventory")
    Placement   now     = Placement::Floating;
    bool        canDock = false; // docking exists (task 17a)
    // room for the panel at its own size on each edge (ssnewuiwindowdock.h: roomToDock)
    bool        roomLeft = true, roomRight = true, roomBottom = true;
    // docked to a side edge or in a corner (task 17b): "Collapse to the edge" is offered
    bool        canCollapse = false;
    // #1013 decision 3's third placement, "Own window" (an operating-system window of its own): offered where
    // the panel can be popped out (the native-only windows, ssnativewindows.cpp); `ownWindow`: it is out now
    // (that row ticked instead of the in-viewer placement)
    bool        canOwnWindow = false;
    bool        ownWindow    = false;
};

// The classic floater a panel kind stands for ("" for none), and the menu's words for it (rule 4.4:
// classic's word).
inline const char* classicFloater(const std::string& kind)
{
    if (kind == "chat")
        return "im_container";
    if (kind == "people")
        return "people";
    if (kind == "inventory")
        return "inventory";
    if (kind == "profile")
        return "profile";
    if (kind == "outfits" || kind == "outfit_editor") // (decision 22: the classic Appearance floater, on its own page)
        return "appearance";
    if (kind == "animation")
        return "preview_anim";
    if (kind == "sound")
        return "preview_sound";
    if (kind == "gesture")
        return "preview_gesture";
    if (kind == "image")
        return "chat_image_preview";
    if (kind == "group")
        return "group_profile";
    return "";
}

inline const char* classicLabel(const std::string& kind)
{
    if (kind == "chat")
        return "Open classic Conversations";
    if (kind == "people")
        return "Open classic People";
    if (kind == "inventory")
        return "Open classic Inventory";
    if (kind == "profile")
        return "Open classic profile"; // (board 9b's words)
    if (kind == "outfits" || kind == "outfit_editor")
        return "Open classic Appearance"; // (the classic floater's name, rule 4.4)
    if (kind == "animation")
        return "Open classic animation";
    if (kind == "sound")
        return "Open classic sound";
    if (kind == "gesture")
        return "Open classic gesture";
    if (kind == "image")
        return "Open classic image preview";
    if (kind == "group")
        return "Open classic group"; // (board 25's words)
    return "";
}

inline std::vector<Row> rows(const Context& c)
{
    std::vector<Row> out;
    // (out in its own window, no in-viewer placement is ticked: that row is)
    const bool own = c.canOwnWindow && c.ownWindow;
    if (c.canDock)
    {
        // (the spot it is at always has room: it is there)
        const bool left = c.roomLeft || c.now == Placement::DockLeft, right = c.roomRight || c.now == Placement::DockRight,
                   bottom = c.roomBottom || c.now == Placement::DockBottom;
        out.push_back({ Choice::DockLeft, left ? "Dock left" : "Dock left (no room)", true, !own && c.now == Placement::DockLeft, false, !left });
        out.push_back({ Choice::DockRight, right ? "Dock right" : "Dock right (no room)", true, !own && c.now == Placement::DockRight, false, !right });
        out.push_back({ Choice::DockBottom, bottom ? "Dock at the bottom" : "Dock at the bottom (no room)", true,
                        !own && c.now == Placement::DockBottom, false, !bottom });
        out.push_back({ Choice::Float, "Float", true, !own && c.now == Placement::Floating, false, false });
        if (c.canOwnWindow)
            out.push_back({ Choice::OwnWindow, "Own window", true, own, false, false });
        // decision 3: a row of the menu of a panel docked to a side edge, absent from any other (rule 2.10)
        if (c.canCollapse && !own)
            out.push_back({ Choice::Collapse, "Collapse to the edge", false, false, false, false });
    }
    else
    {
        out.push_back({ Choice::Float, "Float", true, !own && c.now == Placement::Floating, false, false });
        if (c.canOwnWindow)
            out.push_back({ Choice::OwnWindow, "Own window", true, own, false, false });
        out.push_back({ Choice::ResetPlace, "Back to its first place", false, false, false, false });
    }
    if (classicFloater(c.kind)[0])
        out.push_back({ Choice::Classic, classicLabel(c.kind), false, false, true, false });
    return out;
}

// The placement after a choice (classic leaves it as it was).
inline Placement placementOf(Choice choice, Placement now)
{
    switch (choice)
    {
    case Choice::DockLeft: return Placement::DockLeft;
    case Choice::DockRight: return Placement::DockRight;
    case Choice::DockBottom: return Placement::DockBottom;
    case Choice::Float:
    case Choice::ResetPlace: return Placement::Floating;
    case Choice::Classic:
    case Choice::Collapse:
    case Choice::OwnWindow: break; // (out in its own window, its in-viewer placement is kept for its return)
    }
    return now;
}

inline bool movesPanel(Choice choice) { return choice != Choice::Classic; }

// Where the menu opens, in dp from the window's top left: its left edge `x` (right edges aligned with
// the more button's, kept 4 dp inside the window) and `y`, its top below the button, or (`above`:
// no room below) its bottom above it.
struct MenuAt
{
    float x = 0.f, y = 0.f;
    bool  above = false;
};

inline MenuAt menuAt(float buttonRight, float buttonTop, float buttonBottom, float width, float height, float rootW, float rootH)
{
    constexpr float kGap = 4.f;
    MenuAt          at;
    at.x = std::max(kGap, std::min(buttonRight - width, rootW - width - kGap));
    if (buttonBottom + kGap + height > rootH && buttonTop - kGap - height >= 0.f)
    {
        at.above = true;
        at.y     = buttonTop - kGap;
    }
    else
        at.y = buttonBottom + kGap;
    return at;
}
} // namespace sswhere
