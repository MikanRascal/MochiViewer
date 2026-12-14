"""One shared blurred backdrop for every glass surface (#703, decision 11, rules 10.2 / 10.3).

Compiles scripts/check/test_newui_backdrop.cpp with the host C++ compiler and runs it: the size
and radius of the one blur per frame (quarter size for the kit's 12 dp, half below 8 px, the
radius following the UI scale, nothing for a zero target or a NaN / infinite / negative radius),
which composites are RmlUi's backdrop-filter (they sample the shared blur) and how a glass
surface samples it (its own shape, the scissor, or the clip mask).

Source rules:
  RENDER   ssrmluivk.cpp decides with ssrmluibackdrop.h (plan, isBackdropBlur, sampleThrough),
           blurs the world once per frame ("rmlui_backdrop_shared", then the two blur passes) and
           draws each glass surface as its own shape sampling it (0x800 in the draw's flags); it
           reads a display-referred world as it is and a linear-nits HDR world (its paper white from
           the provider, sceneWhiteNits) through the HDR path: a half-size float image, encoded at
           paper white ("rmlui_backdrop_hdr_encode", post mode 5), then the same blur.
  SHADER   clean_rmlui.frag samples the shared blur at the fragment's screen position for 0x800
           draws (opaque, nothing when the frame has no blur); clean_rmlui_post.frag has the
           opaque sample (mode 4) for surfaces clipped by a mask. Both compile (glslc, if present).
  HOST     ssrmluihost.cpp runs .glass only while UINewSharedBackdrop is on (the A/B switch:
           off = no blur, the same 92 / 94 % surfaces), a session-only setting (Persist 0).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-backdrop"
STAGE = "source"
DESCRIPTION = "glass surfaces share one blur of the world per frame: size / radius / sampling rules tested; renderer, shaders and A/B switch wired"
GUARDS = "Per-surface full-target copies and blurs coming back (frame time with many glass surfaces); a blur that ignores the UI scale; an A/B switch that is saved."

HEADER = "indra/newview/vkgfx/ssrmluibackdrop.h"
TEST = "scripts/check/test_newui_backdrop.cpp"
RENDERER = "indra/newview/vkgfx/ssrmluivk.cpp"
FRAG = "indra/vkclean/shaders/clean_rmlui.frag"
POST = "indra/vkclean/shaders/clean_rmlui_post.frag"
HOST = "indra/newview/ssrmluihost.cpp"
SETTINGS = "indra/newview/app_settings/settings.xml"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    vk = _read(ctx, RENDERER)
    for needle in ('#include "ssrmluibackdrop.h"', "ssbackdrop::plan(", "ssbackdrop::isBackdropBlur(", "ssbackdrop::sampleThrough(", "ssbackdrop::source(",
                   '"rmlui_backdrop_shared"', "kBackdropSample", '"rmlui_backdrop_hdr_encode"', "ssbackdrop::hdrWhite("):
        if needle not in vk:
            bad.append("RENDER: %s lacks %s" % (RENDERER, needle))

    frag = _read(ctx, FRAG)
    if "0x800u" not in frag or "gl_FragCoord.xy*pc.viewport.zw" not in frag.replace(" ", ""):
        bad.append("SHADER: %s must sample the shared blur at the screen position for 0x800 draws" % FRAG)
    post = _read(ctx, POST)
    if "pc.images.z == 4u" not in post:
        bad.append("SHADER: %s must have the opaque sample (mode 4) for masked glass" % POST)
    if "pc.images.z == 5u" not in post:
        bad.append("SHADER: %s must have the HDR world's encode at paper white (mode 5)" % POST)
    ctxsrc = _read(ctx, "indra/newview/vkgfx/llvulkancontext.cpp")
    if "target.sceneWhiteNits = mImpl->mHdrOutputActive ? mDisplayPaperWhiteNits : 0.f;" not in ctxsrc:
        bad.append("RENDER: the main UI target must carry the HDR world's paper white (sceneWhiteNits) while HDR output is active")

    host = _read(ctx, HOST)
    if '"UINewSharedBackdrop"' not in host:
        bad.append("HOST: %s must run the blur (.glass) only while UINewSharedBackdrop is on" % HOST)
    settings = _read(ctx, SETTINGS)
    m = re.search(r"<key>UINewSharedBackdrop</key>\s*<map>(.*?)</map>", settings, flags=re.S)
    if not m:
        bad.append("HOST: %s has no UINewSharedBackdrop" % SETTINGS)
    else:
        body = m.group(1)
        if not re.search(r"<key>Persist</key>\s*<integer>0</integer>", body):
            bad.append("HOST: UINewSharedBackdrop is an A/B switch: Persist 0 (never saved)")
        if not re.search(r"<key>Type</key>\s*<string>Boolean</string>", body) or not re.search(
                r"<key>Value</key>\s*<integer>1</integer>", body):
            bad.append("HOST: UINewSharedBackdrop is a Boolean, on by default")
    return bad


def compile_shaders(ctx, result):
    glslc = shutil.which("glslc")
    if not glslc:
        result.warn("no glslc: the RmlUi shaders not compiled")
        return []
    bad = []
    with tempfile.TemporaryDirectory() as tmp:
        for rel in (FRAG, POST):
            c = subprocess.run([glslc, "--target-env=vulkan1.3", "-fshader-stage=frag", "-I", ctx.path("indra/vkclean/shaders"),
                                ctx.path(rel), "-o", os.path.join(tmp, "out.spv")], capture_output=True, text=True)
            if c.returncode:
                bad.append("SHADER: %s does not compile:\n%s" % (rel, c.stdout + c.stderr))
    return bad


def run(ctx, result):
    for rel in (HEADER, TEST):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the backdrop tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_backdrop")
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
    bad = source_rules(ctx) + compile_shaders(ctx, result)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("backdrop tests pass; " if tested else "") + \
            "one blur per frame, glass drawn as its own shape, shaders compile, A/B switch session-only"
