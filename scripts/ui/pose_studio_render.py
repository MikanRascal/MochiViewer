#!/usr/bin/env python3
"""Render Pose Studio's native windows offscreen (#1669; CPU only, Mesa llvmpipe).

1. Builds the standalone software renderer from THIS tree's rmluilab_software.cpp (its inert "pose-"
   branch: the window placed and clamped as the viewer does, its controls checked to fit its width)
   and ssnewuikitstyle.cpp with the other objects of a configured lab tree (--lab-tree), the
   two-translation-unit method of camera_layers_render.py, at nice 19, into --out/lab. Not a viewer build.
2. Generates the fixtures from the production documents (pose_studio_fixtures.py).
3. Renders them at 1920x1080 and 3840x2160, UI scale 1 and 1.5, dark and light.

    python3 -I scripts/ui/pose_studio_render.py --out /path/outside/the/worktree
"""
import argparse
import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
from camera_layers_render import DEFAULT_LAB, OBJ_DIR, compile_unit, link  # noqa: E402
from pose_studio_fixtures import generate  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--lab-tree", type=Path, default=DEFAULT_LAB)
    ap.add_argument("--skip-build", action="store_true", help="reuse the renderer already in --out/lab")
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
    generate(ROOT, fx)
    env = dict(os.environ, LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe", MESA_LOADER_DRIVER_OVERRIDE="llvmpipe",
               __EGL_VENDOR_LIBRARY_FILENAMES="/usr/share/glvnd/egl_vendor.d/50_mesa.json", EGL_PLATFORM="surfaceless",
               LP_NUM_THREADS="4", DISPLAY="", WAYLAND_DISPLAY="", SL_CAMERA_FIXTURES=str(fx), SL_NEWUI_RENDER_ONLY="pose-")
    icons = out / "icons"
    icons.mkdir(exist_ok=True)
    for w, h in ((1920, 1080), (3840, 2160)):
        shots = out / ("%dx%d" % (w, h))
        shots.mkdir(exist_ok=True)
        with (out / ("render-%dx%d.log" % (w, h))).open("w") as log:
            subprocess.run(["nice", "-n", "19", str(exe), str(a.lab_tree), str(icons), str(shots), str(w), str(h)],
                           env=env, stdout=log, stderr=subprocess.STDOUT, check=True)
    print("rendered into", out)


if __name__ == "__main__":
    main()
