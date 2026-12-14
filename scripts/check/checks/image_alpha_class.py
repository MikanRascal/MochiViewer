"""Regression guard for the shared alpha classifier (indra/llimage/llimagealphaclass.h).

Compiles scripts/check/test_image_alpha_class.cpp with the host C++ compiler and runs it: the
opaque / near-opaque / mask / blend fixtures the upload alpha rules depend on (fully opaque,
99% opaque with soft texels, opaque with alpha-0 holes, binary and soft-edged masks, gradient
blend, faint ghost, alpha-only images), and parity of the renderer's mask / gradient verdicts
with a verbatim copy of the pre-refactor LLTextureData math.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "image-alpha-class"
STAGE = "source"
DESCRIPTION = "upload / face alpha classifier fixtures + renderer mask parity (llimagealphaclass.h)"
GUARDS = ("Opaque alpha uploaded as blend; holes filled by an alpha strip; the renderer's auto-mask "
          "verdicts moving when the shared classifier changes.")


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: alpha classifier fixtures not run")
        result.summary = "skipped (no compiler)"
        return
    src = ctx.path("scripts/check/test_image_alpha_class.cpp")
    inc = ctx.path("indra/llimage")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_image_alpha_class")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-I" + inc, src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "classes + renderer mask/gradient parity"
