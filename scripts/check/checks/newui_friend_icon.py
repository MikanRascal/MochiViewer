"""Friends: the friend colour alone by default; the friend icon is an accessibility setting (#703).

The owner's decision (2026-11-29): a friend is marked by the friend colour; the friend icon follows
the name only while "Mark friends with an icon" (SLFriendIcon, off by default) is on, everywhere the
colour is (the Chat panel's conversations and its tooltip, Contacts, People, the profile, the person
card, name tags). The hover card says "Friend" in words (rule 6 exception), so the colour is never
the only cue.

Source rules:
  SETTING  SLFriendIcon is a persisted Boolean, off by default, with a comment.
  KIT      ssnewuikitstyle.cpp hides .fi and shows it under .fion (one switch for every document).
  MARKUP   every element of a new-interface document that draws NewUI_Friend_Icon carries the kit's
           .fi, so the switch reaches it; none is drawn any other way.
  LIVE     ssnewui.cpp puts .fion on each document it loads and on every document of its context when
           the setting changes, without a reload.
  TAGS     llvoavatar.cpp gives the name tag rules the setting (sltag::Person::friendIconOn), and
           llviewercontrol.cpp redraws the tags when it changes.
  CARD     the avatar hover card says Friend (ssperson::hoverCardText).
  ROW      Settings lists it: Interface, General, Accessibility, "Mark friends with an icon", from the
           classic checkbox on the General panel.
"""
import json
import os
import re

NAME = "newui-friend-icon"
STAGE = "source"
DESCRIPTION = "friends are the friend colour alone by default; the friend icon follows SLFriendIcon everywhere, live"
GUARDS = "A friend icon that shows with the setting off, one surface that ignores the setting, or a setting that needs a restart."

SETTINGS = "indra/newview/app_settings/settings.xml"
KIT = "indra/newview/ssnewuikitstyle.cpp"
NEWUI = "indra/newview/ssnewui.cpp"
AVATAR = "indra/newview/llvoavatar.cpp"
CONTROL = "indra/newview/llviewercontrol.cpp"
CARDS = "indra/newview/ssnewuichatcards.cpp"
CATALOG = "design/prefs-impl/catalog.json"
XUI = "indra/newview/skins/default/xui/en/panel_preferences_general.xml"
DOCS = ("indra/newview/ssnewuiwindowdocs.h", "indra/newview/ssnewuipersondocs.h", "indra/newview/ssnewuiprofiledocs.h",
        "indra/newview/ssnewuidocs.h", "indra/newview/ssnewuistreamdocs.h")


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _setting(xml, key):
    m = re.search(r"<key>%s</key>\s*<map>(.*?)</map>" % re.escape(key), xml, re.S)
    if not m:
        return None
    body = m.group(1)
    get = lambda k: (re.search(r"<key>%s</key>\s*<(?:integer|string|boolean)>([^<]*)<" % k, body) or [None, None])[1]
    return dict(comment=get("Comment"), persist=get("Persist"), type=get("Type"), value=get("Value"))


def markup(text):
    """Every element that draws the friend icon lacks the kit's .fi: the bad class lists."""
    icon_classes = set(re.findall(r"\.([\w-]+)\s*\{[^}]*NewUI_Friend_Icon", text))
    bad = []
    for m in re.finditer(r'class="([^"]*)"', text):
        classes = m.group(1).split()
        if icon_classes.intersection(classes) and "fi" not in classes:
            bad.append(m.group(1))
    return icon_classes, bad


def source_rules(ctx):
    bad = []
    s = _setting(_read(ctx, SETTINGS), "SLFriendIcon")
    if not s:
        bad.append("SETTING: settings.xml has no SLFriendIcon")
    elif s["type"] != "Boolean" or s["persist"] != "1" or s["value"] != "0" or not (s["comment"] or "").strip():
        bad.append("SETTING: SLFriendIcon must be a persisted Boolean, off by default, with a comment (%r)" % s)

    kit = _read(ctx, KIT)
    if not re.search(r"\n\.fi \{[^}]*display: none", kit) or not re.search(r"\n\.fion \.fi \{[^}]*display: block", kit):
        bad.append("KIT: %s must hide .fi and show it under .fion" % KIT)

    drawn = 0
    for rel in DOCS:
        classes, missing = markup(_read(ctx, rel))
        drawn += len(classes)
        for cls in missing:
            bad.append('MARKUP: %s draws the friend icon without the kit\'s .fi (class="%s")' % (rel, cls))
    if drawn < 3:
        bad.append("MARKUP: expected the friend icon in the Chat, People, person card and profile documents")

    newui = _read(ctx, NEWUI)
    if newui.count('SetClass("fion"') < 2 or '"SLFriendIcon"' not in newui:
        bad.append("LIVE: %s must put .fion on the documents it loads and on every document when SLFriendIcon changes" % NEWUI)

    av = _read(ctx, AVATAR)
    if '"SLFriendIcon"' not in av or "friendIconOn" not in av:
        bad.append("TAGS: %s must give the name tag rules SLFriendIcon (person.friendIconOn)" % AVATAR)
    if not re.search(r'setting_setup_signal_listener\(gSavedSettings, "SLFriendIcon",[^;]*invalidateNameTags', _read(ctx, CONTROL), re.S):
        bad.append("TAGS: %s must redraw the name tags when SLFriendIcon changes" % CONTROL)

    if "ssperson::hoverCardText(" not in _read(ctx, CARDS):
        bad.append("CARD: the avatar hover card must say Friend (ssperson::hoverCardText in %s)" % CARDS)

    xui = _read(ctx, XUI)
    if not re.search(r'<check_box[^>]*control_name="SLFriendIcon"[^>]*label="Mark friends with an icon"', xui, re.S):
        bad.append("ROW: %s needs the classic checkbox Mark friends with an icon (SLFriendIcon)" % XUI)
    try:
        rows = json.loads(_read(ctx, CATALOG) or "{}").get("controls", [])
    except ValueError:
        rows = []
    row = next((r for r in rows if r.get("binding") == "SLFriendIcon"), None)
    if not row:
        bad.append("ROW: Settings has no SLFriendIcon row (run scripts/ui/prefs_catalog.py)")
    elif (row.get("area"), row.get("tab"), row.get("group"), row.get("label")) != ("Interface", "General", "Accessibility", "Mark friends with an icon"):
        bad.append("ROW: SLFriendIcon must be Interface, General, Accessibility, 'Mark friends with an icon' (is %r)"
                   % ((row.get("area"), row.get("tab"), row.get("group"), row.get("label")),))
    return bad


def run(ctx, result):
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "off by default; kit switch .fion, every icon on .fi, live; name tags and hover card follow"
