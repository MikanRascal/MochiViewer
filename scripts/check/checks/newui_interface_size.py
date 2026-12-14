"""#703 decision 16: the default interface size (Automatic) rule and its wiring."""
import os
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET

NAME = 'newui-interface-size'
STAGE = 'source'
DESCRIPTION = 'Automatic interface size: screen/system-scale rule, migration, Settings row and window wiring'
GUARDS = 'A 4K screen at 100% left at a 2 mm interface, a saved size lost on update, Automatic not recalculated on another monitor.'


def setting(root, key):
    children = list(root.find('map'))
    for i, node in enumerate(children[:-1]):
        if node.tag == 'key' and node.text == key:
            entry = list(children[i + 1])
            return {entry[j].text: entry[j + 1] for j in range(0, len(entry) - 1, 2)}
    return None


def run(ctx, result):
    settings = ET.parse(ctx.path('indra/newview/app_settings/settings.xml')).getroot()
    mode = setting(settings, 'UIScaleMode')
    if mode is None:
        result.fail('settings.xml: UIScaleMode missing')
    elif mode['Persist'].text != '1' or mode['Type'].text != 'S32' or mode['Value'].text != '-1':
        result.fail('settings.xml: UIScaleMode must persist as S32 with -1 (not yet resolved) as its default')
    window = open(ctx.path('indra/newview/llviewerwindow.cpp')).read()
    for needle, why in (('applyAutomaticUIScale()', 'Automatic not applied'),
                        ('uisize::endsAutomatic', 'a size chosen by hand does not end Automatic'),
                        ('uisize::resolveMode', 'saved size not migrated'),
                        ('uisize::automaticScale', 'Automatic rule not used'),
                        ('getDisplaySizePixels', 'the screen size is not read')):
        if needle not in window:
            result.fail('llviewerwindow.cpp: ' + why + ' (' + needle + ')')
    # Recalculated when the window changes screen or the system scale changes.
    for handler in ('handleDPIChanged', 'handleDisplayChanged'):
        body = re.search(r'bool LLViewerWindow::' + handler + r'\([^)]*\)\s*\{(.*?)\n\}', window, re.S)
        if not body or 'applyAutomaticUIScale' not in body.group(1):
            result.fail('llviewerwindow.cpp: ' + handler + ' does not recalculate Automatic')
    prefs = open(ctx.path('indra/newview/llfloaterpreference.cpp')).read()
    for needle in ('Pref.InterfaceSize', 'uisize::choices', 'uisize::parseChoice', 'getControl("UIScaleMode")'):
        if needle not in prefs:
            result.fail('llfloaterpreference.cpp: ' + needle + ' missing')
    advanced = open(ctx.path('indra/newview/skins/default/xui/en/panel_preferences_advanced.xml')).read()
    if 'name="ui_size_combo"' not in advanced or 'function="Pref.InterfaceSize"' not in advanced:
        result.fail('panel_preferences_advanced.xml: Interface size row missing')
    adapter = open(ctx.path('indra/newview/ssnewuiprefsadapter.cpp')).read()
    if 'uisize::sliderRowModified' not in adapter or 'LLSD("auto")' not in adapter:
        result.fail('ssnewuiprefsadapter.cpp: the UI size row is Changed under Automatic, or its reset does not return to Automatic')
    catalog = open(ctx.path('indra/newview/ssnewuiprefscatalog.h')).read()
    if not re.search(r'"ui_size_combo", "combo_box", "Interface size", "", "code-bound / action", "Interface", "Size"', catalog):
        result.fail('ssnewuiprefscatalog.h: Interface size row not in Settings, Interface › Size and tips › Size')
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='interface-size-', dir=scratch) as directory:
        # Plain and fast-math (the viewer's /fp:fast): a garbage scale must never reach a NaN compare.
        for tag, flags in (('plain', ['-O0']), ('fast-math', ['-O2', '-ffast-math'])):
            executable = os.path.join(directory, 'interface-size-' + tag)
            command = ['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-Wall', '-Werror'] + flags + [
                       '-I' + ctx.path('indra/newview'), ctx.path('scripts/check/test_newui_interface_size.cpp'), '-o', executable]
            build = subprocess.run(command, capture_output=True, text=True)
            if build.returncode:
                result.fail(tag + ': ' + build.stdout + build.stderr)
                return
            fixture = subprocess.run(['nice', '-n', '19', executable], capture_output=True, text=True, timeout=60)
            if fixture.returncode:
                result.fail(tag + ': ' + (fixture.stdout + fixture.stderr)[-4000:])
                return
    result.summary = fixture.stdout.strip() + ' (plain and fast-math)'
