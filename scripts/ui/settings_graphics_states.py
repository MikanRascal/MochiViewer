#!/usr/bin/env python3
"""Write the render fixture's Settings states from shipped defaults (never a person's settings).

Output: <out>/compact-states.inc, included by scripts/check/settings_round3_render.cpp when the
fixture is built with that directory on its include path (settings_round3_build.py --scratch).
A few rows are marked Changed so the status caption is exercised.
"""
import argparse, json
from pathlib import Path
from prefs_catalog import CATALOG
from prefs_visual_fixtures import defaults

CHANGED = {'RenderAvatarComplexityMode', 'IndirectMaxComplexity', 'IndirectMaxNonImpostors', 'RenderFarClip', 'RenderVKGI'}

def main():
    parser = argparse.ArgumentParser(description=__doc__); parser.add_argument('--out', type=Path, required=True); args = parser.parse_args()
    data = json.loads(CATALOG.read_text()); global_values = defaults('settings.xml'); account_values = defaults('settings_per_account.xml')
    q = lambda value: json.dumps(str(value), ensure_ascii=True)
    lines = []
    for i, row in enumerate(data['controls']):
        values = account_values if row['scope'] == 'account' else global_values
        value = row['label'] if row['kind'] == 'text' else values.get(row['binding'], 'false' if row['kind'] in ('check_box', 'button') else '0')
        lines += [f's[{i}].available=s[{i}].enabled=true;', f's[{i}].value={q(value)};', f's[{i}].checked={str(value.lower() in ("true", "1")).lower()};',
                  f's[{i}].resettable={str(bool(row["binding"]) and row["kind"] != "panel").lower()};', f's[{i}].modified={str(row["binding"] in CHANGED).lower()};']
        for field in ('minimum', 'maximum', 'increment'):
            if row[field]: lines.append(f's[{i}].{field}={float(row[field])}f;')
        for choice in row['choices']:
            lines.append('s[%d].choices.push_back({%s,%s,%s,-1,%s});' % (i, q(choice['label']), str(choice['enabled']).lower(), str(choice['value'].lower() == value.lower()).lower(), q(choice['value'])))
    args.out.mkdir(parents=True, exist_ok=True)
    (args.out / 'compact-states.inc').write_text('\n'.join(lines) + '\n')
    print('States:', len(data['controls']), '->', args.out / 'compact-states.inc')

if __name__ == '__main__':
    main()
