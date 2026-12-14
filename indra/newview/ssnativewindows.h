/**
 * @file ssnativewindows.h
 * @brief Slipstream's native-only windows (#1669): floating windows on the new interface kit that
 *        run in every UIRenderer mode, the classic UI included, and have no classic floater. The
 *        first one is Weather (slweatherview.cpp).
 *
 * Camera mode and Video Studio (the precedents) are full-screen overlay modes over the hidden
 * interface. These are ordinary windows over the live classic UI instead, so they share the RmlUi
 * host's context without its overlay slot:
 *  - the host (ssrmluihost.cpp) installs itself for them on the first open (sticky, as for the
 *    overlays), starts and stops their documents with documents(), and refreshes them with sync()
 *    while no overlay shows (an overlay mode hides them with every other document, and they come
 *    back after it);
 *  - an input view, frontmost in the root view, gives them first refusal of the pointer over their
 *    documents (press, release, hover, wheel, tooltips) and takes the keyboard while one of their
 *    text fields types; everything else goes on to the classic views and the world;
 *  - with the classic UI (UIRenderer 0) the RmlUi layer is marked in the LLView draw where the new
 *    interface marks it (before the menu holder; before the popup holder while a classic modal is
 *    up), so menus, tooltips and confirmations stay above the windows. UIRenderer 2 marks it itself.
 *  - the frame is the kit's: <whead/> (title, the "where it lives" button, close) and <wgrip/>. The header
 *    moves the window, the grip resizes it; the window stays on the area floaters use, and its rect is kept
 *    in the floater's own rect control (floater_rect_<name>, as a classic floater's save_rect).
 *  - #1013 the "where it lives" menu (decision 3) has Float, Own window and Back to its first place. Own
 *    window pops the window out into an operating-system window of its own through the classic pop-out
 *    machinery (LLFloaterPopout: the SDL window, its Vulkan swapchain, the input routing, the saved
 *    "popped" state and OS-window rect in NativeFloaterWindows): a carrier floater with no chrome stands
 *    in for the floater there, its input view takes that window's pointer and keys, and the document is
 *    loaded in an RmlUi context of its own (ssrmluihost.h) drawn into that window's swapchain. The OS
 *    close button and Float put it back; its own close button closes it (remembered as out: it opens out
 *    again). Photo Studio's panes stay in-viewer windows of its one document.
 *
 * Open, close and toggle go through SSNativeWindows (the menus' and toolbar's functions, the SLURL
 * handler). No RmlUi call is made once the host is gone (release()).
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

#ifndef SL_NATIVEWINDOWS_H
#define SL_NATIVEWINDOWS_H

#include "indra_constants.h"
#include "stdtypes.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <string>

namespace Rml
{
class Context;
class DataModelConstructor;
class Element;
class ElementDocument;
}

// One native-only window: its document, its data model and its refresh. The framework owns the
// frame, the geometry, the input and the document's life.
class SSNativeWindow
{
public:
    virtual ~SSNativeWindow() = default;
    // The window's name: the entry points' ("sl_weather", the name its classic floater had) and the
    // rect control's (floater_rect_<name>).
    virtual const char* name() const = 0;
    virtual const char* title() const = 0;
    // The RML (std only, the lab renders it too) and the data model name written in it.
    virtual const char* rml() const = 0;
    virtual const char* model() const = 0;
    // Binds its variables and event callbacks (the framework binds "title" and "wstatus").
    virtual bool bind(Rml::DataModelConstructor& m) = 0;
    // Each frame while shown: refresh from the viewer's models. True when the document changed.
    virtual bool sync(F64 now) = 0;
    // Enter in one of its text fields, or the field let go (a click elsewhere, Esc, the window closed):
    // take its text.
    virtual void fieldDone(Rml::Element* field) {}
    // A key while one of its text fields types (before the field gets it); true when handled.
    virtual bool fieldKey(Rml::Element* field, KEY key, MASK mask) { return false; }
    virtual void opened() {}
    virtual void closed() {}
    // #1669 (Pose Studio) A control the window draws and drags itself (a dial turned around its centre,
    // a figure's bone picked) takes a left press: `x`, `y` in window pixels (RmlUi's, top left). True
    // when taken: the pointer is then the window's (drag) until release, or captureLost when the
    // mouse is taken away; RmlUi never sees that press.
    virtual bool press(Rml::Element* hover, float x, float y, MASK mask) { return false; }
    virtual void drag(float x, float y, MASK mask) {}
    virtual void release(float x, float y, MASK mask) {}
    virtual void captureLost() {}
    // The wheel over the window, before RmlUi scrolls: true when the window took it (a numeric field
    // stepped, a dial turned).
    virtual bool wheel(Rml::Element* hover, S32 clicks, MASK mask) { return false; }
    // The default size (dp) and the smallest.
    virtual float defaultWidth() const { return 360.f; }
    virtual float defaultHeight() const { return 640.f; }
    virtual float minWidth() const { return 300.f; }
    virtual float minHeight() const { return 240.f; }

    // ---- the framework's (valid while the document exists) ----
    Rml::DataModelHandle  handle;
    Rml::ElementDocument* doc = nullptr;
    // #1013 The document changed since its window last drew it (dirty(), changed(), its input): out in an OS window
    // of its own, that window captures it again.
    bool repaint = false;
    // The document changed: capture the layer again (a variable dirtied).
    void dirty(const char* variable);
    void changed();
};

// A set of native-only windows that keeps its own document, frames and pointer routing (Photo Studio: one document
// for its window, its panels out in windows of their own, the History and the Scopes window, with drags on sliders,
// curves and wheels; slphotostudioview.cpp). The framework runs it beside its windows: the host's documents / sync /
// release, its busy state and the classic layer mark; the document's own input view takes its pointer.
struct SSNativeDocument
{
    bool (*wanted)() = nullptr;               // a window of it is open
    bool (*active)() = nullptr;               // its document shows
    bool (*start)(Rml::Context*) = nullptr;   // show the document (made in the context at the first call)
    void (*stop)() = nullptr;                 // hide it
    void (*release)() = nullptr;              // the context is gone: forget the document (no RmlUi call)
    bool (*sync)(float density) = nullptr;    // each frame while it shows; true when it changed
};

class SSNativeWindows
{
public:
    // A hosted document (above), registered once; it lives for the session.
    static void addDocument(const SSNativeDocument& document);
    // ---- entry points ----
    // `window` lives for the session (a static of its own file). Registered once, by name.
    static void add(SSNativeWindow* window);
    static bool open(const std::string& name);
    static void close(const std::string& name);
    static void toggle(const std::string& name);
    static bool isOpen(const std::string& name);
    // A native-only window by this name exists (the SLURL handler opens it instead of a floater).
    static bool has(const std::string& name);
    // Counts the pointer's presses, drags, releases and wheel turns on the windows: a control's value that
    // changed while it moved on is the person's doing (a window tells them from the values it set itself).
    static U32 inputSerial();
    // #1013 Decision 3's "Own window": the window out in an operating-system window of its own, or back in the
    // viewer (what its "where it lives" menu does). Out, its document is drawn there by an RmlUi context of its own.
    static void popOut(const std::string& name, bool out);
    static bool isPoppedOut(const std::string& name);

    // ---- the RmlUi host (ssrmluihost.cpp) ----
    // A window was opened this session: the host stays installed for them (in any UIRenderer mode).
    static bool requested();
    // A window is open or its document still shows: the host runs its frame.
    static bool busy();
    // Starts the documents of the open windows, hides the others. Called while no overlay mode shows.
    // A window whose document cannot load is closed (logged).
    static void documents(Rml::Context* context);
    // Each frame while no overlay mode shows: `density` framebuffer pixels per UI unit, `glass` the blur
    // runs. True when a document changed.
    static bool sync(float density, bool glass);
    // The host's context goes away: forget every document (no RmlUi call). Open windows stay open and
    // come back when the host starts again.
    static void release();
    // #703 The interface mode changed (between frames, after the old presenter let go of LLView::sPresentHook):
    // in mode 0 the windows mark the RmlUi layer in the LLView draw again; in 1 or 2 they let go of their mark.
    static void rehook();
};

#endif // SL_NATIVEWINDOWS_H
