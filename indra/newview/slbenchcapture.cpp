/**
 * @file slbenchcapture.cpp
 * @brief Render benchmark scene capture (#1304). See slbenchcapture.h, slbenchscene.h.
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

#include "llviewerprecompiledheaders.h"

#include "slbenchcapture.h"

#include "hbxxh.h"
#include "llagent.h"
#include "llcleanparticlestore.h"
#include "llcleanskinstore.h"
#include "llenvironment.h"
#include "llframetimer.h"
#include "llimagepng.h"
#include "llpngwrapper.h"
#include "llsdserialize.h"
#include "lltexturedata.h"
#include "lltimer.h"
#include "llversioninfo.h"
#include "llviewercamera.h"
#include "llviewerregion.h"
#include "llviewertexture.h"
#include "llviewertexturelist.h"
#include "llworldclock.h"

#include <boost/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>
#include <new>
#include <thread>

using namespace SLBenchScene;

namespace
{
    constexpr U32 kSentinel = 0xFFFFFFFFu;

    template <typename T>
    void appendPod(std::vector<U8>& out, const T& v)
    {
        const U8* p = reinterpret_cast<const U8*>(&v);
        out.insert(out.end(), p, p + sizeof(T));
    }

    void appendBytes(std::vector<U8>& out, const void* p, size_t n)
    {
        const U8* b = static_cast<const U8*>(p);
        out.insert(out.end(), b, b + n);
    }

    MoverRec moverFrom(U32 row, const LLCleanInstanceStore::Instance& in, U32 kind)
    {
        MoverRec m;
        std::memset(&m, 0, sizeof(m));
        m.row = row;
        m.kind = kind;
        std::memcpy(m.model, in.model_matrix, sizeof(m.model));
        std::memcpy(m.spin_axis, in.spin_axis, sizeof(m.spin_axis));
        std::memcpy(m.spin_pivot, in.spin_pivot, sizeof(m.spin_pivot));
        return m;
    }

    bool samePose(const MoverRec& a, const MoverRec& b)
    {
        return !std::memcmp(a.model, b.model, sizeof(a.model)) && !std::memcmp(a.spin_axis, b.spin_axis, sizeof(a.spin_axis))
            && !std::memcmp(a.spin_pivot, b.spin_pivot, 3 * sizeof(F32));
    }

    // One file being written: content hashed as it goes.
    struct Sink
    {
        FILE* f = nullptr;
        HBXXH64 hash;
        U64 bytes = 0;
        bool ok = true;

        explicit Sink(const std::string& path) : f(std::fopen(path.c_str(), "wb")) { ok = f != nullptr; }
        ~Sink() { if (f) std::fclose(f); }
        void put(const void* p, size_t n)
        {
            if (!ok || !n) return;
            ok = std::fwrite(p, 1, n, f) == n;
            hash.update(p, n);
            bytes += n;
        }
        bool close()
        {
            if (f) { ok = (std::fclose(f) == 0) && ok; f = nullptr; }
            return ok;
        }
    };

    bool writeBin(const std::string& dir, const char* name, U32 version, U32 kind, U64 count, const void* payload,
                  size_t bytes, boost::json::object& files)
    {
        Sink s(dir + "/" + name);
        FileHeader h;
        std::memcpy(h.magic, kMagic, sizeof(h.magic));
        h.version = version;
        h.kind = kind;
        h.count = count;
        s.put(&h, sizeof(h));
        s.put(payload, bytes);
        const U64 n = s.bytes;
        const std::string digest = hex64(s.hash.digest());
        if (!s.close()) return false;
        boost::json::object fo;
        fo["bytes"] = n;
        fo["xxh64"] = digest;
        files[name] = std::move(fo);
        return true;
    }

    bool allFiniteF32(const F32* v, size_t n)
    {
        for (size_t i = 0; i < n; ++i)
            if (!std::isfinite(v[i])) return false;
        return true;
    }

    void sanitizeJoints12(F32* world12, U32 joint_count)
    {
        static const F32 kIdent12[12] = {
            1.f, 0.f, 0.f, 0.f,
            0.f, 1.f, 0.f, 0.f,
            0.f, 0.f, 1.f, 0.f
        };
        for (U32 j = 0; j < joint_count; ++j)
        {
            F32* dst = world12 + (size_t)j * LLCleanSkinStore::JOINT_WORLD_FLOATS;
            if (!allFiniteF32(dst, LLCleanSkinStore::JOINT_WORLD_FLOATS))
                std::memcpy(dst, kIdent12, sizeof(kIdent12));
        }
    }

    bool writeText(const std::string& path, const std::string& text)
    {
        const std::string tmp = path + ".tmp";
        FILE* f = std::fopen(tmp.c_str(), "wb");
        if (!f) return false;
        bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
        ok = (std::fclose(f) == 0) && ok;
        return ok && std::rename(tmp.c_str(), path.c_str()) == 0;
    }
}

// A texture being gathered. Its CPU copy, when it has one, is held under a lease (#707);
// otherwise LL's loaded-callback path (the one Save As uses, #655) decodes it from the local
// cache at the level the GPU shows and hands the raw pixels to onTexLoaded.
struct SLBenchCapture::TexWait
{
    LLUUID id;
    LLPointer<LLViewerFetchedTexture> tex;
    LLVKCpuLease lease;
    S32 want = 0;                 // discard level asked for
    LLPointer<LLImageRaw> got;    // from the callback
    S32 got_discard = -1;
    bool done = false;
};

namespace
{
    // The capture a loaded callback reports to; generation-checked (a callback can outlive it).
    SLBenchCapture* sActiveCapture = nullptr;
    U32 sCaptureGen = 0;
    struct TexCb { U32 gen; size_t index; };
}

SLBenchCapture::SLBenchCapture() = default;

SLBenchCapture::~SLBenchCapture()
{
    // (SLBench::shutdown aborts a capture while the texture list still exists: no callbacks
    // are pending by the time this static goes)
    if (sActiveCapture == this) sActiveCapture = nullptr;
    if (mWriter.joinable()) mWriter.join();
}

// static
void SLBenchCapture::onTexLoaded(bool success, LLViewerFetchedTexture* /*src_vi*/, LLImageRaw* src, LLImageRaw* /*aux*/,
                                 S32 discard, bool final, void* userdata)
{
    TexCb* cb = static_cast<TexCb*>(userdata);
    SLBenchCapture* self = sActiveCapture;
    if (self && cb->gen == sCaptureGen && self->mPhase == TEXTURES && cb->index < self->mTexWaits.size())
    {
        TexWait& w = *self->mTexWaits[cb->index];
        if (success && src && src->getData() && src->getWidth() && src->getHeight() && !w.done
            && (w.got.isNull() || discard < w.got_discard))
        {
            try
            {
                w.got = new LLImageRaw(src->getData(), src->getWidth(), src->getHeight(), src->getComponents());
                w.got_discard = discard;
            }
            catch (const std::bad_alloc&)
            {
                w.got = nullptr;   // left out (counted missing); never fatal
            }
        }
        if (final || !success || (w.got.notNull() && w.got_discard <= w.want)) w.done = true;
    }
    if (final || !success) delete cb;
}

const char* SLBenchCapture::phaseName(Phase p)
{
    switch (p)
    {
        case IDLE: return "idle";
        case SNAPSHOT: return "snapshot";
        case RECORD: return "record";
        case TEXTURES: return "textures";
        case WRITING: return "writing";
        case DONE: return "done";
        case FAILED: return "failed";
    }
    return "?";
}

bool SLBenchCapture::start(const std::string& dir, F32 seconds, U64 budget_bytes, std::string& err)
{
    if (busy())
    {
        err = "a capture is already running";
        return false;
    }
    if (mWriter.joinable()) mWriter.join();
    if (!makeOutputDir(dir, err)) return false;
    {
        std::error_code ec;
        if (std::filesystem::exists(std::filesystem::path(dir) / "manifest.json", ec))
        {
            err = dir + " already holds a capture";
            return false;
        }
    }
    mDir = dir;
    mSeconds = llclamp(seconds, 0.f, 600.f);
    mBudget = budget_bytes;
    mError.clear();
    mMessage.clear();
    mTruncated = false;
    mWarmupFrame = true;
    mLastSample = -1;
    mData = std::make_unique<Data>();
    mCamera.clear();
    mRowGen.clear();
    mLast.clear();
    mGone.clear();
    mMoved.clear();
    mPendingSlots.clear();
    mSlotsDone.clear();
    mSlotHasWeights.clear();
    mSkinRemap.clear();
    mArmatureRemap.clear();
    mArmatureLiveSlot.clear();
    mLastPose.clear();
    mTexPrio.clear();
    dropTextureWaits();
    sActiveCapture = this;
    mSkipRigged = mSkipHud = mSkipWorn = mRiggedCount = mWornCount = mSlotsMissing = mTexMissing = mLightsMax = 0;
    mWriteResult = 0;
    mWriteDone = 0;
    mWriteTotal = 0;
    mWriteCancel = false;
    mPhase = SNAPSHOT;
    LL_INFOS("Bench") << "capture: starting, " << mSeconds << " s into " << mDir << " (budget "
                      << (mBudget >> 20) << " MB)" << LL_ENDL;
    return true;
}

void SLBenchCapture::dropTextureWaits()
{
    ++sCaptureGen;   // late callbacks report to nobody
    LLLoadedCallbackEntry::cleanUpCallbackList(&mCallbackList);   // (each pending one is called final + failed)
    mTexWaits.clear();   // leases released
}

void SLBenchCapture::fail(const std::string& why)
{
    mError = why;
    mPhase = FAILED;
    mData.reset();
    dropTextureWaits();
    LL_WARNS("Bench") << "capture failed: " << why << LL_ENDL;
}

void SLBenchCapture::abort(const std::string& why)
{
    if (mPhase == WRITING)
    {
        mWriteCancel.store(true);
    }
    else if (busy())
    {
        fail("aborted: " + why);
    }
}

void SLBenchCapture::shutdown()
{
    abort("viewer exiting");
    if (mWriter.joinable()) mWriter.join();
}

U64 SLBenchCapture::heldBytes() const
{
    if (!mData) return 0;
    const Data& d = *mData;
    U64 n = d.instances.size() * sizeof(InstanceRec) + d.groups.size() * sizeof(GroupRec) + d.slots.size()
          + d.materials.size() * sizeof(MaterialRec) + d.terrain.size() * sizeof(TerrainRec)
          + d.probes.size() * sizeof(LLVKProbe) + d.regions.size() * sizeof(LLVKProbeRegion)
          + d.lights.size() + d.movers.size() + d.skins.size() * sizeof(SkinRec) + d.poses.size();
    for (const Texture& t : d.textures)
        if (t.raw.notNull()) n += (U64)t.raw->getDataSize();
    return n;
}

void SLBenchCapture::noteTexture(const LLUUID& id, U8 tier, F32 dist_sq)
{
    if (id.isNull()) return;
    auto it = mTexPrio.find(id);
    if (it == mTexPrio.end())
    {
        mTexPrio.emplace(id, TexPrio{ tier, dist_sq });
    }
    else if (tier < it->second.tier || (tier == it->second.tier && dist_sq < it->second.dist_sq))
    {
        it->second.tier = tier;
        it->second.dist_sq = dist_sq;
    }
}

void SLBenchCapture::noteTexture(const U8 bytes[16], U8 tier, F32 dist_sq)
{
    LLUUID id;
    std::memcpy(id.mData, bytes, 16);
    noteTexture(id, tier, dist_sq);
}

bool SLBenchCapture::captureSlot(U32 slot)
{
    LLCleanMeshAsset& mesh = LLCleanMeshAsset::instance();
    LLCleanMeshAsset::SlotInfo si{};
    if (!mesh.debugGetSlotInfo(slot, si) || si.index_count == 0) return true;   // nothing resident: nothing to keep
    U32 nv = 0, ni = 0, nw = 0;
    const LLCleanMeshAsset::QVertex* range = mesh.cpuSlotPacked(slot, nv);
    const U16* idx = mesh.cpuSlotIndices(slot, ni);
    if (!range || !idx || nv == 0 || ni == 0)
    {
        mesh.requestMirror(slot, "bench capture");
        return false;
    }
    const LLCleanMeshAsset::MirrorWeight* wts = mesh.cpuSlotWeights(slot, nw);
    const bool has_w = wts && nw == nv;
    SlotRec r{ slot, nv, ni, has_w ? 1u : 0u };
    std::vector<U8>& out = mData->slots;
    appendPod(out, r);
    appendBytes(out, range, (size_t)(nv + LLCleanMeshAsset::QV_HEADER) * sizeof(LLCleanMeshAsset::QVertex));
    appendBytes(out, idx, (size_t)ni * sizeof(U16));
    if (has_w)
    {
        appendBytes(out, wts, (size_t)nv * sizeof(LLCleanMeshAsset::MirrorWeight));
        mSlotHasWeights.insert(slot);
    }
    ++mData->slot_count;
    return true;
}

U32 SLBenchCapture::mapArmature(U32 live_slot)
{
    auto it = mArmatureRemap.find(live_slot);
    if (it != mArmatureRemap.end()) return it->second;
    if (mArmatureLiveSlot.size() >= kMaxArmatures) return kSentinel;
    F32 probe[kMaxArmatureJoints * LLCleanSkinStore::JOINT_WORLD_FLOATS];
    if (!LLCleanSkinStore::instance().copyArmatureJointsForCapture(live_slot, probe)) return kSentinel;
    const U32 compact = (U32)mArmatureLiveSlot.size();
    mArmatureRemap[live_slot] = compact;
    mArmatureLiveSlot.push_back(live_slot);
    mLastPose.emplace_back();
    return compact;
}

void SLBenchCapture::recordPoses(U32 sample, bool force_all)
{
    if (mArmatureLiveSlot.empty() || !mData) return;
    constexpr size_t kPoseFloats = (size_t)kMaxArmatureJoints * LLCleanSkinStore::JOINT_WORLD_FLOATS;
    LLCleanSkinStore& skins = LLCleanSkinStore::instance();
    std::vector<U32> changed;
    std::vector<std::vector<F32>> cur(mArmatureLiveSlot.size());
    for (U32 a = 0; a < (U32)mArmatureLiveSlot.size(); ++a)
    {
        cur[a].resize(kPoseFloats);
        if (!skins.copyArmatureJointsForCapture(mArmatureLiveSlot[a], cur[a].data()))
        {
            if (mLastPose[a].size() == kPoseFloats)
                cur[a] = mLastPose[a];
            else
                std::fill(cur[a].begin(), cur[a].end(), std::numeric_limits<F32>::quiet_NaN());
        }
        sanitizeJoints12(cur[a].data(), kMaxArmatureJoints);
        if (force_all || mLastPose[a].size() != kPoseFloats
            || std::memcmp(cur[a].data(), mLastPose[a].data(), kPoseFloats * sizeof(F32)) != 0)
        {
            changed.push_back(a);
            mLastPose[a] = cur[a];
        }
    }
    SampleHdr h{ sample, (U32)changed.size() };
    appendPod(mData->poses, h);
    for (U32 a : changed)
    {
        PoseHdr ph{ a, kMaxArmatureJoints, 0u, 0u };
        appendPod(mData->poses, ph);
        appendBytes(mData->poses, mLastPose[a].data(), kPoseFloats * sizeof(F32));
    }
    ++mData->pose_samples;
}

bool SLBenchCapture::snapshot(const LLVKWorldFrame& wf)
{
    LLCleanInstanceStore& store = LLCleanInstanceStore::instance();
    const U8* bytes = store.cpuInstanceBytes();
    const U32 n = store.cpuInstanceCount();
    if (!bytes || !n)
    {
        fail("the instance store is empty (not in world yet?)");
        return false;
    }
    const U32* gens = store.rowGenerations();
    F32 d[3];
    store.renderOffset(d);
    const F32 to_agent[3] = { -d[0], -d[1], -d[2] };
    mStartTime = wf.time;
    Data& data = *mData;

    LLCleanSkinStore& skins = LLCleanSkinStore::instance();
    const LLVector3 cam_pos = LLViewerCamera::getInstance()->getOrigin();
    std::set<U32> groups, mats, trecs;
    std::unordered_map<U32, TexPrio> mat_prio;
    auto update_mat_prio = [&](U32 mat_id, U8 tier, F32 dist_sq)
    {
        auto it = mat_prio.find(mat_id);
        if (it == mat_prio.end())
            mat_prio.emplace(mat_id, TexPrio{ tier, dist_sq });
        else if (tier < it->second.tier || (tier == it->second.tier && dist_sq < it->second.dist_sq))
        {
            it->second.tier = tier;
            it->second.dist_sq = dist_sq;
        }
    };
    for (U32 id = 0; id < n; ++id)
    {
        LLCleanInstanceStore::Instance in;
        std::memcpy(&in, bytes + (size_t)id * sizeof(in), sizeof(in));
        if (in.lod_group_id == kSentinel) continue;
        if (in.flags & kFlagHud) { ++mSkipHud; continue; }

        const bool is_terrain = (in.flags & kFlagTerrain) != 0u;
        const bool is_rigged = !is_terrain && ((in.flags & kFlagRigged) != 0u);
        const bool is_worn_rigid = !is_terrain && !is_rigged && ((in.flags & kFlagWorn) != 0u);

        if (is_rigged)
        {
            auto it = mSkinRemap.find(in.skin_id);
            U32 compact_skin = kSentinel;
            if (it != mSkinRemap.end())
            {
                compact_skin = it->second;
            }
            else if (data.skins.size() < kMaxSkins)
            {
                U32 live_arm = 0, jc = 0;
                SkinRec sr{};
                if (skins.copySkinForCapture(in.skin_id, live_arm, jc, sr.joint_nums, sr.inv_bind, sr.bind_shape)
                    && jc > 0 && jc <= kMaxSkinJoints
                    && allFiniteF32(sr.bind_shape, 16) && sr.bind_shape[15] == 1.f
                    && allFiniteF32(sr.inv_bind, (size_t)jc * 16))
                {
                    bool joints_ok = true;
                    for (U32 j = 0; j < jc; ++j)
                        if (sr.joint_nums[j] < 0 || sr.joint_nums[j] >= (S32)kMaxArmatureJoints) { joints_ok = false; break; }
                    const U32 compact_arm = joints_ok ? mapArmature(live_arm) : kSentinel;
                    if (compact_arm != kSentinel)
                    {
                        compact_skin = (U32)data.skins.size();
                        sr.skin = compact_skin;
                        sr.armature = compact_arm;
                        sr.joint_count = jc;
                        sr.pad = 0;
                        if (jc < kMaxSkinJoints)
                        {
                            std::memset(sr.joint_nums + jc, 0, (kMaxSkinJoints - jc) * sizeof(S32));
                            std::memset(sr.inv_bind + (size_t)jc * 16, 0, (size_t)(kMaxSkinJoints - jc) * 16 * sizeof(F32));
                        }
                        data.skins.push_back(sr);
                        mSkinRemap[in.skin_id] = compact_skin;
                    }
                }
            }
            if (compact_skin == kSentinel) { ++mSkipRigged; continue; }
            in.skin_id = compact_skin;
            ++mRiggedCount;
        }
        else if (is_worn_rigid)
        {
            const U32 compact_arm = mapArmature(in.skin_id);
            if (compact_arm == kSentinel) { ++mSkipWorn; continue; }
            in.skin_id = compact_arm;
            ++mWornCount;
        }

        LLCleanInstanceStore::translateRow(in, to_agent);   // store frame -> agent frame (#568)
        in.flags &= ~LLCleanInstanceStore::REZFX_FLAGS;     // effect-manager slots mean nothing on replay
        if (in.spin_axis[0] != 0.f || in.spin_axis[1] != 0.f || in.spin_axis[2] != 0.f)
            in.spin_axis[3] -= (F32)mStartTime;             // spin t0 relative to the capture start
        InstanceRec rec;
        rec.row = id;
        rec.active = 0;
        rec.inst = in;
        data.instances.push_back(rec);
        if (!is_rigged)
        {
            mRowGen[id] = gens ? gens[id] : 0u;
            mLast[id] = moverFrom(id, in, MOVER_POSE);
        }
        groups.insert(in.lod_group_id);
        mats.insert(in.material_id);
        // Closest point on world AABB (or translation) to snapshot camera for texture prioritization.
        F32 dsq = 0.f;
        const bool valid_aabb = (in.aabb_max[0] >= in.aabb_min[0])
                             && (in.aabb_max[1] >= in.aabb_min[1])
                             && (in.aabb_max[2] >= in.aabb_min[2]);
        if (valid_aabb && !is_rigged)
        {
            const F32 cx = llclamp(cam_pos.mV[0], in.aabb_min[0], in.aabb_max[0]) - cam_pos.mV[0];
            const F32 cy = llclamp(cam_pos.mV[1], in.aabb_min[1], in.aabb_max[1]) - cam_pos.mV[1];
            const F32 cz = llclamp(cam_pos.mV[2], in.aabb_min[2], in.aabb_max[2]) - cam_pos.mV[2];
            dsq = cx * cx + cy * cy + cz * cz;
        }
        else
        {
            const F32 cx = in.model_matrix[12] - cam_pos.mV[0];
            const F32 cy = in.model_matrix[13] - cam_pos.mV[1];
            const F32 cz = in.model_matrix[14] - cam_pos.mV[2];
            dsq = cx * cx + cy * cy + cz * cz;
        }
        const bool is_alpha = (in.flags & (2u | 4u)) != 0u;
        const U8 tier = (is_alpha && dsq <= 32.f * 32.f) ? 0u : (is_alpha ? 1u : 2u);
        update_mat_prio(in.material_id, tier, dsq);
        if (is_terrain) trecs.insert(in.skin_id);
    }
    if (data.instances.empty())
    {
        fail("no static scene rows to capture");
        return false;
    }

    // LOD groups and their geometry.
    const LLCleanMeshAsset::LodGroup* lg = reinterpret_cast<const LLCleanMeshAsset::LodGroup*>(
        LLCleanMeshAsset::instance().cpuLodGroupBytes());
    const U32 ng = LLCleanMeshAsset::instance().cpuLodGroupCount();
    std::set<U32> slots;
    for (U32 gid : groups)
    {
        if (!lg || gid >= ng) continue;
        GroupRec g;
        g.gid = gid;
        for (S32 l = 0; l < LLCleanMeshAsset::NUM_LOD; ++l)
        {
            g.slot[l] = lg[gid].slot[l];
            if (g.slot[l] != LLCleanMeshAsset::LOD_SENTINEL) slots.insert(g.slot[l]);
        }
        data.groups.push_back(g);
    }
    for (U32 s : slots)
    {
        if (captureSlot(s)) mSlotsDone.insert(s);
        else mPendingSlots.insert(s);
        if (heldBytes() > mBudget)
        {
            fail("the scene geometry alone exceeds the capture budget (BenchCaptureBudgetMB)");
            return false;
        }
    }

    // Terrain records (their materials join the material set).
    if (!trecs.empty())
    {
        const U8* tb = LLCleanMaterialStore::instance().cpuTerrainBytes();
        const U32 nt = LLCleanMaterialStore::instance().cpuTerrainCount();
        for (U32 t : trecs)
        {
            if (!tb || t >= nt) continue;
            TerrainRec tr{};
            tr.idx = t;
            std::memcpy(&tr.rec, tb + (size_t)t * sizeof(LLCleanMaterialStore::TerrainRecord), sizeof(tr.rec));
            for (U32 m : tr.rec.mat)
            {
                mats.insert(m);
                update_mat_prio(m, 2u, 0.f);
            }
            data.terrain.push_back(tr);
        }
    }

    // Materials (texture UUIDs noted with camera-distance and alpha priority for the texture phase).
    for (U32 m : mats)
    {
        LLCleanMaterialStore::MaterialDesc desc;
        if (!LLCleanMaterialStore::instance().descFor(m, desc)) continue;
        data.materials.push_back(toRec(m, desc));
        TexPrio mp{};
        if (auto it = mat_prio.find(m); it != mat_prio.end()) mp = it->second;
        noteTexture(desc.base_color_id, mp.tier, mp.dist_sq);
        const U8 aux_tier = (U8)std::max<U8>(mp.tier, 1u);
        noteTexture(desc.normal_id, aux_tier, mp.dist_sq);
        noteTexture(desc.mr_id, aux_tier, mp.dist_sq);
        noteTexture(desc.emissive_id, aux_tier, mp.dist_sq);
    }

    // Environment, probes and their textures. The settings objects too: some renderer modules
    // (lens flare, stars, physical sky, fog) read LLEnvironment directly.
    if (LLSettingsSky::ptr_t sky = LLEnvironment::instance().getCurrentSky())
    {
        std::ostringstream os;
        LLSDSerialize::toXML(sky->getSettings(), os);
        data.sky_xml = os.str();
    }
    if (LLSettingsWater::ptr_t water = LLEnvironment::instance().getCurrentWater())
    {
        std::ostringstream os;
        LLSDSerialize::toXML(water->getSettings(), os);
        data.water_xml = os.str();
    }
    envFromFrame(wf, data.env);
    data.probes = wf.probes;
    data.regions = wf.probe_regions;
    for (const auto& t : wf.water_normal) noteTexture(t);
    for (const auto& t : wf.cloud_noise) noteTexture(t);
    for (const auto& t : wf.sky_tex) noteTexture(t);

    // Active non-HUD GPU particle emitters and their textures (optional particles.bin).
    {
        const LLCleanParticleStore& ps = LLCleanParticleStore::instance();
        if (ps.ready() && ps.emitterCount() > 0u)
        {
            const CleanEmitter* ems = ps.emitterData();
            const std::map<U32, LLUUID>& em_tex = ps.emitterTextures();
            const F64 now_s = LLFrameTimer::getElapsedSeconds();
            const U32 n = std::min(ps.emitterCount(), kMaxParticleEmitters);
            for (U32 slot = 0; slot < n; ++slot)
            {
                const F64 fed = ps.emitterLastFed(slot);
                if (fed <= 0.0 || now_s - fed > 1.0) continue;
                const CleanEmitter& e = ems[slot];
                if (e.misc[3] == 0u || e.accel[3] <= 0.f) continue;
                const CleanPartFogDesc* fg = ps.emitterFog(slot);
                if (fg && fg->hud) continue;
                ParticleEmitterRec rec{};
                rec.source_id = e.misc[3];
                rec.emitter = e;
                rec.emitter.misc[2] = 0u;   // replay drives deterministic burst timing
                LLUUID tid;
                if (auto it = em_tex.find(slot); it != em_tex.end()) tid = it->second;
                if (tid.isNull() && fg) tid = fg->texture;
                std::memcpy(rec.tex, tid.mData, 16);
                if (fg && fg->valid)
                {
                    rec.has_fog = 1u;
                    rec.fog_hash = fg->hash;
                    rec.fog_flags = fg->flags;
                    rec.fog_blend_pair = fg->blend_pair;
                    rec.fog_burst_count = fg->burst_count;
                    rec.fog_burst_rate = fg->burst_rate;
                    rec.fog_part_age = fg->part_age;
                    rec.fog_speed_min = fg->speed_min;
                    rec.fog_speed_max = fg->speed_max;
                    rec.fog_burst_radius = fg->burst_radius;
                    std::memcpy(rec.fog_start_scale, fg->start_scale, sizeof(rec.fog_start_scale));
                    std::memcpy(rec.fog_end_scale, fg->end_scale, sizeof(rec.fog_end_scale));
                    std::memcpy(rec.fog_start_color, fg->start_color, sizeof(rec.fog_start_color));
                    std::memcpy(rec.fog_end_color, fg->end_color, sizeof(rec.fog_end_color));
                    std::memcpy(rec.fog_glow, fg->glow, sizeof(rec.fog_glow));
                    std::memcpy(rec.fog_accel, fg->accel, sizeof(rec.fog_accel));
                    std::memcpy(rec.fog_pos, fg->pos, sizeof(rec.fog_pos));
                    rec.fog_attachment = fg->attachment ? 1u : 0u;
                    rec.fog_hud = fg->hud ? 1u : 0u;
                }
                const F32 dx = e.pos[0] - cam_pos.mV[0];
                const F32 dy = e.pos[1] - cam_pos.mV[1];
                const F32 dz = e.pos[2] - cam_pos.mV[2];
                if (tid.notNull()) noteTexture(tid, 0u, dx * dx + dy * dy + dz * dz);
                data.particles.push_back(rec);
            }
        }
    }

    // Initial pose sample (sample 0 must list every captured armature).
    recordPoses(0u, true);

    LL_INFOS("Bench") << "capture: snapshot " << data.instances.size() << " rows (" << mRiggedCount << " rigged, "
                      << mWornCount << " worn rigid; " << mSkipRigged << " rigged, " << mSkipHud << " HUD, "
                      << mSkipWorn << " worn skipped), " << data.skins.size() << " skins, "
                      << mArmatureLiveSlot.size() << " armatures, " << data.groups.size() << " LOD groups, "
                      << data.slot_count << " slots (" << mPendingSlots.size() << " mirrors requested), "
                      << data.materials.size() << " materials, " << data.terrain.size() << " terrain records, "
                      << data.particles.size() << " particle emitters, "
                      << mTexPrio.size() << " textures so far" << LL_ENDL;
    return true;
}

void SLBenchCapture::record(const LLVKWorldFrame& wf)
{
    const F64 t = wf.time - mStartTime;
    const S64 sample = (S64)std::floor(t * kTrackHz);
    if (sample <= mLastSample) return;
    mLastSample = sample;
    Data& data = *mData;

    // Released mirrors asked back at the snapshot.
    for (auto it = mPendingSlots.begin(); it != mPendingSlots.end();)
    {
        if (captureSlot(*it)) { mSlotsDone.insert(*it); it = mPendingSlots.erase(it); }
        else ++it;
    }

    // Lights, verbatim.
    {
        SampleHdr h{ (U32)sample, (U32)wf.lights.size() };
        appendPod(data.lights, h);
        if (!wf.lights.empty()) appendBytes(data.lights, wf.lights.data(), wf.lights.size() * sizeof(LLVKLight));
        ++data.light_samples;
        mLightsMax = llmax(mLightsMax, (U32)wf.lights.size());
        for (const LLVKLight& l : wf.lights) noteTexture(l.tex_uuid);
    }

    // Movers: captured rows whose pose changed since their last recorded one, or that went away.
    {
        LLCleanInstanceStore& store = LLCleanInstanceStore::instance();
        const U8* bytes = store.cpuInstanceBytes();
        const U32 n = store.cpuInstanceCount();
        const U32* gens = store.rowGenerations();
        F32 d[3];
        store.renderOffset(d);
        const F32 to_agent[3] = { -d[0], -d[1], -d[2] };
        std::vector<MoverRec> changed;
        for (const auto& kv : mRowGen)
        {
            const U32 id = kv.first;
            if (mGone.count(id)) continue;
            const bool same_row = bytes && id < n && (!gens || gens[id] == kv.second);
            LLCleanInstanceStore::Instance in;
            if (same_row) std::memcpy(&in, bytes + (size_t)id * sizeof(in), sizeof(in));
            if (!same_row || in.lod_group_id == kSentinel)
            {
                MoverRec gone = mLast[id];
                gone.kind = MOVER_GONE;
                changed.push_back(gone);
                mGone.insert(id);
                continue;
            }
            LLCleanInstanceStore::translateRow(in, to_agent);
            if (in.spin_axis[0] != 0.f || in.spin_axis[1] != 0.f || in.spin_axis[2] != 0.f)
                in.spin_axis[3] -= (F32)mStartTime;
            const MoverRec m = moverFrom(id, in, MOVER_POSE);
            MoverRec& last = mLast[id];
            if (!samePose(m, last))
            {
                changed.push_back(m);
                last = m;
                mMoved.insert(id);
            }
        }
        SampleHdr h{ (U32)sample, (U32)changed.size() };
        appendPod(data.movers, h);
        if (!changed.empty()) appendBytes(data.movers, changed.data(), changed.size() * sizeof(MoverRec));
        ++data.mover_samples;
    }

    // Armature pose deltas (sample 0 was captured at snapshot).
    if (sample > 0) recordPoses((U32)sample, false);

    // Camera, as a path key.
    {
        LLViewerCamera* cam = LLViewerCamera::getInstance();
        SLBenchPath::Key k;
        k.t = (F64)sample / kTrackHz;
        k.pos = cam->getOrigin();
        k.rot = cam->getQuaternion();
        k.fov = cam->getView();
        k.segment = "capture";
        mCamera.append(k);
    }

    if (heldBytes() > mBudget)
    {
        mTruncated = true;
        LL_WARNS("Bench") << "capture: tracks reached the budget at " << t << " s; stopping the recording there" << LL_ENDL;
        beginTextures();
        return;
    }
    if (t >= mSeconds) beginTextures();
}

void SLBenchCapture::beginTextures()
{
    mPhase = TEXTURES;
    mTexStart = LLTimer::getTotalSeconds();
    std::vector<std::pair<LLUUID, TexPrio>> ordered(mTexPrio.begin(), mTexPrio.end());
    std::sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) {
        if (a.second.tier != b.second.tier) return a.second.tier < b.second.tier;
        if (a.second.dist_sq != b.second.dist_sq) return a.second.dist_sq < b.second.dist_sq;
        return a.first < b.first;
    });
    for (const auto& entry : ordered)
    {
        const LLUUID& id = entry.first;
        auto w = std::make_unique<TexWait>();
        w->id = id;
        w->tex = LLViewerTextureManager::findFetchedTexture(id, TEX_LIST_STANDARD);
        LLTextureData* gl = w->tex.notNull() ? w->tex->getTextureData() : nullptr;
        if (!gl)
        {
            w->done = true;   // not loaded in this session: missing
        }
        else if (gl->getVKCpuData())
        {
            w->lease.hold(gl, LLTextureData::VKLEASE_CALLBACK);   // the copy stays until written
            w->done = true;
        }
        else
        {
            // No CPU copy (dropped, or served straight from the GPU-ready disk cache): ask for
            // a decode at the level the texture shows now (the budget bounds what is kept).
            w->want = llclamp(w->tex->getDiscardLevel(), 0, (S32)MAX_DISCARD_LEVEL);
            w->tex->forceToSaveRawImage(w->want);
            w->tex->setLoadedCallback(&SLBenchCapture::onTexLoaded, w->want, true, false,
                                      new TexCb{ sCaptureGen, mTexWaits.size() }, &mCallbackList);
        }
        mTexWaits.push_back(std::move(w));
    }
    LL_INFOS("Bench") << "capture: recorded " << mData->light_samples << " samples; gathering " << mTexPrio.size()
                      << " textures" << LL_ENDL;
}

void SLBenchCapture::finishTextures()
{
    Data& data = *mData;
    for (const auto& w : mTexWaits)
    {
        LLTextureData* gl = w->tex.notNull() ? w->tex->getTextureData() : nullptr;
        const LLImageRaw* raw = w->got.notNull() ? w->got.get() : (gl ? gl->getVKCpuData() : nullptr);
        if (!raw && w->tex.notNull() && w->tex->hasSavedRawImage()) raw = w->tex->getSavedRawImage();
        if (!raw || !raw->getData() || raw->getWidth() == 0 || raw->getHeight() == 0)
        {
            ++mTexMissing;
            continue;
        }
        if (heldBytes() + (U64)raw->getDataSize() > mBudget)
        {
            ++mTexMissing;
            mTruncated = true;
            continue;
        }
        Texture t;
        t.id = w->id;
        t.discard = w->got.notNull() ? w->got_discard : w->tex->getDiscardLevel();
        t.raw = new LLImageRaw(raw->getData(), raw->getWidth(), raw->getHeight(), raw->getComponents());
        if (t.raw.isNull() || !t.raw->getData())
        {
            ++mTexMissing;   // allocation failed: left out, never fatal
            continue;
        }
        data.textures.push_back(std::move(t));
    }
    dropTextureWaits();
    // Filter out any rigged row whose LOD group ended up without complete weighted slots
    // (SLBenchReplay refuses captures containing a rigged row without weights).
    if (mRiggedCount > 0)
    {
        std::set<U32> weighted_groups;
        for (const GroupRec& g : data.groups)
        {
            bool any_slot = false, all_weighted = true;
            for (S32 l = 0; l < LLCleanMeshAsset::NUM_LOD; ++l)
            {
                const U32 s = g.slot[l];
                if (s == LLCleanMeshAsset::LOD_SENTINEL || !mSlotsDone.count(s)) continue;
                any_slot = true;
                if (!mSlotHasWeights.count(s)) all_weighted = false;
            }
            if (any_slot && all_weighted) weighted_groups.insert(g.gid);
        }
        std::vector<InstanceRec> kept;
        kept.reserve(data.instances.size());
        mRiggedCount = 0;
        for (const InstanceRec& r : data.instances)
        {
            const bool is_rigged = !(r.inst.flags & kFlagTerrain) && (r.inst.flags & kFlagRigged);
            if (is_rigged && !weighted_groups.count(r.inst.lod_group_id))
            {
                ++mSkipRigged;
                continue;
            }
            if (is_rigged) ++mRiggedCount;
            kept.push_back(r);
        }
        data.instances.swap(kept);
    }
    for (InstanceRec& r : data.instances) r.active = mMoved.count(r.row) ? 1u : 0u;

    const U32 fmt_ver = (!data.skins.empty() || !data.poses.empty() || !data.particles.empty()) ? 2u : kFormatVersion;

    // Manifest head (the writer adds "files").
    boost::json::object m;
    m["format"] = "slipstream-bench-capture";
    m["version"] = fmt_ver;
    m["created"] = stamp();
    m["viewer"] = LLVersionInfo::instance().getChannelAndVersion();
    if (LLViewerRegion* region = gAgent.getRegion()) m["region"] = region->getName();
    m["seconds"] = (double)(mLastSample + 1) / kTrackHz;
    m["track_hz"] = kTrackHz;
    m["truncated"] = mTruncated;
    boost::json::object c;
    c["instances"] = data.instances.size();
    c["rigged_rows"] = mRiggedCount;
    c["worn_rows"] = mWornCount;
    c["skipped_rigged"] = mSkipRigged;
    c["skipped_hud"] = mSkipHud;
    c["skipped_worn"] = mSkipWorn;
    c["skins"] = data.skins.size();
    c["armatures"] = mArmatureLiveSlot.size();
    c["pose_samples"] = data.pose_samples;
    c["groups"] = data.groups.size();
    c["slots"] = data.slot_count;
    c["slots_missing"] = (U32)mPendingSlots.size();
    c["materials"] = data.materials.size();
    c["terrain_records"] = data.terrain.size();
    c["probes"] = data.probes.size();
    c["probe_regions"] = data.regions.size();
    c["light_samples"] = data.light_samples;
    c["lights_max"] = mLightsMax;
    c["mover_samples"] = data.mover_samples;
    c["particle_emitters"] = data.particles.size();
    c["textures"] = data.textures.size();
    c["textures_missing"] = mTexMissing;
    m["counts"] = std::move(c);
    boost::json::array missing = { "HUD attachments", "objects that appear after the capture starts",
                                   "environment changes during the capture (the first frame's sky and water are kept)",
                                   "light-takeover face links" };
    if (data.particles.empty()) missing.push_back("particles");
    m["missing"] = std::move(missing);
    boost::json::array tex;
    for (const Texture& t : data.textures)
    {
        boost::json::object to;
        to["id"] = t.id.asString();
        to["w"] = t.raw->getWidth();
        to["h"] = t.raw->getHeight();
        to["c"] = (S32)t.raw->getComponents();
        to["discard"] = t.discard;
        tex.push_back(std::move(to));
    }
    m["textures"] = std::move(tex);
    data.camera_json = mCamera.serialize();

    LL_INFOS("Bench") << "capture: writing v" << fmt_ver << " " << (heldBytes() >> 20) << " MB ("
                      << data.textures.size() << " textures, " << mTexMissing << " missing, "
                      << data.skins.size() << " skins, " << data.pose_samples << " pose samples)" << LL_ENDL;
    mPhase = WRITING;
    mWriteResult = 0;
    mWriteDone = 0;
    mWriteTotal = (U32)data.textures.size();
    mWriteCancel = false;
    mWriter = std::thread(&SLBenchCapture::writeAll, mData.release(), mDir, fmt_ver, boost::json::serialize(m),
                          &mWriteResult, &mWriteMessage, &mWriteDone, &mWriteTotal, &mWriteCancel);
}

void SLBenchCapture::worldFrame(const LLVKWorldFrame& wf)
{
    if (!wf.enabled || (mPhase != SNAPSHOT && mPhase != RECORD)) return;
    try
    {
        if (mPhase == SNAPSHOT)
        {
            // Wait one frame after start() so LLCleanAnimStore::enabled()==false runs a full
            // CPU pose evaluation pass into LLCleanSkinStore::mAvatarJointsCPU before snapshot().
            if (mWarmupFrame) { mWarmupFrame = false; return; }
            if (snapshot(wf)) mPhase = RECORD;
            return;
        }
        record(wf);
    }
    catch (const std::bad_alloc&)
    {
        fail("out of memory");   // allocation failure: the capture is dropped, the viewer goes on
    }
}

void SLBenchCapture::tick()
{
    if (mPhase == TEXTURES)
    {
        bool all = true;
        for (const auto& w : mTexWaits)
        {
            if (w->done) continue;
            LLTextureData* gl = w->tex.notNull() ? w->tex->getTextureData() : nullptr;
            if (!gl || (gl->getVKCpuData() && gl->getVKCpuData()->getData()))
            {
                if (gl) w->lease.hold(gl, LLTextureData::VKLEASE_CALLBACK);   // a copy arrived another way
                w->done = true;
            }
            else
            {
                all = false;
            }
        }
        if (all || LLTimer::getTotalSeconds() - mTexStart > kTextureWaitSec)
        {
            try { finishTextures(); }
            catch (const std::bad_alloc&) { fail("out of memory while gathering textures"); }
        }
        return;
    }
    if (mPhase == WRITING && mWriteResult.load() != 0)
    {
        if (mWriter.joinable()) mWriter.join();
        if (mWriteResult.load() > 0)
        {
            mPhase = DONE;
            mMessage = mWriteMessage;
            LL_INFOS("Bench") << "capture: done, " << mDir << " (" << mWriteMessage << ")" << LL_ENDL;
        }
        else
        {
            fail(mWriteMessage);
        }
    }
}

void SLBenchCapture::writeAll(Data* data_ptr, std::string dir, U32 format_version, std::string manifest_head,
                              std::atomic<int>* result, std::string* message,
                              std::atomic<U32>* write_done, std::atomic<U32>* write_total, std::atomic<bool>* write_cancel)
{
    std::unique_ptr<Data> data(data_ptr);
    boost::json::object files;
    U64 total = 0;
    auto fail = [&](const std::string& why) { *message = why; result->store(-1); };

    const Data& d = *data;
    if (write_total) write_total->store((U32)d.textures.size());
    if (write_cancel && write_cancel->load()) { fail("aborted"); return; }
    std::vector<U8> env;
    appendPod(env, d.env);
    if (!d.probes.empty()) appendBytes(env, d.probes.data(), d.probes.size() * sizeof(LLVKProbe));
    if (!d.regions.empty()) appendBytes(env, d.regions.data(), d.regions.size() * sizeof(LLVKProbeRegion));

    if (!writeBin(dir, "instances.bin", format_version, KIND_INSTANCES, d.instances.size(), d.instances.data(),
                  d.instances.size() * sizeof(InstanceRec), files)
        || !writeBin(dir, "groups.bin", format_version, KIND_GROUPS, d.groups.size(), d.groups.data(), d.groups.size() * sizeof(GroupRec), files)
        || !writeBin(dir, "slots.bin", format_version, KIND_SLOTS, d.slot_count, d.slots.data(), d.slots.size(), files)
        || !writeBin(dir, "materials.bin", format_version, KIND_MATERIALS, d.materials.size(), d.materials.data(),
                     d.materials.size() * sizeof(MaterialRec), files)
        || !writeBin(dir, "terrain.bin", format_version, KIND_TERRAIN, d.terrain.size(), d.terrain.data(), d.terrain.size() * sizeof(TerrainRec), files)
        || !writeBin(dir, "env.bin", format_version, KIND_ENV, 1, env.data(), env.size(), files)
        || !writeBin(dir, "lights.bin", format_version, KIND_LIGHTS, d.light_samples, d.lights.data(), d.lights.size(), files)
        || !writeBin(dir, "movers.bin", format_version, KIND_MOVERS, d.mover_samples, d.movers.data(), d.movers.size(), files)
        || (format_version >= 2u && (!writeBin(dir, "skins.bin", format_version, KIND_SKINS, d.skins.size(), d.skins.data(),
                                               d.skins.size() * sizeof(SkinRec), files)
                                     || !writeBin(dir, "poses.bin", format_version, KIND_POSES, d.pose_samples,
                                                  d.poses.data(), d.poses.size(), files)))
        || (!d.particles.empty() && !writeBin(dir, "particles.bin", format_version, KIND_PARTICLES, d.particles.size(),
                                              d.particles.data(), d.particles.size() * sizeof(ParticleEmitterRec), files)))
    {
        fail("cannot write the capture files in " + dir + " (disk full?)");
        return;
    }
    const std::pair<const char*, const std::string*> texts[] = { { "camera.json", &d.camera_json },
                                                                 { "sky.xml", &d.sky_xml },
                                                                 { "water.xml", &d.water_xml } };
    for (const auto& text : texts)
    {
        if (text.second->empty()) continue;
        if (!writeText(dir + "/" + text.first, *text.second))
        {
            fail(std::string("cannot write ") + text.first);
            return;
        }
        boost::json::object fo;
        fo["bytes"] = text.second->size();
        fo["xxh64"] = fileDigest(dir + "/" + text.first);
        files[text.first] = std::move(fo);
    }

    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(dir) / "textures", ec);
    struct TexWriteOut
    {
        bool ok = false;
        std::string rel;
        U64 bytes = 0;
        std::string xxh64;
    };
    const size_t ntex = d.textures.size();
    std::vector<TexWriteOut> tex_out(ntex);
    std::atomic<size_t> next_idx{ 0 };
    std::atomic<U32> done_cnt{ 0 };
    const unsigned hw = std::thread::hardware_concurrency();
    const size_t nworkers = ntex == 0 ? 0 : std::min<size_t>(ntex, std::clamp<size_t>(hw ? hw : 4u, 1u, 12u));
    auto texWorker = [&]()
    {
        std::vector<U8> buf;
        while (true)
        {
            if (write_cancel && write_cancel->load(std::memory_order_relaxed)) return;
            const size_t i = next_idx.fetch_add(1, std::memory_order_relaxed);
            if (i >= ntex) return;
            const Texture& t = d.textures[i];
            const LLImageRaw* raw = t.raw.get();
            if (raw && raw->getData() && raw->getWidth() > 0 && raw->getHeight() > 0)
            {
                const size_t raw_bytes = (size_t)raw->getWidth() * (size_t)raw->getHeight() * (size_t)raw->getComponents();
                const size_t cap = std::min<size_t>(raw_bytes + raw_bytes / 8u + (size_t)raw->getHeight() + 65536u,
                                                    (size_t)std::numeric_limits<S32>::max());
                if (buf.size() < cap) buf.resize(cap);
                LLPngWrapper png;
                if (png.writePng(raw, buf.data(), buf.size(), true))
                {
                    const U32 enc_size = png.getFinalSize();
                    const std::string rel = "textures/" + t.id.asString() + ".png";
                    const std::string path = dir + "/" + rel;
                    FILE* f = std::fopen(path.c_str(), "wb");
                    if (f)
                    {
                        bool ok = (enc_size == 0u || std::fwrite(buf.data(), 1, enc_size, f) == enc_size);
                        ok = (std::fclose(f) == 0) && ok;
                        if (ok)
                        {
                            HBXXH64 h;
                            h.update(buf.data(), enc_size);
                            tex_out[i].ok = true;
                            tex_out[i].rel = rel;
                            tex_out[i].bytes = enc_size;
                            tex_out[i].xxh64 = hex64(h.digest());
                        }
                    }
                }
            }
            const U32 dnow = done_cnt.fetch_add(1, std::memory_order_relaxed) + 1u;
            if (write_done) write_done->store(dnow, std::memory_order_relaxed);
        }
    };
    if (nworkers <= 1)
    {
        if (nworkers == 1) texWorker();
    }
    else
    {
        std::vector<std::thread> pool;
        pool.reserve(nworkers);
        for (size_t w = 0; w < nworkers; ++w) pool.emplace_back(texWorker);
        for (auto& th : pool) th.join();
    }
    if (write_cancel && write_cancel->load())
    {
        fail("aborted");
        return;
    }
    U32 tex_written = 0;
    for (size_t i = 0; i < ntex; ++i)
    {
        if (!tex_out[i].ok) continue;
        boost::json::object fo;
        fo["bytes"] = tex_out[i].bytes;
        fo["xxh64"] = tex_out[i].xxh64;
        files[tex_out[i].rel] = std::move(fo);
        ++tex_written;
    }

    boost::system::error_code jec;
    boost::json::value head = boost::json::parse(manifest_head, jec);
    if (jec || !head.is_object())
    {
        fail("internal: bad manifest head");
        return;
    }
    for (const auto& kv : files)
        if (kv.value().is_object()) total += kv.value().as_object().at("bytes").to_number<U64>();
    head.as_object()["files"] = std::move(files);
    head.as_object()["bytes"] = total;
    // The manifest goes last: a directory without one is an incomplete capture.
    if (!writeText(dir + "/manifest.json", boost::json::serialize(head)))
    {
        fail("cannot write manifest.json");
        return;
    }
    *message = llformat("%.1f MB, %u textures", (double)total / (1024.0 * 1024.0), tex_written);
    result->store(1);
}

LLSD SLBenchCapture::status() const
{
    LLSD r;
    r["phase"] = phaseName(mPhase);
    r["dir"] = mDir;
    if (!mError.empty()) r["error"] = mError;
    if (!mMessage.empty()) r["result"] = mMessage;
    if (mPhase == TEXTURES)
    {
        S32 pending = 0;
        for (const auto& w : mTexWaits) pending += w->done ? 0 : 1;
        r["textures_pending"] = pending;
    }
    if (mPhase == WRITING)
    {
        r["textures_written"] = (S32)mWriteDone.load();
        r["textures_total"] = (S32)mWriteTotal.load();
    }
    if (mData) r["held_mb"] = (S32)(heldBytes() >> 20);
    return r;
}

SLBenchCapture::Progress SLBenchCapture::progress() const
{
    Progress p;
    switch (mPhase)
    {
        case SNAPSHOT:
            p.active = true;
            p.fraction = 0.02f;
            p.label = "Capturing scene snapshot...";
            break;
        case RECORD:
        {
            p.active = true;
            const F32 elapsed = mLastSample >= 0 ? (F32)(mLastSample + 1) / kTrackHz : 0.f;
            const F32 ratio = mSeconds > 0.f ? llclamp(elapsed / mSeconds, 0.f, 1.f) : 1.f;
            p.fraction = 0.05f + 0.35f * ratio;
            p.label = llformat("Recording scene (%.1f / %.1f s)", elapsed, mSeconds);
            break;
        }
        case TEXTURES:
        {
            p.active = true;
            const U32 total = (U32)mTexWaits.size();
            U32 done = 0;
            for (const auto& w : mTexWaits) if (w->done) ++done;
            const F32 ratio = total > 0 ? (F32)done / (F32)total : 1.f;
            p.fraction = 0.40f + 0.20f * ratio;
            p.label = llformat("Gathering textures (%u / %u)", done, total);
            break;
        }
        case WRITING:
        {
            p.active = true;
            const U32 done = mWriteDone.load();
            const U32 total = mWriteTotal.load();
            const F32 ratio = total > 0 ? llclamp((F32)done / (F32)total, 0.f, 1.f) : 0.f;
            p.fraction = 0.60f + 0.40f * ratio;
            p.label = total > 0 ? llformat("Saving capture (%u / %u textures)", done, total)
                                : "Saving capture files...";
            break;
        }
        case DONE:
            p.done = true;
            p.fraction = 1.f;
            p.label = mMessage.empty() ? "Capture saved" : ("Capture saved: " + mMessage);
            break;
        case FAILED:
            p.failed = true;
            p.fraction = 0.f;
            p.label = mError.empty() ? "Capture stopped" : ("Capture stopped: " + mError);
            break;
        default:
            break;
    }
    return p;
}
