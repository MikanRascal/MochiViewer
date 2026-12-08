"""The new interface's Chat panel to boards 7a-7c (#703, decision 6; the maintainer's conversations window).

Compiles scripts/check/test_newui_chatpanel.cpp with the host C++ compiler, with and without -ffast-math, and
runs it: the column collapsed / expanded by its handle (a click, a drag past 120 dp, the width kept), its marks
and tooltip captions, the picture's stand-in, the log's selected lines as copied text, the emoji search,
Contacts' order (friends online, groups with "Show N more", friends offline folded, "Search all residents…").

Source rules:
  WIRE     ssnewuichat.cpp decides through ssnewuichatpanel.h (afterHandle, contactRows, emojiSearch, copyText),
           opens a friend's person menu from Contacts (SSNewUIPerson, ssperson::List::Contacts), reads the classic
           emoji dictionary and its recently used list, copies to the clipboard, says "Message nearby", and puts the
           conversation's actions in the panel's where-it-lives menu (whereRows).
  DOC      the chat document has the column's handle, the rows' tooltip, Contacts, the emoji picker and the bound
           placeholder; no ">>" toggle, no Send button, no "New conversation" picker, no header buttons.
  KIT      a placeholder is muted (input.bare:placeholder-shown).
  FRAME    the window framework puts a panel's whereRows above its where-it-lives rows.
  NOTICES  a group notice stays a card while the new interface's cards run (not a request in the chat log).
  REQUEST  an object's or a script's request is a card while the cards run (sschat::requestInChat), a person's
           stays in the chat; a request's answers never clip; a disabled one does nothing.
  SETTINGS UINewChatColumnWidth is a per-account F32.
  PICTURES Contacts' pictures are the rows in view and a margin (sschat::contactPictureRows), not the first 48.
  KEYS     Tab / Shift+Tab in the line walk the conversations as camera mode's chat line does (sschatfeed::lineKey,
           the ring from this list through sschatfeed::targetsOf / step; a name to complete first), Esc on its
           empty line goes back to nearby chat; Ctrl / Alt + Tab are not the line's (cycling the windows).
  DRAFT    what was typed stays with its conversation (sschatfeed::Drafts through moveLine: a pick, Tab, the
           conversation gone, its id changed), and a typing notice for the one left stops.
"""
import os
import re

from checks import _newui
import shutil
import subprocess
import tempfile

NAME = "newui-chatpanel"
STAGE = "source"
DESCRIPTION = "Chat panel (boards 7a-7c): column, marks, selection copy, emoji search, Contacts order tested; document and wiring"
GUARDS = "A chat column unlike the boards, Contacts missing, a log that cannot be copied, group notices doubled into the chat."

HEADER = "indra/newview/ssnewuichatpanel.h"
TEST = "scripts/check/test_newui_chatpanel.cpp"
CHAT = "indra/newview/ssnewuichat.cpp"
DOCS = "indra/newview/ssnewuiwindowdocs.h"
KIT = "indra/newview/ssnewuikitstyle.cpp"
FRAME = "indra/newview/ssnewuiwindow.cpp"
SETTINGS = "indra/newview/app_settings/settings_per_account.xml"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    chat = _read(ctx, CHAT)
    # the owner, 2026-11-30: a right click on a message opens the person's (or object's) menu only over a name: the
    # sender's name, picture or object icon, or a name link in the text; nowhere else on the line
    menu = _newui.handler(_newui.window(ctx, CHAT, "ChatWindow"), "messageMenu")
    if "onName(" not in menu or 'onName(event, { "from", "avatar", "oico" })' not in menu:
        bad.append("NAMES: messageMenu opens a person's menu only over their name, picture or icon (onName)")
    for needle in ("sschat::afterHandle(", "sschat::contactRows(", "sschat::emojiSearch(", "sschat::copyText(",
                   "openMenu(id, event, ssperson::List::Contacts)", "LLFloaterEmojiPicker::getRecentlyUsed()",
                   "LLFloaterEmojiPicker::onEmojiUsed(", "LLClipboard::instance().copyToClipboard(", "whereRows() override",
                   '"Message nearby"', 'getName()=="GroupNotice" && SSNewUINotices::instance().active()'):
        if needle not in chat:
            bad.append("WIRE: %s lacks %s" % (CHAT, needle))
    # Contacts' pictures follow the rows in view (sschat::contactPictureRows), never the list's first 48:
    # in-game, offline friends past the 48th row never got a picture.
    if "sschat::contactPictureRows(" not in chat or re.search(r"pictures\+\+\s*<\s*48", chat):
        bad.append("PICTURES: %s must pick Contacts' pictures by the rows in view (sschat::contactPictureRows), not the first 48 rows" % CHAT)
    docs = _read(ctx, DOCS)
    # A request's answers keep their words (in-game: "Y N B" for Yes / No / Block): no clipping on
    # the flex item, which RmlUi then sizes to nothing; and a disabled answer does nothing.
    rb = re.search(r"\.request-actions \.nbtn \{(.*?)\}", docs, flags=re.S)
    if not rb or "overflow" in rb.group(1) or "text-overflow" in rb.group(1) or "max-width" in rb.group(1) or "tab-index: none" not in rb.group(1):
        bad.append("REQUEST: a request's answers (.request-actions .nbtn) never clip (no overflow / max-width) and never take focus (tab-index: none)")
    # The open conversation has a second cue besides its background (rule 6.1; in-game: "very bad at
    # highlighting what IM I have open"): an accent ring round its picture or icon, on every row kind
    # (Contacts, Nearby, a conversation's picture).
    if ".crow.sel .selring" not in docs or docs.count('<span class="selring"></span>') < 3:
        bad.append("COLUMN: the open conversation needs its accent ring (.crow.sel .selring) on Contacts, Nearby and every conversation's picture")
    # Collapsed, Nearby's unread count has a corner of its own (it has an icon, not a picture), and a
    # one-to-one IM shows that they are typing where its status dot sits.
    if not re.search(r'<div class="cic" data-if="t.nearby">.*?<span class="pb"', docs):
        bad.append("COLUMN: Nearby needs its unread count on its icon's corner while the column is collapsed")
    if 'class="tyb" data-if="t.typing"' not in docs or "!t.typing" not in docs:
        bad.append("COLUMN: a conversation's picture needs the typing bubble in place of its status dot")
    # The classic ordering preferences: the conversations' Sort by and the contacts' name order.
    for needle in ("sschat::sessionBefore(", '"ConversationSortOrder"', '"ConversationsNearbyChatAtTop"', '"FSFriendListSortOrder"'):
        if needle not in chat:
            bad.append("ORDER: %s must follow the classic ordering (%s)" % (CHAT, needle))
    # A message keeps its own line breaks on screen (in-game: multi-line messages ran together).
    if not re.search(r"\.msg \.text \{[^}]*white-space: pre-line", docs):
        bad.append("TEXT: .msg .text must keep a message's line breaks (white-space: pre-line)")
    # A request from an object or a script is a card while the cards run (the owner's ruling), never a
    # line in the chat: the panel asks the cards (SSNewUINotices::takesRequest) through sschat::requestInChat.
    conv = chat.split("bool isConversationRequest(")[1].split("\n    }\n")[0] if "bool isConversationRequest(" in chat else ""
    if "sschat::requestInChat(" not in conv or "SSNewUINotices::instance().takesRequest(" not in conv:
        bad.append("REQUEST: isConversationRequest must leave the cards' requests to them (sschat::requestInChat, takesRequest)")
    # The time on pointing only where the line does not show it already (in-game: shown twice).
    if 'class="hover-time caption" data-if="!stamps || grouped"' not in docs:
        bad.append("TIME: the hover time must show only when the line's own time does not (data-if \"!stamps || grouped\")")
    # Emoji shortcodes as the classic field: suggestions on ":xx", the glyph on the closing ':'.
    for needle in ("sschat::emojiToken(", "sschat::replaceShortcode(", "mSuggestInsert"):
        if needle not in chat:
            bad.append("EMOJI: %s must handle typed shortcodes (%s)" % (CHAT, needle))
    # "X is typing..." under a one-to-one IM, as the classic IM window (in-game: never shown).
    if '"IM_typing_start_string"' not in chat or 'dirty("typing")' not in chat:
        bad.append("TYPING: %s must fill the typing line from the other side's typing (IM_typing_start_string)" % CHAT)
    # A row's count stays inside its own row (in-game: it read as the row above's): the 28 dp picture
    # sits 2 dp into a 32 dp row, so the badge may rise at most 2 dp above the picture.
    pb = re.search(r"^\.pb \{[^}]*?top: (-?[\d.]+)dp", docs, flags=re.M)
    if not pb or float(pb.group(1)) < -2.0:
        bad.append("COUNT: .pb must stay inside its row (top no higher than -2dp)")
    # Picking a conversation (a click on its row, Alt+Left / Right) puts the keyboard in its field, as the
    # classic conversations window (in-game: "switching tab doesn't auto focus the input").
    if "select(size_t(a[0].Get<int>())); focusCompose(true);" not in chat or "% n); focusCompose(true);" not in chat:
        bad.append("FOCUS: picking a conversation must focus its field (focusCompose(true) after a user's select)")
    # The line's Tab / Shift+Tab walk the conversations as camera mode's chat line does (the owner's request: one
    # keyboard): sschatfeed::lineKey decides, the ring is sschatfeed::targetsOf from this list (step: round without
    # nearby where it is not here), a pick shows the conversation as a click does and what was typed stays with its
    # conversation (sschatfeed::Drafts, also when the conversation goes); Esc on the empty line goes back to nearby.
    ck = chat.split("bool conversationKey(")[1].split("\n    }\n")[0] if "bool conversationKey(" in chat else ""
    for needle in ("sschatfeed::lineKey(", "sschatfeed::targetsOf(", "sschatfeed::step(", "nearbyHere()", "gKeyboard->getKeyRepeated(",
                   "nameCandidates()", "showConversation(LLUUID::null)", "MASK_CONTROL | MASK_ALT"):
        if needle not in ck:
            bad.append("KEYS: conversationKey lacks %s (Tab / Shift+Tab / Esc as camera mode's chat line)" % needle)
    if 'field->GetId() == "chatLine" && conversationKey(key, mask)' not in chat:
        bad.append("KEYS: the chat line's onFieldKey must ask conversationKey (else Tab steps the focus out of the line)")
    if "Tab moves the focus on" in chat:
        bad.append("KEYS: Tab in the chat line no longer steps the focus out (it walks the conversations)")
    sel = chat.split("void select(size_t i)")[1].split("\n    }\n")[0] if "void select(size_t i)" in chat else ""
    if "moveLine(from, current())" not in sel or "setLine(std::string())" in sel:
        bad.append("DRAFT: select must move the line through moveLine (what was typed stays with its conversation)")
    ml = chat.split("void moveLine(")[1].split("\n    }\n")[0] if "void moveLine(" in chat else ""
    for needle in ("mDrafts.swap(", "sschatfeed::parkedLine(", "sendTypingState(", "gAgent.stopTyping()"):
        if needle not in ml:
            bad.append("DRAFT: moveLine lacks %s" % needle)
    if "moveLine(cur, current())" not in chat or "mDrafts.rename(" not in chat:
        bad.append("DRAFT: a draft follows its conversation when it goes (rebuildTabs: moveLine) or its id changes (rename)")
    # ...also picked while Contacts shows: its line is hidden until the next layout, so the focus waits for it.
    fc = chat.split("void focusCompose(")[1].split("\n    }\n")[0] if "void focusCompose(" in chat else ""
    if "mFieldNeedsFocus = true" not in fc:
        bad.append("FOCUS: focusCompose must wait for a line not shown yet (from Contacts) rather than drop the focus")
    # The spell check's underlined copy stays inside the field (in-game: a misspelled word scrolled off the
    # field's left was drawn beside it): RmlUi clips only content past the right or bottom edge unless the
    # box clips always, and the kit's .bad colour must not paint the copy's words.
    sp = re.search(r"^#spell \{([^}]*)\}", docs, flags=re.M)
    if not sp or "clip: always" not in sp.group(1):
        bad.append("SPELL: #spell must clip its copy always (clip: always): text scrolled off the left is not overflow to RmlUi")
    st = re.search(r"^#spellText \{([^}]*)\}", docs, flags=re.M)
    if not st or not re.search(r"(?<![-\w])width: \d{5,}dp", st.group(1)):
        bad.append("SPELL: #spellText must be one line wider than any chat line (RmlUi wraps between spans even in pre)")
    sb = re.search(r"^#spellText span\.bad \{([^}]*)\}", docs, flags=re.M)
    if not sb or "color: transparent" not in sb.group(1):
        bad.append("SPELL: #spellText span.bad must stay transparent (the kit's .bad colours text)")
    # A row's tooltip says the row's count now, also while it stays open (in-game: "6 new messages" after the
    # conversation was read): updateTip refreshes the open tip from the tabs.
    tip = chat.split("void updateTip(")[1].split("\n    }\n")[0] if "void updateTip(" in chat else ""
    if "tipNow(" not in tip or "if (mV.tipOn)" not in tip:
        bad.append("TIP: updateTip must refresh an open tooltip from the row's tab (tipNow) while it shows")
    if "if (button.disabled) return;" not in chat:
        bad.append("REQUEST: requestReply must ignore a disabled answer (if (button.disabled) return;)")
    a = docs.find("kChatRml")
    doc = docs[a:docs.find(')rml"', a)]
    for needle in ('id="colHandle"', 'id="coltip"', 'id="contactsView"', 'id="contactFilter"', 'id="emojiPicker"',
                   'data-attr-placeholder="hint"', 'data-class-sel="m.sel"', 'data-attr-line-index="it_index"'):
        if needle not in doc:
            bad.append("DOC: the chat document lacks %s" % needle)
    for gone in ("&gt;&gt;", 'id="railToggle"', 'data-event-click="send()"', 'id="conversationPicker"', 'data-for="a : acts"'):
        if gone in doc:
            bad.append("DOC: the chat document still has %s (boards 7a-7c)" % gone)
    if re.search(r"\d+px\b", doc):
        bad.append("DOC: a pixel size in the chat document (dp follows the UI scale)")
    if "input.bare:placeholder-shown { color: $muted; }" not in _read(ctx, KIT):
        bad.append("KIT: placeholders must be muted (input.bare:placeholder-shown)")
    if "w->whereRows()" not in _read(ctx, FRAME):
        bad.append("FRAME: %s must put a panel's whereRows in its where-it-lives menu" % FRAME)
    if not re.search(r"<key>UINewChatColumnWidth</key>\s*<map>.*?<string>F32</string>", _read(ctx, SETTINGS), re.S):
        bad.append("SETTINGS: UINewChatColumnWidth (F32, per account) is missing")
    # PARTS (stage 2, decision 26): the shared search, buttons and menu; Esc one level at a time
    a = docs.find("kChatRml")
    cdoc = docs[a:docs.find(')rml"', a)]
    for box, query in (("contactFilterBox", "contactQuery"), ("findBox", "findQuery"), ("emojiSearchBox", "emojiQuery")):
        m = re.search(r'<div id="%s" class="field wsearch">(.*?)</div></div>' % box, cdoc, flags=re.S)
        if not m or 'class="sico"' not in m.group(1) or ("data-if=\"%s != ''\"" % query) not in m.group(1):
            bad.append("PARTS: #%s is the kit's search field (field wsearch, its icon, its clear button while %s holds text)" % (box, query))
    if '<button class="nbtn" data-for="b : m.requestButtons"' not in cdoc or 'class="nbtn" data-event-click="chev(\'contactMessage\',' not in cdoc:
        bad.append("PARTS: a request's answers and a contact's Message are the kit's .nbtn")
    for gone in (".rbtn", ".qa .tb", "#contactFilterBox input", "#findBox input", "#emojiSearchBox input"):
        if gone in cdoc:
            bad.append("PARTS: the chat document keeps its own %s (the kit's parts are the ones)" % gone)
    for gone in ("showActions(", "showClassicPopup(", "mShownMenu", "closeIfMenu("):
        if gone in chat:
            bad.append("PARTS: %s keeps %s; its menus are the window's own (showMenu)" % (CHAT, gone))
    if "SSNewUIMenus::classicRows(" not in chat or "SSNewUIMenus::rowsOf(" not in chat:
        bad.append("PARTS: the chat's menus are the window's: classic menus through SSNewUIMenus::classicRows, built rows through rowsOf")
    if "bool popoverOpen() const override" not in chat or "void closePopover() override" not in chat:
        bad.append("ESC: the emoji picker and the suggestions are the chat's popovers (popoverOpen / closePopover): Esc closes them first")
    if "sschat::chatEsc(" not in chat:
        bad.append("ESC: the chat's Esc goes through sschat::chatEsc (one level at a time, rule 2.7)")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the chat panel's rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            for extra in ([], ["-ffast-math"]):
                exe = os.path.join(tmp, "test_newui_chatpanel")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", *extra, "-I" + ctx.path("indra/newview"),
                                    ctx.path(TEST), "-o", exe], capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed %s:\n%s%s" % (" ".join(extra), c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail(" ".join(extra) + "\n" + r.stdout + r.stderr)
                    return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("rule tests pass (fast-math too); " if tested else "") + "document, wiring, kit, frame, notices and setting"
