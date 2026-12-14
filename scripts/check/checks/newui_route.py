"""The routing table (#703, task 18, decision 12, rule 11.4): native panels by default where they do the job
(People, Profile and Inventory; chat on the maintainer's flag).

Compiles scripts/check/test_newui_route.cpp with the host C++ compiler and runs it: which classic window
opens as a native panel per state (the new interface on / off / abandoned, the maintainer's development
flag for chat, the classic row's bypass), RLVa's refusal, the toolbar commands and the side panels.

Source rules:
  DEFAULT  ssnewui.cpp starts the native windows with the new interface, not behind UINewWindowsDev;
           ssnewuiwindow.cpp registers the chat kind only while ssroute says it is on (the flag's).
  ROUTE    the open-request handler decides through ssroute::decide (one table, no name mapping of
           its own) after the classic row's bypass; open() refuses a kind that is off.
  CHAT     the chat's two accessors ask nativeOn("chat") (the maintainer's flag), not active().
  TOOLS    the pins' native window comes from ssroute::commandKind; opening by pointing and the
           command surface's inventory search ask canOpen (RLVa) first.
  SIDE     LLFloaterSidePanelContainer::showPanel(floater, panel) routes only ssroute::panelRoutes.
  NEARBY   the classic nearby chat floater is built, never shown, once in world (ensureClassicNearbyChat).
  CLASSIC  "Show in inventory" / "Find original" (openInventoryPanelAndSetSelection,
           show_item_original) ask the native Inventory first (ssNewUIShowInInventory); their classic
           code stays for when it is not routed.
  LOGIN    LLFloaterReg::showInitialVisibleInstances marks its opens (restoringVisible) and routeState
           carries it: a routed panel's classic saved visibility opens nothing (the native restore owns it).
  GROUP    group info / creation open in the group floaters while People is routed
           (ssroute::groupFloaters in llgroupactions.cpp and llpanelgroupcreate.cpp).
  TOGGLE   the menu's People views (togglePeoplePanel) ask the routing first with toggle; the handler
           closes or shows the view through ssroute::toggleView.
  NAMES    "Append (username)" is in the command surface whenever the native People runs.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-route"
STAGE = "source"
DESCRIPTION = "routing table: native People and Inventory by default, chat on its flag, bypass, abandoned, login, RLVa tested; wiring"
GUARDS = "A rebuilt panel hidden behind a development switch; a classic window opened twice; chat routed against its owner's flag; system lines lost from nearby chat."

HEADER = "indra/newview/ssnewuiwindowroute.h"
TEST = "scripts/check/test_newui_route.cpp"
FRAMEWORK = "indra/newview/ssnewuiwindow.cpp"
NEWUI = "indra/newview/ssnewui.cpp"
CHAT = "indra/newview/ssnewuichat.cpp"
TOOLS = "indra/newview/ssnewuitools.cpp"
SIDE = "indra/newview/llfloatersidepanelcontainer.cpp"
INVPANEL = "indra/newview/llinventorypanel.cpp"
INVFUNCS = "indra/newview/llinventoryfunctions.cpp"
FLOATERREG = "indra/llui/llfloaterreg.cpp"
GROUPS = "indra/newview/llgroupactions.cpp"
GROUPCREATE = "indra/newview/llpanelgroupcreate.cpp"
VIEWERMENU = "indra/newview/llviewermenu.cpp"
KINDS = "indra/newview/ssnewuiwindowkinds.h"
IMVIEW = "indra/newview/llimview.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def _function(text, signature):
    start = text.find(signature)
    if start < 0:
        return ""
    opening = text.find("{", start)
    depth, end = 1, opening + 1
    while depth and end < len(text):
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]


def source_rules(ctx):
    bad = []
    newui = _code(_read(ctx, NEWUI))
    if re.search(r'getBOOL\("UINewWindowsDev"\)\)\s*SSNewUIWindows::instance\(\)\.start\(', newui):
        bad.append("DEFAULT: %s still starts the native windows only behind UINewWindowsDev" % NEWUI)
    if "SSNewUIWindows::instance().start(" not in newui:
        bad.append("DEFAULT: %s does not start the native windows" % NEWUI)

    fw = _code(_read(ctx, FRAMEWORK))
    handler = fw[fw.find("setOpenRequestHandler("):]
    handler = handler[:handler.find("});") + 3]
    if "ssroute::decide(" not in handler:
        bad.append("ROUTE: the open-request handler must decide through ssroute::decide")
    if re.search(r'\?\s*"(people|inventory|chat)"', handler):
        bad.append("ROUTE: the open-request handler maps names itself; use the table (ssnewuiwindowroute.h)")
    if "gClassicBypass" not in fw[fw.find("::routeState() const"):][:600]:
        bad.append("ROUTE: routeState() must carry gClassicBypass (the classic row)")
    if "SSNewUI::abandoned()" not in fw[fw.find("::routeState() const"):][:600]:
        bad.append("ROUTE: routeState() must carry SSNewUI::abandoned()")
    opener = _function(fw, "SSNewUIWindow* SSNewUIWindows::open(")
    if "nativeOn(" not in opener:
        bad.append("ROUTE: SSNewUIWindows::open must refuse a kind that is off (nativeOn)")
    kinds = _code(_read(ctx, KINDS))
    if "ssNewUIRegisterChat" not in kinds or not re.search(r"if\s*\(\s*chat\s*\)\s*ssNewUIRegisterChat", kinds):
        bad.append("DEFAULT: %s registers chat only when its flag turns it on" % KINDS)

    chat = _code(_read(ctx, CHAT))
    for sig in ("bool ssNewUIShowConversation(", "void ssNewUIChatWaiting("):
        body = _function(chat, sig)
        if 'nativeOn("chat")' not in body or ".active()" in body:
            bad.append("CHAT: %s must ask nativeOn(\"chat\") (the maintainer's flag), not active()" % sig)

    tools = _code(_read(ctx, TOOLS))
    native = _function(tools, "const char* nativeWindow(")
    if "ssroute::commandKind(" not in native:
        bad.append("TOOLS: nativeWindow must come from ssroute::commandKind")
    if not re.search(r"canOpen\(p\.native\)\s*\?\s*SSNewUIWindows::instance\(\)\.open\(p\.native[,)]", tools):
        bad.append("TOOLS: opening a native panel by pointing must ask canOpen (RLVa) first")
    if not re.search(r'canOpen\("inventory"\)', newui):
        bad.append("TOOLS: the command surface's inventory search must ask canOpen (RLVa) first")

    side = _code(_read(ctx, SIDE))
    two = _function(side, "void LLFloaterSidePanelContainer::showPanel(std::string_view floater_name, std::string_view panel_name")
    if "ssroute::panelRoutes(" not in two:
        bad.append("SIDE: showPanel(floater, panel) must route only ssroute::panelRoutes (group info stays classic)")

    for rel in (INVPANEL, INVFUNCS):
        if "ssNewUIShowInInventory(" not in _code(_read(ctx, rel)):
            bad.append("CLASSIC: %s must ask the native Inventory first (ssNewUIShowInInventory)" % rel)
        if "select_item" in _code(_read(ctx, rel)):
            bad.append("CLASSIC: %s keeps its classic \"show in inventory\" (the native one is asked first)" % rel)

    reg = _code(_read(ctx, FLOATERREG))
    restore = _function(reg, "void LLFloaterReg::showInitialVisibleInstances(")
    if "RestoringVisibleGuard" not in restore or "sRestoringVisible" in restore:
        bad.append("LOGIN: showInitialVisibleInstances must mark its opens with the RAII RestoringVisibleGuard (cleared on any exit)")
    if "LLFloaterReg::restoringVisible()" not in fw[fw.find("::routeState() const"):][:700]:
        bad.append("LOGIN: routeState() must carry LLFloaterReg::restoringVisible()")
    if "ssroute::Open::Skip" not in handler:
        bad.append("LOGIN: the handler must open nothing for a routed panel's login visibility (Open::Skip)")

    for rel in (GROUPS, GROUPCREATE):
        g = _code(_read(ctx, rel))
        if 'getBOOL("ShowGroupFloaters")' in g.replace("ssroute::groupFloaters(gSavedSettings.getBOOL(\"ShowGroupFloaters\")", ""):
            bad.append("GROUP: %s must decide group floaters through ssroute::groupFloaters" % rel)
        if "ssroute::groupFloaters(" not in g:
            bad.append("GROUP: %s lacks ssroute::groupFloaters" % rel)

    menu = _code(_read(ctx, VIEWERMENU))
    tp = _function(menu, "static bool togglePeoplePanel(")
    if 'dispatchOpenRequest("people", param, true)' not in tp:
        bad.append("TOGGLE: togglePeoplePanel must ask the routing first (toggle)")
    if "blocked_panel" in tp:
        bad.append("TOGGLE: the Blocked view toggles in the native People like the other views (it has one)")
    if "toggleView(" not in handler:
        bad.append("TOGGLE: the handler must toggle a People view through toggleView")

    if "registerNamesCommand(" not in fw or 'nativeOn("people")' not in fw[fw.find("bool SSNewUIWindows::start("):][:2500]:
        bad.append("NAMES: the names command must be registered whenever the native People runs")

    ensure = _function(fw, "void ensureClassicNearbyChat(")
    if 'LLFloaterReg::getInstance("nearby_chat")' not in ensure or 'findInstance("nearby_chat")' not in ensure:
        bad.append("NEARBY: ensureClassicNearbyChat must build the classic nearby chat floater when missing")
    if "ensureClassicNearbyChat();" not in fw.replace(ensure, "") or "STATE_STARTED" not in fw:
        bad.append("NEARBY: ensureClassicNearbyChat must run once in world")

    # Offline IMs come in at login before the native windows start (in-game: the classic conversations
    # opened over the new interface): the chat is "coming" then (ssroute::coming), and an offline IM opens
    # the Chat panel as a live one does, once the windows run (ssNewUIChatStarted after the login restore).
    im = _code(_read(ctx, IMVIEW))
    if im.count("ssNewUIChatComing()") < 2 or "ssNewUIOpenForMessage(new_session_id)" not in im:
        bad.append("OFFLINE: %s must send login's IMs (notify_of_message, the offline open) to the coming Chat panel" % IMVIEW)
    chat = _code(_read(ctx, CHAT))
    if 'ssroute::coming("chat"' not in chat:
        bad.append("OFFLINE: ssNewUIChatComing must ask ssroute::coming")
    if "ssNewUIChatStarted();" not in fw:
        bad.append("OFFLINE: the windows must open the kept conversation after the login restore (ssNewUIChatStarted)")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: routing tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_route")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("routing tests pass; " if tested else "") + "default start, handler, chat flag, pins, side panels, login, groups, view toggles, names, nearby chat wired"
