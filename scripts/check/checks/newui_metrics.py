"""Source/data contract and serial CPU coverage for Settings metrics and monitors."""
import json
import os
import subprocess
import tempfile
NAME='newui-metrics'
STAGE='source'
DESCRIPTION='Settings metric histories, GPU taxonomy, absorbed coverage and monitor routing'
GUARDS='Invented traces, missing absorbed controls, additive GPU totals and unbounded history/DOM.'
def run(ctx,result):
    catalog=json.load(open(ctx.path('design/prefs-impl/catalog.json')))
    if len(catalog['meta_coverage']) != 170: result.fail('Frozen 170-placement perfstats contract changed')
    for owner in ('performance','stats','scene_load_stats','lagmeter','about','settings_debug','report_bug','sl_telemetry'):
        if not any(row['owner']==owner for row in catalog['controls']): result.fail('Absorbed owner missing: '+owner)
    routes=open(ctx.path('indra/newview/ssnewuiwindow.cpp')).read()
    if 'settingsDestination(name)' not in routes or 'kind != "settings_monitor"' not in routes: result.fail('Settings/monitor replacement gate missing')
    capture=open(ctx.path('indra/newview/ssnewuimetrics.cpp')).read()
    if 'mGpuMutex' not in capture or 'source.rawCapturing()' not in capture or 'Validity::Partial' not in capture: result.fail('Read-only GPU snapshot validity contract missing')
    scratch=os.path.expanduser('~/.cache/slipstream-build-tmp');os.makedirs(scratch,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='metrics-check-',dir=scratch) as directory:
        executable=os.path.join(directory,'metrics')
        command=['nice','-n','19',os.environ.get('CXX','c++'),'-std=c++17','-O0','-I'+ctx.path('indra/newview'),ctx.path('scripts/check/test_newui_metrics.cpp'),'-o',executable]
        build=subprocess.run(command,capture_output=True,text=True)
        if build.returncode:result.fail(build.stdout+build.stderr);return
        fixture=subprocess.run(['nice','-n','19',executable],capture_output=True,text=True)
        if fixture.returncode:result.fail(fixture.stdout+fixture.stderr);return
    result.summary=fixture.stdout.strip()+'; 170 frozen perfstats placements mapped'
