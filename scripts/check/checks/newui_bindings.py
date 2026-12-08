"""Every Settings row with a setting reaches an original control bound to that setting.

The native Settings window applies a row through the original (classic) control it names: owner
floater -> ancestor path -> instance name (ssnewuiprefsadapter.cpp SSNewUIPrefsSession::view). A row
whose path finds no control, or a control bound to another setting (or none), shows a switch that
changes nothing. This resolves every catalog placement against the XUI the viewer builds and checks
the control's control_name; and it guards the adapter's checkbox rules: a checkbox reads and flips
its SETTING (not the widget, which can lose the setting's value), and a commit is verified.
"""
import importlib.util
import json

NAME = 'newui-bindings'
STAGE = 'source'
DESCRIPTION = 'Settings rows resolve to an original control bound to their setting; checkboxes flip the setting'
GUARDS = ('A Settings switch that changes nothing (2026-11-25: "Pause rendering while not focused" ticked and '
          'unticked in Settings > Graphics > Display while the setting stayed where it was).')

KINDS = {'check_box', 'slider', 'slider_bar', 'spinner', 'combo_box', 'radio_group'}


def run(ctx, result):
    spec = importlib.util.spec_from_file_location('prefs_catalog', ctx.path('scripts/ui/prefs_catalog.py'))
    import sys
    sys.path.insert(0, ctx.path('scripts/ui'))
    try:
        catalog = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(catalog)
        paths = catalog.source_paths()
    finally:
        sys.path.pop(0)
    data = json.load(open(ctx.path('design/prefs-impl/catalog.json'), encoding='utf-8'))
    checked = 0
    for row in data['controls']:
        if not row['binding'] or row['kind'] not in KINDS or not row['name']:
            continue
        candidates = paths.get((row['file'], row['name']))
        if candidates is None:
            continue   # (meta windows: not a Preferences source file)
        wanted = list(row['ancestors'])
        matches = [node for trail, node, instance in candidates if trail[1:] == wanted and instance == row['instance_name']]
        if len(matches) <= row['occurrence']:
            result.fail('%s %s (%s): no original control at %s' % (row['file'], row['name'], row['area'], '/'.join(wanted)))
            continue
        node = matches[row['occurrence']]
        if node.get('control_name') != row['binding']:
            result.fail('%s %s (%s): the original control is bound to %r, the row to %r'
                        % (row['file'], row['name'], row['area'], node.get('control_name'), row['binding']))
            continue
        checked += 1
    adapter = open(ctx.path('indra/newview/ssnewuiprefsadapter.cpp'), encoding='utf-8').read()
    controller = open(ctx.path('indra/newview/ssnewuiprefs.cpp'), encoding='utf-8').read()
    for needle in ('variable->getValue().asBoolean() != value.asBoolean()',
                   'the control\'s commit did not reach', 'edit refused: ', 'had no setting bound', ') greyed: original control '):
        if needle not in adapter:
            result.fail('ssnewuiprefsadapter.cpp: checkbox rule missing: ' + needle)
    if 'const bool was = mSession.read(p).checked;' not in controller or 'mSession.edit(p, was ? "false" : "true")' not in controller:
        result.fail('ssnewuiprefs.cpp: a checkbox toggle must flip the setting read at the click, not a cached state')
    if 'BackgroundPauseRendering' not in json.dumps([r['binding'] for r in data['controls']]):
        result.fail('catalog: the background pause row is gone')
    result.summary = '%d setting rows resolve to their bound original control; checkbox rules in place' % checked
