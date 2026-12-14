#!/usr/bin/env python3
"""Render camera mode's layer / avatars / options fixtures offscreen (CPU only, Mesa llvmpipe).

1. Builds the standalone software renderer from THIS tree's rmluilab_software.cpp (it positions the bar
   and the popovers with this tree's sscamerabarlayout.h) and ssnewuikitstyle.cpp, linking them with the
   other objects and libraries of an already configured lab tree (--lab-tree). Only the two translation
   units and one link run, at nice 19, into --out; the lab tree and its binary are not touched. This is
   the `ninja -t commands` method of the camera-shutter fixture build, not a viewer build.
2. Generates the fixture documents (camera_layers_fixtures.py) from the actual camera document.
3. Renders them at 1920x1080 and 3840x2160 at UI scale 1 and 1.5, and the compact bar at 1280x720
   (scale 1.5 is the real compact case: 853 dp wide).

    python3 -I scripts/ui/camera_layers_render.py --out agents/camera-layers-renders
"""
import argparse
import os
import shlex
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
DEFAULT_LAB = Path("/home/bryan/Documents/git/slipstream/agents/worktrees/gpu-timer-scopes")
OBJ_DIR = "newview/CMakeFiles/newui_software_render.dir"


def commands(lab, target):
    out = subprocess.check_output(["ninja", "-t", "commands", target], cwd=lab / "build-linux-x86_64", text=True)
    return out.strip().splitlines()[-1]


def compile_unit(lab, source_rel, obj_rel, out_obj):
    cmd = shlex.split(commands(lab, obj_rel))
    swapped = []
    skip = False
    for i, tok in enumerate(cmd):
        if skip:
            skip = False
            continue
        if tok in ("-MF", "-o", "-MT"):
            skip = True
            continue
        if tok in ("-MD",):
            continue
        swapped.append(tok)
    # This tree's sources and headers; the lab tree's generated headers and packages stay.
    labx = str(lab / "indra") + "/"
    mine = str(ROOT / "indra") + "/"
    swapped = [t.replace(labx, mine) for t in swapped]
    swapped = [t for t in swapped if not t.startswith("-gsplit-dwarf")]
    # the last token is the source; replace it
    assert swapped[-2] == "-c", swapped[-3:]
    swapped[-1] = str(ROOT / source_rel)
    swapped = swapped[:-2] + ["-o", str(out_obj), "-c", swapped[-1]]
    subprocess.run(["nice", "-n", "19"] + swapped, cwd=lab / "build-linux-x86_64", check=True)


def link(lab, out_exe, objs):
    cmd = shlex.split(commands(lab, "newview/newui_software_render"))
    # strip the leading ': &&' and trailing '&& :'
    cmd = [t for t in cmd if t not in (":", "&&")]
    # replace the two units
    repl = {OBJ_DIR + "/__/rmluilab/rmluilab_software.cpp.o": str(objs[0]), OBJ_DIR + "/ssnewuikitstyle.cpp.o": str(objs[1])}
    cmd = [repl.get(t, t) for t in cmd]
    i = cmd.index("-o")
    cmd[i + 1] = str(out_exe)
    cmd = [t for t in cmd if not t.startswith("-Wl,--dependency-file")]
    subprocess.run(["nice", "-n", "19"] + cmd, cwd=lab / "build-linux-x86_64", check=True)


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
    sys.path.insert(0, str(HERE))
    from camera_layers_fixtures import generate
    fx = out / "fixtures"
    for old in fx.glob("*.rml") if fx.exists() else []:
        old.unlink()
    generate(ROOT, fx)
    compact = out / "fixtures-compact"
    compact.mkdir(exist_ok=True)
    for old in compact.glob("*.rml"):
        old.unlink()
    for f in fx.glob("*compact*.rml"):
        f.rename(compact / f.name)
    env = dict(os.environ, LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe", MESA_LOADER_DRIVER_OVERRIDE="llvmpipe",
               __EGL_VENDOR_LIBRARY_FILENAMES="/usr/share/glvnd/egl_vendor.d/50_mesa.json", EGL_PLATFORM="surfaceless",
               LP_NUM_THREADS="4", DISPLAY="", WAYLAND_DISPLAY="")
    icons = out / "icons"
    icons.mkdir(exist_ok=True)
    for directory, sizes in ((fx, ((1920, 1080), (3840, 2160))), (compact, ((1280, 720),))):
        for w, h in sizes:
            shots = out / ("%dx%d" % (w, h))
            shots.mkdir(exist_ok=True)
            env["SL_CAMERA_FIXTURES"] = str(directory)
            with (out / ("render-%dx%d.log" % (w, h))).open("w") as log:
                subprocess.run(["nice", "-n", "19", str(exe), str(a.lab_tree), str(icons), str(shots), str(w), str(h)],
                               env=env, stdout=log, stderr=subprocess.STDOUT, check=True)
    print("rendered into", out)


if __name__ == "__main__":
    main()
