/**
 * @file llcleanmissskyvk.cpp
 * @brief THE MISS-SKY TABLE (#1713): the RT / GI / capture misses' sky by direction x altitude.
 *
 * WHY: a ray that leaves the scene -- an RT reflection's or a GI bounce's miss (clean_rt_shade.glsl
 * rtShadeRawSky, clean_deferred_light.comp rtrRawSky / giShadeMiss) and the probe captures' boundary sky
 * (clean_medium.glsl cmCaptureSky) -- saw cmBoundarySky: the physical air marched from the ray's origin to
 * the sky boundary, 32 slabs of the medium, both lights' transmittance and multiple scattering. ~4-6k
 * SPIR-V words per inlined call, up to six calls per module: 235k words over 18 modules (2026-11-25), and
 * per ray at run time. That march depends only on the origin's altitude and the ray's direction; every
 * other input is the frame's (the physical sky's parameters and tables, the sun and the moon, the water
 * height). So clean_miss_sky_lut.comp tabulates it -- 256 x 192 directions (world azimuth x sqrt elevation,
 * the horizon on a texel edge) x 24 altitudes above the water (k^2.5: 0, 1.6, 9, 25 ... 4096 m),
 * RGBA16F, 9 MB -- and every consumer reads it with one trilinear tap (cmMissSky, linear in altitude
 * between two layers). CPU parity: scripts/check/test_miss_sky_lut.py.
 *
 * WHEN: recordMissSky, right after the physical sky's tables (physSkyRecord) in the frame-info block of
 * every recording, before any reader; only when one of its inputs changed (mMissSkyKey: the physical
 * sky's parameter block without the viewer's height, the moon's direction and light, the camera medium's
 * on switch and the water height). Under a running day cycle the sun moves every frame and so does the
 * key: then it is a per-frame bake (GPU timer c_miss_sky).
 */

#include "linden_common.h"

#include "llcleanmissskyvk.h"
#include "llcleanrenderervk.h"
#include "vk_descpool.h"
#include "vk_pipeline.h"
#include "vk_world_shaders_spv.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
VkShaderModule missSkyModule(VkDevice dev, const uint32_t* code, size_t bytes, const char* name)
{
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes;
    ci.pCode = code;
    VkShaderModule m = VK_NULL_HANDLE;
    if (vkCreateShaderModule(dev, &ci, nullptr, &m) != VK_SUCCESS) return VK_NULL_HANDLE;
    vkNoteShaderModule(m, code, bytes, name);
    return m;
}

void missSkyBarrier(VkCommandBuffer cmd, VkImage image, VkPipelineStageFlags2 ss, VkAccessFlags2 sa,
                    VkPipelineStageFlags2 ds, VkAccessFlags2 da)
{
    VkImageMemoryBarrier2 ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    ib.srcStageMask = ss; ib.srcAccessMask = sa; ib.dstStageMask = ds; ib.dstAccessMask = da;
    ib.oldLayout = ib.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    ib.image = image;
    ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &ib;
    vkCmdPipelineBarrier2(cmd, &d);
}
} // namespace

namespace
{
// Sub-texel deadband constants (verified against the 256 x 192 LUT in scripts/check/test_miss_sky_lut.py).
constexpr uint32_t kMissSkyLutH = 192u;            // matches LLCleanRendererVK::kMissSkyH (asserted in recordMissSky)
constexpr float kMissSkyDirMinFrac = 0.5f;         // fraction of the finest horizon elevation texel (~0.00977 deg -> ~0.0049 deg)
constexpr float kMissSkyDirLocalFrac = 0.05f;      // fraction of the local elevation texel away from the horizon
constexpr float kMissSkyDirMaxRad = 0.0013962634f; // 0.08 deg (< 0.057 of one 1.40625 deg azimuth texel)
constexpr float kMissSkyScalarRelEps = 0.002f;     // 0.2% relative (~2 FP16 ULPs; below table parity error & GI/RT JND)
constexpr float kMissSkyCoeffAbsEps = 1.0e-6f;     // Rayleigh / Mie scattering & extinction (~4e-3 .. 3.3e-2 / km)
constexpr float kMissSkyColorAbsEps = 1.0e-4f;     // linear sun / ambient illuminance & artist tints
constexpr float kMissSkyMoonAbsEps = 1.0e-5f;      // physical-night moon light intensity

inline bool missSkyScalarNear(float x, float y, float absEps, float relEps)
{
    const float d = std::fabs(x - y);
    const float s = std::max(std::fabs(x), std::fabs(y));
    return d <= absEps + relEps * s;
}

inline bool missSkyDirNear(const float* u, const float* v)
{
    const float eps = vkMissSkyDirEpsRad(u[2], v[2]);
    // Use chord length |u - v| = 2 sin(theta / 2) rather than dot(u, v) < cos(eps):
    // 1 - cos(8.5e-5) = 3.6e-9 underflows float32 precision, whereas chord keeps full precision.
    const float chord = 2.0f * std::sin(0.5f * eps);
    const float dx = u[0] - v[0], dy = u[1] - v[1], dz = u[2] - v[2];
    return (dx * dx + dy * dy + dz * dz) <= chord * chord;
}
} // namespace

float vkMissSkyDirEpsRad(float zA, float zB)
{
    constexpr float kHalfPi = 1.5707963267948966f;
    constexpr float kHalfH = 0.5f * static_cast<float>(kMissSkyLutH);   // 96
    // Elevation mapping: |e(y)| = (pi/2) * y^2 with y in [0, 1] over H/2 texels -> finest texel at horizon is (pi/2) / (H/2)^2.
    constexpr float kMinTexel = kHalfPi / (kHalfH * kHalfH);
    constexpr float kMinEps = kMissSkyDirMinFrac * kMinTexel;
    const float absZ = std::min(std::fabs(zA), std::fabs(zB));
    const float absEl = std::asin(std::clamp(absZ, 0.0f, 1.0f));
    const float localTexel = (2.0f * kHalfPi / kHalfH) * std::sqrt(absEl / kHalfPi);
    return std::clamp(kMissSkyDirLocalFrac * localTexel, kMinEps, kMissSkyDirMaxRad);
}

bool vkMissSkyKeyMatches(const float* a, const float* b)
{
    if (!a || !b) return false;
    for (int i = 0; i < 38; ++i)
        if (!std::isfinite(a[i]) || !std::isfinite(b[i])) return false;

    // 1. Discrete / structural parameters: exact equality (immediate rebuild on any switch, teleport,
    //    water-level / altitude-offset edit, or physical-atmosphere constant change).
    if (a[19] != b[19] ||   // physky[4][3]: mode (0 off, 1 sun, 2 sun + physical-night moon)
        a[36] != b[36] ||   // haze_mode[0]: camera medium on/off
        a[37] != b[37] ||   // haze_mode[2]: water height (m)
        a[27] != b[27] ||   // physky[6][3]: RenderVKSkyAltitudeOffset (m)
        a[3]  != b[3]  ||   // physky[0][3]: planet bottom radius (km)
        a[7]  != b[7]  ||   // physky[1][3]: planet top radius (km)
        a[11] != b[11] ||   // physky[2][3]: Mie g
        a[15] != b[15] ||   // physky[3][3]: viewer height slot (always 0)
        a[23] != b[23] ||   // physky[5][3]: -1 / kRayleighH
        a[24] != b[24] ||   // physky[6][0]: -1 / mie_h
        a[25] != b[25] ||   // physky[6][1]: ground albedo
        a[26] != b[26])     // physky[6][2]: highlight knee
        return false;

    // 2. Unit light directions: elevation-aware sub-texel angular deadband.
    if (!missSkyDirNear(&a[16], &b[16])) return false;   // sun (primary light) direction
    if (a[19] > 1.5f && !missSkyDirNear(&a[32], &b[32])) return false;   // moon direction (when moon is active)

    // 3. Continuous optical coefficients (Rayleigh scattering, Mie scattering & extinction).
    for (int i = 0; i < 3; ++i)
    {
        if (!missSkyScalarNear(a[i],     b[i],     kMissSkyCoeffAbsEps, kMissSkyScalarRelEps)) return false;
        if (!missSkyScalarNear(a[4 + i], b[4 + i], kMissSkyCoeffAbsEps, kMissSkyScalarRelEps)) return false;
        if (!missSkyScalarNear(a[8 + i], b[8 + i], kMissSkyCoeffAbsEps, kMissSkyScalarRelEps)) return false;
    }
    // 4. Continuous light colors, ambient, artist tints, and moon intensity.
    for (int i = 0; i < 3; ++i)
    {
        if (!missSkyScalarNear(a[12 + i], b[12 + i], kMissSkyColorAbsEps, kMissSkyScalarRelEps)) return false; // sun illuminance
        if (!missSkyScalarNear(a[20 + i], b[20 + i], kMissSkyColorAbsEps, kMissSkyScalarRelEps)) return false; // ambient
        if (!missSkyScalarNear(a[28 + i], b[28 + i], kMissSkyColorAbsEps, kMissSkyScalarRelEps)) return false; // blue horizon tint
    }
    if (!missSkyScalarNear(a[31], b[31], kMissSkyColorAbsEps, kMissSkyScalarRelEps)) return false; // haze horizon tint
    if (a[19] > 1.5f && !missSkyScalarNear(a[35], b[35], kMissSkyMoonAbsEps, kMissSkyScalarRelEps)) return false; // moon light
    return true;
}

// Init (after draw set 0 exists, right after initSkyPrefix, before any consumer module is built): the
// table (GENERAL for good, cleared to 0 until the first bake), its sampler (u repeat, v / w clamp), draw
// set 0 binding 74 and the bake's set. A refused allocation (#697) leaves the WindLight sky (physSkyFill /
// mCameraMediumReady require mMissSky.image; binding 74 stays unwritten, PARTIALLY_BOUND and never read).
void LLCleanRendererVK::initMissSky()
{
    if (!mCtx || !mDsetDraw0 || mMissSkySampler) return;
    VkDevice dev = mCtx->device();
    {
        VkMemScope memcat(VKMEM_TARGET);
        mMissSky = mCtx->createImage3D(kMissSkyW, kMissSkyH, kMissSkyLayers, VK_FORMAT_R16G16B16A16_SFLOAT,
                                       VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    }
    if (!mMissSky.image)
    {
        LL_WARNS("Vulkan") << "VKMissSky: the miss-sky table was refused (VRAM): the WindLight sky stays" << LL_ENDL;
        return;
    }
    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;   // (azimuth wraps)
    sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_CHECK(vkCreateSampler(dev, &sci, nullptr, &mMissSkySampler));
    const VkImage img = mMissSky.image;
    mCtx->submitImmediate([img](VkCommandBuffer c)
    {
        VkImageMemoryBarrier2 ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        ib.dstStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT; ib.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        ib.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; ib.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        ib.image = img; ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &ib;
        vkCmdPipelineBarrier2(c, &d);
        VkClearColorValue v{};
        const VkImageSubresourceRange r{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(c, img, VK_IMAGE_LAYOUT_GENERAL, &v, 1, &r);
        ib.srcStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT; ib.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        ib.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        ib.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        ib.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        vkCmdPipelineBarrier2(c, &d);
    });
    VkDescriptorSetLayoutBinding b{};
    b.binding = 0; b.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; b.descriptorCount = 1;
    b.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = 1; li.pBindings = &b;
    VK_CHECK(vkdCreateSetLayout(dev, &li, &mDslMissSky, "mDslMissSky"));
    VK_CHECK(mMissSkyPool.create(dev, "miss sky table", {{mDslMissSky, 1}}));
    VK_CHECK(mMissSkyPool.allocate(mDslMissSky, &mDsetMissSky));
    VkDescriptorImageInfo si{VK_NULL_HANDLE, mMissSky.view, VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = mDsetMissSky; w.dstBinding = 0; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; w.pImageInfo = &si;
    vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
    VkDescriptorImageInfo di{mMissSkySampler, mMissSky.view, VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet wd{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    wd.dstSet = mDsetDraw0; wd.dstBinding = 74; wd.descriptorCount = 1;
    wd.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; wd.pImageInfo = &di;
    vkUpdateDescriptorSets(dev, 1, &wd, 0, nullptr);

    const VkDescriptorSetLayout sets[2] = {mDslDraw0, mDslMissSky};
    VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pli.setLayoutCount = 2; pli.pSetLayouts = sets;
    VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mMissSkyLayout, "mMissSkyLayout"));
    VkShaderModule sm = missSkyModule(dev, kWorldMissSkyLutSpv, kWorldMissSkyLutSpv_bytes, "MissSkyLut");
    if (sm)
    {
        createComputePipelineInto(dev, sm, mMissSkyLayout, 0, nullptr, &mMissSkyPipe, "mMissSkyPipe");
        destroyShaderModuleDeferred(dev, sm, nullptr);
    }
    mMissSkyValid = false;
}

// Right after physSkyRecord (the frame info and the physical sky's tables are this recording's): the
// bake, when its inputs changed. WAR on the earlier readers, the dispatch (x y = the directions, z = the
// altitude layers), then the table -> every reader (the RT / GI computes, the capture FS).
void LLCleanRendererVK::recordMissSky(VkCommandBuffer cmd, const VKSSRInfo& si)
{
    if (!mMissSky.image || !mMissSkyPipe || !mDsetMissSky || !mPkMediumValid) return;
    // (clean_atmos_common.glsl cmOn: the physical sky with the camera medium; off, no reader takes the table)
    if (!(si.physky[4][3] > 0.5f) || !(si.haze_mode[0] > 0.5f)) return;
    float key[kMissSkyKeyFloats] = {};
    std::memcpy(key, si.physky, sizeof(si.physky));
    key[3 * 4 + 3] = 0.f;   // (the viewer's height: the sky-view table's, not the march's)
    if (si.physky[4][3] > 1.5f)
    {
        // Normalize the moon direction so angular deadband chord comparison sees unit vectors.
        const float mx = si.atmos[11 * 4 + 0], my = si.atmos[11 * 4 + 1], mz = si.atmos[11 * 4 + 2];
        const float ml = std::sqrt(mx * mx + my * my + mz * mz);
        if (ml > 1e-6f) { key[32] = mx / ml; key[33] = my / ml; key[34] = mz / ml; }
    }
    key[35] = si.night[0][0];   // the moon's light
    key[36] = si.haze_mode[0];
    key[37] = si.haze_mode[2];  // the water height (the march's cut; the layers' base)
    static_assert(kMissSkyKeyFloats >= 38, "the miss-sky key");
    static_assert(kMissSkyLutH == kMissSkyH, "deadband matches table elevation resolution");
    if (mMissSkyValid && vkMissSkyKeyMatches(key, mMissSkyKey)) return;

    missSkyBarrier(cmd, mMissSky.image,
                   VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_NONE,
                   VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mMissSkyPipe);
    const VkDescriptorSet sets[2] = {mDsetDraw0, mDsetMissSky};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mMissSkyLayout, 0, 2, sets, 0, nullptr);
    gpuPass(cmd, "c_miss_sky", [&] { vkCmdDispatch(cmd, (kMissSkyW + 7) / 8, (kMissSkyH + 7) / 8, kMissSkyLayers); });
    missSkyBarrier(cmd, mMissSky.image,
                   VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                   VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                   VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    gpuSubMark(cmd, "c_miss_sky");
    std::memcpy(mMissSkyKey, key, sizeof(key));
    mMissSkyValid = true;
    if (!mMissSkyLogged)
    {
        mMissSkyLogged = true;
        LL_INFOS("Vulkan") << "VKMissSky: miss-sky table " << kMissSkyW << "x" << kMissSkyH << "x" << kMissSkyLayers
                           << " RGBA16F baked on change: the RT / GI / capture misses read it" << LL_ENDL;
    }
}

void LLCleanRendererVK::destroyMissSky()
{
    if (!mCtx) return;
    VkDevice dev = mCtx->device();
    if (mMissSkyPipe) { vkDestroyPipeline(dev, mMissSkyPipe, nullptr); mMissSkyPipe = VK_NULL_HANDLE; }
    if (mMissSkyLayout) { vkDestroyPipelineLayout(dev, mMissSkyLayout, nullptr); mMissSkyLayout = VK_NULL_HANDLE; }
    mMissSkyPool.destroy();
    mDsetMissSky = VK_NULL_HANDLE;
    if (mDslMissSky) { vkdDestroySetLayout(dev, mDslMissSky); mDslMissSky = VK_NULL_HANDLE; }
    if (mMissSkySampler) { vkDestroySampler(dev, mMissSkySampler, nullptr); mMissSkySampler = VK_NULL_HANDLE; }
    if (mMissSky.image) mCtx->destroyImage(mMissSky);
    mMissSky = GpuImage{};
    mMissSkyValid = false;
}
