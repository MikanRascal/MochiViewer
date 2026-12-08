"""One way to write a window (#703, window framework stage 2b, design 5.3).

A converted window keeps what its document binds in a view struct in its own RmlUi-only header, with one bind()
that the controller and the lab both call, and its document sends one event. The lab then draws the window from
the same variables the viewer fills, so the two cannot drift apart.

Source rules, for each window in WINDOWS:
  VIEW   the view header has the bind() and exactly one event callback, the window's event; it includes no
         viewer header (RmlUi, the std library and the std-only rules headers only).
  DOC    every data-event in the window's document calls the window's event: ev('name', ...).
  CTRL   the controller binds through the header's bind(), and binds nothing and registers no event of its own.
  TABLE  the controller handles its events in an event table (ssparts::Events, filled by on("name", ...)), with no
         if-chain dispatcher of its own.
  EVENTS every name the document sends has a handler in the window's controller, and every handler is sent by the
         document (a mistyped or a stale name fails here, not silently at run time).
  LAB    the lab binds the window's model through the same bind().
"""
import re

from checks import _newui

NAME = "newui-views"
STAGE = "source"
DESCRIPTION = "Converted windows: one view struct and bind() shared by the controller and the lab, one document event"
GUARDS = "A window binding a variable or an event outside its view header; the lab's copy of a model drifting from the viewer's."

DOCS = _newui.DOCS
LAB = "indra/rmluilab/rmluilab_newui.cpp"

# name, view header, namespace, event, document constant, model, controller, the controller's class[, the documents'
# header when not ssnewuiwindowdocs.h]
WINDOWS = [
    ("People", "indra/newview/ssnewuipeopleview.h", "sspeople", "plev", "kPeopleRml", "people",
     "indra/newview/ssnewuipeople.cpp", "PeopleWindow"),
    ("Inventory", "indra/newview/ssnewuiinventoryview.h", "ssinv", "inev", "kInventoryRml", "inv",
     "indra/newview/ssnewuiinventory.cpp", "InventoryWindow"),
    ("Appearance", "indra/newview/ssnewuioutfitsview.h", "ssoutfits", "ofev", "kOutfitsRml", "outfits",
     "indra/newview/ssnewuioutfits.cpp", "OutfitsWindow"),
    ("Edit outfit", "indra/newview/ssnewuioutfitsview.h", "ssoutfits", "oeev", "kOutfitEditorRml", "outfitedit",
     "indra/newview/ssnewuioutfits.cpp", "OutfitEditorWindow"),
    ("Conversations", "indra/newview/ssnewuichatview.h", "sschat", "chev", "kChatRml", "chat",
     "indra/newview/ssnewuichat.cpp", "ChatWindow"),
    ("Profile", "indra/newview/ssnewuiprofileview.h", "ssprofile", "pev", "kProfileRml", "profile",
     "indra/newview/ssnewuiprofile.cpp", "ProfileWindow", "indra/newview/ssnewuiprofiledocs.h"),
    ("Animation", "indra/newview/ssnewuipreviewview.h", "sspreview", "pvev", "kAnimRml", "anim",
     "indra/newview/ssnewuipreviews.cpp", "AnimWindow", "indra/newview/ssnewuipreviewdocs.h"),
    ("Sound", "indra/newview/ssnewuipreviewview.h", "sspreview", "pvev", "kSoundRml", "sound",
     "indra/newview/ssnewuipreviews.cpp", "SoundWindow", "indra/newview/ssnewuipreviewdocs.h"),
    ("Gesture", "indra/newview/ssnewuipreviewview.h", "sspreview", "pvev", "kGestureRml", "gesture",
     "indra/newview/ssnewuipreviews.cpp", "GestureWindow", "indra/newview/ssnewuipreviewdocs.h"),
    ("Image", "indra/newview/ssnewuiimagepreviewview.h", "ssimage", "ipev", "kImagePreviewRml", "imgprev",
     "indra/newview/ssnewuiimagepreview.cpp", "ImageWindow", "indra/newview/ssnewuiimagepreviewdocs.h"),
    ("Group", "indra/newview/ssnewuigroupview.h", "ssgroupv", "grev", "kGroupRml", "group",
     "indra/newview/ssnewuigroup.cpp", "GroupWindow", "indra/newview/ssnewuigroupdocs.h"),
]


# every converted window's event (a header may bind more than one window)
OWN_EVENTS = [w[3] for w in WINDOWS]

# ss headers that reach into the viewer (not allowed in a view header)
VIEWER_SIDE = ("ssnewuiwindow.h", "ssnewuiperson.h", "ssnewuiavatar.h", "ssnewuimenus.h", "ssnewui.h")


def _bind_body(text, cls):
    """The bind() override of the controller's class `cls`: its body (None without one)."""
    body = _newui.class_body(text, cls)
    m = re.search(r"bool\s+bind\s*\(\s*Rml::DataModelConstructor\s*&\s*\w+\s*\)\s*override", body)
    return _newui.block(body, m.end()) if m else None


def window_rules(ctx, w):
    name, header, ns, ev, const, model, ctrl, cls = w[:8]
    docs = w[8] if len(w) > 8 else DOCS
    bad = []
    view = _newui.code(_newui.read(ctx, header))
    if not view:
        return ["%s VIEW: %s is missing" % (name, header)]
    if not re.search(r"(?:inline|template\s*<[^>]*>)\s+bool\s+bind\s*\(\s*Rml::DataModelConstructor\s*&", view):
        bad.append("%s VIEW: %s has no bind(Rml::DataModelConstructor&, ...)" % (name, header))
    events = re.findall(r"(?:BindEventCallback|ssparts::bindEvent)\s*\(\s*(?:\w+\s*,\s*)?\"(\w+)\"", view)
    if events.count(ev) != 1 or any(e not in OWN_EVENTS for e in events):
        bad.append("%s VIEW: one event, %s, expected; found %s" % (name, ev, events or "none"))
    for inc in re.findall(r"#include\s+[\"<]([^\">]+)[\">]", view):
        if not (inc.startswith("RmlUi/") or "." not in inc or re.fullmatch(r"ssnewui\w+\.h", inc)):
            bad.append("%s VIEW: %s includes %s (RmlUi, std and std-only rules headers only)" % (name, header, inc))
        elif inc in VIEWER_SIDE:
            bad.append("%s VIEW: %s includes the viewer side (%s)" % (name, header, inc))
    rml = _newui.rml(_newui.read(ctx, docs), const)
    if not rml:
        bad.append("%s DOC: %s not found" % (name, const))
    else:
        for attr, call in re.findall(r"data-event-(\w+)=\"([^\"]*)\"", rml):
            if not call.startswith(ev + "('"):
                bad.append("%s DOC: data-event-%s=\"%s\" does not call %s('...')" % (name, attr, call, ev))
    code = _newui.code(_newui.read(ctx, ctrl))
    body = _bind_body(code, cls)
    if body is None:
        bad.append("%s CTRL: %s has no %s::bind() override" % (name, ctrl, cls))
    else:
        if (ns + "::bind(") not in body:
            bad.append("%s CTRL: bind() does not call %s::bind" % (name, ns))
        for own in ("BindEventCallback", ".Bind(", "RegisterStruct", "RegisterArray"):
            if own in body:
                bad.append("%s CTRL: bind() still calls %s itself" % (name, own))
    cls_code = _newui.class_body(code, cls)
    if "ssparts::Events" not in code or "mEvents.dispatcher()" not in (body or ""):  # (the table may be a base class's)
        bad.append("%s TABLE: %s has no event table (ssparts::Events, its dispatcher() to bind)" % (name, cls))
    if _newui.on_event(cls_code):
        bad.append("%s TABLE: %s still dispatches in an onEvent if-chain" % (name, cls))
    if rml and body is not None:
        sent, handled = _newui.sent_events(rml, ev), _newui.handled_events(_newui.class_body(code, cls))
        for n in sorted(sent - handled):
            bad.append("%s EVENTS: the document sends %s('%s'), which %s does not handle" % (name, ev, n, cls))
        for n in sorted(handled - sent):
            bad.append("%s EVENTS: %s handles '%s', which the document never sends" % (name, cls, n))
    lab = _newui.code(_newui.read(ctx, LAB))
    a = lab.find("CreateDataModel(\"%s\")" % model)
    if a < 0 and (ns + "::bind(") in lab:
        pass  # (a model created by a variable name, as the previews' are: its bind is the shared one)
    elif a < 0:
        bad.append("%s LAB: no \"%s\" model in the lab" % (name, model))
    else:
        b = lab.find("CreateDataModel(", a + 1)
        if (ns + "::bind(") not in lab[a:b if b > a else len(lab)]:
            bad.append("%s LAB: the lab's \"%s\" model is not bound through %s::bind" % (name, model, ns))
    return bad


def run(ctx, result):
    bad = []
    for w in WINDOWS:
        bad += window_rules(ctx, w)
    for x in bad:
        result.fail(x)
    if not bad:
        result.summary = "%s: one view struct, one bind() in viewer and lab, one event" % ", ".join(w[0] for w in WINDOWS)
