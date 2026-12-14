"""The new interface's outfit windows (#703, decision 22, the design owner's of 2026-11-29): Appearance (the outfit
chooser) and Edit outfit.

Compiles scripts/check/test_newui_outfits.cpp with the host C++ compiler and runs it: the My Outfits tree as rows
(folders first, the given order, closed folders, the search), the worn outfit's word, the save buttons, the Wearing
list's groups and controls, the list geometry and the add list's choice (ssnewuioutfitsmodel.h).

Source rules:
  KINDS    both kinds are registered (ssnewuiwindowkinds.h declares and calls ssNewUIRegisterOutfits; the controller
           registers "outfits" and "outfit_editor", the editor not reopened at login) and the controller is built
           (CMakeLists.txt).
  DOCS     kOutfitsRml / kOutfitEditorRml are in ssnewuiwindowdocs.h with their data models "outfits" / "outfitedit",
           mapped to the controller in the newui-kit check (CONTROLLERS, WINDOW_MODELS), which then checks their
           bindings, tokens and frame parts.
  FACE     the chooser has its two views, Edit outfit, one search field, 22 dp rows with group lines, the row's control,
           Save changes (filled only while it can save) and Save as new…; the editor its three sections (.esec) with
           their lists, Save changes / Save as new… / Undo changes and the add list's fixed choice.
  ENTRY    the classic Appearance floater routes to the chooser (kPanels, kRoutes, the Appearance pin's command), the
           request's type through ssroute::appearanceTarget in the open-request handler; the wearable editor opens
           classic (LLSidepanelAppearance::editWearable inside SSNewUIClassicWindow); the classic row opens the
           classic floater on the panel's page; the outfit list classic code shows after a save routes; Edit
           outfit's own command is the Menu's Edit outfit parts… (EditOutfit, indexed for Ctrl+K), asking for edit_outfit.
  WRITES   every change goes through the classic managers and the classic outfit list's own actions: LLAppearanceMgr,
           LLAgentWearables, LLOutfitListBase, LLFloaterSaveOutfitAs; the controller writes no inventory itself (no
           gInventory move / remove / rename, no inventory_ui_* or AIS call, no link or copy), and the only other
           write is LLPanelWearing's detach of a temporary attachment (LLSelectMgr::sendDetach, once).
  SAFE     a click wears (the row's "pick"), a press only selects; the wear is refused while an outfit change is under
           way and under RLVa's folder lock; Save changes is tested again at the click; Undo changes too; deleting an
           outfit asks first and asks the classic rule again on the answer; nothing is queued again after a refusal;
           a search change clears the choice, so Enter in a search chooses the first match before anything is worn.
  SELECT   the add list's select ignores its change while a document is built (the first-option change, mSelectGuard).
  POLL     no LLOutfitObserver callback (they have no disconnect: a closed window's would run).
"""
import os
import re

from checks import _newui
import shutil
import subprocess
import tempfile

NAME = "newui-outfits"
STAGE = "source"
DESCRIPTION = "outfit chooser and Edit outfit: tree / search / worn word / save / Wearing groups tested; kinds, documents, entry points, classic write paths"
GUARDS = "An outfit worn on a press or by a selection; a write path of the windows' own; the wearable editor sent to the chooser; a window kind without its document."

HEADER = "indra/newview/ssnewuioutfitsmodel.h"
TEST = "scripts/check/test_newui_outfits.cpp"
CTRL = "indra/newview/ssnewuioutfits.cpp"
VIEW = "indra/newview/ssnewuioutfitsview.h" # (stage 2b: what the documents bind, and their one event each)
DOCS = "indra/newview/ssnewuiwindowdocs.h"
KINDS = "indra/newview/ssnewuiwindowkinds.h"
ROUTE = "indra/newview/ssnewuiwindowroute.h"
WHERE = "indra/newview/ssnewuiwindowwhere.h"
FRAMEWORK = "indra/newview/ssnewuiwindow.cpp"
SIDEPANEL = "indra/newview/llsidepanelappearance.cpp"
OUTFITLIST = "indra/newview/lloutfitslist.cpp"
KIT_CHECK = "scripts/check/checks/newui_kit.py"
CMAKE = "indra/newview/CMakeLists.txt"
COMMANDS = "indra/newview/app_settings/commands.xml"
MENU = "indra/newview/skins/default/xui/en/menu_viewer.xml"
VIEWERMENU = "indra/newview/llviewermenu.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def _doc(docs, name):
    a = docs.find(name + ' = R"rml(')
    b = docs.find(')rml";', a)
    return docs[a:b] if a >= 0 and b > a else ""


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


def _callback(ctx, name, after=""):
    """The handler of event `name` (_newui.handler) in the window `after` names ("class OutfitsWindow"), or in the
    first of the two windows that handles it."""
    for cls in ([after.split()[-1]] if after else ["OutfitsWindow", "OutfitEditorWindow"]):
        h = _newui.handler(_newui.window(ctx, CTRL, cls), name)
        if h:
            return h
    return ""


def source_rules(ctx):
    bad = []
    ctrl_raw = _read(ctx, CTRL)
    ctrl = _code(ctrl_raw)
    if not ctrl:
        return ["KINDS: %s is missing" % CTRL]

    # KINDS
    kinds = _code(_read(ctx, KINDS))
    if "void ssNewUIRegisterOutfits(SSNewUIWindows& windows);" not in kinds or "ssNewUIRegisterOutfits(windows);" not in kinds:
        bad.append("KINDS: %s declares and calls ssNewUIRegisterOutfits" % KINDS)
    reg = _function(ctrl, "void ssNewUIRegisterOutfits(SSNewUIWindows& windows)")
    for kind in ('k.kind  = "outfits"', 'k.kind    = "outfit_editor"'):
        if kind.split("=")[1].strip() not in reg:
            bad.append("KINDS: ssNewUIRegisterOutfits registers %s" % kind.split("=")[1].strip())
    if "k.restore = false" not in reg:
        bad.append("KINDS: Edit outfit is temporary: not reopened at login (k.restore = false)")
    if "ssnewuioutfits.cpp" not in _code(_read(ctx, CMAKE).replace("#", "//")):
        bad.append("KINDS: %s is not in %s" % (CTRL, CMAKE))

    # DOCS
    docs = _read(ctx, DOCS)
    chooser, editor = _doc(docs, "kOutfitsRml"), _doc(docs, "kOutfitEditorRml")
    if 'data-model="outfits"' not in chooser:
        bad.append("DOCS: kOutfitsRml with data-model=\"outfits\" is not in %s" % DOCS)
    if 'data-model="outfitedit"' not in editor:
        bad.append("DOCS: kOutfitEditorRml with data-model=\"outfitedit\" is not in %s" % DOCS)
    if 'return "outfits"; }' not in ctrl or 'return "outfitedit"; }' not in ctrl:
        bad.append("DOCS: the controllers name their models in the one-line form (the newui-windows check reads it)")
    kit = _read(ctx, KIT_CHECK)
    for model in ("outfits", "outfitedit"):
        if not re.search(r'"%s":\s*"%s"' % (model, VIEW), kit):
            bad.append("DOCS: %s maps model %r to %s, where it binds (CONTROLLERS)" % (KIT_CHECK, model, VIEW))
        if not re.search(r'WINDOW_MODELS = \{[^}]*"%s"' % model, kit):
            bad.append("DOCS: %s lists %r in WINDOW_MODELS (its frame parts and the framework's bindings)" % (KIT_CHECK, model))

    # FACE
    for need in ('data-for="v : views"', 'id="oedit"', ">Edit outfit<", 'id="ofind"', 'data-attr-placeholder="filterHint"',
                 'data-class-sec="r.header"', "ofev('pick', it_index, r.id)", "ofev('press', it_index, r.id)", "ofev('act', it_index, r.id, 1)",
                 'data-class-accent="saveOn"', ">Save changes<", ">Save as new…<", 'data-attr-title="saveTip"'):
        if need not in chooser:
            bad.append("FACE: the chooser lacks %s" % need)
    for need in ('class="esec"', 'class="esec mid"', 'id="llist"', 'id="wlist"', 'id="alist"', ">Undo changes<", ">Save changes<",
                 ">Save as new…<", '<select id="addKind"', 'data-event-change="oeev(\'addKind\', ev.value)"', "New folder…"):
        if need not in editor:
            bad.append("FACE: Edit outfit lacks %s" % need)
    if 'data-for="o :' in editor[editor.find("<select"):editor.find("</select>")]:
        bad.append("FACE: the add list's choice is fixed in the document (a rebuilt select fires its first option)")
    if chooser.count("accent") > 3 or editor.count('data-class-accent="saveOn"') != 1:
        bad.append("FACE: one filled button per surface, Save changes while it can save (rule 5.5)")
    for name in ("kSortSetting", "OutfitListSortOrder"):
        if name not in ctrl:
            bad.append("FACE: the tree keeps the classic list's order (%s)" % name)

    # ENTRY
    route = _code(_read(ctx, ROUTE))
    if '{ "outfits", Gate::Always, Gate::Always, "appearance", "appearance" }' not in route:
        bad.append("ENTRY: %s routes the Appearance floater and pin to the outfit chooser (kPanels)" % ROUTE)
    if '{ "outfit_editor", Gate::Always, Gate::Always, "appearance", "" }' not in route:
        bad.append("ENTRY: %s lists Edit outfit (kPanels)" % ROUTE)
    if '{ "appearance", "outfits", "" }' not in route or "inline AppearanceTarget appearanceTarget(" not in route:
        bad.append("ENTRY: %s routes the classic floater (kRoutes) by the request's type (appearanceTarget)" % ROUTE)
    if 'floater == "appearance" && panel == "panel_outfits_inventory"' not in route:
        bad.append("ENTRY: the outfit list classic code shows after a save routes (panelRoutes)")
    fw = _code(_read(ctx, FRAMEWORK))
    handler = fw[fw.find("setOpenRequestHandler("):]
    handler = handler[:handler.find("});") + 3]
    if "ssroute::appearanceTarget(" not in handler or "ssNewUIClassicAppearanceBusy()" not in handler:
        bad.append("ENTRY: the open-request handler decides Appearance by ssroute::appearanceTarget with the classic floater's state")
    where = _function(fw, "void runWhere(")
    if '"edit_outfit"' not in where or '"my_outfits"' not in where:
        bad.append("ENTRY: the classic row opens the classic Appearance on the panel's page (edit_outfit / my_outfits)")
    wh = _code(_read(ctx, WHERE))
    if 'kind == "outfits" || kind == "outfit_editor"' not in wh:
        bad.append("ENTRY: the where-it-lives menu names the classic Appearance for both panels (sswhere)")
    side = _code(_read(ctx, SIDEPANEL))
    edit = _function(side, "void LLSidepanelAppearance::editWearable(")
    if "SSNewUIClassicWindow" not in edit or edit.find("SSNewUIClassicWindow") > edit.find("showPanel("):
        bad.append("ENTRY: LLSidepanelAppearance::editWearable opens the classic floater inside SSNewUIClassicWindow (the wearable editor)")
    if '<command name="appearance"' not in _read(ctx, COMMANDS):
        bad.append("ENTRY: the appearance command (the Appearance pin) is missing from commands.xml")
    # Edit outfit's own command: the Menu's Edit outfit parts… (indexed for Ctrl+K), which asks for edit_outfit
    if not re.search(r'name="Edit Outfit">\s*<menu_item_call\.on_click\s+function="EditOutfit"', _read(ctx, MENU)):
        bad.append("ENTRY: the Menu's Edit outfit parts… item (EditOutfit) is Edit outfit's own command")
    viewer_menu = _code(_read(ctx, VIEWERMENU))
    if 'showPanel("appearance", LLSD().with("type", "edit_outfit"))' not in _function(viewer_menu, "void handle_edit_outfit()"):
        bad.append("ENTRY: handle_edit_outfit asks for edit_outfit (Edit outfit through the routing table)")
    busy = _function(ctrl, "bool ssNewUIClassicAppearanceBusy()")
    if 'findInstance("appearance")' not in busy or "cameraCustomizeAvatar()" not in busy:
        bad.append("ENTRY: the classic floater is busy while it shows or the camera customises the avatar")

    # WRITES
    for gone in ("gInventory.removeCategory", "gInventory.removeItem", "changeCategoryParent", "changeItemParent", "rename_category(",
                 "inventory_ui_", "AISAPI", "link_inventory", "copy_inventory", "createNewCategory", "update_inventory_item",
                 "purgeDescendentsOf", "move_inventory", "gInventory.updateCategory", "gInventory.updateItem", "addCOFItemLink",
                 "removeCOFItemLinks", "updateCOF(", "setOutfitDirty", "setOutfitLocked"):
        if gone in ctrl:
            bad.append("WRITES: %s writes through %s; use the classic managers' calls" % (CTRL, gone))
    for need in ("LLAppearanceMgr::instance().replaceCurrentOutfit(", "LLAppearanceMgr::instance().addCategoryToCurrentOutfit(",
                 "LLAppearanceMgr::instance().takeOffOutfit(", "LLAppearanceMgr::instance().removeItemsFromAvatar(",
                 "mgr.updateBaseOutfit()", "mgr.wearBaseOutfit()", "LLAppearanceMgr::instance().renameOutfit(",
                 "LLAppearanceMgr::instance().moveWearable(", "LLAppearanceMgr::instance().tryWearItemOnAvatar(",
                 "inventory_operation_admitted(", "LLAgentWearables::editWearable(", "LLAgentWearables::createWearable(",
                 "LLOutfitListBase::confirmRemoveOutfit(", "LLOutfitListBase::createFolderIn(", "LLOutfitListBase::renameFolder(",
                 "LLOutfitListBase::removeFolder(", "LLOutfitListBase::groupOutfitsByPrefix(", "LLOutfitListBase::confirmSaveToOutfit(",
                 "LLFloaterSaveOutfitAs::show("):
        if need not in ctrl:
            bad.append("WRITES: %s lacks the classic call %s" % (CTRL, need))
    if ctrl.count("sendDetach()") != 1 or "Group::Temporary" not in _function(ctrl, "void takeOff("):
        bad.append("WRITES: LLSelectMgr::sendDetach only for a temporary attachment (LLPanelWearing's), once")
    outfits = _code(_read(ctx, OUTFITLIST))
    confirm = _function(outfits, "void LLOutfitListBase::confirmRemoveOutfit(")
    if '"DeleteOutfitsWithName"' not in confirm or confirm.count("getCanRemoveOutfit(") < 2:
        bad.append("WRITES: confirmRemoveOutfit asks first and asks the classic rule again on the answer")
    for sig in ("static void createFolderIn(", "static void renameFolder(", "static void removeFolder(", "static void groupOutfitsByPrefix(",
                "static void confirmRemoveOutfit(", "static void confirmSaveToOutfit("):
        if sig not in _code(_read(ctx, "indra/newview/lloutfitslist.h")):
            bad.append("WRITES: LLOutfitListBase shares %s (one implementation for both interfaces)" % sig.strip("( "))
    if "LLOutfitListBase::confirmSaveToOutfit(outfit_cat_id)" not in outfits or "createFolderIn(parent_id" not in outfits:
        bad.append("WRITES: the classic menus call the shared statics (save to this outfit, new folder)")

    # SAFE
    press = _callback(ctx, "press", "class OutfitsWindow")
    pick = _callback(ctx, "pick", "class OutfitsWindow")
    if "pickTree(" in press or "wearOutfit(" in press or "pickTree(" not in pick:
        bad.append("SAFE: the chooser wears on a click (pick), never on a press")
    if "buttonOf(e) != 0" not in pick:
        bad.append("SAFE: only a left click wears")
    epress = _callback(ctx, "press", "class OutfitEditorWindow")
    if "pickTree(" in epress or "wearOutfit(" in epress:
        bad.append("SAFE: Edit outfit wears on a click, never on a press")
    for test in (_function(ctrl_raw, "bool onTest(const LLSD& args) override"),):
        sel = test[test.find('args.has("select")'):test.find('args["wear"]')] if 'args["wear"]' in test else ""
        if "pickTree(" in sel or "wearOutfit(" in sel:
            bad.append("SAFE: the test API's select never wears")
    wear = _function(ctrl, "void wearOutfit(")
    if "isCOFChangeInProgress()" not in wear or "RLV_LOCK_ADD" not in wear or "getCanReplaceCOF(" not in wear:
        bad.append("SAFE: wearOutfit refuses during an outfit change, under RLVa's folder lock and where the classic rule does")
    save = _function(ctrl, "void saveChanges(")
    if save.find("isOutfitLocked()") < 0 or save.find("getBaseOutfitUUID().isNull()") < 0 or save.find("isOutfitLocked()") > save.find("updateBaseOutfit()"):
        bad.append("SAFE: Save changes tests locked / changed / a base outfit again at the click, before updateBaseOutfit")
    undo = _callback(ctx, "undo")
    if "isOutfitDirty()" not in undo or "getBaseOutfitUUID().notNull()" not in undo:
        bad.append("SAFE: Undo changes is tested again at the click")
    if "ask(ssoutfits::undoQuestion(" not in undo:
        bad.append("UNDO: Undo changes asks in the window first (ask(ssoutfits::undoQuestion(...)), owner 2026-11-30)")
    elif undo.find("isOutfitDirty()") > undo.find("ask("):
        bad.append("UNDO: Undo changes asks only when there is something to undo (the classic test before ask)")

    # PARTS (stage 2, decision 26): the shared footer, buttons, search, list measure and menu
    foot = chooser[chooser.find('<div class="wfoot"'):] if '<div class="wfoot"' in chooser else ""
    foot = foot[:foot.find("<wgrip/>")]
    a, b = foot.find('id="osaveas"'), foot.find('id="osave"')
    if not foot or a < 0 or b < 0 or a > b or not re.search(r'id="osave" class="nbtn"', foot) or not re.search(r'id="osaveas" class="nbtn"', foot):
        bad.append("PARTS: the chooser's footer is the kit's .wfoot: Save as new… then Save changes (.nbtn, filled while it can save), last")
    ebtns = editor[editor.find('<div class="ebtns">'):]
    ebtns = ebtns[:ebtns.find("</div>\n    <div id=")]
    if ebtns.count('class="nbtn"') != 3:
        bad.append("PARTS: Edit outfit's Save changes / Save as new… / Undo changes are the kit's .nbtn")
    for doc, name in ((chooser, "the chooser"), (editor, "Edit outfit")):
        for gone in ("#ofoot", "#ofilter", ".efind", ".vrow.sec {", ".vrow.sec .", '.efoot', "clearFilter()"):
            if gone in doc:
                bad.append("PARTS: %s keeps its own %s (the kit's parts are the ones)" % (name, gone))
    if 'id="ofilter" class="field wsearch"' not in chooser or 'class="field wsearch"' not in editor:
        bad.append("PARTS: both searches are the kit's search field (field wsearch)")
    if editor.count('class="fclr"') < 2:
        bad.append("PARTS: Edit outfit's searches have the kit's clear button")
    model = _read(ctx, "indra/newview/ssnewuioutfitsmodel.h")
    for fn in ("int fitFrom(", "int lastFirst(", "int revealFirst("):
        at = model.find(fn)
        if at < 0 or "ssparts::" not in model[at:model.find("\n}", at)]:
            bad.append("PARTS: ssoutfits' %s measures through the shared list measure (ssparts)" % fn.split()[1])
    for gone in ("SSNewUIMenus::instance().showActions", "mMenuSerial", "void showMenu(std::vector<Action>", "void closeMenu()", '"clearFilter"'):
        if gone in ctrl:
            bad.append("PARTS: %s keeps %s; its menus are the window's (showMenu), its search clears by the framework" % (CTRL, gone))
    if "SSNewUIMenus::rowsOf(" not in ctrl or "return true;" not in _function(ctrl, "bool menuPlace(") or "bool byKeys)" not in ctrl:
        bad.append("PARTS: Outfits' menus open as the window's (SSNewUIMenus::rowsOf -> showMenu), by the keys when no pointer opened them")
    for fn in ("std::vector<Action> outfitMenu(", "std::vector<Action> folderMenu(", "std::vector<Action> wornMenu("):
        if "[id]" not in _function(ctrl, fn) and "[w]" not in _function(ctrl, fn):
            bad.append("CAPTURE: %s's rows act on the row they were opened for (captured)" % fn.split()[1])
    if re.search(r"\b(retry|requeue|again later)\w*\(", ctrl):
        bad.append("SAFE: nothing is queued again after a refusal")
    # a search starts with nothing chosen: Enter in the field then chooses the first match, never re-wears the
    # chosen (usually the worn) outfit
    chooser_sync = _function(ctrl, "bool sync(F64 now) override")
    lib = ctrl[ctrl.find("if (mV.libFilter != mLibLast)"):][:400]
    add = ctrl[ctrl.find("if (mV.addFilter != mAddLast)"):][:400]
    if "mV.list.selected.clear()" not in chooser_sync[chooser_sync.find("if (mV.filter != mLastFilter)"):][:400] or \
            "mV.lists[LibList].selected.clear()" not in lib or "mV.lists[AddList].selected.clear()" not in add:
        bad.append("SAFE: a search change clears the choice (Enter in a search chooses the first match before it acts)")

    # SELECT
    kind = _callback(ctx, "addKind")
    if "mSelectGuard > 0" not in kind or "mSelectGuard = 3" not in ctrl:
        bad.append("SELECT: the add list's select ignores its change while a document is built (mSelectGuard)")

    # POLL
    if "LLOutfitObserver" in ctrl:
        bad.append("POLL: %s uses LLOutfitObserver callbacks (no disconnect); poll the managers in sync()" % CTRL)
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: outfit tests not run")
    else:
        for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_outfits")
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
        result.summary = ("tree / search / worn word / save / Wearing tests pass; " if tested else "") + \
            "kinds, documents, face, entry points, classic write paths, click-to-wear and select guard wired"
