/**
 * @file lluploadqueue.cpp
 * @brief Background uploads (#1443): batches, toasts and the bounded worker pipeline.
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

#include "lluploadqueue.h"

#include "llapp.h"
#include "llframetimer.h"
#include "llinventorypanel.h"
#include "llnotificationsutil.h"
#include "lltimer.h"
#include "lltrans.h"
#include "llviewerassetupload.h"
#include "llcallbacklist.h"
#include "lladmissionutil.h"
#include <new>
#include "threadpool.h"
#include "workqueue.h"

#include <algorithm>

namespace
{
    constexpr F64 SHOW_FINISHED_SECONDS = 6.0;   // a finished bar stays this long
    constexpr F64 CANCEL_ARM_SECONDS = 5.0;      // the second x press must follow within this
    constexpr size_t MAX_BATCHES = 256;          // finished ones go first when it is reached
    constexpr size_t MAX_LISTED_FAILURES = 5;    // in the batch's toast
    const char* const POOL_NAME = "UploadPrep";

    std::string tr(const std::string& key, const LLStringUtil::format_map_t& args = LLStringUtil::format_map_t())
    {
        return LLTrans::getString(key, args);
    }

    void show_in_inventory(const LLUUID& item_id)
    {
        if (item_id.notNull())
        {
            // The user pressed the toast's button: open inventory there, but leave keyboard focus.
            LLInventoryPanel::openInventoryPanelAndSetSelection(true, item_id, false, false, true);
        }
    }
}

//=============================================================================
// LLUploadTracker

LLUploadTracker::batch_t LLUploadTracker::begin(const std::string& name, S32 total, S32 quoted_cost, bool single, bool quiet)
{
    if (mBatches.size() >= MAX_BATCHES)
    {
        for (auto it = mBatches.begin(); it != mBatches.end(); ++it)
        {
            if (it->mFinishedAt > 0.0)
            {
                mBatches.erase(it);
                break;
            }
        }
    }

    if (mBatches.size() >= MAX_BATCHES) return 0; // never grow past the active metadata cap
    Batch b;
    b.mId = mNextId++;
    if (mNextId == 0)
    {
        mNextId = 1;
    }
    b.mName.assign(name, 0, 4096);
    b.mSingle = single;
    b.mTotal = llmax(total, 1);
    b.mQuoted = llmax(quoted_cost, 0);
    b.mQuiet = quiet;
    mBatches.push_back(b);
    return b.mId;
}

void LLUploadTracker::addItems(batch_t id, S32 count, S32 quoted_cost)
{
    if (Batch* b = find(id))
    {
        b->mTotal += llmax(count, 0);
        b->mFinishedAt = 0; // new admitted suffix reactivates an earlier completed prefix
        b->mQuoted += llmax(quoted_cost, 0);
    }
}

void LLUploadTracker::setPhase(batch_t id, const std::string& item, EPhase phase)
{
    if (Batch* b = find(id))
    {
        if (!item.empty())
        {
            b->mCurrent.assign(item, 0, 4096);
        }
        if (b->mInFlight == 0 || phase == PHASE_UPLOADING)
        {
            b->mPhase = phase;
        }
    }
}

void LLUploadTracker::sent(batch_t id, const std::string& item)
{
    if (Batch* b = find(id))
    {
        ++b->mInFlight;
        if (!item.empty())
        {
            b->mCurrent.assign(item, 0, 4096);
        }
        b->mPhase = PHASE_UPLOADING;
    }
}

void LLUploadTracker::answered(batch_t id)
{
    if (Batch* b = find(id))
    {
        b->mInFlight = llmax(b->mInFlight - 1, 0);
    }
}

void LLUploadTracker::succeeded(batch_t id, const LLUUID& item_id)
{
    if (Batch* b = find(id))
    {
        ++b->mDone;
        if (item_id.notNull())
        {
            b->mLastItem = item_id;
        }
        checkFinished(*b);
    }
}

void LLUploadTracker::charged(batch_t id, S32 amount)
{
    if (Batch* b = find(id))
    {
        b->mCharged += llmax(amount, 0);
    }
}

void LLUploadTracker::failed(batch_t id, const Failure& failure)
{
    if (Batch* b = find(id))
    {
        ++b->mFailed;
        try
        {
            if (b->mFailures.size() < MAX_FAILURES)
            {
                // Bound display metadata independently of opaque retry graphs.
                // Measure BEFORE copying the owning callback into the tracker.
                constexpr size_t RETRY_BYTES = 32 * 1024 * 1024;
                size_t used = 0;
                for (const auto& batch : mBatches)
                    for (const auto& f : batch.mFailures) used += f.mRetryBytes;
                Failure f;
                f.mName.assign(failure.mName, 0, 4096);
                f.mReason.assign(failure.mReason, 0, 4096);
                f.mChargeUnknown = failure.mChargeUnknown;
                LLStringUtil::replaceChar(f.mReason, '\n', ' ');
                LLStringUtil::trim(f.mReason);
                if (failure.mRetry && !failure.mChargeUnknown)
                {
                    if (failure.mRetryBytes && used <= RETRY_BYTES && failure.mRetryBytes <= RETRY_BYTES - used)
                    {
                        f.mRetry = failure.mRetry;
                        f.mRetryBytes = failure.mRetryBytes;
                    }
                    else
                    {
                        // Terminal failures have no accepted write left here;
                        // retry UI is rederivable from the user's original source.
                        LL_WARNS("UploadQueue") << "Optional upload retry exceeds retained source capacity" << LL_ENDL;
                    }
                }
                b->mFailures.push_back(std::move(f));
            }
            LL_WARNS("UploadQueue") << "Upload failed; charge_unknown=" << failure.mChargeUnknown << LL_ENDL;
            checkFinished(*b);
        }
        catch (const std::bad_alloc&)
        {
            // Optional progress metadata must not prevent the upload owner's
            // actual terminal callback from receiving its result.
            try { LL_WARNS("UploadQueue") << "Upload failure display allocation deferred" << LL_ENDL; }
            catch (const std::bad_alloc&) {}
        }
    }
}

void LLUploadTracker::cancelled(batch_t id, S32 count)
{
    if (Batch* b = find(id))
    {
        b->mCancelled += llmax(count, 0);
        checkFinished(*b);
    }
}

bool LLUploadTracker::isCancelled(batch_t id) const
{
    const Batch* b = find(id);
    return b && b->mCancelRequested;
}

bool LLUploadTracker::cancelArmed(const Batch& b) const
{
    return b.mCancelArmedAt > 0.0 && LLFrameTimer::getTotalSeconds() - b.mCancelArmedAt < CANCEL_ARM_SECONDS;
}

void LLUploadTracker::onCancelClicked(batch_t id)
{
    Batch* b = find(id);
    if (!b || b->mFinishedAt > 0.0 || b->mCancelRequested)
    {
        return;
    }
    if (b->mInFlight > 0 && !cancelArmed(*b))
    {
        // Say first that the upload already sent finishes (and is charged).
        b->mCancelArmedAt = LLFrameTimer::getTotalSeconds();
        return;
    }
    b->mCancelRequested = true;
    b->mCancelArmedAt = 0.0;
    LL_INFOS("UploadQueue") << "Upload batch cancelled by the user: "
                            << (b->mTotal - b->finished()) << " not finished, " << b->mInFlight << " in flight" << LL_ENDL;
    // What is still waiting goes now; prepared ones stop before they are sent.
    LLUploadQueue::instance().purgeCancelled();
}

S32 LLUploadTracker::pendingCount() const
{
    S32 count = 0;
    for (const Batch& b : mBatches)
    {
        if (b.mFinishedAt <= 0.0)
        {
            count += llmax(b.mTotal - b.finished(), 0);
        }
    }
    return count;
}

void LLUploadTracker::expire()
{
    const F64 now = LLFrameTimer::getTotalSeconds();
    while (!mBatches.empty())
    {
        auto it = std::find_if(mBatches.begin(), mBatches.end(), [now](const Batch& b)
            {
                // Keep the normal retry button useful after the bar fades.
                // This remains under MAX_BATCHES and the global retry-byte cap;
                // begin() may evict a finished record when capacity is needed.
                const bool retry = std::any_of(b.mFailures.begin(), b.mFailures.end(),
                    [](const Failure& f) { return bool(f.mRetry); });
                return !retry && b.mFinishedAt > 0.0 && now - b.mFinishedAt > SHOW_FINISHED_SECONDS;
            });
        if (it == mBatches.end())
        {
            break;
        }
        mBatches.erase(it);
    }
}

LLUploadTracker::Batch* LLUploadTracker::find(batch_t id)
{
    if (!id)
    {
        return nullptr;
    }
    for (Batch& b : mBatches)
    {
        if (b.mId == id)
        {
            return &b;
        }
    }
    return nullptr;
}

const LLUploadTracker::Batch* LLUploadTracker::find(batch_t id) const
{
    return const_cast<LLUploadTracker*>(this)->find(id);
}

void LLUploadTracker::checkFinished(Batch& b)
{
    if (b.mFinishedAt > 0.0 || !b.complete())
    {
        return;
    }
    b.mFinishedAt = LLFrameTimer::getTotalSeconds();
    b.mInFlight = 0;
    LL_INFOS("UploadQueue") << "Upload batch finished: " << b.mDone << " done, " << b.mFailed
                            << " failed, " << b.mCancelled << " cancelled of " << b.mTotal << "; L$" << b.mCharged
                            << " charged (L$" << b.mQuoted << " quoted)" << LL_ENDL;
    report(b);
}

void LLUploadTracker::report(const Batch& b)
{
    // A non-modal toast: what was made (with a link to it), what failed and why.
    if (b.mQuiet || (!b.mDone && !b.mFailed))
    {
        return; // its owner reports it, or all were cancelled (the bar said so)
    }

    std::string message;
    LLStringUtil::format_map_t args;
    args["[NAME]"] = b.mName;
    if (b.mSingle)
    {
        if (b.mDone)
        {
            message = tr("UploadToastDone", args);
        }
        else if (!b.mFailures.empty())
        {
            args["[REASON]"] = b.mFailures[0].mReason;
            message = tr("UploadToastFailed", args);
        }
    }
    else
    {
        args["[DONE]"] = llformat("%d", b.mDone);
        args["[TOTAL]"] = llformat("%d", b.mTotal);
        message = tr("UploadToastBatch", args);
        for (size_t i = 0; i < b.mFailures.size() && i < MAX_LISTED_FAILURES; ++i)
        {
            LLStringUtil::format_map_t fargs;
            fargs["[NAME]"] = b.mFailures[i].mName;
            fargs["[REASON]"] = b.mFailures[i].mReason;
            message += "\n" + tr("UploadToastFailedLine", fargs);
        }
        if (b.mFailed > (S32)MAX_LISTED_FAILURES)
        {
            LLStringUtil::format_map_t fargs;
            fargs["[COUNT]"] = llformat("%d", b.mFailed - (S32)MAX_LISTED_FAILURES);
            message += "\n" + tr("UploadToastMoreFailed", fargs);
        }
        if (b.mCancelled)
        {
            LLStringUtil::format_map_t fargs;
            fargs["[COUNT]"] = llformat("%d", b.mCancelled);
            message += "\n" + tr("UploadToastCancelled", fargs);
        }
    }
    if (b.mCharged > 0)
    {
        LLStringUtil::format_map_t cargs;
        cargs["[AMOUNT]"] = llformat("%d", b.mCharged);
        message += "\n" + tr("UploadToastCharged", cargs);
    }

    bool charge_unknown = false;
    bool can_retry = false;
    for (const Failure& f : b.mFailures)
    {
        charge_unknown |= f.mChargeUnknown;
        if (f.mRetry && !f.mChargeUnknown)
        {
            can_retry = true;
        }
    }
    if (charge_unknown)
    {
        message += "\n" + tr("UploadToastChargeUnknown");
    }

    LLSD subs;
    subs["MESSAGE"] = message;
    const LLUUID item = b.mLastItem;
    const bool can_show = item.notNull();
    const batch_t id = b.mId;
    const char* name = can_show ? (can_retry ? "SLUploadDoneRetry" : "SLUploadDone")
                                : (can_retry ? "SLUploadResultRetry" : "SLUploadResult");
    LLNotificationsUtil::add(name, subs, LLSD(),
        [item, id, can_show](const LLSD& notification, const LLSD& response)
        {
            const S32 option = LLNotificationsUtil::getSelectedOption(notification, response);
            const S32 retry_option = can_show ? 1 : 0;
            if (can_show && option == 0)
            {
                show_in_inventory(item);
            }
            else if (option == retry_option && LLUploadTracker::instanceExists())
            {
                // A toast owns IDs only, never an extra payload graph outside
                // the tracker's byte/count budget.
                LLUploadTracker::instance().retryFailed(id);
            }
        });
}

void LLUploadTracker::retryFailed(batch_t id)
{
    if (!find(id))
    {
        (void)LLViewerAssetUpload::CheckAdmission(LLAdmission::refused(LLAdmission::Code::Unavailable));
        return; // expired/evicted optional retry; original source is untouched
    }
    for (size_t index = 0; index < MAX_FAILURES; ++index)
    {
        // Reacquire after each callback: explicit retries can create/evict
        // batches or even close the singleton. No borrowed iterator survives.
        if (!instanceExists() || &instance() != this) return;
        Batch* b = find(id);
        if (!b || index >= b->mFailures.size()) return;
        std::function<void()> retry;
        retry.swap(b->mFailures[index].mRetry);
        b->mFailures[index].mRetryBytes = 0;
        if (retry) retry();
    }
}

//=============================================================================
// LLUploadQueue

struct LLUploadQueue::Pending
{
    enum class Phase { Waiting, Preparing, Prepared, Submitted, Done } phase = Phase::Waiting;
    Job job;
    size_t charge = 0, index = 0;
    bool nested = false, slot = false, beforeDone = false, entered = false, paused = false;
    bool workerAllocation = false, workerFailed = false, uncertain = false;
    unsigned failures = 0;
    F64 retryAt = 0;
    std::function<void()> release;
};
struct LLUploadQueue::State
{
    // Reserve count AND bytes for nested child progress. Parent source jobs
    // cannot consume every credit and then wait for one of their own children.
    static constexpr size_t MAX_JOBS = 64, PARENT_JOBS = 56;
    static constexpr size_t PARENT_BYTES = 32 * 1024 * 1024, TOTAL_BYTES = 64 * 1024 * 1024;
    std::array<std::shared_ptr<Pending>, MAX_JOBS> jobs{};
    size_t count = 0, parentCount = 0, bytes = 0, parentBytes = 0;
    S32 preparing = 0, inPipeline = 0;
    bool pumping = false, dispatching = false, closed = false;
};

std::shared_ptr<LLUploadQueue::State>& LLUploadQueue::retainedState()
{
    // One fixed bounded source table, retained through singleton shutdown.
    // Never run destructor-active accepted callbacks merely because the queue
    // closes. The OS reclaims this bounded holding table at process exit.
    static auto* holder = new std::shared_ptr<State>();
    return *holder;
}

LLUploadQueue::LLUploadQueue()
{
    auto& holder = retainedState();
    if (!holder) holder = std::make_shared<State>();
    mState = holder;
    mState->closed = false;
}

LLUploadQueue::~LLUploadQueue()
{
    if (mIdleRegistered) gIdleCallbacks.deleteFunction(&LLUploadQueue::idle, this);
    mState->closed = true;
    if (mPool) { mPool->close(); mPool.reset(); }
    // Accepted waiting/prepared/unknown operations remain in the same table;
    // no success/failure callback or source-file deletion from destruction.
}

void LLUploadQueue::idle(void* userdata)
{
    auto* self = static_cast<LLUploadQueue*>(userdata);
    if (LLUploadQueue::instanceExists() && &LLUploadQueue::instance() == self) self->pump();
}

S32 LLUploadQueue::waitingCount() const { return static_cast<S32>(mState->count); }

LLAdmission LLUploadQueue::submit(const Job& job) try
{
    auto state = mState;
    if (state->closed || LLApp::isExiting()) return LLAdmission::refused(LLAdmission::Code::Closed);
    if (job.mInfo && job.mInfo->mSourceQueued) return LLAdmission::refused(LLAdmission::Code::Busy);
    if (!job.mRetainedBytes) return LLAdmission::refused(LLAdmission::Code::TooLarge);
    constexpr size_t OVERHEAD = sizeof(Pending) + 16384;
    if (job.mRetainedBytes > State::PARENT_BYTES - OVERHEAD ||
        job.mName.capacity() > State::PARENT_BYTES - OVERHEAD - job.mRetainedBytes)
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    const size_t charge = job.mRetainedBytes + job.mName.capacity() + OVERHEAD;
    const bool nested = state->dispatching;
    if (state->count == State::MAX_JOBS || charge > State::TOTAL_BYTES - state->bytes ||
        (!nested && (state->parentCount == State::PARENT_JOBS || charge > State::PARENT_BYTES - state->parentBytes)))
        return LLAdmission::refused(LLAdmission::Code::Busy);
    // Register the bounded service point before committing ownership. Refusal
    // never consumes a Job/callback, even when caller passes std::move(job).
    if (!mIdleRegistered)
    {
        gIdleCallbacks.addFunction(&LLUploadQueue::idle, this);
        mIdleRegistered = true;
    }
    auto record = std::make_shared<Pending>();
    record->job = job;
    record->charge = charge;
    record->nested = nested;
    const auto id = LLUUID::generateNewID();
    for (size_t index = 0; index < state->jobs.size(); ++index)
    {
        if (!state->jobs[index])
        {
            record->index = index;
            state->jobs[index] = record;
            ++state->count; state->bytes += charge;
            if (!nested) { ++state->parentCount; state->parentBytes += charge; }
            if (job.mInfo) job.mInfo->mSourceQueued = true;
            return LLAdmission::admitted(id);
        }
    }
    return LLAdmission::refused(LLAdmission::Code::Busy);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

LLAdmission LLUploadQueue::submit(const std::string& url, const std::shared_ptr<LLResourceUploadInfo>& info) try
{
    if (!info || url.empty()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (info->mSourceQueued) return LLAdmission::refused(LLAdmission::Code::Busy);
    Job job;
    size_t charge = 0;
    if (!info->retainedBytes(LL_ADMISSION_BYTE_LIMIT, charge) ||
        url.capacity() > LL_ADMISSION_BYTE_LIMIT - charge)
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    job.mRetainedBytes = charge + url.capacity();
    if (info->needsWorkerPrepare())
    {
        // Current prepare producers retain only bounded metadata after encode;
        // source media/payload is charged separately by retainedBytes().
        if (job.mRetainedBytes > LL_ADMISSION_BYTE_LIMIT - 65536) return LLAdmission::refused(LLAdmission::Code::TooLarge);
        job.mRetainedBytes += 65536;
        job.mBefore = [info] { info->beginWorkerPrepare(); };
        job.mWork = [info] { info->prepareOnWorker(); };
    }
    job.mName = "Asset upload"; // no source filename/PII in queue diagnostics
    job.mInfo = info;
    job.mAfter = [url, info](std::function<void()> release)
    {
        info->setPipelineRelease(std::move(release));
        return LLViewerAssetUpload::EnqueueUploadCoproc(url, info);
    };
    job.mCancel = [info](bool prepared)
    {
        if (prepared) info->discardPrepared();
        if (info->countsAsBatchItem()) LLUploadTracker::instance().cancelled(info->getBatchId());
        info->onCancelled(); // explicit user cancellation only, never refusal
    };
    const auto result = submit(job);
    if (result.accepted()) info->mSourceQueued = true;
    return result;
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

LL::ThreadPool* LLUploadQueue::pool()
{
    if (!mPool && !LLApp::isExiting())
    {
        // Created on the first upload; two threads, so a bulk upload never takes every core.
        auto candidate = std::make_unique<LL::ThreadPool>(POOL_NAME, WORKER_THREADS, 4096);
        candidate->start();
        mPool = std::move(candidate);
    }
    return mPool.get();
}

bool LLUploadQueue::runOnWorker(std::function<void()> work, std::function<void()> done)
{
    LL::ThreadPool* p = nullptr;
    LL::WorkQueue::ptr_t main_queue, worker;
    try
    {
        p = pool();
        main_queue = LL::WorkQueue::getInstance("mainloop");
        worker = LL::WorkQueue::getInstance(POOL_NAME);
    }
    catch (const std::bad_alloc&) { return false; } // no work has entered postTo
    if (!p || !main_queue || !worker)
    {
        return false;
    }
    return main_queue->postTo(worker,
        [work]()
        {
            try
            {
                work();
            }
            catch (const std::bad_alloc&)
            {
                LL_WARNS("UploadQueue") << "Out of memory in an upload worker task" << LL_ENDL;
            }
            catch (...)
            {
                LOG_UNHANDLED_EXCEPTION("upload worker task");
            }
        },
        [done]()
        {
            if (!LLApp::isExiting())
            {
                done();
            }
        });
}

void LLUploadQueue::purgeCancelled()
{
    // The regular bounded tick handles explicit cancellation before mAfter
    // entry. Partially submitted jobs retain their own phase/cursor semantics.
    pump();
}

void LLUploadQueue::resume()
{
    for (const auto& pending : mState->jobs)
        if (pending && !pending->uncertain && pending->phase != Pending::Phase::Submitted)
        { pending->paused = false; pending->failures = 0; pending->retryAt = 0; }
}

void LLUploadQueue::pump()
{
    auto state = mState;
    if (state->closed || state->pumping || LLApp::isExiting()) return;
    state->pumping = true;
    struct Reset { std::shared_ptr<State> state; ~Reset() { state->pumping = false; state->dispatching = false; } } reset{state};
    for (auto pending : state->jobs)
    {
        if (!pending || pending->phase == Pending::Phase::Done || pending->phase == Pending::Phase::Submitted ||
            pending->phase == Pending::Phase::Preparing || pending->paused ||
            LLFrameTimer::getTotalSeconds() < pending->retryAt) continue;
        if (state->closed || LLApp::isExiting()) return;
        bool postingEntered = false, afterEntered = false;
        const auto defer = [&](LLAdmission::Code code)
        {
            pending->retryAt = LLFrameTimer::getTotalSeconds() + .25;
            if ((code != LLAdmission::Code::Busy && code != LLAdmission::Code::AllocationDeferred) ||
                (code == LLAdmission::Code::AllocationDeferred && ++pending->failures >= 3))
            {
                pending->paused = true;
                try { LL_WARNS("UploadQueue") << "Accepted upload source paused; local admission code=" << static_cast<int>(code) << LL_ENDL; }
                catch (const std::bad_alloc&) {}
            }
        };
        try
        {
            if (!pending->release)
            {
                const std::weak_ptr<State> weakState(state);
                const std::weak_ptr<Pending> weakPending(pending);
                if (pending->job.mInfo)
                    pending->job.mInfo->setAdmissionWake([weakState, weakPending]
                    {
                        auto state = weakState.lock(); auto current = weakPending.lock();
                        if (state && current && state->jobs[current->index] == current)
                        {
                            current->uncertain = false; // positive not_submitted evidence
                            current->phase = Pending::Phase::Prepared;
                            current->retryAt = LLFrameTimer::getTotalSeconds() + .25;
                            const auto code = current->job.mInfo->deferredCode();
                            if ((code != LLAdmission::Code::Busy && code != LLAdmission::Code::AllocationDeferred) ||
                                (code == LLAdmission::Code::AllocationDeferred && ++current->failures >= 3)) current->paused = true;
                        }
                    });
                pending->release = [weakState, weakPending]
                {
                    auto state = weakState.lock(); auto current = weakPending.lock();
                    if (!state || !current || state->jobs[current->index] != current) return;
                    if (current->slot) --state->inPipeline;
                    --state->count; state->bytes -= current->charge;
                    if (!current->nested) { --state->parentCount; state->parentBytes -= current->charge; }
                    if (current->job.mInfo) current->job.mInfo->mSourceQueued = false;
                    current->phase = Pending::Phase::Done;
                    state->jobs[current->index].reset();
                };
            }
            if (!pending->entered && LLUploadTracker::instance().isCancelled(
                    pending->job.mInfo ? pending->job.mInfo->getBatchId() : pending->job.mBatch))
            {
                if (pending->job.mCancel) pending->job.mCancel(pending->phase == Pending::Phase::Prepared);
                pending->release();
                continue;
            }
            if (pending->phase == Pending::Phase::Waiting)
            {
                if (pending->job.mWork)
                {
                    if (state->preparing >= WORKER_THREADS || state->inPipeline >= PIPELINE_SLOTS) continue;
                    if (!pending->beforeDone)
                    {
                        if (pending->job.mBefore) pending->job.mBefore();
                        pending->beforeDone = true;
                    }
                    pending->workerAllocation = pending->workerFailed = false;
                    std::function<void()> work = [pending]
                    {
                        try { pending->job.mWork(); }
                        catch (const std::bad_alloc&) { pending->workerAllocation = true; }
                        catch (...) { pending->workerFailed = true; }
                    };
                    std::function<void()> done = [state, pending]
                    {
                        --state->preparing;
                        pending->paused = false;
                        if (pending->workerAllocation || pending->workerFailed)
                        {
                            --state->inPipeline; pending->slot = false;
                            pending->phase = Pending::Phase::Waiting;
                            pending->retryAt = LLFrameTimer::getTotalSeconds() + .25;
                            if (pending->workerFailed || ++pending->failures >= 3) pending->paused = true;
                        }
                        else pending->phase = Pending::Phase::Prepared;
                    };
                    ++state->preparing; ++state->inPipeline; pending->slot = true;
                    pending->phase = Pending::Phase::Preparing;
                    postingEntered = true;
                    const bool posted = runOnWorker(std::move(work), std::move(done));
                    if (!posted)
                    {
                        --state->preparing; --state->inPipeline; pending->slot = false;
                        pending->phase = Pending::Phase::Waiting;
                        defer(LLAdmission::Code::AllocationDeferred);
                    }
                    continue;
                }
                pending->phase = Pending::Phase::Prepared;
            }
            if (!pending->job.mAfter) { pending->release(); continue; }
            pending->entered = true;
            state->dispatching = true;
            afterEntered = true;
            const auto admission = pending->job.mAfter(pending->release);
            state->dispatching = false;
            if (pending->phase == Pending::Phase::Done) continue;
            if (admission.accepted())
            {
                if (pending->job.mInfo && pending->job.mInfo->admissionDeferred())
                    pending->retryAt = LLFrameTimer::getTotalSeconds() + .25;
                else pending->phase = Pending::Phase::Submitted;
            }
            else defer(admission.code());
        }
        catch (const std::bad_alloc&)
        {
            state->dispatching = false;
            // Retain the accepted source. Posting exceptions do not prove
            // whether work entered the worker queue.
            if (afterEntered || (pending->phase == Pending::Phase::Preparing && postingEntered))
            {
                // postTo may have published before throwing. Retain until its
                // reply proves completion; do not run a second worker on the same data.
                pending->paused = pending->uncertain = true;
                try { LL_WARNS("UploadQueue") << "Upload publication uncertain; accepted source retained" << LL_ENDL; }
                catch (const std::bad_alloc&) {}
            }
            else defer(LLAdmission::Code::AllocationDeferred);
        }
    }
}
