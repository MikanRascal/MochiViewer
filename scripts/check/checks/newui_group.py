"""The native Group window (#703, boards 25 and 25b): indra/newview/ssnewuigrouprules.h.

Compiles scripts/check/test_newui_group.cpp with the host C++ compiler (plain and -ffast-math) and runs it: the
chips under the name, the actions and the more menu (member, owner, RLVa, not a member), the tabs, the join
strip's words, the members list (order, filters, search, when) and a member's menu (the classic members tab's
eject / ban / role rules), the notices list and the "You in this group" rows.

Source rules (added as the window is built): see source_rules.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-group"
STAGE = "source"
DESCRIPTION = "Group window: chips, actions, tabs, join, members, notices, your settings tested; routing and data paths"
GUARDS = ("A group window that offers what the server refuses (members or notices to a non-member, eject of an owner), "
          "or one that drops the classic group floater's notices.")

HEADER = "indra/newview/ssnewuigrouprules.h"
TEST = "scripts/check/test_newui_group.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


ROUTE = "indra/newview/ssnewuiwindowroute.h"
WINDOW = "indra/newview/ssnewuiwindow.cpp"
KINDS = "indra/newview/ssnewuiwindowkinds.h"
CTRL = "indra/newview/ssnewuigroup.cpp"
FLOATER = "indra/newview/llfloatergroupprofile.cpp"
ACTIONS = "indra/newview/llgroupactions.cpp"
CMAKE = "indra/newview/CMakeLists.txt"
NOTICES = "indra/newview/llpanelgroupnotices.cpp"
PANEL = "indra/newview/llpanelgroup.cpp"


def _code(text):
    """`text` without // comments (a rule must find code, not a comment that names it)."""
    return "\n".join(line.split("//", 1)[0] for line in text.splitlines())


def source_rules(ctx):
    bad = []
    route = _code(_read(ctx, ROUTE))
    for need in ('{ "group", Gate::Always, Gate::Always, "group_profile", "" }', '{ "group_profile", "group", "" }'):
        if need not in route:
            bad.append("ROUTE: %s lacks %s" % (ROUTE, need))
    if "ssNewUIShowGroup(" not in _code(_read(ctx, WINDOW)):
        bad.append("ROUTE: the open-request handler sends group_profile to ssNewUIShowGroup")
    floater = _code(_read(ctx, FLOATER))
    if "ssNewUIShowGroup(" not in floater:
        bad.append("ROUTE: LLFloaterGroupProfile::showInstance (LLGroupActions::show, refresh) does not ask ssNewUIShowGroup first")
    actions = _code(_read(ctx, ACTIONS))
    for need in ("ssNewUIGroupAction(", "ssNewUICloseGroup("):
        if need not in actions:
            bad.append("ROUTE: %s lacks %s (refresh / refresh_notices / close reach an open native window)" % (ACTIONS, need))
    kinds = _code(_read(ctx, KINDS))
    for need in ("void ssNewUIRegisterGroup(", "ssNewUIRegisterGroup(windows)", "bool ssNewUIShowGroup("):
        if need not in kinds:
            bad.append("KIND: %s lacks %s" % (KINDS, need))
    if "ssnewuigroup.cpp" not in _read(ctx, CMAKE):
        bad.append("BUILD: %s does not build ssnewuigroup.cpp" % CMAKE)
    ctrl = _code(_read(ctx, CTRL))
    if not ctrl:
        return bad + ["%s is missing" % CTRL]
    for need in ("ssgroup::chips(", "ssgroup::face(", "ssgroup::more(", "ssgroup::settings(", "ssgroup::tabs(",
                 "ssgroup::joinOffered(", "ssgroup::aboutFacts(", "ssgroup::snoozeValue("):
        if need not in ctrl:
            bad.append("RULES: %s does not use %s" % (CTRL, need))
    for need in ("LLGroupMgrObserver", "addObserver(", "removeObserver(", "sendGroupPropertiesRequest(", "sendGroupTitlesRequest(",
                 "sendGroupTitleUpdate(", "setUserGroupFlags(", "setOptionReceiveChat(", "setOptionSnoozeOnClose(",
                 "setOptionSnoozeDuration(", "setGroupColor(", "clearGroupColor(", "canShowInstance(\"group_profile\"",
                 "LLFloaterGroupInvite::showForGroup(", "LLGroupActions::startIM(", "LLGroupActions::join(", "LLGroupActions::leave(",
                 "LLGroupActions::activate(", "RlvActions::canChangeActiveGroup(", "RlvActions::canStartIM("):
        if need not in ctrl:
            bad.append("DATA: %s lacks %s (the classic group window's path)" % (CTRL, need))
    for need in ("sendCapGroupMembersRequest(", "sendGroupRoleMembersRequest(", "ssgroup::memberOrder(", "ssgroup::memberMenu(",
                 "ssgroup::memberWhen(", "ssgroup::filterLabel(", "ssgroup::removeWords(", "sendGroupMemberEjects(", "createBanEntry(",
                 "sendGroupBanRequest(", "EjectAvatarFromGroup", "UseGroupMemberPagination", "mScroll.update("):
        if need not in ctrl:
            bad.append("MEMBERS: %s lacks %s (the classic members tab's path)" % (CTRL, need))
    if "LLNotificationsUtil::add(\"EjectGroupMemberWarning\"" in ctrl or "BanGroupMemberWarning" in ctrl:
        bad.append("MEMBERS: Eject / Ban ask in the window (ask), not the classic warnings")
    for need in ('newMessage("GroupNoticesListRequest")', 'newMessage("GroupNoticeRequest")', "forceResponse(IOR_DECLINE)",
                 "forceResponse(IOR_SHOW)", "send_group_notice(", "isInventoryGroupGiveAcceptable(", "buildUsername(",
                 "ssgroup::noticeOrder(", "ssgroup::noticeWhen(", "ssgroup::sendable(", "ssgroup::canRead(", "ssgroup::canSend("):
        if need not in ctrl:
            bad.append("NOTICES: %s lacks %s (the classic notices tab's path)" % (CTRL, need))
    for fn in ("void onClosed()", "~GroupWindow()"):
        i = ctrl.find(fn)
        if i < 0 or "dropOffer()" not in ctrl[i:i + 400]:
            bad.append("NOTICES: %s does not answer a held attachment offer (dropOffer) - an LLOfferInfo is answered once" % fn)
    if "ssNewUIGroupNoticesReply(" not in _code(_read(ctx, NOTICES)):
        bad.append("NOTICES: LLPanelGroupNotices::processGroupNoticesListReply does not hand the list to the native window")
    if "ssNewUIGroupNotice(" not in _code(_read(ctx, PANEL)):
        bad.append("NOTICES: LLPanelGroup::showNotice does not offer a requested notice to the native window first")
    # review fixes (2026-12-01)
    act = ctrl[ctrl.find("void action(const std::string& what)"):][:600]
    if "refresh();" not in act or act.find("refresh();") > act.find("reveal("):
        bad.append("REVEAL: action() fills the window (refresh: its tabs) before revealing a tab - View notices on a new window opened on About")
    hook = floater[floater.find("ssNewUIShowGroup(") - 400:floater.find("ssNewUIShowGroup(")]
    if '"refresh_notices"' not in hook or '"close"' not in hook:
        bad.append("ROUTE: showInstance leaves refresh / refresh_notices / close to the classic floater (LLGroupActions told the native window already)")
    tab = ctrl[ctrl.find("void setTab(ssgroup::Tab t)"):][:700]
    if "mMembersAsked = false" not in tab or "mNoticesAsked = false" not in tab:
        bad.append("ASK: showing Members / Notices asks again as the classic tabs' activate() does (cleared data, a power gained)")
    if "mLocalBodies" not in ctrl:
        bad.append("NOTICES: a notice you sent opens from what you wrote (its row has no server id to ask for)")
    if "expandTab(" not in ctrl or "SSNewUIClassicWindow" not in ctrl:
        bad.append("CLASSIC: Roles / Land / Experiences and Open classic group open the classic floater (the bypass) on that tab")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: group tests not run")
    else:
        for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_group")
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
        result.summary = ("chips / actions / tabs / join / members / notices / settings tests pass; " if tested else "") + \
            "routing and data paths wired"
