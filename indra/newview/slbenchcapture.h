/**
 * @file slbenchcapture.h
 * @brief Render benchmark: record the live scene to a capture directory (#1304).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2026, Slipstream contributors.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#ifndef SL_BENCHCAPTURE_H
#define SL_BENCHCAPTURE_H

#include "slbenchpath.h"
#include "slbenchscene.h"

#include "llsd.h"
#include "llviewertexturelist.h"   // LLLoadedCallbackEntry::source_callback_list_t (needs LLTextureKey)

#include <atomic>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>

class LLViewerFetchedTexture;
class LLVKCpuLease;

// SCENE CAPTURE. Reads the renderer's own inputs -- the clean stores (instance rows, LOD
// groups, the packed geometry mirror, materials, terrain records) and the built world frame
// (environment, lights, probes, camera) -- never LL's object layer, so a replay feeds the
// renderer exactly what it drew. Phases, all on the main thread except the last:
//  SNAPSHOT  the first frame after start(): rows, groups, geometry, materials, environment
//  RECORD    `seconds` of tracks at kTrackHz: lights, mover poses, the camera
//  TEXTURES  every referenced texture's decoded pixels (CPU copies re-sourced under a lease)
//  WRITING   a worker thread writes the files, checksums them, then the manifest
// Memory is bounded by the budget: geometry over it fails the capture, tracks over it are
// truncated (manifest "truncated"), textures over it are left out (listed as missing).
class SLBenchCapture
{
public:
    static constexpr F32 kTrackHz = 30.f;
    static constexpr F64 kTextureWaitSec = 30.0;

    SLBenchCapture();
    ~SLBenchCapture();

    bool start(const std::string& dir, F32 seconds, U64 budget_bytes, std::string& err);
    // Main thread, every frame, after the world frame is built (wf.enabled: in world).
    void worldFrame(const LLVKWorldFrame& wf);
    // Main thread, every frame: texture gathering and the writer's completion.
    void tick();
    bool busy() const { return mPhase != IDLE && mPhase != DONE && mPhase != FAILED; }
    bool recording() const { return mPhase == SNAPSHOT || mPhase == RECORD; }
    void abort(const std::string& why);
    // Viewer exit (while the texture list still exists): an unfinished capture is dropped, a
    // capture being written is waited for.
    void shutdown();
    LLSD status() const;

    struct Progress
    {
        bool active = false;
        bool done = false;
        bool failed = false;
        F32  fraction = 0.f;
        std::string label;
    };
    Progress progress() const;

private:
    enum Phase { IDLE, SNAPSHOT, RECORD, TEXTURES, WRITING, DONE, FAILED };
    static const char* phaseName(Phase p);

    bool snapshot(const LLVKWorldFrame& wf);
    void record(const LLVKWorldFrame& wf);
    void recordPoses(U32 sample, bool force_all);
    U32  mapArmature(U32 live_slot);
    void beginTextures();
    void finishTextures();
    void fail(const std::string& why);
    U64  heldBytes() const;
    bool captureSlot(U32 slot);            // false = mirror not resident (requested)
    void noteTexture(const LLUUID& id, U8 tier = 0u, F32 dist_sq = 0.f);
    void noteTexture(const U8 bytes[16], U8 tier = 0u, F32 dist_sq = 0.f);
    static void writeAll(SLBenchScene::Data* data, std::string dir, U32 format_version, std::string manifest_head,
                         std::atomic<int>* result, std::string* message,
                         std::atomic<U32>* write_done, std::atomic<U32>* write_total, std::atomic<bool>* write_cancel);
    static void onTexLoaded(bool success, LLViewerFetchedTexture* src_vi, LLImageRaw* src, LLImageRaw* aux,
                            S32 discard, bool final, void* userdata);
    void dropTextureWaits();   // callbacks cancelled, then the waits (and their leases) released

    Phase mPhase = IDLE;
    std::string mDir, mError, mMessage;
    F32  mSeconds = 10.f;
    U64  mBudget = 0;
    F64  mStartTime = 0.0;   // world time at the snapshot
    F64  mTexStart = 0.0;    // wall time the texture phase began
    S64  mLastSample = -1;
    bool mTruncated = false;
    bool mWarmupFrame = false;

    std::unique_ptr<SLBenchScene::Data> mData;
    SLBenchPath mCamera;
    std::map<U32, U32> mRowGen;                         // captured non-rigged row -> its generation at snapshot
    std::unordered_map<U32, SLBenchScene::MoverRec> mLast;   // last recorded pose per row
    std::set<U32> mGone;                                // rows released during the capture
    std::set<U32> mMoved;                               // rows whose pose changed during the capture
    std::set<U32> mPendingSlots;                        // mirrors asked back (cluster-released)
    std::set<U32> mSlotsDone;
    std::set<U32> mSlotHasWeights;                      // captured slot ids that carry skin weights
    std::unordered_map<U32, U32> mSkinRemap;            // live skin_id -> capture skin_id
    std::unordered_map<U32, U32> mArmatureRemap;        // live joint-table slot -> capture armature id
    std::vector<U32> mArmatureLiveSlot;                 // capture armature id -> live joint-table slot
    std::vector<std::vector<F32>> mLastPose;            // capture armature id -> last 216*12 pose floats
    struct TexPrio
    {
        U8  tier = 2u;       // 0 = env/light/near-alpha, 1 = far-alpha/aux, 2 = opaque
        F32 dist_sq = 1e30f; // min squared distance from snapshot camera
    };
    std::map<LLUUID, TexPrio> mTexPrio;
    struct TexWait;
    std::vector<std::unique_ptr<TexWait>> mTexWaits;
    LLLoadedCallbackEntry::source_callback_list_t mCallbackList;   // our loaded callbacks (cleanup)
    // Counts for the manifest.
    U32 mSkipRigged = 0, mSkipHud = 0, mSkipWorn = 0, mRiggedCount = 0, mWornCount = 0;
    U32 mSlotsMissing = 0, mTexMissing = 0, mLightsMax = 0;

    std::thread mWriter;
    std::atomic<int> mWriteResult{ 0 };   // 0 running, 1 ok, -1 failed
    std::atomic<U32> mWriteDone{ 0 };
    std::atomic<U32> mWriteTotal{ 0 };
    std::atomic<bool> mWriteCancel{ false };
    std::string mWriteMessage;
};

#endif // SL_BENCHCAPTURE_H
