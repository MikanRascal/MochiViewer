"""Native Preferences retains the frozen design inventory and every current source addition."""
import os
import re
import subprocess
import tempfile

NAME = 'newui-prefs'
STAGE = 'source'
DESCRIPTION = 'Preferences catalog, universal navigation, scopes and CPU behavior'
GUARDS = 'Missing Preferences placements, silently lost additions, incorrect scope filters or search boundaries.'


def run(ctx, result):
    controller = open(ctx.path('indra/newview/ssnewuiprefs.cpp')).read()
    adapter = open(ctx.path('indra/newview/ssnewuiprefsadapter.cpp')).read()
    routing = open(ctx.path('indra/newview/ssnewuisettingsroutes.h')).read()
    # LLControlGroup::getControl returns LLControlVariablePtr, unlike the raw
    # LLUICtrl::getControlVariable. auto* cannot deduce through LLPointer conversion.
    for filename, source in [('ssnewuiprefs.cpp', controller), ('ssnewuiprefsadapter.cpp', adapter)]:
        if re.search(r'\bauto\s*\*\s+\w+\s*=\s*[^;{}]*?(?:\.|->)\s*getControl\s*\(', source, re.S):
            result.fail(filename + ': auto* used with LLPointer-returning getControl')
    for callback in ('toggle', 'edit', 'action', 'reset', 'prepare', 'binding', 'invert', 'area', 'tab', 'result', 'expand', 'featureToggle', 'graphicsPreset', 'liveCosts', 'stop', 'zeroToggle'):
        if 'BindEventCallback("' + callback + '"' not in controller:
            result.fail('Native Preferences callback missing: ' + callback)
    # A select built by sync()'s markup fires a change for its FIRST option while it is parsed: Upscaling's
    # "Off (native)" turned upscaling off whenever the Graphics rows were rebuilt (owner report 2026-11-29).
    # Every select callback ignores changes while sync() builds markup.
    if 'building(mBuildingMarkup)' not in controller or controller.count('if (mBuildingMarkup) return;') < 4:
        result.fail('Select callbacks (edit, graphicsPreset, controllerInput, debugScopeChanged) must ignore changes while sync() rebuilds markup (mBuildingMarkup)')
    # The search results page (ssnewuiprefssearch.h): its own page, the page's row builders, Esc,
    # debounce, the field bound to the window's own query (owner report 2026-11-28).
    for contract in ('m.Bind("search", &mSearch)', 'BindEventCallback("searchMore"', 'ssprefs::searchBody(', 'ssprefs::resultRows(',
                     'ssprefs::kSearchDebounce', 'KEY_ESCAPE', 'leaveResultsByKey()', 'mRestoreScroll', '"setting:"', '"page:"'):
        if contract not in controller:
            result.fail('Settings search results page not wired: ' + contract)
    search = open(ctx.path('indra/newview/ssnewuiprefssearch.h')).read()
    if 'ssprefs::row(' not in search or 'ownedActions(' not in search:
        result.fail('Search results must draw each setting with the page builders (ssprefs::row / ownedActions), not copies')
    docs = open(ctx.path('indra/newview/ssnewuiwindowdocs.h')).read()
    prefs_doc = docs[docs.index('kPrefsRml'):docs.index('kMetricMonitorRml')]
    # #703 Apply is greyed while nothing waits to be applied: its disabled attribute follows the pending
    # count (edits since the last Apply, not the Changed count of differences from defaults), and a
    # plain <button> has no :disabled, so the style reads the attribute.
    if 'id="prefsApply"' not in prefs_doc or 'data-attrif-disabled="pending == 0"' not in prefs_doc.split('id="prefsApply"', 1)[1].split('>', 1)[0]:
        result.fail('Settings Apply must be disabled while nothing is pending (data-attrif-disabled="pending == 0")')
    apply_tag = prefs_doc.split('id="prefsApply"', 1)[1].split('>', 1)[0] if 'id="prefsApply"' in prefs_doc else ''
    if 'data-class-off="pending == 0"' not in apply_tag:
        result.fail('Settings: Apply greys as the kit greys a button (.nbtn.off, data-class-off="pending == 0")')
    # stage 3 step 1: the frame on the shared parts (decision 26): the footer is the kit's, its buttons the kit's action
    # buttons with OK the filled one last; the search is the kit's search field (its clear button the host's); Cancel
    # promises no key (Esc lets the window go, rule 2.7; it never closes it)
    foot = re.search(r'<div id="prefsFooter"[^>]*>(.*?)</div>\n', prefs_doc, flags=re.S)
    if not foot or 'class="wfoot"' not in foot.group(0) or 'class="spacer"' not in foot.group(1):
        result.fail('Settings: the footer is the kit\'s (.wfoot: the caption, a spacer, the buttons)')
    else:
        buttons = re.findall(r'<button[^>]*class="([^"]*)"', foot.group(1))
        if not buttons or any('nbtn' not in c.split() for c in buttons) or 'accent' not in buttons[-1].split():
            result.fail('Settings: the footer\'s buttons are .nbtn, the filled one (OK) last')
        if '(Esc)' in foot.group(1):
            result.fail('Settings: Cancel promises Esc, but Esc lets the window go and never closes it (rule 2.7)')
    if not re.search(r'id="prefsFind" class="[^"]*\bwsearch\b', prefs_doc) or 'class="fclr"' not in prefs_doc or 'clearSearch()' in prefs_doc:
        result.fail('Settings: the search is the kit\'s search field (.wsearch, its .fclr cleared by the host, no clearSearch event)')
    if '<whead><div id="prefsFind"' not in prefs_doc or 'prefsTools' in prefs_doc:
        result.fail('Settings: the search and Changed sit in the kit header\'s row (<whead>tools</whead>), not laid over it')
    # stage 3: the rows a page drew are bound by slot (ssprefs::RowSlots) in the viewer and the lab alike, and the
    # bound rows follow only the markup that is shown (syncRows after each build's apply)
    ctrl = open(ctx.path('indra/newview/ssnewuiprefs.cpp')).read()
    lab = open(ctx.path('indra/rmluilab/rmluilab_newui.cpp')).read()
    if 'ssprefs::bindRows(m, mRows)' not in ctrl or ctrl.count('CollectRows collect(slots)') != 2 or ctrl.count('syncRows(slots)') != 2:
        result.fail('Settings: the page and the search results collect their rows (CollectRows) and bind them (bindRows, syncRows)')
    if 'GetElementById("number-"' in ctrl.replace('else if (auto* label = doc->GetElementById("number-"', ''):
        result.fail('Settings: a number\'s words reach the page through showNumber (a bound row\'s {{caption}} is never overwritten)')
    view = open(ctx.path('indra/newview/ssnewuiprefsview.h')).read()
    if 'data-attr-min' in view or 'data-attr-max' in view or 'data-attr-step' in view or 'labPrefsSliderCheck(d[0])' not in lab:
        result.fail('Settings: a bound slider\'s bounds and step are markup, only its value bound (an attribute applied before them is clamped or rounded by the old ones); the lab\'s newui-prefssound measures its thumbs')
    if 'ssprefs::showNumber(mRows' not in ctrl or 'ssprefs::showNumber(gPrefs.rows' not in lab:
        result.fail('Settings: a moved number answers with its words and value together (ssprefs::showNumber), or the slider jumps back mid-drag')
    if 'GetAttribute<Rml::String>("type", "") == "range"' not in ctrl:
        result.fail('Settings: a bound range input\'s echoed change (the value it already has) is no edit, for every kind of slider')
    if ctrl.count('ssprefs::userChange(event)') < 2:
        result.fail('Settings: edit and stop act only on the user\'s change (ssprefs::userChange: a bound slider\'s own clamped value is not an edit)')
    if 'labPrefsEventAudit' not in lab or 'ssprefs::userChange(e)' not in lab:
        result.fail('Settings: the lab\'s event audit (newui-prefsevents) judges events by the viewer\'s own rule (ssprefs::userChange)')
    if 'ssprefs::bindRows(m, p.rows)' not in lab or 'CollectRows collect(slots)' not in lab:
        result.fail('Settings: the lab binds the rows its page drew as the viewer does (bindRows, CollectRows)')
    if not re.search(r'id="prefsChanged" class="nbtn"', prefs_doc):
        result.fail('Settings: Changed is the kit\'s action button (.nbtn, .on while it filters)')
    # #703 a select is as wide as its value, its open list as its longest option (ssnewuiselect.h), in every session
    host = open(ctx.path('indra/newview/ssrmluihost.cpp')).read()
    if 'ssnewui::registerFittedSelect()' not in host:
        result.fail('ssrmluihost.cpp must register the kit select (ssnewui::registerFittedSelect): lists cut their options off')
    if 'changedCount' in prefs_doc.split('id="prefsApply"', 1)[1].split('>', 1)[0]:
        result.fail('Settings Apply must follow pending edits, not the Changed count')
    if 'data-value="search"' not in prefs_doc or 'prefsMatches' in prefs_doc or 'prefsMatches' in controller:
        result.fail('Settings search field must bind "search"; the old match strip (prefsMatches) is retired')
    if re.search(r'searchChanged\s*&&[^;]*jump\(', controller):
        result.fail('Typing must not jump the page to the first match (the old search moved area/tab per keystroke)')
    for alias in ('preferences', 'prefs_graphics_advanced', 'prefs_view_advanced', 'prefs_proxy'):
        if 'name == "' + alias + '"' not in routing:
            result.fail('Preferences entry point bypasses the native route: ' + alias)
    if re.search(r'gSaved(?:PerAccount)?Settings\s*\.\s*(?:set|reset|declare)', adapter):
        result.fail('Preferences adapter writes a settings group directly instead of the original control/callback')
    for contract in ('commitCandidate', 'mPrevalidator.validate', 'mValidateSignal', 'onBtnOK', 'onBtnCancel', 'onGridSelect(list, false)', 'mMouseDownSignal', 'prearrangeList'):
        if contract not in adapter:
            result.fail('Original Preferences behavior no longer connected: ' + contract)
    catalog = subprocess.run(['nice', '-n', '19', 'python3', ctx.path('scripts/ui/prefs_catalog.py'), '--check'],
                             text=True, capture_output=True)
    if catalog.returncode:
        result.fail(catalog.stdout + catalog.stderr)
        return
    # r4: every visible Settings row has its tip card text, short enough for the card (settings_tips.py
    # lists any justified exception in EXEMPT).
    tips = subprocess.run(['python3', ctx.path('scripts/ui/settings_tips.py'), '--check'], text=True, capture_output=True)
    if tips.returncode:
        result.fail(tips.stdout + tips.stderr)
    # Small, serial, dependency-free CPU fixture; never a viewer object or configured build.
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='prefs-check-', dir=scratch) as directory:
        executable = os.path.join(directory, 'prefs-model')
        command = ['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0',
                   '-I' + ctx.path('indra/newview'), ctx.path('scripts/check/test_newui_prefs.cpp'), '-o', executable]
        build = subprocess.run(command, text=True, capture_output=True)
        if build.returncode:
            result.fail(build.stdout + build.stderr)
            return
        fixture = subprocess.run(['nice', '-n', '19', executable], text=True, capture_output=True)
        if fixture.returncode:
            result.fail(fixture.stdout + fixture.stderr)
            return
        searcher = os.path.join(directory, 'prefs-search')
        build = subprocess.run(['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0', '-Wall', '-Wextra',
                                '-I' + ctx.path('indra/newview'), ctx.path('scripts/check/test_newui_prefs_search.cpp'), '-o', searcher],
                               text=True, capture_output=True)
        if build.returncode:
            result.fail(build.stdout + build.stderr)
            return
        searched = subprocess.run(['nice', '-n', '19', searcher], text=True, capture_output=True)
        if searched.returncode:
            result.fail(searched.stdout + searched.stderr)
            return
    result.summary = catalog.stdout.strip() + '; ' + fixture.stdout.strip() + '; ' + searched.stdout.strip()
