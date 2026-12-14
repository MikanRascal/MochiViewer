/**
 * @file llcleanskyprefixvk.cpp
 * @brief THE SKY-PREFIX LUT (#1713 A3-A5): the camera medium's sky prefix by direction, baked per frame.
 *
 * WHY: skyColor() under the physical sky is the Hillaire sky-view table (uPkSkyView, already a LUT) with
 * the camera medium's FINITE AIR PREFIX replaced on top (clean_medium.glsl cmSkyPrefix for the main
 * view's eye, cmCachedSkyPrefix for the planar mirror's): the froxel grid inside the frustum, an
 * eight-slab analytic march (cmFiniteWithAir: per slab the medium, transmittance, multiple
 * scattering, water mist and weather) outside it -- inlined at every skyColor() of the sky, water,
 * capture water, both particle FS and the medium apply: ~110-155k SPIR-V words of each (2026-11-25
 * ablation; the sky pass 3.8 ms at 4K on a 7900 XTX). The prefix is an affine map of the raw sky
 * (cmPrefixAffine) whose (A, B) depends only on the direction for a fixed origin, so one small
 * compute per frame tabulates it and every consumer reads two taps:
 *   recordSkyPrefixMirror  after the frame-info upload (beside the physical sky's tables), while a
 *                          planar mirror is captured: layers 8 / 9 from the mirror's camera;
 *   recordSkyPrefixEyes    in beginPass1 right after the medium grid's join, before the sky pass,
 *                          the medium apply, the water and the particles: layers 2k / 2k + 1 per view.
 * Probe captures keep their per-face path (cmCaptureSky in clean_probe_sky.frag and the capture
 * builds: the origin is each probe's, and the prefix depends on xy -- mist fields, weather -- not
 * only on altitude). The RT / GI miss shading's cmBoundarySky is a different sky (physical air
 * only, from the hit) and is untouched.
 */

#include "linden_common.h"

#include "llcleanrenderervk.h"
#include "llcleanskyprefixvk.h"
#include "vk_descpool.h"
#include "vk_pipeline.h"
#include "vk_world_shaders_spv.h"

#include <algorithm>
#include <cstring>

namespace
{
VkShaderModule skyPrefixModule(VkDevice dev, const uint32_t* code, size_t bytes, const char* name)
{
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes;
    ci.pCode = code;
    VkShaderModule m = VK_NULL_HANDLE;
    if (vkCreateShaderModule(dev, &ci, nullptr, &m) != VK_SUCCESS) return VK_NULL_HANDLE;
    vkNoteShaderModule(m, code, bytes, name);
    return m;
}

const VKSkyPrefixSpv kSkyPrefixModules[SPM_COUNT] = {
    {kWorldSkyFragSpv, kWorldSkyFragSpv_bytes, "kWorldSkyFragSpv", "SkyFrag"},
    {kWorldSkyMirrorFragSpv, kWorldSkyMirrorFragSpv_bytes, "kWorldSkyMirrorFragSpv", "SkyMirrorFrag"},
    {kWorldWaterFragSpv, kWorldWaterFragSpv_bytes, "kWorldWaterFragSpv", "WaterFrag"},
    {kWorldWaterCapFragSpv, kWorldWaterCapFragSpv_bytes, "kWorldWaterCapFragSpv", "WaterCapFrag"},
    {kWorldPartFragSpv, kWorldPartFragSpv_bytes, "kWorldPartFragSpv", "PartFrag"},
    {kWorldPartFragLitSpv, kWorldPartFragLitSpv_bytes, "kWorldPartFragLitSpv", "PartFragLit"},
    {kWorldMediumApplySpv, kWorldMediumApplySpv_bytes, "kWorldMediumApplySpv", "MediumApply"},
};

void skyPrefixBarrier(VkCommandBuffer cmd, VkImage image, VkPipelineStageFlags2 ss, VkAccessFlags2 sa,
                      VkPipelineStageFlags2 ds, VkAccessFlags2 da, bool uploadRaw)
{
    VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    // (the bake reads the frame info this recording just uploaded, and the medium grid's storage writes)
    mb.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_CLEAR_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_UNIFORM_READ_BIT | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
    VkImageMemoryBarrier2 ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    ib.srcStageMask = ss; ib.srcAccessMask = sa; ib.dstStageMask = ds; ib.dstAccessMask = da;
    ib.oldLayout = ib.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    ib.image = image;
    ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS};
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = uploadRaw ? 1u : 0u; d.pMemoryBarriers = &mb;
    d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &ib;
    vkCmdPipelineBarrier2(cmd, &d);
}
} // namespace

VKSkyPrefixSpv vkSkyPrefixSpv(VKSkyPrefixModule m)
{
    return kSkyPrefixModules[m < SPM_COUNT ? m : SPM_SKY];
}

bool vkSkyPrefixSpvByName(const char* name, const uint32_t*& code, size_t& bytes)
{
    if (!name) return false;
    for (const auto& s : kSkyPrefixModules)
        if (std::strcmp(name, s.name) == 0) { code = s.code; bytes = s.bytes; return true; }
    return false;
}

// Init (after draw set 0 exists, beside initSkyLut / physSkyInit): the table (GENERAL for good,
// every layer pair cleared to the identity A = 1, B = 0, so a frame whose bake could not run reads
// the raw sky), its sampler (u repeat, v clamp), draw set 0 binding 73 and the bake's set. A
// refused allocation (#697) leaves the WindLight sky (physSkyFill / mCameraMediumReady require
// mSkyPrefix.image; binding 73 stays unwritten, PARTIALLY_BOUND and never read).
void LLCleanRendererVK::initSkyPrefix()
{
    static_assert(kSkyPrefixLayers == 2u * (kMaxViews + 1u), "a layer pair per view + the mirror's");
    if (!mCtx || !mDsetDraw0 || mSkyPrefixSampler) return;
    VkDevice dev = mCtx->device();
    {
        VkMemScope memcat(VKMEM_TARGET);
        mSkyPrefix = mCtx->createImageLayers(kSkyPrefixW, kSkyPrefixH, kSkyPrefixLayers, 1, VK_FORMAT_R16G16B16A16_SFLOAT,
                                             VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                             VK_IMAGE_ASPECT_COLOR_BIT, false, VK_IMAGE_VIEW_TYPE_2D_ARRAY);
    }
    if (!mSkyPrefix.image)
    {
        LL_WARNS("Vulkan") << "VKSkyPrefix: the sky-prefix table was refused (VRAM): the WindLight sky stays" << LL_ENDL;
        return;
    }
    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;   // (azimuth wraps)
    sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_CHECK(vkCreateSampler(dev, &sci, nullptr, &mSkyPrefixSampler));
    const VkImage img = mSkyPrefix.image;
    mCtx->submitImmediate([img](VkCommandBuffer c)
    {
        VkImageMemoryBarrier2 ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        ib.dstStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT; ib.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        ib.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; ib.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        ib.image = img; ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS};
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &ib;
        vkCmdPipelineBarrier2(c, &d);
        for (uint32_t layer = 0; layer < kSkyPrefixLayers; ++layer)
        {
            VkClearColorValue v{};
            const float k = (layer & 1u) ? 0.f : 1.f;   // A layers 1, B layers 0
            v.float32[0] = v.float32[1] = v.float32[2] = k; v.float32[3] = 1.f;
            const VkImageSubresourceRange r{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, layer, 1};
            vkCmdClearColorImage(c, img, VK_IMAGE_LAYOUT_GENERAL, &v, 1, &r);
        }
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
    VK_CHECK(vkdCreateSetLayout(dev, &li, &mDslSkyPrefix, "mDslSkyPrefix"));
    VK_CHECK(mSkyPrefixPool.create(dev, "sky prefix LUT", {{mDslSkyPrefix, 1}}));
    VK_CHECK(mSkyPrefixPool.allocate(mDslSkyPrefix, &mDsetSkyPrefix));
    VkDescriptorImageInfo si{VK_NULL_HANDLE, mSkyPrefix.view, VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = mDsetSkyPrefix; w.dstBinding = 0; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; w.pImageInfo = &si;
    vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
    VkDescriptorImageInfo di{mSkyPrefixSampler, mSkyPrefix.view, VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet wd{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    wd.dstSet = mDsetDraw0; wd.dstBinding = 73; wd.descriptorCount = 1;
    wd.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; wd.pImageInfo = &di;
    vkUpdateDescriptorSets(dev, 1, &wd, 0, nullptr);

    const VkDescriptorSetLayout sets[2] = {mDslDraw0, mDslSkyPrefix};
    VkPushConstantRange pr{VK_SHADER_STAGE_COMPUTE_BIT, 0, 4 * sizeof(float)};
    VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pli.setLayoutCount = 2; pli.pSetLayouts = sets;
    pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pr;
    VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mSkyPrefixLayout, "mSkyPrefixLayout"));
    VkShaderModule sm = skyPrefixModule(dev, kWorldSkyPrefixLutSpv, kWorldSkyPrefixLutSpv_bytes, "SkyPrefixLut");
    if (sm)
    {
        createComputePipelineInto(dev, sm, mSkyPrefixLayout, 0, nullptr, &mSkyPrefixPipe, "mSkyPrefixPipe");
        destroyShaderModuleDeferred(dev, sm, nullptr);
    }
}

// One bake: WAR on the earlier readers (this frame's or the last frames' FS / compute samples) and
// RAW on the frame-info upload / the medium grid, the dispatch, then the table -> every reader.
void LLCleanRendererVK::dispatchSkyPrefix(VkCommandBuffer cmd, const float origin[4], uint32_t views, const char* timer)
{
    skyPrefixBarrier(cmd, mSkyPrefix.image,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_NONE,
                     VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, true);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mSkyPrefixPipe);
    const VkDescriptorSet sets[2] = {mDsetDraw0, mDsetSkyPrefix};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mSkyPrefixLayout, 0, 2, sets, 0, nullptr);
    vkCmdPushConstants(cmd, mSkyPrefixLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, 4 * sizeof(float), origin);
    gpuPass(cmd, timer, [&] { vkCmdDispatch(cmd, (kSkyPrefixW + 7) / 8, (kSkyPrefixH + 7) / 8, views); });
    skyPrefixBarrier(cmd, mSkyPrefix.image,
                     VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                     VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, false);
    gpuSubMark(cmd, timer);
    if (!mSkyPrefixLogged)
    {
        mSkyPrefixLogged = true;
        LL_INFOS("Vulkan") << "VKSkyPrefix: sky-prefix table " << kSkyPrefixW << "x" << kSkyPrefixH << "x" << kSkyPrefixLayers
                           << " RGBA16F baked per frame: the sky / water / particle / medium-apply prefix reads it" << LL_ENDL;
    }
}

// After the frame-info upload and the physical sky's tables (the mirror capture is recorded before
// pass 1): the mirror's layer pair, from its camera, while a planar mirror is captured under the
// camera medium. Nothing else reads layers 8 / 9 (clean_sky.frag's mirror mode).
void LLCleanRendererVK::recordSkyPrefixMirror(VkCommandBuffer cmd)
{
    if (!mSkyPrefixPipe || !mDsetSkyPrefix || !mCameraMediumReady || !mMirrorOn) return;
    const float origin[4] = {mMirrorCam[0], mMirrorCam[1], mMirrorCam[2], 1.f};
    dispatchSkyPrefix(cmd, origin, 1u, "c_sky_prefix_mirror");
}

// In beginPass1, right after the medium grid's join (its froxels and air endpoints are this
// frame's): every view's layer pair (z = the views). Once per recording (mSkyPrefixEyesDone,
// cleared with the frame-info upload).
void LLCleanRendererVK::recordSkyPrefixEyes(VkCommandBuffer cmd)
{
    if (mSkyPrefixEyesDone || !mSkyPrefixPipe || !mDsetSkyPrefix || !mCameraMediumReady) return;
    mSkyPrefixEyesDone = true;
    const float origin[4] = {0.f, 0.f, 0.f, 0.f};
    dispatchSkyPrefix(cmd, origin, std::max<uint32_t>(1u, std::min<uint32_t>(mViewCount, kMaxViews)), "c_sky_prefix");
}

void LLCleanRendererVK::destroySkyPrefix()
{
    if (!mCtx) return;
    VkDevice dev = mCtx->device();
    if (mSkyPrefixPipe) { vkDestroyPipeline(dev, mSkyPrefixPipe, nullptr); mSkyPrefixPipe = VK_NULL_HANDLE; }
    if (mSkyPrefixLayout) { vkDestroyPipelineLayout(dev, mSkyPrefixLayout, nullptr); mSkyPrefixLayout = VK_NULL_HANDLE; }
    mSkyPrefixPool.destroy();
    mDsetSkyPrefix = VK_NULL_HANDLE;
    if (mDslSkyPrefix) { vkdDestroySetLayout(dev, mDslSkyPrefix); mDslSkyPrefix = VK_NULL_HANDLE; }
    if (mSkyPrefixSampler) { vkDestroySampler(dev, mSkyPrefixSampler, nullptr); mSkyPrefixSampler = VK_NULL_HANDLE; }
    if (mSkyPrefix.image) mCtx->destroyImage(mSkyPrefix);
    mSkyPrefix = GpuImage{};
}
