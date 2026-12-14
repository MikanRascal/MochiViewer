/**
 * @file llcleanalphamboitvk.h
 * @brief Moment-based order-independent transparency (RenderVKAlphaMBOIT) for the Vulkan clean
 *        renderer's STATIC (non-avatar) alpha-blended surfaces.
 *
 * After Muenstermann, Krumpen, Klein and Peters 2018, "Moment-Based Order-Independent Transparency"
 * (Proc. ACM CGIT 1(1)), implemented from the paper (clean_mboit.glsl has the passes and the maths).
 * Per water side, outside the pass-2 scope:
 *   beginMoments / endMoments   pass 1: the static alpha list into the moment targets (additive, render
 *                               or half resolution; the scene depth is tested in the FS: #731 tolerance)
 *                               + the nearest layer's warped depth (MIN): every T is relative to it
 *   recordCutoff                pass 2: fullscreen, the cutoff depth (shaded T below eps) (+ the opaque depth)
 *   beginShade / endShade       pass 3: the alpha lists again with the split transparency's D under MBOIT
 *                               (LLCleanBlendSplitVK), early-Z against the cutoff depth, into the colour / glow
 *                               sums and the multiplicative revealage (#1678: no lit shade of MBOIT's own)
 * and inside the pass-2 scope, at the static list's place in the blend order:
 *   recordResolve               the composite over the scene (+ glow, + the reactive mask)
 * The renderer draws the lists (its buffers, counters, VS streams, draw sets) with momentsPipe() / momentsRigPipe()
 * (#1678: the RIGGED lists -- avatar alpha -- too, the rigged VS) and the split's D; the static lists' world-only VS
 * (CLEAN_VS_MB_WORLD) collapses the worn rigid attachments, which the renderer draws sorted (AVD_PREPASS_PUSH) after
 * the resolve.
 *
 * PARAMS: a 64-byte uniform block in the module's set, written in the command stream (writeParams:
 * vkCmdUpdateBuffer, outside any scope, before the first pass of the frame) -- never by the host while
 * a frame in flight may read it.
 *
 * MEMORY (bounded, render size; freed after ~10 s unused and with the mode off): moments 24 B / moment px
 * (mode 1: RGBA32F + RG32F) or 32 B (mode 2: 2 x RGBA32F), + 4 B the nearest layer (R32F, MIN), at render or
 * half resolution, + 4 B cutoff
 * depth + 18 B shade sums (2 x RGBA16F + R16F) per render px. Dedicated allocations: the G-buffer --
 * the obvious dead target -- is NOT dead in this window whenever one-frame-latency GI runs (its async
 * q_gi_lag segment samples G0..G3 until after pass 2) or DLSS Ray Reconstruction reads its guides after
 * the resolve; see agents/claude_mboit_report.md. An allocation failure returns false (the sorted path
 * that frame), logged, retried in 5 s.
 *
 * Never in stereo, snapshots, debug views / Highlight Transparent or orthographic views (the renderer
 * keeps the sorted path there).
 */
#ifndef LL_LLCLEANALPHAMBOITVK_H
#define LL_LLCLEANALPHAMBOITVK_H

#include "vk_device.h"
#include "vk_descpool.h"
#include "vk_pipeline.h"

#include <cstdint>

class LLCleanAlphaMBOITVK
{
public:
    struct Build
    {
        VkDeviceContext* ctx = nullptr;
        GraphicsPipelineDesc statDesc[1];   // the live LIT_ALPHA state (plain, mDrawLayout)
        // (#1678) the live LIT_RIG_ALPHA state: the rigged lists' moments (avatar alpha in MBOIT); no layout: not built
        GraphicsPipelineDesc rigDesc;
        uint32_t mode = 1;                  // 1 = 4 power moments, 2 = 6 power moments, 3 = AVBOIT 16-slice
        VkDescriptorSetLayout dslDraw0 = VK_NULL_HANDLE, dslDraw1 = VK_NULL_HANDLE;
        uint32_t pushBytes = 16;
        const VkSpecializationInfo* spec = nullptr;      // the lit FS's live specialization
        uint64_t specKey = 0;
        bool generic = false;
        VkFormat hdrFormat = VK_FORMAT_UNDEFINED, glowFormat = VK_FORMAT_UNDEFINED;
        VkFormat reactFormat = VK_FORMAT_UNDEFINED, depthFormat = VK_FORMAT_UNDEFINED;
    };
    // The params block (clean_mboit.glsl MbParamsBlock, std140).
    struct Params
    {
        float warp[4];
        float knobs[4];
        uint32_t sizes[4];
        uint32_t flags[4];
    };
    static_assert(sizeof(Params) == 64, "clean_mboit.glsl MbParamsBlock");

    static constexpr VkFormat kMomAFormat     = VK_FORMAT_R32G32B32A32_SFLOAT;
    static constexpr VkFormat kMomB1Format    = VK_FORMAT_R32G32_SFLOAT;          // mode 1: b0, count
    static constexpr VkFormat kMomB2Format    = VK_FORMAT_R32G32B32A32_SFLOAT;    // mode 2: b0, b5, b6, count
    static constexpr VkFormat kAvSliceFormat  = VK_FORMAT_R16G16B16A16_SFLOAT;    // mode 3: 4x4 optical-depth slices
    static constexpr VkFormat kAvBoundsFormat = VK_FORMAT_R32G32_SFLOAT;          // mode 3: per-cell (wLo, wHi)
    static constexpr VkFormat kSumFormat      = VK_FORMAT_R16G16B16A16_SFLOAT;
    static constexpr VkFormat kRevealFormat = VK_FORMAT_R16_SFLOAT;
    // The nearest layer's warped depth per moment texel (MIN blend; clean_mboit.glsl mbNearRef): fp32, an fp16
    // depth drifts the reference by up to half an ulp of the warp.
    static constexpr VkFormat kNearFormat   = VK_FORMAT_R32_SFLOAT;
    // Per-pixel 12-knot 1D transmittance LUT (RGBA32UI, written by P_CUTOFF at render resolution):
    // .x = packUnorm2x16((zn, zEnd) mapped from [-1,1] to [0,1]), or 0 for single-layer/empty (T=1);
    // .y/.z/.w = 12 packed 8-bit knots of T_rel(z) across [zn, zEnd].
    static constexpr VkFormat kNearFnFormat  = VK_FORMAT_R32G32B32A32_UINT;
    static constexpr VkFormat kHalfCutFormat = VK_FORMAT_R32_SFLOAT;
    static constexpr uint32_t kSlots = 2;     // slot 0: pre-water / merged; slot 1: post-water (dual-slot overlap)
    static constexpr uint32_t kShadeTargets = 3; // [0] colour sum, [1] glow sum, [2] revealage (shared sequentially)

    LLCleanAlphaMBOITVK() = default;
    ~LLCleanAlphaMBOITVK() = default;   // destroy() is explicit
    LLCleanAlphaMBOITVK(const LLCleanAlphaMBOITVK&) = delete;
    LLCleanAlphaMBOITVK& operator=(const LLCleanAlphaMBOITVK&) = delete;

    // True when the set for b.mode is installed (background compile on first use / key change).
    // NEVER BLOCKS: one background job per pipeline (a log line at each start and finish, with its wall time);
    // the new set is installed only when every job of the round finished.
    bool ensurePipelines(const Build& b);
    bool pipelinesPending() const;
    // Stop the running jobs from starting more compiles (a compile already in the driver finishes).
    void cancelJobs();
    // half: the moments at half resolution; wantDual: allocate second water-split slot lazily. False: the sorted path this frame.
    bool ensureTargets(VkDeviceContext* ctx, uint32_t mode, uint32_t rw, uint32_t rh, bool half,
                       VkImageView frontDepthView = VK_NULL_HANDLE, bool wantDual = true);
    // (#1678: no lit shade of its own -- pass 3 is the split transparency's D under MBOIT, LLCleanBlendSplitVK
    //  blendMbPipe / blendMbRigPipe; the lit tiers -- full, cheap, ray-query, 0.71-0.95M SPIR-V words each -- are gone)
    enum Pipe : uint32_t { P_MOMENTS = 0, P_MOMENTS_AV, P_MOMENTS_RIG, P_MOM_DEPTH, P_TILE_SCAN, P_CUTOFF, P_CUTOFF_HALF, P_RESOLVE, P_COUNT };
    VkPipeline momentsPipe() const { return mReady ? mLive[P_MOMENTS] : VK_NULL_HANDLE; }
    // worn-rigid static attachments over mAvDepth (no CLEAN_VS_MB_WORLD collapse)
    VkPipeline momentsAvPipe() const { return mReady ? mLive[P_MOMENTS_AV] : VK_NULL_HANDLE; }
    // the rigged lists' moments (null: not built -- the rigged lists stay sorted on the split's D)
    VkPipeline momentsRigPipe() const { return mReady ? mLive[P_MOMENTS_RIG] : VK_NULL_HANDLE; }
    // The module's set layout (split transparency's MBOIT shade pipeline takes it at set 2).
    VkDescriptorSetLayout setLayout() const { return mDsl; }
    bool ready() const { return mReady; }
    uint32_t momentW() const { return mMw; }
    uint32_t momentH() const { return mMh; }

    // Outside any scope, once per frame before the first pass.
    void writeParams(VkCommandBuffer cmd, const Params& p);
    // Destroys everything. Never while a job runs except at shutdown (it cancels, then waits for the compiles
    // already in the driver): the renderer parks the module until pipelinesPending() is false.
    // Binds the module's set (set 2 of its layout).
    void bindSet(VkCommandBuffer cmd) const;
    void recordMomentsDepth(VkCommandBuffer cmd);     // conservative opaque depth bound at moment resolution
    void recordMomentsAvDepth(VkCommandBuffer cmd);   // conservative avatar depth bound at moment resolution
    VkImageView momentsAvDepthView() const { return mMomAvDepth.view; }
    VkImageView tileOccView() const { return mTileOcc.view; }
    void setFrontDepthView(VkImageView view);
    VkImageView frontDepthView() const { return mFrontDepthView; }
    void beginMoments(VkCommandBuffer cmd);   // sets viewport / scissor to the moment size
    void endMoments(VkCommandBuffer cmd, bool publish = true);
    void resumeMomentsOver(VkCommandBuffer cmd, VkImageView depth, VkImageLayout depthLayout);
    void recordCutoff(VkCommandBuffer cmd);   // the draw sets 0 / 1 and the main view push are the caller's
    void beginShade(VkCommandBuffer cmd);     // viewport / scissor: the caller's (render size)
    void endShade(VkCommandBuffer cmd, bool publish = true);
    // #1678 the rigged lists' share of the shade pass, on ANOTHER depth (the avatar alpha depth: the exact test that
    // keeps eyes behind eyelids out): resumes the shade targets (LOAD, no clear) after endShade. Same extent.
    void resumeShadeOver(VkCommandBuffer cmd, VkImageView depth, VkImageLayout depthLayout);
    void recordResolve(VkCommandBuffer cmd);  // inside the pass-2 scope; rebinds nothing else

    uint64_t targetBytes() const;
    uint32_t mode() const { return mMode; }
    bool half() const { return mHalf; }
    bool linFilterOk() const { return mLinFilterOk; }
    bool hasDualSlot() const { return mDualSlot; }
    void selectSlot(uint32_t slot) { mCurSlot = (slot == 1u && mDualSlot) ? 1u : 0u; }
    void freeTargets();
    void destroy(VkDevice dev);

private:
    struct SideTargets
    {
        GpuImage        momA;
        GpuImage        momB;
        GpuImage        avExtC;
        GpuImage        avExtD;
        GpuImage        nearImg;
        GpuImage        nearFn;
        GpuImage        halfCut;
        GpuImage        depth;
        GpuBuffer       tiles;                // 16B VkDrawIndirectCommand + packed active tile coords
        VkDescriptorSet dset = VK_NULL_HANDLE;
        VkDescriptorSet scanSet = VK_NULL_HANDLE;
        bool            fresh = true;
    };

    void destroyPipelines(VkDevice dev);
    void destroyStage(VkDevice dev);
    void freeSlotTargets(SideTargets& s);
    void writeSet();

    VkDeviceContext*      mCtx = nullptr;
    VkDescriptorSetLayout mDsl = VK_NULL_HANDLE;   // 0-4,6-8 targets (sampled), 5 params, 9 active-tile SSBO
    VkDescPool            mPool;
    VkPipelineLayout      mLayout = VK_NULL_HANDLE;     // {draw0, draw1, mDsl}
    VkDescriptorSetLayout mScanDsl = VK_NULL_HANDLE;    // 0 uMbMomB (sampled), 1 active-tile SSBO/indirect
    VkDescPool            mScanPool;
    VkPipelineLayout      mScanLayout = VK_NULL_HANDLE;
    VkSampler             mLinSampler = VK_NULL_HANDLE;
    VkSampler             mNearSampler = VK_NULL_HANDLE;
    GpuBuffer             mParams;

    VkPipeline mLive[P_COUNT] = {};
    VkPipeline mStage[P_COUNT] = {};      // written by the background jobs; installed when the round is done
    PipelineJobSlot mSlot[P_COUNT];
    double     mSince[P_COUNT] = {};
    bool       mInRound = false;          // a round of jobs was started and not yet installed / dropped
    double     mRoundSince = 0.0;
    bool       mReady = false;
    uint64_t   mBuiltKey = ~0ull;
    uint32_t   mBuiltMode = 0, mWantMode = 0, mStageMode = 0;
    VkFormat   mBuiltFormats[4] = {};
    double     mRetryBuildAt = 0.0;

    // Shared sequential shade targets ([0] colour sum, [1] glow sum, [2] revealage) and per-frame
    // conservative opaque depth bound (mMomDepth). Per-side moments/cutoff live in mSide[0..1].
    GpuImage    mShade[kShadeTargets];
    GpuImage    mMomDepth;
    GpuImage    mMomAvDepth;
    GpuImage    mAvBounds;  // mode 3: mMw x mMh RG32F per-cell (wLo, wHi) written by P_MOM_DEPTH
    GpuImage    mAvDummy;   // 1x1 RG32F fallback for unused AVBOIT bindings (GENERAL)
    GpuImage    mTileOcc;   // mTilesX x mTilesY R32F tile min view depth (-1 = empty, >=0 = min alpha view depth) written by P_TILE_SCAN
    VkImageView mFrontDepthView = VK_NULL_HANDLE;
    SideTargets mSide[kSlots];
    uint32_t    mCurSlot = 0;
    bool        mDualSlot = false;
    uint32_t    mDualIdle = 0;
    bool        mTileOccFresh = true;
    bool        mAvBoundsFresh = true;
    bool        mAvDummyFresh = true;
    float       mWarpX = 0.f, mWarpY = 0.f;
    VkFormat   mDepthFormat = VK_FORMAT_UNDEFINED;
    VkFormat   mNearFnFormat = kNearFnFormat;
    uint32_t   mMode = 0, mW = 0, mH = 0, mMw = 0, mMh = 0, mTilesX = 0, mTilesY = 0;
    VkImageLayout colorLayout() const { return mUseGeneral ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; }
    VkImageLayout readLayout() const  { return mUseGeneral ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; }
    bool       mHalf = false;
    bool       mLinFilterOk = false;
    bool       mUseGeneral = false; // NVIDIA: stay in GENERAL to avoid per-chain ROP fast-clear reset / 4K decompress
    bool       mShadeFresh = true;  // newly allocated mShade targets need initial layout transition
    double     mRetryAt = 0.0;
};

#endif
