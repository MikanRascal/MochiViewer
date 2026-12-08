"""Regression guard for RT FRONT's cost and history contract: the front layer's work is listed per half-resolution tile.

Pass 14 (RT FORWARD, RenderVKRTReflectionsForward) once traced its camera ray over the WHOLE half-resolution grid in a
~1.8 MB kernel (~1.4 ms on a 5090 for a few windows); a thin selection kernel then listed the tiles with a layer and
RT FORWARD ran indirect over that list. (#1678 rt-plan-4, step 6) The fused RT FORWARD and the selection are gone:
RT TRACE's front-layer mode (clean_deferred_light.comp RT FRONT) is the camera ray -- one 8 x 8 workgroup per
half-resolution tile, z = the views, a thin walk -- and LISTS the tiles where a layer was met (THE FORWARD TILE LIST,
capped by the records: 64 per tile); the shared hit wavefront shades the listed texels and pass 14 is the ray-free
resolve, indirect over the list. Unlisted tiles get the no-layer values from RT TRACE (THE HISTORY CONTRACT: rows 0
and 1 + parity vec4(0), row 5 vec4(0, 0, 0, -1), rows 10 / 11 + parity vec4(0)) -- every history read is accepted only
on a depth match in the reflection history row, so a tile that drops out leaves nothing stale and a tile entering starts
clean.

Pinned here: the list's layout on both sides (130 n + 8 words past the header), the generator's listing (one atomic per
tile, the capacity, the dispatch's x / rows, the view's row numbering) and its no-layer stores, the resolve's
list-driven tile and its uniform early return, the host's dispatches (the half-resolution grid x views for the
generator, indirect at the list's args for the resolve), the header reset, the pipeline gate, and the retired beacon
slots (RT_BC_KERNELS 2 and 11).
"""
import re

NAME = "rt-fwd-tiles"
STAGE = "source"
DESCRIPTION = "RT FRONT lists its blend / water tiles; the resolve runs indirect over them; unlisted tiles keep the no-layer contract"
GUARDS = ("RT FORWARD's full-grid dispatch: ~1.4 ms per frame on a 5090 for a few windows (the heavy kernel's "
          "occupancy paid by every texel without a layer), on the async lighting chain's critical path. And a tile "
          "list that leaves stale forward reflections / history in tiles that dropped out.")

_SH = "indra/vkclean/shaders/"


def _func(text, head):
    i = text.find(head)
    if i < 0:
        return ""
    j = text.find("\n}\n", i)
    return text[i:j] if j > 0 else text[i:]


def _wiring(ctx):
    missing = []

    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()

    d = read(_SH + "clean_deferred_light.comp")
    i = d.find("#elif CLEAN_DEFER_PASS == 14")
    p14 = d[i:d.find("#elif CLEAN_DEFER_PASS == 15", i)] if i >= 0 else ""
    if not p14:
        return ["clean_deferred_light.comp has no pass 14 section"]
    if "#if DEFER_RT_TILES || DEFER_RT_DBG || DEFER_RT_OCC || CLEAN_DEFER_PASS == 14" not in d:
        missing.append("pass 14 does not declare the RT tile buffer (binding 10) its tile list lives in")
    if "uint rftListBase() { return 130u * rtt_args[3] + 8u; }" not in d:
        missing.append("no rftListBase at 130 n + 8 (past the ray list's n x 64 entries)")
    # (rtrefl-merge) the front range of the records: the list header's words 5 / 6, its tiles 64 records each
    for want, why in (
            ("uint rfwRecBase() { return rtt_words[rftListBase() + 5u]; }", "no front range base in the list header (word 5)"),
            ("uint rfwRecCap() { return rtt_words[rftListBase() + 6u]; }", "no front range capacity in the list header (word 6)"),
            ("uint rfwTileCap() { return min(rtt_words[rftListBase() + 4u], rfwRecCap() / 64u); }",
             "the listed tiles are not capped by the list and the front range (64 records per tile)")):
        if want not in d:
            missing.append(why)
    if "CLEAN_RT_FWD_SEL" in d or "kWorldDeferRtFwdSelSpv" in read("indra/vkclean/regen_world_spv.py"):
        missing.append("the retired forward selection (-DCLEAN_RT_FWD_SEL) is back")
    if "rayQuery" in p14:
        missing.append("pass 14 (the resolve) holds a ray query: the front layer's rays belong on the shared wavefront")
    for want, why in (
            ("if (fe >= min(rtt_words[fb], rfwTileCap()) || all(equal(g_draw_push.rtr3.zw, uvec2(0u)))) return;",
             "the resolve does not return (whole workgroup, before the barrier) past the listed count / capacity"),
            ("const uint ft = rtt_words[fb + 8u + fe];", "the resolve does not take its tile from the forward tile list"),
            ("ivec2(int(ft & 0xFFFFu), int(frow)) * 8 + ivec2(gl_LocalInvocationID.xy)",
             "the resolve's texel is not its listed tile's (x | row << 16, 8 x 8; #1608: the row within its view)"),
            ("const uint e = rfwRecBase() + fe * 64u + gl_LocalInvocationIndex;",
             "the resolve's record is not the front range's base + slot x 64 + lane (rtrefl-merge: rfwRecBase)")):
        if want not in p14:
            missing.append(why)
    if "rftSameLayer(h.a, ew)" not in p14 or "rftSameLayer(abs(h.a)" not in p14:
        missing.append("a history read of pass 14 is no longer accepted on the reflection history row's depth")
    # RT TRACE's front-layer mode: the listing + the no-layer values
    t = d.find("    if (layer)\n    {\n        // THE FORWARD TILE LIST")
    gen = d[t:t + 3500] if t >= 0 else ""
    for want, why in (
            ("rtt_words[fb + 8u + at] = gl_WorkGroupID.x | (row << 16);",
             "the generator does not list its tile (x | row << 16; #1608: the row numbers every view's rows)"),
            ("if (at < rfwTileCap())", "the generator appends past the list's / the front range's capacity"),
            ("i = rfwRecBase() + slot * 64u + gl_LocalInvocationIndex;",
             "the generator's records are not the front range's (rtrefl-merge: rfwRecBase + slot x 64 + lane)"),
            ("atomicMax(rtt_words[fb + 1u], min(at + 1u, RTT_ROW));", "the generator does not raise the dispatch's x"),
            ("if (at % RTT_ROW == 0u) atomicAdd(rtt_words[fb + 2u], 1u);", "the generator does not raise the dispatch's rows"),
            ("rfwNoLayer(hp);", "an unlisted tile does not take the no-layer values")):
        if want not in gen:
            missing.append(why)
    nl = _func(d, "void rfwNoLayer(ivec2 hp)")
    for want, why in (
            ("imageStore(uRtFwd, DS_TEXEL(hp), vec4(0.0));", "an unlisted tile's resolved row 0 is not cleared (rtFwdIn: stale)"),
            ("imageStore(uRtFwd, DS_TEXEL(hp + ivec2(0, hsz.y * int(1u + par))), vec4(0.0));",
             "an unlisted tile's history row 1 + parity is not cleared: stale history reappears when it re-enters"),
            ("imageStore(uRtFwd, DS_TEXEL(hp + ivec2(0, hsz.y * 5)), vec4(0.0, 0.0, 0.0, -1.0));",
             "an unlisted tile's layer GI row 5 is not the no-GI value (rtFwdGiIn)")):
        if want not in nl:
            missing.append(why)
    if "length(rtrPositionAt(px) - o) * 0.999 : 4096.0" not in d:
        missing.append("the front layer's camera ray no longer stops at 0.999 x the opaque depth (pass 14's interval)")

    cpp = read("indra/newview/vkgfx/llcleanrenderervk.cpp")
    hdr = read("indra/newview/vkgfx/llcleanrenderervk.h")
    if "{ return kRtTilesHdrBytes + ((VkDeviceSize)mDsRtTileCount * 130u + 8u) * sizeof(uint32_t); }" not in hdr:
        missing.append("rtFwdListOff is not at 130 n + 8 words past the header (rftListBase)")
    rs = _func(cpp, "void LLCleanRendererVK::recordRtFrontResolve(")
    if "vkCmdDispatchIndirect(cmd, mDsRtTiles.buffer, rtFwdListOff() + sizeof(uint32_t));" not in rs:
        missing.append("recordRtFrontResolve does not dispatch the resolve indirect at the forward tile list's args")
    rf = _func(cpp, "void LLCleanRendererVK::recordRtFrontLayerTrace(")
    if "vkCmdDispatch(cmd, (hw + 7u) / 8u, (hh + 7u) / 8u, mViewCount);" not in rf \
            or "rtBcPipe(mRtSplitPipe[RTS_TRACE])" not in rf:
        missing.append("recordRtFrontLayerTrace does not run RT TRACE's front-layer mode over the half-resolution grid x views")
    rr = _func(cpp, "void LLCleanRendererVK::recordRtReflect(")
    # (rtrefl-merge) round 1 first (its camera ray beside the main rays' selection), its reflection rays in the shared
    # round, the resolve after the round
    if "if (front) recordRtFrontLayerTrace(cmd, sp, onAsync);" not in rr \
            or "if (front) recordRtFrontLayerShade(cmd, sp, qp, onAsync);" not in rr \
            or "if (front) recordRtFrontResolve(cmd, sp, onAsync);" not in rr:
        missing.append("recordRtReflect does not record RT FRONT's round 1 first and its resolve after the shared round")
    mi = _func(cpp, "void LLCleanRendererVK::recordRtMarkInit(")
    if ("const uint32_t fwdl[kRtFwdListHdrWords] = {0u, 0u, 0u, 1u, mRtFwdTileCount, mRtRecFrontBase, mRtRecFrontCap, 0u};" not in mi
            or "vkCmdUpdateBuffer(cmd, mDsRtTiles.buffer, rtFwdListOff(), sizeof(fwdl), fwdl);" not in mi):
        missing.append("recordRtMarkInit does not reset the forward tile list (count 0, dispatch (0, 0, 1), capacity, "
                       "the front range)")
    if not re.search(r"\+ \(\(VkDeviceSize\)kRtFwdListHdrWords \+ fwdTiles\) \* sizeof\(uint32_t\)", cpp):
        missing.append("mDsRtTiles is not sized for the forward tile list")
    if "mRtFwdNow = mRtReflNow && mRtFrontPipe && mRtFwdTileCount != 0u && rtrFwd;" not in cpp \
            or "if (!mRtSplitNow) mRtFwdNow = false;" not in cpp:
        missing.append("RT FRONT may run without its resolve pipeline or without the split's records / region")
    if "mRtFwdPipe" in cpp or "mRtFwdSelPipe" in cpp:
        missing.append("the retired mRtFwdPipe / mRtFwdSelPipe are back")
    rg = read("indra/vkclean/regen_world_spv.py")
    bc = rg[rg.find("RT_BC_KERNELS = ["):]
    bc = bc[:bc.find("]")]
    names = re.findall(r'"(kWorld\w+)"|\b(None)\b', bc)
    names = [a or b for a, b in names]
    if len(names) != 11 or names[1] != "None" or names[10] != "None":
        missing.append("RT_BC_KERNELS: slots 2 and 11 (the retired forward pass / selection) are not retired (None)")
    if "kRtBcKernels = 11u" not in hdr or "constexpr uint32_t kRtBcRetired = (1u << 1u) | (1u << 10u);" not in cpp:
        missing.append("kRtBcKernels is not 11 with slots 2 / 11 retired (kRtBcRetired)")
    return missing


def run(ctx, result):
    missing = _wiring(ctx)
    if missing:
        result.fail("\n".join(missing))
        return
    result.summary = "front-layer listing in RT TRACE + no-layer clears + indirect ray-free resolve + retired twins"
