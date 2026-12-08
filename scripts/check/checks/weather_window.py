"""Regression guard for the Weather window (#783), native only (#1669).

The Weather window is a native RmlUi window in every UIRenderer mode (slweatherview.cpp, its document
slweatherdoc.h, hosted by ssnativewindows.cpp through the RmlUi host); its classic floater is gone. This
check keeps it that way and keeps the window whole:
 - the document: balanced, one data model, every {{variable}}, data-* expression and event callback bound
   (camera_rml's rules), counting the names the view binds from its tables (tg_*, sl_* / tx_*);
 - every setting the classic floater had is still a control (parity), every slider has its input id and
   every switch its flip(N);
 - the classic floater stays deleted (class, XUI file, registration, drawlist entry, Floater.* calls);
 - every entry point opens the native window: World > Weather and the "weather" toolbar command
   (Weather.Toggle / Weather.IsOpen, registered in llviewermenu.cpp), the SLURL handler (sl_weather);
 - the RmlUi host runs the native windows (documents, sync, release, the mode-0 frame and the request).
"""
import os
import re

from checks import camera_rml

NAME = "weather-window"
STAGE = "source"
DESCRIPTION = "the Weather window: native only, its document bound, every classic control and entry point kept"
GUARDS = "A classic Weather floater coming back, a dead control or setting lost in the native one, an entry point opening nothing."

VIEW = "indra/newview/slweatherview.cpp"
DOC = "indra/newview/slweatherdoc.h"
PANEL = "indra/newview/slweatherpanel.cpp"
NATIVE = "indra/newview/ssnativewindows.cpp"
HOST = "indra/newview/ssrmluihost.cpp"
MENU = "indra/newview/skins/default/xui/en/menu_viewer.xml"
COMMANDS = "indra/newview/app_settings/commands.xml"
VIEWERMENU = "indra/newview/llviewermenu.cpp"
FLOATERREG = "indra/newview/llviewerfloaterreg.cpp"
DRAWLIST = "indra/newview/ssrmluiclassic_drawlist.inc"
CMAKE = "indra/newview/CMakeLists.txt"

# Every setting the classic floater (floater_sl_weather.xml + slfloaterweather.cpp) read or wrote.
CLASSIC_SETTINGS = [
    "WeatherMasterEnabled", "WeatherEnabled", "WeatherType", "WeatherIntensity", "WeatherRainFall", "WeatherSnowFall",
    "WeatherPrecipVariation", "WeatherWindDirection", "WeatherWindSpeed", "WeatherWindVariation", "WeatherWindDirVariation",
    "WeatherWindGustiness", "WeatherTransitionSeconds", "WeatherStorm", "WeatherWetSurfaces", "RenderVKWeatherRunoff",
    "WeatherSnowCoating", "RenderVKWeatherAvatarShelter", "RenderVKWaterWaves", "WeatherSnowMaxDepth", "WeatherAudio",
    "WeatherAudioVolume", "WaterAudioVolume", "WeatherAllowRegion", "WeatherFromEnvironment", "WeatherParcelSnowShare",
    "WeatherParcelSnowDepth", "WeatherParcelSnowRate", "WeatherParcelSnowRateFromFall", "WeatherParcelSnowSince",
]
# The classic floater's notifications (its confirmations and refusals).
NOTIFICATIONS = ["WeatherParcelSnowInvalid", "WeatherParcelTagInvalid", "WeatherParcelNoTag", "WeatherParcelTooLong",
                 "WeatherParcelClearConfirm", "WeatherParcelExportConfirm"]
GONE_FILES = ["indra/newview/slfloaterweather.cpp", "indra/newview/slfloaterweather.h",
              "indra/newview/skins/default/xui/en/floater_sl_weather.xml"]


def read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8") as f:
        return f.read()


def run(ctx, result):
    problems = []
    try:
        view, doc, panel, native, host = (read(ctx, p) for p in (VIEW, DOC, PANEL, NATIVE, HOST))
        menu, commands, viewermenu, floaterreg = (read(ctx, p) for p in (MENU, COMMANDS, VIEWERMENU, FLOATERREG))
        drawlist, cmake = read(ctx, DRAWLIST), read(ctx, CMAKE)
    except OSError as e:
        result.fail("cannot read: %s" % e)
        return

    # ---- the document ----
    toggles = re.findall(r'\{"(tg_\w+)", "(\w+)"\}', view)
    sliders = re.findall(r'\{"(\w+)", "(\w+)", [-0-9.]+f, [-0-9.]+f, [-0-9.]+f, \d+\}', view)
    if len(toggles) < 11 or len(sliders) < 12:
        problems.append("%s: the switch / slider tables were not found (%d switches, %d sliders)" % (VIEW, len(toggles), len(sliders)))
    table_names = {t for t, _ in toggles} | {"sl_" + n for n, _ in sliders} | {"tx_" + n for n, _ in sliders}
    for p in camera_rml.document_problems(ctx, VIEW, "kWeatherRml", DOC):
        m = re.match(r"unbound variable '(\w+)'", p)
        if m and m.group(1) in table_names:
            continue
        problems.append(p)
    rml = camera_rml.rml_of(doc, "kWeatherRml") or ""
    for name, _ in sliders:
        if 'id="r_%s"' % name not in rml or 'data-value="sl_%s"' % name not in rml:
            problems.append("%s: the slider %r has no <input id=\"r_%s\" data-value=\"sl_%s\"> (its greying needs the id)" % (DOC, name, name, name))
    for i, (var, _) in enumerate(toggles):
        if 'data-class-on="%s" data-event-click="flip(%d)"' % (var, i) not in rml:
            problems.append("%s: the switch %r (#%d) is not drawn with flip(%d)" % (DOC, var, i, i))
    for fid in re.findall(r'"(\w+Field)"', view):
        if 'id="%s"' % fid not in rml:
            problems.append("%s: the field %r is not in the document" % (DOC, fid))
    if "<whead/>" not in rml or "<wgrip/>" not in rml or 'class="window"' not in rml:
        problems.append("%s: the window frame (<whead/>, <wgrip/>, body.window) is missing" % DOC)
    if len(re.findall(r'\btitle="', rml)) < 30:
        problems.append("%s: the classic tooltips (title=) are missing" % DOC)

    # ---- parity: every classic setting and notification ----
    code = view + panel
    for s in CLASSIC_SETTINGS:
        if '"%s"' % s not in code:
            problems.append("the classic setting %s is no longer read or written by the Weather window" % s)
    for n in NOTIFICATIONS:
        if '"%s"' % n not in panel:
            problems.append("%s: the notification %s is no longer used" % (PANEL, n))
    for needle, why in (("saveToFile", "the master switch is saved at once"),
                        ('"WeatherSnowFall" : "WeatherRainFall", -1.f', "the intensity hands the rate back to itself"),
                        ("kBlizzardWind", "the blizzard preset raises the wind"),
                        ("getRecommendedValue(\"RenderVKWaterWaves\")", "water effects pick the preset's level"),
                        ("GP_LAND_CHANGE_IDENTITY", "the parcel export checks the description right"),
                        ("DB_PARCEL_DESC_LEN", "the parcel export checks the description length")):
        if needle not in panel:
            problems.append("%s: %s (%s) is gone" % (PANEL, why, needle))
    if 'IsPseudoClassSet("focus")) continue' not in view:
        problems.append("%s: a field being typed in is no longer left alone by the refresh" % VIEW)

    # ---- the classic floater stays deleted ----
    for rel in GONE_FILES:
        if os.path.exists(ctx.path(rel)):
            problems.append("%s exists again: the Weather window is native only (#1669)" % rel)
    if "SLFloaterWeather" in floaterreg or "floater_sl_weather" in floaterreg or "slfloaterweather" in floaterreg:
        problems.append("%s registers the classic Weather floater again" % FLOATERREG)
    if '"SLFloaterWeather"' in drawlist:
        problems.append("%s lists SLFloaterWeather (regenerate it: scripts/ui/gen_rmlui_drawlist.py)" % DRAWLIST)
    if "slfloaterweather" in cmake:
        problems.append("%s builds slfloaterweather again" % CMAKE)
    for f in ("slweatherview.cpp", "slweatherpanel.cpp", "ssnativewindows.cpp"):
        if "    %s\n" % f not in cmake:
            problems.append("%s does not build %s" % (CMAKE, f))

    # ---- the entry points ----
    item = re.search(r'name="weather_menu_item">(.*?)</menu_item_call>', menu, flags=re.S)
    if not item or 'function="Weather.Toggle"' not in item.group(1):
        problems.append("%s: World > Weather does not run Weather.Toggle" % MENU)
    if re.search(r'parameter="sl_weather"', menu):
        problems.append("%s: an item still opens the floater sl_weather (there is none)" % MENU)
    cmd = re.search(r'<command name="weather"(.*?)/>', commands, flags=re.S)
    if not cmd or 'execute_function="Weather.Toggle"' not in cmd.group(1) or 'is_running_function="Weather.IsOpen"' not in cmd.group(1):
        problems.append("%s: the weather command does not run Weather.Toggle / light by Weather.IsOpen" % COMMANDS)
    if "sl_weather" in commands:
        problems.append("%s still names the floater sl_weather" % COMMANDS)
    for fn, call in (("Weather.Toggle", "SLWeatherView::toggle()"), ("Weather.IsOpen", "SLWeatherView::isOpen()")):
        if not re.search(r'\.add\("%s", \[\]\(LLUICtrl\*, const LLSD&\) \{ (?:return )?%s; \}\)' % (re.escape(fn), re.escape(call)), viewermenu):
            problems.append("%s: %s is not registered (to %s)" % (VIEWERMENU, fn, call))
    if not re.search(r"floater_name == SLWeatherView::kName\)\s*\{\s*SLWeatherView::open\(\);\s*return true;", floaterreg):
        problems.append("%s: secondlife:///app/openfloater/sl_weather no longer opens the native window" % FLOATERREG)
    if '"sl_weather",' not in floaterreg:
        problems.append("%s: sl_weather left the clicked-link allowlist" % FLOATERREG)
    if 'kName = "sl_weather"' not in read(ctx, "indra/newview/slweatherview.h"):
        problems.append("slweatherview.h: the window's name is no longer sl_weather (links and scripts use it)")

    # ---- the host runs the native windows in every mode ----
    for needle in ("SSNativeWindows::documents(context)", "SSNativeWindows::sync(scale, glass)", "SSNativeWindows::release()",
                   "SSNativeWindows::busy(), loginRequested)", "demo.nativeRequested = true", "nativeRequested;"):
        if needle not in host:
            problems.append("%s: %s is gone (the native windows would not show with the classic UI)" % (HOST, needle))
    for needle, why in (("ssRmlUiRequestNativeWindows()", "the open asks the host to install"),
                        ("LLView::sPresentHook = &presentHook", "the layer's z slot under the classic UI"),
                        ("gMenuHolder && v == gMenuHolder", "menus stay above the windows"),
                        ("LLModalDialog::anyShown()", "classic modal dialogs stay above and keep the pointer"),
                        ("setKeyboardFocus(this)", "a field takes the keyboard"),
                        ("LLToolTipMgr::instance().show", "the tooltips"),
                        ("declareRectControl", "the window's rect is kept")):
        if needle not in native:
            problems.append("%s: %s (%s) is gone" % (NATIVE, why, needle))
    # The toolbar button and the menu must close it: "in front" is the z order, never the focus (the press on
    # the button itself takes the focus away first).
    toggle = re.search(r"void SSNativeWindows::toggle\(.*?\n\}", native, flags=re.S)
    if not toggle or "IsClassSet(\"active\")" in toggle.group(0) or "behind(" not in toggle.group(0):
        problems.append("%s: toggle decides 'in front' by the focus (the toolbar button could never close the window)" % NATIVE)
    if re.search(r"openFloater[^;{]*\boverride\b", native + view):
        problems.append("openFloater is not virtual: never mark it override")

    for p in problems:
        result.fail(p)
    if not problems:
        result.summary = ("native only; document bound (%d switches, %d sliders); %d classic settings, every entry point and the host hooks"
                          % (len(toggles), len(sliders), len(CLASSIC_SETTINGS)))
