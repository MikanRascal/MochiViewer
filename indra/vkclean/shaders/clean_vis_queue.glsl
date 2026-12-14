// vkclean -- THE VISIBILITY QUEUE (#1039; #1678 round 8; LLCleanRendererVK::visQueue*, llcleanvisqueuevk.cpp): the
// shared hit wavefront's ray requests. Per consumer (GI hits, RT reflections + mirrors, RT FRONT, RT PROBE faces):
// REQ (clean_deferred_light.comp vqHitRequests: the LIGHT's picks) writes each hit's ENTRY -- the hit's ray set-up once
// -- and appends one 4-byte REQUEST per ray; ONE lean walk kernel (clean_deferred_light.comp VIS WALK) traces every
// request, setting its ray up from the entry; the RESOLVE (the shared MISS / LIGHT, RT FRONT's finish) reads the
// entry's results. No shading kernel traces (#1678 REVISION rule 1).
//
// THE LAYOUT (visq-entry, 2026-11-24: 192 -> 96 B per GI texel at K 1). The host sizing is llcleanvisqueuelayout.h
// (the `vis-queue-layout` check pins the two together). One REGION per consumer, its own buffer, found by device
// address (push rtr3.zw). In 32-bit words:
//   [0, 64)              THE HEADER, 16 uvec4:
//     q[0]   x the requests appended this frame, yzw the WALK's indirect dispatch (64 lanes per workgroup in VQ_ROW-wide
//            rows, 1) -- the host writes (0, 0, 0, 1) before REQ, REQ's appends raise it (atomicMax: monotone)
//     q[1]   x the request capacity (entries x vqReqPer: the most requests an entry can make -- never refused), y the
//            ENTRY capacity (every entry of the consumer has one), z the entry STRIDE in words (vqStrideWords), w the
//            hit shadow-ray budget K the entries were sized for (host)
//     q[2]   xy the RT records' device address, z their capacity (the RT region; GI 0), w the LAYOUT bits VQ_L_* (host)
//     q[3]   REQ's counters: x entries that wanted a sun ray, y of them a constant (no ray), z 0, w requests refused
//            at the request capacity (never, by construction)
//     q[4]   REQ's counters: x occlusion requests, y budgeted light requests, z entries whose local lights REQ walked
//     q[5..15] reserved
//   [64, 64 + reqCap)    THE REQUESTS, one word each: entry << 3 | VQ_SEL_* (the ray's kind: the sun / moon, the
//                        occlusion ray, budget pick j). Entries < 2^26 (host): the word cannot overflow.
//   [64 + reqCap + e x stride, + stride)   ENTRY e (word offsets below; K = q[1].w, lf = q[2].w):
//     SET-UP (REQ writes; the walk reads -- never written once REQ is done):
//       VQ_E_P      3  the hit P (f32, absolute region space as the TLAS: REQ's exact bits, nothing rebased)
//       VQ_E_LIFT   1  the terminator lift's height along Ng (f32; rtHitSunRay's lift = Ng x it)
//       VQ_E_NG     1  the hit's arrival-side Ng as the RT LIT RECORD's oct word (r1.y, the word REQ itself decoded:
//                      the walk decodes the same bits with the same rtLitUnoct); water: VQ_EF_WATER, (0, 0, 1)
//       VQ_E_FOOT   1  the hit's footprint (rt_surf_foot: a traced sun ray's cone, and the later rays' when narrowed)
//       VQ_E_W0     1  rt_cone_width0 as REQ had it (the incoming cone: the later rays' when not narrowed)
//       VQ_E_SPREAD 1  rt_cone_spread, likewise
//       VQ_E_ANISO  1  rt_cone_aniso (every ray of the hit)
//       VQ_E_FLAGS  1  VQ_EF_* (narrow, water, the budget's ray count n, each pick's fixture rule) | the sun ray's
//                      switches VQ_F_* (bits 8-15)
//       VQ_E_LI     K  pick j's light index (u32; the walk sets its ray up with rtrProjRaySetup as REQ did)
//     RESULTS (REQ writes the constants / shares, the walk -- one lane per request, its own words -- the rest):
//       vqEoSun     4  the sun / moon visibility x tint (f32 rgb), w VQ_RES_*
//       vqEoSum     3  the local lights' sum UNSHADOWED (RT_SHADE_BUDGET_OUT: every share in), rgb f32
//       vqEoK(j)    4  per pick j < K: REQ the shadowable share (rgb f32), the walk replaces it with share x (1 - vis)
//                      (the part its ray finds blocked); w VQ_RES_* | the lamp-ray reasons << 8 (RenderVKGIDebug 11)
//       vqEoOcc     8  (VQ_L_OCC: the RT region) REQ the occlusion ray (origin xyz, direction xyz, f32 exact), the
//                      walk its visibility (+6) and blocker distance (+7, rt_block_t)
//       vqEoLayers  8  (VQ_L_LAYERS: the RT region; the GI's with gi-glass) LAYERS' composite: their light (rgb),
//                      count (+3), the colour transmittance (+4 rgb), the grey T (+7, f32)
// Every field the walk or the resolve reads is the producer's exact 32-bit value; the only value the walk derives
// is the budget pick's ray (rtrProjRaySetup on the stored P / Ng word / light index: the same function REQ called on the
// same bits) -- the precedent being the sun ray, which the walk already set up from the hit (round 8).
// Requires GL_EXT_buffer_reference (+ uvec2), subgroup ballot, the draw push (g_draw_push).
#ifndef CLEAN_VIS_QUEUE_GLSL
#define CLEAN_VIS_QUEUE_GLSL

#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
layout(buffer_reference, std430, buffer_reference_align = 16) buffer VqRegion { uvec4 q[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) buffer VqWords { uint w[]; };

#define VQ_HDR_WORDS 16u      // the header in uvec4
#define VQ_HDR_U32   64u      // ... in words
#define VQ_ROW       65535u   // (the WALK dispatch's row width: maxComputeWorkGroupCount's floor)
// a request word's ray (bits 0-2; the entry in bits 3-31)
#define VQ_SEL_SUN   0u       // the hit's sun / moon ray (the walk runs rtHitSunRay: escape check, back-face, origin)
#define VQ_SEL_OCC   1u       // (VQ_L_OCC) the RT reflection hit's occlusion ray (the grey walk over the world blockers)
#define VQ_SEL_REUSE 2u       // GI reservoir reuse visibility ray (binary alpha-tested walk: RT_MASK_SHADOW & ~RT_MASK_BLEND)
#define VQ_SEL_K0    4u       // + j: budget pick j's light ray (rtrProjRay: the coloured walk over the opaque set)
// the walk's kinds (clean_vis_walk.glsl rtVisQueued's)
#define VQ_K_SUN     1u
#define VQ_K_OCC     2u
#define VQ_K_LIGHT   3u
#define VQ_K_REUSE   4u
// the sun ray's switches (VQ_E_FLAGS bits 8-15; rtSunRayVis')
#define VQ_F_OPAQUE  256u     // the force-opaque walk
#define VQ_F_SPLIT   512u     // the translucent split (RenderVKRTTranslucentSplit)
#define VQ_F_PARITY  1024u    // LL's blend-caster thresholds (RenderVKRTBlendShadowParity)
#define VQ_F_RGB     2048u    // coloured translucency (#212, RenderVKTranslucentShadows)
#define VQ_F_FOLIAGE 4096u    // the foliage rules (#735; rtFoliageSet)
#define VQ_F_COARSE  8192u    // blend casters at their texture's mean (RenderVKProbeRTBlendCoarse)
#define VQ_F_GI_SLIM 16384u   // GI diffuse bounce: single binary opaque+alphamask shadow walk (no split/RGB/foliage/escape)
// the entry's own bits (VQ_E_FLAGS)
#define VQ_EF_NARROW  1u      // REQ predicts a traced sun ray: the later rays take the footprint cone (foot, spread 0)
#define VQ_EF_WATER   2u      // a water hit: Ng = (0, 0, 1); its occlusion ray keeps the incoming cone
#define VQ_EF_FRONT   8u      // RT FRONT round-1 layer: local-light rays include RT_MASK_BLEND casters
#define VQ_EF_N_SHIFT 4u      // bits 4-6: the budget's rays n (<= K): picks 0 .. n - 1 hold shares
#define VQ_EF_FIX0    65536u  // << j: pick j's light takes its own-fixture rule (rt_fix_*; RTR_FIX_MAX at REQ)
// the region's layout (q[2].w)
#define VQ_L_OCC     1u       // entries carry the occlusion ray + its result (the RT region)
#define VQ_L_LAYERS  2u       // entries carry LAYERS' composite (the RT region; the GI's with gi-glass)
// result flags (a result's w)
#define VQ_RES_WALKED 1u      // the walk kernel traced it
#define VQ_RES_CONST  2u      // the producer's constant (no ray)
#define VQ_K_MAX     4u       // (= RT_SHADE_PROJ_MAXK)
// THE ENTRY's word offsets (llcleanvisqueuelayout.h mirrors them)
#define VQ_E_P        0u
#define VQ_E_LIFT     3u
#define VQ_E_NG       4u
#define VQ_E_FOOT     5u
#define VQ_E_W0       6u
#define VQ_E_SPREAD   7u
#define VQ_E_ANISO    8u
#define VQ_E_FLAGS    9u
#define VQ_E_LI       10u
#define VQ_SUN_WORDS   4u
#define VQ_SUM_WORDS   3u
#define VQ_PICK_WORDS  4u
#define VQ_OCC_WORDS   8u
#define VQ_LAYER_WORDS 8u
uint vqEoSun(uint K)          { return VQ_E_LI + K; }
uint vqEoSum(uint K)          { return vqEoSun(K) + VQ_SUN_WORDS; }
uint vqEoK(uint K, uint j)    { return vqEoSum(K) + VQ_SUM_WORDS + VQ_PICK_WORDS * j; }
uint vqEoOcc(uint K)          { return vqEoK(K, K); }
uint vqEoLayers(uint K, uint lf) { return vqEoOcc(K) + ((lf & VQ_L_OCC) != 0u ? VQ_OCC_WORDS : 0u); }
uint vqStrideWords(uint K, uint lf) { return vqEoLayers(K, lf) + ((lf & VQ_L_LAYERS) != 0u ? VQ_LAYER_WORDS : 0u); }
uint vqReqPer(uint K, uint lf)   { return 1u + ((lf & VQ_L_OCC) != 0u ? 1u : 0u) + K; }

VqRegion vqRegion() { return VqRegion(g_draw_push.rtr3.zw); }
VqWords vqWords()   { return VqWords(g_draw_push.rtr3.zw); }
uint vqReqCap(VqRegion r)   { return r.q[1].x; }
uint vqEntryCap(VqRegion r) { return r.q[1].y; }
uint vqStride(VqRegion r)   { return r.q[1].z; }
uint vqBudgetK(VqRegion r)  { return min(r.q[1].w, VQ_K_MAX); }
uint vqLayout(VqRegion r)   { return r.q[2].w; }
// entry e's first word
uint vqEntryWord(VqRegion r, uint e) { return VQ_HDR_U32 + vqReqCap(r) + e * vqStride(r); }
vec3 vqLoad3(VqWords m, uint a) { return uintBitsToFloat(uvec3(m.w[a], m.w[a + 1u], m.w[a + 2u])); }
void vqStore3(VqWords m, uint a, vec3 v)
{
    const uvec3 b = floatBitsToUint(v);
    m.w[a] = b.x; m.w[a + 1u] = b.y; m.w[a + 2u] = b.z;
}
// A constant result for ray sel of the entry at word eb (no ray: the resolve reads it as the walk's).
void vqStoreConst(VqRegion r, uint eb, uint sel, vec3 vis)
{
    VqWords m = vqWords();
    const uint K = vqBudgetK(r);
    if (sel == VQ_SEL_OCC)
    {
        const uint a = eb + vqEoOcc(K);
        m.w[a + 6u] = floatBitsToUint(vis.x); m.w[a + 7u] = floatBitsToUint(1e30);
        return;
    }
    if (sel == VQ_SEL_REUSE)
    {
        m.w[eb + vqEoSun(K)] = floatBitsToUint(vis.x);
        return;
    }
    const uint a = eb + (sel == VQ_SEL_SUN ? vqEoSun(K) : vqEoK(K, sel - VQ_SEL_K0));
    vqStore3(m, a, vis);
    m.w[a + 3u] = VQ_RES_CONST;
}
// REQ's append: every active lane calls it once (want: this lane has the request). One atomic per subgroup (its lanes
// take consecutive slots: a warp's rays stay together -- spatial coherence for the walk), the electing lane raises the
// WALK's indirect dispatch to cover the new end. No cross-subgroup scan (no REQUIRE_FULL_SUBGROUPS). A slot past the
// request capacity (never: the host sizes it for the most requests an entry can make) gets a constant unshadowed
// result and is counted. e: the entry (its set-up written by the caller), sel: VQ_SEL_*. True when queued.
bool vqPush(VqRegion r, bool want, uint e, uint eb, uint sel)
{
    const uvec4 b = subgroupBallot(want);
    const uint n = subgroupBallotBitCount(b);
    uint base = 0u;
    if (subgroupElect() && n != 0u)
    {
        base = atomicAdd(r.q[0].x, n);
        const uint groups = (min(base + n, vqReqCap(r)) + 63u) / 64u;
        atomicMax(r.q[0].y, min(groups, VQ_ROW));
        atomicMax(r.q[0].z, (groups + VQ_ROW - 1u) / VQ_ROW);
    }
    base = subgroupBroadcastFirst(base);   // (the electing lane's: before any lane leaves)
    if (!want) return false;
    const uint slot = base + subgroupBallotExclusiveBitCount(b);
    if (slot >= vqReqCap(r))
    {
        atomicAdd(r.q[3].w, 1u);
        // (unshadowed: lit, nothing of a budgeted light's share blocked)
        vqStoreConst(r, eb, sel, sel >= VQ_SEL_K0 ? vec3(0.0) : vec3(1.0));
        return false;
    }
    vqWords().w[VQ_HDR_U32 + slot] = (e << 3u) | sel;
    return true;
}
// REQ's counters ([3]: one atomic per subgroup and counter; every active lane calls it once).
void vqCount(VqRegion r, uint wanted, uint consts, uint past)
{
    const uint sw = subgroupAdd(wanted), sc = subgroupAdd(consts), sp = subgroupAdd(past);
    if (subgroupElect())
    {
        if (sw != 0u) atomicAdd(r.q[3].x, sw);
        if (sc != 0u) atomicAdd(r.q[3].y, sc);
        if (sp != 0u) atomicAdd(r.q[3].z, sp);
    }
}
// [4]'s counters, likewise.
void vqCount2(VqRegion r, uint occ, uint lights, uint walked)
{
    const uint so = subgroupAdd(occ), sl = subgroupAdd(lights), sh = subgroupAdd(walked);
    if (subgroupElect())
    {
        if (so != 0u) atomicAdd(r.q[4].x, so);
        if (sl != 0u) atomicAdd(r.q[4].y, sl);
        if (sh != 0u) atomicAdd(r.q[4].z, sh);
    }
}

#endif
