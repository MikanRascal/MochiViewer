/**
 * @file llcleanalphamboitvk.cpp
 * @brief Moment-based order-independent transparency (RenderVKAlphaMBOIT): see llcleanalphamboitvk.h,
 *        clean_mboit.glsl, clean_mb_cutoff.frag and clean_mb_resolve.frag.
 */
#include "linden_common.h"

#include "llcleanalphamboitvk.h"
#include "llcleanpipeneeds.h"
#include "vk_world_shaders_spv.h"

#include "llerror.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <vector>

namespace
{
double mbClock()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

VkShaderModule mbModule(VkDevice dev, const uint32_t* code, size_t bytes, const char* name)
{
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes;
    ci.pCode = code;
    VkShaderModule m = VK_NULL_HANDLE;
    VK_CHECK(vkCreateShaderModule(dev, &ci, nullptr, &m));
    vkNoteShaderModule(m, code, bytes, name);
    return m;
}

VkBufferMemoryBarrier2 mbBufBarrier(VkBuffer buf, VkDeviceSize offset, VkDeviceSize size,
                                    VkPipelineStageFlags2 src, VkAccessFlags2 srcA,
                                    VkPipelineStageFlags2 dst, VkAccessFlags2 dstA)
{
    VkBufferMemoryBarrier2 b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
    b.srcStageMask = src; b.srcAccessMask = srcA;
    b.dstStageMask = dst; b.dstAccessMask = dstA;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.buffer = buf; b.offset = offset; b.size = size;
    return b;
}

VkImageMemoryBarrier2 mbImgBarrier(VkImage img, VkImageAspectFlags aspect,
                                   VkImageLayout oldL, VkImageLayout newL,
                                   VkPipelineStageFlags2 src, VkAccessFlags2 srcA,
                                   VkPipelineStageFlags2 dst, VkAccessFlags2 dstA)
{
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = src; b.srcAccessMask = srcA;
    b.dstStageMask = dst; b.dstAccessMask = dstA;
    b.oldLayout = oldL; b.newLayout = newL;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = {aspect, 0, 1, 0, 1};
    return b;
}

void mbSubmitBarriers(VkCommandBuffer cmd,
                      const VkBufferMemoryBarrier2* bbs, uint32_t nb,
                      const VkImageMemoryBarrier2* ibs, uint32_t ni)
{
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.bufferMemoryBarrierCount = nb; d.pBufferMemoryBarriers = bbs;
    d.imageMemoryBarrierCount = ni;  d.pImageMemoryBarriers = ibs;
    vkCmdPipelineBarrier2(cmd, &d);
}

constexpr VkPipelineStageFlags2 kDepthStages = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
} // namespace

namespace
{
const char* const kPipeName[LLCleanAlphaMBOITVK::P_COUNT] = {"MBOIT moments", "MBOIT moments (worn)", "MBOIT moments (rigged)", "MBOIT moments depth",
                                                              "MBOIT tile scan", "MBOIT cutoff", "MBOIT cutoff (half)", "MBOIT resolve"};
}

bool LLCleanAlphaMBOITVK::pipelinesPending() const
{
    for (const PipelineJobSlot& j : mSlot) if (j.pending()) return true;
    return false;
}

void LLCleanAlphaMBOITVK::cancelJobs()
{
    for (PipelineJobSlot& j : mSlot) if (j.job) pipelineJobCancel(j.job);
}

bool LLCleanAlphaMBOITVK::ensurePipelines(const Build& b)
{
    if (!b.ctx || !b.statDesc[0].layout) return false;
    VkDevice dev = b.ctx->device();
    // NEVER BLOCKS: each pipeline is its own background job; a finished one only logs (poll never waits).
    for (uint32_t i = 0; i < P_COUNT; ++i)
        if (mSlot[i].poll())
            LL_INFOS("VKAlphaMBOIT") << kPipeName[i] << ": " << (mStage[i] ? "compiled" : "FAILED") << " in "
                                     << (S32)((mbClock() - mSince[i]) * 1000.0) << " ms wall (background)" << LL_ENDL;
    if (mInRound && !pipelinesPending())
    {
        // The round is done: install it whole (the frame keeps the sorted path -- or the previous set -- until
        // then). The ray-query twin is optional (the plain full tier shades without it).
        mInRound = false;
        // (#1678: no lit shade of its own -- the split transparency's D shades every MBOIT frame; the rigged moments
        //  are optional: without them the rigged lists stay sorted on the split's D)
        const bool ok = mStage[P_MOMENTS] && mStage[P_MOM_DEPTH] && mStage[P_TILE_SCAN] && mStage[P_CUTOFF] && mStage[P_CUTOFF_HALF] && mStage[P_RESOLVE];
        if (ok)
        {
            if (mReady) destroyPipelines(dev);   // (a key / mode change: the old set may be in flight -- one device wait)
            std::memcpy(mLive, mStage, sizeof(mLive));
            std::memset(mStage, 0, sizeof(mStage));
            mReady = true;
            mBuiltMode = mStageMode;
        }
        else
        {
            destroyStage(dev);
            mRetryBuildAt = mbClock() + 5.0;
        }
        LL_INFOS("VKAlphaMBOIT") << "MBOIT pipelines " << (ok ? "ready" : (mReady ? "FAILED (the previous set stays)" : "FAILED (the sorted path stays; retry in 5 s)"))
                                 << " after " << (S32)((mbClock() - mRoundSince) * 1000.0) << " ms wall"
                                 << (ok && !mLive[P_MOMENTS_RIG] ? "; the rigged moments failed (rigged alpha stays sorted)" : "") << LL_ENDL;
    }
    const bool modeReady = mReady && mBuiltMode == b.mode;
    if (pipelinesPending() || mbClock() < mRetryBuildAt) return modeReady;
    const bool fmtChanged = mBuiltFormats[0] != b.hdrFormat || mBuiltFormats[1] != b.glowFormat
                         || mBuiltFormats[2] != b.reactFormat || mBuiltFormats[3] != b.depthFormat;
    const bool sameSel = mWantMode == b.mode;
    if (mBuiltKey == b.specKey && !fmtChanged && sameSel) return modeReady;
    if (mReady && !fmtChanged && b.generic && sameSel) { mBuiltKey = b.specKey; return modeReady; }
    if (fmtChanged && mReady) destroyPipelines(dev);
    if (fmtChanged && mSide[0].depth.image)
    {   // (the cutoff depth takes the scene depth's format)
        vkDeviceWaitIdle(dev);
        freeTargets();
    }
    mCtx = b.ctx;
    bool setDirty = false;
    if (!mDsl)
    {
        setDirty = true;
        // 12-knot 1D transmittance LUT (RGBA32UI, mandatory Vulkan 1.0 color + sampled format).
        mNearFnFormat = kNearFnFormat;
        auto canLin = [&](VkFormat fmt)
        {
            VkFormatProperties p{};
            vkGetPhysicalDeviceFormatProperties(b.ctx->physicalDevice(), fmt, &p);
            return (p.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) != 0;
        };
        mLinFilterOk = canLin(kMomAFormat) && canLin(kMomB1Format) && canLin(kMomB2Format);
        VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
        sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        VK_CHECK(vkCreateSampler(dev, &sci, nullptr, &mLinSampler));
        sci.magFilter = sci.minFilter = VK_FILTER_NEAREST;
        VK_CHECK(vkCreateSampler(dev, &sci, nullptr, &mNearSampler));
        // 0/1 moments or slices 0-7 (COMBINED_IMAGE_SAMPLER linear), 2-4 shade sums (SAMPLED_IMAGE),
        // 5 params (VS+FS), 6 nearest layer / 8 half-res cutoff / 13 split front depth (COMBINED_IMAGE_SAMPLER nearest),
        // 7 precomputed LUT / 10-11 AVBOIT slices 8-15 / 12 AVBOIT bounds (SAMPLED_IMAGE),
        // 9 active tile SSBO (VS), 14 AVBOIT bounds output (STORAGE_IMAGE, P_MOM_DEPTH).
        VkDescriptorSetLayoutBinding sb[15]{};
        for (uint32_t i = 0; i < 15u; ++i)
        {
            sb[i].binding = i;
            if (i == 5u)
            {
                sb[i].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                sb[i].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
            }
            else if (i == 9u)
            {
                sb[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                sb[i].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
            }
            else if (i == 14u)
            {
                sb[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
                sb[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            }
            else if (i == 0u || i == 1u || i == 6u || i == 8u || i == 13u)
            {
                sb[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                sb[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            }
            else
            {
                sb[i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
                sb[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            }
            sb[i].descriptorCount = 1;
        }
        VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        lci.bindingCount = 15; lci.pBindings = sb;
        VK_CHECK(vkdCreateSetLayout(dev, &lci, &mDsl, "mDslAlphaMBOIT"));
        VK_CHECK(mPool.create(dev, "alphamboit", {{mDsl, kSlots}}));
        for (uint32_t s = 0; s < kSlots; ++s)
            VKD_ALLOC_SOFT(mPool.allocate(mDsl, &mSide[s].dset), { destroy(dev); return false; });
    }
    if (!mScanDsl)
    {
        setDirty = true;
        VkDescriptorSetLayoutBinding sb[3]{};
        sb[0].binding = 0; sb[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; sb[0].descriptorCount = 1;
        sb[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        sb[1].binding = 1; sb[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; sb[1].descriptorCount = 1;
        sb[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        sb[2].binding = 2; sb[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; sb[2].descriptorCount = 1;
        sb[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        lci.bindingCount = 3; lci.pBindings = sb;
        VK_CHECK(vkdCreateSetLayout(dev, &lci, &mScanDsl, "mDslAlphaMBOITScan"));
        VkPushConstantRange spr{VK_SHADER_STAGE_COMPUTE_BIT, 0, 28u};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 1; pli.pSetLayouts = &mScanDsl;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &spr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mScanLayout, "mAlphaMBOITScanLayout"));
        VK_CHECK(mScanPool.create(dev, "alphamboit-scan", {{mScanDsl, kSlots}}));
        for (uint32_t s = 0; s < kSlots; ++s)
            VKD_ALLOC_SOFT(mScanPool.allocate(mScanDsl, &mSide[s].scanSet), { destroy(dev); return false; });
    }
    if (!mParams.buffer)
    {
        if (!setDirty) vkDeviceWaitIdle(dev);
        setDirty = true;
        mParams = mCtx->createBuffer(sizeof(Params), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (!mParams.buffer) { mRetryBuildAt = mbClock() + 5.0; return false; }
    }
    if (!mAvDummy.image)
    {
        if (!setDirty) vkDeviceWaitIdle(dev);
        setDirty = true;
        mAvDummy = mCtx->createImage2D(1u, 1u, kAvBoundsFormat,
                                       VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                       VK_IMAGE_ASPECT_COLOR_BIT);
        if (!mAvDummy.image) { mRetryBuildAt = mbClock() + 5.0; return false; }
        mCtx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mAvDummy.image, "mboitAvDummy");
        mAvDummyFresh = true;
    }
    if (!mLayout)
    {
        const VkDescriptorSetLayout sets[3] = {b.dslDraw0, b.dslDraw1, mDsl};
        VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, b.pushBytes};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 3; pli.pSetLayouts = sets;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mLayout, "mAlphaMBOITLayout"));
    }
    if (setDirty) writeSet();

    // ---- a new round: one job per pipeline ----
    const uint32_t bm = (b.mode == 2u || b.mode == 3u) ? b.mode : 1u;
    // Append kSpecMbMode (constant_id = 24) so the compiler dead-strips unused reconstruction branches.
    std::vector<VkSpecializationMapEntry> mbSpecEntries;
    std::vector<uint8_t> mbSpecData;
    VkSpecializationInfo mbSpecInfo{};
    {
        if (b.spec && b.spec->mapEntryCount)
        {
            mbSpecEntries.assign(b.spec->pMapEntries, b.spec->pMapEntries + b.spec->mapEntryCount);
            const uint8_t* p = static_cast<const uint8_t*>(b.spec->pData);
            mbSpecData.assign(p, p + b.spec->dataSize);
        }
        const uint32_t off = (uint32_t)mbSpecData.size();
        mbSpecData.resize(off + sizeof(uint32_t));
        std::memcpy(mbSpecData.data() + off, &bm, sizeof(uint32_t));
        mbSpecEntries.push_back({24u, off, sizeof(uint32_t)});
        mbSpecInfo.mapEntryCount = (uint32_t)mbSpecEntries.size();
        mbSpecInfo.pMapEntries = mbSpecEntries.data();
        mbSpecInfo.dataSize = mbSpecData.size();
        mbSpecInfo.pData = mbSpecData.data();
    }
    const VkSpecializationMapEntry mbOnlyEntry{24u, 0u, sizeof(uint32_t)};
    const VkSpecializationInfo mbOnlySpec{1u, &mbOnlyEntry, sizeof(uint32_t), &bm};
    auto job = [&](uint32_t i, const auto& fill)
    {
        mSince[i] = mbClock();
        {
            PipelineBatchScope batchScope(dev);   // (modules are made per job: each batch destroys its own)
            fill();
            PipelineJobOpts o;
            o.prio = VKPIPE_PRIO_USER;
            o.gate = false;
            o.what = kPipeName[i];
            o.family = llpipeneeds::FAM_MBOIT;
            mSlot[i].start(pipelineBatchFlushAsync(dev, o));
        }
        LL_INFOS("VKAlphaMBOIT") << kPipeName[i] << ": " << (mSlot[i].pending() ? "compile started (background)" : "refused / nothing queued")
                                 << LL_ENDL;
    };
    auto mod = [&](const uint32_t* code, size_t bytes, const char* name) { return mbModule(dev, code, bytes, name); };
    auto drop = [&](VkShaderModule m) { if (m) destroyShaderModuleDeferred(dev, m, nullptr); };
    mInRound = true;
    mRoundSince = mbClock();
    mStageMode = bm;
    // Pass 1 for one list kind: the static alpha state (vertex input, dynamic raster state) and the world-only VS,
    // or (#1678, avatar alpha) the rigged alpha state and the rigged VS; the moments FS, two additive float targets
    // + the nearest layer's warped depth (MIN); no depth attachment (the FS tests the scene depth).
    const bool rigOk = b.rigDesc.layout != VK_NULL_HANDLE && !b.rigDesc.bindings.empty();
    auto moments = [&](uint32_t pi, bool rig, bool wornAv)
    {
      job(pi, [&, pi, rig, wornAv]()
      {
        VkShaderModule vs = rig ? mod(kWorldRiggedVertMbMomentsSpv, kWorldRiggedVertMbMomentsSpv_bytes, "kWorldRiggedVertMbMomentsSpv")
                          : wornAv ? mod(kWorldVertNormalSpv, kWorldVertNormalSpv_bytes, "kWorldVertNormalSpv")
                                   : mod(kWorldVertMbWorldSpv, kWorldVertMbWorldSpv_bytes, "VertMbWorld");
        VkShaderModule fs = bm == 3u
            ? mod(kWorldFragAvboitMomentsSpv, kWorldFragAvboitMomentsSpv_bytes, "FragAvboitMoments")
            : mod(kWorldFragMbMomentsSpv, kWorldFragMbMomentsSpv_bytes, "FragMbMoments");
        GraphicsPipelineDesc d = rig ? b.rigDesc : b.statDesc[0];
        d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = &mbSpecInfo;
        d.views = 1; d.depthFormat = b.depthFormat; d.depthTest = true; d.depthWrite = false;
        d.depthCompare = VK_COMPARE_OP_LESS_OR_EQUAL; d.reverseZ = true;
        d.cullMode = VK_CULL_MODE_NONE; d.blend = false; d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
        d.dynamicShadingRate = false; d.fsrAttachment = false;
        if (bm == 3u)
        {
            d.mrtCount = 5;
            d.mrtFormats[0] = kAvSliceFormat;
            d.mrtFormats[1] = kAvSliceFormat;
            d.mrtFormats[2] = kAvSliceFormat;
            d.mrtFormats[3] = kAvSliceFormat;
            d.mrtFormats[4] = kNearFormat;
            d.addMrt = true;
            d.minMrtMask = 1u << 4;
        }
        else
        {
            d.mrtCount = 3;
            d.mrtFormats[0] = kMomAFormat;
            d.mrtFormats[1] = bm == 2u ? kMomB2Format : kMomB1Format;
            d.mrtFormats[2] = kNearFormat;
            d.addMrt = true;
            d.minMrtMask = 1u << 2;
        }
        createGraphicsPipelineInto(dev, d, &mStage[pi], kPipeName[pi]);
        drop(vs); drop(fs);
      });
    };
    moments(P_MOMENTS, false, false);
    moments(P_MOMENTS_AV, false, true);
    if (rigOk) moments(P_MOMENTS_RIG, true, false);
    job(P_MOM_DEPTH, [&]()
    {
        // Conservative opaque depth bound at moment resolution (reversed-Z pushed back by #731 tolerance)
        // so P_MOMENTS / P_MOMENTS_RIG reject occluded transparent fragments in hardware early-Z.
        VkShaderModule vs = mod(kWorldMbFullscreenVertSpv, kWorldMbFullscreenVertSpv_bytes, "MbFullscreenVert");
        VkShaderModule fs = mod(kWorldMbMomDepthFragSpv, kWorldMbMomDepthFragSpv_bytes, "MbMomDepthFrag");
        GraphicsPipelineDesc d;
        d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = &mbOnlySpec;
        d.noColor = true;
        d.depthFormat = b.depthFormat; d.depthTest = true; d.depthWrite = true;
        d.depthCompare = VK_COMPARE_OP_ALWAYS; d.cullMode = VK_CULL_MODE_NONE;
        createGraphicsPipelineInto(dev, d, &mStage[P_MOM_DEPTH], kPipeName[P_MOM_DEPTH]);
        drop(vs); drop(fs);
    });
    job(P_TILE_SCAN, [&]()
    {
        // Active-tile scan: scans uMbMomB per 16x16 render tile (10x10 moment window when half-res) and
        // builds the packed active-tile list + VkDrawIndirectCommand for P_CUTOFF_HALF / P_CUTOFF / P_RESOLVE.
        VkShaderModule cs = mod(kWorldMbTileScanSpv, kWorldMbTileScanSpv_bytes, "MbTileScan");
        createComputePipelineInto(dev, cs, mScanLayout, 0, nullptr, &mStage[P_TILE_SCAN], kPipeName[P_TILE_SCAN]);
        drop(cs);
    });
    job(P_CUTOFF, [&]()
    {
        // Pass 2: active-tile quads into cutoff depth (compare ALWAYS, write on) + precomputed near fraction Fn (render res).
        VkShaderModule vs = mod(kWorldMbTileVertSpv, kWorldMbTileVertSpv_bytes, "MbTileVert");
        VkShaderModule fs = mod(kWorldMbCutoffFragSpv, kWorldMbCutoffFragSpv_bytes, "MbCutoffFrag");
        GraphicsPipelineDesc d;
        d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = &mbOnlySpec;
        d.noColor = false; d.colorFormat = mNearFnFormat;
        d.depthFormat = b.depthFormat; d.depthTest = true; d.depthWrite = true;
        d.depthCompare = VK_COMPARE_OP_ALWAYS; d.cullMode = VK_CULL_MODE_NONE;
        createGraphicsPipelineInto(dev, d, &mStage[P_CUTOFF], kPipeName[P_CUTOFF]);
        drop(vs); drop(fs);
    });
    job(P_CUTOFF_HALF, [&]()
    {
        // Pass 2a (half-res MBOIT): active 8x8 moment-tile quads precomputing per-moment-texel conservative cutoff ONCE.
        VkShaderModule vs = mod(kWorldMbTileHalfVertSpv, kWorldMbTileHalfVertSpv_bytes, "MbTileHalfVert");
        VkShaderModule fs = mod(kWorldMbCutoffHalfFragSpv, kWorldMbCutoffHalfFragSpv_bytes, "MbCutoffHalfFrag");
        GraphicsPipelineDesc d;
        d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = &mbOnlySpec;
        d.noColor = false; d.colorFormat = kHalfCutFormat;
        d.depthFormat = VK_FORMAT_UNDEFINED; d.depthTest = false; d.depthWrite = false;
        d.cullMode = VK_CULL_MODE_NONE;
        createGraphicsPipelineInto(dev, d, &mStage[P_CUTOFF_HALF], kPipeName[P_CUTOFF_HALF]);
        drop(vs); drop(fs);
    });
    job(P_RESOLVE, [&]()
    {
        // Resolve: inside pass 2 -- active-tile quads: dst * revealage + value (ONE / SRC_ALPHA), glow likewise,
        // coverage MAX into the reactive mask (R).
        VkShaderModule vs = mod(kWorldMbTileVertSpv, kWorldMbTileVertSpv_bytes, "MbTileVert");
        VkShaderModule fs = mod(kWorldMbResolveFragSpv, kWorldMbResolveFragSpv_bytes, "MbResolveFrag");
        GraphicsPipelineDesc d;
        d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = &mbOnlySpec;
        d.colorFormat = b.hdrFormat; d.glowFormat = b.glowFormat;
        d.reactFormat = b.reactFormat; d.reactWriteMask = VK_COLOR_COMPONENT_R_BIT;
        d.depthFormat = b.depthFormat; d.depthTest = false; d.depthWrite = false;
        d.customBlend = true; d.srcColor = VK_BLEND_FACTOR_ONE; d.dstColor = VK_BLEND_FACTOR_SRC_ALPHA;
        d.cullMode = VK_CULL_MODE_NONE;
        d.fsrAttachment = b.statDesc[0].fsrAttachment;
        createGraphicsPipelineInto(dev, d, &mStage[P_RESOLVE], kPipeName[P_RESOLVE]);
        drop(vs); drop(fs);
    });
    mWantMode = b.mode;
    mBuiltKey = b.specKey;
    mBuiltFormats[0] = b.hdrFormat; mBuiltFormats[1] = b.glowFormat;
    mBuiltFormats[2] = b.reactFormat; mBuiltFormats[3] = b.depthFormat;
    mDepthFormat = b.depthFormat;
    LL_INFOS("VKAlphaMBOIT") << "MBOIT pipelines (" << (bm == 3u ? "AVBOIT 16-slice" : (bm == 2u ? "6 power moments" : "4 power moments"))
                             << (rigOk ? ", + the rigged lists' moments" : "") << "; the shade is the split transparency's): "
                             << (6 + (rigOk ? 1 : 0))
                             << " background jobs; the " << (mReady ? "previous set" : "sorted path") << " until all land" << LL_ENDL;
    return modeReady;
}

bool LLCleanAlphaMBOITVK::ensureTargets(VkDeviceContext* ctx, uint32_t mode, uint32_t rw, uint32_t rh, bool half,
                                        VkImageView frontDepthView, bool wantDual)
{
    if (!ctx || !mSide[0].dset || !mSide[0].scanSet || !mParams.buffer || !mAvDummy.image || mDepthFormat == VK_FORMAT_UNDEFINED || rw < 2u || rh < 2u) return false;
    if (mode != 2u && mode != 3u) mode = 1u;
    const uint32_t mw = half ? (rw + 1u) / 2u : rw, mh = half ? (rh + 1u) / 2u : rh;
    const uint32_t tx = (rw + 15u) / 16u, ty = (rh + 15u) / 16u;
    const VkImageUsageFlags u = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    const VkFormat momAFmt = mode == 3u ? kAvSliceFormat : kMomAFormat;
    const VkFormat momBFmt = mode == 3u ? kAvSliceFormat : (mode == 2u ? kMomB2Format : kMomB1Format);
    const VkDeviceSize tileBytes = 16ull + (VkDeviceSize)tx * ty * sizeof(uint32_t);
    auto allocSlot = [&](SideTargets& s, uint32_t idx) -> bool
    {
        static const char* const kSlotNames[kSlots][9] = {
            {"mboitMomentsA", "mboitMomentsB", "mboitAvExtC", "mboitAvExtD", "mboitNear", "mboitNearFn", "mboitHalfCut", "mboitCutoffDepth", "mboitActiveTiles"},
            {"mboitMomentsA_post", "mboitMomentsB_post", "mboitAvExtC_post", "mboitAvExtD_post", "mboitNear_post", "mboitNearFn_post", "mboitHalfCut_post", "mboitCutoffDepth_post", "mboitActiveTiles_post"},
        };
        const char* const* nm = kSlotNames[idx];
        s.momA = ctx->createImage2D(mw, mh, momAFmt, u, VK_IMAGE_ASPECT_COLOR_BIT);
        if (!s.momA.image) return false;
        ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)s.momA.image, nm[0]);
        s.momB = ctx->createImage2D(mw, mh, momBFmt, u, VK_IMAGE_ASPECT_COLOR_BIT);
        if (!s.momB.image) return false;
        ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)s.momB.image, nm[1]);
        if (mode == 3u)
        {
            s.avExtC = ctx->createImage2D(mw, mh, kAvSliceFormat, u, VK_IMAGE_ASPECT_COLOR_BIT);
            if (!s.avExtC.image) return false;
            ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)s.avExtC.image, nm[2]);
            s.avExtD = ctx->createImage2D(mw, mh, kAvSliceFormat, u, VK_IMAGE_ASPECT_COLOR_BIT);
            if (!s.avExtD.image) return false;
            ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)s.avExtD.image, nm[3]);
        }
        s.nearImg = ctx->createImage2D(mw, mh, kNearFormat, u, VK_IMAGE_ASPECT_COLOR_BIT);
        if (!s.nearImg.image) return false;
        ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)s.nearImg.image, nm[4]);
        s.nearFn = ctx->createImage2D(rw, rh, mNearFnFormat, u, VK_IMAGE_ASPECT_COLOR_BIT);
        if (!s.nearFn.image) return false;
        ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)s.nearFn.image, nm[5]);
        s.halfCut = ctx->createImage2D(half ? mw : 1u, half ? mh : 1u, kHalfCutFormat, u, VK_IMAGE_ASPECT_COLOR_BIT);
        if (!s.halfCut.image) return false;
        ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)s.halfCut.image, nm[6]);
        s.depth = ctx->createImage2D(rw, rh, mDepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        if (!s.depth.image) return false;
        ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)s.depth.image, nm[7]);
        s.tiles = ctx->createBuffer(tileBytes,
                                    VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT
                                        | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                    VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (!s.tiles.buffer) return false;
        ctx->setObjectName(VK_OBJECT_TYPE_BUFFER, (uint64_t)s.tiles.buffer, nm[8]);
        s.fresh = true;
        return true;
    };
    if (mMode == mode && mW == rw && mH == rh && mHalf == half && mSide[0].momA.image && mSide[0].tiles.buffer)
    {
        if (mFrontDepthView != frontDepthView) setFrontDepthView(frontDepthView);
        if (wantDual)
        {
            mDualIdle = 0;
            if (!mDualSlot && mSide[1].dset && mSide[1].scanSet)
            {
                const double now = mbClock();
                if (now >= mRetryAt)
                {
                    vkDeviceWaitIdle(ctx->device());
                    VkMemScope memcat(VKMEM_TARGET);
                    VkDeviceContext::SoftAllocScope soft(ctx);
                    if (allocSlot(mSide[1], 1u))
                    {
                        mDualSlot = true;
                        writeSet();
                        LL_INFOS("VKAlphaMBOIT") << "MBOIT: lazy dual-slot enabled (" << (targetBytes() >> 20) << " MB total)" << LL_ENDL;
                    }
                    else
                    {
                        freeSlotTargets(mSide[1]);
                        mRetryAt = now + 5.0;
                    }
                }
            }
        }
        else if (mDualSlot && ++mDualIdle > 600u)
        {
            vkDeviceWaitIdle(ctx->device());
            freeSlotTargets(mSide[1]);
            mDualSlot = false;
            mCurSlot = 0u;
            mDualIdle = 0;
            LL_INFOS("VKAlphaMBOIT") << "MBOIT: no water split for ~10 s, freed slot 1 (" << (targetBytes() >> 20) << " MB remaining)" << LL_ENDL;
        }
        return true;
    }
    const double now = mbClock();
    if (now < mRetryAt) return false;
    mCtx = ctx;
    vkDeviceWaitIdle(ctx->device());   // the set / images may be in use by frames in flight
    freeTargets();
    bool ok = true;
    bool dualOk = false;
    {
        VkMemScope memcat(VKMEM_TARGET);
        VkDeviceContext::SoftAllocScope soft(ctx);   // out of memory: the sorted path, not a crash
        static const char* const kShadeNames[kShadeTargets] = {"mboitSum", "mboitGlow", "mboitReveal"};
        const VkFormat shadeFmt[kShadeTargets] = {kSumFormat, kSumFormat, kRevealFormat};
        for (uint32_t i = 0; i < kShadeTargets && ok; ++i)
        {
            mShade[i] = ctx->createImage2D(rw, rh, shadeFmt[i], u, VK_IMAGE_ASPECT_COLOR_BIT);
            ok = mShade[i].image != VK_NULL_HANDLE;
            if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mShade[i].image, kShadeNames[i]);
        }
        if (ok)
        {
            mMomDepth = ctx->createImage2D(mw, mh, mDepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
            ok = mMomDepth.image != VK_NULL_HANDLE;
            if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mMomDepth.image, "mboitMomentsDepth");
        }
        if (ok && half)
        {
            // Optional half-res avatar depth bound for P_MOMENTS_RIG early-Z (OOM falls back to mMomDepth).
            mMomAvDepth = ctx->createImage2D(mw, mh, mDepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
            if (mMomAvDepth.image) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mMomAvDepth.image, "mboitMomentsAvDepth");
        }
        if (ok && mode == 3u)
        {
            mAvBounds = ctx->createImage2D(mw, mh, kAvBoundsFormat,
                                           VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
                                           VK_IMAGE_ASPECT_COLOR_BIT);
            ok = mAvBounds.image != VK_NULL_HANDLE;
            if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mAvBounds.image, "mboitAvBounds");
            mAvBoundsFresh = true;
        }
        if (ok)
        {
            mTileOcc = ctx->createImage2D(tx, ty, VK_FORMAT_R32_SFLOAT,
                                          VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                          VK_IMAGE_ASPECT_COLOR_BIT);
            ok = mTileOcc.image != VK_NULL_HANDLE;
            if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mTileOcc.image, "mboitTileOcc");
        }
        if (ok) ok = allocSlot(mSide[0], 0u);
        if (ok && wantDual && mSide[1].dset && mSide[1].scanSet)
        {
            // Optional second moments/cutoff slot for post-water async overlap; allocated lazily when water is in view.
            dualOk = allocSlot(mSide[1], 1u);
            if (!dualOk) freeSlotTargets(mSide[1]);
        }
    }
    if (!ok)
    {
        freeTargets();
        mRetryAt = now + 5.0;
        LL_WARNS("VKAlphaMBOIT") << "MBOIT: target allocation failed (" << rw << "x" << rh << (half ? ", half-resolution moments" : "")
                                 << ", mode " << mode << "); the sorted path, retry in 5 s" << LL_ENDL;
        return false;
    }
    VkPhysicalDeviceProperties pp{};
    vkGetPhysicalDeviceProperties(ctx->physicalDevice(), &pp);
    mUseGeneral = (pp.vendorID == 0x10DEu);
    mMode = mode; mW = rw; mH = rh; mMw = mw; mMh = mh; mTilesX = tx; mTilesY = ty; mHalf = half;
    mDualSlot = dualOk;
    mDualIdle = 0;
    mCurSlot = 0u;
    mShadeFresh = true;
    mTileOccFresh = true;
    mFrontDepthView = frontDepthView;
    writeSet();
    LL_INFOS("VKAlphaMBOIT") << "MBOIT targets: " << (mode == 3u ? "AVBOIT 16-slice" : (mode == 2u ? "6 power moments" : "4 power moments"))
                             << " at " << mw << "x" << mh
                             << (half ? " (half resolution)" : "") << ", render " << rw << "x" << rh
                             << (mDualSlot ? " (dual-slot)" : " (single-slot)") << ": "
                             << (targetBytes() >> 20) << " MB (dedicated, freed when the mode is off)" << LL_ENDL;
    return true;
}

uint64_t LLCleanAlphaMBOITVK::targetBytes() const
{
    if (!mSide[0].momA.image) return 0;
    const uint64_t mpx = (uint64_t)mMw * mMh, px = (uint64_t)mW * mH;
    const uint64_t fnB = 16u;
    const uint64_t tileB = mSide[0].tiles.buffer ? (16u + (uint64_t)mTilesX * mTilesY * 4u) : 0u;
    const uint64_t slots = mDualSlot ? 2u : 1u;
    const uint64_t shared = mpx * ((mMomAvDepth.image ? 8u : 4u) + (mAvBounds.image ? 8u : 0u)) + px * (8u + 8u + 2u)
                          + (mTileOcc.image ? (uint64_t)mTilesX * mTilesY * 4u : 0u);
    const uint64_t momBpp = mMode == 3u ? 32u : (mMode == 2u ? 32u : 24u);
    const uint64_t perSlot = mpx * (momBpp + 4u + (mHalf ? 4u : 0u)) + px * (fnB + 4u) + tileB;
    return shared + perSlot * slots;
}

void LLCleanAlphaMBOITVK::setFrontDepthView(VkImageView view)
{
    if (mFrontDepthView == view) return;
    if (mCtx && mSide[0].dset && mFrontDepthView != VK_NULL_HANDLE)
        vkDeviceWaitIdle(mCtx->device());
    mFrontDepthView = view;
    writeSet();
}

void LLCleanAlphaMBOITVK::writeSet()
{
    if (!mCtx || !mSide[0].dset) return;
    const VkImageLayout rLayout = readLayout();
    const VkDescriptorBufferInfo bi{mParams.buffer, 0, sizeof(Params)};
    for (uint32_t si = 0; si < kSlots; ++si)
    {
        const SideTargets& s = mSide[si];
        if (!s.dset) continue;
        VkDescriptorImageInfo ii[13]{};
        VkDescriptorImageInfo scanImg{};
        VkDescriptorImageInfo occImg{};
        VkDescriptorBufferInfo ti{s.tiles.buffer, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet wr[18]{};
        uint32_t n = 0;
        if (s.momA.image && mShade[0].image)
        {
            const VkImageView views[8] = {
                s.momA.view, s.momB.view,
                mShade[0].view, mShade[1].view, mShade[2].view,
                s.nearImg.view, s.nearFn.view, s.halfCut.view,
            };
            for (uint32_t i = 0; i < 8u; ++i)
            {
                // (binding 5 is the params block: nearImg -> 6, nearFn -> 7, halfCut -> 8)
                const uint32_t dstBind = i < 5u ? i : (i + 1u);
                const bool isCombined = (dstBind == 0u || dstBind == 1u || dstBind == 6u || dstBind == 8u);
                const VkSampler smp = (dstBind == 0u || dstBind == 1u)
                    ? (mLinFilterOk ? mLinSampler : mNearSampler)
                    : (isCombined ? mNearSampler : VK_NULL_HANDLE);
                ii[i] = {smp, views[i], rLayout};
                wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = s.dset; wr[n].dstBinding = dstBind;
                wr[n].descriptorCount = 1;
                wr[n].descriptorType = isCombined ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
                wr[n].pImageInfo = &ii[i];
                ++n;
            }
        }
        if (mAvDummy.image)
        {
            const VkImageView vC = s.avExtC.view ? s.avExtC.view : mAvDummy.view;
            const VkImageView vD = s.avExtD.view ? s.avExtD.view : mAvDummy.view;
            const VkImageView vB = mAvBounds.view ? mAvBounds.view : mAvDummy.view;
            const VkImageView vF = mFrontDepthView ? mFrontDepthView : mAvDummy.view;
            ii[8]  = {VK_NULL_HANDLE, vC, s.avExtC.view ? rLayout : VK_IMAGE_LAYOUT_GENERAL};
            ii[9]  = {VK_NULL_HANDLE, vD, s.avExtD.view ? rLayout : VK_IMAGE_LAYOUT_GENERAL};
            ii[10] = {VK_NULL_HANDLE, vB, VK_IMAGE_LAYOUT_GENERAL};
            ii[11] = {mNearSampler,   vF, mFrontDepthView ? VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL};
            ii[12] = {VK_NULL_HANDLE, vB, VK_IMAGE_LAYOUT_GENERAL};
            const uint32_t avBinds[5] = {10u, 11u, 12u, 13u, 14u};
            const VkDescriptorType avTypes[5] = {
                VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
            };
            for (uint32_t j = 0; j < 5u; ++j)
            {
                wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = s.dset; wr[n].dstBinding = avBinds[j];
                wr[n].descriptorCount = 1; wr[n].descriptorType = avTypes[j]; wr[n].pImageInfo = &ii[8u + j];
                ++n;
            }
        }
        if (mParams.buffer)
        {
            wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = s.dset; wr[n].dstBinding = 5;
            wr[n].descriptorCount = 1; wr[n].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; wr[n].pBufferInfo = &bi;
            ++n;
        }
        if (s.tiles.buffer)
        {
            wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = s.dset; wr[n].dstBinding = 9;
            wr[n].descriptorCount = 1; wr[n].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wr[n].pBufferInfo = &ti;
            ++n;
        }
        if (s.scanSet && s.momB.image && s.nearImg.image && s.tiles.buffer && mTileOcc.image)
        {
            scanImg = {VK_NULL_HANDLE, mMode == 3u ? s.nearImg.view : s.momB.view, rLayout};
            wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = s.scanSet; wr[n].dstBinding = 0;
            wr[n].descriptorCount = 1; wr[n].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; wr[n].pImageInfo = &scanImg;
            ++n;
            wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = s.scanSet; wr[n].dstBinding = 1;
            wr[n].descriptorCount = 1; wr[n].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wr[n].pBufferInfo = &ti;
            ++n;
            occImg = {VK_NULL_HANDLE, mTileOcc.view, VK_IMAGE_LAYOUT_GENERAL};
            wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = s.scanSet; wr[n].dstBinding = 2;
            wr[n].descriptorCount = 1; wr[n].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; wr[n].pImageInfo = &occImg;
            ++n;
        }
        if (n) vkUpdateDescriptorSets(mCtx->device(), n, wr, 0, nullptr);
    }
}

void LLCleanAlphaMBOITVK::writeParams(VkCommandBuffer cmd, const Params& p)
{
    if (!mParams.buffer) return;
    mWarpX = p.warp[0];
    mWarpY = p.warp[1];
    // last frame's uniform reads (VS + FS) -> this update -> this frame's reads (VS + FS)
    const VkBufferMemoryBarrier2 pre = mbBufBarrier(
        mParams.buffer, 0, sizeof(Params),
        VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0,
        VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    mbSubmitBarriers(cmd, &pre, 1, nullptr, 0);
    vkCmdUpdateBuffer(cmd, mParams.buffer, 0, sizeof(Params), &p);
    const VkBufferMemoryBarrier2 post = mbBufBarrier(
        mParams.buffer, 0, sizeof(Params),
        VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_UNIFORM_READ_BIT);
    mbSubmitBarriers(cmd, &post, 1, nullptr, 0);
}

void LLCleanAlphaMBOITVK::bindSet(VkCommandBuffer cmd) const
{
    const VkDescriptorSet ds = mSide[mCurSlot].dset;
    if (!ds) return;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &ds, 0, nullptr);
}

void LLCleanAlphaMBOITVK::recordMomentsDepth(VkCommandBuffer cmd)
{
    if (!mReady || !mLive[P_MOM_DEPTH] || !mMomDepth.image || !mSide[0].dset) return;
    if (mAvDummyFresh && mAvDummy.image)
    {
        const VkImageMemoryBarrier2 dumPre = mbImgBarrier(
            mAvDummy.image, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
            VK_PIPELINE_STAGE_2_NONE, 0,
            VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        mbSubmitBarriers(cmd, nullptr, 0, &dumPre, 1);
        const VkClearColorValue zero{{0.f, 0.f, 0.f, 0.f}};
        const VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, mAvDummy.image, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &rng);
        const VkImageMemoryBarrier2 dumPost = mbImgBarrier(
            mAvDummy.image, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
            VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
            VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
        mbSubmitBarriers(cmd, nullptr, 0, &dumPost, 1);
        mAvDummyFresh = false;
    }
    VkImageMemoryBarrier2 pre[2]{};
    uint32_t nPre = 0;
    pre[nPre++] = mbImgBarrier(
        mMomDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
        kDepthStages, 0,
        kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
    const bool writeBounds = (mMode == 3u && mAvBounds.image != VK_NULL_HANDLE);
    if (writeBounds)
    {
        pre[nPre++] = mbImgBarrier(
            mAvBounds.image, VK_IMAGE_ASPECT_COLOR_BIT,
            mAvBoundsFresh ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
            mAvBoundsFresh ? VK_PIPELINE_STAGE_2_NONE : VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
            mAvBoundsFresh ? 0 : VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
        mAvBoundsFresh = false;
    }
    mbSubmitBarriers(cmd, nullptr, 0, pre, nPre);
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = mMomDepth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mMw, mMh}}; ri.layerCount = 1;
    ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.f, 0.f, (float)mMw, (float)mMh, 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {mMw, mMh}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_MOM_DEPTH]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mSide[0].dset, 0, nullptr);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
    VkImageMemoryBarrier2 post[2]{};
    uint32_t nPost = 0;
    post[nPost++] = mbImgBarrier(
        mMomDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
        kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
    if (writeBounds)
    {
        post[nPost++] = mbImgBarrier(
            mAvBounds.image, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }
    mbSubmitBarriers(cmd, nullptr, 0, post, nPost);
}

void LLCleanAlphaMBOITVK::recordMomentsAvDepth(VkCommandBuffer cmd)
{
    if (!mReady || !mLive[P_MOM_DEPTH] || !mMomAvDepth.image || !mSide[0].dset) return;
    const VkImageMemoryBarrier2 pre = mbImgBarrier(
        mMomAvDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
        kDepthStages, 0,
        kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
    mbSubmitBarriers(cmd, nullptr, 0, &pre, 1);
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = mMomAvDepth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mMw, mMh}}; ri.layerCount = 1;
    ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.f, 0.f, (float)mMw, (float)mMh, 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {mMw, mMh}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_MOM_DEPTH]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mSide[0].dset, 0, nullptr);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
    const VkImageMemoryBarrier2 post = mbImgBarrier(
        mMomAvDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
        kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
    mbSubmitBarriers(cmd, nullptr, 0, &post, 1);
}

void LLCleanAlphaMBOITVK::beginMoments(VkCommandBuffer cmd)
{
    SideTargets& s = mSide[mCurSlot];
    // Transition this slot's moment/slice targets UNDEFINED/GENERAL -> cLayout so LOAD_OP_CLEAR uses fast-clear.
    // On freshly allocated targets also transition remaining sampled targets into rLayout so every bound
    // descriptor holds a valid layout from the first frame (including 1x1 halfCut when !mHalf).
    VkImageMemoryBarrier2 ib[12]{};
    uint32_t ni = 0;
    const VkPipelineStageFlags2 srcS = s.fresh
        ? VK_PIPELINE_STAGE_2_NONE
        : (VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT
           | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
    const VkAccessFlags2 srcA = s.fresh ? 0 : VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    const VkImageLayout cLayout = colorLayout();
    const VkImageLayout rLayout = readLayout();
    const VkImageLayout oldMomLayout = (s.fresh || !mUseGeneral) ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL;
    const bool avMode = (mMode == 3u);
    const uint32_t momCount = avMode ? 5u : 3u;
    const VkImage momImgs[5] = {
        s.momA.image, s.momB.image,
        avMode ? s.avExtC.image : s.nearImg.image,
        avMode ? s.avExtD.image : VK_NULL_HANDLE,
        avMode ? s.nearImg.image : VK_NULL_HANDLE,
    };
    const VkImageView momViews[5] = {
        s.momA.view, s.momB.view,
        avMode ? s.avExtC.view : s.nearImg.view,
        avMode ? s.avExtD.view : VK_NULL_HANDLE,
        avMode ? s.nearImg.view : VK_NULL_HANDLE,
    };
    for (uint32_t i = 0; i < momCount; ++i)
        ib[ni++] = mbImgBarrier(momImgs[i], VK_IMAGE_ASPECT_COLOR_BIT,
                                oldMomLayout, cLayout,
                                srcS, srcA,
                                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
    if (s.fresh)
    {
        const VkImage restSlot[2] = {s.nearFn.image, s.halfCut.image};
        for (VkImage img : restSlot)
            ib[ni++] = mbImgBarrier(img, VK_IMAGE_ASPECT_COLOR_BIT,
                                    VK_IMAGE_LAYOUT_UNDEFINED, rLayout,
                                    VK_PIPELINE_STAGE_2_NONE, 0,
                                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        s.fresh = false;
    }
    if (mShadeFresh)
    {
        for (uint32_t i = 0; i < kShadeTargets; ++i)
            ib[ni++] = mbImgBarrier(mShade[i].image, VK_IMAGE_ASPECT_COLOR_BIT,
                                    VK_IMAGE_LAYOUT_UNDEFINED, rLayout,
                                    VK_PIPELINE_STAGE_2_NONE, 0,
                                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        mShadeFresh = false;
    }
    mbSubmitBarriers(cmd, nullptr, 0, ib, ni);
    // Moments/slices cleared to 0; the nearest layer (last MRT) cleared to 2, beyond [-1, 1] (empty).
    VkRenderingAttachmentInfo ca[5]{};
    for (uint32_t i = 0; i < momCount; ++i)
    {
        const float c = (i + 1u == momCount) ? 2.f : 0.f;
        ca[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        ca[i].imageView = momViews[i];
        ca[i].imageLayout = cLayout;
        ca[i].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        ca[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        ca[i].clearValue.color = {{c, c, c, c}};
    }
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = mMomDepth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; da.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mMw, mMh}}; ri.layerCount = 1;
    ri.colorAttachmentCount = momCount; ri.pColorAttachments = ca;
    ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.f, 0.f, (float)mMw, (float)mMh, 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {mMw, mMh}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
}

void LLCleanAlphaMBOITVK::endMoments(VkCommandBuffer cmd, bool publish)
{
    vkCmdEndRendering(cmd);
    if (!publish) return;
    const SideTargets& s = mSide[mCurSlot];
    const VkImageLayout cLayout = colorLayout();
    const VkImageLayout rLayout = readLayout();
    const bool avMode = (mMode == 3u);
    const uint32_t momCount = avMode ? 5u : 3u;
    const VkImage momImgs[5] = {
        s.momA.image, s.momB.image,
        avMode ? s.avExtC.image : s.nearImg.image,
        avMode ? s.avExtD.image : VK_NULL_HANDLE,
        avMode ? s.nearImg.image : VK_NULL_HANDLE,
    };
    VkImageMemoryBarrier2 ib[5]{};
    for (uint32_t i = 0; i < momCount; ++i)
        ib[i] = mbImgBarrier(momImgs[i], VK_IMAGE_ASPECT_COLOR_BIT,
                             cLayout, rLayout,
                             VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                             VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                             VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    mbSubmitBarriers(cmd, nullptr, 0, ib, momCount);
}

void LLCleanAlphaMBOITVK::resumeMomentsOver(VkCommandBuffer cmd, VkImageView depth, VkImageLayout depthLayout)
{
    const SideTargets& s = mSide[mCurSlot];
    const VkImageLayout cLayout = colorLayout();
    const bool avMode = (mMode == 3u);
    const uint32_t momCount = avMode ? 5u : 3u;
    const VkImage momImgs[5] = {
        s.momA.image, s.momB.image,
        avMode ? s.avExtC.image : s.nearImg.image,
        avMode ? s.avExtD.image : VK_NULL_HANDLE,
        avMode ? s.nearImg.image : VK_NULL_HANDLE,
    };
    const VkImageView momViews[5] = {
        s.momA.view, s.momB.view,
        avMode ? s.avExtC.view : s.nearImg.view,
        avMode ? s.avExtD.view : VK_NULL_HANDLE,
        avMode ? s.nearImg.view : VK_NULL_HANDLE,
    };
    VkImageMemoryBarrier2 ib[5]{};
    for (uint32_t i = 0; i < momCount; ++i)
        ib[i] = mbImgBarrier(momImgs[i], VK_IMAGE_ASPECT_COLOR_BIT,
                             cLayout, cLayout,
                             VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                             VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                             VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
    mbSubmitBarriers(cmd, nullptr, 0, ib, momCount);
    VkRenderingAttachmentInfo ca[5]{};
    for (uint32_t i = 0; i < momCount; ++i)
    {
        ca[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        ca[i].imageView = momViews[i];
        ca[i].imageLayout = cLayout;
        ca[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        ca[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    }
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = depth; da.imageLayout = depthLayout;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; da.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mMw, mMh}}; ri.layerCount = 1;
    ri.colorAttachmentCount = momCount; ri.pColorAttachments = ca;
    ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.f, 0.f, (float)mMw, (float)mMh, 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {mMw, mMh}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
}

void LLCleanAlphaMBOITVK::recordCutoff(VkCommandBuffer cmd)
{
    const SideTargets& s = mSide[mCurSlot];
    if (!mReady || !mLive[P_TILE_SCAN] || !mLive[P_CUTOFF] || !s.depth.image || !s.tiles.buffer || !mTileOcc.image || !s.scanSet || !s.dset) return;
    // Step 1: reset indirect draw command {vertexCount=6, instanceCount=0, firstVertex=0, firstInstance=0}
    // after any previous chain's indirect/VS reads of s.tiles.
    const VkBufferMemoryBarrier2 tilePreUpd = mbBufBarrier(
        s.tiles.buffer, 0, 16u,
        VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
        VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
        VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    mbSubmitBarriers(cmd, &tilePreUpd, 1, nullptr, 0);
    const uint32_t initCmd[4] = {6u, 0u, 0u, 0u};
    vkCmdUpdateBuffer(cmd, s.tiles.buffer, 0, sizeof(initCmd), initCmd);
    const VkBufferMemoryBarrier2 tilePostUpd = mbBufBarrier(
        s.tiles.buffer, 0, VK_WHOLE_SIZE,
        VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT,
        VK_ACCESS_2_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
        VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    const VkImageMemoryBarrier2 occPre = mbImgBarrier(
        mTileOcc.image, VK_IMAGE_ASPECT_COLOR_BIT,
        mTileOccFresh ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
        mTileOccFresh ? VK_PIPELINE_STAGE_2_NONE : (VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT),
        mTileOccFresh ? 0 : VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
        VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    mTileOccFresh = false;
    mbSubmitBarriers(cmd, &tilePostUpd, 1, &occPre, 1);

    // Step 2: 16x16 active-tile scan over uMbMomB -> packed tile coords, instanceCount, and mTileOcc min depth.
    struct ScanPush
    {
        uint32_t mw, mh, mode, halfRes, mergeOcc;
        float    warpX, warpY;
    };
    const ScanPush scanPc{mMw, mMh, mMode, mHalf ? 1u : 0u, mCurSlot != 0u ? 1u : 0u, mWarpX, mWarpY};
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mLive[P_TILE_SCAN]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mScanLayout, 0, 1, &s.scanSet, 0, nullptr);
    vkCmdPushConstants(cmd, mScanLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(scanPc), &scanPc);
    vkCmdDispatch(cmd, mTilesX, mTilesY, 1);

    const VkBufferMemoryBarrier2 tileReady = mbBufBarrier(
        s.tiles.buffer, 0, VK_WHOLE_SIZE,
        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
        VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT,
        VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    const VkImageMemoryBarrier2 occReady = mbImgBarrier(
        mTileOcc.image, VK_IMAGE_ASPECT_COLOR_BIT,
        VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
        VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    const VkImageLayout cLayout = colorLayout();
    const VkImageLayout rLayout = readLayout();
    const VkImageLayout preWriteOld = mUseGeneral ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED;

    if (mHalf && mLive[P_CUTOFF_HALF] && s.halfCut.image)
    {
        // Pass 2a: active 8x8 moment tiles into s.halfCut (fast-cleared to 3.0 = empty).
        const VkImageMemoryBarrier2 preHalf[2] = {
            occReady,
            mbImgBarrier(
                s.halfCut.image, VK_IMAGE_ASPECT_COLOR_BIT,
                preWriteOld, cLayout,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT),
        };
        mbSubmitBarriers(cmd, &tileReady, 1, preHalf, 2);

        VkRenderingAttachmentInfo ha{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        ha.imageView = s.halfCut.view; ha.imageLayout = cLayout;
        ha.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; ha.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        ha.clearValue.color = {{3.f, 3.f, 3.f, 3.f}};
        VkRenderingInfo hri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        hri.renderArea = {{0, 0}, {mMw, mMh}}; hri.layerCount = 1;
        hri.colorAttachmentCount = 1; hri.pColorAttachments = &ha;
        vkCmdBeginRendering(cmd, &hri);
        const VkViewport hvp{0.f, 0.f, (float)mMw, (float)mMh, 0.f, 1.f};
        const VkRect2D hsc{{0, 0}, {mMw, mMh}};
        vkCmdSetViewport(cmd, 0, 1, &hvp);
        vkCmdSetScissor(cmd, 0, 1, &hsc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_CUTOFF_HALF]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &s.dset, 0, nullptr);
        vkCmdDrawIndirect(cmd, s.tiles.buffer, 0, 1, 16u);
        vkCmdEndRendering(cmd);

        const VkImageMemoryBarrier2 preCut[3] = {
            mbImgBarrier(s.halfCut.image, VK_IMAGE_ASPECT_COLOR_BIT,
                         cLayout, rLayout,
                         VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                         VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT),
            mbImgBarrier(s.nearFn.image, VK_IMAGE_ASPECT_COLOR_BIT,
                         preWriteOld, cLayout,
                         VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                         VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                         VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT),
            mbImgBarrier(s.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
                         VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                         kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                         kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT),
        };
        mbSubmitBarriers(cmd, nullptr, 0, preCut, 3);
    }
    else
    {
        const VkImageMemoryBarrier2 preCut[3] = {
            occReady,
            mbImgBarrier(s.nearFn.image, VK_IMAGE_ASPECT_COLOR_BIT,
                         preWriteOld, cLayout,
                         VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                         VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                         VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT),
            mbImgBarrier(s.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
                         VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                         kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                         kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT),
        };
        mbSubmitBarriers(cmd, &tileReady, 1, preCut, 3);
    }

    // Pass 2: active 16x16 render tiles into s.nearFn (uMbNearFn, DONT_CARE on untouched tiles which are never
    // read by P_SHADE/P_RESOLVE) and s.depth (fast-cleared to 1.0 = reversed-Z near plane so Early-Z rejects all
    // fragments in inactive tiles).
    VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = s.nearFn.view; ca.imageLayout = cLayout;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = s.depth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    da.clearValue.depthStencil = {1.f, 0u};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mW, mH}}; ri.layerCount = 1;
    ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca;
    ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.f, 0.f, (float)mW, (float)mH, 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {mW, mH}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_CUTOFF]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &s.dset, 0, nullptr);
    vkCmdDrawIndirect(cmd, s.tiles.buffer, 0, 1, 16u);
    vkCmdEndRendering(cmd);

    // Publish s.nearFn -> rLayout and s.depth -> DEPTH_READ_ONLY_OPTIMAL for P_SHADE.
    // kDepthStages on src covers both LOAD_OP_CLEAR (EARLY_FRAGMENT_TESTS) and gl_FragDepth (LATE_FRAGMENT_TESTS).
    const VkImageMemoryBarrier2 pub[2] = {
        mbImgBarrier(s.nearFn.image, VK_IMAGE_ASPECT_COLOR_BIT,
                     cLayout, rLayout,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT),
        mbImgBarrier(s.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
                     VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
                     kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                     kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT),
    };
    mbSubmitBarriers(cmd, nullptr, 0, pub, 2);
}

void LLCleanAlphaMBOITVK::beginShade(VkCommandBuffer cmd)
{
    const SideTargets& s = mSide[mCurSlot];
    const VkImageLayout cLayout = colorLayout();
    const VkImageLayout preWriteOld = mUseGeneral ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageMemoryBarrier2 ib[kShadeTargets]{};
    for (uint32_t i = 0; i < kShadeTargets; ++i)
        ib[i] = mbImgBarrier(mShade[i].image, VK_IMAGE_ASPECT_COLOR_BIT,
                             preWriteOld, cLayout,
                             VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                             VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                             VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                             VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
    mbSubmitBarriers(cmd, nullptr, 0, ib, kShadeTargets);
    VkRenderingAttachmentInfo ca[kShadeTargets]{};
    for (uint32_t i = 0; i < kShadeTargets; ++i)
    {
        ca[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        ca[i].imageView = mShade[i].view;
        ca[i].imageLayout = cLayout;
        ca[i].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        ca[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        const float c = i == 2u ? 1.f : 0.f;   // sums 0, revealage 1
        ca[i].clearValue.color = {{c, c, c, c}};
    }
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = s.depth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; da.storeOp = VK_ATTACHMENT_STORE_OP_NONE;   // (tested, never written)
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mW, mH}}; ri.layerCount = 1;
    ri.colorAttachmentCount = kShadeTargets; ri.pColorAttachments = ca; ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
}

void LLCleanAlphaMBOITVK::endShade(VkCommandBuffer cmd, bool publish)
{
    vkCmdEndRendering(cmd);
    if (publish)
    {
        const VkImageLayout cLayout = colorLayout();
        const VkImageLayout rLayout = readLayout();
        VkImageMemoryBarrier2 ib[kShadeTargets]{};
        for (uint32_t i = 0; i < kShadeTargets; ++i)
            ib[i] = mbImgBarrier(mShade[i].image, VK_IMAGE_ASPECT_COLOR_BIT,
                                 cLayout, rLayout,
                                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        mbSubmitBarriers(cmd, nullptr, 0, ib, kShadeTargets);
    }
}

void LLCleanAlphaMBOITVK::resumeShadeOver(VkCommandBuffer cmd, VkImageView depth, VkImageLayout depthLayout)
{
    const VkImageLayout cLayout = colorLayout();
    // the first shade round's blends -> this round's (LOAD + blend); targets stay in cLayout.
    VkImageMemoryBarrier2 ib[kShadeTargets]{};
    for (uint32_t i = 0; i < kShadeTargets; ++i)
        ib[i] = mbImgBarrier(mShade[i].image, VK_IMAGE_ASPECT_COLOR_BIT,
                             cLayout, cLayout,
                             VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                             VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                             VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
    mbSubmitBarriers(cmd, nullptr, 0, ib, kShadeTargets);
    VkRenderingAttachmentInfo ca[kShadeTargets]{};
    for (uint32_t i = 0; i < kShadeTargets; ++i)
    {
        ca[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        ca[i].imageView = mShade[i].view;
        ca[i].imageLayout = cLayout;
        ca[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        ca[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    }
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = depth; da.imageLayout = depthLayout;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; da.storeOp = VK_ATTACHMENT_STORE_OP_NONE;   // (tested, never written)
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mW, mH}}; ri.layerCount = 1;
    ri.colorAttachmentCount = kShadeTargets; ri.pColorAttachments = ca; ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
}

void LLCleanAlphaMBOITVK::recordResolve(VkCommandBuffer cmd)
{
    const SideTargets& s = mSide[mCurSlot];
    if (!mReady || !mLive[P_RESOLVE] || !s.dset || !s.tiles.buffer) return;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_RESOLVE]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &s.dset, 0, nullptr);
    vkCmdDrawIndirect(cmd, s.tiles.buffer, 0, 1, 16u);
}

void LLCleanAlphaMBOITVK::freeSlotTargets(SideTargets& s)
{
    if (!mCtx) return;
    if (s.momA.image) { mCtx->destroyImage(s.momA); s.momA = GpuImage{}; }
    if (s.momB.image) { mCtx->destroyImage(s.momB); s.momB = GpuImage{}; }
    if (s.avExtC.image) { mCtx->destroyImage(s.avExtC); s.avExtC = GpuImage{}; }
    if (s.avExtD.image) { mCtx->destroyImage(s.avExtD); s.avExtD = GpuImage{}; }
    if (s.nearImg.image) { mCtx->destroyImage(s.nearImg); s.nearImg = GpuImage{}; }
    if (s.nearFn.image) { mCtx->destroyImage(s.nearFn); s.nearFn = GpuImage{}; }
    if (s.halfCut.image) { mCtx->destroyImage(s.halfCut); s.halfCut = GpuImage{}; }
    if (s.depth.image) { mCtx->destroyImage(s.depth); s.depth = GpuImage{}; }
    if (s.tiles.buffer) { mCtx->destroyBuffer(s.tiles); s.tiles = GpuBuffer{}; }
    s.fresh = true;
}

void LLCleanAlphaMBOITVK::freeTargets()
{
    if (!mCtx) return;
    for (GpuImage& t : mShade)
        if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
    if (mMomDepth.image) { mCtx->destroyImage(mMomDepth); mMomDepth = GpuImage{}; }
    if (mMomAvDepth.image) { mCtx->destroyImage(mMomAvDepth); mMomAvDepth = GpuImage{}; }
    if (mAvBounds.image) { mCtx->destroyImage(mAvBounds); mAvBounds = GpuImage{}; }
    if (mTileOcc.image) { mCtx->destroyImage(mTileOcc); mTileOcc = GpuImage{}; }
    for (SideTargets& s : mSide) freeSlotTargets(s);
    mMode = 0; mW = mH = mMw = mMh = mTilesX = mTilesY = 0;
    mHalf = false;
    mDualSlot = false;
    mCurSlot = 0u;
    mShadeFresh = true;
    mTileOccFresh = true;
    mAvBoundsFresh = true;
    mFrontDepthView = VK_NULL_HANDLE;
}

void LLCleanAlphaMBOITVK::destroyStage(VkDevice dev)
{
    for (VkPipeline& p : mStage)
    {
        if (p) { vkForgetPipeline(p); vkDestroyPipeline(dev, p, nullptr); }
        p = VK_NULL_HANDLE;
    }
}

void LLCleanAlphaMBOITVK::destroyPipelines(VkDevice dev)
{
    vkDeviceWaitIdle(dev);
    for (VkPipeline& p : mLive)
    {
        if (p) { vkForgetPipeline(p); vkDestroyPipeline(dev, p, nullptr); }
        p = VK_NULL_HANDLE;
    }
    mReady = false;
}

void LLCleanAlphaMBOITVK::destroy(VkDevice dev)
{
    if (!dev) return;
    // (the renderer calls this only with no job running, except at shutdown: stop them starting more compiles,
    //  then wait for the ones already in the driver -- the stage pipelines they write are ours)
    cancelJobs();
    for (PipelineJobSlot& j : mSlot) j.wait();
    mInRound = false;
    destroyStage(dev);
    destroyPipelines(dev);   // (waits for the device)
    if (mLayout) { vkDestroyPipelineLayout(dev, mLayout, nullptr); mLayout = VK_NULL_HANDLE; }
    if (mScanLayout) { vkDestroyPipelineLayout(dev, mScanLayout, nullptr); mScanLayout = VK_NULL_HANDLE; }
    mBuiltKey = ~0ull;
    for (VkFormat& f : mBuiltFormats) f = VK_FORMAT_UNDEFINED;
    mWantMode = mBuiltMode = 0;
    freeTargets();
    if (mAvDummy.image && mCtx) { mCtx->destroyImage(mAvDummy); mAvDummy = GpuImage{}; }
    mAvDummyFresh = true;
    mFrontDepthView = VK_NULL_HANDLE;
    if (mParams.buffer && mCtx) { mCtx->destroyBuffer(mParams); mParams = GpuBuffer{}; }
    mScanPool.destroy();
    if (mLinSampler) { vkDestroySampler(dev, mLinSampler, nullptr); mLinSampler = VK_NULL_HANDLE; }
    if (mNearSampler) { vkDestroySampler(dev, mNearSampler, nullptr); mNearSampler = VK_NULL_HANDLE; }
    if (mScanDsl) vkdDestroySetLayout(dev, mScanDsl);
    mScanDsl = VK_NULL_HANDLE;
    mPool.destroy();
    if (mDsl) vkdDestroySetLayout(dev, mDsl);
    mDsl = VK_NULL_HANDLE;
    for (SideTargets& s : mSide) { s.dset = VK_NULL_HANDLE; s.scanSet = VK_NULL_HANDLE; }
}
