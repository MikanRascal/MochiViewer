#!/usr/bin/env python3
"""Render the Settings window's "Report a problem" page (formerly Logs & Reports) and every settings
section's tabs offscreen (CPU only, Mesa llvmpipe), the method of
settings_search_render.py: the standalone software renderer from THIS tree's rmluilab_software.cpp (its
inert "settings-" branch places the window as the viewer does), built from a configured lab tree's other
objects into --out/lab (not a viewer build), over the fixtures of settings_logs_fixtures.py, at
1920x1080 and 3840x2160, UI scale 1 and 1.5, dark and light. Each scene is kept only in the column
variant the viewer computes there: ssprefs::columnsFor over #prefsRows' width in pixels, which the
renderer prints per scene.

    python3 -I scripts/ui/settings_logs_render.py --out /path/outside/the/worktree
"""
import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
from camera_layers_render import DEFAULT_LAB, OBJ_DIR, compile_unit, link  # noqa: E402
from settings_logs_fixtures import generate  # noqa: E402



def columns_for(px):
    """ssprefs::columnsFor (ssnewuiprefsfeatures.h): the viewer reads #prefsRows' client width in pixels."""
    return 3 if px >= 1500 else 2 if px >= 760 else 1


WIDTH = re.compile(r"^(settings-logs-c(\d)-\S+): results column [0-9.e+-]+ dp, ([0-9.e+-]+) px, ")


def kept(log_text):
    """The scene stems (name_WxH_scale) whose column variant is the one the viewer computes there."""
    keep = set()
    for line in log_text.splitlines():
        m = WIDTH.match(line)
        if m and int(m.group(2)) == columns_for(float(m.group(3))):
            keep.add(m.group(1))
    return keep


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--lab-tree", type=Path, default=DEFAULT_LAB)
    ap.add_argument("--skip-build", action="store_true", help="reuse the renderer already in --out/lab")
    ap.add_argument("--fail-on-overlap", action="store_true", help="exit 1 when the audit finds an overlap")
    a = ap.parse_args()
    out = a.out.resolve()
    assert "/.claude/" not in str(out)
    lab_dir = out / "lab"
    lab_dir.mkdir(parents=True, exist_ok=True)
    exe = lab_dir / "newui_software_render"
    if not a.skip_build:
        o1, o2 = lab_dir / "rmluilab_software.o", lab_dir / "ssnewuikitstyle.o"
        compile_unit(a.lab_tree, "indra/rmluilab/rmluilab_software.cpp", OBJ_DIR + "/__/rmluilab/rmluilab_software.cpp.o", o1)
        compile_unit(a.lab_tree, "indra/newview/ssnewuikitstyle.cpp", OBJ_DIR + "/ssnewuikitstyle.cpp.o", o2)
        link(a.lab_tree, exe, (o1, o2))
    fx = out / "fixtures"
    for old in fx.glob("*.rml") if fx.exists() else []:
        old.unlink()
    icons = out / "icons"
    generate(ROOT, fx, icons)
    env = dict(os.environ, LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe", MESA_LOADER_DRIVER_OVERRIDE="llvmpipe",
               __EGL_VENDOR_LIBRARY_FILENAMES="/usr/share/glvnd/egl_vendor.d/50_mesa.json", EGL_PLATFORM="surfaceless",
               LP_NUM_THREADS="4", DISPLAY="", WAYLAND_DISPLAY="", SL_CAMERA_FIXTURES=str(fx), SL_NEWUI_RENDER_ONLY="settings-logs-")
    keep = set()
    for w, h in ((1920, 1080), (3840, 2160)):
        shots = out / ("%dx%d" % (w, h))
        shots.mkdir(exist_ok=True)
        for old in shots.glob("*.png"):
            old.unlink()
        with (out / ("render-%dx%d.log" % (w, h))).open("w") as log:
            subprocess.run(["nice", "-n", "19", str(exe), str(a.lab_tree), str(icons), str(shots), str(w), str(h)],
                           env=env, stdout=log, stderr=subprocess.STDOUT, check=True)
        here = kept((out / ("render-%dx%d.log" % (w, h))).read_text())
        keep |= here
        for png in shots.glob("*.png"):
            if png.stem not in here:
                png.unlink()
    # The lab's overlap audit (auditSettingsOverlaps), for the variants kept, once per scene (not per scroll page).
    found = set()
    for w, h in ((1920, 1080), (3840, 2160)):
        for line in (out / ("render-%dx%d.log" % (w, h))).read_text().splitlines():
            if line.startswith("OVERLAP "):
                stem = line[len("OVERLAP "):].split(":", 1)[0]
                if stem in keep:
                    found.add(re.sub(r"-p\d+_", "_", line))
    (out / "overlaps.txt").write_text("".join(line + "\n" for line in sorted(found)))
    print("rendered into", out, "-", len(keep), "kept scenes,", len(found), "overlaps (overlaps.txt)")
    return 1 if found and a.fail_on_overlap else 0


if __name__ == "__main__":
    sys.exit(main())
