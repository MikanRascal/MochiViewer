"""Settings owner round3: retained page/index/tree and original authority contracts."""
import os,subprocess,tempfile
NAME='settings-round3'
STAGE='source'
DESCRIPTION='Settings round3 indexed Debug, retained graphs and active-only GPU tree'
GUARDS='Page/geometry rebuild churn, hidden settings, stale GPU passes and removed credits.'
def run(ctx,result):
    generated=subprocess.run(['python3',ctx.path('scripts/ui/settings_round3_ranges.py'),'--check'],capture_output=True,text=True)
    if generated.returncode:result.fail(generated.stderr or generated.stdout)
    source=open(ctx.path('indra/newview/ssnewuisettingspanels.cpp')).read()
    graph=source[source.index('    void graphs('):source.index('    void tree(')]
    if 'SetInnerRML' in graph:result.fail('Graph updates must retain page/controls')
    if 'sssettings::CallbackGate::Update updating(m->callbacks)' not in source or 'm->callbacks.accept' not in source:result.fail('Backend form refresh must not call edit callbacks')
    for term in ('applyToAll','isHiddenFromSettingsEditor','ctrl->setValue(','resetToDefault(true)','DebugSettingsHideDefault'):
        if term not in source:result.fail('Missing original setting authority: '+term)
    import re
    for filename in ('ssnewuiprefs.cpp','ssnewuimetrics.cpp','ssnewuisettingspanels.cpp'):
        code=open(ctx.path('indra/newview/'+filename)).read()
        if re.search(r'auto\s*\*[^;=]*=[^;]*(?:getControl\(|StatType[^;]*getInstance\()',code):result.fail('Owning API deduced as raw pointer: '+filename)
    if '"debugNotation", notationText(current))' not in source:result.fail('LLSD scalar strings must round-trip quoted notation')
    # Debug description fold (owner r6): Show more / Show less toggles that one description in place --
    # no rebuilt markup, no click reaching the value controls -- the decision is measured after layout,
    # and what the user opened survives a rebuilt document (cleared only on a new visit to the page).
    at=source.find('    bind("debugMore",')
    more=source[at:source.index('    bind("debugBool",')] if at>=0 else ''
    if not more or 'SetInnerRML' in more or 'StopPropagation' not in more or 'folds.toggle(' not in more:result.fail('Show more must toggle in place and stop the click')
    if 'UpdateDocument()' not in source or 'GetLineHeight()' not in source or 'sssettings::descriptionFold(' not in source:result.fail('The description fold must be measured after layout')
    sync=source[source.index('bool SSNewUISettingsPanels::sync('):source.index('bool SSNewUISettingsPanels::leave(')]
    if sync.count('folds.clear()')!=1 or 'if (m->area != area)\n            m->folds.clear();' not in sync:result.fail('Opened descriptions must survive a rebuilt document and clear only on a new visit')
    about=source[source.index('    void about('):source.index('    void debug(')]
    for forbidden in ('alchemy_supporter_names','contrib_names','alchemy_credits_tab','sl_credits_tab'):
        if forbidden in about or forbidden in open(ctx.path('indra/newview/skins/default/xui/en/floater_about.xml')).read():result.fail('Removed credit list returned: '+forbidden)
    scratch=os.path.expanduser('~/.cache/slipstream-build-tmp/settings-round3');os.makedirs(scratch,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch,prefix='cpu-') as directory:
        executable=os.path.join(directory,'round3')
        build=subprocess.run(['nice','-n','19',os.environ.get('CXX','c++'),'-std=c++17','-O0','-Wall','-Wextra','-Werror','-I'+ctx.path('indra/newview'),'-I'+ctx.path('indra/llcommon'),ctx.path('scripts/check/test_settings_round3.cpp'),'-o',executable],env=dict(os.environ,TMPDIR=directory),capture_output=True,text=True)
        if build.returncode:result.fail(build.stderr);return
        fixture=subprocess.run(['nice','-n','19',executable],capture_output=True,text=True)
        if fixture.returncode:result.fail(fixture.stderr+fixture.stdout);return
        result.summary=fixture.stdout.strip()
