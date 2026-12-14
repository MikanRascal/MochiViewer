// vkclean -- PARTICLE FOG CONSUMER (#1003): depth-aware particle-fog attenuation for alpha-blend
// surfaces (clean_draw.frag) and particles (clean_particle.frag).
//
// g_pfog_comp composites the dense local particle-fog bricks over the opaque scene at the start of
// pass 2: B = S * Tb + Lb. Any transparent fragment or particle drawn afterwards at eye distance d
// splits that marched segment [entry, end] into front (T_front, L_front) and back parts:
//   B * (1 - a) + (C * T_front + L_front) * a == ((S * T_back + L_back) * (1 - a) + C * a) * T_front + L_front
// So foreground transparents (d <= entry) stay untouched in front of the cloud, embedded objects
// (entry < d < end) attenuate smoothly into the cloud, and background transparents (d >= end) are
// occluded by opaque cloud cores without extra passes.
//
// Gated by ssr.blend_policy.x (march width | height << 16; 0 when particle fog is inactive this
// recording, zero texture reads on inactive frames). Draw set 0 bindings 65 (uPartFogA[3]) and 66
// (uPartFogB) hold the active march / temporal history 2D arrays in VK_IMAGE_LAYOUT_GENERAL.
#ifndef CLEAN_PFOG_APPLY_GLSL
#define CLEAN_PFOG_APPLY_GLSL

layout(set = 0, binding = 65) uniform sampler2DArray uPartFogA[3];
layout(set = 0, binding = 66) uniform sampler2DArray uPartFogB;

bool pfogActive() { return ssr.blend_policy.x != 0u; }

vec4 pfogFetchA(uint src, ivec3 tc)
{
    if (src == 1u) return texelFetch(uPartFogA[1], tc, 0);
    if (src == 2u) return texelFetch(uPartFogA[2], tc, 0);
    return texelFetch(uPartFogA[0], tc, 0);
}

void pfogSegmentAt(vec2 screenUv, float dist, int viewIdx, out vec3 L_front, out float T_front, out float meanDist)
{
    L_front = vec3(0.0);
    T_front = 1.0;
    meanDist = dist;
    const uint mpack = ssr.blend_policy.x;
    if (mpack == 0u) return;
    const vec2 mdim = vec2(float(mpack & 0xFFFFu), float(mpack >> 16u));
    const vec2 cp = clamp(screenUv, vec2(0.0), vec2(1.0)) * mdim - 0.5;
    const ivec2 c0 = ivec2(floor(cp));
    const vec2 f = cp - vec2(c0);
    const ivec2 cmax = ivec2(mdim + 0.5) - 1;
    const uint src = ssr.blend_policy.w;
    vec3 lAcc = vec3(0.0);
    float tAcc = 0.0, meanAcc = 0.0, meanW = 0.0, wsum = 0.0;
    vec3 bestL = vec3(0.0);
    float bestT = 1.0, bestMean = 65000.0, bestWd = -1.0;
    for (int j = 0; j < 2; ++j)
    {
        for (int i = 0; i < 2; ++i)
        {
            const ivec2 q = clamp(c0 + ivec2(i, j), ivec2(0), cmax);
            const float wb = max((i == 0 ? 1.0 - f.x : f.x) * (j == 0 ? 1.0 - f.y : f.y), 1e-3);
            const ivec3 tc = ivec3(q, viewIdx);
            const vec4 b = texelFetch(uPartFogB, tc, 0);
            if (dist <= b.x)
            {
                tAcc += wb;
                wsum += wb;
                if (1.0 > bestWd) { bestWd = 1.0; bestL = vec3(0.0); bestT = 1.0; bestMean = 65000.0; }
                continue;
            }
            const vec4 a = pfogFetchA(src, tc);
            const bool open = b.z < 0.0;
            const float e = abs(b.z);
            float wd = 1.0;
            if (!open && dist > e + 0.05)
                wd = exp(-(dist - e) / (0.03 * min(dist, 65000.0) + 0.05));
            const float Tb = clamp(a.a, 0.0, 1.0);
            const float frac = clamp((dist - b.x) / max(e - b.x, 1e-3), 0.0, 1.0);
            const float tf = (frac >= 0.999) ? Tb : pow(max(Tb, 0.003), frac);
            const float lfScale = (frac >= 0.999) ? 1.0 : ((1.0 - tf) / max(1.0 - Tb, 1e-5));
            const vec3 lf = max(a.rgb, vec3(0.0)) * lfScale;
            const float w = wb * wd;
            if (w > 1e-6)
            {
                lAcc += w * lf;
                tAcc += w * tf;
                wsum += w;
                if (b.y < 65000.0) { meanAcc += w * min(b.y, dist); meanW += w; }
            }
            if (wd > bestWd)
            {
                bestWd = wd; bestL = lf; bestT = tf;
                bestMean = b.y < 65000.0 ? min(b.y, dist) : dist;
            }
        }
    }
    if (wsum > 1e-5)
    {
        const float inv = 1.0 / wsum;
        L_front = lAcc * inv;
        T_front = clamp(tAcc * inv, 0.0, 1.0);
        meanDist = meanW > 0.0 ? meanAcc / meanW : dist;
    }
    else
    {
        L_front = bestL;
        T_front = clamp(bestT, 0.0, 1.0);
        meanDist = bestMean < 65000.0 ? bestMean : dist;
    }
}

#endif
