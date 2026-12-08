/**
 * @file sscamerapanelctl.h
 * @brief #703 Panels over camera mode (decision 9.3, boards 11 / 11b): the new interface's native panels camera
 *        mode's own Menu opens (Inventory; Chat once the maintainer's chat is ready), floating inside the band the
 *        rail keeps to, on top of the camera overlay. The rules are sscamerapanels.h (tested); this drives the
 *        native window framework (SSNewUIWindows, its public calls only) and routes the pointer and the keys.
 *
 * Camera mode remembers a place for each panel apart from its place in play (SLCameraModePanelPlaces); a camera
 * placement is never stored as play's, and leaving puts play's layout back (rule 2.8). Without the new interface's
 * native windows nothing opens (the Menu's row says why).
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

#ifndef SL_CAMERAPANELCTL_H
#define SL_CAMERAPANELCTL_H

#include "indra_constants.h"
#include "llkeyboard.h"
#include "sscamerapanels.h"
#include "stdtypes.h"

#include <string>
#include <vector>

class SSCameraPanels
{
public:
    // Camera mode begins (before the RmlUi host hides the interface's documents) and ends.
    static void enter();
    static void leave();
    // The viewer quits in camera mode: play's saved windows go back and are written at once (no RmlUi call).
    static void quit();

    // What the Menu can open now (the new interface's windows, RLVa).
    static sscampanel::Avail avail();
    // The Menu's row or the panel's key (Ctrl+I): opens it in the band; open, it closes.
    static void toggle(sscampanel::Panel panel);
    static void open(sscampanel::Panel panel);

    // Each frame from the camera document's sync (`density`: framebuffer pixels per UI unit, `glass`: the kit's
    // blur runs): keeps the panels in the band, hides other windows opened meanwhile, refreshes the windows. True
    // when a document changed.
    static bool sync(float density, bool glass, const sscampanel::Layout& layout);
    static bool anyShown();
    // The shown panels' rects (dp, the camera document's): the stream keeps clear of them.
    static std::vector<sscampanel::Rect> shownRects();
    // A panel's text field has the keys (camera mode's keys stand back).
    static bool typing();
    // A panel came to the front since the last call (a popover of camera mode is pulled over it again).
    static bool takeRaised();

    // INPUT (window UI coordinates). The panels have first refusal over their own area: every press there is
    // theirs (left, right, middle, side buttons), and a press elsewhere lets go of their field and activity.
    enum class Mouse
    {
        No,      // not over a panel: camera mode's
        Taken,   // the panel's
        ToTools, // an item dragged out of a panel: its release goes to the drag tool (a drop on the world)
    };
    static Mouse handleMouse(S32 x, S32 y, MASK mask, EMouseClickType click, bool down);
    // The pointer over a panel (its cursor), a panel moved or resized, an item's drag starting.
    static bool handleHover(S32 x, S32 y, MASK mask);
    static bool handleWheel(S32 x, S32 y, S32 clicks);
    // Esc while a panel is moved or resized (cancelled); every key while a panel's field types (Esc: the field
    // lets go, after a popover of camera mode).
    static bool handleKey(KEY key, MASK mask);
    static bool handleChar(llwchar uni_char);
    // The active panel's list keys (arrows, page keys, Delete, Tab) while no field types.
    static bool handleNavKey(KEY key, MASK mask);
    // Esc's panel step (rule 2.7): the front panel closes.
    static void closeFront();
    // A row of a panel's "where it lives" menu in camera mode.
    static void runWhere(const std::string& key, int choice);
    // An item is being dragged with the drag tool (the camera's pointer handling stands back).
    static bool dragToolActive();
    // A shown panel is under this window point.
    static bool over(S32 x, S32 y);
};

#endif // SL_CAMERAPANELCTL_H
