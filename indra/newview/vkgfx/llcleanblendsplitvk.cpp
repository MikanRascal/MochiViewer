/**
 * @file llcleanblendsplitvk.cpp
 * @brief Split transparency (RenderVKBlendSplit): see llcleanblendsplitvk.h, clean_bs_common.glsl,
 *        clean_bs_volume.frag, clean_bs_light.frag, clean_bs_debug.frag and clean_draw.frag (CLEAN_BS_FRONT,
 *        CLEAN_BLEND_SPLIT).
 */
#include "linden_common.h"

#include "llcleanblendsplitvk.h"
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
double bsClock()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

VkShaderModule bsModule(VkDevice dev, const uint32_t* code, size_t bytes, const char* name)
{
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes;
    ci.pCode = code;
    VkShaderModule m = VK_NULL_HANDLE;
    VK_CHECK(vkCreateShaderModule(dev, &ci, nullptr, &m));
    vkNoteShaderModule(m, code, bytes, name);
    return m;
}

void bsMemBarrier(VkCommandBuffer cmd, VkPipelineStageFlags2 src, VkAccessFlags2 srcA, VkPipelineStageFlags2 dst, VkAccessFlags2 dstA)
{
    VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    mb.srcStageMask = src; mb.srcAccessMask = srcA; mb.dstStageMask = dst; mb.dstAccessMask = dstA;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; d.memoryBarrierCount = 1; d.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &d);
}

constexpr VkPipelineStageFlags2 kDepthStages = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;

// The set's bindings (clean_bs_common.glsl THE SET).
constexpr uint32_t kBindParams = 0, kBindVolRead = 1, kBindFront = 7, kBindDepth = 12, kBindLit = 13, kBindVolWrite = 14,
                   kBindHist = 20, kBindColFar = 24, kBindTileOcc = 25, kBindAvOcc = 26, kBindCount = 27;

// CREATE-INFO GUARD (the first in-world run crashed in the driver, 2026-11-22: stage B / D took the LIT_ALPHA desc,
// which the renderer records WITHOUT its modules -- mLitDbgDesc keeps vert / frag / fragSpec null -- so the driver
// dereferenced a null VS). Every pipeline is checked before it is queued: a vertex (or mesh) and a fragment module,
// a layout, and no blending on an integer attachment. A refused desc is logged and not built (the round then fails
// and the sorted path stays).
bool bsIntegerFormat(VkFormat f)
{
    switch (f)
    {
    case VK_FORMAT_R8_UINT: case VK_FORMAT_R8G8_UINT: case VK_FORMAT_R8G8B8A8_UINT: case VK_FORMAT_R16_UINT:
    case VK_FORMAT_R16G16_UINT: case VK_FORMAT_R16G16B16A16_UINT: case VK_FORMAT_R32_UINT: case VK_FORMAT_R32G32_UINT:
    case VK_FORMAT_R32G32B32A32_UINT: case VK_FORMAT_R8_SINT: case VK_FORMAT_R16_SINT: case VK_FORMAT_R32_SINT:
    case VK_FORMAT_R32G32_SINT: case VK_FORMAT_R32G32B32A32_SINT:
        return true;
    default:
        return false;
    }
}
const char* bsDescProblem(const GraphicsPipelineDesc& d)
{
    if (!d.vert && !d.mesh) return "no vertex shader module";
    if (!d.frag) return "no fragment shader module";
    if (!d.layout) return "no pipeline layout";
    if (d.fragSpec && d.fragSpec->dataSize && !d.fragSpec->pData) return "specialization data size without data";
    if (d.fragSpec && d.fragSpec->mapEntryCount && !d.fragSpec->pMapEntries) return "specialization entries missing";
    if (!d.noColor)
    {
        const bool anyBlend = d.blend || d.additive || d.customBlend || d.oitMrt || d.addMrt || d.premultipliedOver;
        if (d.mrtCount > 0)
        {
            for (uint32_t i = 0; i < std::min<uint32_t>(d.mrtCount, GraphicsPipelineDesc::kMaxMrt); ++i)
            {
                if (d.mrtFormats[i] == VK_FORMAT_UNDEFINED) return "an MRT attachment without a format";
                if ((d.oitMrt || d.addMrt) && bsIntegerFormat(d.mrtFormats[i])) return "blending on an integer MRT attachment";
            }
        }
        else if (anyBlend && (bsIntegerFormat(d.colorFormat) || bsIntegerFormat(d.glowFormat) || bsIntegerFormat(d.reactFormat)))
            return "blending on an integer attachment";
    }
    return nullptr;
}
void bsCreate(VkDevice dev, const GraphicsPipelineDesc& d, VkPipeline* out, const char* name)
{
    if (const char* why = bsDescProblem(d))
    {
        LL_WARNS("VKBlendSplit") << name << ": pipeline NOT created -- invalid create info (" << why << ")" << LL_ENDL;
        return;
    }
    createGraphicsPipelineInto(dev, d, out, name);
}

const char* const kPipeName[LLCleanBlendSplitVK::P_COUNT] = {
    "split transparency volume", "split transparency volume (rayquery)", "split transparency column depth",
    "split transparency avatar occupancy",
    "split transparency front scan", "split transparency front surface", "split transparency blend",
    "split transparency blend (MBOIT shade)", "split transparency blend (MBOIT shade, worn)", "split transparency slice view", "split transparency front pick",
    "split transparency front pick (rigged)", "split transparency front surface (rigged)", "split transparency blend (rigged)",
    "split transparency blend (MBOIT shade, rigged)"};
} // namespace

bool LLCleanBlendSplitVK::pipelinesPending() const
{
    for (const PipelineJobSlot& j : mSlot) if (j.pending()) return true;
    return false;
}

void LLCleanBlendSplitVK::cancelJobs()
{
    for (PipelineJobSlot& j : mSlot) if (j.job) pipelineJobCancel(j.job);
}

bool LLCleanBlendSplitVK::ensurePipelines(const Build& b)
{
    if (!b.ctx || !b.alphaDesc.layout) return false;
    VkDevice dev = b.ctx->device();
    for (uint32_t i = 0; i < P_COUNT; ++i)
        if (mSlot[i].poll())
            LL_INFOS("VKBlendSplit") << kPipeName[i] << ": " << (mStage[i] ? "compiled" : "FAILED") << " in "
                                     << (S32)((bsClock() - mSince[i]) * 1000.0) << " ms wall (background)" << LL_ENDL;
    if (mInRound && !pipelinesPending())
    {
        // The round is done: install it whole. The ray-query volume and the MBOIT shade are optional (the plain
        // volume takes a traced frame's place; MBOIT frames keep MBOIT's own shade). Stage C has no pipeline here: it
        // is the deferred uber kernel.
        mInRound = false;
        const bool ok = mStage[P_VOLUME] && mStage[P_COL_FAR] && mStage[P_PICK] && mStage[P_FRONT] && mStage[P_BLEND] && mStage[P_SLICE];
        if (ok)
        {
            if (mReady) destroyPipelines(dev);   // (a key change: the old set may be in flight -- one device wait)
            std::memcpy(mLive, mStage, sizeof(mLive));
            std::memset(mStage, 0, sizeof(mStage));
            mReady = true;
        }
        else
        {
            destroyStage(dev);
            mRetryBuildAt = bsClock() + 5.0;
        }
        LL_INFOS("VKBlendSplit") << "split transparency pipelines "
                                 << (ok ? "ready" : (mReady ? "FAILED (the previous set stays)" : "FAILED (the sorted path stays; retry in 5 s)"))
                                 << " after " << (S32)((bsClock() - mRoundSince) * 1000.0) << " ms wall"
                                 << (ok && mStageRt && !mLive[P_VOLUME_RT] ? "; the ray-query volume failed (the plain one runs)" : "")
                                 << LL_ENDL;
    }
    if (pipelinesPending() || bsClock() < mRetryBuildAt) return mReady;
    const bool fmtChanged = mBuiltFormats[0] != b.hdrFormat || mBuiltFormats[1] != b.glowFormat
                         || mBuiltFormats[2] != b.reactFormat || mBuiltFormats[3] != b.depthFormat;
    const bool wantMb = b.dslMb != VK_NULL_HANDLE;
    const uint32_t wantMbMode = wantMb ? (b.mbMode == 2u ? 2u : 1u) : 0u;
    const bool sameSel = mWantRt == b.rt && mWantMb == wantMb && mWantMbMode == wantMbMode;
    if (mBuiltKey == b.specKey && !fmtChanged && sameSel) return mReady;
    if (mReady && !fmtChanged && b.generic && sameSel) { mBuiltKey = b.specKey; return mReady; }
    if (fmtChanged && mReady) destroyPipelines(dev);
    if (fmtChanged && mFrontDepth.image)
    {   // (the front depth takes the scene depth's format)
        vkDeviceWaitIdle(dev);
        freeTargets();
    }
    mCtx = b.ctx;
    bool setDirty = false;
    if (!mDsl)
    {
        setDirty = true;
        VK_CHECK(createSetLayout(dev, &mDsl, "mDslBlendSplit"));
        VK_CHECK(mPool.create(dev, "blendsplit", {{mDsl, 2u * kSlots}}));   // (two sets per slot)
        VKD_ALLOC_SOFT(mPool.allocate(mDsl, &mDset[0]), { destroy(dev); return false; });
        VKD_ALLOC_SOFT(mPool.allocate(mDsl, &mDset[1]), { destroy(dev); return false; });
        VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
        sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        VK_CHECK(vkCreateSampler(dev, &sci, nullptr, &mSampler));
    }
    mGlowFormat = b.glowFormat;
    if (!mXluSet && b.dslDefer)
    {
        // STAGE C's set: a twin of the deferred lighting set (the renderer's layout), one set -- the front surface is
        // not double-buffered (written and read inside one frame).
        mDslDefer = b.dslDefer;
        if (mXluPool.create(dev, "blendsplit-xlu", {{mDslDefer, kSlots}}) != VK_SUCCESS
            || mXluPool.allocate(mDslDefer, &mXluSet) != VK_SUCCESS)
        {
            mXluSet = VK_NULL_HANDLE;
            LL_WARNS("VKBlendSplit") << "split transparency: the front light's deferred set could not be allocated; every "
                                        "layer takes the volume (no front layer)" << LL_ENDL;
        }
        mXluWritten = false;
        mXluGen = ~0ull;
        setDirty = true;
    }
    if (!mParams.buffer)
    {
        if (!setDirty) vkDeviceWaitIdle(dev);
        setDirty = true;
        mParams = mCtx->createBuffer(sizeof(Params), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (!mParams.buffer) { mRetryBuildAt = bsClock() + 5.0; return false; }
    }
    if (!mScanDsl)
    {
        VkDescriptorSetLayoutBinding sb[2]{};
        sb[0].binding = 0; sb[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; sb[0].descriptorCount = 1;
        sb[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        sb[1].binding = 1; sb[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; sb[1].descriptorCount = 1;
        sb[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        lci.bindingCount = 2; lci.pBindings = sb;
        VK_CHECK(vkdCreateSetLayout(dev, &lci, &mScanDsl, "mDslBlendSplitScan"));
        VkPushConstantRange spr{VK_SHADER_STAGE_COMPUTE_BIT, 0, 8u};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 1; pli.pSetLayouts = &mScanDsl;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &spr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mScanLayout, "mBlendSplitScanLayout"));
        if (mScanPool.create(dev, "blendsplit-scan", {{mScanDsl, kSlots}}) == VK_SUCCESS)
        {
            if (mScanPool.allocate(mScanDsl, &mScanSet) != VK_SUCCESS) mScanSet = VK_NULL_HANDLE;
        }
        mLightCmd = mCtx->createBuffer(24u,
                                       VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT
                                           | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        setDirty = true;
    }
    VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, b.pushBytes};
    if (!mLayout)
    {
        const VkDescriptorSetLayout sets[3] = {b.dslDraw0, b.dslDraw1, mDsl};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 3; pli.pSetLayouts = sets;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mLayout, "mBlendSplitLayout"));
    }
    if (!mLayoutRt && b.dslRt)
    {
        const VkDescriptorSetLayout sets[4] = {b.dslDraw0, b.dslDraw1, mDsl, b.dslRt};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 4; pli.pSetLayouts = sets;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mLayoutRt, "mBlendSplitLayoutRt"));
    }
    if (!mLayoutMb && b.dslMb)
    {
        const VkDescriptorSetLayout sets[4] = {b.dslDraw0, b.dslDraw1, b.dslMb, mDsl};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 4; pli.pSetLayouts = sets;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mLayoutMb, "mBlendSplitLayoutMb"));
    }
    if (setDirty) writeSets();

    // Append kSpecMbMode (constant_id = 24) to b.spec for P_BLEND_MB / P_BLEND_MB_RIG so the compiler
    // dead-strips the unused 6-moment cubic Hankel solver on mode-1 pipelines.
    std::vector<VkSpecializationMapEntry> mbSpecEntries;
    std::vector<uint8_t> mbSpecData;
    VkSpecializationInfo mbSpecInfo{};
    const VkSpecializationInfo* mbFragSpec = b.spec;
    if (wantMb && wantMbMode != 0u)
    {
        if (b.spec && b.spec->mapEntryCount)
        {
            mbSpecEntries.assign(b.spec->pMapEntries, b.spec->pMapEntries + b.spec->mapEntryCount);
            const uint8_t* p = static_cast<const uint8_t*>(b.spec->pData);
            mbSpecData.assign(p, p + b.spec->dataSize);
        }
        const uint32_t off = (uint32_t)mbSpecData.size();
        mbSpecData.resize(off + sizeof(uint32_t));
        std::memcpy(mbSpecData.data() + off, &wantMbMode, sizeof(uint32_t));
        mbSpecEntries.push_back({24u, off, sizeof(uint32_t)});
        mbSpecInfo.mapEntryCount = (uint32_t)mbSpecEntries.size();
        mbSpecInfo.pMapEntries = mbSpecEntries.data();
        mbSpecInfo.dataSize = mbSpecData.size();
        mbSpecInfo.pData = mbSpecData.data();
        mbFragSpec = &mbSpecInfo;
    }
    // ---- a new round: one job per pipeline ----
    const bool rt = b.rt && mLayoutRt;
    auto job = [&](uint32_t i, const auto& fill)
    {
        mSince[i] = bsClock();
        {
            PipelineBatchScope batchScope(dev);   // (modules are made per job: each batch destroys its own)
            fill();
            PipelineJobOpts o;
            o.prio = VKPIPE_PRIO_USER;
            o.gate = false;
            o.what = kPipeName[i];
            o.family = i == P_VOLUME_RT ? llpipeneeds::FAM_BLEND_SPLIT_RT : llpipeneeds::FAM_BLEND_SPLIT;
            mSlot[i].start(pipelineBatchFlushAsync(dev, o));
        }
        LL_INFOS("VKBlendSplit") << kPipeName[i] << ": " << (mSlot[i].pending() ? "compile started (background)" : "refused / nothing queued")
                                 << LL_ENDL;
    };
    auto mod = [&](const uint32_t* code, size_t bytes, const char* name) { return bsModule(dev, code, bytes, name); };
    auto drop = [&](VkShaderModule m) { if (m) destroyShaderModuleDeferred(dev, m, nullptr); };
    // A fullscreen pass (the MBOIT fullscreen VS): no vertex input.
    auto fullscreen = [&](VkShaderModule vs, VkShaderModule fs, VkPipelineLayout lay)
    {
        GraphicsPipelineDesc d;
        d.vert = vs; d.frag = fs; d.layout = lay; d.fragSpec = b.spec;
        d.cullMode = VK_CULL_MODE_NONE; d.depthTest = false; d.depthWrite = false;
        return d;
    };
    mInRound = true;
    mRoundSince = bsClock();
    mStageRt = rt;
    auto volume = [&](uint32_t i, const uint32_t* code, size_t bytes, const char* name, VkPipelineLayout lay)
    {
        job(i, [&]()
        {
            // A: no attachments (every fragment stores its cell).
            VkShaderModule vs = mod(kWorldMbFullscreenVertSpv, kWorldMbFullscreenVertSpv_bytes, "MbFullscreenVert");
            VkShaderModule fs = mod(code, bytes, name);
            GraphicsPipelineDesc d = fullscreen(vs, fs, lay);
            d.noColor = true; d.depthFormat = VK_FORMAT_UNDEFINED;
            bsCreate(dev, d, &mStage[i], kPipeName[i]);
            drop(vs); drop(fs);
        });
    };
    volume(P_VOLUME, kWorldBsVolumeSpv, kWorldBsVolumeSpv_bytes, "BsVolume", mLayout);
    if (rt) volume(P_VOLUME_RT, kWorldBsVolumeRtSpv, kWorldBsVolumeRtSpv_bytes, "BsVolumeRt", mLayoutRt);
    job(P_COL_FAR, [&]()
    {
        VkShaderModule vs = mod(kWorldMbFullscreenVertSpv, kWorldMbFullscreenVertSpv_bytes, "MbFullscreenVert");
        VkShaderModule fs = mod(kWorldBsColFarSpv, kWorldBsColFarSpv_bytes, "BsColFar");
        GraphicsPipelineDesc d = fullscreen(vs, fs, mLayout);
        d.fragSpec = nullptr;
        d.noColor = false; d.colorFormat = VK_FORMAT_R32G32_SFLOAT;
        d.depthFormat = VK_FORMAT_UNDEFINED;
        bsCreate(dev, d, &mStage[P_COL_FAR], kPipeName[P_COL_FAR]);
        drop(vs); drop(fs);
    });
    job(P_AV_OCC, [&]()
    {
        VkShaderModule vs = mod(kWorldVertNormalSpv, kWorldVertNormalSpv_bytes, "kWorldVertNormalSpv");
        VkShaderModule fs = mod(kWorldBsAvOccSpv, kWorldBsAvOccSpv_bytes, "BsAvOcc");
        GraphicsPipelineDesc d = b.alphaDesc;
        d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = nullptr;
        d.views = 1; d.depthFormat = VK_FORMAT_UNDEFINED; d.depthTest = false; d.depthWrite = false;
        d.relaxedDepthCompare = VK_COMPARE_OP_NEVER;
        d.dynamicDepthCull = false;
        d.cullMode = VK_CULL_MODE_NONE; d.blend = false; d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
        d.dynamicShadingRate = false; d.fsrAttachment = false;
        d.noColor = false; d.mrtCount = 1;
        d.mrtFormats[0] = VK_FORMAT_R32_SFLOAT;
        d.addMrt = true; d.minMrtMask = 1u;
        d.colorFormat = VK_FORMAT_UNDEFINED; d.glowFormat = VK_FORMAT_UNDEFINED;
        bsCreate(dev, d, &mStage[P_AV_OCC], kPipeName[P_AV_OCC]);
        drop(vs); drop(fs);
    });
    if (mScanLayout)
        job(P_FRONT_SCAN, [&]()
        {
            VkShaderModule cs = mod(kWorldBsFrontScanSpv, kWorldBsFrontScanSpv_bytes, "BsFrontScan");
            createComputePipelineInto(dev, cs, mScanLayout, 0, nullptr, &mStage[P_FRONT_SCAN], kPipeName[P_FRONT_SCAN]);
            drop(cs);
        });
    // B1 / B2 / D / D-MBOIT for one list kind: the STATIC lists (the LIT_ALPHA state, the static world VS) or the
    // RIGGED lists (#1678, avatar alpha: the LIT_RIG_ALPHA state -- its vertex input, the exact depth test -- and the
    // rigged VS; the same fragment modules). The recorded descs carry NO modules (mLitDbgDesc): the VS is ours to make.
    const bool rigOk = b.rigDesc.layout != VK_NULL_HANDLE && !b.rigDesc.bindings.empty();
    auto listPipes = [&](bool rig)
    {
        const GraphicsPipelineDesc& base = rig ? b.rigDesc : b.alphaDesc;
        // Slim VS twins of kWorldVertSpv / kWorldRiggedVertSpv (bit-identical invariant gl_Position):
        // P_PICK reads [0,1,2,3,4,5,8,16,17] (no prev pose, pick, cel, rest, terrain or encloses-camera -> NormalVS);
        // P_FRONT / P_BLEND / P_BLEND_MB_RIG read up to [0..5,7..9,11,15..18] + bit 14 (no prev pose or pick -> GbufVS).
        const uint32_t* pickVsCode = rig ? kWorldRiggedVertNormalSpv : kWorldVertNormalSpv;
        const size_t pickVsBytes   = rig ? kWorldRiggedVertNormalSpv_bytes : kWorldVertNormalSpv_bytes;
        const char* pickVsName     = rig ? "kWorldRiggedVertNormalSpv" : "kWorldVertNormalSpv";
        const uint32_t* vsCode     = rig ? kWorldRiggedVertGbufSpv : kWorldVertGbufSpv;
        const size_t vsBytes       = rig ? kWorldRiggedVertGbufSpv_bytes : kWorldVertGbufSpv_bytes;
        const char* vsName         = rig ? "kWorldRiggedVertGbufSpv" : "kWorldVertGbufSpv";
        const uint32_t pPick = rig ? P_PICK_RIG : P_PICK, pFront = rig ? P_FRONT_RIG : P_FRONT;
        const uint32_t pBlend = rig ? P_BLEND_RIG : P_BLEND, pBlendMb = rig ? P_BLEND_MB_RIG : P_BLEND_MB;
        job(pPick, [&]()
        {
            // B1 THE PICK: the pick FS (the qualifying test alone); the nearest qualifying layer by the hardware test
            // (reversed-Z GREATER, written) into the front depth; no colour attachment; both faces in one draw (the FS
            // drops a single-sided face's back, as the sorted pass's FS / VS collapse do).
            VkShaderModule vs = mod(pickVsCode, pickVsBytes, pickVsName);
            VkShaderModule fs = mod(kWorldFragBsPickSpv, kWorldFragBsPickSpv_bytes, "FragBsPick");
            GraphicsPipelineDesc d = base;
            d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = b.spec;
            d.views = 1; d.depthFormat = b.depthFormat; d.depthTest = true; d.depthWrite = true;
            d.depthCompare = VK_COMPARE_OP_LESS; d.reverseZ = true;
            d.relaxedDepthCompare = VK_COMPARE_OP_NEVER;
            d.dynamicDepthCull = false;
            d.cullMode = VK_CULL_MODE_NONE; d.blend = false; d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
            d.dynamicShadingRate = false; d.fsrAttachment = false;
            d.noColor = true; d.mrtCount = 0;
            d.colorFormat = VK_FORMAT_UNDEFINED; d.glowFormat = VK_FORMAT_UNDEFINED;
            bsCreate(dev, d, &mStage[pPick], kPipeName[pPick]);
            drop(vs); drop(fs);
        });
        job(pFront, [&]()
        {
            // B2: the same state and VS, the front-surface FS (early_fragment_tests), EQUAL against the pick's depth
            // and not written: only the picked layer launches (one decode and write per pixel); five attachments.
            VkShaderModule vs = mod(vsCode, vsBytes, vsName);
            VkShaderModule fs = mod(kWorldFragBsFrontSpv, kWorldFragBsFrontSpv_bytes, "FragBsFront");
            GraphicsPipelineDesc d = base;
            d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = b.spec;
            d.views = 1; d.depthFormat = b.depthFormat; d.depthTest = true; d.depthWrite = false;
            d.depthCompare = VK_COMPARE_OP_EQUAL; d.reverseZ = true;
            d.relaxedDepthCompare = VK_COMPARE_OP_NEVER;
            d.dynamicDepthCull = false;
            d.cullMode = VK_CULL_MODE_NONE; d.blend = false; d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
            d.dynamicShadingRate = false; d.fsrAttachment = false;
            d.mrtCount = 5;
            d.mrtFormats[0] = kF0Format; d.mrtFormats[1] = kF1Format; d.mrtFormats[2] = kF2Format;
            d.mrtFormats[3] = kF3Format; d.mrtFormats[4] = kF4Format;
            bsCreate(dev, d, &mStage[pFront], kPipeName[pFront]);
            drop(vs); drop(fs);
        });
        job(pBlend, [&]()
        {
            // D: the sorted pipeline's state exactly (attachments, blend, dynamic raster, depth test -- the rigged
            // list's exact test against the avatar alpha depth too), the split FS and the module's layout.
            // Rigged split-blend FS has no weatherSurface / celSurface -> NormalVS skips cel_skin_meta & v_wx_rest.
            VkShaderModule vs = rig ? mod(pickVsCode, pickVsBytes, pickVsName)
                                    : mod(vsCode, vsBytes, vsName);
            VkShaderModule fs = mod(kWorldFragBsBlendSpv, kWorldFragBsBlendSpv_bytes, "FragBsBlend");
            GraphicsPipelineDesc d = base;
            d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = b.spec;
            bsCreate(dev, d, &mStage[pBlend], kPipeName[pBlend]);
            drop(vs); drop(fs);
        });
        if (b.dslMb && mLayoutMb)
            job(pBlendMb, [&]()
            {
                // D under MBOIT: its shade pass's state (llcleanalphamboitvk.cpp shadeDesc), the split FS, one pass.
                // (the static list: the world-only VS -- avatar faces collapse, drawn sorted after the resolve; the
                //  rigged list: NormalVS skips cel_skin_meta & v_wx_rest since FragBsBlendMb skips weather/cel)
                VkShaderModule vs = rig ? mod(pickVsCode, pickVsBytes, pickVsName)
                                        : mod(kWorldVertMbWorldSpv, kWorldVertMbWorldSpv_bytes, "VertMbWorld");
                VkShaderModule fs = mod(kWorldFragBsBlendMbSpv, kWorldFragBsBlendMbSpv_bytes, "FragBsBlendMb");
                GraphicsPipelineDesc d = base;
                d.vert = vs; d.frag = fs; d.layout = mLayoutMb; d.fragSpec = mbFragSpec;
                d.views = 1; d.depthFormat = b.depthFormat; d.depthTest = true; d.depthWrite = false;
                d.depthCompare = VK_COMPARE_OP_LESS_OR_EQUAL; d.reverseZ = true;
                d.relaxedDepthCompare = VK_COMPARE_OP_NEVER;
                d.cullMode = VK_CULL_MODE_NONE; d.blend = false; d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
                d.dynamicShadingRate = false; d.fsrAttachment = false;
                d.mrtCount = 3;
                d.mrtFormats[0] = LLCleanAlphaMBOITVK::kSumFormat; d.mrtFormats[1] = LLCleanAlphaMBOITVK::kSumFormat;
                d.mrtFormats[2] = LLCleanAlphaMBOITVK::kRevealFormat;
                d.oitMrt = true;
                bsCreate(dev, d, &mStage[pBlendMb], kPipeName[pBlendMb]);
                drop(vs); drop(fs);
            });
        if (!rig && b.dslMb && mLayoutMb)
            job(P_BLEND_MB_AV, [&]()
            {
                // Worn-rigid static attachments in MBOIT over mAvDepth (no CLEAN_VS_MB_WORLD collapse).
                VkShaderModule vs = mod(kWorldVertGbufSpv, kWorldVertGbufSpv_bytes, "kWorldVertGbufSpv");
                VkShaderModule fs = mod(kWorldFragBsBlendMbSpv, kWorldFragBsBlendMbSpv_bytes, "FragBsBlendMb");
                GraphicsPipelineDesc d = base;
                d.vert = vs; d.frag = fs; d.layout = mLayoutMb; d.fragSpec = mbFragSpec;
                d.views = 1; d.depthFormat = b.depthFormat; d.depthTest = true; d.depthWrite = false;
                d.depthCompare = VK_COMPARE_OP_LESS_OR_EQUAL; d.reverseZ = true;
                d.relaxedDepthCompare = VK_COMPARE_OP_NEVER;
                d.cullMode = VK_CULL_MODE_NONE; d.blend = false; d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
                d.dynamicShadingRate = false; d.fsrAttachment = false;
                d.mrtCount = 3;
                d.mrtFormats[0] = LLCleanAlphaMBOITVK::kSumFormat; d.mrtFormats[1] = LLCleanAlphaMBOITVK::kSumFormat;
                d.mrtFormats[2] = LLCleanAlphaMBOITVK::kRevealFormat;
                d.oitMrt = true;
                bsCreate(dev, d, &mStage[P_BLEND_MB_AV], kPipeName[P_BLEND_MB_AV]);
                drop(vs); drop(fs);
            });
    };
    listPipes(false);
    if (rigOk) listPipes(true);
    job(P_SLICE, [&]()
    {
        // The slice view: inside pass 2 (its attachments; colour blended over, glow / reactive masked).
        VkShaderModule vs = mod(kWorldMbFullscreenVertSpv, kWorldMbFullscreenVertSpv_bytes, "MbFullscreenVert");
        VkShaderModule fs = mod(kWorldBsDebugSpv, kWorldBsDebugSpv_bytes, "BsDebug");
        GraphicsPipelineDesc d = fullscreen(vs, fs, mLayout);
        d.fragSpec = nullptr;
        d.colorFormat = b.hdrFormat; d.glowFormat = b.glowFormat; d.glowWrite = false;
        d.reactFormat = b.reactFormat; d.reactWriteMask = 0;
        d.depthFormat = b.depthFormat; d.blend = true;
        d.fsrAttachment = b.alphaDesc.fsrAttachment;
        bsCreate(dev, d, &mStage[P_SLICE], kPipeName[P_SLICE]);
        drop(vs); drop(fs);
    });
    mWantRt = b.rt;
    mWantMb = wantMb;
    mWantMbMode = wantMbMode;
    mBuiltKey = b.specKey;
    mBuiltFormats[0] = b.hdrFormat; mBuiltFormats[1] = b.glowFormat;
    mBuiltFormats[2] = b.reactFormat; mBuiltFormats[3] = b.depthFormat;
    mDepthFormat = b.depthFormat;
    LL_INFOS("VKBlendSplit") << "split transparency pipelines" << (rt ? " (+ ray-query twins)" : "") << (wantMb ? " (+ MBOIT shade)" : "")
                             << ": background jobs; the " << (mReady ? "previous set" : "sorted path") << " until all land" << LL_ENDL;
    return mReady;
}

bool LLCleanBlendSplitVK::ensureTargets(VkDeviceContext* ctx, uint32_t w, uint32_t h, uint32_t d, uint32_t rw, uint32_t rh,
                                        bool wantFront)
{
    if (!ctx || !mDset[0] || !mParams.buffer || mDepthFormat == VK_FORMAT_UNDEFINED || rw < 2u || rh < 2u) return false;
    const bool needVol   = !(mVw == w && mVh == h && mVd == d && mVol[0][0].image);
    const bool needFront = wantFront && !(mW == rw && mH == rh && mFront[0].image);
    const bool dropFront = !wantFront && (mFront[0].image != VK_NULL_HANDLE || mFrontDepth.image != VK_NULL_HANDLE
                                          || mLit.image != VK_NULL_HANDLE || mGlowDummy.image != VK_NULL_HANDLE);
    const bool needDummy = !wantFront && (!mDummyCol.image || !mDummyUint.image || !mDummyDepth.image);
    if (!needVol && !needFront && !dropFront && !needDummy) return true;
    const double now = bsClock();
    if (now < mRetryAt) return false;
    mCtx = ctx;
    VkPhysicalDeviceProperties pp{};
    vkGetPhysicalDeviceProperties(ctx->physicalDevice(), &pp);
    mUseGeneral = (pp.vendorID == 0x10DEu);
    vkDeviceWaitIdle(ctx->device());   // the sets / images may be in use by frames in flight
    if (needVol)
    {
        for (auto& row : mVol) for (GpuImage& t : row) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
        for (GpuImage& t : mPost) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
        if (mColFar.image) { mCtx->destroyImage(mColFar); mColFar = GpuImage{}; }
        if (mAvOcc.image) { mCtx->destroyImage(mAvOcc); mAvOcc = GpuImage{}; }
        mVw = mVh = mVd = 0;
    }
    if (needFront || dropFront)
    {
        for (GpuImage& t : mFront) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
        if (mFrontDepth.image) { mCtx->destroyImage(mFrontDepth); mFrontDepth = GpuImage{}; }
        if (mLit.image) { mCtx->destroyImage(mLit); mLit = GpuImage{}; }
        if (mGlowDummy.image) { mCtx->destroyImage(mGlowDummy); mGlowDummy = GpuImage{}; }
        mXluWritten = false;
        mW = mH = 0;
    }
    bool ok = true;
    {
        VkMemScope memcat(VKMEM_TARGET);
        VkDeviceContext::SoftAllocScope soft(ctx);   // out of memory: the sorted path, not a crash
        if (needVol)
        {
            const VkImageUsageFlags u3 = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            for (uint32_t p = 0; p < 2u && ok; ++p)
                for (uint32_t i = 0; i < 4u && ok; ++i)
                {
                    mVol[p][i] = ctx->createImage3D(w, h, d, kVolFormat, u3);
                    ok = mVol[p][i].image != VK_NULL_HANDLE;
                    if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mVol[p][i].image, "blendSplitVolume");
                }
            for (uint32_t i = 0; i < 2u && ok; ++i)
            {
                mPost[i] = ctx->createImage3D(w, h, d, kVolFormat, u3);
                ok = mPost[i].image != VK_NULL_HANDLE;
                if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mPost[i].image, "blendSplitTail");
            }
            if (ok)
            {
                mColFar = ctx->createImage2D(w, h, VK_FORMAT_R32G32_SFLOAT,
                                             VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                             VK_IMAGE_ASPECT_COLOR_BIT);
                ok = mColFar.image != VK_NULL_HANDLE;
                if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mColFar.image, "blendSplitColFar");
            }
            if (ok)
            {
                mAvOcc = ctx->createImage2D(w * 2u, h * 2u, VK_FORMAT_R32_SFLOAT,
                                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                            VK_IMAGE_ASPECT_COLOR_BIT);
                ok = mAvOcc.image != VK_NULL_HANDLE;
                if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mAvOcc.image, "blendSplitAvOcc");
            }
        }
        if (needDummy)
        {
            if (ok && !mDummyCol.image)
            {
                mDummyCol = ctx->createImage2D(1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
                ok = mDummyCol.image != VK_NULL_HANDLE;
            }
            if (ok && !mDummyUint.image)
            {
                mDummyUint = ctx->createImage2D(1, 1, VK_FORMAT_R32G32_UINT, VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
                ok = mDummyUint.image != VK_NULL_HANDLE;
            }
            if (ok && !mDummyDepth.image)
            {
                mDummyDepth = ctx->createImage2D(1, 1, mDepthFormat, VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
                ok = mDummyDepth.image != VK_NULL_HANDLE;
            }
            if (ok) mDummyFresh = true;
        }
        if (needFront)
        {
            const VkFormat ff[5] = {kF0Format, kF1Format, kF2Format, kF3Format, kF4Format};
            const VkImageUsageFlags u2 = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            for (uint32_t i = 0; i < 5u && ok; ++i)
            {
                mFront[i] = ctx->createImage2D(rw, rh, ff[i], u2, VK_IMAGE_ASPECT_COLOR_BIT);
                ok = mFront[i].image != VK_NULL_HANDLE;
                // (F0-F3: + a 2D_ARRAY view -- stage C's set 2 b0-b3, clean_deferred_light.comp's texture2DArray uG0-uG3;
                //  VUID-vkCmdDispatchIndirect-viewType-07752)
                if (ok && i < 4u) ok = ctx->addArrayView(mFront[i], VK_IMAGE_ASPECT_COLOR_BIT);
                if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mFront[i].image, "blendSplitFront");
            }
            // C's output (the deferred kernel stores it: storage + a 2D_ARRAY view, its image2DArray) and its glow
            // placeholder (b6: bound, never stored to under XLU)
            auto arrayView = [&](GpuImage& im) -> bool
            {
                VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                vi.image = im.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY; vi.format = im.format;
                vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                return vkCreateImageView(ctx->device(), &vi, nullptr, &im.arrayView) == VK_SUCCESS;
            };
            const VkImageUsageFlags us = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            if (ok)
            {
                mLit = ctx->createImage2D(rw, rh, kLitFormat, us, VK_IMAGE_ASPECT_COLOR_BIT);
                ok = mLit.image != VK_NULL_HANDLE && arrayView(mLit);
                if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mLit.image, "blendSplitLit");
            }
            if (ok && mGlowFormat != VK_FORMAT_UNDEFINED)
            {
                mGlowDummy = ctx->createImage2D(1, 1, mGlowFormat, VK_IMAGE_USAGE_STORAGE_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
                ok = mGlowDummy.image != VK_NULL_HANDLE && arrayView(mGlowDummy);
                if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mGlowDummy.image, "blendSplitGlowPlaceholder");
            }
            if (ok)
            {
                mFrontDepth = ctx->createImage2D(rw, rh, mDepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                                 VK_IMAGE_ASPECT_DEPTH_BIT);
                // (+ a 2D_ARRAY view: stage C's set 2 b4, texture2DArray uDepthG)
                ok = mFrontDepth.image != VK_NULL_HANDLE && ctx->addArrayView(mFrontDepth, VK_IMAGE_ASPECT_DEPTH_BIT);
                if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mFrontDepth.image, "blendSplitFrontDepth");
            }
        }
    }
    if (!ok)
    {
        freeTargets();
        mRetryAt = now + 5.0;
        LL_WARNS("VKBlendSplit") << "split transparency: target allocation failed (volume " << w << "x" << h << "x" << d
                                 << ", render " << rw << "x" << rh << "); the sorted path, retry in 5 s" << LL_ENDL;
        return false;
    }
    if (needVol)
    {
        mVw = w; mVh = h; mVd = d;
        // The volume pass's 2D layout: as many slices per row as the 16384-pixel viewport limit allows.
        mTilesX = std::max<uint32_t>(1u, std::min<uint32_t>(d, 16384u / std::max(w, 1u)));
        mTilesY = (d + mTilesX - 1u) / mTilesX;
        mFresh = true;
        mParity = 0;
    }
    if (needFront)
    {
        mW = rw; mH = rh;
        mFrontFresh = true;
    }
    writeSets();
    LL_INFOS("VKBlendSplit") << "split transparency targets: volume " << w << "x" << h << "x" << d << " ("
                             << (volumeBytes() >> 20) << " MB" << (needVol ? "" : ", kept") << "), front surface "
                             << rw << "x" << rh << " (" << (frontBytes() >> 20) << " MB" << (needFront ? "" : ", kept")
                             << "); dedicated, freed when the mode is off" << LL_ENDL;
    return true;
}

uint64_t LLCleanBlendSplitVK::volumeBytes() const
{
    return mVol[0][0].image ? (uint64_t)mVw * mVh * mVd * 8u * 10u : 0u;
}

uint64_t LLCleanBlendSplitVK::frontBytes() const
{
    return mFront[0].image ? (uint64_t)mW * mH * (4u + 8u + 4u + 4u + 8u + 4u + 8u) : 0u;
}

void LLCleanBlendSplitVK::writeSets()
{
    if (!mCtx || !mDset[0]) return;
    for (uint32_t p = 0; p < 2u; ++p)
    {
        VkDescriptorImageInfo ii[kBindCount]{};
        VkWriteDescriptorSet wr[kBindCount]{};
        uint32_t n = 0;
        auto img = [&](uint32_t binding, VkDescriptorType type, VkImageView view, VkImageLayout layout, VkSampler smp)
        {
            ii[binding] = {smp, view, layout};
            wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = mDset[p]; wr[n].dstBinding = binding;
            wr[n].descriptorCount = 1; wr[n].descriptorType = type; wr[n].pImageInfo = &ii[binding];
            ++n;
        };
        const VkImageLayout colRead = colorReadLayout();
        if (mVol[0][0].image)
        {
            for (uint32_t i = 0; i < 4u; ++i)
            {
                img(kBindVolRead + i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, mVol[p][i].view, VK_IMAGE_LAYOUT_GENERAL, mSampler);
                img(kBindVolWrite + i, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, mVol[p][i].view, VK_IMAGE_LAYOUT_GENERAL, VK_NULL_HANDLE);
                img(kBindHist + i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, mVol[p ^ 1u][i].view, VK_IMAGE_LAYOUT_GENERAL, mSampler);
            }
            for (uint32_t i = 0; i < 2u; ++i)
            {
                img(kBindVolRead + 4u + i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, mPost[i].view, VK_IMAGE_LAYOUT_GENERAL, mSampler);
                img(kBindVolWrite + 4u + i, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, mPost[i].view, VK_IMAGE_LAYOUT_GENERAL, VK_NULL_HANDLE);
            }
            if (mFront[0].image)
            {
                for (uint32_t i = 0; i < 5u; ++i)
                    img(kBindFront + i, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mFront[i].view, colRead, VK_NULL_HANDLE);
                img(kBindDepth, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mFrontDepth.view, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL, VK_NULL_HANDLE);
                img(kBindLit, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mLit.view, VK_IMAGE_LAYOUT_GENERAL, VK_NULL_HANDLE);
            }
            else if (mDummyCol.view && mDummyUint.view && mDummyDepth.view)
            {
                for (uint32_t i = 0; i < 4u; ++i)
                    img(kBindFront + i, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mDummyCol.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_NULL_HANDLE);
                img(kBindFront + 4u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mDummyUint.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_NULL_HANDLE);
                img(kBindDepth, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mDummyDepth.view, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL, VK_NULL_HANDLE);
                img(kBindLit, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mDummyCol.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_NULL_HANDLE);
            }
            if (mColFar.view)
                img(kBindColFar, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mColFar.view, colRead, VK_NULL_HANDLE);
            if (mAvOcc.view)
            {
                const VkImageView tileV = (mActiveSlot == 0u && mMbTileOccView) ? mMbTileOccView : mAvOcc.view;
                const VkImageLayout tileLay = (mActiveSlot == 0u && mMbTileOccView) ? VK_IMAGE_LAYOUT_GENERAL : colRead;
                img(kBindTileOcc, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, tileV, tileLay, VK_NULL_HANDLE);
                img(kBindAvOcc, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mAvOcc.view, colRead, VK_NULL_HANDLE);
            }
        }
        VkDescriptorBufferInfo bi{mParams.buffer, 0, sizeof(Params)};
        if (mParams.buffer)
        {
            wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = mDset[p]; wr[n].dstBinding = kBindParams;
            wr[n].descriptorCount = 1; wr[n].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; wr[n].pBufferInfo = &bi;
            ++n;
        }
        if (n) vkUpdateDescriptorSets(mCtx->device(), n, wr, 0, nullptr);
    }
    // STAGE C's set (the deferred set's twin): b0-b3 the front surface (G0-G3's encoding), b4 its depth, b5 the lit
    // colour, b6 the glow placeholder. (Called with no frame in flight using it: init, or after ensureTargets' wait.)
    mXluWritten = false;
    if (mXluSet && mFront[0].image && mLit.arrayView && mGlowDummy.arrayView)
    {
        VkDescriptorImageInfo ii[7]{};
        VkWriteDescriptorSet wr[7]{};
        for (uint32_t i = 0; i < 7u; ++i)
        {
            const bool storage = i >= 5u;
            // (every binding the 2D_ARRAY view: the deferred kernel's texture2DArray / image2DArray)
            ii[i].imageView = i < 4u ? mFront[i].arrayView : i == 4u ? mFrontDepth.arrayView
                            : i == 5u ? mLit.arrayView : mGlowDummy.arrayView;
            ii[i].imageLayout = i == 4u ? VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL
                              : i < 4u ? colorReadLayout() : VK_IMAGE_LAYOUT_GENERAL;
            wr[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[i].dstSet = mXluSet; wr[i].dstBinding = i;
            wr[i].descriptorCount = 1;
            wr[i].descriptorType = storage ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            wr[i].pImageInfo = &ii[i];
        }
        vkUpdateDescriptorSets(mCtx->device(), 7, wr, 0, nullptr);
        mXluWritten = true;
    }
    if (mScanSet && mFrontDepth.view && mLightCmd.buffer)
    {
        VkDescriptorImageInfo si{VK_NULL_HANDLE, mFrontDepth.view, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL};
        VkDescriptorBufferInfo sb{mLightCmd.buffer, 0, 24u};
        VkWriteDescriptorSet sw[2]{};
        sw[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; sw[0].dstSet = mScanSet; sw[0].dstBinding = 0;
        sw[0].descriptorCount = 1; sw[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; sw[0].pImageInfo = &si;
        sw[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; sw[1].dstSet = mScanSet; sw[1].dstBinding = 1;
        sw[1].descriptorCount = 1; sw[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; sw[1].pBufferInfo = &sb;
        vkUpdateDescriptorSets(mCtx->device(), 2, sw, 0, nullptr);
    }
}

void LLCleanBlendSplitVK::syncDeferSet(VkDescriptorSet src, uint64_t gen, bool clock)
{
    if (!mXluSet || !src || !mCtx || gen == mXluGen) return;
    // The renderer rewrote its deferred set (a new froxel / grid / reservoir buffer, the view ring): copy b7-b12
    // again (b11 retired, #1713: the deferred set layout leaves it out). Rare (resize, a feature's first buffer); the set may be in flight -- one device wait.
    if (mXluGen != ~0ull) vkDeviceWaitIdle(mCtx->device());
    VkCopyDescriptorSet cp[6]{};
    uint32_t n = 0;
    for (uint32_t bnd = 7; bnd <= 12; ++bnd)
    {
        if (bnd == 7 && !clock) continue;   // (b7 exists only with the shader clock on)
        if (bnd == 11u) continue;           // (#1713: retired -- LLCleanRendererVK::kDeferBindingRetired)
        cp[n].sType = VK_STRUCTURE_TYPE_COPY_DESCRIPTOR_SET;
        cp[n].srcSet = src; cp[n].srcBinding = bnd;
        cp[n].dstSet = mXluSet; cp[n].dstBinding = bnd;
        cp[n].descriptorCount = 1;
        ++n;
    }
    vkUpdateDescriptorSets(mCtx->device(), 0, nullptr, n, cp);
    mXluGen = gen;
}

void LLCleanBlendSplitVK::beginFrame(VkCommandBuffer cmd, const Params& p)
{
    if (!mParams.buffer) return;
    mParity ^= 1u;
    // last frame's uniform reads -> this update -> this frame's reads
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdUpdateBuffer(cmd, mParams.buffer, 0, sizeof(Params), &p);
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_UNIFORM_READ_BIT);
    if (mFresh || mFrontFresh || mDummyFresh)
    {
        // New targets: storage images stay GENERAL; color-attachment targets stay GENERAL on NVIDIA and use
        // COLOR_ATTACHMENT_OPTIMAL / SHADER_READ_ONLY_OPTIMAL on AMD/Intel to preserve DCC/CCS compression.
        VkImageMemoryBarrier2 b[28]{};
        uint32_t n = 0;
        auto toLayout = [&](const GpuImage& im, VkImageLayout lay, VkImageAspectFlags asp = VK_IMAGE_ASPECT_COLOR_BIT)
        {
            b[n].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            b[n].srcStageMask = VK_PIPELINE_STAGE_2_NONE;
            const bool readOnly = (lay == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                                || lay == VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL);
            b[n].dstStageMask = readOnly
                ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT
                : (VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
            b[n].dstAccessMask = readOnly
                ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT
                : (VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT
                   | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
            b[n].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b[n].newLayout = lay;
            b[n].image = im.image;
            b[n].subresourceRange = {asp, 0, 1, 0, 1};
            ++n;
        };
        if (mFresh)
        {
            for (uint32_t q = 0; q < 2u; ++q) for (uint32_t i = 0; i < 4u; ++i) toLayout(mVol[q][i], VK_IMAGE_LAYOUT_GENERAL);
            for (uint32_t i = 0; i < 2u; ++i) toLayout(mPost[i], VK_IMAGE_LAYOUT_GENERAL);
            if (mColFar.image) toLayout(mColFar, colorReadLayout());
            if (mAvOcc.image) toLayout(mAvOcc, colorReadLayout());
            mFresh = false;
        }
        if (mFrontFresh)
        {
            if (mFront[0].image)
            {
                for (uint32_t i = 0; i < 5u; ++i) toLayout(mFront[i], colorReadLayout());
                toLayout(mLit, VK_IMAGE_LAYOUT_GENERAL);
                if (mGlowDummy.image) toLayout(mGlowDummy, VK_IMAGE_LAYOUT_GENERAL);
            }
            mFrontFresh = false;
        }
        if (mDummyFresh)
        {
            if (mDummyCol.image) toLayout(mDummyCol, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            if (mDummyUint.image) toLayout(mDummyUint, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            if (mDummyDepth.image) toLayout(mDummyDepth, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);
            mDummyFresh = false;
        }
        if (n)
        {
            VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; d.imageMemoryBarrierCount = n; d.pImageMemoryBarriers = b;
            vkCmdPipelineBarrier2(cmd, &d);
        }
    }
}

void LLCleanBlendSplitVK::bindSet(VkCommandBuffer cmd) const
{
    if (mDset[mParity]) vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mDset[mParity], 0, nullptr);
}

void LLCleanBlendSplitVK::bindSetMb(VkCommandBuffer cmd) const
{
    if (mDset[mParity] && mLayoutMb)
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayoutMb, 3, 1, &mDset[mParity], 0, nullptr);
}

void LLCleanBlendSplitVK::setMbTileOcc(VkImageView view)
{
    if (mActiveSlot != 0u) return;
    if (mMbTileOccView == view) return;
    if (mCtx && mDset[0] && mMbTileOccView != VK_NULL_HANDLE)
        vkDeviceWaitIdle(mCtx->device());
    mMbTileOccView = view;
    writeSets();
}

void LLCleanBlendSplitVK::beginAvOcc(VkCommandBuffer cmd)
{
    if (!mReady || !mAvOcc.image || !mLive[P_AV_OCC]) return;
    if (mUseGeneral)
        bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    else
    {
        VkImageMemoryBarrier2 ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        ib.srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        ib.srcAccessMask = 0;
        ib.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        ib.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        ib.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        ib.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ib.image = mAvOcc.image;
        ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &ib;
        vkCmdPipelineBarrier2(cmd, &d);
    }
    VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = mAvOcc.view; ca.imageLayout = colorAttLayout();
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    ca.clearValue.color = {{1e20f, 1e20f, 1e20f, 1e20f}};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mVw * 2u, mVh * 2u}}; ri.layerCount = 1;
    ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.f, 0.f, (float)(mVw * 2u), (float)(mVh * 2u), 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {mVw * 2u, mVh * 2u}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
}

void LLCleanBlendSplitVK::endAvOcc(VkCommandBuffer cmd)
{
    vkCmdEndRendering(cmd);
    if (mUseGeneral)
        bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    else
    {
        VkImageMemoryBarrier2 ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        ib.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        ib.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        ib.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        ib.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        ib.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ib.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        ib.image = mAvOcc.image;
        ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &ib;
        vkCmdPipelineBarrier2(cmd, &d);
    }
}

void LLCleanBlendSplitVK::recordVolume(VkCommandBuffer cmd, VkDescriptorSet rtSet, bool occCull, bool zMinCull, bool hasAvOcc)
{
    if (!mReady || !mVol[0][0].image || !mColFar.image || !mLive[P_COL_FAR]) return;
    const bool rt = rtSet && mLive[P_VOLUME_RT] && mLayoutRt;
    // Update bs.tile.y bit 0 (active-column culling), bit 1 (front-Z empty-air culling), bit 2 (uBsAvOcc valid).
    const bool occOn = occCull && mActiveSlot == 0u && mMbTileOccView && mAvOcc.image;
    const uint32_t occFlag = (occOn ? 1u : 0u) | ((occOn && zMinCull) ? 2u : 0u) | ((occOn && hasAvOcc) ? 4u : 0u);
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0,
                 VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdUpdateBuffer(cmd, mParams.buffer, offsetof(Params, tile) + sizeof(uint32_t), sizeof(uint32_t), &occFlag);
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_UNIFORM_READ_BIT);
    // the previous readers of this parity's lighting / the tail / mColFar -> this pass's writes
    if (mUseGeneral)
        bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                     VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    else
    {
        VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        mb.srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        mb.srcAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        mb.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        mb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        VkImageMemoryBarrier2 ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        ib.srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        ib.srcAccessMask = 0;
        ib.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        ib.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        ib.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        ib.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ib.image = mColFar.image;
        ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        d.memoryBarrierCount = 1; d.pMemoryBarriers = &mb;
        d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &ib;
        vkCmdPipelineBarrier2(cmd, &d);
    }
    // Stage A0: precompute each (x, y) column's 3x3 farthest opaque view depth ONCE (W x H) instead of 64x per slice.
    {
        VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        ca.imageView = mColFar.view; ca.imageLayout = colorAttLayout();
        ca.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo cri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        cri.renderArea = {{0, 0}, {mVw, mVh}}; cri.layerCount = 1;
        cri.colorAttachmentCount = 1; cri.pColorAttachments = &ca;
        vkCmdBeginRendering(cmd, &cri);
        const VkViewport cvp{0.f, 0.f, (float)mVw, (float)mVh, 0.f, 1.f};
        const VkRect2D csc{{0, 0}, {mVw, mVh}};
        vkCmdSetViewport(cmd, 0, 1, &cvp);
        vkCmdSetScissor(cmd, 0, 1, &csc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_COL_FAR]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mDset[mParity], 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
        if (mUseGeneral)
            bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                         VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        else
        {
            VkImageMemoryBarrier2 ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
            ib.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
            ib.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
            ib.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            ib.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
            ib.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            ib.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            ib.image = mColFar.image;
            ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &ib;
            vkCmdPipelineBarrier2(cmd, &d);
        }
    }
    const uint32_t vw = mVw * mTilesX, vh = mVh * mTilesY;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {vw, vh}}; ri.layerCount = 1;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.f, 0.f, (float)vw, (float)vh, 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {vw, vh}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, rt ? mLive[P_VOLUME_RT] : mLive[P_VOLUME]);
    if (rt)
    {
        const VkDescriptorSet s[2] = {mDset[mParity], rtSet};
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayoutRt, 2, 2, s, 0, nullptr);
    }
    else vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mDset[mParity], 0, nullptr);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
    // the stores -> stages B (none), C and D's sampled reads, next frame's history read
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void LLCleanBlendSplitVK::prepPick(VkCommandBuffer cmd)
{
    // last frame's reads of the depth (C compute, D fragment) -> this round's clear + writes; its contents are dropped
    // (UNDEFINED: it is cleared)
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | kDepthStages;
    b.srcAccessMask = 0;
    b.dstStageMask = kDepthStages;
    b.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; b.newLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    b.image = mFrontDepth.image;
    b.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
}

void LLCleanBlendSplitVK::beginPick(VkCommandBuffer cmd)
{
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = mFrontDepth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    da.clearValue.depthStencil = {0.f, 0u};   // (reversed-Z: the far plane)
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mW, mH}}; ri.layerCount = 1;
    ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.f, 0.f, (float)mW, (float)mH, 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {mW, mH}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
}

void LLCleanBlendSplitVK::endPick(VkCommandBuffer cmd)
{
    vkCmdEndRendering(cmd);
}

void LLCleanBlendSplitVK::prepFront(VkCommandBuffer cmd)
{
    // B1's depth writes -> B2's EQUAL depth tests (staying in DEPTH_ATTACHMENT_OPTIMAL: no layout transition, depth
    // decompression or ZCULL teardown before B2), plus last frame's reads of F0-F4 (C compute, D fragment) -> B2's
    // clear + colour writes.
    if (mUseGeneral)
    {
        VkMemoryBarrier2 mb[2]{};
        mb[0].sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        mb[0].srcStageMask = kDepthStages; mb[0].srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        mb[0].dstStageMask = kDepthStages; mb[0].dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
        mb[1].sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        mb[1].srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        mb[1].srcAccessMask = 0;
        mb[1].dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        mb[1].dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT;
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; d.memoryBarrierCount = 2; d.pMemoryBarriers = mb;
        vkCmdPipelineBarrier2(cmd, &d);
    }
    else
    {
        VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        mb.srcStageMask = kDepthStages; mb.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        mb.dstStageMask = kDepthStages; mb.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
        VkImageMemoryBarrier2 ib[5]{};
        for (uint32_t i = 0; i < 5u; ++i)
        {
            ib[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            ib[i].srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            ib[i].srcAccessMask = 0;
            ib[i].dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
            ib[i].dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT;
            ib[i].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            ib[i].newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            ib[i].image = mFront[i].image;
            ib[i].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        }
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        d.memoryBarrierCount = 1; d.pMemoryBarriers = &mb;
        d.imageMemoryBarrierCount = 5; d.pImageMemoryBarriers = ib;
        vkCmdPipelineBarrier2(cmd, &d);
    }
}

void LLCleanBlendSplitVK::beginFront(VkCommandBuffer cmd)
{
    VkRenderingAttachmentInfo ca[5]{};
    for (uint32_t i = 0; i < 5u; ++i)
    {
        ca[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        ca[i].imageView = mFront[i].view;
        ca[i].imageLayout = colorAttLayout();
        // (F2, surface flags = SURF_NONE, and F4, the identity = 0, are cleared so stale pixels from earlier frames
        //  never pass deferHasSurface in stage C or match an identity in stage D)
        ca[i].loadOp = (i == 2u || i == 4u) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        ca[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        ca[i].clearValue.color = {{0.f, 0.f, 0.f, 0.f}};
    }
    // the pick's depth stays in DEPTH_ATTACHMENT_OPTIMAL (EQUAL, depthWrite=false, STORE preserves it for C / D)
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = mFrontDepth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mW, mH}}; ri.layerCount = 1;
    ri.colorAttachmentCount = 5; ri.pColorAttachments = ca; ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.f, 0.f, (float)mW, (float)mH, 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {mW, mH}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
}

void LLCleanBlendSplitVK::endFront(VkCommandBuffer cmd)
{
    vkCmdEndRendering(cmd);
}

void LLCleanBlendSplitVK::publishFront(VkCommandBuffer cmd)
{
    // B2's F0-F4 writes + mFrontDepth (DEPTH_ATTACHMENT_OPTIMAL -> DEPTH_READ_ONLY_OPTIMAL) -> C (compute) and D
    // (fragment) sampled reads.
    if (mUseGeneral)
    {
        VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        mb.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        mb.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        mb.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        mb.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        VkImageMemoryBarrier2 ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        ib.srcStageMask = kDepthStages;
        ib.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
        ib.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        ib.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        ib.oldLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        ib.newLayout = VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL;
        ib.image = mFrontDepth.image;
        ib.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        d.memoryBarrierCount = 1; d.pMemoryBarriers = &mb;
        d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &ib;
        vkCmdPipelineBarrier2(cmd, &d);
    }
    else
    {
        VkImageMemoryBarrier2 ib[6]{};
        for (uint32_t i = 0; i < 5u; ++i)
        {
            ib[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            ib[i].srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
            ib[i].srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
            ib[i].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            ib[i].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
            ib[i].oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            ib[i].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            ib[i].image = mFront[i].image;
            ib[i].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        }
        ib[5].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        ib[5].srcStageMask = kDepthStages;
        ib[5].srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
        ib[5].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        ib[5].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        ib[5].oldLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        ib[5].newLayout = VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL;
        ib[5].image = mFrontDepth.image;
        ib[5].subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        d.imageMemoryBarrierCount = 6; d.pImageMemoryBarriers = ib;
        vkCmdPipelineBarrier2(cmd, &d);
    }
}

void LLCleanBlendSplitVK::recordFrontScan(VkCommandBuffer cmd)
{
    if (!mReady || !mLive[P_FRONT_SCAN] || !mScanLayout || !mScanSet || !mLightCmd.buffer || !mW || !mH) return;
    // Previous frame's indirect read / scan write -> fill zero -> scan write -> indirect dispatch read.
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, 0,
                 VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdFillBuffer(cmd, mLightCmd.buffer, 0, 24u, 0u);
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mLive[P_FRONT_SCAN]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mScanLayout, 0, 1, &mScanSet, 0, nullptr);
    const uint32_t wh[2] = {mW, mH};
    vkCmdPushConstants(cmd, mScanLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(wh), wh);
    vkCmdDispatch(cmd, (mW + 31u) / 32u, (mH + 31u) / 32u, 1u);
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT, VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT);
}

void LLCleanBlendSplitVK::beginLight(VkCommandBuffer cmd)
{
    // last frame's reads of the lit colour (D) -> this frame's stores; the front depth -> the kernel's sampled reads
    // (endPick published it to the fragment stage only); pass 14's RT forward reflection and the light pass's froxel
    // masks, written by compute earlier this frame -> this compute's reads
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT
                      | VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                 VK_ACCESS_2_SHADER_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT);
}

void LLCleanBlendSplitVK::endLight(VkCommandBuffer cmd)
{
    // the kernel's stores of the lit colour -> D's sampled reads
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void LLCleanBlendSplitVK::recordSlice(VkCommandBuffer cmd)
{
    if (!mReady || !mLive[P_SLICE] || !mVol[0][0].image) return;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_SLICE]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mDset[mParity], 0, nullptr);
    vkCmdDraw(cmd, 3, 1, 0, 0);
}

void LLCleanBlendSplitVK::freeTargets()
{
    if (!mCtx) return;
    for (auto& row : mVol) for (GpuImage& t : row) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
    for (GpuImage& t : mPost) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
    if (mColFar.image) { mCtx->destroyImage(mColFar); mColFar = GpuImage{}; }
    if (mAvOcc.image) { mCtx->destroyImage(mAvOcc); mAvOcc = GpuImage{}; }
    for (GpuImage& t : mFront) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
    if (mFrontDepth.image) { mCtx->destroyImage(mFrontDepth); mFrontDepth = GpuImage{}; }
    if (mLit.image) { mCtx->destroyImage(mLit); mLit = GpuImage{}; }
    if (mGlowDummy.image) { mCtx->destroyImage(mGlowDummy); mGlowDummy = GpuImage{}; }
    mXluWritten = false;
    mVw = mVh = mVd = mW = mH = 0;
    mFresh = true;
    mFrontFresh = true;
}

VkResult LLCleanBlendSplitVK::createSetLayout(VkDevice dev, VkDescriptorSetLayout* out, const char* name)
{
    VkDescriptorSetLayoutBinding sb[kBindCount]{};
    for (uint32_t i = 0; i < kBindCount; ++i)
    {
        sb[i].binding = i;
        sb[i].descriptorCount = 1;
        sb[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        if (i == kBindParams) sb[i].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        else if (i < kBindFront || (i >= kBindHist && i < kBindColFar)) sb[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        else if (i < kBindVolWrite || i == kBindColFar || i == kBindTileOcc || i == kBindAvOcc) sb[i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        else sb[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    }
    VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    lci.bindingCount = kBindCount; lci.pBindings = sb;
    return vkdCreateSetLayout(dev, &lci, out, name);
}

void LLCleanBlendSplitVK::swapSlot(SlotState& o)
{
    std::swap(mDset[0], o.dset[0]); std::swap(mDset[1], o.dset[1]);
    std::swap(mXluSet, o.xluSet); std::swap(mScanSet, o.scanSet);
    std::swap(mXluWritten, o.xluWritten); std::swap(mXluGen, o.xluGen);
    for (uint32_t p = 0; p < 2u; ++p) for (uint32_t i = 0; i < 4u; ++i) std::swap(mVol[p][i], o.vol[p][i]);
    for (uint32_t i = 0; i < 2u; ++i) std::swap(mPost[i], o.post[i]);
    std::swap(mColFar, o.colFar);
    std::swap(mAvOcc, o.avOcc);
    std::swap(mMbTileOccView, o.mbTileOccView);
    for (uint32_t i = 0; i < 5u; ++i) std::swap(mFront[i], o.front[i]);
    std::swap(mFrontDepth, o.frontDepth); std::swap(mLit, o.lit); std::swap(mGlowDummy, o.glowDummy);
    std::swap(mVw, o.vw); std::swap(mVh, o.vh); std::swap(mVd, o.vd);
    std::swap(mTilesX, o.tilesX); std::swap(mTilesY, o.tilesY); std::swap(mW, o.w); std::swap(mH, o.h);
    std::swap(mParity, o.parity); std::swap(mFresh, o.fresh); std::swap(mFrontFresh, o.frontFresh); std::swap(mRetryAt, o.retryAt);
}

void LLCleanBlendSplitVK::selectSlot(uint32_t slot)
{
    slot = std::min(slot, kSlots - 1u);
    if (slot == mActiveSlot) return;
    swapSlot(mStore[mActiveSlot]);   // the members -> the old slot's store (the members are an empty husk now)
    swapSlot(mStore[slot]);          // the new slot's store -> the members (its store keeps the husk)
    mActiveSlot = slot;
    // (a slot's first use: its own sets -- never in flight yet; the params binding written now, the images by
    //  ensureTargets once they exist)
    if (mDsl && !mDset[0] && mCtx)
    {
        if (mPool.allocate(mDsl, &mDset[0]) != VK_SUCCESS || mPool.allocate(mDsl, &mDset[1]) != VK_SUCCESS)
        {
            mDset[0] = mDset[1] = VK_NULL_HANDLE;
            LL_WARNS("VKBlendSplit") << "split transparency: slot " << slot << "'s sets could not be allocated" << LL_ENDL;
        }
        if (mDslDefer && !mXluSet && mXluPool.allocate(mDslDefer, &mXluSet) != VK_SUCCESS) mXluSet = VK_NULL_HANDLE;
        if (mScanDsl && !mScanSet && mScanPool.allocate(mScanDsl, &mScanSet) != VK_SUCCESS) mScanSet = VK_NULL_HANDLE;
        mXluWritten = false;
        mXluGen = ~0ull;
        writeSets();
    }
}

uint64_t LLCleanBlendSplitVK::slotBytes(uint32_t slot) const
{
    if (slot >= kSlots || slot == mActiveSlot) return 0;
    const SlotState& o = mStore[slot];
    const uint64_t vol = o.vol[0][0].image ? (uint64_t)o.vw * o.vh * o.vd * 8u * 10u : 0u;
    const uint64_t fr = o.front[0].image ? (uint64_t)o.w * o.h * (4u + 8u + 4u + 4u + 8u + 4u + 8u) : 0u;
    return vol + fr;
}

void LLCleanBlendSplitVK::freeSlot(uint32_t slot)
{
    if (!mCtx || slot >= kSlots || slot == mActiveSlot) return;
    SlotState& o = mStore[slot];
    for (auto& row : o.vol) for (GpuImage& t : row) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
    for (GpuImage& t : o.post) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
    if (o.colFar.image) { mCtx->destroyImage(o.colFar); o.colFar = GpuImage{}; }
    if (o.avOcc.image) { mCtx->destroyImage(o.avOcc); o.avOcc = GpuImage{}; }
    for (GpuImage& t : o.front) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
    if (o.frontDepth.image) { mCtx->destroyImage(o.frontDepth); o.frontDepth = GpuImage{}; }
    if (o.lit.image) { mCtx->destroyImage(o.lit); o.lit = GpuImage{}; }
    if (o.glowDummy.image) { mCtx->destroyImage(o.glowDummy); o.glowDummy = GpuImage{}; }
    o.xluWritten = false;
    o.vw = o.vh = o.vd = o.w = o.h = 0;
    o.fresh = true;
    o.frontFresh = true;
}

void LLCleanBlendSplitVK::destroyStage(VkDevice dev)
{
    for (VkPipeline& p : mStage)
    {
        if (p) { vkForgetPipeline(p); vkDestroyPipeline(dev, p, nullptr); }
        p = VK_NULL_HANDLE;
    }
}

void LLCleanBlendSplitVK::destroyPipelines(VkDevice dev)
{
    vkDeviceWaitIdle(dev);
    for (VkPipeline& p : mLive)
    {
        if (p) { vkForgetPipeline(p); vkDestroyPipeline(dev, p, nullptr); }
        p = VK_NULL_HANDLE;
    }
    mReady = false;
}

void LLCleanBlendSplitVK::destroy(VkDevice dev)
{
    if (!dev) return;
    cancelJobs();
    for (PipelineJobSlot& j : mSlot) j.wait();
    mInRound = false;
    destroyStage(dev);
    destroyPipelines(dev);   // (waits for the device)
    if (mLayout) { vkDestroyPipelineLayout(dev, mLayout, nullptr); mLayout = VK_NULL_HANDLE; }
    if (mLayoutRt) { vkDestroyPipelineLayout(dev, mLayoutRt, nullptr); mLayoutRt = VK_NULL_HANDLE; }
    if (mLayoutMb) { vkDestroyPipelineLayout(dev, mLayoutMb, nullptr); mLayoutMb = VK_NULL_HANDLE; }
    mBuiltKey = ~0ull;
    for (VkFormat& f : mBuiltFormats) f = VK_FORMAT_UNDEFINED;
    mWantRt = mWantMb = false;
    freeTargets();
    for (uint32_t k = 0; k < kSlots; ++k)
    {
        freeSlot(k);
        mStore[k] = SlotState{};   // (its sets die with the pools below)
    }
    mActiveSlot = 0;
    if (mParams.buffer && mCtx) { mCtx->destroyBuffer(mParams); mParams = GpuBuffer{}; }
    if (mLightCmd.buffer && mCtx) { mCtx->destroyBuffer(mLightCmd); mLightCmd = GpuBuffer{}; }
    if (mDummyCol.image && mCtx) { mCtx->destroyImage(mDummyCol); mDummyCol = GpuImage{}; }
    if (mDummyUint.image && mCtx) { mCtx->destroyImage(mDummyUint); mDummyUint = GpuImage{}; }
    if (mDummyDepth.image && mCtx) { mCtx->destroyImage(mDummyDepth); mDummyDepth = GpuImage{}; }
    mDummyFresh = true;
    if (mScanLayout) { vkDestroyPipelineLayout(dev, mScanLayout, nullptr); mScanLayout = VK_NULL_HANDLE; }
    mScanPool.destroy();
    if (mScanDsl) { vkdDestroySetLayout(dev, mScanDsl); mScanDsl = VK_NULL_HANDLE; }
    mScanSet = VK_NULL_HANDLE;
    if (mSampler) { vkDestroySampler(dev, mSampler, nullptr); mSampler = VK_NULL_HANDLE; }
    mPool.destroy();
    mXluPool.destroy();
    mXluSet = VK_NULL_HANDLE;
    mXluGen = ~0ull;
    mDslDefer = VK_NULL_HANDLE;   // (the renderer's: not destroyed here)
    if (mDsl) vkdDestroySetLayout(dev, mDsl);
    mDsl = VK_NULL_HANDLE; mDset[0] = mDset[1] = VK_NULL_HANDLE;
}
