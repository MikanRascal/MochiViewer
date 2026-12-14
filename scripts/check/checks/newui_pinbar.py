"""The new interface's pin bars (#703, decision 2, rule 1.8; boards 1, 1b, 5 and 5b), grown from the tool grid.

Compiles scripts/check/test_newui_pinbar.cpp with the host C++ compiler (plain, and with -ffast-math)
and runs it: the four default pins and the first start's seed from customised classic toolbars, the
saved string (garbage gives the defaults and is left alone; kept open and Open panel on pointing),
unpinning, the pin model's moves (a pin, a whole bar, merged onto an occupied edge), the names switch,
bar styles and Apply to all bars, the top bar's ids, "more", the Add slot, the pointing timer, Speak
held, where the bars and their tabs sit in each state (side bars centred, Full width strips), the
menu's rows, what the Stand up pill rides on and the first-login hint; drag and drop (ssnewuipindrag.h, task
11): the 3 dp threshold, the press / drag / drop / cancel machine and the click after it, the target under
the pointer, what lights up, the drop slot and the gap, the bar's ids, a whole bar merged, an empty
edge's outline; decision 17 (board 17): a side bar's grid (a column's places from half the edge, the
fit with More, the columns, fill order, names on one column, the surface's shape and reach, the drop
band and the slot in a grid); and (2026-11-29) the bottom bar's names while they fit, its icons in up
to three rows (fill order, More, its height, what it keeps clear, the slot in its rows).

Source rules:
  SETTINGS  UINewPins (String, persisted, empty: seeded at the next login) and UINewPinHintShown
            (Boolean, persisted, off) are per account; UINewToolGridLocked ("kept open") and
            UINewAutoHideBars stay global.
  ACCOUNT   the top bar's ids are per account (final review A-I4): UINewPins' "tp" part; the old global
            UINewTopPins migrates once (UINewTopPinsMigrated); loading and polling never take a pin
            off a pin bar (no adoptTop; sspin::resolveTop). The pure test runs two accounts.
  WIRING    ssnewuitools.cpp draws each edge's own pins (no fallback onto the bottom bar), unpins by
            id, puts a line above Unpin, loads through sspin::load, saves through sspin::encodeAccount
            (the top bar's ids per account; UINewTopPins their mirror for the session),
            moves through sspin::movePin / moveBar, sets names and styles through sspin::setNames /
            setStyle / applyToAll, places through sspin::place / sidePlace / standBelow, fits
            through sspin::sideFit / bottomFit (decision 17), shows the Add slot through sspin::addShown, builds the menu
            from sspin::menuShape, opens panels on pointing with sspin::pointingTimer, folds with
            sswin::PullUp (rest 150 ms, grace 300 ms), holds with sspin::Hold, and lets a held pin
            go when its bar is gone. ssnewui.cpp routes pinning through SSNewUITools::togglePin and
            draws the top bar's names switch and style; the Menu has "Top bar style".
  DOC       the tools document has the bottom bar (#bar, pins with icon and name, the grip), the
            side bars (#bar-l / #bar-r with their tabs), "more" and the Add slot on each, the edge
            tab (#tab with its grip) and the hint (#hint); no classic bitmap icon; the small menus
            have the tick column and the submenu beside a row (#fly).
  KIT       .pinbar 28 dp, $radiusPill, the raised surface with a solid border; .pin 22 dp with 15 dp
            icons; .edgetab's face 88 x 12 dp with a 24 x 3 grip; every size in dp; the glass list
            has the bar and the tab.
  PRESSES   ssnewui.cpp keeps the right button and the wheel on the bar and the tab (a right press on
            a pin opens its menu; never the world's). Drag and drop: a press arms it (pressAt), the
            release drops before RmlUi has it and the click it makes is swallowed, Esc and the capture
            lost cancel it; the documents draw the chip, the outlines, the gap, the lifted slot and the
            lit bars (the top bar's too) with the kit's dashed and lit rules.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-pinbar"
STAGE = "source"
DESCRIPTION = "pin bars: defaults / seed / saved string / moves / styles / top bar / more / Add / pointing / hold / place / menu / stand input / hint tested; settings, wiring, doc, kit and presses"
GUARDS = ("A new account without its four pins, a bar that opens on a passing pointer, a lost or overwritten pin list, Speak stuck on, "
          "a pin that cannot leave its bar, a style that does not apply, pins pushed off a bar with no way to them.")

HEADER = "indra/newview/ssnewuipinbar.h"
DRAG = "indra/newview/ssnewuipindrag.h"
TEST = "scripts/check/test_newui_pinbar.cpp"
TOOLS = "indra/newview/ssnewuitools.cpp"
NEWUI = "indra/newview/ssnewui.cpp"
DOCS = "indra/newview/ssnewuidocs.h"
KIT = "indra/newview/ssnewuikitstyle.cpp"
ACCOUNT = "indra/newview/app_settings/settings_per_account.xml"
SETTINGS = "indra/newview/app_settings/settings.xml"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _setting(xml, name):
    m = re.search(r"<key>%s</key>\s*<map>(.*?)</map>" % re.escape(name), xml, flags=re.S)
    if not m:
        return None
    body = m.group(1)
    def val(key):
        v = re.search(r"<key>%s</key>\s*<(\w+)>([^<]*)</\1>" % key, body)
        return v.group(2).strip() if v else None
    t = re.search(r"<key>Type</key>\s*<string>([^<]*)</string>", body)
    v = re.search(r"<key>Value</key>\s*<(\w+)\s*/?>(?:([^<]*)</\1>)?", body)
    return {"persist": val("Persist"), "type": t.group(1) if t else None, "value": (v.group(2) or "") if v else None}


def source_rules(ctx):
    bad = []
    account = _read(ctx, ACCOUNT)
    pins = _setting(account, "UINewPins")
    if not pins or pins["persist"] != "1" or pins["type"] != "String" or pins["value"] != "":
        bad.append("SETTINGS: UINewPins must be per account, a persisted String, empty by default")
    hint = _setting(account, "UINewPinHintShown")
    if not hint or hint["persist"] != "1" or hint["type"] != "Boolean" or hint["value"] not in ("0", "false"):
        bad.append("SETTINGS: UINewPinHintShown must be per account, a persisted Boolean, off by default")
    settings = _read(ctx, SETTINGS)
    for name in ("UINewToolGridLocked", "UINewAutoHideBars"):
        if not _setting(settings, name):
            bad.append("SETTINGS: %s is missing from settings.xml" % name)
        if _setting(account, name):
            bad.append("SETTINGS: %s is global, not per account" % name)

    tools = _read(ctx, TOOLS)
    for needle in ("sspin::load(", "sspin::place(", "sspin::standBelow(", "sspin::onDown(", "sspin::onUpAnywhere(",
                   "sspin::unpin(", "sspin::Hint", "sswin::PullUpIn", ".fold()", "gSavedPerAccountSettings", '"UINewPins"',
                   '"UINewPinHintShown"', "ssicons::forCommand(", '"UINewTopPins"', "sspin::mergeClassicTop(",
                   "sspin::resolveTop(", "sspin::accountTop(", "sspin::encodeAccount(", "sspin::movePin(", "sspin::moveBar(", "sspin::setNames(", "sspin::setStyle(", "sspin::applyToAll(",
                   "sspin::sidePlace(", "sspin::sideFit(", "sspin::bottomFit(", "sspin::addShown(", "sspin::menuShape(", "sspin::pointingTimer()",
                   "sspin::setPointing(", '"Move this pin to"', '"Move this bar to"', '"Show names on this bar"', '"Bar style"',
                   '"Apply to all bars"', '"Open panel on pointing"', '"Keep this bar open"', '"Unpin"'):
        if needle not in tools:
            bad.append("WIRING: %s must use %s" % (TOOLS, needle))
    # final review A-I4: the top bar's ids are per account (UINewPins' "tp" part); the old global UINewTopPins
    # migrates once (UINewTopPinsMigrated); loading or polling never takes a pin off a pin bar (no adoptTop)
    if "adoptTop(" in tools or "adoptTop(" in _read(ctx, HEADER):
        bad.append("ACCOUNT: the top bar's ids never take a pin off a pin bar on load or poll (adoptTop is gone; sspin::resolveTop)")
    if '"UINewTopPinsMigrated"' not in tools:
        bad.append("ACCOUNT: the old global UINewTopPins migrates once, marked by UINewTopPinsMigrated")
    st = tools.split("bool syncTop(")[1].split("\n}\n")[0] if "bool syncTop(" in tools else ""
    if "sspin::resolveTop(" not in st:
        bad.append("ACCOUNT: syncTop (the poll) takes UINewTopPins' change through sspin::resolveTop")
    sp = tools.split("void savePins(")[1].split("\n}\n")[0] if "void savePins(" in tools else ""
    if "sspin::encodeAccount(" not in sp:
        bad.append("ACCOUNT: savePins stores the top bar's ids per account (sspin::encodeAccount)")
    if "bottomShown" in tools or "bottomShown" in _read(ctx, HEADER):
        bad.append("WIRING: the side bars are drawn: no edge's pins fall back onto the bottom bar (bottomShown)")
    if not re.search(r"holding\([^;\n]*&&\s*!views?(?:\[[^\]]*\])?\.bar|!views?(?:\[[^\]]*\])?\.bar\s*&&\s*sspin::holding", tools):
        bad.append("WIRING: a held pin (Speak) must be let go when the bar is gone")
    if re.search(r"unpin\w*\(\s*cell\s*\)|\[cell\]\s*\(\)\s*\{\s*unpin", tools):
        bad.append("WIRING: Unpin must capture the pin's id, not its place (a rebuild while the menu is open)")
    if "lineAbove = true" not in tools:
        bad.append("WIRING: the pin menu has a line above Unpin (board 1b)")
    if "kRestSec" not in tools or not re.search(r"kRestSec\s*=\s*0\.15", tools) or not re.search(r"kGraceSec\s*=\s*0\.3\b", tools):
        bad.append("WIRING: the peek's 150 ms rest and 300 ms grace (kRestSec / kGraceSec)")
    ms = tools.split("void measure(")[1].split("\n}\n")[0] if "void measure(" in tools else ""
    if "sspin::slotLength(" not in ms:
        bad.append("WIRING: measure takes each pin's length through sspin::slotLength (an unmeasured pin never grows by its gap each frame)")

    docs = _read(ctx, DOCS)
    tools_doc = docs[docs.find("kToolsRml"):]
    tools_doc = tools_doc[:tools_doc.find(')rml"')]
    for needle in ('id="bar"', 'class="pinbar', 'class="pin"', 'class="pname"', 'id="grip"', 'id="tab"', 'class="edgetab"',
                   'class="etgrip"', 'id="hint"', "{{hintText}}", 'title="Collapse"'):
        if needle not in tools_doc:
            bad.append("DOC: the tools document lacks %s" % needle)
    if "toolstab" in tools_doc or 'class="tools ' in tools_doc:
        bad.append("DOC: the tool grid's pull-up tab and icon grid are gone (the pin bar replaces them)")
    for k in ("l", "r"):
        for needle in ('id="bar-%s"' % k, 'id="tab-%s"' % k, 'id="wrap-%s"' % k, 'id="tabwrap-%s"' % k, 'id="more-%s"' % k,
                       'id="add-%s"' % k, 'id="grip-%s"' % k):
            if needle not in tools_doc:
                bad.append("DOC: the tools document lacks %s (a side bar)" % needle)
    for needle in ('id="more-b"', 'id="add-b"', 'class="pinbar side', 'class="edgetab side', 'style == 1', 'style == 2'):
        if needle not in tools_doc:
            bad.append("DOC: the tools document lacks %s" % needle)
    menus_doc = _read(ctx, "indra/newview/ssnewuistatusdocs.h")
    for needle in ('id="fly"', "flyPick(", 'class="atick"', 'class="achev"', "'mrow-' + it_index"):
        if needle not in menus_doc:
            bad.append("DOC: the small menus lack %s (board 1b: ticks and the submenu beside its row)" % needle)
    bar_doc = docs[docs.find("kBarRml"):]
    bar_doc = bar_doc[:bar_doc.find(')rml"')]
    for needle in ("#barwrap.full", "#barwrap.nobg"):
        if needle not in bar_doc:
            bad.append("DOC: the top bar lacks its %s style" % needle)

    kit = _read(ctx, KIT)
    def rule(sel):
        m = re.search(r"\n%s \{([^}]*)\}" % re.escape(sel), kit)
        return m.group(1) if m else None
    want = {
        ".pinbar": ("height: $barH", "border-radius: $radiusPill", "background-color: $raised", "border: 1dp $border"),
        ".pin": ("height: $controlH", "border-radius: $radiusInBar"),
        ".pin .pic": ("width: 15dp", "height: 15dp"),
        ".edgetab .etface": ("width: 88dp", "height: 12dp", "background-color: $raised", "border: 1dp $borderStrong"),
        ".edgetab .etgrip": ("width: 24dp", "height: 3dp"),
        ".pinbar .pgrip": ("width: 24dp", "height: 3dp"),
    }
    for sel, needles in want.items():
        body = rule(sel)
        if body is None:
            bad.append("KIT: no %s rule" % sel)
            continue
        for n in needles:
            if n not in body:
                bad.append("KIT: %s lacks '%s'" % (sel, n))
    for sel, body in re.findall(r"\n(\.(?:pinbar|pin|edgetab|pinhint)[^{]*)\{([^}]*)\}", kit):
        if re.search(r"\d(?:px)\b", body):
            bad.append("KIT: '%s' has a pixel size (dp follows the UI scale)" % sel.strip())
    glass = re.search(r"\n(\.glass [^{]*)\{ backdrop-filter", kit)
    if not glass or ".glass .pinbar" not in glass.group(1) or ".glass .etface" not in glass.group(1):
        bad.append("KIT: the glass list must have the bar (.pinbar) and the tab (.etface)")

    for sel, needles in {
        ".pinbar.side": ("width: 46dp", "padding: 4dp 0", "border-radius: 10dp"),
        ".pinbar.side .pin": ("height: 44dp",),
        ".pinbar.side .pin .pic": ("width: 18dp", "height: 18dp"),
        ".edgetab.side .etface": ("width: 12dp", "height: 88dp"),
        ".edgetab.side .etgrip": ("width: 3dp", "height: 24dp"),
        ".pinbar.full": ("border-radius: 0", "border-width: 0"),
        ".pinbar.nobg": ("background-color: transparent", "border-width: 0"),
        ".pinbar.nobg .pin": ("height: $barH", "background-color: $raised", "border: 1dp $border", "border-radius: $radiusPill"),
        ".pin.pmore .pic": ("NewUI_More_Icon",),
        ".pin.padd .pic": ("NewUI_Add_Icon",),
    }.items():
        body = rule(sel)
        if body is None:
            bad.append("KIT: no %s rule" % sel)
            continue
        for n in needles:
            if n not in body:
                bad.append("KIT: %s lacks '%s'" % (sel, n))

    newui = _read(ctx, NEWUI)
    for needle in ("SSNewUITools::instance().togglePin(", "SSNewUITools::instance().topNames()", "SSNewUITools::instance().topStyle()",
                   "SSNewUITools::instance().topMenu(", "SSNewUITools::instance().describe(", "SSNewUITools::instance().runPin(",
                   "SSNewUITools::instance().pinnedAs(", "void SSNewUI::openPinPalette("):
        if needle not in newui:
            bad.append("WIRING: %s must use %s (the pin model on the top bar)" % (NEWUI, needle))
    # fix round 1: a pointed panel beside its pin (and put back), in use keeps it, top bar pins too,
    # Speak held on the top bar, Full width bars off the world view's rect, only the pills take presses
    for needle in ("sspin::besidePin(", "putHome(", "keepPointed(", "childHasKeyboardFocus(", "gState->topPin", "kBars * 1000"):
        if needle not in tools:
            bad.append("WIRING: %s must use %s (Open panel on pointing / Speak held on the top bar)" % (TOOLS, needle))
    # fix round 2: opened without the keyboard, in use only by the person's doing, a slide, left button only
    for needle in ("sspin::PanelUse", "p.use.update(", "sspin::slideAt(", "sspin::slideStart(", "showInstance(p.floater, LLSD(), false)",
                   "setKeyboardFocus(before)", 'GetParameter<int>("button", 0) == 0', "pointKept",
                   "p.use.opened(panelFocused(p))", "SSNewUIWindows::instance().activate(activeBefore)"):
        if needle not in tools:
            bad.append("WIRING: %s must use %s (a pointed panel: no focus taken, in use, its slide; Speak on the left button)" % (TOOLS, needle))
    if "p.use.opened(false)" in tools:
        bad.append("WIRING: a pointed panel's focus at open is measured, not assumed (another window active)")
    if "gMenuHolder->hasVisibleMenu()) || SSNewUIMenus" in tools and "menuOpen && lastPressIn" not in _read(ctx, HEADER):
        bad.append("WIRING: only the pointed panel's own menu keeps it in use")
    if 'GetParameter<int>("button", 0) != 0' not in newui:
        bad.append("PRESSES: a top bar pin's press holds Speak on the left button only")
    if "edge != Edge::Top && resolve(pinId" in tools:
        bad.append("WIRING: the top bar's pins offer Open panel on pointing too")
    if "runTool(t, true);\n}" in tools[tools.find("void SSNewUITools::runPin("):][:300]:
        bad.append("WIRING: a top bar pin holds Speak (pressPin), it does not toggle it")
    for needle in ("SSNewUITools::instance().pressPin(", "SSNewUITools::instance().clickPointed(", "SSNewUITools::instance().topPointer(",
                   "setHudInsets("):
        if needle not in newui:
            bad.append("WIRING: %s must use %s" % (NEWUI, needle))
    if 'data-event-mousedown="pinPress(p.id)"' not in bar_doc:
        bad.append("DOC: a top bar pin's press (Speak held)")
    if not re.search(r"#barwrap\.nobg #left \{[^}]*pointer-events: none", bar_doc):
        bad.append("PRESSES: in No background the gaps between the top bar's pills are the world's (rule 7.13)")
    nobg = rule(".pinbar.nobg") or ""
    if "pointer-events: none" not in nobg:
        bad.append("PRESSES: in No background the gaps between a pin bar's pills are the world's (rule 7.13)")
    menus = _read(ctx, "indra/newview/ssnewuimenus.cpp")
    if '"Top bar style"' not in menus or "PaneTopStyle" not in menus:
        bad.append("WIRING: the Menu's Status bar section has Top bar style (decision 1, task 7's deferred row)")
    right = newui[newui.find("bool handleRightMouseDown("):]
    if "SSNewUITools::instance().rightPress(" not in right[:1600]:
        bad.append("PRESSES: a right press on the pin bar must open its menu (SSNewUITools::rightPress), never the world's")
    # task 11: drag and drop of pins and whole bars (ssnewuipindrag.h; board 5)
    drag_h = _read(ctx, DRAG)
    if not drag_h:
        bad.append("WIRING: %s (drag and drop's rules) is missing" % DRAG)
    elif "kDragDp = 3.f" not in drag_h or "DRAG_N_DROP_DISTANCE_THRESHOLD" not in drag_h:
        bad.append("WIRING: the drag threshold is the viewer's DRAG_N_DROP_DISTANCE_THRESHOLD, 3 dp (kDragDp)")
    for needle in ("sspin::Drag", "sspin::targetAt(", "sspin::litLevel(", "sspin::dropSlot(", "sspin::gapView(", "sspin::modelIndex(",
                   "sspin::dropOn(", "sspin::ghostRect(", "moveBarTo(", "clickOk()", "sspin::holding(s->hold))", "s->dr.drag.pressed() && s->dr.drag.grab.from"):
        if needle not in tools:
            bad.append("WIRING: %s must use %s (drag and drop)" % (TOOLS, needle))
    up = newui[newui.find("bool handleMouseUp("):]
    up = up[:up.find("bool handleRightMouseDown(")]
    if "pointerUp(" not in up or "releaseDone()" not in up or up.find("pointerUp(") > up.find("ProcessMouseButtonUp") or \
            up.find("releaseDone()") < up.find("ProcessMouseButtonUp"):
        bad.append("PRESSES: a drag drops before RmlUi has the release (pointerUp) and the click it makes is swallowed (releaseDone after)")
    for needle, why in (("SSNewUITools::instance().pressAt(", "a press arms a drag"), ("SSNewUITools::instance().pointerMove(", "the pointer drags"),
                        ("SSNewUITools::instance().topLayout(", "the top bar's pins as a target"), ("refreshPinsView(", "the top bar's gap and lifted pin"),
                        ("clickAllowed()", "a top bar pin's click that ends a drag is not a click")):
        if needle not in newui:
            bad.append("WIRING: %s must use %s (%s)" % (NEWUI, needle, why))
    lost = newui[newui.find("void onMouseCaptureLost("):][:300]
    if "cancelDrag()" not in lost:
        bad.append("PRESSES: the mouse capture lost cancels a drag")
    key = newui[newui.find("bool SSNewUI::handleWindowKey("):][:400]
    if "KEY_ESCAPE" not in key or "cancelDrag()" not in key:
        bad.append("PRESSES: Esc cancels a drag, whatever has the keyboard")
    for needle in ('id="dragchip"', 'id="ghost-l"', 'id="ghost-b"', 'id="ghost-r"', 'id="drophint"', 'data-class-lifted="t.lifted"',
                   'data-class-dropgap="t.gap"', 'data-class-droplit="bb.lit == 1"', 'data-class-dropon="lb.lit == 2"', 'class="dash"'):
        if needle not in tools_doc:
            bad.append("DOC: the tools document lacks %s (drag and drop, board 5)" % needle)
    for needle in ('data-attr-id="p.dom"', 'data-class-lifted="p.lifted"', 'data-class-dropgap="p.gap"', 'data-class-droplit="dropLit == 1"'):
        if needle not in bar_doc:
            bad.append("DOC: the top bar lacks %s (a pin dragged onto or off it)" % needle)
    for sel, needles in {
        ".dragchip": ("height: $barH", "border: 1dp $accent", "background-color: $raised", "border-radius: $radius"),
        ".pinbar.droplit, .edgetab.droplit .etface": ("$selectedSoft",),
        ".pinbar.dropon, .edgetab.dropon .etface": ("$selected",),
        ".ghostbar": ("$selectedSoft",),
    }.items():
        body = rule(sel)
        if body is None:
            bad.append("KIT: no %s rule (drag and drop, board 5)" % sel)
            continue
        for n in needles:
            if n not in body:
                bad.append("KIT: %s lacks '%s'" % (sel, n))
    # fix round 1: the whole top bar lit (board 5: its three groups), no menu on a right press while a
    # pin or a bar is pressed or dragged, Fit to content / No background dragged by the grip only, the
    # outline flush and rounded toward the world with rounded dashed corners
    if 'id="command" class="floatbar toppill topfield" data-class-droplit="dropLit == 1"' not in bar_doc:
        bad.append("DOC: the command field lights with the top bar while a pin is dragged (board 5)")
    status = _read(ctx, "indra/newview/ssnewuistatus.cpp")
    if 'SetClass("droplit", at.dropLit == 1)' not in status or "at.dropLit     = s->dropLit" not in newui:
        bad.append("WIRING: the status pill lights with the top bar while a pin is dragged (board 5)")
    rmd = newui[newui.find("bool handleRightMouseDown("):][:500]
    if "SSNewUITools::instance().pressing()" not in rmd:
        bad.append("PRESSES: a right press while a pin or a bar is pressed or dragged opens no menu")
    if "hover->GetId() == barId(b) && s->pins.at(kBarEdge[b]).style == sspin::Style::Full" not in tools:
        bad.append("WIRING: only a Full width bar's empty space drags the bar; Fit to content and No background by the grip (rule 1.8)")
    for sel, needles in {".ghostbar.left": ("border-radius: 0 10dp 10dp 0",), ".ghostbar.right": ("border-radius: 10dp 0 0 10dp",),
                         ".ghostbar.bottom": ("border-radius: 14dp 14dp 0 0",)}.items():
        body = rule(sel)
        if body is None or any(n not in body for n in needles):
            bad.append("KIT: %s is flush with the screen edge and rounded toward the world (the mockup's .ghostbar)" % sel)
    if ".dash .c1" not in kit or "border-top-left-radius: 6dp" not in kit:
        bad.append("KIT: the dashed outlines have rounded corners (board 5)")
    if "repeating-linear-gradient(90deg, $accent" not in kit or "repeating-linear-gradient(90deg, $borderStrong" not in kit:
        bad.append("KIT: the gap is a dashed accent outline and a lifted slot a dashed $borderStrong one (board 5's .dropgap, .ph.lifted)")
    wheel = newui[newui.find("bool handleScrollWheel("):]
    if "overTools()" in wheel[:300] and "return false" in wheel[:300] and "|| overTools()" in wheel[:300]:
        bad.append("PRESSES: the wheel over the pin bar must stay on it")
    # in-game round 1: the folded tab touches the screen edge (no text baseline under an inline tab: the
    # wrap is a flex row, its tab at the end); the bar's column down to its edge counts as the bar (the
    # place of the tab clicked to keep it), so the Add slot does not leave and come back; the bar peeks
    # whole (sspin::addShown with its menu and a drag, not a held button); one pin per thing
    tabwrap = re.search(r"#tabwrap\s*\{([^}]*)\}", tools_doc)
    if not tabwrap or "display: flex" not in tabwrap.group(1) or "align-items: flex-end" not in tabwrap.group(1) or \
            "bottom: 0" not in tabwrap.group(1):
        bad.append("DOC: #tabwrap is a flex row with its tab at the bottom (an inline tab sits on a text baseline, 1-2 px above the edge)")
    if '<div id="bar" ' not in tools_doc or 'class="pband"' not in tools_doc.split('<div id="bar" ', 1)[-1].split('</div>\n</div>', 1)[0]:
        bad.append("DOC: #bar has its band (.pband) down to its edge (in-game round 1)")
    band = rule(".pinbar .pband")
    if band is None or any(n not in band for n in ("position: absolute", "top: 100%", "pointer-events: auto")):
        bad.append("KIT: .pinbar .pband reaches from the bar down to its edge (absolute, top: 100%, takes the pointer)")
    if "sspin::addShown(v, pointed, run.tools.size(), edge, s->menu != 0 && s->menuBar == b, s->dr.drag.dragging())" not in tools:
        bad.append("WIRING: the Add slot goes with the bar: its menu keeps it, only a drag hides it (in-game round 1)")
    if "sspin::pinnedAs(" not in tools or "pinnedAs(" not in newui:
        bad.append("WIRING: one pin per thing: togglePin and the command surface's Pin / Unpin go through sspin::pinnedAs (in-game round 1)")
    # decision 17 (board 17): a side bar grows into a grid past half the edge
    for needle in ("sspin::sideRows(", "sspin::sideFit(", "sspin::sideBox(", "sspin::sideShape(", "sspin::sideReachDp(",
                   "sspin::dropSlotGrid(", "z.leftBandDp", "z.rightBandDp", 'SetClass("grid", sh.grid)'):
        if needle not in tools:
            bad.append("WIRING: %s must use %s (decision 17: the side bar's grid)" % (TOOLS, needle))
    # decision 17, the design owner 2026-11-29: the bottom bar's names while they fit, then rows
    for needle in ("sspin::bottomFit(", "sspin::bottomBox(", "sspin::bottomReachDp(", "sspin::dropSlotRows(", "z.bottomBandDp",
                   'SetClass("rows", b.icons)', "run.namedDp["):
        if needle not in tools:
            bad.append("WIRING: %s must use %s (decision 17: the bottom bar's rows)" % (TOOLS, needle))
    if "SSNewUITools::instance().bottomReachDp()" not in newui:
        bad.append("WIRING: classic windows keep above the bottom pin bar's rows (setReservedEdges with bottomReachDp)")
    rows = rule(".pinbar.rows") or ""
    if "flex-wrap: wrap-reverse" not in rows or "inline-flex" not in rows:
        bad.append("KIT: .pinbar.rows wraps upward from the bottom row and stays centred (inline-flex, wrap-reverse)")
    grid = rule(".pinbar.side.grid") or ""
    if "flex-wrap: wrap" not in grid or "align-content: flex-start" not in grid:
        bad.append("KIT: .pinbar.side.grid wraps its cells a column at a time (decision 17)")
    if "flex-wrap: wrap-reverse" not in (rule(".pinbar.side.right.grid") or ""):
        bad.append("KIT: the right bar's first column is at the right edge (.pinbar.side.right.grid wrap-reverse)")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the pin bar's rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for tag, extra in (("plain", []), ("fast-math", ["-ffast-math"])):
                exe = os.path.join(tmp, "test_newui_pinbar_" + tag)
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + extra +
                                   ["-I" + ctx.path("indra/newview"), ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("(%s) %s%s" % (tag, r.stdout, r.stderr))
                    return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("rule tests pass (plain and fast-math); " if tested else "") + "settings, wiring, documents, kit and presses"
