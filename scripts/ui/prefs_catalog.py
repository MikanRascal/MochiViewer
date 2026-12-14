#!/usr/bin/env python3
"""Generate native Preferences navigation, retaining the audited and current XUI inventory.

Only source metadata is read. No settings file containing user values is accessed.
"""
import argparse
import settings_meta
import settings_layout
import settings_tips
from collections import Counter
import csv
import importlib.util
import json
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DESIGN = ROOT / 'design/prefs-options'
XUI = ROOT / 'indra/newview/skins/default/xui/en'
HEADER = ROOT / 'indra/newview/ssnewuiprefscatalog.h'
CATALOG = ROOT / 'design/prefs-impl/catalog.json'

# Audited lifecycle requirements, not a search for the word "restart". In particular,
# region restart sounds, live RT lighting, HDR and upscalers must not get this badge.
RESTART = {
    'Language': 'Viewer restart',
    'UIRenderer': 'Next login / restart',
    'RenderVKDeviceSelect': 'Viewer restart',
    'LinuxDisplayBackend': 'Viewer restart',
    'Socks5ProxyEnabled': 'Next login / restart',
    'Socks5ProxyHost': 'Next login / restart',
    'Socks5ProxyPort': 'Next login / restart',
    'Socks5AuthType': 'Next login / restart',
    'HttpProxyType': 'Next login / restart',
    'RenderVKRayTracing': 'Viewer restart',
    'SkinCurrent': 'Viewer restart',
    'AudioOpenALHRTF': 'Viewer restart',
    'RestrainedLove': 'Viewer restart',
    'RestrainedLoveForbidGiveToRLV': 'Viewer restart',
}


RETIRED_BINDINGS = {'RenderVKProjStochastic', 'RenderVKRTShadowMerge', 'RenderHiDPI'}

def identity(c):
    return c['file'], c['name'], c['kind'], c['path']


def live_inventory():
    spec = importlib.util.spec_from_file_location('prefs_inventory', DESIGN / 'inventory.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.build(write=False)


def source_paths():
    """Use actual XUI names, including filename panels' instance-name overrides."""
    paths = {}
    def visit(filename, parents, override=None):
        root = ET.parse(XUI / filename).getroot()
        def walk(node, trail, first=False):
            name = override if first and override else node.get('name', '')
            current = trail + ([name] if name else [])
            if node.tag in {'panel', 'floater', 'tab_container', 'layout_panel', 'layout_stack', 'scroll_container'}:
                children = current
            else:
                children = trail
            if node.tag in {'button', 'check_box', 'slider', 'slider_bar', 'spinner', 'combo_box', 'radio_group', 'line_editor', 'text_editor', 'search_editor', 'color_swatch', 'scroll_list', 'texture_picker', 'sl_inventory_item_drop_target', 'fs_copytrans_inventory_drop_target'} or node.get('control_name'):
                paths.setdefault((filename, node.get('name', '')), []).append((trail, node, name))
            reference = node.get('filename')
            if reference and (XUI / reference).exists():
                visit(reference, trail, name)
                return
            for child in node:
                walk(child, children)
        walk(root, parents, True)
    visit('floater_preferences.xml', [])
    for file in ('floater_preferences_graphics_advanced.xml', 'floater_preferences_view_advanced.xml', 'floater_preferences_proxy.xml'):
        visit(file, [])
    return paths


def build():
    baseline = json.loads((DESIGN / 'inventory.json').read_text())
    # Settings the renderer deleted on purpose (rt-plan-3: merged RT shadows and the stochastic projector pass are
    # always on). The frozen audit keeps their rows; they leave the catalog instead of failing it.
    baseline['controls'] = [c for c in baseline['controls'] if c.get('binding') not in RETIRED_BINDINGS]
    current = live_inventory()
    source_placements = len(current['controls'])
    # The design audit omitted these custom interactive widgets. Keep them explicit
    # in addition to every audited placement; their original callbacks remain authority.
    supplements = [
        ('panel_preferences_building.xml', 'new_prim_texture', 'texture_picker', 'Texture on new prims', 'global', 'Building & Uploads / Building defaults'),
        ('panel_preferences_building.xml', 'new_prim_item', 'sl_inventory_item_drop_target', 'Item in new prim contents', 'account', 'Building & Uploads / Building defaults'),
        ('panel_preferences_building.xml', 'default_script_item', 'sl_inventory_item_drop_target', 'Default script template', 'account', 'Building & Uploads / Building defaults'),
        ('panel_preferences_chat_autoresponse.xml', 'autoresponse_item', 'fs_copytrans_inventory_drop_target', 'Item sent with autoresponse', 'account', 'Chat & People / Autoresponse'),
    ]
    for file, name, kind, label, scope, destination in supplements:
        context = next(c['path'] for c in current['controls'] if c['file'] == file)
        current['controls'].append(dict(file=file, name=name, kind=kind, label=label, label_source='custom widget caption', path=context,
                                       binding='', scope=scope, restart_hint=False, options=[], destination=destination))
    mappings = {identity(row): row['option_1'] for row in csv.DictReader((DESIGN / 'control-mapping.csv').open())}
    tree = json.loads((DESIGN / 'trees.json').read_text())['A / task pages']['Preferences']
    paths = source_paths()
    custom_kinds = {'texture_picker', 'sl_inventory_item_drop_target', 'fs_copytrans_inventory_drop_target'}
    actual_custom = {key for key, candidates in paths.items() if any(node.tag in custom_kinds for _, node, _ in candidates)}
    if actual_custom != {(file, name) for file, name, *_ in supplements}:
        raise ValueError('Custom preference widgets need explicit callback coverage: ' + str(sorted(actual_custom)))
    rows = []
    occurrences = {}
    for c in current['controls']:
        destination = c.get('destination') or mappings.get(identity(c))
        if destination is None:
            # An addition in an existing source section inherits that section's owner.
            candidates = {mappings[identity(b)] for b in baseline['controls'] if b['file'] == c['file'] and b['path'] == c['path']}
            if len(candidates) != 1:
                raise ValueError('New preference needs explicit navigation mapping: ' + str(identity(c)))
            destination = candidates.pop()
        area, group = destination.split(' / ', 1)
        candidates = paths.get((c['file'], c['name']), [])
        if not candidates:
            raise ValueError('No source location: ' + str(identity(c)))
        lookup = (c['file'], c['name'])
        candidate_index = occurrences.get(lookup, 0)
        occurrences[lookup] = candidate_index + 1
        ancestors, node, instance_name = candidates[candidate_index]
        occurrence = sum(1 for trail, _, instance in candidates[:candidate_index] if trail == ancestors and instance == instance_name)
        label = c['label']
        explicit_labels = {
            'DoNotDisturbModeResponse': 'Do not disturb response',
            'SlipstreamRejectFriendshipRequestsResponse': 'Rejected friendship request response',
            'SlipstreamRejectTeleportOffersResponse': 'Rejected teleport offer response',
            'SlipstreamAutoresponse': 'Autoresponse message',
            'SlipstreamAutoresponseNotFriend': 'Response to non-friends',
            'FSAwayAvatarResponse': 'Away response',
            'PreferredMaturity': 'Preferred maturity',
        }
        if c['label_source'] == 'internal name' or label == 'log_in_to_change':
            label = re.sub(r'([A-Z]+)([A-Z][a-z])', r'\1 \2', c['binding'] or c['name'])
            label = re.sub(r'([a-z0-9])([A-Z])', r'\1 \2', label)
            label = re.sub(r'[_-]+', ' ', label)
            label = re.sub(r'(?i)\b(combo box|combobox|slider|spinner|check|uuid)\b', '', label).strip().capitalize()
        contexts = {'FriendIM': 'IMs from friends', 'NonFriendIM': 'Other IMs', 'ConferenceIM': 'Conference chat',
                    'GroupChat': 'Group chat', 'NearbyChat': 'Nearby chat', 'ObjectIM': 'Object messages'}
        for source, caption in contexts.items():
            # Alerts' grid (board 10e): its headings, Flash its tab, Flash taskbar, Sound, Show.
            for suffix, action in [('FlashConversation', 'flash its tab'), ('FlashTaskbar', 'flash taskbar'), ('Options', 'show')]:
                if c['binding'] == 'Notification' + source + suffix:
                    label = caption + ' · ' + action
            if c['binding'] == 'PlaySound' + source:
                label = caption + ' · sound'
        sound = re.fullmatch(r'(PlayMode)?UISnd(.+)', c['binding'])
        if sound:
            caption = re.sub(r'([a-z0-9])([A-Z])', r'\1 \2', sound[2]).replace('_', ' ').capitalize()
            label = caption + ' sound' + (' · playback' if sound[1] else '')
        if c['name'] == 'socks5_username': label = 'SOCKS username'
        if c['name'] == 'ui_size_combo': label = 'Interface size'   # #703 decision 16 (board 16)
        if c['binding'] in explicit_labels:
            label = explicit_labels[c['binding']]
        if not c['binding'] and c['kind'] == 'button' and not node.get('label'):
            label = node.get('tool_tip') or label
        row = dict(c, area=area, group=group, ancestors=ancestors[1:], instance_name=instance_name, occurrence=occurrence,
                   label=label, tooltip=node.get('tool_tip', ''),
                   restart=RESTART.get(c['binding'], '') or ('Viewer restart' if c['name'] == 'apply_skin' else ''),
                   minimum=node.get('min_val', ''), maximum=node.get('max_val', ''),
                   increment=node.get('increment', ''), password=node.get('is_password', '') == 'true',
                   xui_hidden=node.get('visible', 'true') == 'false',
                   choices=[dict(label=n.get('label') or (n.text or '').strip(), value=n.get('value', str(i)), enabled=n.get('enabled', 'true') != 'false')
                            for i, n in enumerate(node) if n.tag in ('combo_box.item', 'radio_item', 'item')])
        row['owner'] = {'floater_preferences_graphics_advanced.xml': 'prefs_graphics_advanced',
                        'floater_preferences_view_advanced.xml': 'prefs_view_advanced',
                        'floater_preferences_proxy.xml': 'prefs_proxy'}.get(c['file'], 'preferences')
        rows.append(row)
    missing = Counter(identity(c) for c in baseline['controls']) - Counter(identity(c) for c in current['controls'])
    if missing:
        raise ValueError('Audited placements removed: ' + str(sorted(missing.elements())))
    missing_keys = {c['binding'] for c in baseline['controls'] if c['binding']} - {c['binding'] for c in current['controls'] if c['binding']}
    if missing_keys:
        raise ValueError('Audited setting keys removed: ' + str(sorted(missing_keys)))
    extra, coverage = settings_meta.inventory(ROOT, XUI)
    rows.extend(extra)
    for original in list(rows):
        if original['binding'] in ('RenderFPSLimit', 'BackgroundFPSLimit', 'BackgroundPauseRendering'):
            rows.append(dict(original, area='Performance + Statistics', group='Graphics quick settings'))
    features = settings_layout.enrich(rows)
    settings_tips.apply(rows)   # the Settings tip cards (r4): their text, scale ends and cost line
    import settings_sections
    tree = {area: settings_sections.TABS.get(area, []) for area in settings_sections.SECTIONS + settings_sections.PAGES}
    return dict(areas=tree, controls=rows, features=features, meta_coverage=coverage, meta_placements=len(extra), source_placements=source_placements, supplemental_placements=len(supplements), baseline_placements=len(baseline['controls']),
                baseline_keys=len({c['binding'] for c in baseline['controls'] if c['binding']}))


def header(data):
    quote = lambda value: json.dumps(str(value), ensure_ascii=True)
    rows = ['// Generated by scripts/ui/prefs_catalog.py; source metadata only. Do not edit.',
            '#pragma once', '#include "ssnewuiprefsmodel.h"', 'namespace ssprefs {',
            'inline constexpr const char* kAreas[] = {']
    rows += ['    ' + quote(area) + ',' for area in data['areas']]
    rows += ['};', 'inline const Placement kPlacements[] = {']
    for c in data['controls']:
        values = [c[k] for k in ('file', 'name', 'kind', 'label', 'binding', 'scope', 'area', 'group', 'owner')]
        values += ['/'.join(c['ancestors']), c['tooltip'], c['restart'], c['instance_name']]
        rows.append('    {' + ', '.join(map(quote, values)) + ', ' + ('true' if c['password'] else 'false') + ', ' + str(c['occurrence']) + ', ' + ', '.join(quote(c[k]) for k in ('tab','feature','action_owner')) + ', ' + str(c['numeric']).lower() + ', ' + str(c.get('hidden', False)).lower() + ', ' + ', '.join(quote(c.get(k, '')) for k in ('tip_low', 'tip_high', 'tip_cost')) + ', ' + str(c.get('tip_own', False)).lower() + '},')
    rows += ['};', '} // namespace ssprefs', '']
    return '\n'.join(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    data = build()
    outputs = {ROOT / 'indra/newview/ssnewuiprefslayoutdata.h': settings_layout.header(data['features']), ROOT / 'indra/newview/ssnewuimetricscatalog.h': settings_meta.metrics_header(ROOT, data['controls']), HEADER: header(data), CATALOG: json.dumps(data, indent=2, ensure_ascii=False) + '\n'}
    if args.check:
        stale = [str(p.relative_to(ROOT)) for p, value in outputs.items() if not p.exists() or p.read_text(encoding='utf-8') != value]
        if stale:
            sys.exit('Stale Preferences catalog; run scripts/ui/prefs_catalog.py: ' + ', '.join(stale))
    else:
        for p, value in outputs.items():
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(value, encoding='utf-8', newline='\n')
    print('Preferences coverage: %d current placements / %d keys; baseline %d / %d retained' %
          (len(data['controls']), len({c['binding'] for c in data['controls'] if c['binding']}), data['baseline_placements'], data['baseline_keys']))


if __name__ == '__main__':
    main()
