/**
 * @file llcleanvisqueuevk.cpp
 * @brief THE VISIBILITY QUEUE (#1039; #1678 round 8): the host side of the shared hit wavefront's ray requests. The
 *        shader side and the data contract are in indra/vkclean/shaders/clean_vis_queue.glsl.
 *
 * WHY: no shading kernel traces (#1678 REVISION rule 1). The merged GI + RT shared LIGHT with its shadow walks inline
 * hung the owner's RTX 5090 (rt-plan-3 rounds 2-7) for both consumers; the known-good GI on that card had always shaded
 * through this queue (DeferGiSplitHitLightVq2: 890880 of 890880 entries queued). Per consumer of the shared hit
 * wavefront (clean_hit_wave.glsl):
 *   TRACE -> MAT -> REQ (the light picks: the sun / moon ray as the HIT, the RT occlusion ray, the hit shadow-ray budget's
 *   K light rays -- requests, or constant results) -> WALK (DeferVisWalk, this file's visQueueWalk) + LAYERS (the blend
 *   layers along the consumer's ray) -> MISS / LIGHT (the resolve: shading from the result slots).
 *
 * ONE REGION PER CONSUMER (its own buffer: GI and RT reflections never alias -- the arena's aliasing stays out of it),
 * sized for EVERY entry of the consumer (GI: the GI texels of every view; RT: the ray records' capacity): per entry
 * reqPer 4-byte requests + the entry (the hit's ray set-up once, then its results) -- llcleanvisqueuelayout.h (96 B
 * per GI texel at K 1, 236 B per RT record; 192 / 432 B before visq-entry). No tail: a consumer whose region cannot be
 * allocated (over RenderVKVisQueueMB, a refusal -- #697, retried in 30 s) is HELD that frame (GI keeps its completed
 * history; the RT reflections' split does not run), never shaded with inline rays. Fixed by the extent and the
 * settings: no growth.
 *
 * GPU timers: g_/c_gi_hitreq, g_/c_gi_walk, g_/c_gi_layers and g_/c_defer_rtrefl_req / _walk / _layers (the MISS / LIGHT
 * marks keep their names). The region counters (requests, sun rays wanted / constant, refused -- never, by construction
 * --, occlusion and light rays) are logged every 10 s ("VK vis queue: ...").
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 * $/LicenseInfo$
 */
#include "linden_common.h"

#include "llcleanrenderervk.h"
#include "llcleanvisqueuelayout.h"

#include "llviewercontrol.h"
#include "vk_common.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <sstream>

namespace
{
double vqClock()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
constexpr VkDeviceSize kVqStatBytes = 5u * 16u;   // the header's words 0-4
// (rtrefl-merge) the RT region serves the shared reflection round (the main rays + the front layer's reflection rays + the
// probe faces traced in the split); its FRONT stat slot is RT FRONT's round 1 (the layer), its PROBE slot the frame-end wave
const char* const kVqName[4] = {"RT reflections (shared round)", "GI", "RT front layer (round 1)", "RT probe faces (frame-end wave)"};   // (VQR_* then VQR_STAT_*)
} // namespace

// Region r for this recording: entries x (reqPer requests + one entry) at budget K and layout (llcleanvq::kLayout*: the
// occlusion words, the layer words). false: none this frame (the consumer holds). A new size or layout allocates first
// and retires the old buffer (no device wait: in-flight recordings keep it).
// A region's cap (RenderVKVisQueueMB; 0 = 1024 MB): past it the consumer is held. (rtrefl-merge) The RT reflections'
// shared round sizes its records' ranges inside it (rtSplitDecide).
uint64_t LLCleanRendererVK::visQueueCapBytes() const
{
    U32 capMB = 0;
#if defined(LL_HAS_CLEAN_PIPELINE)
    static LLCachedControl<U32> s_mb(gSavedSettings, "RenderVKVisQueueMB", 0U);
    capMB = s_mb;
#endif
    return (uint64_t)(capMB != 0u ? capMB : 1024u) << 20;
}

bool LLCleanRendererVK::visQueueEnsure(uint32_t r, uint64_t entries, uint32_t budgetK, uint32_t layout)
{
    if (!mCtx || r >= VQR_COUNT || entries == 0u) return false;
    VisQueueRegion& q = mVq[r];
    const uint32_t K = std::clamp<uint32_t>(budgetK, 1u, llcleanvq::kKMax);
    layout &= llcleanvq::kLayoutOcc | llcleanvq::kLayoutLayers;
    const uint32_t reqPer = llcleanvq::reqPer(K, layout);
    const uint32_t stride = llcleanvq::strideWords(K, layout);
    const uint64_t bytes = llcleanvq::regionBytes(entries, K, layout);
    const uint64_t cap = visQueueCapBytes();
    // (the request words hold entry << 3; every word index stays inside 32 bits)
    if (bytes > cap || !llcleanvq::wordIndexable(entries, K, layout))
    {
        if (!mVqHeldLogged[r])
            LL_WARNS("Vulkan") << "VK vis queue (#1039): the " << kVqName[r] << " region needs " << ((bytes + (1u << 19)) >> 20)
                               << " MB for " << entries << " entries (cap " << (cap >> 20) << " MB, RenderVKVisQueueMB): "
                               << kVqName[r] << " held (no inline rays)" << LL_ENDL;
        mVqHeldLogged[r] = true;
        return false;
    }
    if (q.buf.buffer && q.buf.size == bytes && q.entries == entries && q.reqPer == reqPer && q.stride == stride
        && q.budgetK == K && q.layout == layout)
        return true;
    const double now = vqClock();
    // (texture pressure does not hold it: a held region is a consumer that does not run -- the arena it shares the frame
    //  with allocates under pressure too; only a refusal waits for its retry)
    if (now < mVqRetryAt[r])
    {
        // (soft: no new allocation before a refusal's retry; a buffer at least this large keeps serving)
        if (q.buf.buffer && q.buf.size >= bytes)
        {
            q.entries = (uint32_t)entries; q.reqPer = reqPer; q.stride = stride; q.budgetK = K; q.layout = layout;
            return true;
        }
        if (!mVqHeldLogged[r])
            LL_INFOS("Vulkan") << "VK vis queue (#1039): no " << ((bytes + (1u << 19)) >> 20) << " MB " << kVqName[r]
                               << " region until the refusal's retry"
                               << ": " << kVqName[r] << " held" << LL_ENDL;
        mVqHeldLogged[r] = true;
        return false;
    }
    GpuBuffer nb{};
    {
        VkMemScope memcat(VKMEM_TARGET);
        VkDeviceContext::SoftAllocScope soft(mCtx);
        nb = mCtx->createBuffer(bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT
                                       | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true);
    }
    if (!nb.buffer || !nb.address)
    {
        if (nb.buffer) mCtx->destroyBuffer(nb);
        mVqRetryAt[r] = now + 30.0;
        LL_WARNS("Vulkan") << "VK vis queue (#1039): the " << ((bytes + (1u << 19)) >> 20) << " MB " << kVqName[r]
                           << " region was refused (VRAM); " << kVqName[r] << " held, retry in 30 s" << LL_ENDL;
        visQueueHold(r, true);
        return false;
    }
    if (q.buf.buffer) retireBuffer(q.buf);
    q.buf = nb;
    q.entries = (uint32_t)entries; q.reqPer = reqPer; q.stride = stride; q.budgetK = K; q.layout = layout;
    mVqHeldLogged[r] = false;
    visQueueHold(r, false);
    mCtx->setObjectName(VK_OBJECT_TYPE_BUFFER, (uint64_t)q.buf.buffer, r == VQR_GI ? "visQueueGi" : "visQueueRt");
    LL_INFOS("Vulkan") << "VK vis queue (#1039): " << kVqName[r] << " region " << ((bytes + (1u << 19)) >> 20) << " MB ("
                       << entries << " entries x " << llcleanvq::entryBytes(K, layout) << " B = " << reqPer
                       << " x 4 B requests + " << 4u * stride << " B entry, K " << K
                       << ((layout & llcleanvq::kLayoutOcc) != 0u ? ", occlusion" : "")
                       << ((layout & llcleanvq::kLayoutLayers) != 0u ? ", layers" : "")
                       << "; every entry queued, no tail)" << LL_ENDL;
    return true;
}

// MEMORY HOLD-BACK (llholdbacks.h): region r's consumer held because its region was refused, until a retry
// allocates it (or the consumer stops asking: publishHoldBacks drops a hold whose retry passed unanswered).
void LLCleanRendererVK::visQueueHold(uint32_t r, bool held)
{
    if (r >= VQR_COUNT || held == (((mVqHoldMask >> r) & 1u) != 0u)) return;
    mVqHoldMask = held ? (mVqHoldMask | (1u << r)) : (mVqHoldMask & ~(1u << r));
    // (VQR_RT serves the ray-traced reflections, their front layer and the RT probe faces)
    const bool gi = r == VQR_GI;
    holdBack(gi ? "vq.gi" : "vq.rt", held, gi ? "Global illumination (ray queue)" : "Ray-traced reflections",
             {gi ? "RenderVKGI" : "RenderVKRTReflections"}, "", "retrying every 30 s", true, 2);
}

// Region r's header for this recording: (0, 0, 0, 1) -- no request, the walk's dispatch empty --, the capacities and the
// entry stride (word 1), the RT records' address / capacity and the layout bits (word 2), the counters zeroed. WAR: the previous recording's walk / resolve reads
// (storage + indirect) and the counters' copy; then the producer's appends see it.
void LLCleanRendererVK::visQueueBegin(VkCommandBuffer cmd, uint32_t r, VkDeviceAddress recAddr, uint32_t recCap, bool emitBarriers)
{
    if (r >= VQR_COUNT || !mVq[r].buf.buffer) return;
    const VisQueueRegion& q = mVq[r];
    mVqUsedAt[r] = mVqRecording;
    VkMemoryBarrier2 m{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1; d.pMemoryBarriers = &m;
    if (emitBarriers)
    {
        m.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        m.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT
                        | VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_TRANSFER_READ_BIT;
        m.dstStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT; m.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier2(cmd, &d);
    }
    const uint32_t hdr[20] = {0u, 0u, 0u, 1u,
                              q.entries * q.reqPer, q.entries, q.stride, q.budgetK,
                              (uint32_t)(recAddr & 0xFFFFFFFFull), (uint32_t)(recAddr >> 32), recCap, q.layout,
                              0u, 0u, 0u, 0u,
                              0u, 0u, 0u, 0u};
    {
        LLCleanRendererVK::GpuPassScope scope(*this, cmd, "c_vq_setup");
        vkCmdUpdateBuffer(cmd, q.buf.buffer, 0u, sizeof(hdr), hdr);
    }
    if (emitBarriers)
    {
        m.srcStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT; m.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        m.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT;
        m.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT
                        | VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT;
        vkCmdPipelineBarrier2(cmd, &d);
    }
}

// The walk over region r's requests: one lane per request, the producer's indirect dispatch (header words 1-3). The
// caller bound the RT layout's sets and ordered the producer's writes before it (+ indirect).
void LLCleanRendererVK::visQueueWalk(VkCommandBuffer cmd, uint32_t r, const VKRtReflPush& base, const char* timerName)
{
    if (r >= VQR_COUNT || !mVq[r].buf.buffer || !mVisWalkPipe) return;
    VKRtReflPush wp = base;
    const VkDeviceAddress a = visQueueAddr(r);
    wp.rtr3[0] = 0u;
    wp.rtr3[1] = 0u;
    wp.rtr3[2] = (uint32_t)(a & 0xFFFFFFFFull);
    wp.rtr3[3] = (uint32_t)(a >> 32);
    VK_PUSH_BUDGET_CHECK(wp);
    vkCmdPushConstants(cmd, mRtReflLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(wp), &wp);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, rtBcPipe(mVisWalkPipe));   // (#1128 beacon twin 3 when on)
    GpuPassScope scope(*this, cmd, timerName, timerName != nullptr);
    vkCmdDispatchIndirect(cmd, mVq[r].buf.buffer, 4u);
}

// Region r's counters (header words 0-4) into this recording's readback slot. Words 0-4 are written only by REQ,
// so callers that already emit a COMPUTE_WRITE -> COPY / TRANSFER_READ barrier after REQ can pass emitBarrier=false.
void LLCleanRendererVK::visQueueStats(VkCommandBuffer cmd, uint32_t r, uint32_t stat, bool emitBarrier)
{
    if (stat >= VQR_STAT_COUNT) stat = r;
    if (!mTsOn || r >= VQR_COUNT || !mVq[r].buf.buffer) return;   // (GPU timers on: the counters' copy, else nothing)
    if (!mVqStatRb.buffer)
    {
        VkMemScope memcat(VKMEM_READBACK);
        mVqStatRb = mCtx->createBuffer(3u * VQR_STAT_COUNT * kVqStatBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (!mVqStatRb.buffer) return;   // (stats only: retried next frame)
    }
    if (emitBarrier)
    {
        VkMemoryBarrier2 m{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        m.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT; m.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        m.dstStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT; m.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        d.memoryBarrierCount = 1; d.pMemoryBarriers = &m;
        vkCmdPipelineBarrier2(cmd, &d);
    }
    const VkBufferCopy c{0u, ((VkDeviceSize)mVqStatSlot * VQR_STAT_COUNT + stat) * kVqStatBytes, kVqStatBytes};
    {
        LLCleanRendererVK::GpuPassScope scope(*this, cmd, "c_vq_setup");
        vkCmdCopyBuffer(cmd, mVq[r].buf.buffer, mVqStatRb.buffer, 1u, &c);
    }
    mVqStatUsed[mVqStatSlot][stat] = true;
}

// Once per recording (before the consumers record): the slot of 3 recordings ago (frames in flight <= 2) -> the
// accumulators; every 10 s the log line. Then this recording takes that slot.
void LLCleanRendererVK::visQueueHarvest()
{
    ++mVqRecording;
    // A region its consumer stopped using (GI off, the RT split off): retired after ~120 recordings (frames in flight
    // still reference it until then; retireBuffer defers the destroy) -- no allocation is kept for a feature that is off.
    for (uint32_t r = 0; r < VQR_COUNT; ++r)
    {
        VisQueueRegion& q = mVq[r];
        if (q.buf.buffer && mVqRecording > mVqUsedAt[r] + 120u)
        {
            LL_INFOS("Vulkan") << "VK vis queue (#1039): " << kVqName[r] << " region retired (unused)" << LL_ENDL;
            retireBuffer(q.buf);
            q = VisQueueRegion{};
        }
    }
    mVqStatSlot = (mVqStatSlot + 1u) % 3u;
    for (uint32_t r = 0; r < VQR_STAT_COUNT; ++r)
    {
        if (!mVqStatUsed[mVqStatSlot][r]) continue;
        mVqStatUsed[mVqStatSlot][r] = false;
        if (!mVqStatRb.mapped) continue;
        const uint32_t* h = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(mVqStatRb.mapped)
                                                               + ((size_t)mVqStatSlot * VQR_STAT_COUNT + r) * kVqStatBytes);
        mVqStatAcc.frames[r] += 1.0;
        mVqStatAcc.req[r] += h[0];
        mVqStatAcc.peak[r] = std::max(mVqStatAcc.peak[r], h[0]);
        mVqStatAcc.sunWanted[r] += h[12];
        mVqStatAcc.sunConst[r] += h[13];
        mVqStatAcc.refused[r] += h[15];
        mVqStatAcc.occ[r] += h[16];
        mVqStatAcc.lightRays[r] += h[17];
        mVqStatAcc.litHits[r] += h[18];
    }
    const double now = vqClock();
    if (now - mVqStatAcc.lastLog < 10.0) return;
    bool any = false;
    for (uint32_t r = 0; r < VQR_STAT_COUNT; ++r) any = any || mVqStatAcc.frames[r] > 0.0;
    if (any)
    {
        std::ostringstream os;
        os << "VK vis queue (#1039):";
        for (uint32_t r = 0; r < VQR_STAT_COUNT; ++r)
        {
            const double f = mVqStatAcc.frames[r];
            if (!(f > 0.0)) continue;
            const VisQueueRegion& q = mVq[r < VQR_COUNT ? r : (uint32_t)VQR_RT];   // (the aliasing consumers: the RT region)
            os << " | " << kVqName[r] << ": " << q.entries << " entries (K " << q.budgetK << "), per frame "
               << (uint64_t)(mVqStatAcc.req[r] / f + 0.5) << " requests (peak " << mVqStatAcc.peak[r] << "), "
               << (uint64_t)(mVqStatAcc.sunWanted[r] / f + 0.5) << " sun-facing hits ("
               << (uint64_t)(mVqStatAcc.sunConst[r] / f + 0.5) << " without a ray), "
               << (uint64_t)(mVqStatAcc.lightRays[r] / f + 0.5) << " light rays from "
               << (uint64_t)(mVqStatAcc.litHits[r] / f + 0.5) << " light walks, "
               << (uint64_t)(mVqStatAcc.occ[r] / f + 0.5) << " occlusion rays, "
               << (uint64_t)mVqStatAcc.refused[r] << " refused";
        }
        LL_INFOS("Vulkan") << os.str() << LL_ENDL;
    }
    mVqStatAcc = VqStatAcc{};
    mVqStatAcc.lastLog = now;
}

void LLCleanRendererVK::visQueueDestroy()
{
    if (!mCtx) return;
    for (VisQueueRegion& q : mVq)
    {
        if (q.buf.buffer) mCtx->destroyBuffer(q.buf);
        q = VisQueueRegion{};
    }
    if (mVqStatRb.buffer) { mCtx->destroyBuffer(mVqStatRb); mVqStatRb = GpuBuffer{}; }
    for (auto& s : mVqStatUsed)
        for (bool& u : s) u = false;
}
