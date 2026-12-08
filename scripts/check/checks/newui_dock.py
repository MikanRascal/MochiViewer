"""Docking a native panel by drag (#703, task 17a; decision 3, board 6, rules 2.3, 2.4, 8.7).

Compiles scripts/check/test_newui_dock.cpp with the host C++ compiler (plain and -ffast-math: the
Windows build is /fp:fast) and runs it: the spot under the pointer (three edges, four corners, narrow
zones, nothing at the top edge), the docked rect at the panel's own size (at most half the window,
under the top bar, clear of the pin bars, their tabs, the Stand up pill and the top bar at the bottom
edge), which sides lie on the screen edge, room to dock, the hint's words and place, the menu's spots,
the drag threshold and the saved spot (garbage floats).

Source rules:
  WIRING   ssnewuiwindow.cpp docks through ssnewuiwindowdock.h (dropZone, roomToDock, dockedRect,
           hintRect, pastDrag, flush), the "where it lives" menu offers docking (canDock) with its
           room, and the saved entry carries the spot.
  PRESSES  while a panel is dragged a right press cancels it (no menu), the middle press, the wheel
           and the tooltip stay with the drag, Esc and the capture lost cancel it.
  CLEAR    ssnewui.cpp gives the windows what docked panels keep clear of (the tools' keepClear, the
           top bar at the bottom edge) and keeps the card column clear of panels docked on the right.
  DWELL    (round 5) a dock zone lights, and a release docks, only after the pointer rests in it
           kDockDwellSec (sswin::DockDwell); a fast drag into an edge goes off screen instead.
  DOC      the overlay (kDockRml): the snap preview, the outline where the panel was, the hint.
  KIT      the overlay's and a docked panel's styles; the preview fill is a kit token.
  RESIZE   (task 17b) a docked panel's press on a free edge / its corner / the collapse grip resizes it
           (sswin::edgeAt, dockResize: half window, stretch, 320 dp), a click on the grip collapses it,
           a cancel restores size, stretch and collapse; resizing a floating panel waiting for a spot
           clears the spot; folding a docked header sets layoutDirty; an undocked folded panel keeps its
           header under the pointer (clampGrab: its header kept on screen, round 5).
  COLLAPSE the edge tab (#wtab, edgeTab / edgeTabHit), a click on it restores, the menu row, saved
           flags, collapsed panels give the room back (dock dps, others) and set layoutDirty.
  TABS     (task 17c) panels docked at one spot are tabs in the shared header (#wdtabs, refreshed in
           sync with escaped titles, no keyboard focus): a press on a tab shows it (and may drag it out),
           a drop on a spot that holds panels joins them (joinGroup: order, size, stretch), closing or
           dragging out the shown tab shows the next (handOff), hidden tabs are display:none (wtabhid) and
           give the keyboard back (dropFocus), collapse / fold / resize act on the spot's tabs, the hint
           names the tab case, the order and the shown tab are saved; the kept panel's own room is tested
           (relayout); a docked panel out by pointing that is undocked meanwhile is let go (tools).
  BACK     (final review C-I2) a panel pointed out from its edge tab or from behind another tab that slides
           back to its spot hidden there (folded to its tab, or behind the shown tab) gives the keyboard
           back and is no longer the active window (place's un-borrow: dropFocus, setActive(s, nullptr)).
  CLASSES  the state classes the framework sets on a window's body (apply) and the overlay's
           data-class-* names are the window's / overlay's own: no kit rule styles them elsewhere
           (a body.window with "fr" once took the friend colour from the kit's .fr).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-dock"
STAGE = "source"
DESCRIPTION = "panel docking: drop zones, own-size docked rects, room, hint and saved spot tested; drag, presses, overlay and kit wired"
GUARDS = "A panel docked over the bars or the top bar, a drag that leaks a press to the world, a lost or garbage saved spot."

HEADER = "indra/newview/ssnewuiwindowdock.h"
TEST = "scripts/check/test_newui_dock.cpp"
FRAMEWORK = "indra/newview/ssnewuiwindow.cpp"
NEWUI = "indra/newview/ssnewui.cpp"
TOOLS = "indra/newview/ssnewuitools.cpp"
DOCS = "indra/newview/ssnewuiwindowdocs.h"
KIT = "indra/newview/ssnewuikitstyle.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def _body(text, signature):
    at = text.find(signature)
    if at < 0:
        return ""
    open_ = text.find("{", at)
    depth, end = 1, open_ + 1
    while depth and end < len(text):
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[at:end]


def back_rules(fw):
    """Final review C-I2: a pointed-out panel that slides back hidden is not active."""
    bad = []
    place = _body(fw, "void SSNewUIWindows::place(")
    back = place[place.find("if (keep || r == w->mDockRect)"):place.find("w->mBorrowed = true")]
    if not back or "dropFocus(s, w)" not in back or "setActive(s, nullptr)" not in back or \
            ("tabHidden(w)" not in back or "showsTab(w)" not in back):
        bad.append("BACK: a panel back at its spot hidden (tabHidden / showsTab) gives the keyboard back and stops being active "
                   "(place's un-borrow: dropFocus, setActive(s, nullptr))")
    return bad


def source_rules(ctx):
    bad = back_rules(_code(_read(ctx, FRAMEWORK)))
    fw = _code(_read(ctx, FRAMEWORK))
    for need in ("sswin::dropZone(", "sswin::roomToDock(", "sswin::dockedRect(", "sswin::hintRect(", "sswin::pastDrag(",
                 "sswin::flush(", "c.canDock    = true", "c.roomLeft", "int(w->mSpot)", "sswin::validSpot(saved->spot)"):
        if need not in fw:
            bad.append("WIRING: %s lacks %s" % (FRAMEWORK, need))
    move = _body(fw, "void SSNewUIWindows::mouseMove(")
    if "pastDrag(" not in move or "previewDrop(" not in move:
        bad.append("WIRING: mouseMove must wait for the 3 dp threshold and preview the spot")
    up = _body(fw, "void SSNewUIWindows::mouseUp(")
    if "s->dropRoom" not in up or "dockAt(" not in up or "hideDock(" not in up:
        bad.append("WIRING: mouseUp must dock on a lit spot and hide the overlay")
    # a docked panel out by pointing shows at another rect (place(w, r, false)) while it stays docked:
    # the column and the other docks go by its spot's own rect, not where it shows
    for sig in ("float SSNewUIWindows::rightDockDp(", "std::vector<sswin::Docked> dockedOthers("):
        body = _body(fw, sig)
        if not body or "mRect" in body or "mDockRect" not in body:
            bad.append("WIRING: %s must use the spot's own rect (mDockRect), not where the panel shows" % sig.split("(")[0])
    if "Show(Rml::ModalFlag::None, Rml::FocusFlag::None)" not in _body(fw, "void showDock("):
        bad.append("WIRING: the overlay must show without taking the keyboard")

    ui = _code(_read(ctx, NEWUI))
    right = _body(ui, "bool handleRightMouseDown(")
    if "rightCancels()" not in right or "windows().cancelDrag()" not in _body(ui, "bool rightCancels("):
        bad.append("PRESSES: a right press while a panel is dragged must cancel it (handleRightMouseDown)")
    elif right.find("rightCancels()") > right.find("overStand("):
        bad.append("PRESSES: the drag's right press must be handled before the bars' and windows' menus")
    if "windows().dragging() ||" not in _body(ui, "bool handleMiddleMouseDown("):
        bad.append("PRESSES: a middle press while a panel is dragged stays with the drag")
    if "windows().dragging()" not in _body(ui, "bool handleScrollWheel("):
        bad.append("PRESSES: the wheel while a panel is dragged stays with the drag")
    if "windows().dragging()" not in _body(ui, "bool handleToolTip("):
        bad.append("PRESSES: no tooltip while a panel is dragged")
    if "windows().cancelDrag()" not in _body(ui, "void onMouseCaptureLost("):
        bad.append("PRESSES: the capture lost cancels a panel drag")
    if "SSNewUIWindows::instance().cancelDrag()" not in _body(ui, "bool SSNewUI::handleWindowKey("):
        bad.append("PRESSES: Esc cancels a panel drag")

    if "setKeepClear(" not in ui or "keepClear()" not in ui:
        bad.append("CLEAR: %s must give the windows what docked panels keep clear of" % NEWUI)
    # The column stays at the right edge under the bar, over right docks (owner, 2026-11-29: dialogs
    # always open directly under the top-right bar; replaces task 17a's "beside the right docks").
    col = re.search(r"sscol::columnInset\(([^;]*)\);", ui)
    if not col or "rightDockDp()" in col.group(1):
        bad.append("CLEAR: the card column stays at the right edge under the bar, never pushed in by right docks (owner, 2026-11-29)")
    if "leftDockDp()" not in ui:
        bad.append("CLEAR: the notes must keep clear of panels docked on the left")
    notices = _code(_read(ctx, "indra/newview/ssnewuinotices.cpp"))
    nsync = _body(notices, "bool SSNewUINotices::sync(")
    if "sscol::noteSpan(windowW, rightDp, leftDp)" not in nsync or "pointerOverColumn(s)" not in nsync[nsync.find("rightDp - s->rightDp") - 200:]:
        bad.append("CLEAR: the notes clear of left docks, and the column holds its place while the pointer is on it (rule 9.8)")
    stand = right[:right.find("SSNewUITools::instance().pressing()")]
    if "rightCancels()" not in stand:
        bad.append("PRESSES: a right press over the Stand up pill mid-drag cancels the drag too")
    wsync = _body(fw, "bool SSNewUIWindows::sync(")
    if "cancelDrag()" not in wsync:
        bad.append("WIRING: a screen size change mid-drag cancels the drag (sync)")
    if "dockDoc->Hide()" not in wsync:
        bad.append("WIRING: the overlay is hidden in sync while no drag runs (camera mode shows every document again)")
    if "SetClass(\"dragging\", true)" not in _body(fw, "void SSNewUIWindows::reload("):
        bad.append("WIRING: a theme reload mid-drag keeps the dragged panel lit and in front")
    if "mWant" not in _body(fw, "void relayout(") or "mWant" not in _body(fw, "void remember("):
        bad.append("WIRING: a panel that cannot dock (no room at login, no longer fits) floats and keeps its wanted spot")
    if "std::vector<sswin::Clear> SSNewUITools::keepClear()" not in _code(_read(ctx, TOOLS)):
        bad.append("CLEAR: %s lacks keepClear" % TOOLS)

    docs = _read(ctx, DOCS)
    m = re.search(r'kDockRml = R"rml\((.*?)\)rml"', docs, flags=re.S)
    dock = m.group(1) if m else ""
    for need in ('id="dsnap"', 'id="dghost"', 'id="dhint"', 'data-model="dock"', "{{hintText}}", "pointer-events: none"):
        if need not in dock:
            bad.append("DOC: kDockRml lacks %s" % need)

    kit = _read(ctx, KIT)
    for need in (".dsnap {", ".dghost", ".dhint {", ".dhint.noroom", "body.window.edge-l {", "body.window.edge-r {",
                 "body.window.edge-b {", "body.window.dragging {", "$dockFill", '"dockFill"'):
        if need not in kit:
            bad.append("KIT: %s lacks %s" % (KIT, need))
    if kit.count('{ "dockFill"') != 2:
        bad.append("KIT: dockFill must be in both themes")
    bad += class_rules(ctx, fw, dock, kit)
    bad += resize_rules(ctx, fw, kit)
    bad += fix1_rules(ctx, fw, kit)
    bad += tabs_rules(ctx, fw, kit)
    return bad


def tabs_rules(ctx, fw, kit):
    """Task 17c: two panels at one spot as tabs; saved placement; 17b's carried fixes."""
    bad = []
    for need in ("sswin::tabsAt(", "sswin::frontAt(", "sswin::nextFront(", "sswin::joinOrder(", "sswin::joinSize(", "sswin::tabHintText("):
        if need not in fw:
            bad.append("TABS: %s lacks %s" % (FRAMEWORK, need))
    close = _body(fw, "void SSNewUIWindows::close(")
    if "handOff(" not in close or close.find("handOff(") > close.find("remember(w, false)"):
        bad.append("TABS: closing the shown tab shows the next (handOff before it is saved closed)")
    move = _body(fw, "void SSNewUIWindows::mouseMove(")
    if "handOff(" not in move:
        bad.append("TABS: dragging a tab out undocks just that panel; the next tab shows (handOff)")
    if "groupAt(" not in move:
        bad.append("TABS: resizing a docked panel resizes the spot's tabs (groupAt in mouseMove)")
    if "joinGroup(" not in _body(fw, "void dockAt("):
        bad.append("TABS: docking at a spot that holds panels joins them (joinGroup)")
    down = _body(fw, "bool SSNewUIWindows::mouseDown(")
    if "tabAt(" not in down or down.find("tabAt(") > down.find("doubleClick && head"):
        bad.append("TABS: a press on a tab in the shared header shows that panel (tabAt, before the header's fold)")
    if "showTab(" not in down:
        bad.append("TABS: a press on a tab shows it (showTab)")
    show = _body(fw, "void showTab(State* s, SSNewUIWindow* w)\n{")
    if "dropFocus(" not in show:
        bad.append("FOCUS: a tab that becomes hidden gives its field's keyboard back (dropFocus in showTab)")
    if "foldPanel(" not in down:
        bad.append("TABS: folding a docked header folds the spot's tabs (foldPanel)")
    for sig in ("bool SSNewUIWindows::collapse(", "void foldPanel("):
        if "groupAt(" not in _body(fw, sig):
            bad.append("TABS: %s acts on the spot's tabs (groupAt)" % sig.split("::")[-1].split("(")[0])
    apply = _body(fw, "void apply(SSNewUIWindow* w)")
    if 'SetClass("wtabhid"' not in apply or 'SetClass("wtabbed"' not in apply:
        bad.append("TABS: apply() hides the tabs behind the shown one (wtabhid) and marks the shared header (wtabbed)")
    sync = _body(fw, "bool SSNewUIWindows::sync(")
    if "refreshTabs(" not in sync:
        bad.append("TABS: the shared header's tabs follow the titles (refreshTabs in sync)")
    if "SSNewUIKit::escapeText(" not in _body(fw, "void refreshTabs("):
        bad.append("TABS: the tab titles are escaped (SSNewUIKit::escapeText)")
    # round 5: docking needs intent (sswin::DockDwell): the zone lights after a rest, a held pointer lights it
    # on a later frame (sync), and the release counts the rest to its own moment before it docks
    if "s->dwell.update(sswin::dropZone(" not in _body(fw, "void previewDrop("):
        bad.append("DWELL: previewDrop lights a zone only through sswin::DockDwell (a tossed window does not dock)")
    if "previewDrop(s, s->dragWin, s->dropX, s->dropY)" not in _body(fw, "bool SSNewUIWindows::sync("):
        bad.append("DWELL: sync lights the zone under a pointer held still once its rest has run")
    up = _body(fw, "void SSNewUIWindows::mouseUp(")
    if "previewDrop(" not in up or up.find("previewDrop(") > up.find("const sswin::Spot drop = s->drop;"):
        bad.append("DWELL: mouseUp counts the rest to the release before it docks")
    if "s->dwell.reset();" not in _body(fw, "void hideDock("):
        bad.append("DWELL: hiding the overlay resets the rest")
    if "tabHintText(" not in _body(fw, "void previewDrop("):
        bad.append("TABS: the hint names the tab case (previewDrop)")
    rem = _body(fw, "void remember(")
    if "mTabOrder" not in rem or "isFront(" not in rem:
        bad.append("SAVED: the tab order and the shown tab are saved (remember)")
    opened = fw[fw.find("savedFor(s, w->key)"):]
    opened = opened[:opened.find("clampWindow(")]
    if "saved->order" not in opened or "saved->front" not in opened:
        bad.append("SAVED: the tab order and the shown tab are read back when a panel opens")
    others = _body(fw, "std::vector<sswin::Clear> clearFor(")
    if "o->mSpot != w->mSpot" not in others:
        bad.append("TABS: a panel keeps clear of other spots' edge tabs, not of its own spot's (clearFor)")
    relay = _body(fw, "void relayout(")
    if "w->mSpot == s->keepSpot" not in relay:
        bad.append("KEEP: the kept spot's panels still get their own no-room test (relayout), after the others gave way")
    if "tabHidden(" not in _body(fw, "void SSNewUIWindows::toggle("):
        bad.append("TABS: toggling a kind whose panel is a hidden tab shows it, not closes it")
    tools = _code(_read(ctx, TOOLS))
    sp = _body(tools, "void syncPointing(")
    if "p.spot" not in sp or "mSpot != p.spot" not in sp:
        bad.append("POINTING: a docked panel out by pointing that is undocked or moved meanwhile is let go (no slide back to its old spot)")
    if "hiddenTab(" not in tools:
        bad.append("POINTING: pointing at the pin of a panel behind a tab shows it beside the pin and returns it")
    for need in ('id=\\"wdtabs\\"', ".wdtabs {", ".wdtab {", ".wdtab.on {", "body.window.wtabbed .whead {", "body.window.wtabhid { display: none; }",
                 "body.window.wtabbed .wtitle { display: none; }"):
        if need not in kit:
            bad.append("KIT: %s lacks %s" % (KIT, need))
    bad += tabs_fix1_rules(ctx, fw, tools)
    m = re.search(r"\.wdtab \{([^}]*)\}", kit)
    if m and "tab-index" in m.group(1):
        bad.append("KIT: the header's tabs take no keyboard focus (no tab-index)")
    return bad


def fix1_rules(ctx, fw, kit):
    """Task 17b fix round 1."""
    bad = []
    col = _body(fw, "bool SSNewUIWindows::collapse(")
    drop = _body(fw, "void dropFocus(")
    if "GetFocusElement()" not in drop or not ("ssnewui::leaveField(" in drop or "->Blur()" in drop) or "gFocusMgr.setKeyboardFocus(nullptr)" not in drop:
        bad.append("FOCUS: dropFocus blurs a field of the panel's own that has the keyboard and gives the keyboard back")
    if "dropFocus(" not in col:
        bad.append("FOCUS: collapsing a panel gives its field's keyboard back (dropFocus)")
    opened = fw[fw.find("savedFor(s, w->key)"):]
    if "s->restoreKey == w->key" not in opened[:opened.find("clampWindow(")]:
        bad.append("REOPEN: a panel opens collapsed only when restored at login (restoreKey); any other open shows it")
    others = _body(fw, "std::vector<sswin::Docked> dockedOthers(")
    if "mOpenRect" not in others:
        bad.append("RESTORE: a collapsed panel's open rect stays reserved against other docks (dockedOthers: mOpenRect)")
    relay = _body(fw, "void relayout(")
    if "s->keepSpot" not in relay:
        bad.append("RESTORE: the panel just restored or unfolded keeps its spot; another dock over it floats (relayout: s->keep)")
    for sig, what in (("bool SSNewUIWindows::collapse(", "collapse"), ("void foldPanel(", "foldPanel (unfold)")):
        if "s->keepSpot" not in _body(fw, sig):
            bad.append("RESTORE: %s marks the restored panel as the one that keeps its spot" % what)
    if "takeDoubleClick" not in fw or "s->swallowAt" not in col + _body(fw, "void SSNewUIWindows::mouseUp("):
        bad.append("DOUBLE: the double click after a tab restore or a grip collapse is swallowed (takeDoubleClick)")
    ui = _code(_read(ctx, NEWUI))
    dbl = _body(ui, "bool handleDoubleClick(")
    if "windows().takeDoubleClick()" not in dbl or dbl.find("takeDoubleClick") > dbl.find("toRml("):
        bad.append("DOUBLE: handleDoubleClick takes a swallowed double click before it can reach the world")
    up = _body(fw, "void SSNewUIWindows::mouseUp(")
    if not re.search(r"else if \(d == Drag::Resize && w->mRect != s->r0\)", up):
        bad.append("WANT: only a floating resize that moved clears the wanted spot")
    if 'event.has("on") ? event["on"].asBoolean() : true' not in fw:
        bad.append("API: the collapse op collapses when 'on' is not given")
    if "body.window.docked.wc-tl" in kit or "body.window.docked.wc-tr" in kit:
        bad.append("GRIP: no grip at a top corner (the header's)")
    if ".whead .wbtn { position: relative; z-index: 22; }" not in kit:
        bad.append("GRIP: the header's buttons stay above any grip or band")
    if ".wgrip .a { right: 1.5dp; bottom: 4.75dp; width: 10dp; }" not in kit or ".wgrip .b { right: 2.25dp; bottom: 3dp; width: 5dp; }" not in kit:
        bad.append("GRIP: the grip's strokes on one diagonal, as the board's .rgrip")
    tools = _code(_read(ctx, TOOLS))
    if "fromTab" not in tools or "SSNewUIWindows::instance().collapsed(" not in tools:
        bad.append("POINTING: pointing at an open collapsed panel's pin shows it beside the pin and returns it to its tab")
    return bad


def tabs_fix1_rules(ctx, fw, tools):
    """Task 17c fix round 1."""
    bad = []
    sp = _body(tools, "void syncPointing(")
    if not re.search(r"instance\(\)\.open\(p\.native, std::string\(\), false, true\)", sp):
        bad.append("PEEK: a panel opened by pointing at its pin joins its spot's tabs without changing them (open(..., peek))")
    join = _body(fw, "void joinGroup(State* s, SSNewUIWindow* w, Join how)\n{")
    if "Join::Peek" not in join:
        bad.append("PEEK: joinGroup leaves the spot's shown tab, collapse, fold and size alone for a peek (Join::Peek)")
    if "tabHidden(" not in _body(fw, "void SSNewUIWindows::activate("):
        bad.append("PEEK: activate() never makes a panel behind another tab the active one")
    if "hasFocus(" not in join or "s->activeWin == w" not in join:
        bad.append("RETURN: a panel docking back while active or typing shows as its spot's tab (joinGroup: hasFocus / activeWin)")
    down = _body(fw, "bool SSNewUIWindows::mouseDown(")
    if "s->shown0" not in down or "t->mBorrowed" not in down:
        bad.append("TABS: a tab press remembers the tab shown before it (shown0) and ignores a tab out beside its pin")
    if "s->shown0" not in _body(fw, "void SSNewUIWindows::mouseMove("):
        bad.append("TABS: a tab dragged out hands the spot back to the tab shown before the press (shown0)")
    apply = _body(fw, "void apply(SSNewUIWindow* w)")
    if "!w->mBorrowed" not in apply[:apply.find('SetClass("min"') + 80]:
        bad.append("FOLD: a panel out beside its pin shows unfolded (apply: folded height only at its spot)")
    for sig in ("bool isFront(", "bool tabHidden("):
        body = _body(fw, sig)
        if "tabsNow(" not in body or "tabMembers(" in body:
            bad.append("MEMO: %s reads the per-frame tab memo (tabsNow), never rebuilds and sorts" % sig.split("(")[0])
    if not re.search(r"size\s*=\s*\{ 0\.f, 0\.f, w->mFloat\.w, w->mFloat\.h \}", sp):
        bad.append("PEEK: a peek comes out at its spot's open size (mFloat), not its tab's or folded header's rect")
    if "mPeek" not in _body(fw, "std::vector<SSNewUIWindow*> stripAt(") or "stripAt(" not in _body(fw, "void refreshTabs(") \
            or "stripAt(" not in _body(fw, "void apply(SSNewUIWindow* w)"):
        bad.append("PEEK: a peek out beside its pin is left out of the shared header's tabs until kept (stripAt)")
    if "mBorrowed" not in _body(fw, "void handOff(State* s, SSNewUIWindow* w)\n{"):
        bad.append("PEEK: closing the shown tab never hands the spot to a panel out beside its pin (handOff)")
    if "mPeek = false" not in _body(fw, "void showTab(State* s, SSNewUIWindow* w)\n{"):
        bad.append("PEEK: a peek shown as its spot's tab (kept) is one of its tabs again (showTab)")
    refresh = _body(fw, "void refreshTabs(")
    if "sswin::tabLabels(" not in refresh or 'title=\\"' not in refresh:
        bad.append("TITLE: the header's tabs carry their label as a tooltip and number two instances of one kind (tabLabels)")
    return bad


def resize_rules(ctx, fw, kit):
    """Task 17b: resize from the free edges, stretch, collapse to the edge tab; 17a's carried fixes."""
    bad = []
    down = _body(fw, "bool SSNewUIWindows::mouseDown(")
    for need in ("sswin::edgeAt(", "sswin::onFoldGrip(", "sswin::freeEdges(", "showsTab(w)", "collapse(w, false)"):
        if need not in down:
            bad.append("RESIZE: mouseDown lacks %s (a press on a free edge, the grip or the edge tab)" % need)
    fold = _body(fw, "void foldPanel(")
    if "foldPanel(" not in down[down.find("doubleClick && head"):down.find("unsigned edges")] or "s->layoutDirty = true" not in fold:
        bad.append("RESIZE: folding a docked panel's header sets layoutDirty (a waiting panel takes the room)")
    move = _body(fw, "void SSNewUIWindows::mouseMove(")
    if "sswin::dockResize(" not in move or "stretchedAcross(" not in move or "roomFor(" not in move:
        bad.append("RESIZE: mouseMove resizes a docked panel through sswin::dockResize, the 320 dp rule and its room")
    if "w->mMinimised ? w->mFloat.h" not in move:
        bad.append("RESIZE: undocking a folded panel keeps its own height (its header stays under the pointer)")
    up = _body(fw, "void SSNewUIWindows::mouseUp(")
    if "s->foldPress" not in up or "collapse(w, true)" not in up:
        bad.append("RESIZE: a click on the collapse grip folds the panel (mouseUp)")
    if not re.search(r"else if \(d == Drag::Resize[^)]*\)\s*w->mWant = sswin::Spot::None;", up):
        bad.append("RESIZE: resizing a floating panel that waits for a spot makes its float size the person's choice")
    cancel = _body(fw, "bool SSNewUIWindows::cancelDrag(")
    if "s->stretch0" not in cancel or "s->collapsed0" not in cancel or "s->float0;" not in cancel:
        bad.append("RESIZE: cancelDrag puts back the size, stretch and collapse of the press")
    col = _body(fw, "bool SSNewUIWindows::collapse(")
    if "s->layoutDirty = true" not in col or "sswin::canCollapse(" not in col or "remember(m, true)" not in col:
        bad.append("COLLAPSE: collapse() only at a side edge or a corner, saved, and sets layoutDirty")
    clamp = _body(fw, "void clampWindow(")
    for need in ("sswin::edgeTab(", "sswin::edgeTabHit(", "sswin::clampGrab(", "w->mStretch", "clearFor("):
        if need not in clamp:
            bad.append("COLLAPSE: clampWindow lacks %s" % need)
    if "\"wtab\"" not in _body(fw, "bool loadDocument(") and 'SetId("wtab")' not in _body(fw, "bool loadDocument("):
        bad.append("COLLAPSE: each window document gets its edge tab (#wtab)")
    if "sswhere::Choice::Collapse" not in _body(fw, "void runWhere(") or "c.canCollapse" not in _body(fw, "void toggleWhere("):
        bad.append("COLLAPSE: the where-it-lives menu offers Collapse to the edge on a side or corner dock")
    if "kSavedCollapsed" not in _body(fw, "void remember(") or "kSavedCollapsed" not in fw[fw.find("savedFor(s, w->key)"):]:
        bad.append("SAVED: the collapse and the stretch are saved and read back")
    for sig in ("float SSNewUIWindows::rightDockDp(", "float SSNewUIWindows::leftDockDp(", "std::vector<sswin::Docked> dockedOthers("):
        if "mCollapsed" not in _body(fw, sig):
            bad.append("COLLAPSE: %s leaves out collapsed panels (the world gets the room back)" % sig.split("(")[0])
    ui = _code(_read(ctx, NEWUI))
    if not re.search(r"sscol::columnInset\([^;]*leftIn\)", ui):
        bad.append("CLEAR: the card column's inset is capped by the left docks (columnInset(..., leftDockDp))")
    for need in (".wedge {", "body.window.wf-l .we-l", "body.window.wf-t .we-t", ".wfold {", ".wfoldpill { width: 3dp; height: 24dp;",
                 "body.window.docked.wcollapsed {", "body.window.docked.wcollapsed .wtab", "body.window.docked.wc-bl .wgrip",
                 'id=\\"wfold\\"', 'id=\\"wedge-t\\"', "ns-resize"):
        if need not in kit:
            bad.append("KIT: %s lacks %s" % (KIT, need))
    host = _read(ctx, "indra/newview/ssrmluihost.cpp")
    if '"ns-resize"' not in host or '"nesw-resize"' not in host:
        bad.append("KIT: the RmlUi host maps the ns-resize and nesw-resize cursors")
    return bad


HOSTS = ("body", ".window", ".dsnap", ".dghost", ".dhint")


def class_rules(ctx, fw, dock, kit):
    """No state class of a window body or of the overlay is a class the kit styles on its own."""
    bad = []
    apply = _body(fw, "void apply(SSNewUIWindow* w)")
    names = set(re.findall(r'doc->SetClass\("([\w-]+)"', apply)) | set(re.findall(r"data-class-([\w-]+)=", dock))
    if not names:
        bad.append("CLASSES: no state classes found in apply() / kDockRml")
    m = re.search(r'kKit = R"rcss\((.*?)\)rcss"', kit, flags=re.S)
    sheet = re.sub(r"/\*.*?\*/", "", m.group(1) if m else kit, flags=re.S)
    for selectors, _ in re.findall(r"([^{}]+)\{([^}]*)\}", sheet):
        for sel in selectors.split(","):
            last = re.split(r"[\s>+~]+", sel.strip())[-1] if sel.strip() else ""
            for name in names:
                if re.search(r"\.%s(?![\w-])" % re.escape(name), last) and not any(h in last for h in HOSTS):
                    bad.append("CLASSES: the kit styles .%s on its own ('%s'); the framework sets it on a window or the overlay"
                               % (name, " ".join(sel.split())))
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the docking tests not run")
    else:
        for extra in ([], ["-ffast-math"]):  # the Windows build is /fp:fast
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_dock")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview")]
                                   + extra + [ctx.path(TEST), "-o", exe], capture_output=True, text=True)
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
        result.summary = ("dock tests pass (plain and fast-math); " if tested else "") + "drag, presses, keep-clear, overlay and kit wired"
