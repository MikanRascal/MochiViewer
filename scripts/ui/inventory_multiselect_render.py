#!/usr/bin/env python3
"""Render inert fake-name Inventory markup with the existing read-only llvmpipe seam.

No configure, build or viewer execution. Outputs and caches stay under this worktree.
"""
import argparse
import hashlib
import html
import json
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def fixtures(directory):
    source = (ROOT / 'indra/newview/ssnewuiwindowdocs.h').read_text()
    raw = re.search(r'kInventoryRml = R"rml\((.*?)\)rml";', source, re.S).group(1)
    raw = raw.replace('<body>', '<body id="mock" class="window active" style="right: 24dp; top: 56dp; width: 420dp; height: 620dp;">')
    raw = raw.replace(' data-model="inv"', '')
    raw = raw.replace('<whead/>', '<div class="whead"><div class="wtitle">Inventory</div><div class="wbtn"><ic name="min"/></div><div class="wbtn"><ic name="x"/></div></div>')
    raw = re.sub(r'<div class="tab" data-for=.*?</div>', '<div class="tab on">All</div><div class="tab">Recent</div><div class="tab">Worn</div>', raw)
    names = [
        ('My Inventory', 0, True), ('Animations', 1, True), ('Body Parts', 1, True),
        ('Clothing', 1, True), ('Current Outfit', 1, True), ('Landmarks', 1, True),
        ('Notecards', 1, True), ('Objects', 1, True), ('Received Items', 1, True),
        ('Textures', 1, True), ('Trash', 1, True),
        ('Mira Vale - Weekend wardrobe', 1, True), ('Evening collection', 2, True),
        ('Mira Vale - Indigo jacket', 2, False), ('Mira Vale - Linen shirt', 2, False),
        ('Mira Vale - Walking boots', 2, False), ('Juniper Studio - Travel notes', 2, False),
        ('Juniper Studio - Garden lantern', 2, False), ('Library', 0, True)]
    selected = ('Mira Vale - Indigo jacket', 'Mira Vale - Linen shirt', 'Mira Vale - Walking boots')
    opened = ('My Inventory', 'Mira Vale - Weekend wardrobe')
    rows = []
    for i, (name, depth, folder) in enumerate(names):
        classes = 'vrow' + (' selected' if name in selected else '') + (' anchor' if name == selected[0] else '') + (' focused' if name == selected[-1] else '')
        icon = 'Inv_FolderOpen' if name in opened else 'Inv_FolderClosed' if folder else 'Inv_Notecard' if name.endswith('Travel notes') else 'Inv_Object' if name.endswith('Garden lantern') else 'Inv_Clothing'
        twist = '<span class="chev down"></span>' if name in opened else '<span class="chev right"></span>' if folder else ''
        rows.append(f'<div class="{classes}" style="top: {i * 22}dp;"><div class="anchor-mark"></div><div style="flex: 0 0 {depth * 14}dp;"></div><div class="twist">{twist}</div><div class="ico" style="decorator: llimage({icon});"></div><div class="label">{html.escape(name)}</div></div>')
    start = raw.index('    <div class="vrow" data-for=')
    end = raw.index('  </div>\n  <div class="caption">{{status}}</div>', start)
    raw = raw[:start] + '\n'.join(rows) + '\n' + raw[end:]
    raw = raw.replace('{{status}}', '19 rows  ·  3 selected')
    raw = re.sub(r'<div class="btn" data-for=.*?</div>', '<div class="btn">Wear</div><div class="btn">Add</div><div class="btn">Delete</div>', raw)
    raw = re.sub(r'\sdata-[\w-]+="[^"]*"', '', raw)
    assert '{{' not in raw and 'data-' not in raw
    directory.mkdir(parents=True, exist_ok=True)
    for theme in ('light', 'dark'):
        (directory / f'prefs-inventory-{theme}.rml').write_text(raw)
    return raw


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=ROOT / 'agents/inv-multiselect-artifacts/render')
    parser.add_argument('--renderer-root', type=Path, default=Path('/home/bryan/Documents/git/slipstream/agents/worktrees/gpu-timer-scopes'))
    parser.add_argument('--icons', type=Path, default=Path('/home/bryan/.cache/slipstream-build-tmp/newui-round3-icons'))
    args = parser.parse_args()
    out = args.out.resolve()
    if ROOT not in out.parents:
        raise SystemExit('Output must stay inside this worktree')
    out.mkdir(parents=True, exist_ok=True)
    raw = fixtures(out / 'rml')
    renderer = args.renderer_root.resolve()
    exe = renderer / 'build-linux-x86_64/newview/newui_software_render'
    kit = ['indra/newview/ssnewuikitstyle.cpp', 'indra/newview/ssnewuikitstyle.h']
    compatible = all((ROOT / part).read_bytes() == (renderer / part).read_bytes() for part in kit)
    if not compatible:
        raise SystemExit('Renderer kit source differs from this worktree; review before rendering')
    manifest = {'renderer_head': subprocess.check_output(['git', '-C', str(renderer), 'rev-parse', 'HEAD'], text=True).strip(),
                'executable_sha256': hashlib.sha256(exe.read_bytes()).hexdigest(),
                'executable_size': exe.stat().st_size, 'executable_mtime_ns': exe.stat().st_mtime_ns,
                'kit_sources_equal': compatible, 'fixture_sha256': hashlib.sha256(raw.encode()).hexdigest(),
                'fixture_kind': 'inert fake-name snapshot of production Inventory template; no live controller', 'commands': []}
    env = dict(os.environ, LIBGL_ALWAYS_SOFTWARE='1', GALLIUM_DRIVER='llvmpipe', MESA_LOADER_DRIVER_OVERRIDE='llvmpipe',
               __EGL_VENDOR_LIBRARY_FILENAMES='/usr/share/glvnd/egl_vendor.d/50_mesa.json', EGL_PLATFORM='surfaceless',
               LP_NUM_THREADS='4', DISPLAY='', WAYLAND_DISPLAY='', XDG_CACHE_HOME=str(out / 'cache'), TMPDIR=str(out / 'tmp'),
               SL_CAMERA_FIXTURES=str(out / 'rml'))
    env.pop('SL_PREFS_MOCKUPS', None)  # renderer otherwise suppresses density 1.5
    (out / 'tmp').mkdir(exist_ok=True)
    for width, height in ((1920, 1080), (3840, 2160)):
        command = ['nice', '-n', '19', str(exe), str(renderer), str(args.icons.resolve()), str(out), str(width), str(height)]
        manifest['commands'].append(command)
        with (out / f'render-{width}.log').open('w') as log:
            subprocess.run(command, env=env, stdout=log, stderr=subprocess.STDOUT, check=True)
    expected = [out / f'prefs-inventory-{theme}_{width}x{height}_{density}.png'
                for theme in ('light', 'dark') for width, height in ((1920, 1080), (3840, 2160)) for density in ('1', '1.5')]
    assert all(file.exists() for file in expected)
    manifest['pngs'] = [str(file.relative_to(ROOT)) for file in expected]
    (out / 'provenance.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print('PASS: eight native llvmpipe Inventory PNGs:', out)


if __name__ == '__main__':
    main()
