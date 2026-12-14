"""The new interface's cards top right and the bell (#703 task 14, board 2, decision 4, rules 9.3, 9.5, 9.7, 9.8).

Compiles scripts/check/test_newui_cards.cpp (indra/newview/ssnewuinoticequeue.h and the column's gaps in
indra/newview/ssnewuicolumn.h) with the host C++ compiler, plain and with -ffast-math (the Windows build is
/fp:fast), and runs it: at most three cards, oldest first, nothing shown moves for a newcomer; the rest in
the list; folding in place (group notices never); the bell counts cards only; answered cards stay gone;
actions in order of likelihood with Block, Mute and Report behind the more button; camera mode holds
them; a closed item's gap closes after a pause and never under the pointer; the column clear of a right
pin bar.

Source rules:
  REQUESTS  every request name ssnote::routeOf lists by name is a notification of notifications.xml with
            the type "notify" (offers are requests by their type): the list is the file's, not a guess.
  OBJECTS   an object's or a script's request (ssnote::routeOf's kObjectRequest, held to notifications.xml) is a
            card: a toast through take(), and what the script floater manager shows (an object's inventory offer,
            a page to open) through gSLScriptDialogCardHook -> SSNewUINotices::takeRequest; takesRequest tells
            the Chat panel to leave it out.
  TAKE      the controller takes Route::Card as a card (and Route::Note as a note), never a request,
            and asks SSNewUI::abandoned() first (a failed RmlUi host gives the classic toasts back).
  BELL      the status area's bell reads SSNewUINotices::bellCount and opens SSNewUINotices::toggleList;
            neither the status area nor the controller reads the classic chiclet or well counter.
  CAMERA    camera mode shows the cards held as a count (sscameraview.cpp reads bellCount).
  COLUMN    script dialogs share the column: ssnewui.cpp's placeScriptDialog asks
            SSNewUINotices::placeDialog; the column keeps clear of a right pin bar
            (SSNewUITools::rightBarDp reaches the controller's sync).
  HOLD      the RmlUi host closes a card's menu and the list (SSNewUINotices::closeMenus) when camera mode or
            Video Studio starts, before it hides the documents (their scrim would eat the first click after).
  NOTESPAN  the notes take their span from sscol::noteSpan (never under the column at the same top).
  DISMISS   a card's Dismiss leaves nothing pending: it cancels what the well's close left active, and a
            group notice's Dismiss closes its panel inline (an attachment not taken is declined).
  INSPECT   a group notice's Open shows the whole notice in its card (openNotice), never the classic
            notice; Done (as Dismiss) forgets it; Keep takes the attachment through the classic panel
            inline (respondInline) when it lives.
  FOCUS     nothing takes the keyboard: the controller never focuses an element and shows its document
            without focus.
  DIALOG    script dialogs are native cards (task 14b): the script floater manager asks
            gSLScriptDialogCardHook before any chiclet, well row or floater; the new interface sets the
            hook at start and clears it at stop and when its RmlUi host fails, handing the cards still
            unanswered back as classic floaters (releaseCards); takeDialog asks SSNewUI::abandoned();
            a dialog card answers through the notification once (the card goes before the response).
  IDENTITY  RmlUi keeps a data-for's elements by index: the dialog cards dragged out are their own array
            (floats, after the list row so they draw over it, stacked by z-index, not by order); the
            column's gaps hold while a dialog's text box has the keyboard (dialogTyping); a click acts
            only on the card it was pressed on (pressKey); ssnewui.cpp keeps a dialog's text box by its
            key (dialogField) through a press.
  ROOM      a dialog card enters the column only when it fits with the list row on the window
            (sscol::fits / ssnote::nextDialog); the others wait in the list as dialog rows; the column
            clips at the window (#citems), never the list row.
  TEXTBOX   llTextBox is a multi-line textarea held to ssnote::capText while typing; Shift+Enter a new
            line, Enter submits (ssnewui.cpp).
  MENU      a more menu's pick acts on the actions it opened with (menuActs), never a list built again.
  DRAGEND   a grip's drag ends when the viewer loses the focus or the input view the mouse.
  TIPS      a dialog button's whole label is its tooltip.
  DEAD      after the RmlUi host failed, the input view takes no press or key (SSNewUI::abandoned()).
  CAMERA    camera mode's count includes the held dialog cards (waitingCount).
  KEYBOARD  a dialog card that goes with its text box typing keeps its key (dropDialog) until ssnewui.cpp
            gives the keyboard back (the box blurred, setKeyboardFocus(nullptr)); a typing key whose
            keyboard went elsewhere, or whose Focus() did not take, is dropped (clearTyping).
  MENUZ     the more menu and its scrim stand above every floating card (z-index ssnote::kMenuZ;
            the floats restacked under kFloatZMax).
  MEASURE   a dialog card taller than its estimate leaves the column again on its first layout when it
            no longer fits (withdraw); a measured height queues the rows (waiting dialogs come in);
            a dialog too tall for an empty column never blocks the queue (emptyRoom).
  ADOPT     (final review B-I2, B-I3) the cards adopt the notification channel's stored toasts that are
            active, unanswered and route as Card (ssnote::adoptable, findToasts) once each time the
            interface becomes ready for them (ssnote::SweepGate): a start (host retry, GPU loss,
            UIRenderer off / on), login complete (the startup toast gone) and Do Not Disturb off.
  RAISE     (B-M3) an arrival does not pull the notices over an open place list, Menu or person card
            (it waits until they close); the notes keep off the open place list's span (sscol::clearOf).
  PERSON    (B-M4) a sender's click acts only on the card it was pressed on (pressedOn); the person card
            it opened closes when that card's key leaves the column.
  NOTELINK  (B-M5) a note's link acts only on the note its press went down on (noteDown / notePress).
  BOTTOM    (B-M6) the column keeps clear of the bottom bar's strip (bottomStripDp, sscol::maxHeight and
            the room an inset smaller).
  DOUBLE    (B-M7) a card's button acts on the notification its row showed at the press (pressId, read
            from the published rows in down) and a double click answers once (ssnote::DoubleGuard).
  OWNCLOSE  (in-game round 2) a card or dialog card the person answers or dismisses closes its place at
            once (sscol::Column::close own): perform and answerDialog mark it; only what the person did
            not cause holds its gap (rule 9.8).
  BACKLOG   (in-game round 2) the notices adopted at login, Do Not Disturb off or a host restart go
            straight to the list (addCard backlog from adopt), never onto the face.
  DISMISSALL (in-game round 2) the open list ends with a plain "Dismiss all" row (dismissAll()): it lets
            go every listed card that ssnote::sweepable allows, as the card's Dismiss; dialogs stay.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-cards"
STAGE = "source"
DESCRIPTION = "Cards top right and the bell: at most three, list, folding, bell counts cards only, gaps close after a pause; wired"
GUARDS = "A request shown as a card, a newcomer pushing a dialog down, a bell that counts notes or the classic well, a gap that closes under the pointer."

QUEUE = "indra/newview/ssnewuinoticequeue.h"
COLUMN = "indra/newview/ssnewuicolumn.h"
TEST = "scripts/check/test_newui_cards.cpp"
CONTROLLER = "indra/newview/ssnewuinotices.cpp"
STATUS = "indra/newview/ssnewuistatus.cpp"
CAMERA = "indra/newview/sscameraview.cpp"
NEWUI = "indra/newview/ssnewui.cpp"
NOTIFICATIONS = "indra/newview/skins/default/xui/en/notifications.xml"
HOST = "indra/newview/ssrmluihost.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def notification_types(ctx):
    out = {}
    for m in re.finditer(r"<notification\b([^>]*)>", _read(ctx, NOTIFICATIONS)):
        attrs = dict(re.findall(r'(\w+)="([^"]*)"', m.group(1)))
        if "name" in attrs:
            out[attrs["name"]] = attrs.get("type", "")
    return out


def source_rules(ctx):
    bad = []
    q = _code(_read(ctx, QUEUE))
    m = re.search(r"kRequest\[\]\s*=\s*\{([^}]*)\}", q)
    if not m:
        bad.append("REQUESTS: %s lists no request names (kRequest)" % QUEUE)
    else:
        types = notification_types(ctx)
        for name in re.findall(r'"([^"]+)"', m.group(1)):
            if name not in types:
                bad.append("REQUESTS: %s names %s, which notifications.xml does not have" % (QUEUE, name))
            elif types[name] != "notify":
                bad.append("REQUESTS: %s is a %s in notifications.xml; only notify requests are listed by name" % (name, types[name]))
    m = re.search(r"kObjectRequest\[\]\s*=\s*\{([^}]*)\}", q)
    if not m:
        bad.append("OBJECTS: %s lists no object requests (kObjectRequest)" % QUEUE)
    else:
        types = notification_types(ctx)
        for name in re.findall(r'"([^"]+)"', m.group(1)):
            if types.get(name) not in ("notify", "offer"):
                bad.append("OBJECTS: %s names %s, which is no notify or offer of notifications.xml" % (QUEUE, name))
    c = _code(_read(ctx, CONTROLLER))
    # An object's request the script floater manager shows (its inventory offer, a page to open) is a card
    # (the owner's ruling): the hook asks takeRequest for every kind, not only a script dialog.
    tr = c.split("bool SSNewUINotices::takeRequest(")[1].split("\n}\n")[0] if "bool SSNewUINotices::takeRequest(" in c else ""
    if "SSNewUI::abandoned()" not in tr or "Route::Card" not in tr or "addCard(" not in tr:
        bad.append("OBJECTS: takeRequest must ask SSNewUI::abandoned() and take only Route::Card (addCard)")
    tq = c.split("bool SSNewUINotices::takesRequest(")[1].split("\n}\n")[0] if "bool SSNewUINotices::takesRequest(" in c else ""
    if "Route::Card" not in tq:
        bad.append("OBJECTS: takesRequest must say whether a notification routes as a card while the cards run")
    nu0 = _code(_read(ctx, NEWUI))
    hook = nu0.split("bool takeScriptDialog(")[1].split("\n}\n")[0] if "bool takeScriptDialog(" in nu0 else ""
    if "takeRequest(" not in hook:
        bad.append("OBJECTS: %s takeScriptDialog must hand an object's other requests to SSNewUINotices::takeRequest" % NEWUI)
    sf0 = _code(_read(ctx, "indra/newview/llscriptfloater.cpp"))
    if re.search(r"OBJ_SCRIPT\s*==\s*obj_type\s*&&\s*gSLScriptDialogCardHook", sf0):
        bad.append("OBJECTS: llscriptfloater.cpp must ask gSLScriptDialogCardHook for every object kind (inventory offers, pages too)")
    if "Route::Card" not in c or "ssnote::routeOf(" not in c:
        bad.append("TAKE: %s must take Route::Card as a card through ssnote::routeOf" % CONTROLLER)
    take = c.split("SSNewUINotices::take(")[1] if "SSNewUINotices::take(" in c else ""
    if "SSNewUI::abandoned()" not in take.split("\n}\n")[0]:
        bad.append("TAKE: take() must ask SSNewUI::abandoned() (classic toasts after a host failure)")
    st = _code(_read(ctx, STATUS))
    if "SSNewUINotices::instance().bellCount()" not in st or "SSNewUINotices::instance().toggleList(" not in st:
        bad.append("BELL: %s must show SSNewUINotices::bellCount and open toggleList" % STATUS)
    for rel, text in ((STATUS, st), (CONTROLLER, c)):
        for word in ("chiclet", "Chiclet", "getWellButton", "getCounter", "getUnreadCount", "NotificationWell"):
            if word in text:
                bad.append("BELL: %s mentions %s (the bell counts cards only, never the classic well)" % (rel, word))
    if "SSNewUINotices::instance().waitingCount()" not in _code(_read(ctx, CAMERA)):
        bad.append("CAMERA: %s must show the held cards' count (rule 9.5)" % CAMERA)
    nu = _code(_read(ctx, NEWUI))
    place = nu.split("bool placeScriptDialog(")[1].split("\n}\n")[0] if "bool placeScriptDialog(" in nu else ""
    if "SSNewUINotices::instance().placeDialog(" not in place:
        bad.append("COLUMN: %s placeScriptDialog must put the dialog in the cards' column (SSNewUINotices::placeDialog)" % NEWUI)
    if "rightBarDp()" not in nu:
        bad.append("COLUMN: %s must hand the right pin bar's depth (SSNewUITools::rightBarDp) to the cards" % NEWUI)
    host = _code(_read(ctx, HOST))
    if "SSNewUINotices::instance().closeMenus()" not in host.split("suspend(true)")[0]:
        bad.append("HOLD: %s must close the cards' menu and list before an overlay mode hides the documents" % HOST)
    if "sscol::noteSpan(" not in c:
        bad.append("NOTESPAN: %s must place the notes through sscol::noteSpan" % CONTROLLER)
    dis = c.split("case Action::Dismiss:")[1].split("break;")[0] if "case Action::Dismiss:" in c else ""
    if "dismissNote(" in dis:  # (in-game round 2: the card's Dismiss and Dismiss all share dismissNote)
        dis = c.split("void dismissNote(")[1].split("\n}\n")[0] if "void dismissNote(" in c else ""
    if "LLNotifications::instance().cancel(" not in dis or "respondInline(" not in dis:
        bad.append("DISMISS: %s Dismiss must cancel what stays active and close a group notice inline" % CONTROLLER)
    ins = c.split("case Action::Inspect:")[1].split("return;")[0] if "case Action::Inspect:" in c else ""
    if "openNotice.insert(id)" not in ins or "inspect_toast" in ins:
        bad.append("INSPECT: %s Open must show the notice in its card, not the classic notice" % CONTROLLER)
    if "respondInline(LLUUID(id), true)" not in c:
        bad.append("INSPECT: %s Keep must take the attachment through the classic panel when it lives" % CONTROLLER)
    insp = _code(_read(ctx, "indra/newview/llinspect.cpp"))
    if "mHoldUntilHovered" not in insp.split("void LLInspect::draw()")[1].split("void LLInspect::onOpen")[0] if "void LLInspect::draw()" in insp else "":
        bad.append("INSPECT: llinspect.cpp draw() must not fade a held inspector")
    sf = _code(_read(ctx, "indra/newview/llscriptfloater.cpp"))
    add = sf.split("void LLScriptFloaterManager::onAddNotification(")[1].split("\n}\n")[0] if "void LLScriptFloaterManager::onAddNotification(" in sf else ""
    if "gSLScriptDialogCardHook(notification_id)" not in add or "mCards.insert(" not in add or \
            add.find("gSLScriptDialogCardHook(") > add.find("showClassic(") or "createChiclet" in add:
        bad.append("DIALOG: llscriptfloater.cpp onAddNotification must ask gSLScriptDialogCardHook before the chiclet, well row and floater")
    if not re.search(r"gSLScriptDialogCardHook\s*=\s*&takeScriptDialog", nu):
        bad.append("DIALOG: %s must set gSLScriptDialogCardHook while the new interface runs" % NEWUI)
    stop = nu.split("void SSNewUI::stop()")[1].split("\n}\n")[0] if "void SSNewUI::stop()" in nu else ""
    if not re.search(r"gSLScriptDialogCardHook\s*=\s*nullptr", stop) or "releaseCards()" not in stop:
        bad.append("DIALOG: SSNewUI::stop must clear gSLScriptDialogCardHook and hand the dialog cards back (releaseCards)")
    poison = host.split("void poison(")[1].split("\n    }\n")[0] if "void poison(" in host else ""
    if not re.search(r"gSLScriptDialogCardHook\s*=\s*nullptr", poison) or "releaseCards()" not in poison:
        bad.append("DIALOG: %s poison must clear gSLScriptDialogCardHook and hand the dialog cards back" % HOST)
    tk = c.split("bool SSNewUINotices::takeDialog(")[1].split("\n}\n")[0] if "bool SSNewUINotices::takeDialog(" in c else ""
    if "SSNewUI::abandoned()" not in tk:
        bad.append("DIALOG: takeDialog must ask SSNewUI::abandoned() (classic floaters after a host failure)")
    ans = c.split("void answerDialog(")[1].split("\n}\n")[0] if "void answerDialog(" in c else ""
    if "dropDialog(" not in ans or "->respond(" not in ans or ans.find("dropDialog(") > ans.find("->respond("):
        bad.append("DIALOG: answerDialog must drop the card before it answers the notification (once)")
    docs = _read(ctx, "indra/newview/ssnewuidocs.h")
    notices = docs.split("kNoticesRml")[1].split(")rml\"")[0] if "kNoticesRml" in docs else ""
    if 'data-for="c : floats"' not in notices or "z-index" not in notices.split('data-for="c : floats"')[-1].split(">")[0] + c:
        bad.append("IDENTITY: the dialog cards dragged out need their own array (floats) stacked by z-index")
    if 'id="floats"' not in notices or notices.find('id="floats"') < notices.find('id="nlist"'):
        bad.append("IDENTITY: #floats must come after the list row (#nlist), so a dropped card draws over it")
    if "dialogTyping(s)" not in c.split("s->col.tick(")[1].split(";")[0] if "s->col.tick(" in c else True:
        bad.append("IDENTITY: the column's gaps must hold while a dialog's text box has the keyboard (dialogTyping)")
    for fn in ("void dialogButton(", "void dialogClose(", "void dialogSubmit("):
        body = c.split(fn)[1].split("\n}\n")[0] if fn in c else ""
        if "pressedOn(" not in body:
            bad.append("IDENTITY: %s must act only on the card it was pressed on (pressedOn)" % fn.strip("( "))
    if "dialogField(" not in nu:
        bad.append("IDENTITY: %s must keep a dialog's text box by its key through a press (dialogField)" % NEWUI)
    tk2 = c.split("bool SSNewUINotices::takeDialog(")[1].split("\n}\n")[0] if "bool SSNewUINotices::takeDialog(" in c else ""
    if "ssnote::nextDialog(" not in c or "sscol::fits(" not in c + tk2:
        bad.append("ROOM: dialog cards must enter the column only when they fit (sscol::fits, ssnote::nextDialog)")
    if 'id="citems"' not in notices:
        bad.append("ROOM: the column's items must clip at the window (#citems) so the list row stays on it")
    if "<textarea" not in notices:
        bad.append("TEXTBOX: llTextBox's field must be a multi-line textarea")
    if "ssnote::capText(" not in c:
        bad.append("TEXTBOX: the text box must be held to ssnote::capText while typing")
    fk = nu.split("bool fieldKey(")[1].split("\n    }\n")[0] if "bool fieldKey(" in nu else ""
    if "ProcessTextInput('\\n')" not in fk:
        bad.append("TEXTBOX: Shift+Enter in a dialog's text box must type a new line (ssnewui.cpp fieldKey)")
    mp = c.split("void menuPick(")[1].split("\n}\n")[0] if "void menuPick(" in c else ""
    if "menuActs" not in mp or "dialogMenu(" in mp or "described(" in mp:
        bad.append("MENU: menuPick must act on the actions the menu opened with (menuActs)")
    fd = c.split("void followDrag(")[1].split("\n}\n")[0] if "void followDrag(" in c else ""
    if "getAppHasFocus()" not in fd or "onMouseCaptureLost" not in nu or "endDrag()" not in nu:
        bad.append("DRAGEND: a drag must end when the viewer loses the focus or the input view the mouse")
    if 'data-attr-title="b.label"' not in notices:
        bad.append("TIPS: a dialog button's label must be its tooltip")
    tr = nu.split("bool toRml(")[1].split("\n    }\n")[0] if "bool toRml(" in nu else ""
    pr = nu.split("bool press(")[1].split("\n    }\n")[0] if "bool press(" in nu else ""
    if "SSNewUI::abandoned()" not in tr or "SSNewUI::abandoned()" not in pr:
        bad.append("DEAD: the input view must take no press after the RmlUi host failed (SSNewUI::abandoned)")
    dd = c.split("void dropDialog(")[1].split("\n}\n")[0] if "void dropDialog(" in c else ""
    if "focusKey.clear()" in dd:
        bad.append("KEYBOARD: dropDialog must keep the typing key so ssnewui.cpp gives the keyboard back")
    ty = nu.split("SSNewUINotices::instance().typingKey(); !typing.empty()")[1].split("\n    }\n")[0] if "SSNewUINotices::instance().typingKey(); !typing.empty()" in nu else ""
    if not ("ssnewui::leaveField(" in ty or "->Blur()" in ty) or "setKeyboardFocus(nullptr)" not in ty or ty.count("clearTyping()") < 3:
        bad.append("KEYBOARD: ssnewui.cpp must give the keyboard back when a typing dialog goes and drop a stale typing key")
    if "z-index: %d" % 1000 not in notices.split("</style>")[0] or "ssnote::restack(" not in c:
        bad.append("MENUZ: #cscrim / #cmenu must stand above every floating card (z-index 1000; floats restacked)")
    sy = c.split("bool SSNewUINotices::sync(")[1] if "bool SSNewUINotices::sync(" in c else ""
    if "withdraw(" not in sy:
        bad.append("MEASURE: sync must send a dialog that no longer fits back to the list on its first layout (withdraw)")
    if "emptyRoom" not in c.split("void admitDialogs(")[1].split("\n}\n")[0] if "void admitDialogs(" in c else True:
        bad.append("MEASURE: admitDialogs must pass the empty column's room (a too-tall dialog never blocks the queue)")
    s3 = final_rules(ctx, c, notices)
    bad.extend(s3)
    for _ in re.findall(r"[>.]Focus\(", c):
        bad.append("FOCUS: %s focuses an element" % CONTROLLER)
    for show in re.findall(r"->Show\(([^)]*)\)", c):
        if "FocusFlag::None" not in show:
            bad.append("FOCUS: %s shows a document with focus (Show(%s))" % (CONTROLLER, show))
    return bad


def final_rules(ctx, c, notices):
    """Final review B fixes (F3)."""
    bad = []
    def body(sig):
        return c.split(sig)[1].split("\n}\n")[0] if sig in c else ""
    ad = body("bool adopt(")
    if "findToasts(" not in ad or "ssnote::adoptable(" not in ad or "Route::Card" not in c:
        bad.append("ADOPT: adopt() takes the channel's stored card-route toasts (findToasts, ssnote::adoptable)")
    sy = body("bool SSNewUINotices::sync(")
    if "sweep.due(" not in sy or "adopt(s)" not in sy:
        bad.append("ADOPT: sync adopts the stored cards each time it becomes ready (sweep.due, adopt)")
    rd = body("bool readyForCards(")
    for need in ("isDoNotDisturb()", "getStartUpToastShown()", "inWorld()", "SSNewUI::abandoned()"):
        if need not in rd:
            bad.append("ADOPT: readyForCards must ask %s (Do Not Disturb off, login complete, a live host)" % need)
    po = body("bool popoverOpen(")
    for need in ("SSNewUIPlace::instance().isOpen()", "SSNewUIMenus::instance().openPage()", "SSNewUIPerson::instance().isOpen()"):
        if need not in po:
            bad.append("RAISE: popoverOpen must ask %s" % need)
    raise_ = sy[sy.find("s->arrived &&"):]
    if not raise_ or "popoverOpen()" not in raise_.split("PullToFront")[0]:
        bad.append("RAISE: an arrival raises the notices only while no popover is open (popoverOpen)")
    if "sscol::clearOf(" not in sy:
        bad.append("RAISE: the notes keep off the open place list (sscol::clearOf)")
    se = body("void sender(")
    if "pressedOn(" not in se or "personKey" not in se:
        bad.append("PERSON: sender acts only on the card pressed on (pressedOn) and remembers the card (personKey)")
    fp = body("void followPerson(")
    if "SSNewUIPerson" not in fp or "person.close()" not in fp or "s->col.live(s->personKey)" not in fp or "reanchor(" not in fp \
            or "followPerson(s)" not in sy:
        bad.append("PERSON: the person card follows its sender's card by key and closes when it leaves the column (followPerson, each sync)")
    notes_row = notices[notices.find('<div id="notes">'):notices.find("</div></div>", notices.find('<div id="notes">'))]
    if 'data-event-mousedown="noteDown(n.key)"' not in notes_row:
        bad.append("NOTELINK: a note's press records its key (noteDown(n.key))")
    lk = c[c.find('BindEventCallback("link"'):c.find('BindEventCallback("act"')]
    if "notePress" not in lk:
        bad.append("NOTELINK: a note's link acts only on the note pressed on (notePress)")
    if "bottomStripDp()" not in c or "sscol::maxHeight(" not in sy:
        bad.append("BOTTOM: the column keeps clear of the bottom bar's strip (bottomStripDp, sscol::maxHeight)")
    dn = c[c.find('BindEventCallback("down"'):c.find('BindEventCallback("fieldFocus"')]
    if "pressId" not in dn or "pressAt" not in dn:
        bad.append("DOUBLE: a card's press records the notification its row shows (pressId) and when (pressAt)")
    ac = body("void act(")
    if "pressId" not in ac or "dbl.allow(" not in ac:
        bad.append("DOUBLE: act answers the notification shown at the press (pressId), once per double click (dbl.allow)")
    pf = body("void perform(")
    if "ownGone" not in pf:
        bad.append("OWNCLOSE: perform marks a card the person answered or dismissed (ownGone)")
    pc = body("void publishCards(")
    if "s->col.close(key, now, s->ownGone.count(key)" not in pc:
        bad.append("OWNCLOSE: publishCards closes the person's own card at once (col.close own)")
    ad2 = body("void answerDialog(")
    if "dropDialog(s, key, true)" not in ad2:
        bad.append("OWNCLOSE: answerDialog drops the dialog card as the person's own close (dropDialog own)")
    if "addCard(s, n, true)" not in ad:
        bad.append("BACKLOG: adopt() puts the stored notices in the list (addCard backlog)")
    da = body("void dismissAll(")
    if "ssnote::sweepable(" not in da or "cards.listed()" not in da or "dismissNote(" not in da:
        bad.append("DISMISSALL: dismissAll lets go the listed cards ssnote::sweepable allows, as Dismiss (dismissNote)")
    lst = notices[notices.find('<div id="nlist"'):notices.find('<div id="floats">')]
    if 'data-event-click="dismissAll()"' not in lst or "nlall" not in lst:
        bad.append("DISMISSALL: the open list ends with a plain Dismiss all row (nlall, dismissAll())")
    return bad


def run(ctx, result):
    for rel in (QUEUE, COLUMN, TEST):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the cards' tests not run")
    else:
        for extra in ([], ["-ffast-math"]):  # the Windows build is /fp:fast
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_cards")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview")]
                                   + extra + [ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed:\n" + c.stdout + c.stderr)
                    return
                r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
                if r.returncode:
                    result.fail(r.stdout + r.stderr)
                    return
        tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("tests pass; " if tested else "") + "requests from notifications.xml, bell, camera count, column wired"
