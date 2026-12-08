"""Camera mode matches board 11 (#703, decision 9 and the "Board 11 and the build" note).

Source rules (no viewer needed):
  STRINGS  the note after a shot reads "Snapshot saved to disk"; the grid chip "Grid: thirds"; the drive
           "2 s timer" / "10 s timer"; the flash chip has its word ("Flash").
  CHIPS    an "on" chip or status pill is tint + semibold, not an accent border (rules 5.5, 6.1); the flash
           chip draws the bolt and the word.
  NOTE     the note after a shot is centred on the chips' row (same top, one row height).
  TEXT     AF-L and Photo Studio's section headings are in text colours, not the accent (rule 5.5).
  EDGE     the finder marks carry a dark edge from their own fixed token (rule 10.5).
"""
import re

NAME = "camera-board11"
STAGE = "source"
DESCRIPTION = "camera mode's strings, chip states, note row and finder edge follow board 11"
GUARDS = "Camera mode drifting from board 11: old strings, accent-border chips, a note off the chips' row, marks unreadable on pale worlds."

VIEW = "indra/newview/sscameraview.cpp"
KIT = "indra/newview/ssnewuikitstyle.cpp"
MODEL = "indra/newview/sscameramodel.cpp"
STRINGS = "indra/newview/skins/default/xui/en/strings.xml"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _rule(text, selector):
    m = re.search(r"(?:^|\n)" + re.escape(selector) + r" \{([^}]*)\}", text)
    return m.group(1) if m else None


def source_rules(ctx):
    bad = []
    view, kit, model, strings = _read(ctx, VIEW), _read(ctx, KIT), _read(ctx, MODEL), _read(ctx, STRINGS)

    if '<string name="CameraModeSavedToDisk">Snapshot saved to disk</string>' not in strings:
        bad.append('STRINGS: CameraModeSavedToDisk must read "Snapshot saved to disk"')
    if '<string name="CameraModeFlash">Flash</string>' not in strings:
        bad.append('STRINGS: no CameraModeFlash "Flash"')
    if '"%d s timer"' not in model and '"2 s timer"' not in model:
        bad.append('STRINGS: the drive must read "2 s timer" (a space before the s)')
    if '"2s timer"' in model or '"10s timer"' in model:
        bad.append('STRINGS: "2s timer" / "10s timer" are the old spelling')
    if '<string name="CameraModeGridChip1">thirds</string>' not in strings or '"CameraModeGridChip%u"' not in view:
        bad.append('STRINGS: the grid chip must read "Grid: thirds" (lower-case name, CameraModeGridChip%u)')

    on = _rule(kit, ".cbtn.on")
    if on is None or "font-weight: $weightStrong" not in on or "$selected" not in on:
        bad.append("CHIPS: .cbtn.on must be tint ($selected) and semibold")
    elif "border-color" in on:
        bad.append("CHIPS: .cbtn.on must not change the border (rules 5.5, 6.1)")
    st = _rule(view, "#status .st")
    if st is None or "font-weight: $weightStrong" not in st or "$selected" not in st:
        bad.append("CHIPS: #status .st (a state that is on) must be tint ($selected) and semibold")
    if "border-color: $accent" in (_rule(view, "#status .st.accent") or ""):
        bad.append("CHIPS: #status .st.accent must not use an accent border")
    if "{{flashLabel}}" not in view or 'm.Bind("flashLabel"' not in view or 'id="flashchip"' not in view:
        bad.append("CHIPS: the flash chip must show the word ({{flashLabel}}) beside the bolt")

    saved, chips = _rule(view, "#saved"), _rule(view, "#chips")
    if not saved or not chips:
        bad.append("NOTE: #saved or #chips rule missing")
    else:
        top = re.search(r"top: (\d+)dp", chips)
        if not top or "top: %sdp" % top.group(1) not in saved or "height: 22dp" not in saved or "align-items: center" not in saved:
            bad.append("NOTE: #saved must share #chips' top and be one chip row (22 dp) high, centred on it")

    for sel in ("#af .lk", ".rsec"):
        body = _rule(view, sel) or _rule(kit, sel) or ""
        if "color: $accent" in body:
            bad.append("TEXT: %s must be in a text colour, not the accent (rule 5.5)" % sel)

    if '"finderEdge"' not in kit:
        bad.append("EDGE: the kit has no finderEdge token")
    for sel in ("#level .seg", "#af .edge", "#e-tl"):
        if "finderEdge" not in (_rule(view, sel) or ""):
            bad.append("EDGE: %s has no dark edge ($finderEdge)" % sel)
    return bad


def run(ctx, result):
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "strings, chip states, note row, text colours and finder edge follow board 11"
