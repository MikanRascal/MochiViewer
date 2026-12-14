"""Source guard: one store for the per-group "Receive group chat" / snooze options.

LLGroupOptionsMgr (indra/newview/llgroupoptions.cpp, group_options.xml in the per-account
directory) is the only store. The classic group panel, the native Group window and every
incoming-chat check go through it:
  - the store reads its file on first use once the account directory is known (never in the
    constructor, where the directory can still be unset: that read nothing and the next change
    wrote the empty map over the user's choices), and never saves before it has read;
  - the invitation handler and the snoozed-session restore ask LLGroupOptionsMgr::receivesChat;
  - the native Group window shows and changes the option through LLGroupOptionsMgr;
  - no other file names group_options.xml or sets a ["receive_chat"] key (no second copy).
"""
import os
import re

NAME = "group-options-store"
STAGE = "source"
DESCRIPTION = "per-group Receive group chat: one store, loaded after login, read by both UIs and every incoming-chat path"
GUARDS = ("Group chat the user turned off arriving again: the option lost on restart (read before the account directory was "
          "known, then saved over), or a UI or chat path that keeps or checks its own copy.")

STORE = "indra/newview/llgroupoptions.cpp"
IMVIEW = "indra/newview/llimview.cpp"
NEWUI = "indra/newview/ssnewuigroup.cpp"
CLASSIC = "indra/newview/llpanelgroupgeneral.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    """`text` without // comments (a rule must find code, not a comment that names it)."""
    return "\n".join(line.split("//", 1)[0] for line in text.splitlines())


def _body(code, signature):
    """The brace-matched body that follows `signature` ('' when absent)."""
    i = code.find(signature)
    if i < 0:
        return ""
    j = code.find("{", i)
    if j < 0:
        return ""
    depth = 0
    for k in range(j, len(code)):
        if code[k] == "{":
            depth += 1
        elif code[k] == "}":
            depth -= 1
            if depth == 0:
                return code[j:k + 1]
    return ""


def run(ctx, result):
    bad = []
    store = _code(_read(ctx, STORE))
    if not store:
        result.fail("%s is missing" % STORE)
        return
    ctor = _body(store, "LLGroupOptionsMgr::LLGroupOptionsMgr()")
    if re.search(r"\bload\s*\(", ctor):
        bad.append("STORE: the constructor reads the file (the account directory may not be set yet); read in ensureLoaded()")
    if "getExpandedFilename(LL_PATH_PER_SL_ACCOUNT" not in _body(store, "bool LLGroupOptionsMgr::ensureLoaded()"):
        bad.append("STORE: ensureLoaded() does not resolve the per-account file before reading")
    if "ensureLoaded()" not in _body(store, "LLGroupOptions* LLGroupOptionsMgr::getOptions("):
        bad.append("STORE: getOptions() hands out options before the file is read")
    save = _body(store, "bool LLGroupOptionsMgr::save()")
    if "ensureLoaded()" not in save or save.find("ensureLoaded()") > save.find("llofstream"):
        bad.append("STORE: save() can write before the file has been read (would replace the user's choices)")
    if "bool LLGroupOptionsMgr::receivesChat(" not in store:
        bad.append("STORE: LLGroupOptionsMgr::receivesChat (the one incoming-chat test) is missing")

    im = _code(_read(ctx, IMVIEW))
    if im.count("receivesChat(session_id)") < 2:
        bad.append("CHAT: %s must ask LLGroupOptionsMgr::receivesChat in the invitation handler and the snoozed-session restore" % IMVIEW)
    if "mReceiveGroupChat" in im:
        bad.append("CHAT: %s reads mReceiveGroupChat directly; use LLGroupOptionsMgr::receivesChat" % IMVIEW)
    restore = _body(im, "bool LLIMMgr::restoreSnoozedSession(")
    if "receivesChat(" not in restore or restore.find("receivesChat(") > restore.find("sendStartSession"):
        bad.append("CHAT: restoreSnoozedSession rejoins a group before checking receivesChat")

    for rel, label in ((NEWUI, "native Group window"), (CLASSIC, "classic group panel")):
        code = _code(_read(ctx, rel))
        for need in ("LLGroupOptionsMgr::instance().getOptions(", "mReceiveGroupChat", "setOptionReceiveChat("):
            if need not in code:
                bad.append("UI: the %s (%s) lacks %s (it must show and change the shared store)" % (label, rel, need))

    # No second copy: only the store names the file or writes the key.
    newview = ctx.path("indra/newview")
    for name in sorted(os.listdir(newview)):
        if not name.endswith((".cpp", ".h")) or name in ("llgroupoptions.cpp", "llgroupoptions.h"):
            continue
        text = _code(_read(ctx, "indra/newview/" + name))
        if "group_options.xml" in text or '["receive_chat"]' in text:
            bad.append("COPY: indra/newview/%s names group_options.xml or writes receive_chat; only LLGroupOptionsMgr may" % name)

    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "one store, read after login, never saved unread; both UIs and both chat paths use it"
