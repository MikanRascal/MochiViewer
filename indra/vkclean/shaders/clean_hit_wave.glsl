void rtrStatsHit()
{
    [[unroll]] for (int k = 0; k < RTR_HIT_WORDS; ++k)
    {
        const uint v = subgroupAdd(g_rtr_stat[k]);
        if (subgroupElect() && v != 0u) atomicAdd(rtt_hit[k], v);
    }
}
void rtrStatsRegir()
{
    if (rtrRegirOn())   // (push constant: uniform)
    {
        const uint a5 = g_rtr_stat[5], a6 = g_rtr_stat[6];
        const uint v[7] = uint[7](a5 & 0xFFu, (a5 >> 8) & 0xFFu, (a5 >> 16) & 0xFFu, a5 >> 24,
                                  a6 & 0xFFFFu, g_rtr_stat[7], a6 >> 16);
        [[unroll]] for (int k = 0; k < 7; ++k)
        {
            const uint t = subgroupAdd(v[k]);
            if (subgroupElect() && t != 0u) atomicAdd(rg.stat[3 + k], t);
        }
    }
}
vec3 rtrMarkEnv(uvec4 m)
{
    const vec2 k = unpackHalf2x16(m.z & 0x7FFFFFFFu);
    return k.x > 0.0 ? dsUnpackRGB9E5(m.x) / k.x : (k.y > 0.0 ? dsUnpackRGB9E5(m.y) / k.y : vec3(0.0));
}
// One binned MISS / MAT / REQ / LAYERS / LIGHT program for GI, reflection and dense mirror generators.
// Consumer and quality are runtime push/record data. No consumer specialization constants.
// (round 8, #1678 REVISION rule 1) only LAYERS traces (the blend layers along the consumer's ray); every other ray of
// the hit's shading is a REQ request the walk kernel traces (clean_deferred_light.comp, VQ_SHARED_*).
layout(buffer_reference, std430, buffer_reference_align=16) buffer HitWaveRecords { uvec4 q[]; };
// The RT records' address: MAT's push rtr3.zw; the queue stages' push names the region there, whose header word 2
// carries it (LLCleanRendererVK::visQueueHdrW2).
#if CLEAN_SHARED_HIT == 2
uvec2 hitRecordAddr() { return g_draw_push.rtr3.zw; }
#else
uvec2 hitRecordAddr() { return vqRegion().q[2].xy; }
#endif
HitWaveRecords hitRecords() { return HitWaveRecords(hitRecordAddr()); }
// (occ-wave B1, measured and reverted 2026-11-27) THE HIT RECORD KEEPS THE OBJECT-TO-WORLD (q2.yzw..q5.x). Storing the
// TLAS record index instead and rebuilding o2w in MAT from the TLAS records was bit-identical on the 7900 XTX (0 of ~65M
// hits differed) and cut TRACE's VGPRs (GI 133 -> 123, RT 187 -> 165), but the GI TRACE ran 4-5 % slower at 4K
// (c_gi_trace +0.15-0.2 ms: the extra resident waves cost the traversal more than the 48 B per hit saved) and MAT gained
// nothing. Re-measure before trying it again (agents/claude_occ_wave_report.md, commit d4530e90a3).
uint hitWords() { return (g_draw_push.rtr3.x+3u)/4u; }
uint hitRecordStart() { return RTR_REC_LISTS+RTR_REC_LISTS*hitWords(); }
uvec4 hitRead(uint index) { return hitConsumerGi() ? gi_hit[index] : hitRecords().q[index]; }
void hitWrite(uint index,uvec4 value)
{
    if (hitConsumerGi()) gi_hit[index]=value; else hitRecords().q[index]=value;
}
// (#1713 A7) this lane's GI entry is a layer receiver (no texel: no change tag, no REUSE)
bool g_gi_layer_entry=false;
// Every stage takes the listed view before reading pc, the frame's camera, or its consumer's guides.
bool hitLane(out uint base,out uint index,out ivec2 texel,out ivec2 pixel)
{
    base=0u;index=0u;texel=ivec2(0);pixel=ivec2(0);
    // The same recording's push bounds both the dispatch domain and every scratch lookup.
    const uint capacity=g_draw_push.rtr3.x,groups=(capacity+63u)/64u;
    if (gl_WorkGroupID.x>=min(groups,65535u) || gl_WorkGroupID.y>=(groups+65534u)/65535u) return false;
    const uint lane=(gl_WorkGroupID.y*65535u+gl_WorkGroupID.x)*64u+gl_LocalInvocationIndex;
    if (hitConsumerGi())
    {
        const ivec2 dims=ivec2(g_draw_push.rtr2.xy+0.5);
        // (round 8) the miss list: MISS, and LAYERS with bin 7; index = the entry's id (its queue entry): a GI texel's,
        // or (#1713 A7) past the texels a layer receiver's (clean_deferred_light.comp GI LAYER RECEIVERS)
#if CLEAN_SHARED_HIT == 1
        const bool missList=true;
#else
        const bool missList=(g_draw_push.rtr3.y&7u)==7u;
#endif
        const uint count=giEntries(dims);
        if (missList)
        {
            if (!giShadeListId(GI_HDR_MISS,dims,index)) return false;
        }
        else
        {
            const uint words=giListWords(dims),bin=g_draw_push.rtr3.y&7u;
            if (bin>=5u || capacity!=count) return false;
            const uint header=GI_REC_LIST+2u*words+bin;
            if (lane>=min(gi_hit[header].x,count)) return false;
            index=gi_hit[GI_REC_LIST+2u*words+5u+bin*words+lane/4u][lane&3u];
            if (index>=count) return false;
        }
        base=giRecBase(index,dims);
        const vec3 P=uintBitsToFloat(gi_hit[base+5u].yzw);
        vec2 scale;
        g_gi_layer_entry=index>=giTexels(dims);
        if (g_gi_layer_entry)
        {
            // (a layer receiver: its block's centre pixel, 2 render px per texel -- TRACE's ray cone)
            vec3 Ps,N,Ng;
            giLayerSrc(index-giTexels(dims),dims,Ps,N,Ng,texel);
            g_gi_view=0u;pixel=giLayerPixel(texel);scale=vec2(2.0);
        }
        else
        {
            texel=giTexelAt(index,dims,g_gi_view);
            pixel=giRenderPixel(texel,dims,scale);
        }
        giRayCone(pixel,scale,P);
        g_rtr_mirror=false;
    }
    else
    {
        HitWaveRecords records=hitRecords();
        const uint bin=g_draw_push.rtr3.y&15u,cap=g_draw_push.rtr3.x;
        if (bin>=12u || all(equal(hitRecordAddr(),uvec2(0u)))) return false;
        if (lane>=min(records.q[bin].x,cap)) return false;
        index=records.q[RTR_REC_LISTS+bin*hitWords()+lane/4u][lane&3u];
        if (index>=cap) return false;
        base=hitRecordStart()+8u*index;
        // (rtrefl-merge) THE LANE'S SOURCE: its record's tag (RT TRACE: q0.w bits 16-17) -- one bin of the shared round
        // mixes the main reflection rays, the front layer's and the probe faces'; RT FRONT round 1 (the layer) is the
        // front by its push mode (its records carry the layer's RFW flags there)
        g_hit_src=hitFrontLayer() ? RTR_SRC_FRONT : (records.q[base].w>>RTR_REC_SRC_SHIFT)&3u;
        // (RT FRONT / RT PROBE) the texel's ray-list-style entry in the record's q6.w (RT TRACE writes it), else the
        // ray list's -- a probe face's: its face texel (view 0; no screen pixel, never bounded by the render extent)
        const bool probe=hitConsumerProbe();
        const uint rb=2u*rtt_args[3]+1u;
        const uint entry=(hitConsumerFront() || probe) ? records.q[base+6u].w : rtt_words[rb+7u+index];
        g_gi_view=rttRayView(entry);pixel=rttRayPx(entry);texel=pixel>>1;
        if (g_gi_view>=uint(kViewCount)) return false;
        if (!probe && any(greaterThanEqual(pixel,ivec2(g_draw_push.width,g_draw_push.height)))) return false;
        // (RT PROBE: the capture's camera-medium sky state -- clean_probe_sky.frag's g_cm_capture_sky / _secondary_sky
        //  from the probe origin -- is NOT taken at the hits: it inlines the medium's boundary + finite-prefix models into
        //  LIGHT, 126k -> 292k words, past rule 2's budget. The probe hits' sky env and haze take the main view's medium
        //  model; the faces' sky itself is the pre-drawn ProbeSkyFrag one, with the capture state.)
        g_hit_quality=records.q[base+7u].x;
        g_rtr_mirror=!hitConsumerFront() && !probe && (bin==11u || (bin>=5u && bin<10u));
        g_rtr_mask_drop=g_rtr_mirror && ssr.mirror_uv.z<0.5 ? RT_MASK_RIGGED|RT_MASK_ATTACH : 0u;
        const uvec4 cone=records.q[base+6u];
        rt_cone_width0=uintBitsToFloat(cone.x);rt_cone_spread=uintBitsToFloat(cone.y);rt_cone_aniso=uintBitsToFloat(cone.z);
        // (RT PROBE: q6.z holds the face ray's length past the near clip -- the capture samples at anisotropy 1)
        if (probe) { g_probe_far=max(rt_cone_aniso,1.0); rt_cone_aniso=1.0; }
    }
    g_frag_xy=vec2(pixel)+0.5;rt_anim_time=pc.u_cam_time.w;
#ifdef CLEAN_RT_HANG_BEACON
    rtBcLane(index,pixel);
#endif
    return true;
}
vec3 hitReceiver(uint base)
{
    return uintBitsToFloat(hitRead(base+(hitConsumerGi() ? 5u : 7u)).yzw);
}
// RT stores the receiver in q7.yzw, leaving q7.x for per-ray quality data.
void hitGiStore(uint base,ivec2 texel,vec3 ray,vec3 radiance,float distance,vec3 point,vec3 normal,bool hit)
{
    radiance=giTransmit(hitReceiver(base),ray,distance>0.0 ? distance : rtrRayMax(),radiance);
    giOutcomeCount(g_gi_outcome);
    hitWrite(base+1u,uvec4(floatBitsToUint(radiance),floatBitsToUint(distance)));
    hitWrite(base+2u,uvec4(floatBitsToUint(point),floatBitsToUint(normal.x)));
    hitWrite(base+3u,uvec4(floatBitsToUint(normal.yz),g_gi_lamp_why,g_gi_outcome));
#if CLEAN_SHARED_HIT == 3
    if (hit && !g_gi_layer_entry) giChgTagFresh(texel,ivec2(g_draw_push.rtr2.xy+0.5),point,normal,radiance);
    giShadeStats();
#endif
}
void hitRtStore(uint base,ivec2 pixel,vec3 radiance,bool hit,float distance)
{
    const uvec4 q0=hitRead(base),q5=hitRead(base+5u),q6=hitRead(base+6u);
    const vec3 ray=uintBitsToFloat(q0.xyz),origin=uintBitsToFloat(q5.yzw),P=hitReceiver(base);
    vec3 color=rtrReflTail(radiance,hit,distance,origin,ray,rtrRayMax(),P,(rtrOpts()&1u)!=0u,uintBitsToFloat(q6.w));
    if (hitConsumerProbe())
    {
        // (RT PROBE) the face texel into the record (the probe scatter writes the face): q1 = a hit's final colour (w
        // -1), or a miss's blend layers (rgb their light, w their transmittance: the scatter composites them over the
        // pre-drawn sky, ProbeSkyFrag)
        vec4 v=vec4(color,-1.0);
        if (!hit)
        {
            vec3 lsum=vec3(0.0),T3=vec3(1.0);float T=1.0;uint layers=0u;
#if VQ_SHARED_RESOLVE
            if ((rtrOpts()&1u)!=0u) vqLayersRead(lsum,T,T3,layers);
#endif
            v=vec4(lsum,clamp(T,0.0,1.0));
        }
        if (any(isnan(v)) || any(isinf(v))) v=vec4(0.0,0.0,0.0,1.0);
        hitWrite(base+1u,floatBitsToUint(vec4(clamp(v.rgb,vec3(0.0),vec3(65000.0)),v.w)));
        rtrStatsGuard();
        return;
    }
    if (hitConsumerFront())
    {
        // (RT FRONT round 2) the layer's reflection, raw: rgb, a its hit distance (0 a miss) -- the resolve's input
        if (any(isnan(color)) || any(isinf(color))) color=vec3(0.0);
        imageStore(uRtFwd,DS_TEXEL(rfwRow(pixel>>1,RFW_ROW_REFL)),vec4(clamp(color,vec3(0.0),vec3(60000.0)),distance));
        rtrStatsHit();rtrStatsRegir();rtrStatsGuard();
        return;
    }
    imageStore(uRtTrace,ivec3(pixel,DEFER_LAYER+(g_rtr_mirror ? kViewCount : 0)),
        g_rtr_mirror ? vec4(color,max(distance,0.0)+1.0) : vec4(distance>0.0 ? color : vec3(0.0),distance));
    rtrStatsHit();rtrStatsRegir();rtrStatsGuard();
}
#if CLEAN_SHARED_HIT == 4
// ---- (#1678 rt-plan-4, step 6) RT FRONT round 1, REQ: THE LAYER (pass 14's per-texel body before its reflection ray,
//      every ray of it a request or a record -- see RT FRONT in clean_deferred_light.comp) ----
#include "clean_sea_state.glsl"
// THE WAVES (#1020): the ray o + t dir from the flat water hit (tFlat) onto the displaced surface: a fixed-point march
// over the height under the point (the horizontal shift inverted one step a pass), bounded to the waves' height band.
// x0: the undisplaced sea point found. (#1493) The surface is the DRAWN one: the waves VS (clean_water_waves.vert
// seaPoint) fades each wave's geometry by the camera's horizontal distance to the undisplaced point; the march takes
// the same fade (camDist), so the far field's point -- the reflection's origin and the depth rtFwdIn matches -- is
// where the raster put the water, not a full-amplitude trough under a flat drawn sea.
vec3 rfwSeaRayHit(vec3 o, vec3 dir, float tFlat, out vec2 x0)
{
    const float dz = abs(dir.z) > 1e-3 ? dir.z : (dir.z < 0.0 ? -1e-3 : 1e-3);
    const float band = (2.0 * seaHs() + ssr.sea[2].y + 1.0) / abs(dz);
    float t = tFlat;
    vec2 xy = o.xy + dir.xy * t;
    x0 = xy;
    [[unroll]] for (int i = 0; i < 4; ++i)
    {
        const SeaSurf ss = seaSurface(x0, length(x0 - ssr.cam_origin.xy), 0.0);
        const float zt = waterHeight() + ss.dh + ss.disp.z;
        t = clamp((zt - o.z) / dz, tFlat - band, tFlat + band);
        xy = o.xy + dir.xy * t;
        x0 = xy - ss.disp.xy;
    }
    return o + dir * t;
}
// ---- (#1713 A7) THE GI LAYER RECEIVERS' SOURCE (clean_deferred_light.comp GI LAYER RECEIVERS): the layer point of an
//      active texel, for this frame's GI trace (its TRACE in layer mode reads it from the GI kept prefix) ----
// THE BUDGET (the fused GI LAYER kernel's, unchanged): one half-resolution texel in 8 a frame -- each 2 x 2 group on its
// OWN phase of 8 (a hash of the group and the 8-frame cycle), active on the even phases, its texels in turn: every texel
// once in 8 frames. NOT a screen-wide pattern (a checkerboard swapping every 4 frames, the texel of each group in step,
// until 2026-11-19): then every cell took its samples from the same sub-positions the same frames -- a bias that follows
// the light's gradient across the cell, the same sign in every cell of a region at once and for 4 frames running. The
// cache's change test sums its cells' departures as independent (clean_gi_common.glsl THE CHANGE BINS): it read the
// correlated bias as a light change, held the region CHANGED (one-frame means, re-armed every swap) -- a cloud's
// underside flickering in cell-sized light and dark specks until the cache was reset. Hashed per group, each frame's
// subset of a cell is a random one. frame: the GI frame (the GI push's rtr2.z = the header's cfg.y, 20 bits).
bool giLayerActive(ivec2 hp, uint frame)
{
    const uvec2 g = uvec2(hp >> 1);
    const uint ph = (frame + giPcg(g.x ^ giPcg(g.y ^ giPcg(frame >> 3u)))) & 7u;
    return (ph & 1u) == 0u && uint(hp.x & 1) == ((ph >> 1u) & 1u) && uint(hp.y & 1) == (ph >> 2u);
}
// The layer at texel hp (P, its viewer-side shading / facet normals) onto the source, when this frame's GI fills the
// cache with layer receivers (the header: gi.lay = the source's base, its capacity, bit 0 of z on; written by the host
// for a GI frame whose split runs, desktop only) and hp is active. Past the capacity: dropped (the finish counts
// them: stat8.z). The water (its own reflection model, no cache read) and fullbright layers (unlit) are no receivers.
void giLayerSrcAppend(ivec2 hp, vec3 P, vec3 N, vec3 Ng)
{
    if (!rfgOn() || (gi.lay.z & 1u) == 0u || (gi.cfg.x & GI_F_CACHE_FILL) == 0u || gi.lay.y == 0u) return;   // (uniform)
    if (kViewCount > 1 || !giLayerActive(hp, gi.cfg.y & 0xFFFFFu)) return;
    if (any(isnan(P)) || any(isinf(P))) return;
    const uint hdr = gi.lay.x, cap = gi.lay.y;
    const uint at = atomicAdd(gi_hit[hdr].x, 1u);
    if (at >= cap) return;
    gi_hit[hdr + 1u + 2u * at] = uvec4(floatBitsToUint(P), uint(hp.x) | (uint(hp.y) << 16u));
    gi_hit[hdr + 2u + 2u * at] = uvec4(giPackN(N), giPackN(Ng), 0u, 0u);
    if ((at & 63u) == 0u)
    {
        const uint groups = at / 64u + 1u;
        atomicMax(gi_hit[hdr].y, min(groups, GI_ROW));
        atomicMax(gi_hit[hdr].z, (groups + GI_ROW - 1u) / GI_ROW);
    }
}
// Entry e at record base, its half-resolution texel hp (MAT wrote the layer's RT LIT RECORD, q5.x its distance, q5.y its
// alpha; RT TRACE q0.xyz the camera ray, q6.y the pixel angle, q6.w the texel's entry, q7.yzw the camera):
//   * THE LAYER'S GI (the window flicker, 2026-11-09): the FS's cache read at the layer point, its normal on the
//     viewer's side, the camera's level -> raw row 5 (rgb E x wf, a wf; the resolve's temporal keeps the blobs out);
//   * THE LAYER'S LIGHT (RenderVKBlendFrontLight): rfvLight's terms as requests -- a white diffuse legacy surface at the
//     layer point with its viewer-side normals (the ratio's surface), queued by vqHitRequests (the sun / moon ray, the
//     occlusion ray, the local lights' unshadowed walk + the budget's rays); LIGHT finishes it (rfwLayerFinish);
//   * THE REFLECTION: the smooth layer's (or the water's) ray -> the record (q0 R + RFW_*, q5.yzw the origin, q6 its
//     cone + the pixel angle, q7.yzw the layer point), listed in list 12 for the shared reflection round's front TRACE;
//   * raw row 15 the viewer-side facet normal (the resolve's reprojection plane, the water's miss sample), row 0 none.
// Returns true with the white surface's record in a..d when the layer's light is wanted (the caller queues it: ONE
// vqHitRequests call site in REQ).
bool rfwLayerGen(uint base, uint e, ivec2 hp, out uvec4 a, out uvec4 b, out uvec4 c, out uvec4 d)
{
    a = b = c = d = uvec4(0u);
    const uvec4 q0 = hitRead(base), q5 = hitRead(base + 5u), q6 = hitRead(base + 6u), q7 = hitRead(base + 7u);
    const vec3 dir = uintBitsToFloat(q0.xyz), cam = uintBitsToFloat(q7.yzw);
    const float hdist = uintBitsToFloat(q5.x), alpha = uintBitsToFloat(q5.y), pa = uintBitsToFloat(q6.y);
    const RtLitSurface ls = rtLitUnpack(hitRead(base + 1u), hitRead(base + 2u), hitRead(base + 3u), hitRead(base + 4u));
    const vec3 V = -dir;
    const bool flipNg = dot(ls.Ng, V) < 0.0;
    vec3 ngf = flipNg ? -ls.Ng : ls.Ng;
    vec3 hitP = ls.P;   // (a water hit: moved onto the waves below)
    // Flip shading normal with geometric normal only; flipping ls.N independently on grazing curved
    // silhouettes inverts it into the back hemisphere for GI cache lookups and local-light shadow ratios.
    const vec3 nf = flipNg ? -ls.N : ls.N;
    uint flags = RFW_LAYER;
    vec4 giv = vec4(0.0), lv = vec4(0.0);
    // (#1713 A7) the GI layer receiver at this texel (the fused GI LAYER kernel's camera ray found this same layer)
    if (ls.model != RT_SURF_WATER && ls.model != RT_SURF_FULLBRIGHT) giLayerSrcAppend(hp, ls.P, nf, ngf);
    const bool lz = ls.model != RT_SURF_WATER && (rfgOn() || rfvOn());
    if (lz)
    {
        flags |= RFW_LZ;
        if (rfgOn())
        {
            float wf;
            bool inSph;
            vec3 E = giCacheForward(ls.P, nf, linfo.cam_pos.xyz, wf, inSph);
            if (wf < 0.15)
            {
                bool spF;
                E = giCacheForwardFallback(ls.P, nf, linfo.cam_pos.xyz, E, wf, wf, spF);
                inSph = inSph || spF;
            }
            giv = all(lessThan(abs(E), vec3(60000.0))) ? vec4(max(E, vec3(0.0)) * wf, clamp(wf, 0.0, 1.0)) : vec4(0.0);
        }
    }
    // THE LAYER'S LIGHT (a fullbright layer is unlit): its rays as requests, a white diffuse legacy surface
    const bool light = lz && rfvOn() && ls.model != RT_SURF_FULLBRIGHT;
    if (light)
    {
        RtLitSurface w = ls;
        // Split front layers are depth-reconstructed and can sit 1 mm above rigged opaque bodies whose BLAS
        // lags by up to RT_RIG_STALE_MAX (0.002 m); lift shadow-ray receiver P along ngf to avoid self-shadowing.
        if ((q0.w & RFW_SPLIT) != 0u) w.P += ngf * (rtReceiverErr(hdist) + 0.002);
        w.model = RT_SURF_LEGACY;
        w.N = nf; w.Ng = ngf; w.Nv = dot(ls.Nv, V) < 0.0 ? -ls.Nv : ls.Nv;
        w.base = vec4(1.0);
        w.spec_lin = vec3(0.0); w.gloss = 0.0; w.env = 0.0;
        w.rough = 1.0; w.metal = 0.0; w.ao = 1.0; w.emissive = vec3(0.0); w.fb = vec3(0.0); w.fb_env = 0.0;
        rtLitPack(w, a, b, c, d);   // (rt_surf_foot: the layer's footprint -- rfvLight's hdist x pa)
        hitWrite(base + 1u, a); hitWrite(base + 2u, b); hitWrite(base + 3u, c); hitWrite(base + 4u, d);
        lv = vec4(1.0, 1.0, 1.0, clamp(alpha, 1e-3, 1.0));
    }
    // THE REFLECTION (gi-glass) the user's threshold while the cache specular caps the push's (rtt_opts4 bits 24-31: the
    // forward layer has no cache reader -- its receivers keep their rays)
    const float thr = (rtt_opts4 >> 24u) != 0u ? float(rtt_opts4 >> 24u) * (1.0 / 255.0) : rtrRoughThr();
    float rough = 1.0;
    bool ok = false;
    vec3 R = reflect(dir, nf);
    if (ls.model == RT_SURF_WATER)
    {
        ok = cam.z >= waterHeight();   // (from below, the water FS shows no reflection)
        rough = 0.0;
        if (seaOn())
        {
            vec2 x0;
            hitP = rfwSeaRayHit(cam, dir, hdist, x0);
            const SeaSurf ss = seaSurface(x0, -1.0, hdist * pa);
            rt_water_slope = ss.slope;
            rt_water_detail = seaDetail();
            ngf = dot(ss.n, V) < 0.0 ? -ss.n : ss.n;
            ok = !camUnderwater();   // (the CPU's test on the displaced surface, as the water FS)
        }
        R = rtWaterReflectDir(hitP, cam, pc.u_cam_time.w);
        flags |= RFW_WATER;
        if ((rtrOpts() & 32768u) != 0u) flags |= RFW_MISSENV;   // (#1570 RenderVKRTReflectionsWaterMissEnv)
    }
    else if (ls.model == RT_SURF_PBR)
    {
        rough = ls.rough;
        ok = rough < thr;
    }
    else if (ls.model == RT_SURF_LEGACY)
    {
        rough = ls.env > 0.0 ? 0.0 : 1.0 - ls.gloss;
        ok = ls.env > 0.0 || (ls.gloss > 0.0 && rough < thr);
    }
    // (rt-front-split) the split's layer reflects only where stage B found it reflective (bsFrontReflects: the matte
    // foliage the split's front surface holds casts no ray)
    if ((q0.w & RFW_SPLIT) != 0u && (q0.w & RFW_SREFL) == 0u) ok = false;
    if (ok)
    {
        const float rn = dot(R, ngf);
        if (rn < 0.02) R = normalize(R + ngf * (0.02 - rn));
        const vec3 o = offsetRayOrigin(hitP, ngf);
        flags |= RFW_RAY;
        // (the virtual image is one point only on a flat layer: the shading normal on the facet's. 2026-11-24: no
        //  roughness gate -- the layer's ray is its MIRROR ray at every roughness (no lobe sample), whose reflection
        //  moves with its virtual image; the old rough < 0.25 switched a rough layer's history to the surface's
        //  motion at one line, a smear under camera motion from 0.25 up. A history that does not match still falls
        //  back to the surface's: rftReproject.)
        if (dot(nf, ngf) > 0.995 && ls.model != RT_SURF_WATER) flags |= RFW_SMOOTH;
        hitWrite(base + 5u, uvec4(q5.x, floatBitsToUint(o)));
        hitWrite(base + 6u, uvec4(floatBitsToUint(hdist * pa), floatBitsToUint(pa + 0.25 * rough), q6.z, q6.w));   // (w: the entry)
        // list 12 (RTR_LIST_FRONT): the shared round's front TRACE entries (e: the front-range record), at most the range
        HitWaveRecords rec = hitRecords();
        const uint cap = rfwRecCap(), at = atomicAdd(rec.q[RTR_LIST_FRONT].x, 1u);
        if (at < cap) rec.q[RTR_REC_LISTS + RTR_LIST_FRONT * hitWords() + at / 4u][at & 3u] = e;
        if (at < cap && (at & 63u) == 0u)
        {
            const uint groups = at / 64u + 1u;
            atomicMax(rec.q[RTR_LIST_FRONT].y, min(groups, 65535u));
            atomicMax(rec.q[RTR_LIST_FRONT].z, (groups + 65534u) / 65535u);
        }
    }
    hitWrite(base, uvec4(floatBitsToUint(ok ? R : dir), flags));
    hitWrite(base + 7u, uvec4(q7.x, floatBitsToUint(hitP)));
    imageStore(uRtFwd, DS_TEXEL(rfwRow(hp, RFW_ROW_REFL)), vec4(0.0));
    imageStore(uRtFwd, DS_TEXEL(rfwRow(hp, RFW_ROW_GI)), giv);
    imageStore(uRtFwd, DS_TEXEL(rfwRow(hp, RFW_ROW_LIGHT)), lv);
    imageStore(uRtFwd, DS_TEXEL(rfwRow(hp, RFW_ROW_NG)), vec4(gbOctEncode(ngf), 2047.0, 1.0));
    return light;
}
#endif
#if CLEAN_SHARED_HIT == 3
// ---- (#1678 rt-plan-4, step 6) RT FRONT round 1, LIGHT: THE LAYER'S LIGHT finished from the walk's results (rfvLight's
//      terms; no ray, no second light walk) -> raw row 10:
//   r  the sun / moon visibility (the RT reflection hits' rule, x the cloud shadow; 1 where the layer faces away);
//   g  the local lights' SHADOWED / UNSHADOWED ratio over REQ's one walk: its unshadowed sum less the budget rays'
//      blocked shares (vqHitLocal) over the sum (the ratio of Heitz et al. 2018);
//   b  the occlusion ray's visibility (GI frames only, else 1);
//   a  the layer's alpha (REQ's raw row 10; a 0: no light wanted -- nothing written). ----
void rfwLayerFinish(uint base, ivec2 hp)
{
    const ivec2 row = rfwRow(hp, RFW_ROW_LIGHT);
    const vec4 raw = imageLoad(uRtFwd, DS_TEXEL(row));
    if (!(raw.a > 0.0)) return;
    const RtLitSurface w = rtLitUnpack(hitRead(base + 1u), hitRead(base + 2u), hitRead(base + 3u), hitRead(base + 4u));
    float sv = (ssr.shadow_params.w >= 0.5) ? 0.0 : 1.0;
    if (dot(w.N, atmosLightDir()) > 0.0)
    {
        vec3 tint;
        sv = clamp(vqHitSunVis(w.P, tint), 0.0, 1.0);
    }
    const vec3 unsh = vqHitLocalSum();
    const vec3 sh = vqHitLocal();
    const float lu = rtsLum(unsh);
    // Default unlit/back-facing texels (lu <= 1e-6) to 0 instead of 1 so curved shadow terminators
    // do not inject unshadowed 1.0 ratios into the 3x3 resolve filter or across bump-mapped edges.
    // lu = lum(vqHitLocalSum()) is exact and deterministic under NEE, whereas unsh.rgb only carries
    // the sampled picks' colors; pack shadowed RGB chromaticity (sh / sum(sh)) instead of sh / unsh
    // so missing-channel picks never inflate blocked colored lights.
    const float ratio = lu > 1e-6 ? clamp(rtsLum(sh) / lu, 0.0, 1.0) : 0.0;
    const float shSum = sh.r + sh.g + sh.b;
    const vec3 shChr = shSum > 1e-6 ? clamp(sh / shSum, vec3(0.0), vec3(1.0)) : vec3(0.0);
    float ov = 1.0;
    if (rtrOccOn())
    {
        float bt;
        vqHitOcc(ov, bt);
        // Keep raw blocker occlusion without a far-field open-sky ramp: indoor walls past 0.5*L
        // are solid blockers and must not leak outdoor sky color into blend ambient/specular.
        ov = clamp(ov, 0.0, 1.0);
    }
    const vec4 lv = vec4(sv, ratio, ov, raw.a);
    imageStore(uRtFwd, DS_TEXEL(row), any(isnan(lv)) || any(isinf(lv)) ? vec4(1.0, 1.0, 1.0, 1e-3) : lv);
    // Pack shadowed local RGB chromaticity into RFW_ROW_NG.zw alongside oct-encoded ngf in .xy
    // (0..2047 is exact in float16: 5-bit R + 6-bit G in .z, full half-float B in .w; 0 = blocked).
    const ivec2 ngRow = rfwRow(hp, RFW_ROW_NG);
    const vec2 ngOct = imageLoad(uRtFwd, DS_TEXEL(ngRow)).xy;
    const vec3 rc = (any(isnan(shChr)) || any(isinf(shChr))) ? vec3(0.0) : clamp(shChr, vec3(0.0), vec3(1.0));
    const float pkRG = float(uint(rc.r * 31.0 + 0.5) * 64u + uint(rc.g * 63.0 + 0.5));
    imageStore(uRtFwd, DS_TEXEL(ngRow), vec4(ngOct, pkRG, rc.b));
}
#endif
#if CLEAN_SHARED_HIT == 5
// ---- (round 8) LAYERS: the blend layers along the consumer's ray, for every listed entry (the hit bins and the
//      misses: GI bin 7 = the miss list, RT bins 10 / 11) -- the one tracing stage of this program. The cone the
//      fused shading had by then: narrowed where REQ flagged a traced sun ray (a hit's footprint, record r0.w).
//      -> the entry's two layer slots (their light + count, the colour + grey transmittance); MISS / LIGHT composite.
//      After REQ (its flag), beside the WALK (disjoint slots: no barrier between). ----
void LAYERS_MAIN()
{
    uint base,index;ivec2 texel,pixel;
    if (!hitLane(base,index,texel,pixel)) return;
    VqRegion r=vqRegion();
    // (the host sizes the region for every entry, with the layer words for a consumer that runs LAYERS: never)
    if (index>=vqEntryCap(r) || (vqLayout(r)&VQ_L_LAYERS)==0u) return;
    VqWords m=vqWords();
    const uint eb=vqEntryWord(r,index),la=eb+vqEoLayers(vqBudgetK(r),vqLayout(r));
    // (REQ's prediction of a traced sun ray: the hit's later rays take its footprint cone -- read for the hit bins only,
    //  whose entries REQ wrote)
    const bool narrowed=(m.w[eb+VQ_E_FLAGS]&VQ_EF_NARROW)!=0u;
    const uvec4 q0=hitRead(base),q5=hitRead(base+5u);
    const vec3 ray=uintBitsToFloat(q0.xyz);
    rtrQueryBudgetBegin();   // (#1049)
    vec3 lsum=vec3(0.0),T3=vec3(1.0);
    float T=1.0;
    uint layers=0u;
    if (hitConsumerGi())
    {
        const bool hitBin=(g_draw_push.rtr3.y&7u)<5u;
        if (hitBin && narrowed) { rt_cone_width0=uintBitsToFloat(hitRead(base+1u).w); rt_cone_spread=0.0; }
        const float distance=hitBin ? uintBitsToFloat(q5.x) : 0.0;   // (hitGiStore's: MAT's distance, a miss 0)
        giTransmitGather(hitReceiver(base),ray,distance>0.0 ? distance : rtrRayMax(),lsum,T,T3,layers);
    }
    else if ((rtrOpts()&1u)!=0u)
    {
        // hitRtStore's ray: a miss bin's (a back-face stop: the walk's distance) or a hit's (MAT's distance)
        const bool missBin=(g_draw_push.rtr3.y&15u)>=10u;
        const bool back=(q0.w&2u)!=0u,hit=missBin ? (q0.w&1u)!=0u : true;
        const float t=missBin ? (back ? uintBitsToFloat(hitRead(base+1u).x) : 0.0) : uintBitsToFloat(q5.x);
        if (!missBin && narrowed) { rt_cone_width0=uintBitsToFloat(hitRead(base+1u).w); rt_cone_spread=0.0; }
        const vec3 P=hitReceiver(base);
        vec3 sunlit,amblit,additive,atten;
        atmosLightTerms(P-pc.u_cam_time.xyz,vec3(0.0,0.0,1.0),sunlit,amblit,additive,atten);
        // (the size-class boundary: the reflection walk's q6.w -- a probe face's record holds its entry there and walks
        //  one segment: none)
        const float smallD=hitConsumerProbe() ? rtrRayMax() : uintBitsToFloat(hitRead(base+6u).w);
        rtrBlendLayersT(uintBitsToFloat(q5.yzw),ray,hit ? t : rtrRayMax(),sunlit,amblit,smallD,layers,lsum,T);
        T3=vec3(T);
    }
    vqStore3(m,la,lsum);m.w[la+3u]=layers;
    vqStore3(m,la+4u,T3);m.w[la+7u]=floatBitsToUint(T);
    if (!hitConsumerGi()) rtrStatsHit();   // (blend candidates shaded)
    rtrStatsGuard();   // (#1049)
}
#endif
void DEFER_MAIN()
{
#if CLEAN_SHARED_HIT == 5
    LAYERS_MAIN();
    return;
#else
    uint base,index;ivec2 texel,pixel;
    if (!hitLane(base,index,texel,pixel)) return;
#if CLEAN_SHARED_HIT == 4
    // ---- (round 8) REQ: one lane per hit-binned entry -- the producer over MAT's RT LIT RECORD (q1..q4): the hit's
    //      sun ray, its occlusion ray (RT), its local lights' unshadowed walk and the budget's light rays queued
    //      (vqHitRequests), with the state MAT had (the ray cone, the pixel, the draw time) ----
    if (index>=vqEntryCap(vqRegion())) return;   // (the host sizes the region for every entry: never)
    uvec4 r0=hitRead(base+1u),r1=hitRead(base+2u),r2=hitRead(base+3u),r3=hitRead(base+4u);
    vec3 eye=hitReceiver(base),Rin=uintBitsToFloat(hitRead(base).xyz);
    if (hitFrontLayer())
    {
        // (RT FRONT round 1) the layer; its light's requests from the camera, along the camera ray
        eye=uintBitsToFloat(hitRead(base+7u).yzw);
        if (!rfwLayerGen(base,index,texel,r0,r1,r2,r3)) return;
    }
    vqHitRequests(r0,r1,r2,r3,eye,Rin,index);
    if (!hitConsumerGi()) { rtrStatsHit(); rtrStatsRegir(); }   // (the local-light walk's counters)
    return;
#else
#if VQ_SHARED_RESOLVE
    g_vq_dest=index;   // (this entry's result slots)
#endif
    const uvec4 q0=hitRead(base),q5=hitRead(base+5u);
    const vec3 ray=uintBitsToFloat(q0.xyz),receiver=hitReceiver(base);
    g_gi_lamp_why=0u;g_gi_outcome=(q0.w>>GI_REC_OC_SHIFT)&0xFFu;
#if CLEAN_SHARED_HIT == 1
    if (hitConsumerGi())
    {
        vec3 point,normal;
        g_gi_outcome=GIO_SKY;
        vec3 radiance=giShadeMiss(ray,receiver,point,normal);
        if (any(isnan(radiance)) || any(isinf(radiance))) radiance=vec3(0.0);
        const float ceiling=gi.prm2.w,energy=giLum(radiance);
        if (ceiling>0.0 && energy>ceiling) radiance*=ceiling/energy;
        hitGiStore(base,texel,ray,radiance,0.0,point,normal,false);
    }
    else
    {
        rtrQueryBudgetBegin();
        const bool back=(q0.w&2u)!=0u,hit=(q0.w&1u)!=0u;
        g_rtr_back=back;g_rtr_occ=back ? 0.0 : -1.0;
        float distance=back ? uintBitsToFloat(hitRead(base+1u).x) : 0.0;
        const vec3 radiance=(back || hitConsumerFront() || hitConsumerProbe()) ? vec3(0.0) : (g_rtr_mirror ? skyColorAtOrigin(ray,receiver) : rtrMarkEnv(imageLoad(uReflRtMark,DS_TEXEL(pixel))));
        hitRtStore(base,pixel,radiance,hit,distance);
    }
#elif CLEAN_SHARED_HIT == 2 || CLEAN_SHARED_HIT == 6
    const uvec4 q1=hitRead(base+1u),q2=hitRead(base+2u),q3=hitRead(base+3u),q4=hitRead(base+4u);
    RtHit h;
    h.hit=true;h.dist=uintBitsToFloat(q1.x);h.instance=q1.y;h.prim=q1.z;
    h.bary=vec2(uintBitsToFloat(q1.w),uintBitsToFloat(q2.x));h.front=(q0.w&(hitConsumerGi() ? 8u : 4u))!=0u;
    h.o2w=mat4x3(uintBitsToFloat(q2.yzw),uintBitsToFloat(q3.xyz),vec3(uintBitsToFloat(q3.w),uintBitsToFloat(q4.xy)),vec3(uintBitsToFloat(q4.zw),uintBitsToFloat(q5.x)));
    RtSurface surface=rtSurfaceEval(h,ray); // ONE material evaluation; arrival-side mode is data
    float distance=h.dist;
    // (#970) THE WEATHER, one coat call site for every consumer: the RT reflection hits take the lying snow in front of
    // the hit, else the coat (rtWeatherAtHit's rule); GI hits and probe faces the coat only (the lying-snow march is the
    // main view's reflections' only); RT FRONT's layer none (pass 14 had none)
    bool coat=!hitFrontLayer();
    if (coat && !hitConsumerGi() && !hitConsumerProbe()) coat=!rtSnowField(surface,ray,distance);
    if (coat) rtWeatherHit(surface);
    if (hitConsumerGi())
    {
        if (surface.model==RT_SURF_FULLBRIGHT || any(greaterThan(surface.emissive,vec3(0.0)))) g_gi_outcome|=GIO_FB;
        if ((surface.flags&4194304u)!=0u || (rsFrameOn() && (rg.rs_em_cfg.z&EM_F_GI_SPLIT)!=0u && emLitOn() && emHashFind(h.instance)!=REGIR_EM_NONE))
        {
            if ((g_gi_outcome&GIO_FB)!=0u) g_gi_outcome|=GIO_EMDROP;
            surface.emissive=vec3(0.0);if (surface.model==RT_SURF_FULLBRIGHT) surface.fb=vec3(0.0);
        }
        uvec4 flags=q0;flags.w=(flags.w&~(0xFFu<<GI_REC_OC_SHIFT))|(g_gi_outcome<<GI_REC_OC_SHIFT);hitWrite(base,flags);
    }
    uvec4 a,b,c,d;rtLitPack(rtLitSurface(surface),a,b,c,d);
    hitWrite(base+1u,a);hitWrite(base+2u,b);hitWrite(base+3u,c);hitWrite(base+4u,d);
    uvec4 end=q5;end.x=floatBitsToUint(distance);
    if (hitFrontLayer()) end.y=floatBitsToUint(surface.base.a);   // (RT FRONT: the layer's alpha for REQ; its q5.yzw is unused)
    hitWrite(base+5u,end);
#if CLEAN_SHARED_HIT == 6
    // ---- (occ-wave B4) REQ on the record just packed (a, b, c, d in registers): the hit's requests, as stage 4 queues
    //      them from the same words (the front layer never runs here: its consumer keeps MAT -> REQ) ----
    if (index>=vqEntryCap(vqRegion())) return;   // (the host sizes the region for every entry: never)
    vqHitRequests(a,b,c,d,receiver,ray,index);
    if (!hitConsumerGi()) { rtrStatsHit(); rtrStatsRegir(); }   // (the local-light walk's counters)
#endif

#else
    if (hitFrontLayer()) { rfwLayerFinish(base,texel); return; }
    rtrQueryBudgetBegin();
    const RtLitSurface surface=rtLitUnpack(hitRead(base+1u),hitRead(base+2u),hitRead(base+3u),hitRead(base+4u));
    g_rtr_hit_ng=dot(surface.Ng,ray)>0.0 ? -surface.Ng : surface.Ng;g_rtr_occ=-1.0;g_rtr_back=false;
    vec3 radiance=rtShadeHit(surface,receiver,0u,pc.u_cam_time.w).rgb; // ONE lighting evaluation
    if (any(isnan(radiance)) || any(isinf(radiance))) radiance=vec3(0.0);
    radiance=clamp(radiance,vec3(0.0),vec3(LG_MAX_VALUE));
    const float distance=uintBitsToFloat(q5.x);
    if (hitConsumerGi())
    {
        const float ceiling=gi.prm2.w,energy=giLum(radiance);
        if (ceiling>0.0 && energy>ceiling) radiance*=ceiling/energy;
        hitGiStore(base,texel,ray,radiance,distance,surface.P,g_rtr_hit_ng,true);
    }
    else
    {
        RT_SHADE_STAT(4,1u);
        hitRtStore(base,pixel,radiance,true,distance);
    }
#endif
#endif
#endif
}
