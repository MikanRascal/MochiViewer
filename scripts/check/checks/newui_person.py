"""The person card and the person menu behind a name (#703, task 20, board 8, decision 7, rules 7.9
and 8.4): indra/newview/ssnewuipersoncard.h.

Compiles scripts/check/test_newui_person.cpp with the host C++ compiler (plain and -ffast-math) and
runs it: the card's face in order of likelihood (Message filled, Profile, Offer teleport, Pay), Add
friend for someone who is not a friend, a friend's three permissions, the rest behind the more button
with Remove friend, Block and Report as the last group; the right-click menu of board 8; Block and
Remove friend in the bad colour, Report not; nothing harmful on a face; RLVa's @shownames as the
classic nearby menu; the name, user name, picture and friend mark shown; the card, menu and submenu
kept inside the screen.

Source rules:
  ROUTE    the controller (ssnewuiperson.cpp) takes its rows and their order from ssperson and runs
           them through the viewer's own functions (LLAvatarActions, SLAvatarActions); People runs its
           person actions through the same function (SSNewUIPerson::run).
  ASK      Remove friend asks first (LLAvatarActions::removeFriendDialog), as classic.
  RLV      the controller asks RlvActions::canShowName and shows RlvStrings::getAnonym; @sendim
           (canStartIM), @pay (canPayAvatar), @share (canGiveInventory) and @showloc / @tplure grey
           their rows; a hidden name's teleport offer and request go out with the name hidden
           (RlvActions::setShowName), as the classic nearby menu sends them.
  BAD      the menu rows draw .bad from the row's flag (the kit's bad colour), the separator before
           the last group from its flag.
  FOCUS    the card never takes the keyboard: its document shows without focus and the controller
           focuses nothing; the input view keeps a typing field focused across a press on the card.
  HANDLES  a name opens the card: People's rows (ssnewuipeople.cpp) and a notification card's sender
           (ssnewuinotices.cpp).
  INPUT    the input view hit-tests the card (SSNewUIPerson::ownsDocument), keeps a right press on
           it, closes it on a press elsewhere, and Esc closes it (SSNewUIPerson::handleKey).
  DISK     the chat history check (LLLogChat::isTranscriptExist: it reads the disk) runs when the card
           opens (show()), never in the 4 Hz refresh.
  STRINGS  every NewUIPerson* string the controller uses is in strings.xml.
  ANONYM   (final review B-M2) one @shownames anonym per person on every surface: resolved by id
           (SSNewUIPerson::anonym: the name cache's display name, RlvStrings::getAnonym of it); the
           notices and People never hash a message's or a payload's name, nor show a literal "Resident".
"""
import os
import re

from checks import _newui
import shutil
import subprocess
import tempfile

NAME = "newui-person"
STAGE = "source"
DESCRIPTION = "person card and menu: rows per relation, harm last and red, RLVa, placement tested; routing, input"
GUARDS = ("Block or Report on a card's face, Block not red or not last, a card that takes the keyboard, a hidden "
          "name revealed under RLVa, or the card's and People's actions drifting apart.")

HEADER = "indra/newview/ssnewuipersoncard.h"
TEST = "scripts/check/test_newui_person.cpp"
CONTROLLER = "indra/newview/ssnewuiperson.cpp"
DOCS = "indra/newview/ssnewuipersondocs.h"
INPUT = "indra/newview/ssnewui.cpp"
STRINGS = "indra/newview/skins/default/xui/en/strings.xml"
HANDLES = {
    "indra/newview/ssnewuipeople.cpp": "People's rows",
    "indra/newview/ssnewuinotices.cpp": "a notification card's sender",
}


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def _body(code, signature):
    at = code.find(signature)
    start = code.find("{", at) if at >= 0 else -1
    depth = 0
    for i in range(max(start, 0), len(code)):
        depth += code[i] == "{"
        depth -= code[i] == "}"
        if start >= 0 and depth == 0 and i > start:
            return code[start:i + 1]
    return ""


def source_rules(ctx):
    bad = []
    c = _code(_read(ctx, CONTROLLER))
    if not c:
        return ["ROUTE: %s is missing" % CONTROLLER]
    if '#include "ssnewuipersoncard.h"' not in c:
        bad.append("ROUTE: %s must include ssnewuipersoncard.h" % CONTROLLER)
    for fn in ("ssperson::card(", "ssperson::menu(", "ssperson::moreMenu(", "ssperson::placeCard(", "ssperson::placeMenu(",
               "ssperson::placeBeside(", "ssperson::shown("):
        if fn not in c:
            bad.append("ROUTE: %s does not use %s" % (CONTROLLER, fn))
    for fn in ("LLAvatarActions::startIM(", "LLAvatarActions::showProfile(", "LLAvatarActions::offerTeleport(",
               "LLAvatarActions::pay(", "LLAvatarActions::toggleBlock(", "SLAvatarActions::reportAbuse(",
               "LLAvatarActions::requestFriendshipDialog(", "LLAvatarActions::toggleFriendPermission("):
        if fn not in c:
            bad.append("ROUTE: %s must run its actions through %s" % (CONTROLLER, fn))
    if "LLAvatarActions::removeFriendDialog(" not in c or "LLAvatarActions::removeFriend(" in c:
        bad.append("ASK: Remove friend must ask first (LLAvatarActions::removeFriendDialog), as classic")
    if "SSNewUIPerson::run(" not in _code(_read(ctx, "indra/newview/ssnewuipeople.cpp")):
        bad.append("ROUTE: ssnewuipeople.cpp must run its person actions through SSNewUIPerson::run (one action code)")
    for need, why in (("RlvActions::canShowName(", "@shownames"), ("RlvStrings::getAnonym(", "the anonym"),
                      ("RlvActions::canStartIM(", "@sendim / @startim"), ("RlvActions::canPayAvatar(", "@pay"),
                      ("RlvActions::canGiveInventory(", "@share"), ("RLV_BHVR_TPLURE", "@tplure under @showloc"),
                      ("RlvActions::setShowName(", "a hidden name's teleport offer / request")):
        if need not in c:
            bad.append("RLV: %s must use %s (%s)" % (CONTROLLER, need, why))
    if re.search(r"\bFocus\s*\(|setKeyboardFocus\s*\(", c):
        bad.append("FOCUS: %s must not focus an element or take the keyboard" % CONTROLLER)
    for show in re.findall(r"->Show\(([^)]*)\)", c):
        if "FocusFlag::None" not in show:
            bad.append("FOCUS: %s shows a document with focus (Show(%s)); use Rml::FocusFlag::None" % (CONTROLLER, show))
    for path, what in sorted(HANDLES.items()):
        if "SSNewUIPerson::instance()." not in _code(_read(ctx, path)):
            bad.append("HANDLES: %s must open the person card (%s)" % (path, what))
    inp = _code(_read(ctx, INPUT))
    for need, why in (("SSNewUIPerson::instance().ownsDocument(", "hit-test the card's document"),
                      ("SSNewUIPerson::instance().handleKey(", "give Esc to the card"),
                      ("closePersonUnless(", "close the card on a press elsewhere"),
                      ("SSNewUIPerson::instance().start(", "start the card"),
                      ("SSNewUIPerson::instance().sync(", "sync the card")):
        if need not in inp:
            bad.append("INPUT: %s must %s (%s)" % (INPUT, why, need))
    for fn in ("ssperson::Facts factsOf(", "void refresh(State* s)\n{", "void refreshRows(State* s)\n{"):
        if "isTranscriptExist(" in _body(c, fn):
            bad.append("DISK: %s runs LLLogChat::isTranscriptExist in %s (4 times a second); check it once in show()" % (CONTROLLER, fn.split("(")[0]))
    if "isTranscriptExist(" not in _body(c, "void show(State* s)"):
        bad.append("DISK: %s must check the chat history once when the card opens (show())" % CONTROLLER)
    docs = _read(ctx, DOCS)
    if "kPersonRml" not in docs:
        bad.append("ROUTE: %s has no kPersonRml" % DOCS)
    else:
        if docs.count('data-class-bad="m.bad"') < 1:
            bad.append("BAD: the person menu's rows must take .bad from the row (Block, Remove friend in the bad colour)")
        if 'data-if="m.sep"' not in docs:
            bad.append("BAD: the person menu must draw the separator before its last group")
        if "NewUI_Friend_Icon" not in docs or "$friend" not in docs:
            bad.append("FRIEND: a friend's name on the card is the friend colour, with the friend icon while SLFriendIcon is on (NewUI_Friend_Icon, $friend)")
        if re.search(r"#[0-9a-fA-F]{6}", docs):
            bad.append("KIT: %s uses a colour literal; use the kit's tokens" % DOCS)
    bad += fix_round_1(ctx, c, inp)
    bad += fix_round_2(ctx, c, inp)
    strings = set(re.findall(r'<string name="(NewUIPerson\w*)"', _read(ctx, STRINGS)))
    for name in sorted(set(re.findall(r'"(NewUIPerson\w*)"', _read(ctx, CONTROLLER)))):
        if name not in strings:
            bad.append("STRINGS: %s uses %s, which is not in strings.xml" % (CONTROLLER, name))
    return bad


def fix_round_1(ctx, c, inp):
    """Review of 247fb71bfc (task 20, fix round 1)."""
    bad = []
    people = _code(_read(ctx, "indra/newview/ssnewuipeople.cpp"))
    press = _newui.handler(_newui.window(ctx, "indra/newview/ssnewuipeople.cpp", "PeopleWindow"), "press")
    if "closeMenu();" not in press:
        bad.append("STALE: People's press must close People's own menu before the person card or menu opens")
    # (decision 26: People's menu is the window's context menu; it captures who it was opened for when it opens)
    opened = _body(people, "void openMenuAt(float x, float y)")
    if "mMenuFor" not in opened or "entryOf(who)" not in opened:
        bad.append("STALE: People's menu must act on the person it was opened for (mMenuFor), never on the current selection")
    if "!SSNewUIPerson::instance().openMenu(sel->id, e, rlv)" not in press or "openMenu(&e)" not in press:
        bad.append("FALLBACK: People falls back to its own menu when the person menu cannot open")
    # (task 21: People has no Pay button or row: Pay is the card's, greyed there by RlvActions::canPayAvatar)
    if "SSNewUIPerson::run(id, who, listKind())" not in people:  # (round 2: the list kind replaced the flag)
        bad.append("RLVCHECK: People runs its person actions with its list kind (SSNewUIPerson::run(id, who, listKind()))")
    notices = _code(_read(ctx, "indra/newview/ssnewuinotices.cpp"))
    if "!SSNewUIPerson::instance().openCard(" not in notices:
        bad.append("FALLBACK: a notification sender opens the classic profile when the card cannot open")
    if "void perform(State* s, ssperson::Item item)" not in c:
        bad.append("SUBPICK: perform takes its row by value (closeAll clears the rows it came from)")
    if "ssperson::freeze(" not in c:
        bad.append("FROZEN: an open menu keeps its rows (ssperson::freeze)")
    if "GetDimensions()" not in _body(c, "bool SSNewUIPerson::sync()") or "anchorEl" not in c:
        bad.append("RESIZE: the card follows the window's size and its anchor (closed when the anchor goes)")
    if "ssperson::PermGuard" not in c or '"AlertModal"' not in c:
        bad.append("PERM: repeat toggles are ignored while a switch's question is open or within a double click")
    if "ssperson::away(" not in c or "RenderFarClip" not in c:
        bad.append("AWAY: unknown altitude reads 'over <draw distance> m' (the radar's rule)")
    if "ssperson::presenceDot(" not in c:
        bad.append("DOT: presence through ssperson::presenceDot (no offline ring while they are here)")
    if "ssperson::allowed(" not in _body(c, "bool SSNewUIPerson::run("):  # (round 2: per list kind)
        bad.append("RLV: run() refuses under @shownames what classic does not offer in that list (ssperson::allowed)")
    if "ssperson::allowText(" not in c:
        bad.append("ALLOW: the allow line through ssperson::allowText")
    if "SSNewUINotices::instance().note(" not in c or "NewUIPersonBlockedNote" not in c or "NewUIPersonUndo" not in c:
        bad.append("NOTE: after Block a note says so and offers Undo (decision 7)")
    if "ssperson::overlaps(" not in c or "SSNewUIPerson::instance().overlaps(" not in inp:
        bad.append("OVERLAY: the classic map hides only where the card or a menu covers it")
    if "SSNewUIPerson::instance().isOpen() // #703 task 20: the person card or menu (over People's map)" in inp:
        bad.append("OVERLAY: the classic map must not hide whenever the card is open")
    if "LLModalDialog::anyShown()" not in _body(inp, "void closePersonUnless("):
        bad.append("MODAL: a press on a modal dialog (a switch's question) does not close the card")
    if "personPressAt" not in _body(inp, "bool handleDoubleClick("):
        bad.append("DOUBLE: a double click whose first click acted on the card never reaches the world")
    if "SSNewUINotices::instance().ownsDocument(hover->GetOwnerDocument())" not in _body(inp, "bool personRightPress(") \
            or "personRightPress(x, y, mask)" not in _body(inp, "bool handleRightMouseDown("):
        bad.append("CARDS: a right press anywhere on a notification card stays on it (rule 7.13)")
    return bad


def fix_round_2(ctx, c, inp):
    """Re-review of a8900b6f4e (task 20, fix round 2)."""
    bad = []
    people = _code(_read(ctx, "indra/newview/ssnewuipeople.cpp"))
    docs = _read(ctx, "indra/newview/ssnewuiwindowdocs.h")
    if "ssperson::allowed(" not in _body(c, "bool SSNewUIPerson::run(") or "ssperson::runsHidden(" in _body(c, "bool SSNewUIPerson::run("):
        bad.append("SILENT: run() refuses by ssperson::allowed (per list kind), the same rule that greys the rows")
    if "ssperson::List::Radar" not in people or "greyRefused(" not in _body(people, "std::vector<SSNewUIItem> menuItems() const") \
            or "SSNewUIPerson::allowed(" not in _body(people, "void greyRefused("):
        bad.append("SILENT: People's Nearby is the radar list kind, and its menu greys what run() refuses")
    # (task 21: no IM button on the rows, and Block is the person menu's / card's, where it says Block or
    # Unblock explicitly: newui-person's own tests)
    rb = _body(c, "bool SSNewUIPerson::run(")
    if 'id == "unblock"' not in rb or "isBlocked(who)" not in rb:
        bad.append("BLOCK: run() blocks or unblocks explicitly, as the row said")
    if "ssperson::mapDrawn(" not in _body(inp, "bool personOverClassicMap()"):
        bad.append("MAP: a minimised window's or a folded tab's map does not count (ssperson::mapDrawn)")
    pdocs = _read(ctx, DOCS)
    if 'data-event-dblclick="permDouble(it_index)"' not in pdocs or "permGuard.doubled(" not in c:
        bad.append("PERM: the double-toggle guard keys on the switch's dblclick, not a timer")
    if "addFriendOn" not in c or "wideOn" not in pdocs:
        bad.append("FRIEND: Add friend greys where friendship needs a name RLVa hides")
    return bad


def anonym_rules(ctx):
    """Final review B-M2: the same anonym everywhere."""
    bad = []
    c = _code(_read(ctx, CONTROLLER))
    an = _body(c, "std::string SSNewUIPerson::anonym(")
    if "LLAvatarNameCache::get(" not in an or "RlvStrings::getAnonym(av)" not in an:
        bad.append("ANONYM: SSNewUIPerson::anonym resolves by id (LLAvatarNameCache, RlvStrings::getAnonym(av))")
    for rel in ("indra/newview/ssnewuinotices.cpp", "indra/newview/ssnewuipeople.cpp"):
        code = _code(_read(ctx, rel))
        if "RlvStrings::getAnonym(" in code:
            bad.append("ANONYM: %s calls RlvStrings::getAnonym itself (use SSNewUIPerson::anonym(id))" % rel)
        if '"Resident"' in code:
            bad.append("ANONYM: %s shows a literal \"Resident\" for a hidden name (SSNewUIPerson::anonym(id))" % rel)
        if "SSNewUIPerson::anonym(" not in code:
            bad.append("ANONYM: %s must show hidden names through SSNewUIPerson::anonym(id)" % rel)
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: person card tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for flags in ([], ["-ffast-math"]):
                exe = os.path.join(tmp, "test_newui_person" + ("_fm" if flags else ""))
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags + ["-I" + ctx.path("indra/newview"),
                                    ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed%s:\n" % (" (fast-math)" if flags else "") + c.stdout + c.stderr)
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail(("fast-math: " if flags else "") + r.stdout + r.stderr)
                    return
            tested = True
    bad = source_rules(ctx) + anonym_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("tests pass (plain and fast-math), " if tested else "") + "the card and menu routed through ssperson, RLVa, input wired"
