#version 460
#extension GL_GOOGLE_include_directive : require
// vkclean — WEATHER PRECIPITATION DRAW, fragment stage (#783): premultiplied over the scene
// (ONE, ONE_MINUS_SRC_ALPHA), depth tested against the opaque + water depth, no depth
// write. Lit cheaply from the world draws' sun / ambient: a drop mostly shows the sky it
// refracts, a flake is a white diffuser. Coverage goes to the reactive mask (TAA / FSR do
// not smear the streaks); no glow. #954: each takes the veil of its own distance (v_veil).
// #1517 -DWEATHER_LATE (every frame that feeds frame generation): the same particles drawn AFTER
// the post chain into the display's UI layer (RGBA8 UNORM, premultiplied sRGB-encoded colour +
// coverage) against the display-size depth, so the generator's world input holds none of them.
// The colour goes through the scene's own exposure and tail (clean_tonemap_common.glsl's
// tonemapTail on the tonemap pass's push block and grade set: the same tonemapper, grade, LUT and
// curves). The layer is composited over the world in its encoded space (min(layer + world *
// (1 - a), 1)); a particle is blended in linear light in the scene, so the texel written here is
// the one that makes that composite show the linear-light "over" of the particle on the finished
// world under it (read here). Premultiplied (ONE / ONE_MINUS_SRC_ALPHA on colour and coverage).
// One output, no glow / reactive.
#define WEATHER_VS   // (read-only access to the shared buffers)
#include "clean_weather_common.glsl"

layout(location = 0) in vec2 v_uv;
layout(location = 1) flat in float v_alpha;
layout(location = 2) flat in float v_snow;
layout(location = 4) flat in float v_veil;   // #954 (clean_weather.vert)
layout(location = 6) flat in vec3 v_light;   // sun + local-light forward-scattered radiance
layout(location = 7) flat in vec4 v_fx;      // xy screen perp dir, z seed, w camera dist (m)
#if !defined(WEATHER_STREAM) && !defined(WEATHER_SPLASH)
layout(location = 5) flat in vec3 v_dbg;     // RenderVKWeatherOcclDebug: the roof test's colour (-1 off)
#endif
#ifdef WEATHER_SPLASH
layout(location = 3) flat in float v_age;
#endif
#ifdef WEATHER_STREAM
layout(location = 3) flat in float v_len;
#endif

layout(location = 0) out vec4 outColor;
#ifdef WEATHER_LATE
// Set 1 = the renderer's grade set (mDslGrade) and the push block = the tonemap pass's own (112 B:
// p0 exposure / tonemapper / mix, p1.x no_post, p1.z dynamic exposure on, p5.x the display's paper
// white in HDR output, 0 in SDR; p5.z here: 1 = the world texel reads linear, an _SRGB view).
#define TONEMAP_NIGHT_EYE
#include "clean_tonemap_common.glsl"
layout(r32f, set = 2, binding = 0) uniform readonly image2D uLateExposure;   // the renderer's 1x1 dynamic exposure
layout(set = 2, binding = 1) uniform sampler2D uLateWorld;   // the finished world (SDR: encoded; HDR: nits)

// The sRGB curve continued past white (clean_display_common.glsl's encodeExt / decodeExt): the
// space the UI layer is composited in.
vec3 wxEncodeExt(vec3 x)
{
    const vec3 a = abs(x);
    return sign(x) * mix(1.055 * pow(a, vec3(1.0 / 2.4)) - 0.055, 12.92 * a, lessThanEqual(a, vec3(0.0031308)));
}
vec3 wxDecodeExt(vec3 e)
{
    const vec3 a = abs(e);
    return sign(e) * mix(pow((a + 0.055) / 1.055, vec3(2.4)), a / 12.92, lessThanEqual(a, vec3(0.04045)));
}
#else
layout(set = 1, binding = 7) uniform sampler2DArray uWxPrevColor;   // previous frame HDR scene color (near-field refraction)
layout(location = 1) out vec4 outGlow;
layout(location = 2) out vec4 outReact;
#endif

// Near-field refracted/reflected background radiance for raindrops / streams (RenderVKWeatherRainFX >= 2).
bool wxSampleScene(vec2 uvOff, float distFade, out vec3 bg)
{
    bg = vec3(0.0);
    if (wp.box.w < 1.5 || !(wp.veil2.z > 0.0) || !(distFade > 0.01)) return false;
#ifdef WEATHER_LATE
    const vec2 dim = vec2(textureSize(uLateWorld, 0));
    const vec2 uv = clamp((gl_FragCoord.xy / max(dim, vec2(1.0))) + uvOff * (wp.veil2.z * distFade),
                          vec2(0.002), vec2(0.998));
    vec3 w = max(textureLod(uLateWorld, uv, 0.0).rgb, vec3(0.0));
    if (pc.p5.x > 0.0) w = wxDecodeExt(w / pc.p5.x);
    else if (pc.p5.z > 0.5) w = w;
    else w = wxDecodeExt(w);
    bg = clamp(w, vec3(0.0), vec3(8.0));
    return true;
#else
    const vec2 uv = clamp((gl_FragCoord.xy * wp.screen.zw) + uvOff * (wp.veil2.z * distFade),
                          vec2(0.002), vec2(0.998));
    const vec3 s = textureLod(uWxPrevColor, vec3(uv, float(CLEAN_VIEW)), 0.0).rgb;
    if (any(isnan(s)) || any(isinf(s))) return false;
    bg = clamp(max(s, vec3(0.0)), vec3(0.0), vec3(12.0));
    return true;
#endif
}

void main()
{
    float a;
    vec3 col;
#if defined(WEATHER_STREAM)
    // M4 STREAM: a thin falling sheet -- a soft profile across, the water's pulses scrolling
    // down it (per-emitter phase), fading in at the edge and at the landing.
    {
        const float seed = v_snow - 3.0;
        const float across = 1.0 - v_uv.y * v_uv.y;
        const float x = v_uv.x;
        const float s = fract(x * v_len * 2.2 - wp.eye.w * 4.5 + seed * 7.0);
        const float pulse = 0.55 + 0.45 * smoothstep(0.25, 0.75, s) * (1.0 - smoothstep(0.75, 1.0, s));
        const float ends = smoothstep(0.0, 0.04, x) * (1.0 - smoothstep(0.94, 1.0, x));
        a = v_alpha * across * pulse * ends;
        if (wp.box.w > 0.5)
        {
            const float rim = pow(abs(v_uv.y), 2.0) * 0.45;
            col = wp.amb.rgb * 0.65 + v_light * (0.75 + 0.55 * pulse + rim);
            vec3 bg;
            const float df = 1.0 - smoothstep(1.5, 11.0, v_fx.w);
            if (wxSampleScene(v_fx.xy * v_uv.y, df, bg))
                col = mix(col, bg * 1.12 + v_light * (0.55 + rim), 0.45 * df);
        }
        else
            col = wp.amb.rgb * 0.85 + wp.sun.rgb * (0.3 * wp.sun.w);
    }
#elif defined(WEATHER_SPLASH)
    // M2 SPLASH: expanding base crown ring + ballistic micro-droplets + soft impact mist puff.
    {
        const float seed = v_snow - 2.0;
        const float t = v_age;
        a = 0.0;
        const int nDrops = wp.box.w > 0.5 ? 6 : 5;
        for (int k = 0; k < nDrops; ++k)
        {
            const float h1 = fract(sin((seed * 7.0 + float(k)) * 12.9898) * 43758.5453);
            const float h2 = fract(sin((seed * 3.0 + float(k)) * 78.233) * 24634.6345);
            const vec2 p = vec2((h1 * 2.0 - 1.0) * 0.92 * t, (2.6 + 1.4 * h2) * t - 3.4 * t * t);
            const vec2 q = v_uv - vec2(p.x, max(p.y, 0.0));
            a += exp(-dot(q, q) * 95.0);
        }
        if (wp.box.w > 0.5)
        {
            // Sharp expanding crown ring + fine ballistic spray (no milky white fog blob).
            const float ringR = 0.12 + 0.78 * t;
            const float ringD = abs(abs(v_uv.x) - ringR) * 10.5 + max(v_uv.y - 0.18 * (1.0 - t), 0.0) * 16.0;
            const float crown = exp(-ringD * ringD) * (1.0 - t) * 0.72;
            const vec2 mp = (v_uv - vec2(0.0, 0.24 * t + 0.10)) * vec2(1.6, 2.4);
            const float mist = exp(-dot(mp, mp) * 5.5) * 0.12 * sin(t * 3.14159);
            a = min(a * 0.80 + crown + mist, 0.78) * v_alpha * (1.0 - t * t);
            col = wp.amb.rgb * 0.55 * vec3(0.90, 0.96, 1.05) + v_light * 1.35;
        }
        else
        {
            a = min(a, 1.0) * v_alpha * (1.0 - t * t);
            col = wp.amb.rgb * 0.8 + wp.sun.rgb * (0.25 * wp.sun.w);
        }
    }
#else
    if (v_snow > 0.5)
    {
        const float r2 = dot(v_uv, v_uv);
        a = v_alpha * (1.0 - smoothstep(0.2, 1.0, r2));
        col = wp.box.w > 0.5 ? (wp.amb.rgb * 0.82 + v_light * 0.72)
                             : (wp.amb.rgb * 0.9 + wp.sun.rgb * (0.6 * wp.sun.w));
    }
    else
    {
        if (wp.box.w > 0.5 && v_dbg.x < 0.0)
        {
            // Thin clear-water rain needle: continuous rasterizable core (no subpixel dropout),
            // smooth taper at both ends (zero bulbous head blob), Garg-Nayar specular oscillation,
            // sky Fresnel reflection rim, and optional dual-tap scene refraction/reflection (fx2).
            const float across = pow(max(1.0 - v_uv.y * v_uv.y, 0.0), 1.35);
            const float along = smoothstep(0.0, 0.14, v_uv.x) * (1.0 - smoothstep(0.45, 1.0, v_uv.x));
            const float sWave = 0.5 + 0.5 * sin(v_uv.x * (16.0 + 12.0 * v_fx.z) - wp.eye.w * 28.0 + v_fx.z * 6.2831853);
            const float osc = 0.42 + 0.58 * (sWave * sWave);
            const float fresnel = clamp(0.12 + 0.88 * pow(abs(v_uv.y), 1.8), 0.0, 1.0);
            const float prof = across * along;
            const float lightLum = dot(v_light, vec3(0.2126, 0.7152, 0.0722));
            const float lightBoost = 1.0 + 0.45 * clamp(lightLum, 0.0, 1.5);
            a = clamp(v_alpha * prof * (0.78 + 0.32 * osc) * lightBoost, 0.0, 0.52);
            const vec3 skyRefl = wp.amb.rgb * mix(0.48, 0.88, fresnel) * vec3(0.86, 0.94, 1.08);
            col = skyRefl + v_light * (0.75 + 1.55 * osc);
            // Foreground/midground glass refraction + flipped Fresnel scene reflection (< 15 m, RenderVKWeatherRainFX = 2):
            // drop core refracts shifted background; curved grazing rim reflects flipped scene + overhead sky/lamps.
            vec3 bgRefr, bgRefl;
            const float df = 1.0 - smoothstep(1.0, 15.0, v_fx.w);
            if (wxSampleScene(v_fx.xy * v_uv.y, df, bgRefr))
            {
                vec3 envRefl = skyRefl * 1.35 + v_light * (1.05 + 1.45 * osc);
                const vec2 reflOff = -v_fx.xy * (v_uv.y * 1.8) + vec2(0.0, -0.85);
                if (wxSampleScene(reflOff, df, bgRefl))
                    envRefl = mix(skyRefl * 1.25, bgRefl * 1.22, 0.65) + v_light * (0.95 + 1.35 * osc);
                const vec3 refrCol = bgRefr * (0.86 + 0.14 * osc) * vec3(0.92, 0.97, 1.05)
                                   + v_light * (0.45 + 0.85 * osc);
                const vec3 glassCol = mix(refrCol, envRefl, fresnel);
                col = mix(col, glassCol, 0.85 * df);
                a = clamp(max(a, v_alpha * prof * mix(0.85, 1.35, fresnel) * df), 0.0, 0.60);
            }
        }
        else
        {
            const float across = 1.0 - v_uv.y * v_uv.y;
            const float along = smoothstep(0.0, 0.2, v_uv.x) * (1.0 - smoothstep(0.55, 1.0, v_uv.x));
            a = v_alpha * across * along;
            col = wp.amb.rgb * 0.75 + wp.sun.rgb * (0.2 * wp.sun.w);
            if (v_dbg.x >= 0.0)
            {
                col = v_dbg;
                a = min(a * 6.0, 1.0);
            }
        }
    }
#endif
    if (a < 1.0 / 512.0) discard;
    // #954 VEIL: the precipitation between the camera and the particle (the scene behind it was
    // veiled over its whole path: drawn over that, this is exactly the veil of the particle's own
    // distance -- clean_weather_veil.frag).
    col = col * v_veil + wp.veil.rgb * (1.0 - v_veil);
#ifdef WEATHER_LATE
    // Exposure as clean_tonemap.frag applies it (none under no_post), then the scene's tail: the
    // particle's own display colour.
    vec3 e = max(col, vec3(0.0));
    if (pc.p1.x < 1.0)   // (a share: tmNoPost)
    {
        float s = (pc.p1.z > 0.5) ? imageLoad(uLateExposure, ivec2(0)).r : 1.0;
        if (isnan(s) || isinf(s) || s <= 0.0) s = 1.0;
        e = tmExpose(e, s);
    }
    const vec3 p = tonemapTail(e);
    // The world under it in the layer's space.
    vec3 w = max(texelFetch(uLateWorld, ivec2(gl_FragCoord.xy), 0).rgb, vec3(0.0));
    if (pc.p5.x > 0.0) w = wxEncodeExt(w / pc.p5.x);
    else if (pc.p5.z > 0.5) w = linear_to_srgb(w);
    // What the pixel shows with the particle blended in linear light, as the scene would...
    const float al = clamp(a, 0.0, 1.0);
    const vec3 want = wxEncodeExt(wxDecodeExt(w) * (1.0 - al) + wxDecodeExt(p) * al);
    // ...written as the layer texel the composite turns into it: want = layer + world * (1 - a).
    // (>= 0: the curve is concave through 0; the UNORM layer caps it at 1 -- paper white in HDR)
    outColor = vec4(clamp(want - w * (1.0 - al), vec3(0.0), vec3(1.0)), al);
#else
    outColor = vec4(col * a, a);
    outGlow = vec4(0.0);
    outReact = vec4(min(a * 2.0, 1.0), 0.0, 0.0, 0.0);
#endif
}
