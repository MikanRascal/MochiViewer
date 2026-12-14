/**
 * @file _httpreadyqueue.h
 * @brief Internal declaration for the operation ready queue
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

#ifndef _LLCORE_HTTP_READY_QUEUE_H_
#define _LLCORE_HTTP_READY_QUEUE_H_


#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

#include "_httpoprequest.h"

namespace LLCore
{

/// Bounded, allocation-free admission after construction. Two FIFO levels share
/// one capacity. At most four critical starts bypass a waiting normal request.
/// Only the HttpService worker accesses this queue. Rejection leaves ownership
/// with the caller, which must send an explicit local completion.
class HttpReadyQueue
{
public:
    static constexpr std::size_t CAPACITY = 4096;
    static constexpr unsigned CRITICAL_BURST = 4;
    using value_type = HttpOpRequest::ptr_t;

    HttpReadyQueue() noexcept = default;
    HttpReadyQueue(const HttpReadyQueue&) = delete;
    HttpReadyQueue& operator=(const HttpReadyQueue&) = delete;

    bool empty() const { return size() == 0; }
    std::size_t size() const { return mCritical.mCount + mNormal.mCount; }

    bool push(const value_type& op) noexcept
    {
        if (size() == CAPACITY)
        {
            return false;
        }
        // Exact opt-in: an unknown enum value never becomes critical.
        Fifo& fifo = op->mReqPriority == HttpOptions::Priority::Critical ? mCritical : mNormal;
        fifo.mSlots[(fifo.mHead + fifo.mCount) % CAPACITY] = op;
        ++fifo.mCount;
        return true;
    }

    const value_type& top() const noexcept
    {
        const Fifo& fifo = criticalNext() ? mCritical : mNormal;
        return fifo.mSlots[fifo.mHead];
    }

    void pop() noexcept
    {
        const bool critical = criticalNext();
        Fifo& fifo = critical ? mCritical : mNormal;
        fifo.mSlots[fifo.mHead].reset();
        fifo.mHead = (fifo.mHead + 1) % CAPACITY;
        --fifo.mCount;
        mCriticalRun = critical ? (std::min)(mCriticalRun + 1, CRITICAL_BURST) : 0;
        if (empty())
        {
            mCriticalRun = 0;
        }
    }

    // Remove a handle without spending or resetting its survivors' priority
    // quota. Return the owner so cancellation is performed exactly once outside
    // queue mutation. Erasure keeps FIFO order even when a ring has wrapped.
    value_type remove(HttpHandle handle)
    {
        value_type op = removeFrom(mCritical, handle);
        if (!op)
        {
            op = removeFrom(mNormal, handle);
        }
        if (empty())
        {
            mCriticalRun = 0;
        }
        return op;
    }

private:
    struct Fifo
    {
        std::array<value_type, CAPACITY> mSlots{};
        std::size_t mHead = 0;
        std::size_t mCount = 0;
    };

    bool criticalNext() const noexcept
    {
        return mCritical.mCount && (!mNormal.mCount || mCriticalRun < CRITICAL_BURST);
    }

    static value_type removeFrom(Fifo& fifo, HttpHandle handle)
    {
        for (std::size_t i = 0; i < fifo.mCount; ++i)
        {
            const std::size_t slot = (fifo.mHead + i) % CAPACITY;
            if (fifo.mSlots[slot]->getHandle() != handle)
            {
                continue;
            }
            value_type op = std::move(fifo.mSlots[slot]);
            for (std::size_t j = i + 1; j < fifo.mCount; ++j)
            {
                fifo.mSlots[(fifo.mHead + j - 1) % CAPACITY] =
                    std::move(fifo.mSlots[(fifo.mHead + j) % CAPACITY]);
            }
            fifo.mSlots[(fifo.mHead + fifo.mCount - 1) % CAPACITY].reset();
            --fifo.mCount;
            return op;
        }
        return {};
    }

    Fifo mCritical;
    Fifo mNormal;
    unsigned mCriticalRun = 0;
};

} // namespace LLCore

#endif // _LLCORE_HTTP_READY_QUEUE_H_
