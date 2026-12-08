"""Panels from camera mode's own Menu (#703, decision 9.3, boards 11 / 11b).

Compiles scripts/check/test_camera_panels.cpp with the host C++ compiler and runs it: the Menu's rows (Inventory
first, no Photo Studio row, the Chat slot kept until the maintainer's chat is ready, greyed rows say why), the band
the panels float in, their default home, clamping, dragging and resizing inside the band, camera mode's own saved
places (garbage loads nothing), play's layout put back on leaving, Esc's order and the stream keeping clear.

Source rules:
  MENU    the Menu button and its short list live in camera mode's document; no Photo Studio row in that list.
  PLACE   camera mode places a panel without remembering it as play's place; only leaving puts play's back.
  INPUT   presses over a panel are the panel's (before the overlay and the picture); an item dragged out of it
          reaches the drag tool (drops on the world and avatars as in play); a panel's field owns the keys.
  RLVA    Inventory honours @showinv (the floater registry's and the side panel's checks, SSNewUIWindows::canOpen).
  AVAIL   the Menu's Inventory is available when the native Inventory can open (nativeOn: default settings, not
          after the RmlUi host was abandoned), not merely while the windows run.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "camera-panels"
STAGE = "source"
DESCRIPTION = "camera mode's panels: Menu rows, band, home, clamps, places, play layout back, Esc order (tests)"
GUARDS = "A panel covering the camera's controls, play's layout overwritten by camera mode, drops eaten by the overlay."

HEADER = "indra/newview/sscamerapanels.h"
TEST = "scripts/check/test_camera_panels.cpp"
CTL = "indra/newview/sscamerapanelctl.cpp"
VIEW = "indra/newview/sscameraview.cpp"
MODE = "indra/newview/sscameramode.cpp"
STRINGS = "indra/newview/skins/default/xui/en/strings.xml"
SETTINGS = "indra/newview/app_settings/settings.xml"
CMAKE = "indra/newview/CMakeLists.txt"
HDR = "indra/newview/sscamerapanels.h"
DND = "indra/newview/lltooldraganddrop.cpp"
RESTORE = "indra/newview/sscamerarestore.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _rml(view):
    m = re.search(r'kCameraRml = R"rml\((.*?)\)rml"', view, flags=re.S)
    return m.group(1) if m else ""


def source_rules(ctx):
    bad = []
    ctl, view, mode = _read(ctx, CTL), _read(ctx, VIEW), _read(ctx, MODE)
    strings, settings, cmake = _read(ctx, STRINGS), _read(ctx, SETTINGS), _read(ctx, CMAKE)
    rml = _rml(view)
    hdr, dnd, restore = _read(ctx, HDR), _read(ctx, DND), _read(ctx, RESTORE)
    if not ctl:
        bad.append("CTL: %s is missing" % CTL)
        return bad
    # MENU
    if 'id="cmenubtn"' not in rml or 'id="cmenu"' not in rml:
        bad.append("MENU: the Menu button (#cmenubtn) and its list (#cmenu) are not in camera mode's document")
    m = re.search(r'<div id="cmenu".*?\n</div>', rml, flags=re.S)
    block = m.group(0) if m else ""
    if re.search(r"studio|Studio", block):
        bad.append("MENU: camera mode's Menu must have no Photo Studio row (decision 9.3)")
    if 'within(hover, "cmenu")' not in view or 'within(hover, "pwhere")' not in view:
        bad.append("MENU: a press inside the Menu or a panel's where menu must not close it before its row's click")
    if "sscampanel::menuRows" not in view:
        bad.append("MENU: the Menu's rows must come from sscampanel::menuRows (the tested list)")
    if not re.search(r"#helpbtn \{[^}]*left: 66dp", rml) or not re.search(r"#status \{[^}]*left: 98dp", rml):
        bad.append("MENU: the help button moves to 66 dp and its pills to 98 dp (the Menu button is first, board 11b)")
    # PLACE
    for call in re.findall(r"windows\(\)\.place\(([^;]*)\);", ctl):
        if not re.search(r",\s*false\s*\)?$", call.strip()) and "keepPlay" not in call:
            bad.append("PLACE: windows().place(%s) remembers a camera placement as play's" % call.strip())
    if "sscampanel::Session" not in ctl or ".leave()" not in ctl:
        bad.append("PLACE: leaving must put play's layout back through sscampanel::Session::leave")
    if "SLCameraModePanelPlaces" not in ctl or "<key>SLCameraModePanelPlaces</key>" not in settings:
        bad.append("PLACE: camera mode's own places live in SLCameraModePanelPlaces (settings.xml)")
    if "sscampanel::clampTo" not in ctl or "sscampanel::band" not in ctl:
        bad.append("PLACE: panels are kept in the band (sscampanel::band / clampTo)")
    # INPUT
    if "SSCameraPanels::handleMouse" not in mode or mode.find("SSCameraPanels::handleMouse") > mode.find("SSCameraView::handleMouse"):
        bad.append("INPUT: presses over a panel go to it before the overlay and the picture (SSCameraPanels::handleMouse first)")
    if "LLToolDragAndDrop" not in ctl or "dragToolActive" not in mode or "Mouse::ToTools: return false" not in mode:
        bad.append("INPUT: an item dragged out of a panel must reach the drag tool (drops as in play)")
    if "SSCameraPanels::handleKey" not in mode or "SSCameraPanels::handleChar" not in mode:
        bad.append("INPUT: a panel's field owns the keys and characters while typing")
    if "sscampanel::escape" not in mode:
        bad.append("INPUT: Esc goes popover, field, panel, mode through sscampanel::escape")
    if '"Inventory"' not in mode or "matchesMenuItem" not in mode:
        bad.append("INPUT: Inventory keeps its play key (the menu item's binding, Ctrl+I) in camera mode")
    # FIX ROUND 1
    if "sscampanel::Presses" not in ctl or "swallowLeft" in ctl:
        bad.append("INPUT: a press's release goes through sscampanel::Presses (a drag that ends swallows nothing after it)")
    if "sscampanel::movedPast" not in ctl:
        bad.append("PLACE: a click on the header is not a move (camera mode's place stored only past the slop)")
    if "overDocument(" not in ctl or "endDrag()" not in ctl:
        bad.append("INPUT: an item let go over camera mode's own controls is dropped nowhere (endDrag), never on the world behind them")
    if "SSCameraMode::active()" not in dnd or "new_ui_input" not in dnd:
        bad.append("INPUT: in camera mode the drag tool offers a drop only to the new interface's input view and the world, never to hidden classic views")
    if not re.search(r"dragToolActive\(\)\s*&&\s*key == KEY_ESCAPE", ctl):
        bad.append("INPUT: Esc during an item's drag ends the drag (nothing else)")
    if "restorePlay(" not in ctl or "mMinimised" not in ctl or "mWant" not in ctl:
        bad.append("PLACE: play's own state (folded, docked, the spot it wants) is recorded and put back; camera mode never opens play's window through open()")
    # MERGE WITH 17b / 17c
    for f in ("mCollapsed", "mStretch", "mTabOrder", "mTabFront", "mOpenRect", "mDockRect"):
        if f not in ctl:
            bad.append("PLACE: play's %s is recorded and put back (tasks 17b / 17c)" % f)
    if "sscampanel::take(" not in ctl or "sscampanel::closedState(" not in ctl or "sscampanel::back(" not in ctl:
        bad.append("PLACE: play's state goes through sscampanel::take / back / closedState (docked: borrowed in its group)")
    if "repairGroups(" not in ctl:
        bad.append("PLACE: a window opened in camera mode that joined a spot's tabs leaves that group as play had it")
    # FIX ROUND 2
    win_h = _read(ctx, "indra/newview/ssnewuiwindow.h")
    if "savedSnapshot()" not in win_h or "restoreSaved(" not in win_h:
        bad.append("PLACE: the window framework offers savedSnapshot() / restoreSaved() (camera mode puts play's saved state back)")
    if ctl.count("restoreSaved(") < 2 or "savedSnapshot()" not in ctl:
        bad.append("PLACE: play's saved entries are put back after a camera open joins a spot and on leaving")
    if "sscampanel::PlayBook" not in ctl or ".toRestore(" not in ctl:
        bad.append("PLACE: on leaving every window play still has gets its frame back from the book taken on entering")
    if "getAppHasFocus()" not in ctl or ".lost()" not in ctl:
        bad.append("INPUT: a move or resize ends when the app loses focus (a lost release), as the framework's drag does")
    if "UI_CURSOR_NO" not in ctl:
        bad.append("INPUT: an item dragged over camera mode's controls shows the no-drop cursor (it drops nowhere there)")
    if '"UINewWindowState"' not in restore:
        bad.append("PLACE: the windows' saved state is put back after camera mode (quit or crash in it: no camera-opened window reopens in play)")
    if "Back to its first place" in hdr:
        bad.append("STRINGS: the where menu's reset row comes from strings.xml, not the header")
    if "SSCameraPanels::over(" not in mode:
        bad.append("INPUT: Alt+wheel over a panel never zooms the camera")
    if "sscampanel::Raises" not in ctl:
        bad.append("INPUT: Esc closes the front-most panel by raise order")
    if "NewUI_Inventory_Icon" not in view:
        bad.append("MENU: the Inventory row draws the set's Inventory glyph (the cube, board 11b)")
    # FINAL REVIEW (fix pass F2)
    def body(name):
        m = re.search(r"\n[^\n]*" + re.escape(name) + r"\([^)]*\)\s*\n\{(.*?)\n\}", ctl, flags=re.S)
        return m.group(1) if m else ""
    # D-I3 / C-M3: after the RmlUi host is abandoned (poisoned), no RmlUi call through the panels
    if "SSNewUI::abandoned()" not in ctl:
        bad.append("ABANDON: the panels ask SSNewUI::abandoned() (the RmlUi host's context is dead after a poison)")
    for fn in ("SSCameraPanels::sync", "SSCameraPanels::handleMouse", "SSCameraPanels::handleHover",
               "SSCameraPanels::handleWheel", "SSCameraPanels::handleKey", "SSCameraPanels::handleChar",
               "SSCameraPanels::handleNavKey", "SSCameraPanels::open", "SSCameraPanels::closeFront",
               "SSCameraPanels::toggle", "SSCameraPanels::runWhere", "SSCameraPanels::typing", "SSCameraPanels::over",
               "void closeKey"):
        if "rmlLive()" not in body(fn):
            bad.append("ABANDON: %s makes no RmlUi call once the host is abandoned (rmlLive())" % fn)
    lv = body("void SSCameraPanels::leave")
    cut = lv.find("if (!rmlLive())")
    if cut < 0 or "restoreSaved(" not in lv[cut:lv.find("return;", cut)] or "cancelDrag();" in lv[:cut] or "blurField();" in lv[:cut]:
        bad.append("ABANDON: abandoned, leaving only puts the saved state back (pure data) and resets camera mode's state")
    # C-I1: quitting in camera mode never stores a camera-opened window as open in play
    op = body("void SSCameraPanels::open")
    if not re.search(r"\n        windows\(\)\.restoreSaved\(savedBefore\);", op):
        bad.append("QUIT: a window opened for camera mode never stays in play's saved state (restoreSaved after every open)")
    if "static void quit()" not in _read(ctx, "indra/newview/sscamerapanelctl.h") or "flushSaved()" not in body("void SSCameraPanels::quit"):
        bad.append("QUIT: quitting in camera mode puts play's saved windows back and writes them at once (SSCameraPanels::quit)")
    camblock = win_h[win_h.find("// ---- camera mode (task 26"):]
    if "void flushSaved();" not in camblock or "void rememberOpen(" not in camblock:
        bad.append("QUIT: the window framework's camera block offers flushSaved() and rememberOpen()")
    app = _read(ctx, "indra/newview/llappviewer.cpp")
    m = re.search(r"if \(SSCameraMode::active\(\)\)\s*\{([^}]*)\}", app[app.find("void LLAppViewer::cleanupSavedSettings()"):])
    if not m or "SSCameraPanels::quit()" not in m.group(1):
        bad.append("QUIT: cleanupSavedSettings' camera branch calls SSCameraPanels::quit()")
    # C-M1: play's hidden tab (open in play, not visible at entry) is never adopted, so never closed at leave
    sy = body("bool SSCameraPanels::sync")
    if not re.search(r"listedKind\(w->kind\)\s*&&\s*!s\.book\.find\(w->key\)", sy):
        bad.append("ADOPT: only a window opened during camera mode joins the band (play's hidden tab is play's)")
    # C-M2: windows opened during camera mode are open after leaving, and saved so
    if not re.search(r"restoreSaved\(s\.saved\);.*rememberOpen\(", lv, flags=re.S):
        bad.append("OTHERS: the windows opened during camera mode are remembered open after play's saved state is back")
    # D-M3: the new interface's menus close when camera mode starts
    st = mode[mode.find("void SSCameraMode::start()"):]
    st = st[:st.find("\n}")]
    if "SSNewUIMenus::instance().close()" not in st or "SSNewUI::abandoned()" not in st:
        bad.append("MENUS: camera mode's start closes the new interface's menus (Menu, pin menus, where menus) unless abandoned")
    # RLVA
    avail = ctl[ctl.find("sscampanel::Avail SSCameraPanels::avail()"):]
    avail = avail[:avail.find("\n}") + 2]
    if 'windows().canOpen("inventory")' not in avail:
        bad.append("RLVA: Inventory must honour @showinv (SSNewUIWindows::canOpen: the floater registry's and the side panel's checks)")
    # AVAIL (task 18): the native Inventory opens here with default settings (it is not routed; camera mode opens
    # it directly), greyed when the new interface is off or its RmlUi host was abandoned.
    if 'windows().nativeOn("inventory")' not in avail or "windows().active()" in avail:
        bad.append("AVAIL: the Menu's Inventory asks windows().nativeOn(\"inventory\") (false when abandoned), not active()")
    if "RLV_BHVR_SHOWINV" not in ctl:
        bad.append("RLVA: an open Inventory closes when @showinv starts while camera mode shows")
    for s in ("CameraModePanelInventory", "CameraModePanelNoPanels", "CameraModePanelBlocked",
              "CameraModePanelNotHere", "CameraModePanelFirstPlace"):
        if 'name="%s"' % s not in strings:
            bad.append("STRINGS: %s is missing" % s)
    if "sscamerapanelctl.cpp" not in cmake or "sscamerapanels.h" not in cmake:
        bad.append("CMAKE: sscamerapanelctl.cpp / sscamerapanels.h are not in the viewer's sources")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: camera panel tests not run")
        result.summary = "not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        for flags, tag in (([], "plain"), (["-ffast-math"], "fast-math")):
            exe = os.path.join(tmp, "test_camera_panels_" + tag)
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview")]
                               + flags + [ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail("%s: %s%s" % (tag, r.stdout, r.stderr))
                return
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "tests pass (plain and fast-math); Menu, band, places and input follow decision 9.3"
