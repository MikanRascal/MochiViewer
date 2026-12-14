"""Compact Settings tabs, dependencies, original actions and existing GPU work badges."""
import csv,importlib.util,json,os,subprocess,tempfile
NAME='newui-prefs-layout'
STAGE='source'
DESCRIPTION='compact Settings reachability, dependencies, numeric sliders and cost accounting'
GUARDS='Hidden-tab targets, lost controls, generic action rows, wrong parent gates and additive GPU claims.'
def run(ctx,result):
    catalog=json.load(open(ctx.path('design/prefs-impl/catalog.json')))
    if any(not row.get('tab') for row in catalog['controls']):result.fail('Placement missing a tab')
    renderer=open(ctx.path('indra/newview/ssnewuiprefsview.h')).read()
    if '"Run"' in renderer or 'Action / service' in renderer:result.fail('Generic action rows returned')
    adapter=open(ctx.path('indra/newview/ssnewuiprefsadapter.cpp')).read()
    if 'LLControlVariablePtr variable' not in open(ctx.path('indra/newview/ssnewuiprefs.cpp')).read():result.fail('Owner real-build owning pointer correction lost')
    if '!tabs->selectTabPanel(panel)' not in adapter or 'mTabSelections' not in adapter or 'if (!permitted(p)) return false;' not in adapter:result.fail('Original tab validation/selection or dependency gate bypassed')
    native=open(ctx.path('indra/newview/ssnewuiprefs.cpp')).read()
    jump=native[native.index('    void jump(int index)'):native.index('    void toggleFeature(int index)')]
    if jump.index('selectNativeTab')>jump.index('chooseArea') or any(key not in native for key in ('KEY_LEFT','KEY_RIGHT','KEY_HOME','KEY_END','mFocusTab')):result.fail('Search must validate/select source tab before reveal; preserve tab keyboard focus')
    spec=importlib.util.spec_from_file_location('settings_layout',ctx.path('scripts/ui/settings_layout.py'));module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    registry={row['raw_id']:row['kind'] for row in csv.DictReader(open(ctx.path('design/perfstats-options/gpu-scopes.csv')))}
    for key,passes,_ in module.COSTS:
        for scope in passes.split('|'):
            if not scope or scope=='$graphics-span':continue
            if scope not in registry:result.fail('Unknown cost scope '+scope)
            elif 'boundary' in registry[scope] or 'derived sum' in registry[scope]:result.fail('Non-duration source used for cost '+scope)
    scratch=os.path.expanduser('~/.cache/slipstream-build-tmp');os.makedirs(scratch,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='prefs-layout-',dir=scratch) as directory:
        exe=os.path.join(directory,'layout')
        build=subprocess.run(['nice','-n','19',os.environ.get('CXX','c++'),'-std=c++17','-O0','-I'+ctx.path('indra/newview'),ctx.path('scripts/check/test_newui_prefs_layout.cpp'),'-o',exe],text=True,capture_output=True,env=dict(os.environ,TMPDIR=directory))
        if build.returncode:result.fail(build.stdout+build.stderr);return
        fixture=subprocess.run(['nice','-n','19',exe],text=True,capture_output=True)
        if fixture.returncode:result.fail(fixture.stdout+fixture.stderr);return
    result.summary=fixture.stdout.strip()
