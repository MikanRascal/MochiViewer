"""Pose Studio and Pose Creator are native windows only (#1669).

  * the classic floaters, their XUI and their widgets stay deleted, and nothing names them;
  * the floater names still open the windows in every UI mode (LLFloaterReg::addNativeWindow,
    asked before the open-request handler; instanceVisible / hideInstance report and close them),
    and the menus and the "poser" toolbar command still use those names;
  * they are native windows of the shared host (ssnativewindows.h), whose pointer hooks drive the dials and
    the figure; SLPoseIK asks the native window;
  * every control id a controller writes exists in its document, and the documents use no class
    name the kit already styles (a kit rule changed their layout once: .prow, .plist, .st, .dot).
"""
import os
import re

NAME = "pose-studio-native"
STAGE = "source"
DESCRIPTION = "Pose Studio / Pose Creator: native windows only, reachable by their floater names (#1669)"
GUARDS = ("A classic Pose Studio floater coming back beside the native one; a menu, toolbar or code path "
          "that stops opening the window; a control the controller writes that the document lost; kit "
          "class names restyling the windows.")

NV = "indra/newview/"
GONE = ("slfloaterposestudio.cpp", "slfloaterposestudio.h", "slfloaterposecreator.cpp", "slfloaterposecreator.h",
        "slposedialctrl.cpp", "slposedialctrl.h", "slposefigurectrl.cpp", "slposefigurectrl.h",
        "skins/default/xui/en/floater_sl_pose_studio.xml", "skins/default/xui/en/floater_sl_pose_creator.xml")
GONE_NAMES = ("SLFloaterPoseStudio", "SLFloaterPoseCreator", "SLPoseDialCtrl", "SLPoseFigureCtrl",
              "floater_sl_pose_studio.xml", "floater_sl_pose_creator.xml", "sl_pose_figure", "sl_pose_dial")
KIT_CLASSES = ("prow", "plist", "st", "dot")


def read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


def need(result, text, needle, where, why):
    if needle not in text:
        result.fail("%s: %s" % (where, why))


def run(ctx, result):
    for rel in GONE:
        if os.path.exists(ctx.path(NV + rel)):
            result.fail("%s is back: Pose Studio is native only (#1669)" % (NV + rel))
    for sub in ("indra/newview", "indra/llui"):
        root = ctx.path(sub)
        for dirpath, _, files in os.walk(root):
            for name in files:
                if not name.endswith((".cpp", ".h", ".xml", ".inc", ".txt")):
                    continue
                path = os.path.join(dirpath, name)
                with open(path, encoding="utf-8", errors="replace") as f:
                    text = f.read()
                for gone in GONE_NAMES:
                    if gone in text and not name.startswith("slpose"):
                        result.fail("%s still names %s (deleted with the classic Pose Studio)" % (os.path.relpath(path, ctx.path(".")), gone))

    reg = read(ctx, NV + "llviewerfloaterreg.cpp")
    need(result, reg, "SLPoseStudioView::registerWindows();", "llviewerfloaterreg.cpp", "the pose windows' names are not registered")
    if re.search(r'LLFloaterReg::add\("sl_pose_(studio|creator)"', reg):
        result.fail("llviewerfloaterreg.cpp: a classic sl_pose_* floater is registered again")
    view = read(ctx, NV + "slposestudioview.cpp")
    need(result, view, "LLFloaterReg::addNativeWindow(", "slposestudioview.cpp", "the floater names do not open the native windows")
    header = read(ctx, NV + "slposestudioview.h")
    for name in ('STUDIO = "sl_pose_studio"', 'CREATOR = "sl_pose_creator"'):
        need(result, header, name, "slposestudioview.h", "the window names changed (menus and commands use them)")

    floaterreg = read(ctx, "indra/llui/llfloaterreg.cpp")
    m = re.search(r"bool LLFloaterReg::dispatchOpenRequest\(.*?\n\}\n", floaterreg, re.S)
    if not m or "sNativeWindows" not in m.group(0) or m.group(0).find("sNativeWindows") > m.group(0).find("sOpenRequestHandler(name"):
        result.fail("llfloaterreg.cpp: native-only windows must be opened before the open-request handler (every UI mode)")
    for fn in ("instanceVisible", "hideInstance"):
        m = re.search(r"bool LLFloaterReg::%s\(.*?\n\}\n" % fn, floaterreg, re.S)
        if not m or "sNativeWindows" not in m.group(0):
            result.fail("llfloaterreg.cpp: %s must answer for native-only windows" % fn)

    menu = read(ctx, NV + "skins/default/xui/en/menu_viewer.xml")
    for name in ("sl_pose_studio", "sl_pose_creator"):
        if menu.count('parameter="%s"' % name) < 2:
            result.fail("menu_viewer.xml: the %s menu item (open + checked) is gone" % name)
    commands = read(ctx, NV + "app_settings/commands.xml")
    if 'execute_parameters="sl_pose_studio"' not in commands or 'is_running_parameters="sl_pose_studio"' not in commands:
        result.fail("commands.xml: the poser toolbar command no longer opens / reports sl_pose_studio")

    # the shared host of native-only windows (ssnativewindows.h) carries them, in any UI mode
    need(result, view, "SSNativeWindows::add(slpose::studioWindow());", "slposestudioview.cpp", "Pose Studio is not a native window")
    need(result, view, "SSNativeWindows::add(slpose::creatorWindow());", "slposestudioview.cpp", "Pose Creator is not a native window")
    need(result, read(ctx, NV + "slposewindow.h"), "class Window : public SSNativeWindow", "slposewindow.h",
         "the pose windows must be native windows of ssnativewindows.h")
    host = read(ctx, NV + "ssnativewindows.cpp")
    for needle, why in (("w->press(hover, px, py, mask)", "a dial / the figure must take its own press"),
                        ("w->drag(px, py, mask)", "a dial drag must follow the pointer"),
                        ("w->release(px, py, mask)", "a dial drag must end on the release"),
                        ("w->captureLost()", "a dial drag must end (and commit) when the mouse is taken away"),
                        ("e->w->wheel(hover, clicks, mask)", "the wheel must step numeric fields and turn dials")):
        need(result, host, needle, "ssnativewindows.cpp", why)
    ik = read(ctx, NV + "slposeik.cpp")
    need(result, ik, "SLPoseStudioView::studioOpen()", "slposeik.cpp", "the IK / FK handles must follow the native window")
    need(result, ik, "SLPoseStudioView::selectBone(", "slposeik.cpp", "an FK bone clicked in the world must pick it in the figure")

    docs = read(ctx, NV + "slposestudiodocs.h")
    studio_doc = re.search(r'kStudioRml = (.*?)\)rml";\n', docs, re.S)
    creator_doc = re.search(r'kCreatorRml = (.*?)\)rml";\n', docs, re.S)
    if not studio_doc or not creator_doc:
        result.fail("slposestudiodocs.h: the documents are not found")
        return
    setter = re.compile(r'\b(?:setText|setToggle|setEnabled|setVisible|setNum|setNumEnabled|setChoices|selectValue|setRows|setField|'
                        r'field|defineNum|selectedValue|setClass)\("([a-z0-9_]+)"')
    ids = 0
    for rel, doc in (("slposestudiopanel.cpp", studio_doc.group(1)), ("slposecreatorpanel.cpp", creator_doc.group(1))):
        src = read(ctx, NV + rel)
        for ident in sorted(set(setter.findall(src))):
            ids += 1
            if ident != "win" and 'id="%s"' % ident not in doc:
                result.fail("%s writes #%s, which its document does not have" % (rel, ident))
        for table in re.findall(r'\{ "([a-z0-9_]+)", "SL\w+"', src):
            if 'id="%s"' % table not in doc:
                result.fail("%s binds #%s to a setting; its document does not have it" % (rel, table))
    for cls in KIT_CLASSES:
        if re.search(r'class="(?:[^"]* )?%s(?: [^"]*)?"' % cls, docs) or re.search(r"\.%s[\s{.:,]" % cls, docs):
            result.fail("slposestudiodocs.h: .%s is a kit class (ssnewuikitstyle.cpp): name ours apart" % cls)
    result.summary = "classic gone, names routed, %d controller ids in their documents" % ids
