"""The native People panel to board 9 (#703, task 21, decision 7).

Compiles scripts/check/test_newui_people.cpp with the host C++ compiler and runs it: the default view
(Nearby), the view order and routing words, decision 19's place groups (first fit), by distance within each
and then by distance, the lines with their counts, the distance text, the marks after a name (at most two,
live first), the new account's age chip and the row's tooltip.

Source rules:
  FACE     the panel's face has no map, range slider, count caption, action buttons, radar flag slots or
           permission columns; it has the board's view tabs, the search field with its mark, 22 dp rows,
           section lines and the friend icon after a friend's name (shown while SLFriendIcon is on).
  NAMES    a friend's name is the friend colour (.fr); the friend icon (.fi) too when SLFriendIcon is on (the kit's
           .fion switch, check newui-friend-icon); a stranger's name is neutral; accent is not used on names.
  EXTRAS   the radar extras (Track, Face, Teleport to, render modes, land and estate tools, copy rows)
           stay in People's own menu, greyed by SSNewUIPerson::allowed for the list kind.
  VIEW     the saved view is read through sspeople::clampView and defaults to Nearby (UINewPeopleView).
  DISK     no disk reads while building rows.
  READOUTS decision 19: the rows carry the speaking, typing and notes marks (each with its word) and the age
           chip from sspeople's rules; the place comes from the radar's own region and parcel tests; notes and
           age are read only when no name is hidden (RLVa @shownames, as the classic radar).
"""
import os
import re

from checks import _newui
import shutil
import subprocess
import tempfile

NAME = "newui-people"
STAGE = "source"
DESCRIPTION = "People panel: default view, place groups, by distance, marks, age chip, tooltip tested; board 9/19's face, friend colour (+ icon on SLFriendIcon), extras menu"
GUARDS = "A face button or map back on People; a friend not marked by the friend colour, or an icon that ignores SLFriendIcon; notes or age shown under @shownames."

HEADER = "indra/newview/ssnewuipeoplelist.h"
TEST = "scripts/check/test_newui_people.cpp"
DOCS = "indra/newview/ssnewuiwindowdocs.h"
CTRL = "indra/newview/ssnewuipeople.cpp"
SETTINGS = "indra/newview/app_settings/settings.xml"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def source_rules(ctx):
    bad = []
    docs = _read(ctx, DOCS)
    a = docs.find("kPeopleRml = R\"rml(")
    b = docs.find(")rml\";", a)
    rml = docs[a:b] if a >= 0 and b > a else ""
    if not rml:
        return ["FACE: kPeopleRml not found"]
    for gone in ('id="nativeMap"', 'class="rangefoot"', 'class="foot"', "{{countText}}", 'class="actions"', "act(it_index)",
                 'class="radarflags"', 'class="permissions"', "rowIM(", "permission(r.id"):
        if gone in rml:
            bad.append("FACE: the People panel still has %s (board 9 draws none)" % gone)
    for need in ('class="segmented"', 'id="filter"', 'class="field wsearch"', "NewUI_Friend_Icon",
                 "r.header", "data-class-sec=", "data-class-fr="):
        if need not in rml:
            bad.append("FACE: the People panel lacks %s" % need)
    hdr = _read(ctx, HEADER)
    if "r.top + 'dp'" not in rml or "kRowDp = 22.f" not in hdr or "kHeadDp = 28.f" not in hdr:
        bad.append("FACE: rows are 22 dp and a range's line 28 dp (sspeople::kRowDp / kHeadDp, the row's top)")
    for m in re.finditer(r"\.(?:fr|avatar-name|pnm)[^{]*\{([^}]*)\}", rml):
        if "$accent" in m.group(1):
            bad.append("NAMES: accent colour on a name (accent means a link only)")
    if 'class="label avatar-name"' in rml and "data-class-fr=\"r.friendFlag\"" not in rml:
        bad.append("NAMES: the friend colour is chosen by data-class-fr=\"r.friendFlag\"")
    if "data-if=\"r.friendFlag\"" not in rml or 'class="pfi fi"' not in rml:
        bad.append("NAMES: the friend icon follows a friend's name (data-if r.friendFlag) on the kit's .fi (shown under .fion)")
    ctrl = _code(_read(ctx, CTRL))
    for need in ("selectId(a.str(1))", "sspeople::arrange(", "holdStill()", "sspeople::fitFrom(", "sspeople::unknownDist()",
                 "KEY_F10", "openRowMenu(", "KEY_PAGE_UP", "groupAct", "listDown", "SSNewUIPerson::allowed(", "Track on map", "Face towards avatar", "Teleport to", "Render normally",
                 "sspeople::clampView(", "sspeople::lines(", "sspeople::distText("):
        if need not in ctrl:
            bad.append("EXTRAS/VIEW: %s lacks %s" % (CTRL, need))
    if re.search(r'name == "(press|rowMore|activate)"\)[^;]*?scroll\.first \+ a\.num\(0\)', ctrl, flags=re.S):
        bad.append("STEADY: a press names its row by id (r.id), never by slot")
    if "mRangeLimited" in ctrl or "LimitRadarByRange" in ctrl:
        bad.append("RANGE: Nearby is the whole list; the classic radar's range limit has no control here and is not applied")
    for need in ("plev('press', it_index, r.id)", "plev('rowMore', it_index, r.id)", "plev('activate', it_index, r.id)",
                 "plev('groupAct', 0)", "plev('groupAct', 1)"):
        if need not in rml:
            bad.append("STEADY/GROUPS: the People panel lacks %s" % need)
    rm = _newui.handler(_newui.window(ctx, CTRL, "PeopleWindow"), "rowMore")
    if rm.find("buttonOf(e) != 0") < 0 or rm.find("buttonOf(e) != 0") > rm.find("StopPropagation"):
        bad.append("MORE: only a left press on the more stops there; a right press goes on to the row's person menu")
    if "if (!showName) e.statusTip.clear();" not in ctrl:
        bad.append("RLV: a hidden name's tooltip says nothing of friend / muted / seen")
    if ".vrow.selected .more" not in rml:
        bad.append("KEYS: the selected row's more shows (not only on hover)")
    if "LLNetMap" in ctrl or "classicOverlay" in ctrl:
        bad.append("FACE: People no longer embeds the classic map")
    if "isTranscriptExist" in ctrl.split("void fill()")[1].split("void updateActions")[0] if "void fill()" in ctrl else False:
        bad.append("DISK: fill() reads the disk")
    for need in ('title="Speaking"', 'title="Typing"', 'title="Your notes"', "NewUI_Volume_Icon", "NewUI_Chat_Icon",
                 "NewUI_File_Icon", "r.ageChip", 'data-attr-title="r.nameTip"'):
        if need not in rml:
            bad.append("READOUTS: the People panel lacks %s (decision 19)" % need)
    for need in ("sspeople::marksShown(", "sspeople::ageChip(", "sspeople::tipText(", "inAgentParcel(", "getRegionFromPosGlobal(",
                 "RadarAvatarAgeAlertValue"):
        if need not in ctrl:
            bad.append("READOUTS: %s lacks %s (decision 19)" % (CTRL, need))
    nb = ctrl[ctrl.find("case Nearby:"):ctrl.find("case Groups:")]
    gate = nb.find("if (showDetails)")
    for use in ('data["notes"]', 'data["age_days"]'):
        at = nb.find(use)
        if at < 0 or gate < 0 or at < gate:
            bad.append("RLV: Nearby reads %s only inside if (showDetails) (no notes or age under @shownames)" % use)
    settings = _read(ctx, SETTINGS)
    m = re.search(r"<key>UINewPeopleView</key>\s*<map>(.*?)</map>", settings, flags=re.S)
    if not m:
        bad.append("VIEW: UINewPeopleView is not a setting")
    else:
        v = re.search(r"<key>Value</key>\s*<integer>(\d+)</integer>", m.group(1))
        if not v or v.group(1) != "0":
            bad.append("VIEW: UINewPeopleView defaults to 0 (Nearby)")
        if "<integer>1</integer>" not in re.search(r"<key>Persist</key>\s*<integer>\d</integer>", m.group(1)).group(0):
            bad.append("VIEW: UINewPeopleView persists")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: people tests not run")
    else:
        for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_people")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags +
                                   ["-I" + ctx.path("indra/newview"), ctx.path(TEST), "-o", exe],
                                   capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s: %s%s" % (tag, r.stdout, r.stderr))
                    return
                tested = True
    bad = source_rules(ctx)
    for x in bad:
        result.fail(x)
    if not bad:
        result.summary = ("view / place / ordering / readout tests pass; " if tested else "") + "face, names, readouts, extras and view wired"
