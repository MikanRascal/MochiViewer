"""The place field in the top bar (#703, board 1c, decision 1.1).

Compiles scripts/check/test_newui_place.cpp with the host C++ compiler, plain and with -ffast-math (the
Windows build is /fp:fast), and runs it: the short list while nothing is typed (favourites, six at most
then "Show N more", three recent places that are neither a favourite nor here, no repeats), the one
ranked list once something is typed (a full match first, then favourites, landmarks, places visited,
regions and the search row; eight rows at most, a late region row joins above the search row and keeps
the highlight), SLURL / Region/x/y/z / x/y/z read as one "Go to" row, the arrows and what Enter takes,
the star's state and its click (copy into Favourites; unstar moves to Landmarks), when an inventory
change re-indexes, and garbage input.

Source rules:
  DOC    the bar document has the field in the chip's place (an input, the place mark), the list with its
         rows (icon, matched letters, where it lives), the headings and the footer keys of board 1c.
  KEY    Alt+L is a key command (place_field, new interface context), taken before the menus; the
         generated Menu and Ctrl+K show no key on the classic Places item while the field takes it.
  WIRE   ssnewuiplace.cpp builds its lists through ssplace, teleports through the agent (RLVa inside),
         opens nothing while RLVa hides the location, moves an unstarred favourite to the Landmarks
         folder (never the Trash), indexes landmarks only on a change (an inventory observer; no walk in
         the per-frame path), and asks the grid for region names.
  FINAL  the final review (A-I1/B-I1, A-I2, A-M8): the field's document comes to the front on open and while
         shown; the field closes when RmlUi's focus leaves it or on a press outside the field, its list and
         its menu; the keys go to its list only while #address has RmlUi's focus (never while another field
         types); nothing opens or stars before login (LLTeleportHistoryStorage has no account path yet).
  KIT    rows 28 dp, the matched letters semibold and never accent, the field 22 dp ($controlH) with radius 11.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-place"
STAGE = "source"
DESCRIPTION = "place field: empty list, ranked list, SLURL rows, Enter, star and re-index rules tested; field, keys and controller wired"
GUARDS = ("The place list showing the whole teleport history; landmarks not found by name; the star sending a favourite to "
          "the Trash; an inventory walk per keystroke or per frame; Alt+L opening the classic Places window instead.")

HEADER = "indra/newview/ssnewuiplacelist.h"
TEST = "scripts/check/test_newui_place.cpp"
CONTROLLER = "indra/newview/ssnewuiplace.cpp"
NEWUI = "indra/newview/ssnewui.cpp"
DOCS = "indra/newview/ssnewuidocs.h"
KIT = "indra/newview/ssnewuikitstyle.cpp"
KEYS = "indra/newview/skins/default/xui/en/key_commands.xml"
WINDOW = "indra/newview/llviewerwindow.cpp"
MENUS = "indra/newview/ssnewuimenus.cpp"
INDEX = "indra/newview/llcommandindex.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _body(text, start):
    """The braces-balanced body of the function whose signature starts at `start` ("" when absent)."""
    at = text.find(start)
    if at < 0:
        return ""
    open_at = text.find("{", at)
    if open_at < 0:
        return ""
    depth = 0
    for i in range(open_at, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[open_at:i + 1]
    return ""


def source_rules(ctx):
    bad = []
    docs = _read(ctx, DOCS)
    bar = docs[docs.find("kBarRml"):docs.find("kPaletteRml")]
    for needle in ('id="placefield"', 'id="address"', 'data-for="r : placeRows"', 'data-for="p : r.parts"', "data-class-hit=\"p.hit\"",
                   'class="ppath"', 'class="psec"', "go there", "choose", "close", "&#8593;", "&#8595;", "nav-place",
                   "placeStar", "data-event-click=\"placeChip()\""):
        if needle not in bar:
            bad.append("DOC: the bar document lacks %s" % needle)
    keys = _read(ctx, KEYS)
    if not re.search(r'name="place_field"[^/]*context="new_ui"[^/]*shortcut="alt\|L"', keys, re.S):
        bad.append("KEY: key_commands.xml lacks the place_field command (new_ui, alt|L)")
    window = _read(ctx, WINDOW)
    if 'matches("place_field"' not in window:
        bad.append("KEY: llviewerwindow.cpp does not take Alt+L for the place field before the menus")
    else:
        if window.find('matches("place_field"') > window.find("Menus get handled on key down"):
            bad.append("KEY: the place field's key must be taken before the menus (else the classic Places opens)")
    for rel in (MENUS, INDEX):
        if "SSNewUIPlace::takesKey(" not in _read(ctx, rel):
            bad.append("KEY: %s shows the classic Places key the place field takes (SSNewUIPlace::takesKey)" % rel)
    ctl = _read(ctx, CONTROLLER)
    for needle in ("ssplace::typedList(", "ssplace::emptyList(", "ssplace::parseSlurl(", "ssplace::enterTarget(",
                   "ssplace::starClick(", "ssplace::StarGate", "ssplace::indexMayChange(", "gAgent.teleportViaLandmark(",
                   "RlvActions::canShowLocation()", "LLInventoryObserver", "FT_LANDMARK", "changeItemParent(", "copy_inventory_item(",
                   "create_inventory_item(", "LLBoostFuncInventoryCallback", "ssplace::highlightAfter(", "ssplace::nearestIndex(",
                   "ssplace::StarHeld", "getIsLinkType()", "ssplace::mayMove(ssplace::Move::Unstar", "ssplace::mayMove(ssplace::Move::Back",
                   "ssplace::markShadowed(", "gLandmarkList.assetExists(", "clickToken", "searchInFlight()", "setSortIndex(", "sendNamedRegionRequest(", "LLTeleportHistoryStorage", "SetSelectionRange(",
                   "SSNewUINotices::instance().note("):
        if needle not in ctl:
            bad.append("WIRE: %s lacks %s" % (CONTROLLER, needle))
    # (FT_TRASH is read only to leave an item in the Trash alone: whereIs, fix round 2)
    if re.search(r"removeCategory|purgeObject|removeItem\(|move_to_trash|moveObjectToTrash|changeItemParent\([^;]*[Tt]rash", ctl):
        bad.append("WIRE: an unstarred favourite must never go to the Trash")
    if ctl.count("FT_TRASH") != 1 or "FT_TRASH" not in _body(ctl, "void whereIs("):
        bad.append("WIRE: the Trash is only looked at to leave what is in it alone (whereIs)")
    walk = ("collectDescendents", "collectDescendentsIf")
    for fn in ("bool SSNewUIPlace::sync(", "void SSNewUIPlace::refresh(", "void SSNewUIPlace::textChanged("):
        body = _body(ctl, fn)
        if not body:
            bad.append("WIRE: %s lacks %s" % (CONTROLLER, fn))
        elif any(w in body for w in walk):
            bad.append("WIRE: %s walks the inventory (index on a change instead)" % fn)
    if "LLLandmarkActions::fetchLandmarksByName" in ctl:
        bad.append("WIRE: fetchLandmarksByName walks the inventory per keystroke (use the index)")
    # fix round 1: the landmarks walked only while the field is open (the closed star needs Favorites)
    if "reindex(true)" not in ctl or "reindex(s->shown)" not in ctl:
        bad.append("WIRE: the closed field re-indexes the favourites only (reindex(s->shown)); the landmarks when it opens")
    newui = _read(ctx, NEWUI)
    body = _body(newui, "void SSNewUI::openPlaceField()")
    if "cameraMouselook()" not in body or "RENDER_DEBUG_FEATURE_UI" not in body or "IsVisible" not in body:
        bad.append("WIRE: Alt+L opens the field only while the chip can be seen (UI shown, not mouselook, the bar shown)")
    for needle in ("SSNewUIPlace::instance()", "placeChip"):
        if needle not in newui:
            bad.append("WIRE: %s lacks %s" % (NEWUI, needle))
    # final review fix pass F1
    opened = _body(ctl, "bool SSNewUIPlace::open(")
    synced = _body(ctl, "bool SSNewUIPlace::sync(")
    if "PullToFront()" not in opened or "PullToFront()" not in synced:
        bad.append("FINAL: the place field's document comes to the front on open and while shown (later documents drew over it, A-I1)")
    if "GetFocusElement()" not in synced:
        bad.append("FINAL: the place field closes when RmlUi's focus leaves it (A-I1)")
    if "bool SSNewUIPlace::closeUnless(" not in ctl or "SSNewUIPlace::instance().closeUnless(" not in _body(newui, "bool press("):
        bad.append("FINAL: a press outside the place field, its list and its menu closes it (ssnewui.cpp press, A-I1)")
    wk = _body(newui, "bool SSNewUI::handleWindowKey(")
    if "SSNewUIPlace::instance().typing()" not in wk or re.search(r"isOpen\(\)\s*&&\s*SSNewUIPlace::instance\(\)\.key\(", wk):
        bad.append("FINAL: keys go to the place list only while #address has RmlUi's focus (typing(), A-I1 / A-M8)")
    if "GetFocusElement()" not in _body(ctl, "bool SSNewUIPlace::typing()"):
        bad.append("FINAL: SSNewUIPlace::typing() asks RmlUi's focus (#address)")
    for fn, src in (("bool SSNewUIPlace::open(", ctl), ("void SSNewUIPlace::starClick(", ctl), ("void SSNewUI::openPlaceField()", newui)):
        if "STATE_STARTED" not in _body(src, fn):
            bad.append("FINAL: %s does nothing before login (the teleport history has no account path yet, A-I2)" % fn)
    kit = _read(ctx, KIT)
    m = re.search(r"\.prow \.hit \{([^}]*)\}", kit)
    if not m or "$weightStrong" not in m.group(1) or "$accent" in m.group(1):
        bad.append("KIT: a place row's matched letters are semibold, never accent")
    if not re.search(r"\.prow \{[^}]*height: 28dp", kit):
        bad.append("KIT: a place row is 28 dp")
    if not re.search(r"\.pfield \{[^}]*height: \$controlH;[^}]*border-radius: \$radiusControlPill;", kit, re.S):
        bad.append("KIT: the place field is 22 dp ($controlH) with radius 11 ($radiusControlPill; decision 1.1)")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the place field's rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for flags in ([], ["-ffast-math"]):
                exe = os.path.join(tmp, "test_newui_place")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags +
                                   ["-I" + ctx.path("indra/newview"), ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed %s:\n%s%s" % (" ".join(flags), c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail(("fast-math: " if flags else "") + r.stdout + r.stderr)
                    return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("rule tests pass (plain and fast-math); " if tested else "") + "field, keys, controller and kit wired"
