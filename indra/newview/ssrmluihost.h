// #703 RmlUi host: process lifecycle, the main-window context and its documents.
//
// UIRenderer, the session's mode (ssnewuimode.h): read at the first frame, changed at login with no restart:
//   0 = Classic, the LLView renderer (default while the RmlUi presenters grow);
//   1 = Classic on RmlUi: the current UI, presented through RmlUi where every view of a
//       floater has a presenter (ssrmluiclassic.h), the LLView renderer elsewhere;
//   2 = New: the new interface (ssnewui.h), its own documents over the classic LLView UI (shown from
//       STATE_STARTED: before login it starts, but shows nothing).
// RenderVKRmlUiDemo (session only) adds the glass proof document in any mode.
// Camera mode (#1572) installs the host in any mode at its first entry (ssRmlUiRequestCamera) and
// keeps it for the session; while camera mode is closed in mode 0 the host records nothing.
#pragma once

#include <cstdint>
#include <string>

#include "llcursortypes.h"

// Once per frame, before the frame records (llviewerdisplay.cpp): applies a mode asked for since the last
// frame, then installs or removes the host.
void ssRmlUiTick() noexcept;
// The mode this frame uses (0, 1 or 2): UIRenderer at startup, then the last ssRmlUiSetMode applied. Live:
// read it each time (documents, the native windows' layer mark, chat routing), never cache it.
uint32_t ssRmlUiMode() noexcept;
// #703 Asks for another mode (above 2 is 2). Applied between frames, at the top of the next ssRmlUiTick, never
// inside a frame: 0 -> 2 starts the new interface in the next recorded frame; 2 -> 0 (and 1 -> 0) stops the
// presenter then, and the RmlUi session stays while another reason holds the host (the login card, camera
// mode, a native window), else the host closes it (Rml::Shutdown) as before. It does not write UIRenderer:
// the caller saves the choice. Meant for login (the login card's Log in); in world it works but is not used
// (the classic switch, askClassic, writes UIRenderer for the next login).
void ssRmlUiSetMode(uint32_t mode) noexcept;

// #703 The login card: held while it may show (true), let go when it will not show again (false). While held
// the host is installed and records every frame in every mode (its documents in UI units, like the new
// interface's), so a switch of mode at login keeps the RmlUi session. Not sticky: the card lets go.
void ssRmlUiRequestLogin(bool want) noexcept;
// The login card can show: Vulkan is up and RmlUi is not poisoned. False: the classic login panel shows.
// (A host that failed to start retries every 5 s; the card's own document failing to load is the card's.)
bool ssRmlUiLoginUsable() noexcept;
// The login card's document failed to come up this session (not retried): the classic login panel shows.
// #703 The login card was drawn (a frame with it recorded: its interface pipelines are compiled); false while it waits,
// and again once it stops. The launch's cross-fade starts here (sslogin::launch).
bool ssRmlUiLoginDrawn() noexcept;
bool ssRmlUiLoginBroken() noexcept;

// Camera mode is about to open: install the host (any UIRenderer mode, sticky for the session).
void ssRmlUiRequestCamera() noexcept;
// Camera mode's overlay can be shown: Vulkan is up and RmlUi is neither poisoned nor failed to
// start the camera document. False: snapshots use the classic snapshot window.
bool ssRmlUiCameraUsable() noexcept;
// The overlay cannot come back this session (poisoned, or it kept failing): camera mode gives way
// to the classic window. A device reset being recovered is not a failure.
bool ssRmlUiCameraFailed() noexcept;
// Video Studio (#1668), the same way: install the host for it (sticky), whether its overlay can
// show, and whether it failed for the session (the studio then leaves).
void ssRmlUiRequestStudio() noexcept;
bool ssRmlUiStudioUsable() noexcept;
bool ssRmlUiStudioFailed() noexcept;
// #1669 The native-only windows (ssnativewindows.h): install the host for them (sticky, any mode), and
// whether they can show (Vulkan up, RmlUi not poisoned).
void ssRmlUiRequestNativeWindows() noexcept;
bool ssRmlUiNativeWindowsUsable() noexcept;
// #1013 Pop-out windows (ssnativewindows.cpp, in LLFloaterPopout's native OS windows): a native-only window out
// in an operating-system window of its own has an RmlUi context of its own there, on a backend of its own (one
// per target, its own copy of the skin atlas), drawn into that window's swapchain through
// LLVulkanContext::renderUIWindow's recorder. The host owns them with its RmlUi session: close() removes them
// before Rml::Shutdown, poison() forgets them without an RmlUi call, a GPU-loss shutdown retires them. A slot
// keeps its backend after its window went back (the next pop-out there reuses it) until the session ends.
namespace Rml
{
class Context;
}
inline constexpr uint32_t kRmlUiAuxSlots = 16;
// The context of pop-out slot `slot` (made at the first call): null while RmlUi is not up (or failed).
Rml::Context* ssRmlUiAuxContext(uint32_t slot) noexcept;
// Draws slot `slot` into the native window `surface`: laid out and captured again when `changed`, or when the
// target's size or `density` (framebuffer pixels per dp) changed. False: nothing drawn this time.
bool ssRmlUiAuxRender(uint32_t slot, uint64_t surface, float density, bool changed) noexcept;
// The window went back: its context (and the documents in it) go now, its backend later.
void ssRmlUiAuxRelease(uint32_t slot) noexcept;
// The cursor the hovered RmlUi element asks for (its RCSS `cursor`: "text", "pointer", ...; empty
// for the default), as RmlUi last reported it.
const std::string& ssRmlUiCursor() noexcept;
// ...as the viewer's cursor: the I-beam for "text", the hand for "pointer", the arrow otherwise.
ECursorType ssRmlUiCursorType() noexcept;
