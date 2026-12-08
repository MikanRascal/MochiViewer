"""The new interface's edges are anti-aliased (#703: rounded corners, borders, circles and drawn icons
looked pixellated at 1080p, UI scale 1).

RmlUi tessellates rounded boxes, borders and paths into plain triangles and leaves the edge
anti-aliasing to the backend (its GL3 reference renders its layers multisampled). Compiles
scripts/check/test_rmlui_msaa.cpp with the host C++ compiler and runs it: the sample count (4 at up
to 1.25 px per UI unit, 2 above, capped by memory and device support, no setting) and the flat-quad
test that keeps text, images and square boxes single-sampled.

Source rules:
  RENDER    ssrmluivk.cpp picks the count with ssrmluimsaa::samples, keeps flat lists single-sampled
            (ssrmluimsaa::flatQuads), resolves a multisampled target before it is read
            (vkCmdResolveImage), resolves the clip mask in its pass (VK_RESOLVE_MODE_AVERAGE_BIT) and
            composites the base layer per segment ("rmlui_base_composite").
  PIPELINES the UI pipelines are keyed by the target format and sample count (GraphicsPipelineDesc::
            samples) and requested again while missing: a format latch (HDR / frame-generation UI
            layers are RGBA8, the swapchain BGRA8) left the layer undrawn for the session.
  BUDGET    the UI target allowance counts the multisampled targets (kUIMsaaTargetsPerExtent).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "rmlui-msaa"
STAGE = "source"
DESCRIPTION = "the RmlUi layer draws anti-aliased: sample policy and flat-quad tests; resolve, pipelines and budget wired"
GUARDS = ("#703: the new interface's curved edges aliased (no multisampling in the Vulkan RmlUi backend); a UI "
          "pipeline set latched to the first target format (the layer vanished after an HDR / frame-generation switch).")

HEADER = "indra/newview/vkgfx/ssrmluimsaa.h"
TEST = "scripts/check/test_rmlui_msaa.cpp"
RENDERER = "indra/newview/vkgfx/ssrmluivk.cpp"
PIPELINE_H = "indra/newview/vkgfx/vk_pipeline.h"
PIPELINE = "indra/newview/vkgfx/vk_pipeline.cpp"
WORLD_H = "indra/newview/vkgfx/llcleanrenderervk.h"
HOST = "indra/newview/ssrmluihost.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    vk = _read(ctx, RENDERER)
    for needle in ('#include "ssrmluimsaa.h"', "ssrmluimsaa::samples(", "ssrmluimsaa::flatQuads(", "vkCmdResolveImage(",
                   "VK_RESOLVE_MODE_AVERAGE_BIT", '"rmlui_base_composite"', "createImage2DMultisample(", "d.samples"):
        if needle not in vk:
            bad.append("RENDER: %s lacks %s" % (RENDERER, needle))
    if "return format == targetFormat &&" in vk:
        bad.append("PIPELINES: %s latches its pipelines to the first target format" % RENDERER)
    if "vkPipelinePending(" not in vk:
        bad.append("PIPELINES: %s must request a missing UI pipeline again (a refused request stays empty)" % RENDERER)
    if "VkSampleCountFlagBits samples" not in _read(ctx, PIPELINE_H):
        bad.append("PIPELINES: GraphicsPipelineDesc has no sample count")
    pipe = _read(ctx, PIPELINE)
    if "ms.rasterizationSamples = desc.samples;" not in pipe or "d.samples != VK_SAMPLE_COUNT_1_BIT" not in pipe:
        bad.append("PIPELINES: %s must rasterise at desc.samples and key it when not 1" % PIPELINE)
    if "kUIMsaaTargetsPerExtent" not in _read(ctx, WORLD_H):
        bad.append("BUDGET: %s's UI target allowance must count the multisampled targets" % WORLD_H)
    if "setPixelRatio(" not in _read(ctx, HOST):
        bad.append("HOST: %s must pass the dp ratio (the sample count follows it)" % HOST)
    return bad


def run(ctx, result):
    for rel in (HEADER, TEST):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the anti-aliasing tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_rmlui_msaa")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview/vkgfx"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True, timeout=30)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("sample policy / flat-quad tests pass; " if tested else "") + \
            "resolve before reads, mask resolved in its pass, base layer per segment, pipelines keyed by format + samples"
