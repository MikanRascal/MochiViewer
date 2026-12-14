/**
 * @file _httprequestqueue.cpp
 * @brief
 *
 * $LicenseInfo:firstyear=2012&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2012, Linden Research, Inc.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
 * $/LicenseInfo$
 */

#include "_httprequestqueue.h"

#include "_httpoperation.h"
#include "llnetworkmetrics.h"
#include "_mutex.h"
#include <algorithm>


using namespace LLCoreInt;

namespace LLCore
{
static_assert(HttpOperation::POLICY_CLASS_CAPACITY == LLNetworkMetrics::ClassLimit,
              "HTTP admission and numeric per-class metrics must agree");

HttpRequestQueue * HttpRequestQueue::sInstance(NULL);


HttpRequestQueue::HttpRequestQueue()
    : RefCounted(true),
      mQueueStopped(false)
{
    mQueue.reserve(HttpOperation::DATA_CAPACITY + HttpOperation::CONTROL_CAPACITY + HttpOperation::SHUTDOWN_CAPACITY);
}


HttpRequestQueue::~HttpRequestQueue()
{
    mQueue.clear();
}


void HttpRequestQueue::init()
{
    llassert_always(! sInstance);
    sInstance = new HttpRequestQueue();
}


void HttpRequestQueue::term()
{
    if (sInstance)
    {
        sInstance->release();
        sInstance = NULL;
    }
}


HttpStatus HttpRequestQueue::addOp(const HttpRequestQueue::opPtr_t &op)
{
    // Construct before the queue lock so every exit (including full/refusal)
    // signals only AFTER unlocking. No producer queue->gate lock edge.
    struct Notify { HttpRequestQueue* queue; ~Notify() { queue->wakeAll(); } } notify{this};
    {
        HttpScopedLock lock(mQueueMutex);

        if (mQueueStopped)
        {
            // Return op and error to caller
            return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SHUTTING_DOWN);
        }
        if (!op->reservePipelineSlot())
        {
            if (op->admissionLane() == HttpOperation::AdmissionLane::Data)
            {
                if (auto* metrics = LLNetworkMetrics::classMetrics(op->mReqPolicy))
                {
                    metrics->seen.store(1, LLNetworkMetrics::Relaxed);
                    metrics->admissionRefused.fetch_add(1, LLNetworkMetrics::Relaxed);
                }
            }
            return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
        }
        if (!op->reserveReplySlot())
        {
            op->releasePipelineSlot();
            return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
        }
        const auto payload = op->reservePayloadBytes();
        if (!payload)
        {
            op->releasePayloadBytes();
            op->releasePipelineSlot();
            return payload;
        }
        try
        {
            // Handle creation must precede acceptance: its map insertion may
            // allocate. Returning the handle after acceptance must not fail.
            op->getHandle();
            mQueue.push_back(op);
        }
        catch (const std::bad_alloc&)
        {
            op->releasePayloadBytes();
            op->releasePipelineSlot();
            return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
        }
    }
    return HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);
}


HttpRequestQueue::opPtr_t HttpRequestQueue::fetchOp(bool wait)
{
    HttpOperation::ptr_t result;

    {
        HttpScopedLock lock(mQueueMutex);

        while (mQueue.empty())
        {
            if (! wait || mQueueStopped)
                return HttpOperation::ptr_t();
            mQueueCV.wait(lock);
        }

        result = mQueue.front();
        mQueue.erase(mQueue.begin());
    }

    // Caller also acquires the reference count
    return result;
}


HttpRequestQueue::opPtr_t HttpRequestQueue::fetchControlOp(bool shutdownOnly)
{
    HttpScopedLock lock(mQueueMutex);
    auto found = std::find_if(mQueue.begin(), mQueue.end(), [](const opPtr_t& op)
        { return op->admissionLane() == HttpOperation::AdmissionLane::Shutdown; });
    if (found == mQueue.end() && !shutdownOnly)
        found = std::find_if(mQueue.begin(), mQueue.end(), [](const opPtr_t& op)
            { return op->admissionLane() == HttpOperation::AdmissionLane::Control; });
    if (found == mQueue.end()) return {};
    opPtr_t result = std::move(*found);
    mQueue.erase(found);
    return result;
}

HttpRequestQueue::opPtr_t HttpRequestQueue::removeOp(HttpHandle handle)
{
    HttpScopedLock lock(mQueueMutex);
    auto found = std::find_if(mQueue.begin(), mQueue.end(), [handle](const opPtr_t& op)
        { return op->getHandle() == handle; });
    if (found == mQueue.end()) return {};
    opPtr_t result = std::move(*found);
    mQueue.erase(found);
    return result;
}

void HttpRequestQueue::fetchAll(bool wait, OpContainer & ops)
{
    // Not valid putting something back on the queue...
    llassert_always(ops.empty());

    {
        HttpScopedLock lock(mQueueMutex);

        while (mQueue.empty())
        {
            if (! wait || mQueueStopped)
                return;
            mQueueCV.wait(lock);
        }

        // Keep the fixed ingress capacity reserved for emergency controls.
        // Allocate the destination before moving any accepted ownership.
        ops.reserve(mQueue.size());
        for (auto& op : mQueue) ops.push_back(std::move(op));
        mQueue.clear();
    }

    // Caller also acquires the reference counts on each op.
    return;
}


void HttpRequestQueue::waitForWork(unsigned milliseconds)
{
    HttpScopedLock lock(mQueueMutex);
    if (mQueue.empty() && !mQueueStopped)
        mQueueCV.timed_wait(lock, boost::posix_time::milliseconds(milliseconds));
}

void HttpRequestQueue::wakeAll()
{
    mWake.signal();
    mQueueCV.notify_all();
}


bool HttpRequestQueue::stopQueue()
{
    bool changed;
    {
        HttpScopedLock lock(mQueueMutex);
        changed = !mQueueStopped;
        mQueueStopped = true;
    }
    wakeAll();
    return changed;
}

bool HttpRequestQueue::stopped()
{
    HttpScopedLock lock(mQueueMutex);
    return mQueueStopped;
}

bool HttpRequestQueue::hasWork(bool data, bool control, bool shutdown)
{
    HttpScopedLock lock(mQueueMutex);
    for (const auto& op : mQueue)
    {
        const auto lane = op->admissionLane();
        if ((data && lane == HttpOperation::AdmissionLane::Data) ||
            (control && lane == HttpOperation::AdmissionLane::Control) ||
            (shutdown && lane == HttpOperation::AdmissionLane::Shutdown)) return true;
    }
    return false;
}


} // end namespace LLCore
