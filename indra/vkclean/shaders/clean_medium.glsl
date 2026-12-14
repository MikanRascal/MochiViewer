// One linear camera-segment transport. Requires physical sky math and frame info.
#ifndef CLEAN_MEDIUM_GLSL
#define CLEAN_MEDIUM_GLSL
#extension GL_EXT_control_flow_attributes : require
layout(set = 0, binding = 59) uniform sampler3D uMediumL[CLEAN_MAX_VIEWS];
layout(set = 0, binding = 60) uniform sampler3D uMediumT[CLEAN_MAX_VIEWS];
layout(set = 0, binding = 61) uniform sampler2D uMediumAirL[CLEAN_MAX_VIEWS];
layout(set = 0, binding = 62) uniform sampler2D uMediumAirT[CLEAN_MAX_VIEWS];
layout(set = 0, binding = 63) uniform sampler2D uPkMs;
#ifdef CLEAN_MEDIUM_PASS
layout(constant_id = 21) const uint kMediumEye = 0u;
#define MEDIUM_EYE kMediumEye
#else
#define MEDIUM_EYE CLEAN_VIEW
#endif
void weatherPrecipMedium(vec3 P,vec2 wind,float fall,float time,float motion,inout vec3 scattering,inout float extinction);
struct CameraTransport { vec3 L, T; float heightTau; };
CameraTransport cmIdentity() { return CameraTransport(vec3(0.0), vec3(1.0),0.0); }
#ifdef CLEAN_PHYSKY_ALWAYS
bool cmOn() { return true; }
#else
bool cmOn() { return physkyOn() && ssr.haze_mode.x > 0.5; }
#endif
float cmPhase(float c, float g)
{
    return (1.0 - g*g) / (4.0 * PK_PI * pow(max(1.0 + g*g - 2.0*g*c, 1e-4), 1.5));
}
float cmExpIntegral(float x)
{
    return abs(x) < 1e-3 ? 1.0 - x*0.5 + x*x/6.0 - x*x*x/24.0 : (1.0 - exp(-x))/x;
}
vec4 cmMistHash4(uvec4 h)
{
    h ^= h >> 16u;
    h *= 2246822519u;
    h ^= h >> 13u;
    h *= 3266489917u;
    h ^= h >> 16u;
    return vec4(h & 0x00ffffffu) / 16777215.0;
}
float cmMistNoise(vec3 p, int period)
{
    const vec3 cell = floor(p);
    const vec3 f = p - cell;
    const vec3 u = f * f * (3.0 - 2.0 * f);
    const ivec3 a = ivec3(mod(cell,vec3(float(period))));   // (GLSL % is undefined below 0)
    const ivec3 b = (a + ivec3(1)) % period;
    const uint ax = uint(a.x) * 1664525u, bx = uint(b.x) * 1664525u;
    const uint ay = uint(a.y) * 22695477u, by = uint(b.y) * 22695477u;
    const uint az = uint(a.z) * 1103515245u, bz = uint(b.z) * 1103515245u;
    const uvec4 xy = uvec4(ax + ay, bx + ay, ax + by, bx + by);
    const vec4 h0 = cmMistHash4(xy + az);
    const vec4 h1 = cmMistHash4(xy + bz);
    const vec2 x0 = mix(h0.xz, h0.yw, u.x);
    const vec2 x1 = mix(h1.xz, h1.yw, u.x);
    return mix(mix(x0.x, x0.y, u.y), mix(x1.x, x1.y, u.y), u.z);
}
void cmHeightProfile(vec3 P,inout float base,inout float multiplier)
{
    if(ssr.haze_mist[1].z<=0.0) return;
    const float size=max(ssr.haze_mist[1].x,1.0);
    const vec3 q=P/size;
    const float banks=cmMistNoise((q+vec3(ssr.haze_mist[0].xy,0.0)/size)*vec3(1.0,1.0,2.0),64);
    const float wisps=cmMistNoise((q+vec3(ssr.haze_mist[0].zw,0.0)/size)*3.0,192);
    base+=(banks-0.5)*ssr.haze_mist[1].y;
    multiplier=mix(1.0,smoothstep(0.25,0.75,banks*0.7+wisps*0.3)*1.5,clamp(ssr.haze_mist[1].z,0.0,1.0));
}
// The path length x mean of a layer's profile over a segment: 1 at and below base, exp(-(z - base)
// / H) above it, the segment rising |dz| over distance from its lower end low (exact).
float cmLayerColumn(float low, float dz, float distance, float base, float H)
{
    if(dz==0.0) return distance*exp(-max(low-base,0.0)/H);
    const float below=clamp(base-low,0.0,dz), above=dz-below;
    return distance*(below/dz+exp(-max(low-base,0.0)/H)*(above/dz)*cmExpIntegral(above/H));
}

// ---- WATER MIST (#963; vkgfx/llcleanwatermistvk.cpp) ----
// Mist collecting over water, as a second term of the SAME height optical depth below: it shares
// the haze's start distance, its max-opacity cap (#1266: saved > derived, Photo Studio's override
// wins), its water cut and the volumetric fog's height lighting (sun shafts, ambient, local lights:
// clean_vol_light.comp) -- no fog of its own. Extinction at a point P:
//   sigma0 x inland(d) x shape(noise) x open(P) x exp(-max(z - top(noise), 0) / H)
//   + spray x surf(|d|) x open(P) x exp(-(z - w) / Hs)
// with w the water surface and d the signed distance to the shore (+ inland, - offshore) from the
// camera-centred PROXIMITY FIELD (CPU-built from the regions' water heights and terrain, rebuilt
// rarely; ssr.mist_field), the noise wind-advected rolling banks (the layer's top rises and falls
// with them; wind tears them apart), open the weather's roof maps (none under cover), and the storm
// spray a thin layer over the surf band. The CPU sets sigma0 / H / breakup / spray from the
// windlight sun and the weather (llcleanwatermistvk.cpp: calm cool air thick, wind thins and rolls
// it, sun burns it off, storms whip spray over the surf). Per slab, the shore term is taken at the
// slab's midpoint, the noise / cover terms inside the layer, and the vertical profile is integrated
// exactly (cmLayerColumn). cmAt reads a surface inside a slab by its optical progress through it.
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer WaterMistField { uint cell[]; };
float weatherPrecipOpen(vec3 P);
const float kWaterMistSurf = 24.0;   // the storm spray's band either side of the shore (m)
// The field at agent xy: x water surface height (m), y signed shore distance (m); w the field's
// edge fade (0 outside .. 1 inside its inner 90 %). Bilinear over the packed half2 cells.
vec3 cmWaterMistField(vec2 xy)
{
    const uint n=ssr.mist_field.z;
    const vec2 g=(xy-ssr.water_mist[0].xy)*ssr.water_mist[0].z-0.5;
    const float side=float(n);
    const vec2 e=min(g+0.5,side-0.5-g)/(0.05*side);
    const float edge=clamp(min(e.x,e.y),0.0,1.0);
    if(!(edge>0.0)) return vec3(0.0,0.0,0.0);
    const vec2 c=clamp(g,vec2(0.0),vec2(side-1.001));
    const uvec2 i=uvec2(c);
    const vec2 f=c-vec2(i);
    const uint i1=min(i.x+1u,n-1u), j1=min(i.y+1u,n-1u);
    WaterMistField F=WaterMistField(ssr.mist_field.xy);
    const vec2 a=unpackHalf2x16(F.cell[i.y*n+i.x]), b=unpackHalf2x16(F.cell[i.y*n+i1]);
    const vec2 d=unpackHalf2x16(F.cell[j1*n+i.x]), h=unpackHalf2x16(F.cell[j1*n+i1]);
    const vec2 v=mix(mix(a,b,f.x),mix(d,h,f.x),f.y);
    return vec3(v,edge);
}
// The mist's optical depth over [begin, end] of O + V t (already clipped to the start distance and
// the main water cut by cmHeightTau).
float cmWaterMistTau(vec3 O, vec3 V, float begin, float end)
{
#ifdef CLEAN_ABL_MEDIUM_MIST   // (spv_attrib.py measuring stub)
    return 0.0;
#endif
    if(!(ssr.water_mist[0].w>0.0 || ssr.water_mist[3].z>0.0) || (ssr.mist_field.x|ssr.mist_field.y)==0u
       || ssr.mist_field.z<2u) return 0.0;
    const float za=O.z+V.z*begin, zb=O.z+V.z*end;
    if(min(za,zb)>ssr.water_mist[3].y) return 0.0;   // wholly above the mist (the common sky ray)
    const vec3 M=O+V*((begin+end)*0.5);
    const vec3 field=cmWaterMistField(M.xy);
    if(!(field.z>0.0)) return 0.0;
    const float water=field.x, shore=field.y;
    const float inland=1.0-smoothstep(0.0,max(ssr.water_mist[1].y,1.0),shore);
    const float spray=ssr.water_mist[3].z*(1.0-smoothstep(0.0,kWaterMistSurf,abs(shore)));
    if(!(inland>0.0 && ssr.water_mist[0].w>0.0) && !(spray>0.0)) return 0.0;
    // This cell's water cut (a neighbour region's water can sit above the main one).
    float a=begin,b=end;
    if(V.z!=0.0)
    {
        const float crossing=(water-O.z)/V.z;
        if(V.z>0.0) a=max(a,crossing); else b=min(b,crossing);
    }
    else if(O.z<water) return 0.0;
    if(b<=a) return 0.0;
    const float low=min(O.z+V.z*a,O.z+V.z*b), dz=abs(V.z)*(b-a);
    // The layer's noise, cover and LOD are taken where the mist IS -- the part of the segment
    // within reach of the layer (its nominal top plus one scale height above the water) -- not
    // at the segment's midpoint: a long far slab ending at the water would otherwise sample its
    // banks tens of metres above the layer and average them by its whole length, so the slab
    // holding the water crossing changes look at every slice boundary (#963 zoomed-out bands).
    const float reach=0.5*max(ssr.water_mist[1].w,0.0)+max(max(ssr.water_mist[1].x,ssr.water_mist[3].w),0.25);
    const float inLayer=dz>1e-4 ? clamp((water+reach-low)/dz,0.0,1.0) : 1.0;
    const float zs=low+0.5*inLayer*dz;
    const vec3 S=dz>1e-4 ? O+V*clamp((zs-O.z)/V.z,a,b) : O+V*((a+b)*0.5);
    const float open=weatherPrecipOpen(S);
    if(!(open>0.0)) return 0.0;
    // Rolling banks: wind-advected value noise (the haze mist's tileable lattice, its own tile).
    // A chord through the layer longer than an octave's wavelength averages it out: its mean
    // (0.5) stands in, which also keeps the long eight-slab finite segments (RT hits, particles,
    // sky capture) cheap.
    const float size=max(ssr.water_mist[3].x,1.0), len=(b-a)*inLayer;
    const vec3 q=vec3(S.xy/size,S.z/size*2.0);
    const float bankLod=smoothstep(0.5*size,size,len), wispLod=smoothstep(size/6.0,size/3.0,len);
    float banks=0.5,wisps=0.5;
    if(bankLod<1.0) banks=mix(cmMistNoise(q+vec3(ssr.water_mist[2].xy/size,0.0),64),0.5,bankLod);
    if(wispLod<1.0 && (ssr.mist_field.w&1u)!=0u)
        wisps=mix(cmMistNoise((q+vec3(ssr.water_mist[2].zw/size,0.0))*3.0,192),0.5,wispLod);
    const float n=banks*0.7+wisps*0.3;
    const float shape=mix(1.0,smoothstep(0.25,0.75,n)*1.5,clamp(ssr.water_mist[1].z,0.0,1.0));
    const float top=water+(banks-0.5)*ssr.water_mist[1].w;
    float tau=0.0;
    if(inland>0.0)
        tau=ssr.water_mist[0].w*inland*shape*cmLayerColumn(low,dz,b-a,top,max(ssr.water_mist[1].x,0.25));
    if(spray>0.0)
        tau+=spray*mix(1.0,n*2.0,0.5)*cmLayerColumn(low,dz,b-a,water,max(ssr.water_mist[3].w,0.25));
    return tau*open*field.z;
}
// The mist's extinction at P (/m): the legacy froxel inject's point form of cmWaterMistTau.
float cmWaterMistDensity(vec3 P)
{
    return cmWaterMistTau(P-vec3(0.0,0.0,0.05),vec3(0.0,0.0,1.0),0.0,0.1)*10.0;
}

// Integrate from the LOWER altitude end. Split water/base crossings explicitly.
float cmHeightTau(vec3 O, vec3 V, float begin, float end)
{
    begin = max(begin, ssr.haze.z);
    if (end <= begin) return 0.0;
    const float water=ssr.haze_mode.z,H=max(ssr.haze.y,0.5);
    float base=ssr.medium[MEDIUM_EYE].fog.z,multiplier=1.0;
    if (ssr.haze.x > 0.0) cmHeightProfile(O+V*((begin+end)*0.5),base,multiplier);
    if (V.z == 0.0)
    {
        if (O.z < water) return 0.0;
    }
    else
    {
        const float crossing = (water-O.z)/V.z;
        if (V.z > 0.0) begin = max(begin,crossing); else end = min(end,crossing);
        if (end <= begin) return 0.0;
    }
    const float za=O.z+V.z*begin, zb=O.z+V.z*end;
    const float haze=ssr.haze.x > 0.0 ? multiplier*ssr.haze.x*cmLayerColumn(min(za,zb),abs(V.z)*(end-begin),end-begin,base,H) : 0.0;
#ifdef CLEAN_CAPTURE
    return haze;
#else
    return haze+cmWaterMistTau(O,V,begin,end);
#endif
}
// Optical progress through slab [near0, far0] at `distance` (#963): evaluates cmHeightProfile,
// cmWaterMistField, weatherPrecipOpen, and cmMistNoise ONCE for the slab and integrates both the
// whole slab and [near0, clamp(distance, near0, far0)] with cmLayerColumn. Returns -1 when empty.
float cmSlabOpticalProgress(vec3 O, vec3 V, float near0, float far0, float distance)
{
    const float endAll = far0;
    const float endPart = clamp(distance, near0, far0);
    float begin = max(near0, ssr.haze.z);
    if (endAll <= begin) return -1.0;
    const float water = ssr.haze_mode.z, H = max(ssr.haze.y, 0.5);
    float base = ssr.medium[MEDIUM_EYE].fog.z, multiplier = 1.0;
    if (ssr.haze.x > 0.0) cmHeightProfile(O + V * ((begin + endAll) * 0.5), base, multiplier);
    float endW = endAll;
    if (V.z == 0.0)
    {
        if (O.z < water) return -1.0;
    }
    else
    {
        const float crossing = (water - O.z) / V.z;
        if (V.z > 0.0) begin = max(begin, crossing); else endW = min(endW, crossing);
        if (endW <= begin) return -1.0;
    }
    const float endP = min(endPart, endW);
    float whole = 0.0, part = 0.0;
    if (ssr.haze.x > 0.0)
    {
        const float k = multiplier * ssr.haze.x;
        const float za = O.z + V.z * begin, zb = O.z + V.z * endW;
        whole = k * cmLayerColumn(min(za, zb), abs(V.z) * (endW - begin), endW - begin, base, H);
        if (endP > begin)
        {
            const float zp = O.z + V.z * endP;
            part = k * cmLayerColumn(min(za, zp), abs(V.z) * (endP - begin), endP - begin, base, H);
        }
    }
#ifndef CLEAN_ABL_MEDIUM_MIST
    if ((ssr.water_mist[0].w > 0.0 || ssr.water_mist[3].z > 0.0) && (ssr.mist_field.x | ssr.mist_field.y) != 0u
        && ssr.mist_field.z >= 2u)
    {
        const float za = O.z + V.z * begin, zb = O.z + V.z * endW;
        if (min(za, zb) <= ssr.water_mist[3].y)
        {
            const vec3 M = O + V * ((begin + endW) * 0.5);
            const vec3 field = cmWaterMistField(M.xy);
            if (field.z > 0.0)
            {
                const float fw = field.x, shore = field.y;
                const float inland = 1.0 - smoothstep(0.0, max(ssr.water_mist[1].y, 1.0), shore);
                const float spray = ssr.water_mist[3].z * (1.0 - smoothstep(0.0, kWaterMistSurf, abs(shore)));
                if ((inland > 0.0 && ssr.water_mist[0].w > 0.0) || spray > 0.0)
                {
                    float a = begin, b = endW;
                    bool ok = true;
                    if (V.z != 0.0)
                    {
                        const float crossing = (fw - O.z) / V.z;
                        if (V.z > 0.0) a = max(a, crossing); else b = min(b, crossing);
                    }
                    else if (O.z < fw) ok = false;
                    if (ok && b > a)
                    {
                        const float low = min(O.z + V.z * a, O.z + V.z * b), dz = abs(V.z) * (b - a);
                        const float reach = 0.5 * max(ssr.water_mist[1].w, 0.0) + max(max(ssr.water_mist[1].x, ssr.water_mist[3].w), 0.25);
                        const float inLayer = dz > 1e-4 ? clamp((fw + reach - low) / dz, 0.0, 1.0) : 1.0;
                        const float zs = low + 0.5 * inLayer * dz;
                        const vec3 S = dz > 1e-4 ? O + V * clamp((zs - O.z) / V.z, a, b) : O + V * ((a + b) * 0.5);
                        const float open = weatherPrecipOpen(S);
                        if (open > 0.0)
                        {
                            const float size = max(ssr.water_mist[3].x, 1.0), len = (b - a) * inLayer;
                            const vec3 q = vec3(S.xy / size, S.z / size * 2.0);
                            const float bankLod = smoothstep(0.5 * size, size, len), wispLod = smoothstep(size / 6.0, size / 3.0, len);
                            float banks = 0.5, wisps = 0.5;
                            if (bankLod < 1.0) banks = mix(cmMistNoise(q + vec3(ssr.water_mist[2].xy / size, 0.0), 64), 0.5, bankLod);
                            if (wispLod < 1.0 && (ssr.mist_field.w & 1u) != 0u)
                                wisps = mix(cmMistNoise((q + vec3(ssr.water_mist[2].zw / size, 0.0)) * 3.0, 192), 0.5, wispLod);
                            const float n = banks * 0.7 + wisps * 0.3;
                            const float shape = mix(1.0, smoothstep(0.25, 0.75, n) * 1.5, clamp(ssr.water_mist[1].z, 0.0, 1.0));
                            const float top = fw + (banks - 0.5) * ssr.water_mist[1].w;
                            const float kIn = inland > 0.0 ? ssr.water_mist[0].w * inland * shape : 0.0;
                            const float hIn = max(ssr.water_mist[1].x, 0.25);
                            const float kSp = spray > 0.0 ? spray * mix(1.0, n * 2.0, 0.5) : 0.0;
                            const float hSp = max(ssr.water_mist[3].w, 0.25);
                            const float of = open * field.z;
                            float tw = 0.0;
                            if (kIn > 0.0) tw += kIn * cmLayerColumn(low, dz, b - a, top, hIn);
                            if (kSp > 0.0) tw += kSp * cmLayerColumn(low, dz, b - a, fw, hSp);
                            whole += tw * of;
                            const float bp = min(endP, b);
                            if (bp > a)
                            {
                                const float lowP = min(O.z + V.z * a, O.z + V.z * bp), dzP = abs(V.z) * (bp - a);
                                float tp = 0.0;
                                if (kIn > 0.0) tp += kIn * cmLayerColumn(lowP, dzP, bp - a, top, hIn);
                                if (kSp > 0.0) tp += kSp * cmLayerColumn(lowP, dzP, bp - a, fw, hSp);
                                part += tp * of;
                            }
                        }
                    }
                }
            }
        }
    }
#endif
    return whole > 1e-6 ? clamp(part / whole, 0.0, 1.0) : -1.0;
}
vec3 cmPlanet(vec3 P)
{
    return vec3(0.0,0.0,pkBottom()+max(P.z-pkAltOffset(),0.0)*0.001);
}
vec3 cmMs(vec3 pos, vec3 lightDir)
{
    const float h = length(pos);
    vec2 uv = clamp(vec2(dot(lightDir,pos/h)*0.5+0.5,(h-pkBottom())/(pkTop()-pkBottom())),0.0,1.0);
    uv = vec2(pkUnitToSub(uv.x,PK_MS_RES),pkUnitToSub(uv.y,PK_MS_RES));
    return textureLod(uPkMs,uv,0.0).rgb;
}
// Physical coefficients are /km; convert ONCE to /m. Source light is already linear.
// A light needs one transmittance and one MS tap; at most four taps for sun+moon.
void cmLightPlanet(vec3 pos, vec3 V, vec3 directVisibility, float ambientVisibility,
             out vec3 airExt, out vec3 airSource, out vec3 heightSource)
{
    const PkMedium m = pkMedium(pos);
    const vec3 up=pos/length(pos);
    airExt = m.extinction*0.001;
    airSource = m.scattering*0.001*pkAmbient()*ambientVisibility;
    heightSource = 0.9*pkAmbient()*ambientVisibility;
    for (int i=0;i<2;++i)
    {
        if (i==1 && !physkyMoonOn()) break;
        const vec3 ld = i==0 ? pkLightDir() : physkyMoonDir();
        const vec3 irradiance = pkLight()*(i==0 ? 1.0 : nightMoonSky());
        const float lit = pkRaySphere(pos+up*PK_PLANET_OFFSET,ld,pkBottom())>=0.0 ? 0.0 : 1.0;
        const vec3 beam = textureLod(uPkTrans,pkTransUv(length(pos),dot(ld,up)),0.0).rgb * lit * directVisibility;
        const vec3 ms = cmMs(pos,ld);
        const float mu=dot(V,ld);
        airSource += irradiance*(beam*(m.scatRay*pkRayleighPhase(mu)+m.scatMie*pkMiePhase(pkMieG(),mu))+ms*m.scattering)*0.001;
        heightSource += 0.9*irradiance*(beam*cmPhase(mu,0.6)+ms);
    }
}
void cmLight(vec3 P,vec3 V,vec3 directVisibility,float ambientVisibility,
             out vec3 airExt,out vec3 airSource,out vec3 heightSource)
{
    cmLightPlanet(cmPlanet(P),V,directVisibility,ambientVisibility,airExt,airSource,heightSource);
}
void cmSlab(inout CameraTransport t, vec3 extinction, vec3 source, float distance)
{
    const vec3 optical=max(extinction,vec3(0.0))*distance;
    const vec3 tr=exp(-optical);
    const vec3 integral=vec3(cmExpIntegral(optical.x),cmExpIntegral(optical.y),cmExpIntegral(optical.z))*distance;
    t.L += t.T*source*integral;
    t.T *= tr;
}
// Both water and height-start boundaries are exact; homogeneous scaling applies
// the SAME remaining height optical-depth budget to extinction and source.
void cmStep(inout CameraTransport combined, inout CameraTransport air,
            vec3 O, vec3 V, float begin, float end, inout float usedHeight,
            vec3 localSource, float localExt, vec3 heightSource, vec3 airSource, vec3 airExt)
{
    if (V.z!=0.0)
    {
        const float crossing=(ssr.haze_mode.z-O.z)/V.z;
        if (V.z>0.0) begin=max(begin,crossing); else end=min(end,crossing);
    }
    else if (O.z<ssr.haze_mode.z) return;
    const float ds=max(end-begin,0.0);
    if (ds<=0.0) return;
    const float rem=max(ssr.haze.w-usedHeight,0.0);
    const bool hasHeight=ssr.haze.x>0.0 || ssr.water_mist[0].w>0.0 || ssr.water_mist[3].z>0.0;
    const float raw=(hasHeight && rem>0.0) ? cmHeightTau(O,V,begin,end) : 0.0;
    const float height=min(raw,rem);
    usedHeight+=height; combined.heightTau=usedHeight;
    const float sigma=height/ds;
    cmSlab(combined,airExt+vec3(sigma+max(localExt,0.0)),airSource+sigma*heightSource+localSource,ds);
    cmSlab(air,airExt,airSource,ds);
}
CameraTransport cmFiniteWithAir(vec3 O,vec3 V,float begin,float end,float usedHeight,out CameraTransport air)
{
    CameraTransport t=cmIdentity();t.heightTau=usedHeight;air=cmIdentity();
#ifdef CLEAN_ABL_MEDIUM_FINITE   // (spv_attrib.py: measuring stub, never defined in a shipped variant)
    return t;
#endif
    if(end<=begin) return t;
    const float water=ssr.haze_mode.z;
    const bool hasVz=V.z!=0.0;
    if(!hasVz && O.z<water) return t;
    const float crossWater=hasVz ? (water-O.z)/V.z : 0.0;
    if(hasVz && ((V.z>0.0 && end<=crossWater) || (V.z<0.0 && begin>=crossWater))) return t;
    const bool hasPrecip=(ssr.weather[16].x+ssr.weather[16].y)>0.0;
    const bool hasHeight=ssr.haze.x>0.0 || ssr.water_mist[0].w>0.0 || ssr.water_mist[3].z>0.0;
    // Fixed eight slabs, split at artistic start and water to avoid sampling a source
    // below water for a visible air segment. Heights use their analytic integral.
    [[dont_unroll]] for(int i=0;i<8;++i)
    {
        float a=mix(begin,end,float(i)*0.125), b=mix(begin,end,float(i+1)*0.125);
        if(hasVz)
        {
            if(V.z>0.0) a=max(a,crossWater); else b=min(b,crossWater);
        }
        const float ds=b-a;
        if(ds<=0.0) continue;
        const vec3 mid=O+V*((a+b)*0.5);
        vec3 ext,src,heightSrc;
        cmLight(mid,V,vec3(1.0),1.0,ext,src,heightSrc);
        vec3 localScattering=vec3(0.0); float localExtinction=0.0;
#ifndef CLEAN_CAPTURE
        if(hasPrecip && mid.z < ssr.cam_origin.z + 1500.0)   // kWxVeilCeiling
            weatherPrecipMedium(mid,vec2(0.0),0.0,0.0,0.0,localScattering,localExtinction);
#endif
        const float rem=max(ssr.haze.w-usedHeight,0.0);
        const float raw=(hasHeight && rem>0.0) ? cmHeightTau(O,V,a,b) : 0.0;
        const float height=min(raw,rem);
        usedHeight+=height; t.heightTau=usedHeight;
        const float sigma=height/ds;
        cmSlab(t,ext+vec3(sigma+max(localExtinction,0.0)),src+sigma*heightSrc+localScattering*(heightSrc/0.9),ds);
        cmSlab(air,ext,src,ds);
    }
    return t;
}
// Combined-only finite segment (no separate air-only transport): shared by cmFinite (8 slabs)
// and cmTail (1-8 slabs) with hoisted invariant checks and a single non-unrolled loop.
CameraTransport cmFiniteCombined(vec3 O,vec3 V,float begin,float end,float usedHeight,uint slabs)
{
    CameraTransport t=cmIdentity();t.heightTau=usedHeight;
#ifdef CLEAN_ABL_MEDIUM_FINITE   // (spv_attrib.py: measuring stub, never defined in a shipped variant)
    return t;
#endif
    if(slabs==0u || end<=begin) return t;
    const float water=ssr.haze_mode.z;
    const bool hasVz=V.z!=0.0;
    if(!hasVz && O.z<water) return t;
    const float crossWater=hasVz ? (water-O.z)/V.z : 0.0;
    if(hasVz && ((V.z>0.0 && end<=crossWater) || (V.z<0.0 && begin>=crossWater))) return t;
    const bool hasPrecip=(ssr.weather[16].x+ssr.weather[16].y)>0.0;
    const bool hasHeight=ssr.haze.x>0.0 || ssr.water_mist[0].w>0.0 || ssr.water_mist[3].z>0.0;
    const float invN=1.0/float(slabs);
    [[dont_unroll]] for(uint i=0u;i<slabs;++i)
    {
        float a=mix(begin,end,float(i)*invN), b=mix(begin,end,float(i+1u)*invN);
        if(hasVz)
        {
            if(V.z>0.0) a=max(a,crossWater); else b=min(b,crossWater);
        }
        const float ds=b-a;
        if(ds<=0.0) continue;
        const vec3 mid=O+V*((a+b)*0.5);
        vec3 ext,src,heightSrc;
        cmLight(mid,V,vec3(1.0),1.0,ext,src,heightSrc);
        vec3 localScattering=vec3(0.0); float localExtinction=0.0;
#ifndef CLEAN_CAPTURE
        if(hasPrecip && mid.z < ssr.cam_origin.z + 1500.0)   // kWxVeilCeiling
            weatherPrecipMedium(mid,vec2(0.0),0.0,0.0,0.0,localScattering,localExtinction);
#endif
        const float rem=max(ssr.haze.w-usedHeight,0.0);
        const float raw=(hasHeight && rem>0.0) ? cmHeightTau(O,V,a,b) : 0.0;
        const float height=min(raw,rem);
        usedHeight+=height; t.heightTau=usedHeight;
        const float sigma=height/ds;
        cmSlab(t,ext+vec3(sigma+max(localExtinction,0.0)),src+sigma*heightSrc+localScattering*(heightSrc/0.9),ds);
    }
    return t;
}
CameraTransport cmFinite(vec3 O,vec3 V,float begin,float end,float usedHeight)
{
    return cmFiniteCombined(O,V,begin,end,usedHeight,8u);
}
// cmAt's TAIL past the grid's far end. ssr.history_time.z = RenderVKMediumTailSlabs, a measuring
// knob for the owner (not a quality setting): 0 / 8 = cmFinite's 8 slabs (the default, unchanged),
// 1-7 = that many slabs, 9 = no tail (the cost's upper bound).
CameraTransport cmTail(vec3 O,vec3 V,float begin,float end,float usedHeight)
{
    const uint k=uint(ssr.history_time.z+0.5);
    if(k==9u) { CameraTransport t=cmIdentity(); t.heightTau=usedHeight; return t; }
    return cmFiniteCombined(O,V,begin,end,usedHeight,(k==0u || k>=8u) ? 8u : k);
}
// Transmittance-only finite segment (no cmLight LUT taps, no in-scattering, no air).
// Exact match to cmFiniteCombined(..., slabs).T for callers that discard L (horizonWater).
vec3 cmTransmittanceFinite(vec3 O,vec3 V,float begin,float end,float usedHeight,uint slabs)
{
#ifdef CLEAN_ABL_MEDIUM_FINITE
    return vec3(1.0);
#endif
    if(slabs==0u || end<=begin) return vec3(1.0);
    const float water=ssr.haze_mode.z;
    const bool hasVz=V.z!=0.0;
    if(!hasVz && O.z<water) return vec3(1.0);
    const float crossWater=hasVz ? (water-O.z)/V.z : 0.0;
    if(hasVz && ((V.z>0.0 && end<=crossWater) || (V.z<0.0 && begin>=crossWater))) return vec3(1.0);
    const bool hasPrecip=(ssr.weather[16].x+ssr.weather[16].y)>0.0;
    const bool hasHeight=ssr.haze.x>0.0 || ssr.water_mist[0].w>0.0 || ssr.water_mist[3].z>0.0;
    const float invN=1.0/float(slabs);
    vec3 tau=vec3(0.0);
    [[dont_unroll]] for(uint i=0u;i<slabs;++i)
    {
        float a=mix(begin,end,float(i)*invN), b=mix(begin,end,float(i+1u)*invN);
        if(hasVz)
        {
            if(V.z>0.0) a=max(a,crossWater); else b=min(b,crossWater);
        }
        const float ds=b-a;
        if(ds<=0.0) continue;
        const vec3 mid=O+V*((a+b)*0.5);
        const vec3 airExt=pkMedium(cmPlanet(mid)).extinction*0.001;
        vec3 localScattering=vec3(0.0); float localExtinction=0.0;
#ifndef CLEAN_CAPTURE
        if(hasPrecip && mid.z < ssr.cam_origin.z + 1500.0)   // kWxVeilCeiling
            weatherPrecipMedium(mid,vec2(0.0),0.0,0.0,0.0,localScattering,localExtinction);
#endif
        const float rem=max(ssr.haze.w-usedHeight,0.0);
        const float raw=(hasHeight && rem>0.0) ? cmHeightTau(O,V,a,b) : 0.0;
        const float height=min(raw,rem);
        usedHeight+=height;
        tau+=max(airExt+vec3(height/ds+max(localExtinction,0.0)),vec3(0.0))*ds;
    }
    return exp(-tau);
}
vec3 cmTransmittanceTail(vec3 O,vec3 V,float begin,float end,float usedHeight)
{
    const uint k=uint(ssr.history_time.z+0.5);
    if(k==9u) return vec3(1.0);
    return cmTransmittanceFinite(O,V,begin,end,usedHeight,(k==0u || k>=8u) ? 8u : k);
}
vec3 cmBoundarySky(vec3 O,vec3 V)
{
    const vec3 planet=cmPlanet(O);
    float distance=pkRaySphere(planet,V,pkTop());
    const float ground=pkRaySphere(planet,V,pkBottom());
    if(ground>=0.0) distance=min(distance,ground);
    distance=max(distance*1000.0,0.0);
    CameraTransport sky=cmIdentity();
    [[dont_unroll]] for(int i=0;i<32;++i)
    {
        const float a=distance*pow(float(i)/32.0,2.0);
        const float b=distance*pow(float(i+1)/32.0,2.0);
        // Planet curvature controls high-altitude coefficients along long sky rays.
        const vec3 q=planet+V*((a+b)*0.0005);
        vec3 ext,src,height;
        cmLightPlanet(q,V,vec3(1.0),1.0,ext,src,height);
        // Boundary sky contains physical air only. The finite artistic/local prefix
        // is replaced below, exactly as the main sky's AP endpoint contract.
        float begin=a,end=b;
        if(V.z!=0.0)
        {
            const float water=(ssr.haze_mode.z-O.z)/V.z;
            if(V.z>0.0) begin=max(begin,water); else end=min(end,water);
        }
        else if(O.z<ssr.haze_mode.z) end=begin;
        cmSlab(sky,ext,src,max(end-begin,0.0));
    }
    return sky.L;
}
#include "clean_miss_sky.glsl"   // (#1713) cmMissSky: cmBoundarySky by table
// SKY PREFIX AS AN AFFINE MAP (#1713 A3-A5, the sky-prefix LUT: clean_sky_prefix_lut.comp,
// LLCleanRendererVK::recordSkyPrefix*). cmCachedSkyPrefix and cmSkyPrefix below return one of
//   raw                                       (no finite prefix to replace)
//   combined.L + combined.T * raw             (an opaque air prefix: the conditioning fallback)
//   raw + (cL - aL) + (cT - aT) * ((raw - aL) / aT)
// -- each raw * A + B with (A, B) independent of raw. Their *Affine twins return that (A, B), so a
// per-frame table of it by direction (the sky-prefix LUT) and the unchanged raw sky reproduce the
// prefixed sky up to the table's interpolation. The endpoint transports come from the SAME
// helpers the originals use (cmCachedPrefixEnds / cmSkyPrefixEnds): one source of truth.
// Returns true for the identity (A = 1, B = 0 exactly).
bool cmPrefixAffine(CameraTransport air, CameraTransport combined, bool identity, out vec3 A, out vec3 B)
{
    if (identity) { A = vec3(1.0); B = vec3(0.0); return true; }
    if (any(lessThan(air.T, vec3(1e-3)))) { A = combined.T; B = combined.L; return false; }
    const vec3 r = (combined.T - air.T) / air.T;
    A = vec3(1.0) + r;
    B = (combined.L - air.L) - r * air.L;
    return false;
}
// cmCachedSkyPrefix's endpoints (the finite own-origin prefix over the haze range): true when
// they leave the raw sky unchanged.
bool cmCachedPrefixEnds(vec3 O, vec3 V, out CameraTransport air, out CameraTransport combined)
{
    combined = cmFiniteWithAir(O, V, 0.0, ssr.haze_mode.w, 0.0, air);
    return combined.heightTau == 0.0 && all(equal(combined.L, air.L)) && all(equal(combined.T, air.T));
}
void cmCachedSkyPrefixAffine(vec3 O, vec3 V, out vec3 A, out vec3 B)
{
    CameraTransport air, combined;
    const bool identity = cmCachedPrefixEnds(O, V, air, combined);
    cmPrefixAffine(air, combined, identity, A, B);
}
vec3 cmCaptureSky(vec3 O,vec3 V)
{
    CameraTransport air;
    const float end=ssr.haze_mode.w;
    const CameraTransport nearField=cmFiniteWithAir(O,V,0.0,end,0.0,air);
    if(nearField.heightTau==0.0 && all(equal(nearField.L,air.L)) && all(equal(nearField.T,air.T)))
        return cmMissSky(O,V);
    if(any(lessThan(air.T,vec3(1e-3))))
        return nearField.L+nearField.T*cmMissSky(O+V*end,V);
    const vec3 raw=cmMissSky(O,V);
    return raw+(nearField.L-air.L)+(nearField.T-air.T)*((raw-air.L)/air.T);
}
// Cached background approximation for a secondary raster view. It retains
// the shared cached boundary sky; only its finite prefix uses this origin.
vec3 cmCachedSkyPrefix(vec3 raw,vec3 O,vec3 V)
{
    CameraTransport air,combined;
    if(cmCachedPrefixEnds(O,V,air,combined)) return raw;
    // Avoid an ill-conditioned inverse without regenerating a boundary per pixel.
    if(any(lessThan(air.T,vec3(1e-3)))) return combined.L+combined.T*raw;
    return raw+(combined.L-air.L)+(combined.T-air.T)*((raw-air.L)/air.T);
}
float cmLog1p(float x)
{
    return abs(x)<1e-3 ? x*(1.0-x*0.5+x*x/3.0-x*x*x*0.25) : log(1.0+x);
}
float cmExpm1(float x)
{
    return abs(x)<1e-3 ? x*(1.0+x*0.5+x*x/6.0+x*x*x/24.0) : exp(x)-1.0;
}
// One reserved boundary at D/4 has zero artistic optical depth in EVERY
// column. Both intervals are logarithmic VIEW DEPTH. The start plane curves
// per column so its Euclidean distance is exactly the resolved artistic start.
// Trilinear neighbours at/before that normalized boundary therefore contain
// exactly zero height extinction/source, including oblique frustum corners.
float cmDepthMapping(float u,float factor,float start,float range,float n)
{
    if(u<=0.0) return 0.0;
    if(u>=1.0) return range;
    const float boundary=clamp(start*factor,0.0,range);
    if(u==0.25) return boundary;
    if(u<=0.25) return n*cmExpm1((u*4.0)*cmLog1p(boundary/n));
    return boundary+n*cmExpm1(((u-0.25)/0.75)*cmLog1p((range-boundary)/n));
}
float cmSliceMapping(float depth,float factor,float start,float range,float n)
{
    if(depth<=0.0) return 0.0;
    if(depth>=range) return 1.0;
    const float boundary=clamp(start*factor,0.0,range);
    if(depth<=boundary && boundary>0.0)
        return min(0.25,0.25*cmLog1p(depth/n)/cmLog1p(boundary/n));
    return 0.25+0.75*cmLog1p(max(depth-boundary,0.0)/n)/max(cmLog1p((range-boundary)/n),1e-30);
}
float cmDepth(float u,CameraMediumView view,float factor)
{
    return cmDepthMapping(u,factor,view.mapping.x,view.grid.w,view.slice.x);
}
float cmSlice(float depth,CameraMediumView view,float factor)
{
    return cmSliceMapping(depth,factor,view.mapping.x,view.grid.w,view.slice.x);
}
void cmRay(vec2 uv, uint eye, out vec3 O, out vec3 V)
{
    const CameraMediumView v=ssr.medium[eye];
    const vec2 ndc=uv*2.0-1.0;
    const vec4 p=v.inv_vp*vec4(ndc,0.5,1.0);
    if(abs(p.w)<1e-7) { O=v.eye.xyz;V=v.forward.xyz;return; }
    const vec3 P=v.eye.xyz+p.xyz/p.w;
    V=v.forward.w>0.5 ? v.forward.xyz : normalize(P-v.eye.xyz);
    O=v.forward.w>0.5 ? P-V*dot(P-v.eye.xyz,V) : v.eye.xyz;
}
// g_cm_at_far_end: the caller placed P AT the grid's far end by construction (cmSkyPrefix): no
// analytic tail past it. Its recomputed depth lands within rounding of grid.w -- above it for
// about half the pixels -- and the tail was a full 8-slab march (cmFinite) over a ~1e-4 m
// interval: the sky pass's main cost (Non-RT perf). False everywhere else.
bool g_cm_at_far_end = false;
CameraTransport cmAtRay(vec2 uv, vec3 O, vec3 V, float distance, uint eye)
{
#ifdef CLEAN_ABL_MEDIUM_AT   // (spv_attrib.py measuring stub)
    return cmIdentity();
#endif
    const CameraMediumView v=ssr.medium[eye];
    const float factor=v.forward.w>0.5 ? 1.0 : max(dot(V,v.forward.xyz),1e-5);
    const float depth=distance*factor;
    if(depth<=0.0) return cmIdentity();
    float c=cmSlice(min(depth,v.grid.w),v,factor)*v.grid.z-1.0;
    // #963: a texel holds the transport to its slab's FAR end, and the trilinear read blends two
    // by the point's GEOMETRIC progress through the slab. The water mist hugs the water: in a
    // far (long) slab its whole optical depth sits at the slab's low end, so a water surface
    // (where the slab's integration was cut) read only (progress) of it and land over the shore
    // read mist that lies under the terrain -- a sawtooth at every slice boundary, concentric
    // bands around the camera from above. Blend by the OPTICAL progress instead (the slab's height
    // optical depth reached at the point over its whole): the water reads its full slab, land
    // reads none of the mist below it, a homogeneous slab keeps its geometric blend. Only while
    // the mist is on and the slab reaches down into it (two analytic column integrals via one
    // non-unrolled loop, no extra SPIR-V clone).
    float progress=-1.0;
#ifndef CLEAN_CLOUD_COMP_FAST_TAIL
    const float slab=floor(max(c+1.0,0.0));
    if(depth<v.grid.w && (ssr.water_mist[0].w>0.0 || ssr.water_mist[3].z>0.0))
    {
        const float quarter=floor(v.grid.z*0.25);
        float near0=slab>0.0 ? cmDepth(slab/v.grid.z,v,factor)/factor : 0.0;
        float far0=cmDepth((slab+1.0)/v.grid.z,v,factor)/factor;
        if(slab<=quarter) near0=min(near0,v.mapping.x);
        if(slab+1.0<=quarter) far0=min(far0,v.mapping.x);
        if(min(O.z+V.z*near0,O.z+V.z*far0)<=ssr.water_mist[3].y && far0>near0)
        {
            const float pr=cmSlabOpticalProgress(O,V,near0,far0,distance);
            if(pr>=0.0)
            {
                progress=pr;
                if(c>=0.0) c=slab-1.0+progress;
            }
        }
    }
#endif
    if(distance<=v.mapping.x) c=min(c,v.grid.z*0.25-1.0);
    const vec3 coord=vec3(uv,(max(c,0.0)+0.5)/v.grid.z);
    const vec4 transportT=textureLod(uMediumT[eye],coord,0.0);
    CameraTransport t=CameraTransport(textureLod(uMediumL[eye],coord,0.0).rgb,transportT.rgb,transportT.a);
    if(c<0.0)
    {
        const float first=cmDepth(1.0/v.grid.z,v,factor);
        const float f=progress>=0.0 ? progress : clamp(depth/max(first,1e-7),0.0,1.0);
        t.L*=f;t.T=mix(vec3(1.0),t.T,f);t.heightTau*=f;
    }
    if(!g_cm_at_far_end && depth>v.grid.w)
    {
        const float begin=v.grid.w/factor;
        const float used=t.heightTau;
#ifdef CLEAN_CLOUD_COMP_FAST_TAIL
        // Distant cloud composite: 3 tail slabs (vs 8) cuts 4K overcast tail cost ~2.5x.
        const CameraTransport tail=cmFiniteCombined(O,V,begin,distance,used,3u);
#else
        const CameraTransport tail=cmTail(O,V,begin,distance,used);
#endif
        t.L+=t.T*tail.L;t.T*=tail.T;t.heightTau=tail.heightTau;
    }
    return t;
}
CameraTransport cmAt(vec3 P, uint eye)
{
#ifdef CLEAN_ABL_MEDIUM_AT   // (spv_attrib.py measuring stub)
    return cmIdentity();
#endif
    const CameraMediumView v=ssr.medium[eye];
    const vec4 clip=v.vp*vec4(P-v.eye.xyz,1.0);
    if(clip.w<=0.0 || any(isnan(P)) || any(isinf(P))) return cmIdentity();
    const vec2 uv=clamp(clip.xy/max(abs(clip.w),1e-7)*0.5+0.5,0.0,1.0);
    vec3 O,V;cmRay(uv,eye,O,V);
    return cmAtRay(uv,O,V,max(dot(P-O,V),0.0),eye);
}
// Transmittance-only version of cmAt (no uMediumL tap, no cmLight/in-scattering in tail).
vec3 cmTransmittanceAt(vec3 P, uint eye)
{
#ifdef CLEAN_ABL_MEDIUM_AT
    return vec3(1.0);
#endif
    const CameraMediumView v=ssr.medium[eye];
    const vec4 clip=v.vp*vec4(P-v.eye.xyz,1.0);
    if(clip.w<=0.0 || any(isnan(P)) || any(isinf(P))) return vec3(1.0);
    const vec2 uv=clamp(clip.xy/max(abs(clip.w),1e-7)*0.5+0.5,0.0,1.0);
    vec3 O,V;cmRay(uv,eye,O,V);
    const float distance=max(dot(P-O,V),0.0);
    const float factor=v.forward.w>0.5 ? 1.0 : max(dot(V,v.forward.xyz),1e-5);
    const float depth=distance*factor;
    if(depth<=0.0) return vec3(1.0);
    float c=cmSlice(min(depth,v.grid.w),v,factor)*v.grid.z-1.0;
    float progress=-1.0;
#ifndef CLEAN_MEDIUM_APPLY_FAST_HORIZON
    const float slab=floor(max(c+1.0,0.0));
    if(depth<v.grid.w && (ssr.water_mist[0].w>0.0 || ssr.water_mist[3].z>0.0))
    {
        const float quarter=floor(v.grid.z*0.25);
        float near0=slab>0.0 ? cmDepth(slab/v.grid.z,v,factor)/factor : 0.0;
        float far0=cmDepth((slab+1.0)/v.grid.z,v,factor)/factor;
        if(slab<=quarter) near0=min(near0,v.mapping.x);
        if(slab+1.0<=quarter) far0=min(far0,v.mapping.x);
        if(min(O.z+V.z*near0,O.z+V.z*far0)<=ssr.water_mist[3].y && far0>near0)
        {
            const float pr=cmSlabOpticalProgress(O,V,near0,far0,distance);
            if(pr>=0.0)
            {
                progress=pr;
                if(c>=0.0) c=slab-1.0+progress;
            }
        }
    }
#endif
    if(distance<=v.mapping.x) c=min(c,v.grid.z*0.25-1.0);
    const vec3 coord=vec3(uv,(max(c,0.0)+0.5)/v.grid.z);
    const vec4 transportT=textureLod(uMediumT[eye],coord,0.0);
    vec3 T=transportT.rgb;
    float heightTau=transportT.a;
    if(c<0.0)
    {
        const float first=cmDepth(1.0/v.grid.z,v,factor);
        const float f=progress>=0.0 ? progress : clamp(depth/max(first,1e-7),0.0,1.0);
        T=mix(vec3(1.0),T,f);
        heightTau*=f;
    }
    if(!g_cm_at_far_end && depth>v.grid.w)
    {
        const float begin=v.grid.w/factor;
#ifdef CLEAN_MEDIUM_APPLY_FAST_HORIZON
        // Far distance-fade horizon sea target only: 2 slabs (instead of 8) cuts a second full
        // cmTransmittanceTail clone out of clean_medium_apply.comp's VGPR budget.
        T*=cmTransmittanceFinite(O,V,begin,distance,heightTau,2u);
#else
        T*=cmTransmittanceTail(O,V,begin,distance,heightTau);
#endif
    }
    return T;
}
vec3 cmApply(vec3 color,CameraTransport t) { return color*t.T+t.L; }
vec3 cmRemove(vec3 color,CameraTransport t,vec3 fallback)
{
    return any(lessThan(t.T,vec3(1e-3))) ? fallback : max(color-t.L,vec3(0.0))/t.T;
}
// Main-view surface medium helpers: when RenderVKSoftHorizonFog is on, compress in-scattered
// sky/haze/rain radiance through physkyRolloff and weather sky darkening to match clean_sky.frag.
vec3 cmSurfaceL(vec3 L)
{
    if (!softHorizonFogOn()) return L;
    const float wxDark = 1.0 - clamp(ssr.weather[9].w, 0.0, 0.9);
    return physkyRolloff(L) * wxDark;
}
vec3 cmApplySurface(vec3 color,CameraTransport t) { return color*t.T+cmSurfaceL(t.L); }
vec3 cmRemoveSurface(vec3 color,CameraTransport t,vec3 fallback)
{
    return any(lessThan(t.T,vec3(1e-3))) ? fallback : max(color-cmSurfaceL(t.L),vec3(0.0))/t.T;
}
// cmSkyPrefix's endpoints: the air-only and the combined transport to the eye grid's far end along
// V (the froxel grid inside the frustum, the analytic eight slabs outside it); true when they
// leave the raw sky unchanged.
bool cmSkyPrefixEnds(vec3 O,vec3 V,uint eye,out CameraTransport air,out CameraTransport combined)
{
    const CameraMediumView view=ssr.medium[eye];
    const float forward=dot(V,view.forward.xyz);
    const float factor=view.forward.w>0.5 ? 1.0 : forward;
    const float end=factor>1e-5 ? view.grid.w/factor : view.grid.w;
    const vec3 P=O+V*end;
    const vec4 clip=view.vp*vec4(P-view.eye.xyz,1.0);
    const vec2 uv=clip.xy/max(abs(clip.w),1e-7)*0.5+0.5;
    if(factor<=1e-5 || clip.w<=0.0 || any(lessThan(uv,vec2(0.0))) || any(greaterThan(uv,vec2(1.0))))
        combined=cmFiniteWithAir(O,V,0.0,end,0.0,air);
    else
    {
        air=CameraTransport(textureLod(uMediumAirL[eye],uv,0.0).rgb,textureLod(uMediumAirT[eye],uv,0.0).rgb,0.0);
        g_cm_at_far_end=true;   // (P is the grid's far end: no tail)
        combined=cmAt(P,eye);
        g_cm_at_far_end=false;
    }
    return combined.heightTau==0.0 && (view.misc.w<0.5 ||
       (all(equal(combined.L,air.L)) && all(equal(combined.T,air.T))));
}
void cmSkyPrefixAffine(vec3 O,vec3 V,uint eye,out vec3 A,out vec3 B)
{
    CameraTransport air,combined;
    const bool identity=cmSkyPrefixEnds(O,V,eye,air,combined);
    cmPrefixAffine(air,combined,identity,A,B);
}
// Raw sky already contains physical air. Replace only its finite air prefix.
vec3 cmSkyPrefix(vec3 raw,vec3 O,vec3 V,uint eye)
{
    CameraTransport air,combined;
    if(cmSkyPrefixEnds(O,V,eye,air,combined)) return raw;
    if(any(lessThan(air.T,vec3(1e-3))))
        return combined.L+combined.T*raw; // cached-background conditioning approximation
    // Delta form is algebraically the same prefix replacement and returns raw
    // bit-for-bit when the combined and air-only endpoints coincide.
    return raw+(combined.L-air.L)+(combined.T-air.T)*((raw-air.L)/air.T);
}
#endif
