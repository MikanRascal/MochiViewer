#version 450
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require
#define CLEAN_SKY_LUT   // (#819) skyColor() reads the sky-view LUT (draw set 0 binding 52) when valid
// (demote, not discard, for the per-pixel exclusion test: the glint's specular AA takes
// screen-space derivatives, undefined in a quad with a terminated lane -- #204)
#extension GL_EXT_demote_to_helper_invocation : require
// vkclean — WATER surface (port of LL's waterF / the GL clean cleanWaterF), world space.
//
// Drawn in render PASS 2 over the solid scene. Inputs LL's water uses:
//   * two water NORMAL MAPS (environment normal map + the day cycle's next one, blended),
//     sampled as three scrolling wave layers (one big, two little) -> wave normal;
//   * REFRACTION: the solid-scene HDR colour behind the surface (copied after pass 1),
//     sampled at a wave-distorted screen position, undistorted where the distorted
//     sample would land on something ABOVE the water (LL's refPos test), and fogged by
//     LL's water fog over the in-water path to the bottom (waterFogF / cleanWaterHaze);
//   * REFLECTION: environment radiance (reflection probes, else the WindLight sky),
//     scaled by LL's Fresnel terms, + SSR for the glossy mirror;
//   * SUN GLINT: LL's GGX punctual (metallic 1, roughness = blurMultiplier*2) with the
//     water "specular" light colour;
//   * SHORELINE FADE toward the refraction where the water is shallow.
// LL's tangent frame for the water plane is world-aligned (T = +X, B = +Y, N = +Z), so
// its tangent-space waves are used directly as world normals here.
//
// OPAQUE water (LL's non-TRANSPARENT_WATER waterF / underWaterF): no refraction -- the
// water behind the surface is the fully fogged water colour (fog over a 2048 m path),
// blend off. Taken at runtime in the main view when RenderTransparentWater is off
// (ssr.ao_params2.w), and always by the WATER_OPAQUE build: the reflection-probe
// and planar-mirror captures (#36), which have no refraction source, exclusion mask or
// SSR of their own. That build references no set 2, so it runs on mDrawLayout.
#ifndef WATER_OPAQUE
// Main view only: mWaterPipe / mWaterWavePipe are never bound for probe captures or planar mirrors
// (mWaterCapPipe / -DWATER_OPAQUE is). Fold probeCapture() / mirrorPass() to false at compile time,
// and force hardware early-Z / Hi-Z (depthWrite is false on both pipelines, gl_FragDepth untouched).
#define CLEAN_MAIN_VIEW_ONLY
layout(early_fragment_tests) in;
#endif
#define CLEAN_SPEC_SETTINGS   // graphics-setting specialization constants 8-17 (clean_frame_info.glsl)
#define CLEAN_HORIZON_WATER_CM
#include "clean_draw_common.glsl"
#include "clean_vol_apply.glsl"   // volumetric fog consumer (#718)
#include "clean_weather_veil.glsl"   // precipitation veil consumer (#954)
#ifndef WATER_OPAQUE
#include "clean_pfog_apply.glsl"     // particle fog consumer (#1003): clouds/fog above water
#endif
#include "clean_sea_state.glsl"      // the wave surface (#1020)
#include "clean_spec_aa.h"           // the glint's specular AA kernel

#ifndef WATER_OPAQUE
// TAA WATER MASK (#204, F2): G of render pass 2's third attachment (the water pipe's
// write mask is G only) = 1 where the water surface draws -- depth-tested against the
// solid scene, and not where an invisiprim excludes it (the demote below drops the
// write). It replaced a separate pass that drew the whole post-water alpha list into
// the exclusion target's G channel just to find the water.
layout(location = 2) out vec4 outWaterMask;
// LAYERED STEREO (#1075): the main view's targets have a layer per view; this view's is
// CLEAN_VIEW (0 on the desktop: kViewCount folds it). 2D_ARRAY views at every view count.
layout(set = 2, binding = 0) uniform sampler2DArray uSceneDepth;    // solid-scene depth (pass 1)
layout(set = 2, binding = 1) uniform sampler2DArray uSceneColor;    // solid-scene HDR colour (pass 1)
// Water exclusion mask (clean_water_excl.frag, #27): 1 = water, < 1 = an invisiprim
// covers it -- no water surface there (LL waterF: `if (mask < 1) discard`).
layout(set = 2, binding = 2) uniform sampler2DArray uWaterExcl;
#define WATER_LAYER float(CLEAN_VIEW)
#endif

// THE SEA AT THIS FRAGMENT (#1020; clean_sea_state.glsl): the waves' normal, slope and the
// breaking / crest / swash masks at the undisplaced point (v_uv: clean_water_waves.vert), set
// at the top of main() for every path below. Flat water (seaOn() false: the LL planes, the
// captures): the flat surface, masks 0. FOAM / SPLASH readers: g_sea.breaking, g_sea.crest,
// g_sea.swash (0..1), g_sea.depth (m), seaStorm() / seaSurf().
SeaSurf g_sea;

// THE FOAM'S WAVE MASKS (#1019 <- #1020; clean_water_fx.glsl WAVES ADAPTER): the whitecaps and the
// surf follow the waves' own crests and breakers at this fragment (g_sea, evaluated at the
// undisplaced sea point; P is the displaced surface, depth the water column under it). Flat water:
// g_sea is the flat surface, so no whitecaps or surf lines -- the contact band stays.
#define WATER_WAVES_CREST
// The folding crests (the Gerstner Jacobian) as whitecaps: open water from a fresh breeze up
// (Beaufort ~2.5 .. 5 fades them in; a calm sea's gentle folds stay clear).
float waterFxCrestMask(vec3 P, float depth)
{
    return g_sea.crest * smoothstep(2.5, 5.0, ssr.sea[0].z);
}
#define WATER_WAVES_BREAKING
// The breakers: shoaling waves capped by the bottom and the bores running in at a beach, plus
// the swash film rushing up the sand (a thinner white).
float waterFxBreakMask(vec3 P, float depth)
{
    return max(g_sea.breaking * 0.75, 0.30 * g_sea.swash);
}
#include "clean_water_fx.glsl"       // ripples, shoreline / contact foam, surf (#1019)

// DISPLAY-RESOLUTION DETAIL UNDER AN UPSCALER (#1637). Every other surface samples its textures
// with taaLodBias (clean_frame_info.glsl): the render scale's log2(render / display), so a temporal
// upscaler gets the DISPLAY resolution's mip and rebuilds its detail from the jittered frames. The
// water sampled its normal maps, and took its wave-slope filter and the foam pattern's footprint,
// per RENDER pixel: at Ultra Performance (1/3) the waves were 1.6 mips blurrier than everything
// around them -- the "very blurry water" -- and the foam lace collapsed to a flat white 3x nearer.
// waterPixelScale() is the render pixel in display pixels (1 at native, with no jitter, and in
// the captures); the normal maps take log2 of it (the display mip, without the material sharpening
// part of the bias: the scrolling layers follow only the camera's motion vectors).
float waterPixelScale()
{
#ifdef WATER_OPAQUE
    return 1.0;
#else
    return ssr.taa_params.w > 0.5 ? clamp(ssr.taa_scale.y, 0.05, 1.0) : 1.0;
#endif
}

vec3 waterNormalTex(int idx, vec2 uv, float lodBias)
{
    if (idx < 0) return vec3(0.0, 0.0, 1.0);
    return texture(uTextures[nonuniformEXT(uint(idx))], uv, lodBias).xyz * 2.0 - 1.0;
}

#ifndef WATER_OPAQUE
// World position of the solid scene at screen uv (VK depth is [0,1]).
vec3 scenePos(vec2 uv)
{
    float d = textureLod(uSceneDepth, vec3(uv, WATER_LAYER), 0.0).r;
    vec4 wp = pc.u_inv_view_proj * vec4(uv * 2.0 - 1.0, d, 1.0);
    if(abs(wp.w)<1e-7)
        return pc.u_cam_time.xyz+normalize(wp.xyz)*1e6;
    return wp.xyz / wp.w;
}

// REFRACTION REJECTION (#1637): may the wave-distorted refraction lookup use the scene point S it
// landed on, for the surface fragment P seen from eye at distance dist? Only a point BEHIND the
// surface (farther from the eye than P: a nearer one is an object in front of the water -- its
// image was pulled into the water beside it, a displaced double) and on the FAR SIDE of the water
// (below it seen from above, above it seen from under water). The old above-water test compared
// S.z with this fragment's displaced P.z alone and never tested the sample's depth along the view;
// the under-water path tested nothing. The water height at S's OWN xy is not known here (another
// wave): a crest fragment lies above the flat level, so an object's dry part between the two
// passed. Both the drawn surface (P.z) and the region's flat level (flatZ) must agree now; an
// ambiguous point is rejected -- the caller falls back to the undistorted lookup, which the depth
// test already put behind the surface.
bool waterRefractOk(vec3 S, vec3 P, vec3 eye, float dist, float flatZ, bool fromBelow)
{
    if (dot(S - eye, S - eye) < (dist - 0.05) * (dist - 0.05)) return false;   // in front of the water
    return fromBelow ? S.z > max(P.z, flatZ) - 0.05 : S.z < min(P.z, flatZ) + 0.05;
}
#endif

void main()
{
    if ((v_flags & 2048u) == 0u) discard;    // water only

    const vec3  P    = v_world_pos;
    const vec3  eye  = cmOn() ? mainReceiverEye(P,pc.u_cam_time.xyz) : pc.u_cam_time.xyz;
#ifdef WATER_OPAQUE
    // Capture views (probe cube face / reflected mirror camera): their own eye decides
    // which side of the surface they see; the frame's camUnderwater() is the main one.
    const bool opaque = true;
    const bool under  = eye.z < waterHeight();
#else
    if (texelFetch(uWaterExcl, ivec3(ivec2(gl_FragCoord.xy), int(CLEAN_VIEW)), 0).r < 1.0) demote;    // excluded (invisiprim)
    outWaterMask = vec4(0.0, 1.0, 0.0, 0.0);   // (every path below; helpers write nothing)
    const bool opaque = ssr.ao_params2.w > 0.5;   // RenderTransparentWater off
    // (#1020: the camera medium's own test on the displaced surface at the camera, as the CPU's
    // camUnderwater -- a crest over a camera just above the flat plane puts it under water)
    const bool under  = cmOn() ? eye.z < waterHeight() + (seaOn() ? seaCamLift() : 0.0) : camUnderwater();
#endif
    const float time = pc.u_cam_time.w * 0.5;          // LL phase_time = elapsed * 0.5
    const float pxScale = waterPixelScale();            // (#1637) render pixel -> display pixels
    const float texBias = log2(pxScale);
#ifndef WATER_OPAQUE
    // The main view draws the wave grid while seaOn() (v_uv = the sea point), else the LL planes.
    // (the slope filter's footprint: a DISPLAY pixel, #1637)
    const bool seaHere = seaOn();
    g_sea = seaSurface(v_uv, -1.0, seaHere ? length(fwidth(v_uv)) * pxScale : 0.0);
#else
    // The captures always draw the flat LL planes (v_uv is their mesh UV, never a sea point).
    const bool seaHere = false;
    g_sea = seaFlatSurface();
#endif
    const vec3  up   = vec3(0.0, 0.0, 1.0);

    vec3  view    = P - eye;                            // LL oEyeVec
    float dist    = length(view);
    vec3  viewVec = view / max(dist, 1e-4);

    // ---- wave coordinates (cleanWaterV) ----
    vec2 wave1d = ssr.water[0].xy, wave2d = ssr.water[0].zw;
    vec3 v = P;
    v.x += (cos(v.x * 0.08) + sin(v.y * 0.02)) * 6.0;
    vec2 bigWave = v.xy * vec2(0.04, 0.04) + wave1d * time * 0.055;
    vec4 littleWave;
    littleWave.xy = v.xy * vec2(0.45, 0.9) + wave2d * time * 0.13;
    littleWave.zw = v.xy * vec2(0.1, 0.2)  + wave1d * time * 0.1;

    // ---- wave normals: two normal maps, three layers, blended by the day cycle ----
    int   ia = int(ssr.water[5].y), ib = int(ssr.water[5].z);
    float blend = ssr.water[1].w;
    vec3 wave1 = waterNormalTex(ia, bigWave, texBias);
    vec3 wave2 = waterNormalTex(ia, littleWave.xy, texBias);
    vec3 wave3 = waterNormalTex(ia, littleWave.zw, texBias);
    if (ib != ia && blend > 0.001)
    {
        wave1 = mix(wave1, waterNormalTex(ib, bigWave, texBias),       blend);
        wave2 = mix(wave2, waterNormalTex(ib, littleWave.xy, texBias), blend);
        wave3 = mix(wave3, waterNormalTex(ib, littleWave.zw, texBias), blend);
    }
    // WAVES (#1020): LL's three layers become the DETAIL normals -- their strength follows the
    // gusty wind (seaDetail, 1 = as LL drew them) -- on the waves' own slope (slope addition:
    // every layer leans with the swell, so the Fresnel / glint / refraction terms below see it).
    if (seaHere)
    {
        const float det = seaDetail();
        wave1 = vec3(wave1.xy * det + g_sea.slope * wave1.z, wave1.z);
        wave2 = vec3(wave2.xy * det + g_sea.slope * wave2.z, wave2.z);
        wave3 = vec3(wave3.xy * det + g_sea.slope * wave3.z, wave3.z);
    }
    vec3 wavef = (wave1 + wave2 * 0.4 + wave3 * 0.6) * 0.5;
    // #1019 RIPPLES (clean_water_fx.glsl): the contact rings of wading legs, landings and
    // objects, on top of the waves (zero outside the camera's ripple window / when off).
    const vec4 rip = waterFxRipple(P.xy);
    wavef = waterFxRippleNormal(wavef, rip);
    // (the foam's pattern derivatives: here, in uniform control flow; a DISPLAY pixel's, #1637)
    const vec2 fxdx = dFdx(P.xy) * pxScale, fxdy = dFdy(P.xy) * pxScale;
    // #1637 THE CONTACT'S SLOPE: the scene surface the view ray meets behind the water, its normal
    // from the reconstructed position's screen derivatives (here, before any early return).
    // waterFxFoam keeps the wide breathing band for shores (a floor rising to the surface) and
    // only a thin waterline on steep faces -- piles, hulls, legs, walls: the band measured in
    // depth below the surface painted their whole submerged top half-metre white.
    float fxSteep = 0.0;
#ifndef WATER_OPAQUE
    const vec2 fxRes = vec2(textureSize(uSceneDepth, 0).xy);
    const vec3 refPos0 = scenePos(gl_FragCoord.xy / fxRes);
    {
        vec3 hn = cross(dFdx(refPos0), dFdy(refPos0));
        const float hl = dot(hn, hn);
        if (hl > 1e-12 && !isnan(hl) && !isinf(hl))
        {
            hn *= inversesqrt(hl);
            if (dot(hn, eye - refPos0) < 0.0) hn = -hn;   // the face the camera sees
            fxSteep = 1.0 - smoothstep(0.45, 0.8, hn.z);
        }
        else fxSteep = 1.0;   // (no slope to read: the thin line -- never the wide band)
    }
#endif

    // ---- UNDER THE SURFACE (LL underWaterF / cleanUnderWaterF): the scene above,
    // refracted through the waves (scale-below distortion), fogged over the path from
    // the eye up to the surface. ----
    if (under)
    {
        // Opaque: LL's fb = waterFogColorLinear, then the same eye-to-surface fog.
        vec3 above = atmosSrgbToLinear(ssr.water[4].rgb);
#ifndef WATER_OPAQUE
        if (!opaque)
        {
            vec2 res_u = vec2(textureSize(uSceneDepth, 0).xy);
            const vec2 uv0 = gl_FragCoord.xy / res_u;
            vec3 wn = normalize(wave1 + wave2 + wave3);
            vec2 uv = clamp(uv0 + wn.xy * ssr.water[2].w, vec2(0.0), vec2(0.999));
            // (#1637) only the scene above the water and behind the surface; else undistorted
            vec3 sampled = scenePos(uv);
            if (!waterRefractOk(sampled, P, eye, dist, waterHeight() + g_sea.dh, true))
            {
                uv = uv0;
                sampled = refPos0;
            }
            above = textureLod(uSceneColor, vec3(uv, WATER_LAYER), 0.0).rgb;
            if(cmOn())
                above=cmWaterRemove(above,sampled,mainReceiverEye(sampled,pc.u_cam_time.xyz),atmosSrgbToLinear(ssr.water[4].rgb));
        }
#endif
        outColor = vec4(max(applyWaterFog(above, view, eye.z - waterHeight()), vec3(0.0)), 1.0);
        return;
    }

    // ---- Fresnel factors (calculateFresnelFactors) ----
    float fscale = ssr.water[2].x, foffset = ssr.water[2].y;
    vec3 df3 = max(vec3(0.0), vec3(dot(viewVec, wave1),
                                   dot(viewVec, (wave2 + wave3) * 0.5),
                                   dot(viewVec, wave3)) * fscale + foffset);
    df3 *= df3;
    vec2 df2 = max(vec2(0.0), vec2(df3.x + df3.y + df3.z,
                                   dot(viewVec, wavef) * fscale + foffset));

    // ---- lighting terms at the surface ----
    vec3 sunlit, amblit, additive, atten;
    atmosLightTerms(view, normalize(wavef), sunlit, amblit, additive, atten);

    float vdu = clamp(-dot(viewVec, up) * 2.0, 0.0, 1.0);
    vec3 wave_ibl = wavef * ssr.water[1].xyz;           // normScale
    wave_ibl.z *= 2.0;
    wave_ibl = normalize(wave_ibl);
    vec3 norm = normalize(wavef);

    // ---- behind the surface ----
    // Opaque (LL non-TRANSPARENT_WATER): white fogged over a 2048 m in-water path, i.e.
    // the saturated water fog colour; no shoreline fade.
    vec3  fb   = applyWaterFog(vec3(1.0), viewVec * 2048.0, eye.z - waterHeight());
    float fade = 1.0;
    // #1019 foam input: the water column under the surface to the scene behind it
    // (undistorted; the sky / far plane behind = deep).
    float fxDepth = 1e4;
#ifndef WATER_OPAQUE
    fxDepth = max(P.z - refPos0.z, 0.0);
    // Evaluate volumetric fog, weather veil, and front particle fog at P once and share
    // between refraction removal and surface application (avoids duplicating lookups in SPIR-V).
    const vec4  vf  = (!cmOn() && volOn()) ? volFogAt(P) : vec4(0.0, 0.0, 0.0, 1.0);
    const float wxT = (ssr.weather[15].w > 0.0) ? weatherVeilT(P) : 1.0;
    vec3  pfL = vec3(0.0);
    float pfT = 1.0;
    bool  pfHas = false;
    if (pfogActive())
    {
        float pfMean;
        pfogSegmentAt(gl_FragCoord.xy / fxRes, dist, int(CLEAN_VIEW), pfL, pfT, pfMean);
        if (pfT < 0.9995 || dot(pfL, vec3(1.0)) > 1e-5)
        {
            const vec3 pfRel = viewVec * pfMean;
            const float pfKeep = atmosDistanceFadeKeep(eye + pfRel, eye, linfo.cam_fwd.xyz, linfo.zinfo.y);
            if (pfKeep > 1e-4)
            {
                if (pfKeep < 1.0)
                {
                    pfL *= pfKeep;
                    pfT = mix(1.0, pfT, pfKeep);
                }
                if (cmOn())
                {
                    const CameraTransport pt = cmAt(eye + pfRel, CLEAN_VIEW);
                    pfL = atmosClampHDR(pt.T * pfL + (1.0 - pfT) * cmSurfaceL(pt.L));
                }
                else
                {
                    if (atmosEnabled())
                    {
                        vec3 pa, pt;
                        atmosScatterHaze(pfRel, pa, pt);
                        vec3 hLin = atmosSrgbToLinear(pa * 2.0) * atmosHdrScale();
                        if (softHorizonFogOn()) hLin *= 1.0 - clamp(ssr.weather[9].w, 0.0, 0.9);
                        pfL = pfL * pt.r + (1.0 - pfT) * hLin;
                    }
                    if (volOn())
                    {
                        const vec4 pfg = volFogAt(eye + pfRel);
                        pfL = pfg.a * pfL + pfg.rgb * (1.0 - pfT);
                    }
                    pfL = atmosClampHDR(pfL);
                }
                pfHas = true;
            }
            else
            {
                pfL = vec3(0.0);
                pfT = 1.0;
            }
        }
    }
    if (!opaque)
    {
        // ---- refraction (TRANSPARENT_WATER + SHORELINE_FADE) ----
        vec2 res     = fxRes;
        vec2 distort = gl_FragCoord.xy / res;
        float dmod   = sqrt(dist);
        vec3 waver   = wavef * 3.0;
        vec2 distort2 = distort + waver.xy * ssr.water[2].w / max(dmod, 1.0) * 2.0;   // refScale
        distort2 = clamp(distort2, vec2(0.0), vec2(0.999));

        vec3 refPos = refPos0;
        fade = clamp((P.z - refPos.z) / 10.0, 0.0, 1.0);
        distort2 = mix(distort, distort2, min(1.0, fade * 10.0));
        vec3 refPos2 = scenePos(distort2);
        // (#1637) a sample above the water or in front of the surface: undistorted
        if (!waterRefractOk(refPos2, P, eye, dist, waterHeight() + g_sea.dh, false)) { distort2 = distort; refPos2 = refPos; }
        fb = textureLod(uSceneColor, vec3(distort2, WATER_LAYER), 0.0).rgb;
        // Shallow chromatic dispersion (RenderVKWaterOpticalFX): tiny wavelength shift along
        // refraction offset on near shallow water without ghosting across silhouettes.
        if (specWaterOpticalOn() && dist < 32.0 && fade < 0.75)
        {
            const vec2 disp = clamp((distort2 - distort) * 0.09, vec2(-0.0022), vec2(0.0022))
                            * (1.0 - smoothstep(18.0, 32.0, dist));
            if (dot(disp, disp) > 1e-10)
            {
                const vec2 uvR = clamp(distort2 - disp, vec2(0.0), vec2(0.999));
                const vec2 uvB = clamp(distort2 + disp, vec2(0.0), vec2(0.999));
                fb.r = textureLod(uSceneColor, vec3(uvR, WATER_LAYER), 0.0).r;
                fb.b = textureLod(uSceneColor, vec3(uvB, WATER_LAYER), 0.0).b;
            }
        }
        // Particle fog (#1003) composited in pass 2a after the opaque medium: strip it from
        // refraction before undoing air/froxel fog, then re-apply it over the final water surface.
        if (pfHas)
            fb = pfT > 1e-2 ? max(fb - pfL, vec3(0.0)) / pfT : atmosSrgbToLinear(ssr.water[4].rgb);
        // VOLUMETRIC FOG (#718): the solid scene was fogged over the air in front of the
        // water by clean_vol_apply.frag; the surface applies it again below -- take it back
        // out of the refraction first (no extra fog under the water: the same segment).
        if (cmOn())
            fb = cmRemoveSurface(fb, cmAt(refPos2, CLEAN_VIEW), atmosSrgbToLinear(ssr.water[4].rgb));
        else if (volOn())
            fb = max(fb - vf.rgb, vec3(0.0)) / max(vf.a, 1e-3);
        if (ssr.weather[15].w > 0.0)
            fb = max(fb - ssr.weather[15].rgb * (1.0 - wxT), vec3(0.0)) / max(wxT, 1e-3);   // (#954, as the fog)
        // Water fog over the in-water path (surface -> bottom); the sky/far plane behind
        // the water becomes a very long path -> fully fogged.
        fb = applyWaterFog(fb, refPos2 - eye, eye.z - waterHeight());
    }
#endif

    // ---- reflection: probes / sky, + SSR for the glossy mirror ----
    float rough = clamp(ssr.water[2].z, 0.0, 1.0);      // perceptualRoughness = blurMultiplier*2
    vec3 R = reflect(viewVec, wave_ibl);
    R.z = abs(R.z);                                     // reflections come from above
    vec3 radiance, irradiance;
    if (!sampleProbes(P, wave_ibl, R, rough * phdr.info.y, amblit, radiance, irradiance))
#ifdef WATER_OPAQUE
        radiance = probeCapture() ? skyColorAtOrigin(R,P) : skyColor(R);
#else
        radiance = skyColor(R);
#endif
#if !defined(WATER_OPAQUE) && defined(CLEAN_RT_FWD_AVAILABLE)
    // (#859) the ray-traced reflection of this water surface (compute, half resolution) where it
    // has one: in place of the probe / sky, under SSR as everywhere else
    {
        const vec4 ri = rtFwdIn(P);
        radiance = mix(radiance, ri.rgb, ri.a);
    }
#endif
#ifndef WATER_OPAQUE   // SSR = the main view's previous frame: never in a capture
    if (specSSROn())
    {
        vec4 s = ssrTap(P, wave_ibl, 1.0 - rough);
        radiance = mix(radiance, s.rgb, s.a);
    }
#endif

    // ---- sun glint (LL pbrPunctual, metallic 1) ----
    vec3 specularColor = atmosSrgbToLinear(ssr.water[3].rgb);   // metallic: spec = base
    vec3 V = -viewVec;
    vec3 glintN = normalize(wavef + up * max(dist, 32.0) / 32.0 * (1.0 - vdu));
    // SPECULAR ANTI-ALIASING (#204; Kaplanyan / Tokuyoshi kernel roughness): the wave
    // normal varies faster than a pixel toward the horizon, so a near-mirror GGX lobe
    // turned single pixels on and off with every TAA jitter phase (glint sparkle that
    // never settles). Widen the lobe by the normal's screen-space variance, capped -- THE kernel
    // (clean_spec_aa.h), shared with the world surfaces' G-buffer / forward write.
    float glintRough = rough;
    {
        const vec3 dnx = dFdx(glintN), dny = dFdy(glintN);
        glintRough = specAARough(max(rough, 8.0 / 255.0), specAAKernel(dot(dnx, dnx) + dot(dny, dny)));
    }
    float nl; vec3 diffPunc, specPunc;
    llPunctual(vec3(0.0), specularColor, glintRough, glintN, V, atmosLightDir(), nl, diffPunc, specPunc);
    // (ray-traced sun, #185: the cascades aren't rendered then -- the glint goes unshadowed
    // rather than reading a stale map; the volumetric cloud shadow, #719, still applies)
    const float sunVis = specSunTraced() ? cloudShadowMap(P) : sunShadow(P, up);
    vec3 punctual = clamp(nl * (diffPunc + specPunc), vec3(0.0), vec3(10.0)) * sunlit * atten.r * sunVis;

    radiance *= df2.y;
    vec3 color = mix(fb, radiance, min(1.0, df2.x)) + punctual;

    // Backlit wave-crest subsurface scattering (RenderVKWaterOpticalFX): forward-scatter
    // transmission through thin wave crests, tinted by the region's water fog colour.
    if (specWaterOpticalOn() && !opaque)
    {
        const vec3 Lsun = atmosLightDir();
        const float crest = clamp(g_sea.crest, 0.0, 1.0);
        const float backLobe = pow(clamp(dot(V, normalize(-Lsun + wavef * 0.45)), 0.0, 1.0), 4.0);
        const float thinRim  = pow(1.0 - clamp(dot(wavef, V), 0.0, 1.0), 2.5) * crest * 0.35;
        const float sssAmt   = (backLobe * (0.18 + 0.82 * crest) + thinRim)
                             * smoothstep(0.05, 0.45, fade) * (1.0 - min(df2.x, 0.85)) * sunVis;
        if (sssAmt > 1e-4)
        {
            const vec3 wCol = atmosSrgbToLinear(ssr.water[4].rgb);
            const vec3 sssTint = mix(wCol, vec3(0.12, 0.64, 0.58), 0.42);
            color += sssTint * sunlit * atten.r * (sssAmt * 0.85);
        }
    }

    // Shoreline: blend back to the refraction in the shallows.
    color = mix(fb, color, min(1.0, fade * 60.0));

    // #1019 FOAM (clean_water_fx.glsl): shoreline / contact band, surf lines, whitecaps and
    // ripple churn -- a rough, diffuse white lit like a surface (sun x its shadow + ambient),
    // over the water and under the haze.
    {
        const float foam = waterFxFoam(P, fxDepth, fxSteep, rip, fxdx, fxdy);
        if (foam > 0.0)
        {
            const vec3 fn = normalize(vec3(norm.xy * 0.35, 1.0));
            const vec3 foamLit = 0.82 * (amblit + sunlit * atten.r * max(dot(fn, atmosLightDir()), 0.0) * sunVis);
            color = mix(color, foamLit, foam);
        }
#ifndef WATER_OPAQUE   // (RenderVKWaterFXDebug: the main view only)
        if ((waterFxFlags() & WFX_DBG_FOAM) != 0u) color = vec3(foam, foam * 0.25, 0.0);
        if ((waterFxFlags() & WFX_DBG_RIPPLE) != 0u)
            color = vec3(0.5 + rip.z * 25.0, 0.5 + rip.x * 4.0, 0.5 + rip.y * 4.0) * (0.25 + 0.75 * rip.w);
#endif
    }

    // Distance haze + far-clip fade, as the solid scene gets. (#816: the haze of this same
    // ray, view = P - eye, came with the light terms above: no second / third scatter.)
    if(cmOn())
    {
#ifdef WATER_OPAQUE
        color=atmosApply(color,P,eye);
#else
        color=cmApplySurface(color,cmAt(P,CLEAN_VIEW));
#endif
        g_cm_sky_prefix=true; g_cm_sky_origin=eye;
    }
    else color = atmosApplyRay(color, additive, atten);
#ifdef WATER_OPAQUE
    // The far-clip fade is a main-view thing (clean_draw.frag skips it in probe cubes);
    // WATER_OPAQUE is only used for probe/mirror captures (never volFog / weatherVeil).
    if (!probeCapture() && (!cmOn() || !mirrorPass()))
        color = atmosDistanceFade(color, P, eye, linfo.cam_fwd, linfo.zinfo.y, additive, atten);
#else
    color = atmosDistanceFade(color, P, eye, linfo.cam_fwd, linfo.zinfo.y, additive, atten);
    // Volumetric fog (#718, clean_vol_apply.glsl) over the hazed surface; main view only.
    if (!cmOn() && volOn()) color = color * vf.a + vf.rgb;
    // Precipitation veil (#954, clean_weather_veil.glsl) over it; main view only.
    if (ssr.weather[15].w > 0.0) color = color * wxT + ssr.weather[15].rgb * (1.0 - wxT);
    // Particle fog (#1003) in front of the water surface (e.g. clouds seen from above against water/horizon).
    if (pfHas) color = color * pfT + pfL;
#endif
    outColor = vec4(max(color, vec3(0.0)), 1.0);
}
