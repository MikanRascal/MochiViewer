"""Moment-based OIT (RenderVKAlphaMBOIT): avatars never routed to it, mode 0 (the sorted A/B) untouched, live unsaved settings."""
import re
import xml.etree.ElementTree as ET
NAME = "mboit"
STAGE = "source"
DESCRIPTION = "MBOIT: avatar faces collapse in its VS, mode 0 SPIR-V order kept, the sorted path when off, settings Persist 0"
GUARDS = "Avatars composited out of order through MBOIT; an inserted variant renumbering (changing) every RT kernel; a saved A/B switch."

def run(ctx, result):
    def read(p):
        with open(ctx.path(p), encoding="utf-8") as f: return f.read()
    vert = read("indra/vkclean/shaders/clean_draw.vert")
    frag = read("indra/vkclean/shaders/clean_draw.frag")
    common = read("indra/vkclean/shaders/clean_draw_common.glsl")
    regen = read("indra/vkclean/regen_world_spv.py")
    cpp = read("indra/newview/vkgfx/llcleanrenderervk.cpp")
    mod = read("indra/newview/vkgfx/llcleanalphamboitvk.cpp")
    bad = []
    # 1. Avatars never reach the moments / shade passes: their VS collapses every avatar face.
    m = re.search(r"#ifdef CLEAN_VS_MB_WORLD\s*\n\s*if \(avatarDepthFace\(inst\.flags\) \|\| \(inst\.flags & 1u\) != 0u\)\s*\n\s*\{\s*\n\s*gl_Position = vec4\(0\.0, 0\.0, -2\.0, 1\.0\);", vert)
    if not m:
        bad.append("clean_draw.vert CLEAN_VS_MB_WORLD must collapse every avatar face (avatarDepthFace or rigged)")
    if "kWorldVertMbWorldSpv" not in mod or mod.count("d.vert = vs;") < 2:
        bad.append("the moments and shade pipelines must use the world-only VS (kWorldVertMbWorldSpv)")
    if "pushPad0(padStatic | kPushAvDepthPre);" not in cpp:
        bad.append("the sorted static pass beside MBOIT must draw the avatar faces only (kPushAvDepthPre)")
    # 2. Mode 0: nothing recorded, the sorted static draw unchanged; MB code only in MB variants.
    if "if (!mMbNow) return;" not in cpp:
        bad.append("mbSide must record nothing when MBOIT is off")
    if 'else drawListBlend(mAlphaPipe, stat, stat_ctr, post ? "g_p2_post_static" : "g_p2_pre_static");' not in cpp:
        bad.append("the sorted static draw (the frames the split does not take) must stay")
    # 2a. (#1678 unit 3) the rigged lists' shade under MBOIT keeps the exact avatar alpha-depth test (eyes behind
    #     eyelids): the shade resumes over mAvDepth before the rigged draw
    i_res = cpp.find("mAlphaMB->resumeShadeOver(cmd, mAvDepth.view, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL);")
    i_rig = cpp.find("rigDraw(mBlendSplit->blendMbRigPipe(), padMb | kPushBsRig);")
    if i_res < 0 or i_rig < 0 or i_res > i_rig or "if (mMbRigNow && mAvDepthNow && mAvDepth.view)" not in cpp:
        bad.append("MBOIT's rigged shade must test against the avatar alpha depth (eyes through eyelids, #1678)")
    if "#if defined(CLEAN_MB_SHADE) && defined(CLEAN_MB_TIER_CHEAP)" not in common:
        bad.append("the cheap-tier visibility override must exist only in the MBOIT cheap shade module")
    # 2b. Never block the frame on MBOIT compiles: no wait on its jobs outside shutdown, -O0 never used.
    if "mJob.wait()" in mod or "-O0" in regen[regen.index("MOMENT-BASED OIT (RenderVKAlphaMBOIT)"):]:
        bad.append("MBOIT must not wait on its compile jobs in the frame loop, nor ship unoptimised SPIR-V")
    if "if (mAlphaMB->pipelinesPending()) mAlphaMB->cancelJobs();" not in cpp:
        bad.append("switching MBOIT off must park a module whose compiles still run (no destroy / wait)")
    # 3. The variants are appended after every existing entry (RT_DIAG_K = table index: an insertion renumbers).
    try:
        # (rt-plan-2: the VR-only RT shadow mask twin that used to precede them is deleted; the hang-beacon twins are
        #  the last appended block before MBOIT)
        if regen.index('_rt_bc_src = {') > regen.index('"kWorldVertMbWorldSpv"'):
            bad.append("the MBOIT variants must be appended after the beacon variants (RT_DIAG_K renumbering)")
    except ValueError:
        bad.append("regen_world_spv.py: MBOIT / beacon variant entries missing")
    # 4. Settings: internal MBOIT knobs live/unsaved; RenderVKMBOITHalfRes user-visible (Persist 1, U32, default 2 = Auto).
    root = ET.fromstring(read("indra/newview/app_settings/settings.xml")).find("map")
    children = list(root)
    settings = {children[i].text: children[i + 1] for i in range(0, len(children), 2)}
    for key in ("RenderVKAlphaMBOIT", "RenderVKMBOITHalfRes", "RenderVKMBOITCutoff", "RenderVKMBOITFullWeight", "RenderVKMBOITDebug"):
        item = settings.get(key)
        if item is None:
            bad.append(key + " missing"); continue
        f = {list(item)[i].text: list(item)[i + 1].text for i in range(0, len(list(item)), 2)}
        if key == "RenderVKMBOITHalfRes":
            if f.get("Persist") != "1" or f.get("Type") != "U32" or f.get("Value") != "2":
                bad.append("RenderVKMBOITHalfRes must be Persist 1, U32, default 2 (Automatic)")
        elif f.get("Persist") != "0":
            bad.append(key + " must be Persist 0")
        if key == "RenderVKAlphaMBOIT" and f.get("Value") not in ("1", "3"):
            bad.append("RenderVKAlphaMBOIT must default to 1 or 3 (OIT is the default alpha path)")
    # 5. Dense stacks (agents/claude_mboit_robust_report.md): the shaded T relative to the nearest layer (absolute T
    #    underflowed the fp16 sums to black), the nearest-layer target MIN-blended, and the cutoff still the ABSOLUTE
    #    eta = 0 bound (a cut on the relative T dropped a whole stack behind a faint pane: the background leaked).
    mbg = read("indra/vkclean/shaders/clean_mboit.glsl")
    if (frag.count("g_mb_T = mbSampleTransLut(") + frag.count("g_mb_T = mbRelT(")) != 2 or "mbFrontT" in frag:
        bad.append("both MBOIT shade sites must take T relative to the nearest layer (mbSampleTransLut / mbRelT)")
    cut = mbg[mbg.index("float mbCutoff("):]
    if "mbFraction(mode, momA, momB, mid, 0.0)" not in cut or "mbNearFraction" in cut:
        bad.append("the MBOIT cutoff must stay the absolute conservative bound (eta 0), not the relative T")
    if "d.minMrtMask = 1u << 2;" not in mod or "outReact = vec4(z);" not in frag:
        bad.append("the moments pass must MIN its nearest-layer depth into attachment 2")
    for b in bad: result.fail(b)
    if not bad: result.summary = "avatar faces collapse in the MBOIT VS, sorted path untouched when off, variants appended, settings live/unsaved"
