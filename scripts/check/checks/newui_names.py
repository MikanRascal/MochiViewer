"""Native resident presentation has one display-name policy, not per-surface classic preferences."""
import json
import re
import xml.etree.ElementTree as ET
from pathlib import Path
NAME = "newui-names"
STAGE = "source"
DESCRIPTION = "native UI formats resident names only through its shared display-name helper"
GUARDS = "Username-only chat headers, radar overrides, divergent native resident name formats, and name lists or Settings losing the (username) option."
def run(ctx, result):
    root=Path(ctx.path("."))
    bad=[]
    for path in (root/"indra/newview").glob("ssnewui*.*"):
        if path.name=="ssnewuiavatarnames.h": continue
        code=re.sub(r"//[^\n]*|/\*.*?\*/", "",path.read_text(),flags=re.S)
        if re.search(r"\.(?:getUserName|getAccountName|getDisplayName|getCompleteName|getLegacyName)\s*\(|\.mUsername\b",code):
            bad.append(path.name+": direct resident-name formatting; use newuiAvatarName/Search/SortName")
    chat=(root/"indra/newview/ssnewuichat.cpp").read_text()
    people=(root/"indra/newview/ssnewuipeople.cpp").read_text()
    if 'e.name = it->second["name"]' in people: bad.append("Nearby must not override display names with radar's classic labels")
    for file in ("ssnewuichat.cpp","ssnewuichatcards.cpp","ssnewuipeople.cpp"):
        if "newuiAvatarName(" not in (root/"indra/newview"/file).read_text(): bad.append(file+": shared formatter not wired")
    if "UINewShowUsernames" not in chat or "newuiAvatarNameRevision" not in chat: bad.append("live name option/arrival refresh not wired")
    settings=ET.parse(root/"indra/newview/app_settings/settings.xml").getroot().find("map")
    children=list(settings)
    setting=None
    for i,node in enumerate(children[:-1]):
        if node.tag=="key" and node.text=="UINewShowUsernames": setting=children[i+1]
    values={} if setting is None else {list(setting)[i].text:list(setting)[i+1].text for i in range(0,len(setting)-1,2)}
    if values.get("Persist")!="1" or values.get("Value")!="0": bad.append("native username appendix must persist and default off")
    if "UINewShowUsernames" not in (root/"indra/newview/ssnewuimenus.cpp").read_text(): bad.append("native settings menu needs the shared option")
    # One option for every native name list: the shared reader, and the lists that format an LLAvatarName themselves.
    avatar=(root/"indra/newview/ssnewuiavatar.cpp").read_text()
    if not re.search(r'newuiAvatarName\(name,\s*ssnewui::newuiShowUsernames\(\)\)',avatar): bad.append("ssnewuiavatar.cpp: the shared reader must follow newuiShowUsernames()")
    # Display-name-only formatting is for surfaces that show the username apart or need a bare name
    # (person card, profile, world menu caption, group founder/removal words, sort keys); a list elsewhere
    # hard-wiring false (as the group member list once did) would ignore the option.
    bare_ok={"ssnewuiavatar.cpp","ssnewuiperson.cpp","ssnewuiprofile.cpp","ssnewuiworldmenu.cpp","ssnewuigroup.cpp"}
    for path in (root/"indra/newview").glob("ss*.cpp"):
        if path.name in bare_ok: continue
        if re.search(r"newuiAvatarName\([^()]*,\s*false\s*\)",path.read_text()):
            bad.append(path.name+": a name list must pass ssnewui::newuiShowUsernames(), not false (or join the allowlist with a reason)")
    group=(root/"indra/newview/ssnewuigroup.cpp").read_text()
    if "newuiAvatarName(av, mNamesWithUsernames)" not in group or "newuiShowUsernames() != mNamesWithUsernames" not in group:
        bad.append("ssnewuigroup.cpp: group member rows must follow the name-list option, live")
    # Settings has the row (the catalog is built from classic XUI: a visible checkbox, else the native row cannot commit).
    xui=(root/"indra/newview/skins/default/xui/en/panel_preferences_chat_im.xml").read_text()
    box=re.search(r'<check_box[^>]*control_name="UINewShowUsernames"[^>]*>',xui,re.S)
    if not box or 'visible="false"' in box.group(0): bad.append("panel_preferences_chat_im.xml needs a visible UINewShowUsernames checkbox")
    try:
        rows=json.loads((root/"design/prefs-impl/catalog.json").read_text()).get("controls",[])
    except ValueError:
        rows=[]
    row=next((r for r in rows if r.get("binding")=="UINewShowUsernames"),None)
    if not row or row.get("hidden"):
        bad.append("Settings has no UINewShowUsernames row (run scripts/ui/prefs_catalog.py)")
    elif (row.get("area"),row.get("tab"),row.get("group"))!=("Interface","Name tags","Name lists"):
        bad.append("UINewShowUsernames must be Interface > Name tags > Name lists (is %r)"%((row.get("area"),row.get("tab"),row.get("group")),))
    if '"UINewShowUsernames", "check_box"' not in (root/"indra/newview/ssnewuiprefscatalog.h").read_text():
        bad.append("ssnewuiprefscatalog.h lacks the UINewShowUsernames row (run scripts/ui/prefs_catalog.py)")
    for message in bad: result.fail(message)
    if not bad: result.summary="shared display-name policy, live updates, group members follow it, Settings row present"
