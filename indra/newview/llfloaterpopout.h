/** Native presentation of existing floater view trees. */
#pragma once

#include "llfloater.h"
#include "llnativewindow.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

union SDL_Event;

class LLFloaterPopout
{
public:
    static void init();
    static void shutdown();
    static bool hasWork() { return sHasWork; }
    static bool ownsMouse();
    // A bounded host lookup, including OS visibility. Does not switch UI state.
    static bool isVisibleNativeView(const LLView* view);
    // Explicit Studio world actions restore/raise main without changing its
    // camera or borrowing a native root's coordinates.
    static void showWorldView();
    static bool isWorldViewMinimized();
    static bool prepareForQuit();
    static void closeAll();
    static void update();
    static void render(U64 frameBeforeMain);

    // ---- #1013 floaters that carry content of their own (ssnativewindows.cpp: an RmlUi document) ----
    // Such a floater has no registry name; it is saved under its string key ("sl_weather"), the name the
    // window's classic floater had, so a pop-out kept from then comes back.
    // Its saved presentation (NativeFloaterWindows): "popped", the OS window's size, place and monitor.
    static LLSD placement(const std::string& key);
    // Moves `floater` (visible, in gFloaterView) into an OS window of its own now. Only from sContentUpdate,
    // which runs in update(): outside event propagation, root traversal and draw. `restore`: a pop-out saved
    // from an earlier session, refused when its monitor is gone. False: it stays where it is.
    static bool popOut(LLFloater* floater, bool restore);
    // There is work for sContentUpdate (update() runs at the next frame).
    static void requestWork() { sHasWork = true; }
    // Runs at the end of every update(), after windows closed or failed were docked; true while it has more work.
    // Also at the end of prepareForQuit() with `quitting` (it docked every window): take the content back, open
    // nothing new.
    static std::function<bool(bool quitting)> sContentUpdate;
    // Draws a floater's own content into its native window instead of the LLView tree, inside that window's
    // UI scope: -1 not such a floater (the LLView draw), 0 nothing drawn this time, 1 drawn. `scale`:
    // framebuffer pixels per UI unit of that window (its display scale x UIScaleFactor). The surface is the
    // window's NativeSurfaceId (vk_ui_surface.h) for LLVulkanContext::renderUIWindow.
    static std::function<int(LLFloater*, U64 surface, F32 scale)> sContentRender;

private:
    struct Window;
    struct Context;
    struct Request { LLHandle<LLFloater> floater; bool pop; bool restore; };
    static bool event(LLNativeWindowID id, const SDL_Event& event);
    static bool detach(LLFloater* floater, bool restore);
    static bool dock(Window& window, bool rememberPopout, bool savePlacement = true);
    static void save(Window& window, bool popped);
    static LLSD placement(LLFloater* floater);
    static void syncGeometry(Window& window);
    static void hoverViews(Window& window, bool inside, MASK mask);
    static void clearHoverStates(Window* keep = nullptr);
    static void dispatchHover(Window& window, MASK mask);
    static bool sHasWork;
    static bool sCloseAll;
    static std::vector<Request> sRequests;
    static std::vector<std::unique_ptr<Window>> sWindows;
    static LLHandle<LLView> sMainFocus;
};
