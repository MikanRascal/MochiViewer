/**
 * @file llcleanblendsplitvk.h
 * @brief Split transparency (RenderVKBlendSplit) for the Vulkan clean renderer's static alpha-blended surfaces:
 *        the per-layer forward lighting replaced by a translucency lighting volume, the front layer lit once
 *        per pixel.
 *
 * clean_bs_common.glsl has the stages and the data; per frame (outside any scope, before pass 2a):
 *   recordVolume   A  the translucency lighting volume (a fullscreen pass over a 2D layout of the froxel cells)
 *   beginPick / endPick, beginFront / endFront
 *                  B  the static alpha lists of both water sides: B1 the nearest qualifying layer's depth (pickPipe(),
 *                     depth only), B2 the lists again EQUAL against it into the front surface (frontPipe(): one decode
 *                     and write per pixel). The renderer draws the lists: its buffers, counters, VS streams, draw sets
 *   beginLight / endLight
 *                  C  the front layer lit once per pixel by the unified 2-pass auxiliary deferred split
 *                     (clean_deferred_light.comp AuxBase + AuxLocal with DEFER_FLAG_XLU; the renderer dispatches
 *                     them with xluSet() at set 2 -- this module's twin of the deferred set over the front surface):
 *                     no pipeline of its own
 * and inside pass 2, at the static lists' place: the renderer draws them with blendPipe() (stage D: every layer from
 * the volume, the front layer from C) -- or, under MBOIT, MBOIT's shade pass with blendMbPipe() -- and
 * recordSlice() for the volume slice view.
 *
 * PARAMS: a uniform block in the module's set, written in the command stream (writeParams: vkCmdUpdateBuffer,
 * outside any scope, before stage A) -- never by the host while a frame in flight may read it.
 *
 * MEMORY (bounded; freed after ~10 s unused, everything with the setting off): the volume W x H x D cells x
 * 8 B x 10 images (lighting ping-pong 2 x 4, the tail 2) -- resolution-independent; the front surface 40 B per render
 * pixel (F0 4 + F1 8 + F2 4 + F3 4 + F4 8 + depth 4 + the lit colour 8). Dedicated allocations: the G-buffer is NOT
 * dead in this window whenever one-frame-latency GI runs or DLSS Ray Reconstruction reads its guides (see
 * llcleanalphamboitvk.h). An allocation failure returns false (today's sorted path that frame), logged, retried in
 * 5 s.
 *
 * Never in stereo, snapshots, orthographic views, the transparent avatar layer, lit debug views / Highlight
 * Transparent (the renderer keeps the sorted path there, logged).
 */
#ifndef LL_LLCLEANBLENDSPLITVK_H
#define LL_LLCLEANBLENDSPLITVK_H

#include "vk_device.h"
#include "vk_descpool.h"
#include "vk_pipeline.h"

#include <cstdint>

class LLCleanBlendSplitVK
{
public:
    struct Build
    {
        VkDeviceContext* ctx = nullptr;
        GraphicsPipelineDesc alphaDesc;     // the live LIT_ALPHA state (plain, mDrawLayout): stage D's / B's template
        // the live LIT_RIG_ALPHA state (the rigged VS's vertex input, the exact depth test against the pass's depth --
        // the avatar alpha depth when built): the RIGGED copies' template (no module: the rigged VS is ours to make)
        GraphicsPipelineDesc rigDesc;
        bool rt = false;                    // build the ray-query twins (volume, front light)
        VkDescriptorSetLayout dslDraw0 = VK_NULL_HANDLE, dslDraw1 = VK_NULL_HANDLE;
        VkDescriptorSetLayout dslRt = VK_NULL_HANDLE;   // the RT consumer set (set 3 of the twins)
        VkDescriptorSetLayout dslMb = VK_NULL_HANDLE;   // MBOIT's set (set 2 of blendMbPipe; null: not built)
        uint32_t mbMode = 0;                            // MBOIT moment mode specialization (0 = dynamic, 1 = 4, 2 = 6)
        VkDescriptorSetLayout dslDefer = VK_NULL_HANDLE;   // the deferred lighting set (stage C: its twin, xluSet())
        uint32_t pushBytes = 16;
        const VkSpecializationInfo* spec = nullptr;      // the lit FS's live specialization
        uint64_t specKey = 0;
        bool generic = false;
        VkFormat hdrFormat = VK_FORMAT_UNDEFINED, glowFormat = VK_FORMAT_UNDEFINED;
        VkFormat reactFormat = VK_FORMAT_UNDEFINED, depthFormat = VK_FORMAT_UNDEFINED;
    };
    // The params block (clean_bs_common.glsl BsParamsBlock, std140).
    struct Params
    {
        float vp[16];
        float ivp[16];
        float pvp[16];
        float cam[4];
        float fwd[4];
        float grid[4];
        float pfwd[4];
        float knobs[4];
        uint32_t flags[4];
        uint32_t tile[4];
    };
    static_assert(sizeof(Params) == 304, "clean_bs_common.glsl BsParamsBlock");
    // clean_bs_common.glsl BSF_*
    static constexpr uint32_t kFlagFront = 1u, kFlagHistory = 2u, kFlagCascade = 4u, kFlagLocal = 8u, kFlagProbes = 16u,
                              kFlagTrace = 32u, kFlagPost = 64u, kFlagReflOnly = 128u;
    static constexpr uint32_t kDebugSlice = 2u;   // BSD_SLICE (the overlay pass)

    static constexpr VkFormat kVolFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
    static constexpr VkFormat kF0Format = VK_FORMAT_R8G8B8A8_SRGB;
    static constexpr VkFormat kF1Format = VK_FORMAT_R16G16B16A16_SFLOAT;
    static constexpr VkFormat kF2Format = VK_FORMAT_R8G8B8A8_UNORM;
    static constexpr VkFormat kF3Format = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    static constexpr VkFormat kF4Format = VK_FORMAT_R32G32_UINT;
    static constexpr VkFormat kLitFormat = VK_FORMAT_R16G16B16A16_SFLOAT;

    LLCleanBlendSplitVK() = default;
    ~LLCleanBlendSplitVK() = default;   // destroy() is explicit
    LLCleanBlendSplitVK(const LLCleanBlendSplitVK&) = delete;
    LLCleanBlendSplitVK& operator=(const LLCleanBlendSplitVK&) = delete;

    // True when the pipelines are installed. NEVER BLOCKS: one background job per pipeline; the new set is
    // installed only when every job of the round finished (the frame keeps the sorted path until then).
    bool ensurePipelines(const Build& b);
    bool pipelinesPending() const;
    void cancelJobs();
    // The volume (W x H x D cells) and optional front surface (render size, allocated only when wantFront is true).
    bool ensureTargets(VkDeviceContext* ctx, uint32_t w, uint32_t h, uint32_t d, uint32_t rw, uint32_t rh,
                       bool wantFront = true);
    // The 2D layout of the volume pass: tiles per row and the viewport.
    uint32_t tilesPerRow() const { return mTilesX; }

    // (the _RIG pipelines: the same modules over the rigged VS / vertex input -- avatar alpha, the rigged lists; #1678)
    enum Pipe : uint32_t { P_VOLUME = 0, P_VOLUME_RT, P_COL_FAR, P_AV_OCC, P_FRONT_SCAN, P_FRONT, P_BLEND, P_BLEND_MB, P_BLEND_MB_AV, P_SLICE, P_PICK,
                           P_PICK_RIG, P_FRONT_RIG, P_BLEND_RIG, P_BLEND_MB_RIG, P_COUNT };
    bool ready() const { return mReady; }
    bool rtBuilt() const { return mReady && mLive[P_VOLUME_RT]; }
    VkPipeline avOccPipe() const { return mReady ? mLive[P_AV_OCC] : VK_NULL_HANDLE; }
    VkPipeline pickPipe() const { return mReady ? mLive[P_PICK] : VK_NULL_HANDLE; }
    // The rigged lists' copies (null: that copy failed -- the rigged lists keep the sorted forward path)
    VkPipeline pickRigPipe() const { return mReady ? mLive[P_PICK_RIG] : VK_NULL_HANDLE; }
    VkPipeline frontRigPipe() const { return mReady ? mLive[P_FRONT_RIG] : VK_NULL_HANDLE; }
    VkPipeline blendRigPipe() const { return mReady ? mLive[P_BLEND_RIG] : VK_NULL_HANDLE; }
    VkPipeline blendMbRigPipe() const { return mReady ? mLive[P_BLEND_MB_RIG] : VK_NULL_HANDLE; }
    VkPipeline frontPipe() const { return mReady ? mLive[P_FRONT] : VK_NULL_HANDLE; }
    VkPipeline blendPipe() const { return mReady ? mLive[P_BLEND] : VK_NULL_HANDLE; }
    VkPipeline blendMbPipe() const { return mReady ? mLive[P_BLEND_MB] : VK_NULL_HANDLE; }
    VkPipeline blendMbAvPipe() const { return mReady ? mLive[P_BLEND_MB_AV] : VK_NULL_HANDLE; }

    // Once per frame, outside any scope, before stage A: flips the parity (this frame's volume images), then the
    // params update. history: the previous build is a valid history for this one (the caller's knowledge: grid,
    // range and camera continuity).
    void beginFrame(VkCommandBuffer cmd, const Params& p);
    // A: the draw sets 0 / 1 bound and the main view pushed by the caller; rtSet: the RT consumer set (the ray-query
    // twin) or null (plain). occCull: enable active-column alpha culling in P_COL_FAR using mTileOcc + mAvOcc.
    void setMbTileOcc(VkImageView view);
    void beginAvOcc(VkCommandBuffer cmd);
    void endAvOcc(VkCommandBuffer cmd);
    void recordVolume(VkCommandBuffer cmd, VkDescriptorSet rtSet, bool occCull = false, bool zMinCull = false, bool hasAvOcc = true);
    // B1 THE PICK: prepPick transitions the front depth to DEPTH_ATTACHMENT_OPTIMAL; beginPick clears it and opens a
    // depth-only scope (the caller draws the lists with pickPipe() and bindSet()); endPick ends the scope.
    void prepPick(VkCommandBuffer cmd);
    void beginPick(VkCommandBuffer cmd);
    void endPick(VkCommandBuffer cmd);
    // B2: prepFront synchronizes B1's depth writes -> B2's EQUAL reads in DEPTH_ATTACHMENT_OPTIMAL (no layout
    // transition / decompression before B2) plus last frame's surface reads -> B2's writes; beginFront opens the front
    // surface's scope (F4 cleared, depth LOAD+STORE in DEPTH_ATTACHMENT_OPTIMAL); endFront ends it; publishFront
    // publishes F0-F4 and transitions mFrontDepth -> DEPTH_READ_ONLY_OPTIMAL for stages C / D.
    void prepFront(VkCommandBuffer cmd);
    void beginFront(VkCommandBuffer cmd);
    void endFront(VkCommandBuffer cmd);
    void publishFront(VkCommandBuffer cmd);
    // C: the deferred set's twin -- b0-b3 the front surface (F0-F3 hold the G-buffer's encoding), b4 the front depth,
    // b5 the lit colour (storage, 2D array view), b6 a 1 x 1 placeholder (the kernel stores no glow under XLU), b7-b12
    // copied from the renderer's deferred set (syncDeferSet: when its generation moved -- one device wait). Null: C
    // cannot run (the caller keeps BSF_FRONT off: every layer from the volume).
    VkDescriptorSet xluSet() const { return (mXluSet && mXluWritten && mXluGen != ~0ull) ? mXluSet : VK_NULL_HANDLE; }
    void syncDeferSet(VkDescriptorSet src, uint64_t gen, bool clock);
    // C's front-depth scan: writes two VkDispatchIndirectCommands (offset 0: 8x8 tiles for AuxBase, offset 12: 16x16
    // tiles for AuxLocal) -- {0,0,0} when no pixel wrote mFrontDepth (zero workgroups when empty).
    void recordFrontScan(VkCommandBuffer cmd);
    VkBuffer lightCmdBuffer() const { return (mReady && mLive[P_FRONT_SCAN] && mScanSet && mLightCmd.buffer) ? mLightCmd.buffer : VK_NULL_HANDLE; }
    // C's barriers around the renderer's dispatch: the surface's / the depth's writes and last frame's D reads of the
    // lit colour -> the compute; the compute's stores -> D's sampled reads.
    void beginLight(VkCommandBuffer cmd);
    void endLight(VkCommandBuffer cmd);
    // The module's set at 2 for blendPipe() / frontPipe(), at 3 (after MBOIT's) for blendMbPipe().
    void bindSet(VkCommandBuffer cmd) const;
    void bindSetMb(VkCommandBuffer cmd) const;
    // Inside pass 2: the volume slice view (RenderVKBlendSplitDebug 2).
    void recordSlice(VkCommandBuffer cmd);

    // (rt-front-split) the current slot's front surface for RT FRONT (the renderer's set 5 of the RT layout): F0-F2 and the
    // identity F4 (colorReadLayout()), the front depth (DEPTH_READ_ONLY_OPTIMAL after publishFront). Null before the targets exist.
    VkImageView frontView(uint32_t i) const { return i < 5u ? mFront[i].view : VK_NULL_HANDLE; }
    VkImageView frontDepthView() const { return mFrontDepth.view; }
    VkImageLayout colorAttLayout() const { return mUseGeneral ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; }
    VkImageLayout colorReadLayout() const { return mUseGeneral ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; }
    uint64_t volumeBytes() const;
    uint64_t frontBytes() const;
    uint32_t volW() const { return mVw; }
    uint32_t volH() const { return mVh; }
    uint32_t volD() const { return mVd; }
    bool volumeFresh() const { return mFresh; }
    void freeTargets();
    void destroy(VkDevice dev);

    // TARGET SLOTS (#1678: the split runs in snapshots / live capture / the transparent avatar layer too): slot 0 the
    // main view, slot 1 the offscreen renders, slot 2 the planar mirror's view (split-followup-4) -- each its own
    // volume, front surface, lit colour and descriptor sets, so a view alternating with the main view never
    // reallocates. selectSlot swaps the active one in (cheap: no GPU work; the sets of a slot are allocated on its
    // first use). Call it before ensureTargets; a secondary view selects slot 0 again when it is done.
    static constexpr uint32_t kSlotOffscreen = 1u, kSlotMirror = 2u, kSlots = 3u;
    void selectSlot(uint32_t slot);
    // The set D binds at set 2 this recording (the cluster LOD alpha lists bind it in their own layout).
    VkDescriptorSet currentSet() const { return mDset[mParity]; }
    // A descriptor set layout IDENTICAL to the split's (pipeline-layout compatible by definition): for the layouts
    // other modules build around the split's set (the cluster LOD alpha lists). The caller owns it.
    static VkResult createSetLayout(VkDevice dev, VkDescriptorSetLayout* out, const char* name);
    uint32_t slot() const { return mActiveSlot; }
    // An INACTIVE slot's bytes / free (the renderer frees the offscreen slot after ~10 s unused, the mirror's with the
    // mirror's 30 s release). The active slot reports 0 / is not freed (freeTargets frees it).
    uint64_t slotBytes(uint32_t slot) const;
    void freeSlot(uint32_t slot);
    uint64_t otherSlotBytes() const { return slotBytes(kSlotOffscreen); }
    void freeOtherSlot() { freeSlot(kSlotOffscreen); }

private:
    void destroyPipelines(VkDevice dev);
    void destroyStage(VkDevice dev);
    void writeSets();

    VkDeviceContext*      mCtx = nullptr;
    VkDescriptorSetLayout mDsl = VK_NULL_HANDLE;
    VkDescPool            mPool;
    VkDescriptorSet       mDset[2] = {};
    VkPipelineLayout      mLayout = VK_NULL_HANDLE;     // {draw0, draw1, mDsl}
    VkPipelineLayout      mLayoutRt = VK_NULL_HANDLE;   // {draw0, draw1, mDsl, RT}
    VkPipelineLayout      mLayoutMb = VK_NULL_HANDLE;   // {draw0, draw1, MBOIT, mDsl}
    VkSampler             mSampler = VK_NULL_HANDLE;
    GpuBuffer             mParams;

    VkPipeline mLive[P_COUNT] = {};
    VkPipeline mStage[P_COUNT] = {};
    PipelineJobSlot mSlot[P_COUNT];
    double     mSince[P_COUNT] = {};
    bool       mInRound = false;
    double     mRoundSince = 0.0;
    bool       mReady = false;
    uint64_t   mBuiltKey = ~0ull;
    bool       mWantRt = false, mStageRt = false;
    bool       mWantMb = false;
    uint32_t   mWantMbMode = 0;
    VkFormat   mBuiltFormats[4] = {};
    double     mRetryBuildAt = 0.0;

    // The volume: [p][0..3] the lighting (SH R, G, B, sun) of parity p, [2][0 / 1] the tail (offset, slope),
    // and mColFar (W x H R32F: column 3x3 farthest opaque depth, computed once per XY column before P_VOLUME).
    GpuImage   mVol[2][4];
    GpuImage   mPost[2];
    GpuImage   mColFar;
    GpuImage   mAvOcc;          // 2W x 2H R8_UNORM worn-rigid avatar alpha occupancy for active-column culling
    VkImageView mMbTileOccView = VK_NULL_HANDLE;   // borrowed MBOIT tile occupancy view (slot 0 only)
    // The front surface F0-F4, its depth, the lit colour.
    GpuImage   mFront[5];
    GpuImage   mFrontDepth;
    GpuImage   mLit;          // (storage + sampled; arrayView: the kernel's image2DArray)
    GpuImage   mGlowDummy;    // (1 x 1, the glow target's format; arrayView bound at b6, never stored to)
    GpuImage   mDummyCol;     // 1x1 fallback when front targets are not allocated (volume-only mode)
    GpuImage   mDummyUint;    // 1x1 R32G32_UINT fallback for uBsKey when front targets are off
    GpuImage   mDummyDepth;   // 1x1 depth fallback for uBsDepth when front targets are off
    bool       mDummyFresh = true;
    bool       mUseGeneral = false; // NVIDIA: stay in GENERAL; AMD/Intel use COLOR_ATTACHMENT/SHADER_READ_ONLY for DCC/CCS
    VkFormat   mGlowFormat = VK_FORMAT_UNDEFINED;
    VkDescriptorSetLayout mDslDefer = VK_NULL_HANDLE;   // (the renderer's: not owned)
    VkDescPool mXluPool;
    VkDescriptorSet mXluSet = VK_NULL_HANDLE;
    bool       mXluWritten = false;   // b0-b6 written for the current targets
    uint64_t   mXluGen = ~0ull;       // the deferred set's generation b7-b12 were copied from
    // Stage C indirect dispatch scan (clean_bs_front_scan.comp): scans mFrontDepth -> mLightCmd (24 B: 8x8 + 16x16 cmds).
    VkDescriptorSetLayout mScanDsl = VK_NULL_HANDLE;
    VkPipelineLayout      mScanLayout = VK_NULL_HANDLE;
    VkDescPool            mScanPool;
    VkDescriptorSet       mScanSet = VK_NULL_HANDLE;
    GpuBuffer             mLightCmd;
    VkFormat   mDepthFormat = VK_FORMAT_UNDEFINED;
    uint32_t   mVw = 0, mVh = 0, mVd = 0, mTilesX = 1, mTilesY = 1, mW = 0, mH = 0;
    uint32_t   mParity = 0;
    bool       mFresh = true;
    bool       mFrontFresh = true;
    double     mRetryAt = 0.0;

    // The inactive slots (selectSlot swaps these with the members above, field by field; mStore[mActiveSlot] is the
    // empty husk of the slot the members hold).
    struct SlotState
    {
        VkDescriptorSet dset[2] = {};
        VkDescriptorSet xluSet = VK_NULL_HANDLE;
        VkDescriptorSet scanSet = VK_NULL_HANDLE;
        bool       xluWritten = false;
        uint64_t   xluGen = ~0ull;
        GpuImage   vol[2][4];
        GpuImage   post[2];
        GpuImage   colFar;
        GpuImage   avOcc;
        VkImageView mbTileOccView = VK_NULL_HANDLE;
        GpuImage   front[5];
        GpuImage   frontDepth;
        GpuImage   lit;
        GpuImage   glowDummy;
        uint32_t   vw = 0, vh = 0, vd = 0, tilesX = 1, tilesY = 1, w = 0, h = 0;
        uint32_t   parity = 0;
        bool       fresh = true;
        bool       frontFresh = true;
        double     retryAt = 0.0;
    };
    SlotState  mStore[kSlots];
    uint32_t   mActiveSlot = 0;
    void swapSlot(SlotState& o);
};

#endif
