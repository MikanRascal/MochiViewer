// #703 The new interface's status area (board 1): the classic status bar's parts as the top bar's right
// pill, in the kit's style (ssnewuistatusdocs.h), and its menus (ssnewuimenus.h). The top bar
// (ssnewui.cpp) places it with its other two pills through ssbar::fit (ssnewuibarlayout.h): it gives
// its measures (measure) and takes its line and how many of its parts fold (sync's Placement).
//
// Parts, left to right as drawn (the chat chip and the bell join at the front), each one shown or not
// (a setting each, Persist; the Status bar page of the Menu and the command surface toggle them).
// Shown by default: L$, presets, gestures, media, volume, frame rate, clock; the parcel, ping / loss
// and bandwidth are off:
//   parcel     the rating (G / M / A) and the restrictions here (no voice, fly, push, build,
//              scripts, avatars hidden; damage and health); click: About Land   UINewStatusParcel
//   frame rate rendered frames per second, green / amber / red (45 / 25), in accent while frame
//              generation or VR space warp adds frames; click: frame timings, Shift+click:
//              statistics                                                        ShowStatusBarFPS
//   network    ping to the region (green < 120 ms, amber < 250, red) and packet loss (green
//              < 0.5 %, amber < 2 %, red); click: statistics                     UINewStatusNet
//   bandwidth  data received, kbps; click: statistics                           ShowNetStats
//   time       "8:42 PM SLT" (12 / 24 h, seconds: the classic settings); the date in its tip
//                                                                                UINewStatusTime
//   L$         "L$1,250" and a chevron (hidden as "L$****" with ObscureBalanceInStatusBar); click: its
//              menu (Buy L$, Shop, then refresh, hide, transaction log)                       UINewStatusBalance
//   media      play / pause all media (off without media); resting on it or a right-click: the nearby
//              media popover                                                     UINewStatusMedia
//   volume     mute all (click); resting on it or a right-click: the volume popover UINewStatusVolume
//   presets    graphics and camera presets (their popovers)                      UINewStatusPresets
//   gestures   gesture sets (its popover)                                        GestureSetsShowStatusBarIcon
// The more menu (the old "..." part) is gone: its rows are the Menu's (board 3): Settings first,
// Help, Report Bug, About and Quit in their classic menus, the parts under Menu, Status bar.
// The whole bar: UINewStatusBar. The five popovers (decision 15) are kit popovers acting through the
// classic code (ssnewuistatuspopover.h). Values refresh 4x a second and only changes reach the document.
// Hidden before login, in mouselook and in camera mode (with the rest of the interface).
#pragma once

#include "llkeyboard.h"
#include "ssnewuibarlayout.h"

#include <functional>
#include <string>
#include <vector>

namespace Rml
{
class Context;
class Element;
class ElementDocument;
}

class SSNewUIStatus
{
public:
    using DocumentLoader = std::function<Rml::ElementDocument*(const char* rml, const char* name)>;

    static SSNewUIStatus& instance();
    // The bar and its menus; false when they could not start (the rest of the interface goes on).
    bool start(Rml::Context* context, const DocumentLoader& load);
    void stop();
    bool active() const;
    // The documents again under new tokens (a theme switch).
    bool reload(const DocumentLoader& load);
    // Its documents (the bar, its menus).
    bool ownsDocument(const Rml::ElementDocument* doc) const;
    // The bar's bottom edge plus a gap (dp, UI units) while it shows, else 0: the native windows
    // keep below it (ssnewuiwindow.cpp), as they keep below the classic menu bar.
    int bottomDp() const;
    // Where the top bar puts it: its top (dp) at the window's right edge, whether that is on the top bar
    // at the bottom edge (no top inset for the windows then), and how many of its parts fold (ssbar's
    // order: bandwidth, ping and loss, parcel, gestures, camera and graphics presets, media, volume,
    // frame rate; never the clock or the L$).
    struct Placement
    {
        int  topDp       = 4;
        bool atBottom    = false;
        int  partsHidden = 0;
        int  style       = 0; // the top bar's style (sspin::Style): Full width draws no pill of its own
        int  dropLit     = 0; // a pin dragged (task 11): the top bar lit (1), under the pointer (2); board 5 lights all its groups
    };
    // Its width (dp) with every switched-on folding part shown, and those parts' widths in folding
    // order (a folded part as it was last laid out); nothing while it is hidden.
    struct Measure
    {
        float width = 0.f;
        float parts[ssbar::kParts] = {};
    };
    Measure measure(float density) const;
    // True when a document changed.
    bool sync(const Placement& at, float density);
    // What the Menu's Status bar rows switch (board 3): the whole status area first ("Show the status
    // bar"), then each part in the status area's order, with its setting and its command surface id
    // (the rows pin as that command does).
    struct Part
    {
        std::string id, control, label;
    };
    static std::vector<Part> parts();
    // A right press on the status area or its popovers (`hover` under it): true when a popover took it
    // (an icon's popover opened or closed, rule 7.8).
    static bool rightPress(Rml::Element* hover);
    // Keys for the popovers: Esc closes one; all keys while one opened from the keyboard holds them.
    static bool handleKey(KEY key, MASK mask);
    // The classic top row is hidden (the main bar takes its place at the window's top edge).
    static bool classicRowHidden();
    // The classic chrome back without RmlUi calls (the RmlUi layer failed for the session).
    static void restoreClassic();
};
