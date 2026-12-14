// #703 The status area's popovers (decision 15, option A of board 15): volume, media, graphics presets,
// camera presets and gestures as kit popovers under the status area (ssnewuistatusdocs.h kStatusPopRml),
// in place of the classic pull-downs. The rules (when they open and leave, the rows, the readings) are
// ssnewuistatuspop.h's; every control acts through the classic code the pull-downs used: the volume
// settings and their mute switches, the nearby media panel's row actions (LLPanelNearByMedia, so the
// parcel music choice the parcel manager reads stays one), the presets manager, the camera floater's
// preset switch, the gesture sets, the quality and complexity helpers of the classic Preferences. Each
// popover's link opens the native Settings at the row that holds its settings, as a Ctrl+K result does
// (sssearch::placementOf, the "row:" reveal). The status area (ssnewuistatus.cpp) drives it once a frame.
#pragma once

#include "llkeyboard.h"
#include "ssnewuistatuspop.h"

#include <functional>
#include <string>

namespace Rml
{
class Context;
class Element;
class ElementDocument;
}

class SSNewUIStatusPopover
{
public:
    using DocumentLoader = std::function<Rml::ElementDocument*(const char* rml, const char* name)>;

    static SSNewUIStatusPopover& instance();
    bool start(Rml::Context* context, const DocumentLoader& load);
    void stop();
    bool reload(const DocumentLoader& load);
    bool ownsDocument(const Rml::ElementDocument* doc) const;

    // What the status area sees this frame: the part under the pointer ("st-volume" ..., "" none), the
    // icons' centres, the status pill's box (dp from the window's top left) and the window's size (dp); `shown` false while
    // the status area is hidden (before login, mouselook, switched off); `menu` while one of its menus or
    // the Menu is open.
    struct Frame
    {
        std::string over;
        // each popover's icon's centre (dp from the window's left, by sspop::Kind; NaN: not shown)
        float       centre[6] = {};
        bool        shown = false, menu = false;
        float       left = 0.f, top = 0.f, right = 0.f, bottom = 0.f;
        float       width = 0.f, height = 0.f;
    };
    // Once a frame; true when the document changed (or a timer runs that wants frames).
    bool sync(const Frame& frame);
    // A left click on the icon of `kind` that opens (graphics, camera, gestures): kept open, or closed.
    void click(sspop::Kind kind);
    // A right press over the status area or the popovers (`hover` the element under it): true when it
    // was the popovers' (an icon's popover opened or closed, the scrim closed it, the popover kept it).
    bool rightPress(Rml::Element* hover);
    // Opened by its command (Ctrl+K, a pin): with the keyboard in it when Enter chose it.
    void command(sspop::Kind kind);
    // Keys: all of them while it holds the keyboard; Esc closes any.
    bool handleKey(KEY key, MASK mask);
    void close();
    sspop::Kind open() const;
};
