/**
 * @file llcleanhorizonvk.h
 * @brief Distant horizon region LODs and directional adaptive horizon fog for the
 *        Vulkan clean renderer:
 *          Phase 1: adaptive azimuthal far_clip + 32x32 exposed-edge dissolve.
 *          Phase 2: SLCacheStore Kind::HORIZON + Layer 1 cached terrain/water.
 *          Phase 3: 64 m chunk GPU 3-axis raster voxelizer (0.5 m XY x 1.0 m Z).
 *          Phase 4: Worker Surface Nets + sky AO + meshoptimizer 3-LOD pyramid +
 *                   Layer 2 mesh arena rendering + amortized 2048x2048 D16 distant shadows.
 */
#pragma once

#include "llcleanhorizonformat.h"
#include "llcleanhorizonmesh.h"
#include "vk_descpool.h"
#include "vk_device.h"
#include "vk_pipeline.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class LLCleanHorizonVK
{
public:
    static constexpr uint32_t kAzimuthBins        = 64u;
    static constexpr uint32_t kGridDim            = 32u;
    static constexpr uint32_t kFrameSlots         = 3u;
    static constexpr uint32_t kMaxUploadsPerFrame = 4u;

    struct TerrBakeSource
    {
        uint64_t handle      = 0;
        VkImage  albedo_img  = VK_NULL_HANDLE;
        uint32_t albedo_res  = 0;
        uint64_t content     = 0;
    };

    struct VoxSceneInputs
    {
        VkBuffer        vbo          = VK_NULL_HANDLE;
        VkBuffer        ibo          = VK_NULL_HANDLE;
        VkBuffer        inst_ssbo    = VK_NULL_HANDLE;
        VkBuffer        slot_ssbo    = VK_NULL_HANDLE;
        VkBuffer        group_ssbo   = VK_NULL_HANDLE;
        VkDescriptorSet dset_draw0   = VK_NULL_HANDLE;
        VkDescriptorSet dset_draw1   = VK_NULL_HANDLE;
        uint32_t        inst_count   = 0;
        uint32_t        max_slots    = 0;
        uint32_t        max_groups   = 0;
        uint32_t        vbo_words    = 0;
        uint32_t        ibo_words    = 0;
    };

    struct FrameDrawParams
    {
        float    view_proj_rel[16];
        float    frustum_planes[6][4];
        float    cam_origin[3];
        float    cam_fwd[3];
        float    sun_dir[3];
        float    render_far;
        uint32_t view_count;
        bool     offscreen;
        bool     vram_hard_pressure;
    };

    LLCleanHorizonVK() = default;
    ~LLCleanHorizonVK() { destroy(); }

    LLCleanHorizonVK(const LLCleanHorizonVK&) = delete;
    LLCleanHorizonVK& operator=(const LLCleanHorizonVK&) = delete;

    void init(VkDeviceContext* ctx,
              VkDescriptorSetLayout dslDraw0,
              VkDescriptorSetLayout dslDraw1,
              VkFormat hdrFmt,
              VkFormat glowFmt,
              VkFormat depthFmt,
              VkFormat motionFmt,
              bool fsrAttachment);
    void destroy();

    void tick(const std::vector<TerrBakeSource>& terrSources,
              const float cam_origin[3],
              float render_far,
              bool suppress,
              bool vram_hard_pressure,
              double now_sec);

    void fillAdaptiveFog(float    out_far[16][4],
                         uint32_t out_grid[8][4],
                         float    out_params[4],
                         const float cam_origin[3],
                         float    render_far,
                         bool     suppress,
                         double   now_sec);

    // Records Layer 1/2 uploads, pending Layer 1 albedo capture, pending Phase 3 64 m chunk
    // voxelization + compaction, amortized distant shadow map update, and GPU compute cull.
    void recordTransfersAndCull(VkCommandBuffer cmd,
                                uint32_t frameSlot,
                                const FrameDrawParams& params,
                                const VoxSceneInputs& voxInputs);

    bool hasDraws() const noexcept { return mGpuReady && mDrawReady && mActiveCount > 0u; }

    void recordDraw(VkCommandBuffer cmd,
                    VkDescriptorSet dsetDraw0,
                    VkDescriptorSet dsetDraw1,
                    uint32_t frameSlot,
                    bool withMotion,
                    const FrameDrawParams& params);

    void resetTemporal() noexcept { mFogInit = false; }
    void clearCache();

    struct Telemetry
    {
        bool     enabled                  = false;
        bool     gpu_ready                = false;
        bool     vram_pressure_paused     = false;
        bool     textures_on              = true;
        bool     foliage_on               = true;
        bool     adaptive_fog_on          = true;
        bool     baking_active            = false;
        bool     baking_cur_region        = false;
        float    horizon_dist_m           = 2048.f;
        float    render_far_m             = 128.f;
        uint32_t vram_setting_mb          = 0u;   // 0 = Auto
        uint32_t vram_effective_mb        = 64u;
        uint32_t resident_regions         = 0u;
        uint32_t max_regions              = LLHorizonFmt::kMaxRegions;
        uint32_t active_regions           = 0u;
        uint32_t mesh_regions             = 0u;
        uint32_t atlas_regions            = 0u;
        uint32_t foliage_regions          = 0u;
        uint32_t total_chunks             = 0u;
        uint32_t total_full_chunks        = 0u;
        uint32_t cur_region_chunks        = 0u;
        uint32_t cur_full_chunks          = 0u;
        uint32_t cur_partial_chunks       = 0u;
        uint32_t cur_defer_tex_chunks     = 0u;
        uint32_t cur_defer_load_chunks    = 0u;
        uint32_t cur_ready_chunks         = 0u;
        uint32_t cur_out_of_range_chunks  = 0u;
        uint32_t live_regions_total       = 0u;
        uint32_t live_regions_complete    = 0u;
        uint32_t live_chunks_baked        = 0u;
        uint32_t active_chunk_x           = 0u;
        uint32_t active_chunk_y           = 0u;
        char     active_region_name[48]   = {};
        uint32_t last_chunk_raw_tris      = 0u;
        uint32_t last_chunk_kept_tris     = 0u;
        uint32_t last_chunk_tiles         = 0u;
        uint32_t last_chunk_foliage       = 0u;
        uint32_t lod0_tris                = 0u;
        uint32_t foliage_cards            = 0u;
        uint32_t mesh_vram_used_kb        = 0u;
        uint32_t mesh_vram_cap_kb         = 0u;
        uint32_t atlas_vram_kb            = 0u;
        uint32_t terrain_vram_kb          = 0u;
        uint32_t cache_hits               = 0u;
        uint32_t cache_writes             = 0u;
        uint32_t bakes_done               = 0u;
        uint32_t stat_tex_defers          = 0u;
        uint32_t stat_load_defers         = 0u;
        uint32_t stat_arena_drops         = 0u;
        uint32_t stat_harvest_caps        = 0u;
    };
    void getTelemetry(Telemetry& out) const;
    static void getLatestTelemetry(Telemetry& out);

private:
    struct Span { uint32_t offset = 0; uint32_t count = 0; };

    struct DeferredSpan
    {
        Span     vspan{};
        Span     ispan{};
        Span     fspan{};
        uint64_t retire_frame = 0;
    };

    struct SpanAllocator
    {
        uint32_t          capacity = 0;
        std::vector<Span> free_list;

        void reset(uint32_t cap);
        bool alloc(uint32_t count, Span& out);
        void free(Span s);
    };

    struct ResidentSlot
    {
        bool     used          = false;
        uint64_t handle        = 0;
        uint64_t content_hash  = 0;
        float    terrain_min_z = 0.f;
        float    terrain_max_z = 1.f;
        float    water_height  = 20.f;
        float    mesh_z_base   = 0.f;
        uint32_t flags         = 0;
        uint32_t chunk_mask    = 0;
        float    last_dist     = 0.f;
        double   loaded_at     = 0.0;
        Span     lod_vspan[LLHorizonFmt::kLodCount]{};
        Span     lod_ispan[LLHorizonFmt::kLodCount]{};
        Span     fol_span{};
        uint32_t atlas_tiles   = 0;
    };

    // Cached CPU copy held ONLY for currently live-connected regions so incremental 64 m chunk
    // bakes can merge without blocking disk reads.
    struct LiveRegionMirror
    {
        std::vector<uint16_t>                         heights;
        std::vector<uint8_t>                          albedo;
        std::vector<LLHorizonFmt::HorizonVertex>      lod_verts[LLHorizonFmt::kLodCount];
        std::vector<uint32_t>                         lod_indices[LLHorizonFmt::kLodCount];
        std::vector<uint8_t>                          atlas_bc1;
        std::vector<uint64_t>                         tile_hashes;
        std::vector<LLHorizonFmt::HorizonFoliageCard> foliage;
        uint32_t                                      chunk_mask = 0;
        double                                        first_seen = 0.0;
        uint8_t                                       chunk_retries[16]{};
        uint8_t                                       chunk_upgrade_tries[16]{};
        uint8_t                                       chunk_defer_reason[16]{};   // 0=none, 1=textures, 2=scene load
        uint8_t                                       chunk_needs_recheck[16]{};  // 1=re-verify once settled
        uint8_t                                       chunk_live_quads[16]{};     // 0..4 live VOCache quadrants
        double                                        chunk_retry_after[16]{};
        double                                        chunk_full_since[16]{};
        double                                        chunk_any_since[16]{};
    };

    struct PendingUpload
    {
        uint32_t                                      layer = 0;
        std::vector<uint16_t>                         heights;
        std::vector<uint8_t>                          albedo;
        bool                                          has_mesh = false;
        std::vector<LLHorizonFmt::HorizonVertex>      lod_verts[LLHorizonFmt::kLodCount];
        std::vector<uint32_t>                         lod_indices[LLHorizonFmt::kLodCount];
        bool                                          has_atlas = false;
        std::vector<uint8_t>                          atlas_bc1;
        bool                                          has_foliage = false;
        std::vector<LLHorizonFmt::HorizonFoliageCard> foliage;
    };

    struct PendingCapture
    {
        bool                  active       = false;
        bool                  recorded     = false;
        uint64_t              handle       = 0;
        uint64_t              content_hash = 0;
        VkImage               src_img      = VK_NULL_HANDLE;
        uint32_t              src_res      = 0;
        uint64_t              retire_frame = 0;
        float                 terrain_min_z = 0.f;
        float                 terrain_max_z = 1.f;
        float                 water_height  = 20.f;
        uint32_t              flags         = 0;
        std::vector<uint16_t> heights;
    };

    struct PendingVoxelBake
    {
        bool     active        = false;
        bool     recorded      = false;
        bool     full_coverage = false;
        uint64_t handle        = 0;
        uint64_t content_hash  = 0;
        uint32_t chunk_x       = 0;
        uint32_t chunk_y       = 0;
        float    chunk_min[3]  = {};
        float    chunk_max[3]  = {};
        uint64_t retire_frame  = 0;
    };

    struct AsyncReadEntry
    {
        uint64_t handle = 0;
        void*    ticket = nullptr;
    };

    bool ensureGpu();
    void releaseGpu();
    bool allocateMeshArenaBuffers(uint32_t targetMB);
    void resizeMeshArenaIfNeeded(double now_sec);
    uint32_t computeTargetMeshVramMB(uint32_t& outSettingMB) const;
    uint32_t currentChunkTriBudget() const noexcept;
    bool ensureVoxGpu();
    void releaseVoxGpu();
    void freeSlotMeshSpans(ResidentSlot& rs);
    void drainAsyncReads(double now_sec);
    void retireCapture(double now_sec);
    void retireVoxelBake(double now_sec);
    void drainMeshWorker(double now_sec);
    void ingestDecodedBlob(uint64_t handle, const uint8_t* data, size_t size, double now_sec, bool keepLiveMirror);
    uint32_t allocateSlotFor(uint64_t handle, float dist);
    uint64_t currentGridHash() const;
    void recordVoxelBake(VkCommandBuffer cmd, const VoxSceneInputs& voxInputs);
    void recordShadowMap(VkCommandBuffer cmd, uint32_t slotIdx, const FrameDrawParams& params);

    VkDeviceContext*      mCtx           = nullptr;
    VkDescriptorSetLayout mDslDraw0      = VK_NULL_HANDLE;
    VkDescriptorSetLayout mDslDraw1      = VK_NULL_HANDLE;
    VkFormat              mHdrFormat     = VK_FORMAT_UNDEFINED;
    VkFormat              mGlowFormat    = VK_FORMAT_UNDEFINED;
    VkFormat              mDepthFormat   = VK_FORMAT_UNDEFINED;
    VkFormat              mMotionFormat  = VK_FORMAT_UNDEFINED;
    bool                  mFsrAttachment = false;

    bool                  mGpuAllocReady = false;
    bool                  mGpuReady      = false;
    bool                  mGpuFailed     = false;
    bool                  mVoxAllocReady = false;
    bool                  mVoxGpuReady   = false;
    bool                  mVoxGpuFailed  = false;
    bool                  mDrawReady     = false;
    bool                  mArraysCleared = false;
    bool                  mShadowCleared = false;
    bool                  mShadowValid   = false;
    bool                  mShadowDirty   = true;
    uint32_t              mActiveCount   = 0u;
    uint64_t              mFrameCount    = 0u;
    float                 mShadowSunDir[3]   = {0.f, 0.f, 1.f};
    float                 mShadowOriginXY[2] = {};
    float                 mShadowVP[16]      = {};

    // Layer 1 + Layer 2 runtime GPU resources.
    GpuImage              mHeightArr{};
    GpuImage              mAlbedoArr{};
    GpuImage              mAtlasArr{};
    GpuImage              mFoliageMaskImg{};
    GpuImage              mCapTmpImg{};
    GpuImage              mShadowImg{};
    VkSampler             mTerrSampler    = VK_NULL_HANDLE;
    VkSampler             mAtlasSampler   = VK_NULL_HANDLE;
    VkSampler             mShadowSampler  = VK_NULL_HANDLE;
    GpuBuffer             mTerrainIbo{};
    GpuBuffer             mMeshVbo{};
    GpuBuffer             mMeshIbo{};
    GpuBuffer             mFoliageBuf{};
    GpuBuffer             mFoliageMaskStage{};
    GpuBuffer             mRegionBuf[kFrameSlots]{};
    GpuBuffer             mShadowUbo[kFrameSlots]{};
    GpuBuffer             mIndirectBuf{};
    GpuBuffer             mUploadStage[kFrameSlots]{};
    GpuBuffer             mMeshUploadStage[kFrameSlots]{};
    GpuBuffer             mCapReadBuf{};

    SpanAllocator             mVertAlloc;
    SpanAllocator             mIdxAlloc;
    SpanAllocator             mFolAlloc;
    std::vector<DeferredSpan> mDeferredSpans;

    PipelineJobSlot       mPipeJob;
    VkPipeline            mPipeStage[10]{};
    PipelineJobSlot       mVoxPipeJob;
    VkPipeline            mVoxPipeStage[3]{};

    VkDescriptorSetLayout mDslCull          = VK_NULL_HANDLE;
    VkDescriptorSetLayout mDslDraw          = VK_NULL_HANDLE;
    VkDescriptorSetLayout mDslShadow        = VK_NULL_HANDLE;
    VkPipelineLayout      mCullLayout       = VK_NULL_HANDLE;
    VkPipelineLayout      mDrawLayout       = VK_NULL_HANDLE;
    VkPipelineLayout      mShadowLayout     = VK_NULL_HANDLE;
    VkPipeline            mCullPipe         = VK_NULL_HANDLE;
    VkPipeline            mTerrPipe         = VK_NULL_HANDLE;
    VkPipeline            mTerrMotionPipe   = VK_NULL_HANDLE;
    VkPipeline            mMeshPipe         = VK_NULL_HANDLE;
    VkPipeline            mMeshMotionPipe   = VK_NULL_HANDLE;
    VkPipeline            mFoliagePipe      = VK_NULL_HANDLE;
    VkPipeline            mFoliageMotionPipe= VK_NULL_HANDLE;
    VkPipeline            mShadowTerrPipe   = VK_NULL_HANDLE;
    VkPipeline            mShadowMeshPipe   = VK_NULL_HANDLE;
    VkPipeline            mShadowFoliagePipe= VK_NULL_HANDLE;
    VkDescPool            mDescPool;
    VkDescriptorSet       mDsCull[kFrameSlots]{};
    VkDescriptorSet       mDsDraw[kFrameSlots]{};
    VkDescriptorSet       mDsShadow[kFrameSlots]{};

    // Phase 3 GPU 3-axis voxelizer resources (lazy allocated on first chunk bake).
    GpuBuffer             mVoxCmdBuf{};
    GpuBuffer             mVoxHashKeys{};
    GpuBuffer             mVoxAccum{};
    GpuBuffer             mVoxCompactBuf{};
    VkDescriptorSetLayout mDslVoxCull     = VK_NULL_HANDLE;
    VkDescriptorSetLayout mDslVoxDraw     = VK_NULL_HANDLE;
    VkDescriptorSetLayout mDslVoxCompact  = VK_NULL_HANDLE;
    VkPipelineLayout      mVoxCullLayout  = VK_NULL_HANDLE;
    VkPipelineLayout      mVoxDrawLayout  = VK_NULL_HANDLE;
    VkPipelineLayout      mVoxCompLayout  = VK_NULL_HANDLE;
    VkPipeline            mVoxCullPipe    = VK_NULL_HANDLE;
    VkPipeline            mVoxTilePipe    = VK_NULL_HANDLE;
    VkPipeline            mVoxCompPipe    = VK_NULL_HANDLE;
    VkDescPool            mVoxDescPool;
    VkDescriptorSet       mDsVoxCull      = VK_NULL_HANDLE;
    VkDescriptorSet       mDsVoxDraw      = VK_NULL_HANDLE;
    VkDescriptorSet       mDsVoxCompact   = VK_NULL_HANDLE;
    VkBuffer              mVoxBoundInst   = VK_NULL_HANDLE;
    VkBuffer              mVoxBoundSlot   = VK_NULL_HANDLE;
    VkBuffer              mVoxBoundGroup  = VK_NULL_HANDLE;
    VkBuffer              mVoxBoundIbo    = VK_NULL_HANDLE;

    // CPU resident state + background Surface Nets / meshoptimizer worker.
    ResidentSlot                                       mSlots[LLHorizonFmt::kMaxRegions]{};
    std::unordered_map<uint64_t, uint32_t>             mHandleToSlot;
    std::unordered_map<uint64_t, uint64_t>             mBakedHash;
    std::unordered_map<uint64_t, double>               mBakedTime;
    std::unordered_map<uint64_t, LiveRegionMirror>     mLiveMirrors;
    std::unordered_set<uint64_t>                       mInFlightReads;
    std::vector<AsyncReadEntry>                        mAsyncReads;
    std::vector<PendingUpload>                         mPendingUploads;
    PendingCapture                                     mCapPending;
    PendingVoxelBake                                   mVoxPending;
    double                                             mLastScanTime = -1.0;
    double                                             mLastVoxTime  = -1.0;
    double                                             mLastLogTime  = -1.0;
    uint64_t                                           mLastGridHash = 0;
    uint32_t              mStatCapDone       = 0u;
    uint32_t              mStatVoxDone       = 0u;
    uint32_t              mStatVoxBakes      = 0u;
    uint32_t              mStatCacheHit      = 0u;
    uint32_t              mStatCacheWr       = 0u;
    uint32_t              mStatTexDefers     = 0u;
    uint32_t              mStatLoadDefers    = 0u;
    uint32_t              mStatArenaDrops    = 0u;
    uint32_t              mStatHarvestCaps   = 0u;
    uint32_t              mLastChunkRawTris  = 0u;
    uint32_t              mLastChunkKeptTris = 0u;
    uint32_t              mLastChunkTiles    = 0u;
    uint32_t              mLastChunkFoliage  = 0u;
    uint64_t              mWorkerRegionHandle= 0ull;
    uint32_t              mWorkerChunkX      = 0u;
    uint32_t              mWorkerChunkY      = 0u;
    float                 mLastRenderFar     = 128.f;
    bool                  mVramHardPaused    = false;

    uint32_t              mArenaBudgetMB        = 64u;
    uint32_t              mMeshArenaMaxVerts    = 0u;
    uint32_t              mMeshArenaMaxIdx      = 0u;
    uint32_t              mFoliageArenaMaxCards = 0u;
    VkDeviceSize          mMeshStageBytes       = 16u * 1024u * 1024u;
    uint32_t              mLastVramSettingMB    = UINT32_MAX;
    double                mVramChangeTime       = -1.0;

    std::thread                                        mMeshWorker;
    std::atomic<bool>                                  mMeshWorkerBusy{false};
    std::mutex                                         mMeshResultMtx;
    bool                                               mMeshResultReady = false;
    LLHorizonMesh::RegionMeshResult                    mMeshResult;

    // Phase 1 adaptive fog temporal state.
    float  mCurFar[kAzimuthBins] = {};
    float  mLastCamXY[2]         = {};
    double mLastTime             = -1.0;
    bool   mFogInit              = false;
};
