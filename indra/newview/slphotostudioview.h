/**
 * @file slphotostudioview.h
 * @brief Photo Studio's native window (#1669) on the new interface kit: one RmlUi document (slphotostudiodoc.h) with
 *        Photo Studio, its panels out in windows of their own, the History and the standalone Scopes window. A view
 *        onto SLPhotoStudio and the pages (slphotostudiopage.h); no Photo Studio logic here. The RmlUi host shows it in
 *        every UIRenderer mode -- over the classic interface too -- while a window is open: a hosted document of the
 *        native-only windows' framework (ssnativewindows.h, SSNativeDocument), which runs it beside Weather's window
 *        and places the layer above the classic floaters. It takes the pointer first over its windows (its own input
 *        view, the root view's front child: drags on sliders, curves, wheels and window frames).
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

#ifndef SL_PHOTOSTUDIOVIEW_H
#define SL_PHOTOSTUDIOVIEW_H

namespace Rml
{
class Context;
}

class SLPhotoStudioView
{
public:
    enum Window
    {
        WIN_MAIN = 0,    // Photo Studio
        WIN_PANE = 1,    // 1..4: panel 0..3 out in a window of its own
        WIN_HISTORY = 5,
        WIN_SCOPES = 6,  // the standalone Scopes window
        WIN_COUNT = 7
    };
    static void showWindow(int window);
    static void hideWindow(int window);
    static bool windowShown(int window);
    // Photo Studio closes: its window, its panels' windows and the History (the Scopes window stays).
    static void closeStudioWindows();

    // ---- the native windows' host (ssnativewindows.cpp, SSNativeDocument) ----
    // A window is open: the host runs (in any UIRenderer mode) and starts the document.
    static bool wanted();
    static bool active();
    // Shows the document (created in `context` at the first call). False if it cannot load.
    static bool start(Rml::Context* context);
    // Hides it (it stays resident).
    static void stop();
    // The host's context goes away: forget the document (no RmlUi call).
    static void release();
    // Each frame while shown: refresh from Photo Studio. `density` is framebuffer pixels per UI unit (the document's
    // dp is a UI unit). True when the document changed.
    static bool sync(float density);
};

#endif // SL_PHOTOSTUDIOVIEW_H
