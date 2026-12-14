#!/usr/bin/env python3
"""Render the outfit windows (#703, decision 22: Appearance and Edit outfit) offscreen (CPU only, Mesa llvmpipe).

The method of newui_modal_render.py:
1. Builds the standalone software renderer from THIS tree's rmluilab_software.cpp (its inert "outfits-" branch)
   and ssnewuikitstyle.cpp with the other objects of a configured lab tree (--lab-tree), at nice 19, into
   --out/lab. Not a viewer build.
2. Writes the icons the fixtures draw (newui_lab_icons.py) and the fixtures from the production documents
   (outfits_fixtures.py).
3. Renders them at 1920x1080 and 3840x2160, UI scale 1 and 1.5, dark and light, and crops each to its window
   (--out/crops) for review.

    python3 -I scripts/ui/outfits_render.py --out /path/outside/the/worktree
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
from outfits_fixtures import ICONS, generate  # noqa: E402


def crops(out):
    """Each shot cut to its window (the log line "name: x,y wxh dp"), for review at full resolution."""
    try:
        from PIL import Image
    except ImportError:
        return
    dest = out / "crops"
    dest.mkdir(exist_ok=True)
    for log in sorted(out.glob("render-*.log")):
        w, h = log.stem.split("-")[1].split("x")
        places = {}
        for line in log.read_text().splitlines():
            if line.startswith("outfits-") and " dp" in line and ": " in line:
                name, rest = line.split(": ", 1)
                xy, size = rest.replace(" dp", "").split(" ")
                places.setdefault(name, []).append((tuple(map(float, xy.split(","))), tuple(map(float, size.split("x")))))
        for png in sorted((out / ("%sx%s" % (w, h))).glob("outfits-*.png")):
            stem = png.stem  # outfits-<scene>-<theme>_<w>x<h>_<density>
            scene, _, density = stem.rpartition("_")
            scene = scene.rpartition("_")[0]
            seen = places.get(scene, [])
            index = 0 if density == "1" else 1
            if index >= len(seen):
                continue
            (x, y), (cw, ch) = seen[index]
            d = float(density)
            img = Image.open(png)
            box = (max(0, int(x * d) - 8), max(0, int(y * d) - 8), min(img.width, int((x + cw) * d) + 8), min(img.height, int((y + ch) * d) + 8))
            img.crop(box).save(dest / png.name)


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
    icons = out / "icons"
    icons.mkdir(exist_ok=True)
    subprocess.run([sys.executable, "-I", str(HERE / "newui_lab_icons.py"), str(icons)] + ICONS, check=True)
    fx = out / "fixtures"
    for old in fx.glob("*.rml") if fx.exists() else []:
        old.unlink()
    generate(ROOT, fx)
    env = dict(os.environ, LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe", MESA_LOADER_DRIVER_OVERRIDE="llvmpipe",
               __EGL_VENDOR_LIBRARY_FILENAMES="/usr/share/glvnd/egl_vendor.d/50_mesa.json", EGL_PLATFORM="surfaceless",
               LP_NUM_THREADS="4", DISPLAY="", WAYLAND_DISPLAY="", SL_CAMERA_FIXTURES=str(fx), SL_NEWUI_RENDER_ONLY="outfits-")
    for w, h in ((1920, 1080), (3840, 2160)):
        shots = out / ("%dx%d" % (w, h))
        shots.mkdir(exist_ok=True)
        with (out / ("render-%dx%d.log" % (w, h))).open("w") as log:
            subprocess.run(["nice", "-n", "19", str(exe), str(a.lab_tree), str(icons), str(shots), str(w), str(h)],
                           env=env, stdout=log, stderr=subprocess.STDOUT, check=True)
    crops(out)
    print("rendered into", out)


if __name__ == "__main__":
    main()
