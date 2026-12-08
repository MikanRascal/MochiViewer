"""The new interface's top bar (#703, boards 1 and 13, decision 1, rules 1.4, 7.13, 8.3).

Compiles scripts/check/test_newui_bar_layout.cpp (indra/newview/ssnewuibarlayout.h) with the host C++
compiler, plain and with -ffast-math (the Windows build is /fp:fast), and runs it: three pills in Fit to
content, the command field on the window's centre line whatever the side pills' widths, 360 dp at most;
on a narrow window the field shrinks to 260 dp, then the place name narrows, the status parts fold (all
but the clock and the L$: bandwidth, ping and loss, parcel, gestures, camera and graphics presets,
media, volume, the frame rate last), the pins drop their names, the field becomes its icon, and last
the status area moves under the top bar. The upload list's rows (the classic menu's), the keycap, the Menu's tip
and the place chip's text are tested there too.

Source rules:
  ROUTE    ssnewui.cpp places the field, the place name, the pin names and the status area through
           ssbar::fit (one geometry for the tests and the bar), and the status area takes its place
           from the bar (SSNewUIStatus::sync with a Placement).
  DOC      the bar document is board 1's left pill: the Menu button first (its icon alone, the tip
           from the binding), the place chip with the place mark, Home and the star after it, then
           the pins with icon and name; the command field outside the pill. Snapshot, People and the
           "more" compact button are gone from the bar (decision 1; Snapshot is a bottom pin).
  SIZE     Home and the star are the bar's standard buttons (.tbtn: 22 dp, 14 dp icons) beside the
           20 dp chip, so they read at a glance (the maintainer's round-3 call), as a tight pair: 22 dp
           squares 2 dp apart (the owner's 2026-11-29 call: the bar's 8 dp padding set them far apart).
  PINS     Map and Upload are the top bar's default pins (UINewTopPins), registered as commands
           newui:map and newui:upload with the boards' icons.
  UPLOAD   the upload list is the classic Upload menu through ssbar::uploadRows (every item, its
           label and fee, its order and separators: the newui-upload check); no Preferences / Search /
           Snapshot rows.
  FOLDS    ssnewuistatus.cpp folds the parts in ssbar's order (kFolds), never the clock or the L$; the
           camera presets fold on their own (showCamera).
  CLICKS   every press on the bar and the status area stays there (rule 7.13): the right press, the
           middle press (handleMiddleMouseDown / Up over the new interface), the wheel and the
           tooltip; between the pills the world takes them (the pills alone take pointer events). A
           middle release goes where its press went, wherever it lands (a press the world took turns
           Speak on: its release must reach the world, over the bar or the Stand up pill too).
  FINAL    the final review's input fixes (A-I3, A-M1..M5, A-M7): after the RmlUi host was abandoned the
           new interface is not active and no handler or dispatcher makes an RmlUi call (the poison path
           puts the HUD insets and the classic chrome back and gives the keyboard back); the lit Upload pin
           keeps its weight; the bottom pin bar's floor counts the status row over a bottom top bar; a
           right press outside the open upload list closes it; Esc under a classic modal is the modal's;
           a press on our surfaces that leaves no field typing gives the keyboard back; the upload list
           from a pin bar stands at its pin (ssbar::uploadAt).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-bar"
STAGE = "source"
DESCRIPTION = "top bar: three pills, field on the centre line, give-way order, upload list (tests); doc, pins and presses wired"
GUARDS = ("The command field off the centre line or over a side pill; a narrow window that squeezes the status area "
          "or drops the clock; the upload list off board 13; a press on the bar reaching the world (rule 7.13).")

HEADER = "indra/newview/ssnewuibarlayout.h"
TEST = "scripts/check/test_newui_bar_layout.cpp"
BAR = "indra/newview/ssnewui.cpp"
DOCS = "indra/newview/ssnewuidocs.h"
STATUS = "indra/newview/ssnewuistatus.cpp"
STATUS_H = "indra/newview/ssnewuistatus.h"
STATUS_DOC = "indra/newview/ssnewuistatusdocs.h"
SETTINGS = "indra/newview/app_settings/settings.xml"
KIT = "indra/newview/ssnewuikitstyle.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


MENUS = "indra/newview/ssnewuimenus.cpp"


def _fn(text, start):
    """The braces-balanced body of the function whose signature starts at `start` ("" when absent)."""
    at = text.find(start)
    if at < 0:
        return ""
    open_at = text.find("{", at)
    depth = 0
    for i in range(open_at, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[open_at:i + 1]
    return ""


def final_rules(ctx, c):
    """Final review fix pass F1 (A-I3, A-M1..M5, A-M7)."""
    bad = []
    if "sAbandoned" not in _fn(c, "bool SSNewUI::active() const"):
        bad.append("FINAL: SSNewUI::active() must be false once the RmlUi host was abandoned (A-I3)")
    for sig in ("bool handleHover(", "bool handleToolTip(", "bool press(", "bool handleDoubleClick(", "bool handleMouseUp(",
                "bool handleRightMouseDown(", "bool handleRightMouseUp(", "bool handleMiddleMouseDown(", "bool handleScrollWheel(",
                "bool handleDragAndDrop(", "void onMouseCaptureLost()", "void onFocusLost()", "bool handleKeyHere(",
                "bool handleUnicodeCharHere("):
        body = _fn(c, sig)
        if "SSNewUI::abandoned()" not in body:
            bad.append("FINAL: the input view's %s must make no RmlUi call after the host was abandoned (A-I3)" % sig.strip("( "))
    for sig in ("void SSNewUI::togglePalette()", "void SSNewUI::openPlaceField()", "bool SSNewUI::handleWindowKey(",
                "void SSNewUI::toggleMenu()", "void SSNewUI::openPinPalette(", "void SSNewUI::markOverlay()"):
        body = _fn(c, sig)
        if "sAbandoned" not in body and "abandoned()" not in body:
            bad.append("FINAL: %s must do nothing after the RmlUi host was abandoned (A-I3)" % sig)
    menus = _code(_read(ctx, MENUS))
    for sig in ("bool SSNewUIMenus::handleKey(", "bool SSNewUIMenus::handleText("):
        if "SSNewUI::abandoned()" not in _fn(menus, sig):
            bad.append("FINAL: %s must make no RmlUi call after the host was abandoned (F10, A-I3)" % sig)
    ab = _fn(c, "void SSNewUI::abandon() noexcept")
    for n in ("setHudInsets(0, 0)", "hideClassicChrome(", "setKeyboardFocus(nullptr)"):
        if n not in ab:
            bad.append("FINAL: abandon() must put back what the new interface took (%s; LLView calls only, A-I3)" % n)
    kit = _code(_read(ctx, KIT))
    on = re.search(r"\n\.tbtn\.on \{([^}]*)\}", kit)
    if not on or "font-weight" in on.group(1):
        bad.append("FINAL: a lit top bar pin keeps its weight (.tbtn.on: no font-weight; the pill must not widen, A-M1)")
    tools = re.search(r"SSNewUITools::instance\(\)\.sync\(([^;]*)\)", c)
    if "ssbar::pinFloorDp(" not in c or not tools or "floor" not in tools.group(1):
        bad.append("FINAL: the bottom pin bar's floor comes from ssbar::pinFloorDp (the status row over a bottom top bar, A-M2)")
    elif "statusBelow" not in _fn(c, "bool SSNewUI::sync(")[: _fn(c, "bool SSNewUI::sync(").find("SSNewUITools::instance().sync(")]:
        bad.append("FINAL: the pin floor must know whether the status row stands over the bar (fit.statusBelow, A-M2)")
    right = _fn(c, "bool handleRightMouseDown(")
    if '"navscrim"' not in right or "closeNavigation()" not in right:
        bad.append("FINAL: a right press outside the open upload list (#navscrim) closes it (A-M3)")
    wk = _fn(c, "bool SSNewUI::handleWindowKey(")
    modal = wk.find("LLModalDialog::anyShown()")
    if modal < 0 or modal > wk.find("SSNewUIPerson::instance().handleKey") or modal < wk.find("SSNewUIWindows::instance().cancelDrag()"):
        bad.append("FINAL: Esc under a classic modal is the modal's: only the drag cancels before it (A-M4)")
    if "gFocusMgr.getKeyboardFocus() == this" not in _fn(c, "bool press("):
        bad.append("FINAL: a press on our surfaces that leaves no field typing gives the keyboard back (A-M5)")
    if "ssbar::uploadAt(" not in c:
        bad.append("FINAL: the upload list from a pin bar stands at its pin (ssbar::uploadAt, A-M7)")
    return bad


def source_rules(ctx):
    bad = []
    c = _code(_read(ctx, BAR))
    if '#include "ssnewuibarlayout.h"' not in c or "ssbar::fit(" not in c:
        bad.append("ROUTE: %s must place the bar through ssbar::fit (ssnewuibarlayout.h)" % BAR)
    for call in ("ssbar::keycap(", "ssbar::menuTip(", "ssbar::placeName("):
        if call not in c:
            bad.append("ROUTE: %s must use %s" % (BAR, call))
    if "gFloaterView->setReservedEdges(" not in c or "ssbar::reservedUnits(" not in c or c.count("setReservedEdges(0, 0)") < 2:
        bad.append("STRIP: %s must keep classic windows clear of the bar (gFloaterView->setReservedEdges from "
                   "ssbar::reservedUnits) and give the strip back on both stop paths" % BAR)
    fl = _code(_read(ctx, "indra/llui/llfloater.cpp"))
    if fl.count("mReservedTop") < 3 or "void LLFloaterView::setReservedEdges" not in fl:
        bad.append("STRIP: indra/llui/llfloater.cpp must apply the reserved strip in getSnapRect and adjustToFitScreen")
    if "SSNewUIStatus::Placement" not in c:
        bad.append("ROUTE: %s must give the status area its place (SSNewUIStatus::Placement)" % BAR)
    if "struct Placement" not in _read(ctx, STATUS_H):
        bad.append("ROUTE: %s has no Placement for the status area" % STATUS_H)
    st = _code(_read(ctx, STATUS))
    if "partsHidden" not in st:
        bad.append("ROUTE: %s must fold the parts the bar asks it to" % STATUS)
    folds = re.search(r"kFolds\[ssbar::kParts\] = \{(.*?)\};", st, flags=re.S)
    want = ["st-bw", "st-net", "st-parcel", "st-gestures", "st-camera", "st-presets", "st-media", "st-volume", "st-fps"]
    if not folds or re.findall(r'"(st-[a-z]+)"', folds.group(1)) != want:
        bad.append("FOLDS: %s kFolds must fold %s in that order (never st-time or st-money)" % (STATUS, ", ".join(want)))
    if 'data-if="showCamera"' not in _read(ctx, STATUS_DOC) or 'm.Bind("showCamera"' not in st:
        bad.append("FOLDS: the camera presets fold on their own (#st-camera data-if showCamera, bound)")

    docs = _read(ctx, DOCS)
    m = re.search(r'kBarRml = R"rml\((.*?)\)rml"', docs, flags=re.S)
    rml = m.group(1) if m else ""
    body = rml[rml.find("<body"):]
    order = ['id="hamburger"', 'id="place"', 'id="location"', 'data-event-click="home()"', 'id="star"', 'id="pins"']
    at = [body.find(n) for n in order]
    for n, a in zip(order, at):
        if a < 0:
            bad.append("DOC: the bar document lacks %s" % n)
    if all(a >= 0 for a in at) and at != sorted(at):
        bad.append("DOC: the left pill must run Menu, the place chip (name, Home, star), then the pins")
    left = body[body.find('id="left"'):body.find('id="command"')] if 'id="left"' in body else ""
    if not left or 'id="hamburger"' not in left or 'id="pins"' not in left:
        bad.append("DOC: #left must hold the Menu button, the place chip and the pins")
    place = body[body.find('id="place"'):body.find('id="pins"')]
    if "NewUI_Place_Icon" not in rml:
        bad.append("DOC: the bar document does not draw NewUI_Place_Icon (the place chip's mark)")
    for n in ("nav-place", "nav-home", "nav-favourite"):
        if n not in place:
            bad.append("DOC: the place group lacks %s (the chip, then Home and the star)" % n)
    # Home and the star read at a glance (the maintainer's round-3 call): the bar's own icon buttons beside the
    # chip, as the Menu button is (.tbtn: a 22 dp control, a 14 dp icon), not chip-sized icons inside it.
    for bid in ("home", "star"):
        tag = re.search(r'<div id="%s" class="([^"]*)"' % bid, body)
        if not tag or "tbtn" not in tag.group(1).split():
            bad.append("SIZE: #%s must be a bar button (class tbtn: 22 dp, 14 dp icon)" % bid)
    kit = _read(ctx, "indra/newview/ssnewuikitstyle.cpp")
    pair = re.search(r'\.placegroup \.pi \{([^}]*)\}', kit)
    if not pair or "width: 22dp" not in pair.group(1) or "padding: 0" not in pair.group(1):
        bad.append("SIZE: Home and the star are 22 dp squares (.placegroup .pi: width 22dp, padding 0), a pair, not 30 dp padded buttons")
    if not re.search(r'\.placegroup \.pi \+ \.pi \{[^}]*margin-left: 2dp', kit):
        bad.append("SIZE: Home and the star sit 2 dp apart (.placegroup .pi + .pi)")
    chip = re.search(r'<div class="placechip">(.*?)</div>\s*<div id="home"', place, flags=re.S)
    if not chip or 'id="location"' not in chip.group(1):
        bad.append("SIZE: the 20 dp chip holds the place's mark and name only; Home and the star follow it")
    if 'data-attr-title="menuTip"' not in body:
        bad.append("DOC: the Menu button's tip comes from its binding (menuTip: \"Menu (F10)\")")
    if re.search(r'id="hamburger"[^>]*>\s*<div[^>]*>\s*</div>\s*<span', body):
        bad.append("DOC: the Menu button is its icon alone (decision 1)")
    for stale in ("quickAction(", "nav-camera", "nav-people", "actionsCompact", "nav-more", "frequent"):
        if stale in rml:
            bad.append("DOC: the bar document still has %s (decision 1: Snapshot and People leave the bar)" % stale)
    if "p.icon" not in body or "p.label" not in body:
        bad.append("DOC: a pin shows its icon and its name (decision 1, rule 10.6)")

    settings = _read(ctx, SETTINGS)
    m = re.search(r"<key>UINewTopPins</key>\s*<map>.*?<key>Value</key>\s*<string>(.*?)</string>", settings, flags=re.S)
    if not m or m.group(1).split("\n") != ["newui:map", "newui:upload"]:
        bad.append("PINS: UINewTopPins must default to Map then Upload (newui:map, newui:upload)")
    for cid, icon in (("kMapId", "NewUI_Map_Icon"), ("kUploadId", "NewUI_Upload_Icon")):
        if cid not in c or icon not in c:
            bad.append("PINS: %s must register %s with %s" % (BAR, cid, icon))

    if "ssbar::uploadRows(" not in c:
        bad.append("UPLOAD: %s must build the upload list from the classic Upload menu through ssbar::uploadRows "
                   "(every classic item: the newui-upload check)" % BAR)
    for stale in ('"Preferences..."', '"Search..."', '"Snapshot..."', 'query("upload"'):
        if stale in c:
            bad.append("UPLOAD: the upload list still has %s (board 13)" % stale)

    for needle in ("bool handleMiddleMouseDown(", "bool handleMiddleMouseUp(", "middleOnRml"):
        if needle not in c:
            bad.append("CLICKS: %s lacks %s (a middle press on the bar toggles voice in the world)" % (BAR, needle))
    up = c[c.find("bool handleMiddleMouseUp("):]
    up = up[:up.find("\n    }")]
    if "overStand" in up or "toRml" in up:
        bad.append("CLICKS: a middle release goes where its press went (a world press's release ends Speak)")
    right = c[c.find("bool handleRightMouseDown("):]
    if "overBar(" not in right[:800]:
        bad.append("CLICKS: a right press on the bar or the status area must not open the world's menu")
    tip = c[c.find("bool handleToolTip("):]
    tip = tip[:tip.find("\n    }")]
    if not re.search(r"return true;\s*$", tip.strip()):
        bad.append("CLICKS: handleToolTip must answer over every surface (no world tip through the bar)")
    kit = _code(_read(ctx, KIT))
    mm = re.search(r"\n\.toppill \{([^}]*)\}", kit)
    if not mm:
        bad.append("CLICKS: the kit has no .toppill (the top bar's pills)")
    else:
        for n in ("pointer-events: auto", "height: $barH", "border-radius: $radiusPill", "background-color: $raised",
                  "border: 1dp $border"):
            if n not in mm.group(1):
                bad.append("KIT: .toppill lacks '%s' (board 1's pill)" % n)
    wrap = re.search(r"#barwrap \{[^}]*\}", rml)
    if not wrap or "pointer-events: none" not in wrap.group(0):
        bad.append("CLICKS: #barwrap must let the world have the gaps between the pills (pointer-events: none)")
    sd = _read(ctx, STATUS_DOC)
    if 'class="stats floatbar toppill"' not in sd:
        bad.append("DOC: the status area is the top bar's right pill (.toppill)")
    bad += final_rules(ctx, c)
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the layout tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for flags in ([], ["-ffast-math"]):
                exe = os.path.join(tmp, "test_newui_bar_layout")
                comp = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags +
                                      ["-I" + ctx.path("indra/newview"), ctx.path(TEST), "-o", exe],
                                      capture_output=True, text=True)
                if comp.returncode:
                    result.fail("compile failed %s:\n%s%s" % (" ".join(flags), comp.stdout, comp.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s%s%s" % (" ".join(flags) + ": " if flags else "", r.stdout, r.stderr))
                    return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("layout tests pass (plain and fast-math); " if tested else "") + \
            "doc, pins, upload list and presses wired"
