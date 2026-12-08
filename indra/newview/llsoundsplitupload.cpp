/**
 * @file llsoundsplitupload.cpp
 * @brief Upload a long sound as several consecutive clips (#807).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "llsoundsplitupload.h"

#include "llagent.h"
#include "llappviewer.h"
#include "llclipboard.h"
#include "lldbstrings.h"
#include "llnotificationsutil.h"
#include "lltrans.h"
#include "lluploadqueue.h"
#include "llviewerassetupload.h"
#include "llviewercontrol.h"
#include "llviewermenufile.h"
#include "slsounduuidlist.h"

#include <algorithm>
#include <cmath>

//-----------------------------------------------------------------------------
// One part's upload. Reports back to the batch when the upload finishes or fails.
//-----------------------------------------------------------------------------
namespace
{
class LLSoundPartUploadInfo : public LLNewFileResourceUploadInfo
{
public:
    LLSoundPartUploadInfo(std::shared_ptr<LLSoundSplitUpload> batch,
                          size_t index, size_t count,
                          const LLSoundSplitUpload::Params& p, const std::string& name,
                          bool show_inventory)
        : LLNewFileResourceUploadInfo(p.mSourceFile, name, p.mDescription, 0,
                                      LLFolderType::FT_NONE, LLInventoryType::IT_NONE,
                                      p.mNextOwnerPerms, p.mGroupPerms, p.mEveryonePerms,
                                      p.mCostPerClip, p.mDestFolder, show_inventory)
        , mBatch(batch)
        , mIndex(index)
        , mCount(count)
        , mPartName(name)
    {
    }

    // The admitted root creates the group's bar before the next queue tick.
    bool tracksProgress() const override { return false; }
    void onCancelled() override { report(false, LLUUID::null, std::string()); }

    // Shown on the run's progress bar: per-part progress.
    std::string getDisplayName() const override
    {
        LLStringUtil::format_map_t args;
        args["[INDEX]"] = llformat("%d", (S32)mIndex + 1);
        args["[COUNT]"] = llformat("%d", (S32)mCount);
        args["[NAME]"] = mPartName;
        return LLTrans::getString("SoundSplitProgress", args);
    }

    LLUUID finishUpload(LLSD& result) override
    {
        LLUUID item = LLNewFileResourceUploadInfo::finishUpload(result);
        const LLUUID asset = result["new_asset"].asUUID();
        report(asset.notNull(), asset, asset.notNull() ? std::string() : std::string("The server did not return a new asset."));
        return item;
    }

    bool failedUpload(LLSD&, std::string& reason) override
    {
        report(false, LLUUID::null, reason);
        return false;   // let the normal error handling (notification) run too
    }

private:
    void report(bool ok, const LLUUID& asset, const std::string& reason)
    {
        if (mReported) return;
        mReported = true;
        if (auto batch = mBatch.lock()) batch->onPartFinished(mIndex, ok, asset, reason);
    }

    std::weak_ptr<LLSoundSplitUpload> mBatch;
    size_t      mIndex;
    size_t      mCount;
    std::string mPartName;
    bool        mReported = false;
};

} // namespace

//-----------------------------------------------------------------------------

// static
double LLSoundSplitUpload::getSegmentSeconds()
{
    // Default 29.9 s leaves a safety margin below the 30 s limit so encoder padding cannot
    // push a part over it. Clamp whatever the setting says to stay usable.
    double secs = (double)gSavedSettings.getF32("SoundUploadSplitSeconds");
    if (!(secs >= 1.0)) secs = 1.0;
    const double max_secs = LLAUDIO_UPLOAD_LIMIT_SECONDS - 0.01;
    if (secs > max_secs) secs = max_secs;
    return secs;
}

// static
std::vector<LLAudioSplitPart> LLSoundSplitUpload::planFor(const LLAudioClip& clip)
{
    std::vector<LLAudioSplitPart> parts;
    if (clip.getDuration() <= LLAUDIO_UPLOAD_LIMIT_SECONDS)
    {
        LLAudioSplitPart whole;
        whole.mStart = 0;
        whole.mCount = clip.getFrames();
        parts.push_back(whole);
        return parts;
    }
    return llaudio_plan_split(clip.getFrames(), LLAUDIO_UPLOAD_SAMPLE_RATE, getSegmentSeconds());
}

// static
std::string LLSoundSplitUpload::formatPartSeconds(const LLAudioSplitPart& part)
{
    // Two decimals, with a trailing zero dropped: 1318590 frames -> "29.9", 544194 -> "12.34".
    std::string out = llformat("%.2f", (double)part.mCount / (double)LLAUDIO_UPLOAD_SAMPLE_RATE);
    if (out.size() > 3 && out.back() == '0' && out[out.size() - 3] == '.')
    {
        out.pop_back();
    }
    return out;
}

// static
std::shared_ptr<LLSoundSplitUpload> LLSoundSplitUpload::create(const Params& params, LLAdmission* failure) try
{
    const auto refuse = [&](LLAdmission::Code code)
    {
        if (failure) *failure = LLAdmission::refused(code);
        return std::shared_ptr<LLSoundSplitUpload>();
    };
    // Bound the source before copying or planning it. Child admission has a
    // separate reserved lane, while the root charges the complete PCM/model.
    constexpr size_t MAX_PCM_BYTES = 24 * 1024 * 1024;
    constexpr size_t MAX_TEXT_BYTES = 64 * 1024;
    if (!params.mClip) return refuse(LLAdmission::Code::Unavailable);
    if (params.mClip->mSamples.capacity() > MAX_PCM_BYTES / sizeof(int16_t)
        || params.mSourceFile.capacity() > MAX_TEXT_BYTES / 4
        || params.mBaseName.capacity() > MAX_TEXT_BYTES / 4
        || params.mDescription.capacity() > MAX_TEXT_BYTES / 4
        || params.mClip->mFormatName.capacity() > MAX_TEXT_BYTES / 4)
        return refuse(LLAdmission::Code::TooLarge);
    auto batch = std::shared_ptr<LLSoundSplitUpload>(new LLSoundSplitUpload(params));
    if (batch->mParts.empty() || batch->mParts.size() > 512) return refuse(LLAdmission::Code::TooLarge);
    return batch;
}
catch (const std::bad_alloc&)
{
    if (failure) *failure = LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    return {};
}

LLSoundSplitUpload::LLSoundSplitUpload(const Params& params)
    : mParams(params)
{
    const std::vector<LLAudioSplitPart> plan = planFor(*mParams.mClip);
    mParts.resize(plan.size());
    for (size_t i = 0; i < plan.size(); ++i)
    {
        mParts[i].mRange = plan[i];
        mParts[i].mName = llaudio_split_part_name(mParams.mBaseName, i + 1, plan.size(), DB_INV_ITEM_NAME_STR_LEN);
        mParts[i].mFailReason.reserve(1024); // Accepted terminal errors need no new storage.
    }

    // Optional short fade at each cut (off by default so plain cuts join seamlessly).
    if (gSavedSettings.getBOOL("SoundUploadSplitFade"))
    {
        const double ms = std::max(0.0, std::min(50.0, (double)gSavedSettings.getF32("SoundUploadSplitFadeMs")));
        mFadeFrames = (size_t)std::llround(ms * (double)LLAUDIO_UPLOAD_SAMPLE_RATE / 1000.0);
    }
}

bool LLSoundSplitUpload::retainedBytes(size_t limit, size_t& bytes) const noexcept
{
    size_t remaining = limit;
    const auto take = [&](size_t amount)
    { if (amount > remaining) return false; remaining -= amount; return true; };
    // Includes one not-yet-admitted child info, its source strings and root
    // callback/release metadata. No prepared audio is retained outside its job.
    if (!take(sizeof(*this) + 16384) || !mParams.mClip
        || mParams.mClip->mSamples.capacity() > remaining / sizeof(int16_t)
        || !take(mParams.mClip->mSamples.capacity() * sizeof(int16_t))
        || !take(mParams.mClip->mFormatName.capacity())
        || mParts.capacity() > remaining / sizeof(Part)
        || !take(mParts.capacity() * sizeof(Part))) return false;
    for (const auto* text : {&mParams.mSourceFile, &mParams.mBaseName, &mParams.mDescription})
        if (text->capacity() > remaining / 2 || !take(2 * text->capacity() + 2)) return false;
    for (const auto& part : mParts)
        if (!take(part.mName.capacity()) || !take(part.mFailReason.capacity()) || !take(2)) return false;
    bytes = limit - remaining;
    return true;
}

LLAdmission LLSoundSplitUpload::start() try
{
    if (mStarted) return LLAdmission::refused(LLAdmission::Code::Busy);
    size_t bytes = 0;
    if (mParts.empty() || !retainedBytes(32 * 1024 * 1024, bytes))
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    auto self = shared_from_this();
    LLUploadQueue::Job job;
    job.mName = mParams.mBaseName;
    job.mRetainedBytes = bytes;
    job.mAfter = [self](std::function<void()> release) { return self->pumpParts(release); };
    // Queue dispatch begins on a later idle tick; root refusal has no callback,
    // progress bar, cursor advance, or source mutation.
    const auto admission = LLUploadQueue::instance().submit(job);
    if (!admission.accepted()) return admission;
    mStarted = true;
    try
    {
        mBatch = LLUploadTracker::instance().begin(mParams.mBaseName, (S32)mParts.size(), getTotalCost(), false, true);
    }
    catch (const std::bad_alloc&) {} // Optional UI cannot revoke accepted ownership.
    return admission;
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

LLAdmission LLSoundSplitUpload::uploadPart(size_t index) try
{
    if (index >= mParts.size()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    Part& part = mParts[index];
    if (part.mState != State::Pending) return LLAdmission::refused(LLAdmission::Code::Busy);
    if (gDisconnected || gAgent.getRegionCapability("NewFileAgentInventory").empty())
        return LLAdmission::refused(LLAdmission::Code::Unavailable);
    const bool last = index + 1 == mParts.size();
    auto info = std::make_shared<LLSoundPartUploadInfo>(shared_from_this(), index, mParts.size(),
                                                        mParams, part.mName, last);
    const size_t fade = std::min(mFadeFrames, (size_t)(part.mRange.mCount / 2));
    info->setAudioClip(mParams.mClip, (size_t)part.mRange.mStart, (size_t)part.mRange.mCount,
                       index > 0 ? fade : 0, last ? 0 : fade);
    info->setBatchId(mBatch);
    LLResourceUploadInfo::ptr_t uploadInfo = info;
    const auto admission = upload_new_resource(uploadInfo);
    if (!admission.accepted()) return admission;
    // This capability path enqueues; it never invokes a part callback inline.
    part.mState = State::Uploading;
    part.mFailReason.clear();
    return admission;
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

LLAdmission LLSoundSplitUpload::pumpParts(const std::function<void()>& release)
{
    // job.mBatch was zero when submitted. Observe the admitted root's current
    // group here, and let every already admitted child reach its own terminal.
    const bool cancelled = LLUploadTracker::instance().isCancelled(mBatch);
    while (mNextPart < mParts.size() && mParts[mNextPart].mState == State::Done) ++mNextPart;
    if (mNextPart < mParts.size() && mParts[mNextPart].mState == State::Uploading)
        return LLAdmission::refused(LLAdmission::Code::Busy);
    if (cancelled)
    {
        LLUploadTracker::instance().cancelled(mBatch, (S32)(mParts.size() - mNextPart));
        release();
        return LLAdmission::admitted();
    }
    if (mNextPart == mParts.size() || mParts[mNextPart].mState == State::Failed)
    {
        try
        {
            if (mNextPart == mParts.size()) reportDone();
            else
            {
                LLUploadTracker::instance().cancelled(mBatch, (S32)(mParts.size() - mNextPart - 1));
                reportFailure(mNextPart);
            }
        }
        catch (const std::bad_alloc&) {} // A completed write is never replayed for a lost toast.
        release();
        return LLAdmission::admitted();
    }
    // Serial sound parts: at most one child admission per tick. The root stays
    // in the same bounded table until that child's terminal result is known.
    const auto admission = uploadPart(mNextPart);
    if (!admission.accepted() && !mBackpressureShown)
    {
        LLViewerAssetUpload::CheckAdmission(admission);
        mBackpressureShown = true;
    }
    if (admission.accepted()) mBackpressureShown = false;
    return admission.accepted() ? LLAdmission::refused(LLAdmission::Code::Busy) : admission;
}

void LLSoundSplitUpload::onPartFinished(size_t index, bool ok, const LLUUID& assetId, const std::string& reason)
{
    if (index >= mParts.size() || mParts[index].mState != State::Uploading) return;
    Part& part = mParts[index];
    part.mState = ok ? State::Done : State::Failed;
    part.mAssetId = assetId;
    // Capacity was reserved before root admission; no terminal callback OOM.
    part.mFailReason.assign(reason.data(), std::min(reason.size(), size_t(1024)));
    // The root's existing tick observes this state. No idle/main-queue retry
    // closure and no accepted part can be submitted again, even after failure.
}

void LLSoundSplitUpload::reportFailure(size_t)
{
    LLSD args;
    args["MESSAGE"] = "The sound upload stopped after a submitted part failed. Check inventory before starting another upload.";
    LLNotificationsUtil::add("GenericAlert", args);
}

std::vector<LLUUID> LLSoundSplitUpload::getAssetIds() const
{
    // In clip order; every part has its asset once reportDone() runs.
    std::vector<LLUUID> ids;
    ids.reserve(mParts.size());
    for (const Part& p : mParts)
    {
        ids.push_back(p.mAssetId);
    }
    return ids;
}

void LLSoundSplitUpload::reportDone()
{
    LLSD args;
    args["FILE"] = mParams.mBaseName;
    args["COUNT"] = llformat("%d", (S32)mParts.size());
    args["TOTAL"] = llformat("%d", getTotalCost());
    args["SECONDS"] = getClipSeconds();
    args["LAST_SECONDS"] = getLastClipSeconds();

    const auto ids = getAssetIds();
    const auto clipSeconds = getClipSeconds(), lastSeconds = getLastClipSeconds();
    LLNotificationsUtil::add("SoundSplitDone", args, LLSD(),
        [ids, clipSeconds, lastSeconds](const LLSD& notification, const LLSD& response)
        {
            // The UUIDs in clip order: one per line (the default button), or as an LSL list.
            std::string text;
            switch (LLNotificationsUtil::getSelectedOption(notification, response))
            {
                case 0:
                    text = SLSoundUUIDList::asLines(ids);
                    break;
                case 1:
                    text = SLSoundUUIDList::asLslList(ids, clipSeconds, lastSeconds);
                    break;
                default:    // Close
                    return;
            }
            const LLWString wtext = utf8str_to_wstring(text);
            LLClipboard::instance().copyToClipboard(wtext, 0, (S32)wtext.length());
        });
}
