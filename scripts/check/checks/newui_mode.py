"""The interface choice takes effect at login (#703, login card task 1): UIRenderer is the session's mode, read
at startup and changed between frames, with no restart.

Compiles scripts/check/test_newui_mode.cpp with the host C++ compiler and runs it: a request waits for the next
frame (the last one of a frame wins, asked away and back is nothing), what each change from -> to stops and starts
(nothing stopped while the host's RmlUi session is down or poisoned), when the host is wanted (the login card keeps
it in classic mode, a poisoned host never comes back) and when classic mode records nothing.

Source rules:
  MODE      ssRmlUiMode() is the session's live mode (no value latched for the process); ssRmlUiSetMode only asks
            (ssmode::Session::request); ssRmlUiTick applies it first thing (before it returns for a Vulkan not
            up), so no frame changes mode half way.
  HOST      record() and ssRmlUiTick decide through ssmode::hostWanted with the login reason; record()'s classic
            idle through ssmode::hostIdle; documents() what it starts through ssmode::showsClassic / showsNew.
  TEARDOWN  the change stops SSNewUI / SSRmlUiClassic and lets the native windows mark the layer again
            (SSNativeWindows::rehook) with no Rml::Shutdown; the session goes only by the host's close().
  CHAT      ssNewUIChatComing reads the live mode.
  WORLD     the new interface shows nothing before STATE_STARTED: the bar waits for the world, the command
            surface, the Menu and the pin surface do not open, the settings floaters open classic, and stopping or
            abandoning it before login leaves the classic chrome as login has it (hidden).
  WORDING   no "restart" where the switch is at login: the Preferences label and tooltip, the settings comment,
            the catalog's lifecycle (Next login), and the classic switch's question (NewUIUseClassic).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-mode"
STAGE = "source"
DESCRIPTION = "the interface renderer changes at login with no restart: mode transitions tested; host, teardown, chat, pre-login and wording wired"
GUARDS = ("A mode change half way through a frame; Rml::Shutdown under the login card on a switch to Classic; the new "
          "interface's bar or windows on the login screen; 'restart' wording for a switch that happens at login.")

HEADER = "indra/newview/ssnewuimode.h"
TEST = "scripts/check/test_newui_mode.cpp"
HOST = "indra/newview/ssrmluihost.cpp"
HOST_H = "indra/newview/ssrmluihost.h"
NEWUI = "indra/newview/ssnewui.cpp"
MENUS = "indra/newview/ssnewuimenus.cpp"
WINDOW = "indra/newview/ssnewuiwindow.cpp"
NATIVE = "indra/newview/ssnativewindows.cpp"
NATIVE_H = "indra/newview/ssnativewindows.h"
CHAT = "indra/newview/ssnewuichat.cpp"
VIEWERWINDOW = "indra/newview/llviewerwindow.cpp"
PREFS_XUI = "indra/newview/skins/default/xui/en/panel_preferences_advanced.xml"
NOTIFICATIONS = "indra/newview/skins/default/xui/en/notifications.xml"
SETTINGS = "indra/newview/app_settings/settings.xml"
CATALOG_PY = "scripts/ui/prefs_catalog.py"
CATALOG_H = "indra/newview/ssnewuiprefscatalog.h"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def _function(text, signature):
    start = text.find(signature)
    if start < 0:
        return ""
    opening = text.find("{", start)
    depth, end = 1, opening + 1
    while depth and end < len(text):
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]


def source_rules(ctx):
    bad = []
    host = _code(_read(ctx, HOST))
    mode = _function(host, "uint32_t ssRmlUiMode() noexcept")
    if not mode:
        bad.append("MODE: %s lacks ssRmlUiMode()" % HOST)
    elif re.search(r"static\s+const\s+uint32_t", mode) or ".live()" not in mode:
        bad.append("MODE: ssRmlUiMode() must return the session's live mode (ssmode::Session::live), not a value latched once")
    setter = _function(host, "void ssRmlUiSetMode(uint32_t")
    if ".request(" not in setter or "stop()" in setter:
        bad.append("MODE: ssRmlUiSetMode must only ask (ssmode::Session::request); the change is applied between frames")
    tick = _function(host, "void ssRmlUiTick() noexcept")
    a, i = tick.find(".apply("), tick.find("isInitialized()")
    if a < 0 or i < 0 or a > i:
        bad.append("MODE: ssRmlUiTick must apply the asked-for mode first, before it returns for a Vulkan not up")
    if "void ssRmlUiSetMode(uint32_t" not in _read(ctx, HOST_H) or "void ssRmlUiRequestLogin(bool" not in _read(ctx, HOST_H):
        bad.append("MODE: %s must declare ssRmlUiSetMode and ssRmlUiRequestLogin" % HOST_H)

    record = _function(host, "void record(const VkUISurfaceTarget& target) noexcept")
    if "ssmode::hostWanted(" not in record or "ssmode::hostIdle(" not in record:
        bad.append("HOST: record() must decide through ssmode::hostWanted and ssmode::hostIdle")
    if "ssmode::hostWanted(" not in tick:
        bad.append("HOST: ssRmlUiTick must decide through ssmode::hostWanted")
    if "login" not in _function(host, "ssmode::Reasons reasons() const"):
        bad.append("HOST: the host's reasons must carry the login card's (loginRequested)")
    docs = _function(host, "bool documents()")
    if "ssmode::showsClassic(" not in docs or "ssmode::showsNew(" not in docs:
        bad.append("HOST: documents() must start what ssmode::showsClassic / showsNew say")

    apply = _function(host, "void modeChanged(uint32_t from, uint32_t to) noexcept")
    if not apply:
        bad.append("TEARDOWN: %s lacks Demo::modeChanged(from, to)" % HOST)
    else:
        for need in ("ssmode::change(", "SSNewUI::instance().stop()", "SSRmlUiClassic::instance().stop()", "SSNativeWindows::rehook()"):
            if need not in apply:
                bad.append("TEARDOWN: modeChanged must use %s" % need)
        if "Rml::Shutdown" in apply or "close()" in apply:
            bad.append("TEARDOWN: modeChanged must not end the RmlUi session (the host's close() does, when no reason is left)")
        if "poisoned" not in apply:
            bad.append("TEARDOWN: modeChanged must make no RmlUi call on a poisoned host")
    if "static void rehook()" not in _read(ctx, NATIVE_H) or "void SSNativeWindows::rehook()" not in _code(_read(ctx, NATIVE)):
        bad.append("TEARDOWN: SSNativeWindows::rehook() (the layer mark again after a mode change) is missing")
    hook = _function(_code(_read(ctx, NATIVE)), "void hookLayer(bool on)")
    if not re.search(r"ssRmlUiMode\(\)\s*!=\s*0\)\s*\{[^}]*sPresentHook\s*==\s*&presentHook", hook):
        bad.append("TEARDOWN: hookLayer must let go of its mark when the mode is not 0 (the new interface or the presenter marks)")

    chat = _code(_read(ctx, CHAT))
    if "ssRmlUiMode() == 2" not in _function(chat, "bool ssNewUIChatComing("):
        bad.append("CHAT: ssNewUIChatComing must read the live mode (ssRmlUiMode() == 2)")

    newui = _code(_read(ctx, NEWUI))
    start = _function(newui, "bool SSNewUI::start(Rml::Context* context)")
    if re.search(r"s->bar->Show\(", start) and "inWorld()" not in start:
        bad.append("WORLD: SSNewUI::start must not show the bar before STATE_STARTED")
    sync = _function(newui, "bool SSNewUI::sync(float density, bool glass)")
    if "holdBar(" not in sync or "inWorld()" not in sync or not re.search(r"if\s*\(\s*world\s*\)\s*\{\s*hideClassicChrome\(s,\s*true\);\s*s->chromeTaken\s*=\s*true", sync):
        bad.append("WORLD: SSNewUI::sync must hold the bar back until STATE_STARTED (holdBar) and take the classic chrome only in world")
    if not re.search(r"gFloaterView\s*&&\s*!world\s*\)\s*gFloaterView->setReservedEdges\(0,\s*0\)", sync):
        bad.append("WORLD: before login no strip is kept from the classic windows (setReservedEdges(0, 0))")
    for sig in ("void SSNewUI::togglePalette()", "void SSNewUI::openPinPalette(", "void SSNewUI::toggleMenu()"):
        if "inWorld()" not in _function(newui, sig):
            bad.append("WORLD: %s must do nothing before STATE_STARTED" % sig)
    for sig in ("void SSNewUI::stop()", "void SSNewUI::abandon() noexcept"):
        if not re.search(r"if\s*\(\s*s->chromeTaken\s*\)\s*hideClassicChrome\(s,\s*false\)", _function(newui, sig)):
            bad.append("WORLD: %s must give the classic chrome back only in world (at login it stays hidden)" % sig)
    menus = _code(_read(ctx, MENUS))
    if "STATE_STARTED" not in _function(menus, "bool SSNewUIMenus::handleKey("):
        bad.append("WORLD: F10 must not open the Menu before STATE_STARTED (SSNewUIMenus::handleKey)")
    window = _code(_read(ctx, WINDOW))
    handler = window[window.find("setOpenRequestHandler("):]
    handler = handler[:handler.find("});") + 3]
    if not re.search(r"if\s*\(\s*preferences\s*&&\s*LLStartUp::getStartupState\(\)\s*<\s*STATE_STARTED\s*\)\s*return false", handler):
        bad.append("WORLD: the settings floaters must open classic before STATE_STARTED (the open-request handler)")
    vw = _code(_read(ctx, VIEWERWINDOW))
    if not re.search(r'LLStartUp::getStartupState\(\)\s*>=\s*STATE_STARTED[^;]*matches\("command_palette"', vw):
        bad.append("WORLD: Ctrl+K must reach the command surface only in world (llviewerwindow.cpp)")

    xui = _read(ctx, PREFS_XUI)
    m = re.search(r'name="ui_renderer_label"[^>]*>(.*?)</text>', xui, flags=re.S)
    if not m or "restart" in m.group(1).lower():
        bad.append("WORDING: the Preferences label must not say restart (the switch is at login)")
    m = re.search(r'name="ui_renderer_combo"[^>]*tool_tip="([^"]*)"', xui, flags=re.S)
    if not m or "restart" in m.group(1).lower() or "login" not in m.group(1).lower():
        bad.append("WORDING: the renderer combo's tooltip must say it takes effect at the next login")
    s = _read(ctx, SETTINGS)
    m = re.search(r"<key>UIRenderer</key>\s*<map>\s*<key>Comment</key>\s*<string>([^<]*)</string>", s)
    if not m or "restart" in m.group(1).lower():
        bad.append("WORDING: settings.xml's UIRenderer comment must not say restart required")
    if not re.search(r"'UIRenderer':\s*'Next login / restart'", _read(ctx, CATALOG_PY)):
        bad.append("WORDING: prefs_catalog.py's lifecycle for UIRenderer must be 'Next login / restart'")
    row = [l for l in _read(ctx, CATALOG_H).splitlines() if '"UIRenderer"' in l]
    if not row or "Viewer restart" in row[0] or "after a restart" in row[0]:
        bad.append("WORDING: the generated catalog still says restart for UIRenderer (regenerate it: scripts/ui/prefs_catalog.py)")
    note = re.search(r'name="NewUIUseClassic"\s+type="alertmodal">(.*?)</notification>', _read(ctx, NOTIFICATIONS), flags=re.S)
    if not note or "restart" in note.group(1) or "next login" not in note.group(1):
        bad.append("WORDING: NewUIUseClassic must say the switch is at the next login")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: mode tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_mode")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("mode tests pass; " if tested else "") + "live mode, tick applies, teardown, chat, pre-login, wording wired"
