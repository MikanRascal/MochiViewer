"""Regression guard for Photo Studio (#1669), native only.

Photo Studio is one RmlUi document in every UIRenderer mode (slphotostudioview.cpp, its document slphotostudiodoc.h,
a hosted document of the native windows' framework, ssnativewindows.cpp); its classic floater is gone. This check
keeps it that way and keeps the window whole:
 - the classic floater stays deleted (classes, XUI files, registrations, drawlist entries, Floater.* calls by name);
 - every entry point opens the native window: World > Photo Studio (F1), the photo_studio and scopes toolbar
   commands (PhotoStudio.* / Scopes.*, registered in llviewermenu.cpp), quick prefs, camera mode's rail and helpers,
   the SLURL handler by the old names;
 - the catalog still has every section and the settings Find and the history name (it replaced the page XUI);
 - the document binds what it shows: every {{variable}} and data-* name the markup reads is bound in slpsdoc::bind;
 - the window is hosted (SSNativeWindows::addDocument) and its plots go through the session-registered element.
"""
import re

NAME = "photo-studio-window"
STAGE = "source"
DESCRIPTION = "Photo Studio: native only, every entry point opens it, its document bound, the catalog whole"
GUARDS = "A classic Photo Studio floater coming back, an entry point opening nothing, a section or setting lost from the catalog."

NV = "indra/newview/"
GONE_FILES = [NV + f for f in (
    "slfloaterphotostudio.cpp", "slfloaterphotostudio.h", "slpanelphotostudiosection.cpp", "slpanelphotostudiosection.h",
    "slpanelphotostudioeffects.cpp", "slpanelphotostudioeffects.h", "slphotostudioscopes.cpp", "slphotostudioscopes.h",
    "slphotostudiodirectory.cpp", "slphotostudiodirectory.h", "slcolorwheelctrl.cpp", "slcolorwheelctrl.h",
    "skins/default/xui/en/floater_photo_studio.xml", "skins/default/xui/en/floater_photo_studio_history.xml",
    "skins/default/xui/en/floater_photo_studio_pane.xml", "skins/default/xui/en/floater_scopes.xml",
    "skins/default/xui/en/menu_photo_studio_curve_presets.xml", "skins/default/xui/en/menu_photo_studio_scopes_pane.xml",
    "skins/default/xui/en/panel_photo_studio_slot.xml", "skins/default/xui/en/panel_photo_studio_look.xml")]
# The sections the classic pages had (49), and the dropdown's twelve ids (saved in SLPhotoStudioPanels: never renamed).
SECTION_COUNT = 49
SECTION_IDS = ["look", "tone", "grading", "lens", "dof", "bloom", "film", "scene", "sky", "cam", "scopes", "effects"]
# Settings with special handling the classic panels had (vec3 rows, haze, curves, the day cycle).
KEY_SETTINGS = ["RenderExposure", "RenderVKHazeStartDistance", "RenderVKHazeMaxOpacity", "RenderColorGradeCurveMaster",
                "RenderSplitToneBalance", "RenderGlowLumWeights", "RenderColorGradeLift", "RenderColorGradeLUT"]


def read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


def exists(ctx, rel):
    try:
        open(ctx.path(rel)).close()
        return True
    except OSError:
        return False


def run(ctx, result):
    bad = []
    for rel in GONE_FILES:
        if exists(ctx, rel):
            bad.append("GONE: %s is back" % rel)
    reg = read(ctx, NV + "llviewerfloaterreg.cpp")
    for name in ("photo_studio", "photo_studio_pane", "photo_studio_history", "scopes"):
        if re.search(r'LLFloaterReg::add\("%s"' % name, reg):
            bad.append("GONE: llviewerfloaterreg.cpp registers a classic %s floater" % name)
        if '"%s"' % name not in reg:
            bad.append("SLURL: the handler no longer opens %s natively" % name)
    drawlist = read(ctx, NV + "ssrmluiclassic_drawlist.inc")
    for cls in ("SLFloaterPhotoStudio", "SLPanelPhotoStudioSection", "SLPanelPhotoStudioScopes", "SLColorWheelCtrl"):
        if '"%s"' % cls in drawlist:
            bad.append("GONE: the drawlist names %s" % cls)
    # entry points
    menu = read(ctx, NV + "skins/default/xui/en/menu_viewer.xml")
    m = re.search(r'name="Photo Studio".*?</menu_item_call>', menu, re.S)
    if not m or 'function="PhotoStudio.Toggle"' not in m.group(0):
        bad.append("ENTRY: World > Photo Studio does not run PhotoStudio.Toggle")
    commands = read(ctx, NV + "app_settings/commands.xml")
    for cmd, fn in (("lightbox", "PhotoStudio"), ("scopes", "Scopes")):  # (Photo Studio's command id stays "lightbox")
        c = re.search(r'<command name="%s".*?/>' % cmd, commands, re.S)
        if not c or 'execute_function="%s.Toggle"' % fn not in c.group(0) or 'is_running_function="%s.IsOpen"' % fn not in c.group(0):
            bad.append("ENTRY: the %s toolbar command does not use %s.Toggle / %s.IsOpen" % (cmd, fn, fn))
    viewermenu = read(ctx, NV + "llviewermenu.cpp")
    for fn in ("PhotoStudio.Toggle", "PhotoStudio.IsOpen", "Scopes.Toggle", "Scopes.IsOpen"):
        if '"%s"' % fn not in viewermenu:
            bad.append("ENTRY: %s is not registered in llviewermenu.cpp" % fn)
    if 'function="PhotoStudio.Toggle"' not in read(ctx, NV + "skins/default/xui/en/floater_quick_prefs.xml"):
        bad.append("ENTRY: quick prefs' Photo Studio button does not run PhotoStudio.Toggle")
    if "SLPhotoStudio::show()" not in read(ctx, NV + "sscamerarail.cpp"):
        bad.append("ENTRY: camera mode's rail does not open the native Photo Studio")
    for rel in ("sscamerarail.cpp", "sscamerapresets.cpp", "sscameralightctl.cpp", "sscamerarestore.cpp", "slspeedfov.cpp"):
        text = read(ctx, NV + rel)
        if "SLFloaterPhotoStudio" in text or '"photo_studio"' in text:
            bad.append("ENTRY: %s still reaches the classic floater" % rel)
    # the catalog
    cat = read(ctx, NV + "slphotostudiocatalog.h")
    sections = re.search(r"kSections\[\] = \{(.*?)\n\};", cat, re.S)
    if not sections or sections.group(1).count("\n    {") != SECTION_COUNT:
        bad.append("CATALOG: it no longer has the %d sections of the classic pages" % SECTION_COUNT)
    for key in KEY_SETTINGS:
        if '{ "%s",' % key not in cat:
            bad.append("CATALOG: setting %s is not in kSettings (Find and the history name it)" % key)
    studio = read(ctx, NV + "slphotostudio.cpp")
    for sid in SECTION_IDS:
        if '{ "%s", "' % sid not in studio:
            bad.append("SECTIONS: the panel list lost %s (a saved id)" % sid)
    # the document's bindings
    doc = read(ctx, NV + "slphotostudiodoc.h")
    bound = set(re.findall(r'(?:RegisterMember|Bind)\("([A-Za-z0-9_]+)"', doc))
    names = set()
    for expr in re.findall(r'\{\{(.*?)\}\}', doc) + re.findall(r'data-[a-z-]+="([^"]*)"', doc):
        for tok in re.findall(r"[A-Za-z_][A-Za-z0-9_]*", re.sub(r"'[^']*'", "", expr)):
            names.add(tok)
    loop_vars = {"p", "r", "w", "h", "l", "panes", "it_index", "true", "false", "size", "index", "pstudio"}
    for name in sorted(names - loop_vars):
        if name not in bound:
            bad.append("DOC: %s is read by the markup but not bound" % name)
    view = read(ctx, NV + "slphotostudioview.cpp")
    if "SSNativeWindows::addDocument(" not in view:
        bad.append("HOST: the view is not a hosted document of the native windows (SSNativeWindows::addDocument)")
    if "registerSessionElement" not in read(ctx, NV + "slphotostudioplot.h"):
        bad.append("PLOT: <psplot> is not registered for the RmlUi session")
    for b in bad:
        result.fail(b)
    result.summary = "native only, %d entry points, %d sections" % (8, SECTION_COUNT)
