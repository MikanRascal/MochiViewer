"""The RmlUi backend's shader slots: one slot per distinct shader, shared and counted (#703).

In-game the Chat panel's Contacts discs (a linear-gradient per person) never drew: the log had
"Could not generate decorator element data: div.pic < div#contactOption-N.krow" for every row.
CompileShader had no free slot: every llimage(... solid) icon took a slot of its own (all with the
same bytes) and a session filled the 128.

Compiles scripts/check/test_newui_shaderslots.cpp with the host C++ compiler and runs it:
identical shader data shares one slot, different data takes its own, a shared slot retires with
its last user, a retiring slot is neither reused nor revived, a full table refuses.

Source rules:
  RENDER  ssrmluivk.cpp's CompileShader takes its slot from ssshaderslots::Slots (acquire), its
          ReleaseShader retires a slot only on the last user's release, hide() clears the users,
          a refused shader is logged (refusal "shader_slots"), and the table has room for a long
          friends list's discs (kGradients >= 512).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-shaderslots"
STAGE = "source"
DESCRIPTION = "RmlUi shader slots: identical shaders share one counted slot; tested, and wired into the Vulkan backend"
GUARDS = "Gradients (the Chat panel's discs) silently refused once a session's solid icons used up the shader slots."

HEADER = "indra/newview/vkgfx/ssrmluishaderslots.h"
TEST = "scripts/check/test_newui_shaderslots.cpp"
RENDERER = "indra/newview/vkgfx/ssrmluivk.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _body(text, signature):
    start = text.find(signature)
    if start < 0:
        return ""
    end = text.find("\n}", start)
    return text[start:end] if end > 0 else ""


def source_rules(ctx):
    bad = []
    vk = _read(ctx, RENDERER)
    if '#include "ssrmluishaderslots.h"' not in vk:
        bad.append("RENDER: %s must include ssrmluishaderslots.h" % RENDERER)
    m = re.search(r"kGradients\s*=\s*(\d+)", vk)
    if not m or int(m.group(1)) < 512:
        bad.append("RENDER: kGradients must be at least 512 (a long friends list's discs)")
    compile_ = _body(vk, "Rml::CompiledShaderHandle SSRmlUiVK::CompileShader(")
    if ".acquire(" not in compile_:
        bad.append("RENDER: CompileShader must take its slot from ssshaderslots::Slots::acquire")
    if 'refusal("shader_slots"' not in compile_:
        bad.append("RENDER: CompileShader must log a refused shader (refusal \"shader_slots\")")
    release = _body(vk, "void SSRmlUiVK::ReleaseShader(")
    if ".release(" not in release:
        bad.append("RENDER: ReleaseShader must retire a slot only on its last user's release")
    hide = _body(vk, "void SSRmlUiVK::hide()")
    if ".clear()" not in hide:
        bad.append("RENDER: hide() must clear the shader slots' users")
    return bad


def run(ctx, result):
    for rel in (HEADER, TEST):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the shader slot tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_shaderslots")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview/vkgfx"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("shader slot tests pass; " if tested else "") + \
            "identical shaders share a counted slot in the Vulkan backend, refusals logged"
