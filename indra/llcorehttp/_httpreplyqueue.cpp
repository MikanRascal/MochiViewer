/**
 * @file _httpreplyqueue.cpp
 * @brief Internal definitions for the operation reply queue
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

#include "_httpreplyqueue.h"


#include "_mutex.h"
#include "_thread.h"
#include "_httpoperation.h"
#include "_httpservice.h"

using namespace LLCoreInt;


namespace LLCore
{


HttpReplyQueue::HttpReplyQueue()
{
}


HttpReplyQueue::~HttpReplyQueue()
{
    close();
}


bool HttpReplyQueue::reserveSlot()
{
    HttpScopedLock lock(mQueueMutex);
    if (mClosed || mReservations == CAPACITY) return false;
    ++mReservations;
    return true;
}


void HttpReplyQueue::releaseSlot()
{
    HttpScopedLock lock(mQueueMutex);
    llassert_always(mReservations != 0);
    --mReservations;
}


bool HttpReplyQueue::notifyLocked()
{
    if (!mWakePending || !mNotifier) return true;
    try
    {
        // Lifetime is synchronized with setNotifier. This callback only wakes
        // its owner; user completion handlers run after fetch, outside this lock.
        mNotifier();
        mWakePending = false;
        return true;
    }
    catch (const std::bad_alloc&)
    {
        HttpService::noteAllocationFailure(HttpService::AllocationFailure::Delivery);
        // Insertion already committed. Keep wake debt; never enqueue twice.
        return false;
    }
}


bool HttpReplyQueue::retryNotifier()
{
    HttpScopedLock lock(mQueueMutex);
    return notifyLocked();
}


bool HttpReplyQueue::rearmNotifier(bool retainedReply) noexcept
{
    HttpScopedLock lock(mQueueMutex);
    if (!mClosed && (mHead || retainedReply)) mWakePending = true;
    return notifyLocked();
}


void HttpReplyQueue::addOp(const HttpReplyQueue::opPtr_t &op)
{
    HttpScopedLock lock(mQueueMutex);
    if (op->mReplyState == HttpOperation::ReplyState::Committed) return;
    if (!mClosed)
    {
        // The link is embedded in the operation and terminal capacity was
        // reserved before request admission. No allocation occurs at commit.
        llassert_always(op->mReplyReserved && mSize < CAPACITY);
        if (mTail) mTail->mReplyNext = op;
        else mHead = op;
        mTail = op.get();
        ++mSize;
        mWakePending = true;
    }
    op->mReplyState = HttpOperation::ReplyState::Committed;
    notifyLocked();
}


void HttpReplyQueue::close()
{
    opPtr_t discarded;
    {
        HttpScopedLock lock(mQueueMutex);
        mClosed = true;
        mNotifier = {};
        mWakePending = false;
        discarded.swap(mHead);
        mTail = nullptr;
        mSize = 0;
    }
    // Op destructors return their reservation, taking the mutex. Release the
    // detached list outside it and iteratively to bound destruction stack use.
    while (discarded)
    {
        opPtr_t next;
        next.swap(discarded->mReplyNext);
        discarded.swap(next);
    }
}


void HttpReplyQueue::setNotifier(std::function<void()> notifier)
{
    HttpScopedLock lock(mQueueMutex);

    mNotifier = std::move(notifier);
    if (mHead) mWakePending = true;
    notifyLocked();
}


HttpReplyQueue::opPtr_t HttpReplyQueue::fetchOp()
{
    HttpScopedLock lock(mQueueMutex);
    opPtr_t result;
    result.swap(mHead);
    if (result)
    {
        mHead.swap(result->mReplyNext);
        if (!mHead) mTail = nullptr;
        --mSize;
    }
    return result;
}


void HttpReplyQueue::fetchAll(OpContainer & ops)
{
    llassert_always(ops.empty());
    HttpScopedLock lock(mQueueMutex);
    // Allocation is on the consumer, before any ownership is removed. Failure
    // leaves the complete queue intact. HttpRequest::update uses fetchOp instead.
    ops.reserve(mSize);
    while (mHead)
    {
        opPtr_t op;
        op.swap(mHead);
        mHead.swap(op->mReplyNext);
        ops.push_back(std::move(op));
    }
    mTail = nullptr;
    mSize = 0;
}


} // end namespace LLCore
