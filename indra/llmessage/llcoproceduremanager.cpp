/**
* @file LLCoprocedurePool.cpp
* @author Rider Linden
* @brief Singleton class for managing asset uploads to the sim.
*
* $LicenseInfo:firstyear=2015&license=viewerlgpl$
* Second Life Viewer Source Code
* Copyright (C) 2015, Linden Research, Inc.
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

#include "llwin32headers.h"

#include "linden_common.h"

#include "llcoproceduremanager.h"

#include <chrono>
#include <algorithm>
#include <new>

#include <boost/fiber/buffered_channel.hpp>
#include <boost/fiber/mutex.hpp>
#include <boost/fiber/condition_variable.hpp>
#include <boost/fiber/operations.hpp>
#include <mutex>

#include "llexception.h"
#include "stringize.h"

//=========================================================================
// Map of pool sizes for known pools
static const std::map<std::string, U32> DefaultPoolSizes{
    {std::string("Upload"),  1},
    {std::string("AIS"),     1},
    // *TODO: Rider for the moment keep AIS calls serialized otherwise the COF will tend to get out of sync.
};

static const U32 DEFAULT_POOL_SIZE = 5;
// A buffered channel has one unused ring slot. Callers retain work on Busy.
const U32 LLCoprocedureManager::DEFAULT_QUEUE_SIZE = 256;

//=========================================================================
class LLCoprocedurePool: private boost::noncopyable
{
public:
    typedef LLCoprocedureManager::CoProcedure_t CoProcedure_t;

    LLCoprocedurePool(const std::string &name, size_t size, size_t queue_size,
        LLCore::HttpRequest::policy_t policy);
    ~LLCoprocedurePool();

    /// Places the coprocedure on the queue for processing.
    ///
    /// @param name Is used for debugging and should identify this coroutine.
    /// @param proc Is a bound function to be executed
    ///
    /// @return This method returns a UUID that can be used later to cancel execution.
    LLAdmission enqueueCoprocedure(const std::string &name,
        LLCoprocedureManager::WorkClass kind, const LLCoprocedureManager::CoProcedureFactory& construct, size_t retainedBytes);

    /// Returns the number of coprocedures in the queue awaiting processing.
    ///
    inline size_t countPending() const
    {
        return mQuota->pending;
    }

    /// Returns the number of coprocedures actively being processed.
    ///
    inline size_t countActive() const
    {
        return mQuota->active;
    }

    /// Returns the total number of coprocedures either queued or in active processing.
    ///
    inline S32 count() const
    {
        return static_cast<S32>(countPending() + countActive());
    }

    void close();

private:
    // Main-thread coroutine ownership, as for mPending. The reservation survives
    // pool teardown if a worker still owns its QueuedCoproc.
    struct Quota
    {
        size_t count = 0;
        size_t bytes = 0;
        size_t pending = 0;
        size_t active = 0;
        bool closed = false;
        size_t pausedWrites = 0;
        std::array<std::chrono::steady_clock::time_point, 3> exceptionLogAt{};
        boost::fibers::mutex pauseMutex;
        boost::fibers::condition_variable pauseCondition;
    };
    struct Reservation
    {
        std::shared_ptr<Quota> quota;
        size_t bytes;
        Reservation(const std::shared_ptr<Quota>& state, size_t charge)
            : quota(state), bytes(charge)
        {
            ++quota->count;
            quota->bytes += bytes;
        }
        Reservation(Reservation&& other) noexcept
            : quota(std::move(other.quota)), bytes(other.bytes) {}
        ~Reservation()
        {
            if (quota)
            {
                --quota->count;
                quota->bytes -= bytes;
            }
        }
        Reservation(const Reservation&) = delete;
        Reservation& operator=(const Reservation&) = delete;
    };
    struct QueuedCoproc
    {
        typedef std::shared_ptr<QueuedCoproc> ptr_t;

        QueuedCoproc(const std::string &name, const LLUUID &id, CoProcedure_t&& proc,
                     Reservation&& reservation, LLCoprocedureManager::WorkClass kind) :
            mReservation(std::move(reservation)),
            mName(name),
            mId(id),
            mProc(std::move(proc)),
            mKind(kind)
        {}

        // Release quota after callback captures (including reentrant destructors).
        Reservation mReservation;
        std::string mName;
        LLUUID mId;
        CoProcedure_t mProc;
        LLCoprocedureManager::WorkClass mKind;
    };

    // we use a buffered_channel here rather than unbuffered_channel since we want to be able to
    // push values without blocking,even if there's currently no one calling a pop operation (due to
    // fiber running right now)
    typedef boost::fibers::buffered_channel<QueuedCoproc::ptr_t>  CoprocQueue_t;
    // Use shared_ptr to control the lifespan of our CoprocQueue_t instance
    // because the consuming coroutine might outlive this LLCoprocedurePool
    // instance.
    typedef std::shared_ptr<CoprocQueue_t> CoprocQueuePtr;

    std::string     mPoolName;
    size_t          mPoolSize, mQueueSize;
    CoprocQueuePtr  mPendingCoprocs;
    std::shared_ptr<Quota> mQuota = std::make_shared<Quota>();
    LLTempBoundListener mStatusListener;

    LLCore::HttpRequest::policy_t mHTTPPolicy;

    // Workers may outlive a failed constructor or manager teardown. They own
    // only shared queue/state, never the partially constructed pool's this.
    static void coprocedureInvokerCoro(std::shared_ptr<Quota> state, CoprocQueuePtr pendingCoprocs,
                                LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t httpAdapter);
};

//=========================================================================
LLCoprocedureManager::LLCoprocedureManager()
{
}

LLCoprocedureManager::~LLCoprocedureManager()
{
    close();
}

LLCoprocedureManager::PoolDescriptor* LLCoprocedureManager::findPoolDescriptor(const std::string& name)
{
    if (name.empty() || name.size() >= mPoolDescriptors.front().name.size()) return nullptr;
    for (auto& descriptor : mPoolDescriptors)
    {
        if (descriptor.queueSize && name == descriptor.name.data()) return &descriptor;
    }
    return nullptr;
}

LLAdmission::Code LLCoprocedureManager::startPool(PoolDescriptor& descriptor)
{
    if (mClosed || descriptor.closed) return LLAdmission::Code::Closed;
    if (descriptor.attempts >= 3) return LLAdmission::Code::Unavailable;
    const auto now = std::chrono::steady_clock::now();
    if (now < descriptor.retryAt) return LLAdmission::Code::AllocationDeferred;
    ++descriptor.attempts;
    descriptor.retryAt = now + std::chrono::milliseconds(250);
    try
    {
        const std::string name(descriptor.name.data());
        const std::string keyName = "PoolSize" + name;
        U32 size = mPropertyQueryFn ? mPropertyQueryFn(keyName) : 0;
        if (!size)
        {
            const auto found = DefaultPoolSizes.find(name);
            size = found == DefaultPoolSizes.end() ? DEFAULT_POOL_SIZE : found->second;
            if (mPropertyDefineFn) mPropertyDefineFn(keyName, size, "Coroutine Pool size for " + name);
        }
        // Bound startup memory as well as admitted work. Channel capacity is a
        // power of two, with one ring slot unused, and exceeds worker count.
        if (!size || size > 64 || size >= descriptor.queueSize)
            return LLAdmission::Code::TooLarge;
        auto pool = std::make_shared<LLCoprocedurePool>(name, size, descriptor.queueSize, descriptor.policy);
        // If map allocation fails, pool destruction closes earlier workers;
        // their shared state outlives this failed owner without dangling this.
        mPoolMap.emplace(name, std::move(pool));
        return LLAdmission::Code::Accepted;
    }
    catch (const std::bad_alloc&)
    {
        if (descriptor.attempts == 3)
        {
            try { LL_WARNS("CoProcMgr") << "Pool startup allocation retries exhausted; admission unavailable" << LL_ENDL; }
            catch (const std::bad_alloc&) {}
        }
        return descriptor.attempts < 3 ? LLAdmission::Code::AllocationDeferred : LLAdmission::Code::Unavailable;
    }
    catch (const LLEventPump::DupListenerName&)
    {
        return LLAdmission::Code::Unavailable;
    }
}

void LLCoprocedureManager::initializePool(const std::string &poolName, size_t queue_size,
    LLCore::HttpRequest::policy_t policy)
{
    if (mClosed || poolName.empty() || poolName.size() >= 64
        || queue_size < 2 || queue_size > 2048 || (queue_size & (queue_size - 1))) return;
    if (mPoolMap.find(poolName) != mPoolMap.end()) return;
    auto* descriptor = findPoolDescriptor(poolName);
    if (!descriptor)
    {
        for (auto& candidate : mPoolDescriptors)
        {
            if (!candidate.queueSize) { descriptor = &candidate; break; }
        }
        if (!descriptor) return;
        std::copy(poolName.begin(), poolName.end(), descriptor->name.begin());
        descriptor->queueSize = queue_size;
        descriptor->policy = policy;
    }
    // Explicit initialization also serves as the source's bounded resume action.
    descriptor->attempts = 0;
    descriptor->closed = false;
    descriptor->retryAt = {};
    startPool(*descriptor);
}

//-------------------------------------------------------------------------
LLAdmission LLCoprocedureManager::enqueueCoprocedure(const std::string &pool, const std::string &name,
    WorkClass kind, const CoProcedure_t& proc, size_t retainedBytes)
{
    const auto copy = [&proc]() -> CoProcedure_t { return proc; };
    return enqueueCoprocedure(pool, name, kind, retainedBytes, copy);
}

LLAdmission LLCoprocedureManager::enqueueCoprocedure(const std::string& pool, const std::string& name,
    WorkClass kind, size_t retainedBytes, const CoProcedureFactory& construct)
{
    if (mClosed) return LLAdmission::refused(LLAdmission::Code::Closed);
    auto it = mPoolMap.find(pool);
    if (it == mPoolMap.end())
    {
        auto* descriptor = findPoolDescriptor(pool);
        if (!descriptor) return LLAdmission::refused(LLAdmission::Code::Unavailable);
        const auto started = startPool(*descriptor);
        if (started != LLAdmission::Code::Accepted) return LLAdmission::refused(started);
        it = mPoolMap.find(pool);
    }

    poolPtr_t targetPool = it->second;
    return targetPool->enqueueCoprocedure(name, kind, construct, retainedBytes);
}

void LLCoprocedureManager::setPropertyMethods(SettingQuery_t queryfn, SettingUpdate_t updatefn,
    LLCore::HttpRequest::policy_t bulkPolicy)
{
    // functions to discover and store the pool sizes
    // Might be a better idea to make an initializePool(name, size) to init everything externally
    mPropertyQueryFn = queryfn;
    mPropertyDefineFn = updatefn;
    mBulkPolicy = bulkPolicy;

    constexpr size_t UPLOAD_QUEUE_SIZE = 2048;
    initializePool("Upload", UPLOAD_QUEUE_SIZE);
    initializePool("AIS", DEFAULT_QUEUE_SIZE, bulkPolicy); // it might be better to have some kind of on-demand initialization for AIS
    // "ExpCache" pool gets initialized in LLExperienceCache
    // asset storage pool gets initialized in LLViewerAssetStorage
}

//-------------------------------------------------------------------------
size_t LLCoprocedureManager::countPending() const
{
    size_t count = 0;
    for (const auto& pair : mPoolMap)
    {
        count += pair.second->countPending();
    }
    return count;
}

size_t LLCoprocedureManager::countPending(const std::string &pool) const
{
    poolMap_t::const_iterator it = mPoolMap.find(pool);

    if (it == mPoolMap.end())
        return 0;
    return it->second->countPending();
}

size_t LLCoprocedureManager::countActive() const
{
    size_t count = 0;
    for (poolMap_t::const_iterator it = mPoolMap.begin(); it != mPoolMap.end(); ++it)
    {
        count += it->second->countActive();
    }
    return count;
}

size_t LLCoprocedureManager::countActive(const std::string &pool) const
{
    poolMap_t::const_iterator it = mPoolMap.find(pool);

    if (it == mPoolMap.end())
    {
        return 0;
    }
    return it->second->countActive();
}

size_t LLCoprocedureManager::count() const
{
    size_t count = 0;
    for (const auto& pair : mPoolMap)
    {
        count += pair.second->count();
    }
    return count;
}

size_t LLCoprocedureManager::count(const std::string &pool) const
{
    poolMap_t::const_iterator it = mPoolMap.find(pool);

    if (it == mPoolMap.end())
        return 0;
    return it->second->count();
}

void LLCoprocedureManager::close()
{
    mClosed = true;
    for(auto & poolEntry : mPoolMap)
    {
        poolEntry.second->close();
    }
}

void LLCoprocedureManager::close(const std::string &pool)
{
    if (auto* descriptor = findPoolDescriptor(pool)) descriptor->closed = true;
    poolMap_t::iterator it = mPoolMap.find(pool);
    if (it != mPoolMap.end())
    {
        it->second->close();
    }
}

//=========================================================================
LLCoprocedurePool::LLCoprocedurePool(const std::string &poolName, size_t size, size_t queue_size,
    LLCore::HttpRequest::policy_t policy):
    mPoolName(poolName),
    mPoolSize(size),
    mQueueSize(queue_size),
    mPendingCoprocs(std::make_shared<CoprocQueue_t>(queue_size)),
    mHTTPPolicy(policy)
{
    try
    {
        mStatusListener = LLEventPumps::instance().obtain("LLApp").listen(
            poolName + "_pool",
            [pendingCoprocs = mPendingCoprocs, state = mQuota](const LLSD& status)
            {
                const auto& current = status["status"];
                if (!current.isString() || current.asStringRef() != "running")
                {
                    state->closed = true;
                    state->pauseCondition.notify_all();
                    pendingCoprocs->close();
                }
                return false;
            });

        for (size_t count = 0; count < mPoolSize; ++count)
        {
            auto httpAdapter = std::make_shared<LLCoreHttpUtil::HttpCoroutineAdapter>(
                mPoolName + "Adapter", mHTTPPolicy);
            const auto launched = LLCoros::instance().tryLaunch(
                "LLCoprocedurePool::coprocedureInvokerCoro",
                [state = mQuota, pendingCoprocs = mPendingCoprocs, httpAdapter]()
                {
                    coprocedureInvokerCoro(state, pendingCoprocs, httpAdapter);
                });
            if (launched.status != LLCoros::LaunchStatus::Started)
            {
                // No work is admitted until all workers and map ownership exist.
                // Earlier workers retain only the closed shared queue/state.
                throw std::bad_alloc();
            }
        }
    }
    catch (...)
    {
        close();
        throw;
    }
    // There must be no throwing allocation after workers become owned.
}

LLCoprocedurePool::~LLCoprocedurePool()
{
    close();
}

//-------------------------------------------------------------------------
LLAdmission LLCoprocedurePool::enqueueCoprocedure(const std::string &name,
    LLCoprocedureManager::WorkClass kind, const LLCoprocedureManager::CoProcedureFactory& construct, size_t retainedBytes)
{
    constexpr size_t BYTE_LIMIT = 32 * 1024 * 1024;
    // Includes the bounded inventory read ownership gate (at most40 IDs).
    constexpr size_t CAPTURE_OVERHEAD = 4096;
    if (mQuota->closed)
    {
        return LLAdmission::refused(LLAdmission::Code::Closed);
    }
    if (retainedBytes > BYTE_LIMIT - CAPTURE_OVERHEAD
        || name.size() > BYTE_LIMIT - CAPTURE_OVERHEAD - retainedBytes)
    {
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    }
    const size_t charge = retainedBytes + name.size() + CAPTURE_OVERHEAD;
    // Count active work too, so dequeue cannot create a second admission window.
    if (mQuota->count >= mQueueSize - 1 || charge > BYTE_LIMIT - mQuota->bytes)
    {
        return LLAdmission::refused(LLAdmission::Code::Busy);
    }
    Reservation reservation(mQuota, charge);
    try
    {
        const LLUUID id(LLUUID::generateNewID());
        auto proc = construct();
        // Keep the provisional owner in this frame: refusal must not release a
        // destructor-active callback under the channel lock.
        auto queued = std::make_shared<QueuedCoproc>(name, id, std::move(proc), std::move(reservation), kind);
        const auto pushed = mPendingCoprocs->try_push(queued);
        if (pushed == boost::fibers::channel_op_status::success)
        {
            ++mQuota->pending;
            return LLAdmission::admitted(id);
        }
        return LLAdmission::refused(pushed == boost::fibers::channel_op_status::closed
            ? LLAdmission::Code::Closed : LLAdmission::Code::Busy);
    }
    catch (const std::bad_alloc&)
    {
        return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    }
}

//-------------------------------------------------------------------------
void LLCoprocedurePool::coprocedureInvokerCoro(
    std::shared_ptr<Quota> state, CoprocQueuePtr pendingCoprocs,
    LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t httpAdapter)
{
    for (;;)
    {
        if (state->closed) break; // shutdown must not start another queued write
        // It is VERY IMPORTANT that we instantiate a new ptr_t just before
        // the pop_wait_for() call below. When this ptr_t was declared at
        // function scope (outside the for loop), NickyD correctly diagnosed a
        // mysterious hang condition due to:
        // - the second time through the loop, the ptr_t held the last pointer
        //   to the previous QueuedCoproc, which indirectly held the last
        //   LLPointer to an LLInventoryCallback instance
        // - while holding the lock on pendingCoprocs, pop_wait_for() assigned
        //   the popped value to the ptr_t variable
        // - assignment destroyed the previous value of that variable, which
        //   indirectly destroyed the LLInventoryCallback
        // - whose destructor called ~LLRequestServerAppearanceUpdateOnDestroy()
        // - which called LLAppearanceMgr::requestServerAppearanceUpdate()
        // - which called enqueueCoprocedure()
        // - which tried to acquire the lock on pendingCoprocs... alas.
        // Using a fresh, clean ptr_t ensures that no previous value is
        // destroyed during pop_wait_for().
        QueuedCoproc::ptr_t coproc;
        // No diagnostic string allocation before a worker's first wait or on
        // an idle timeout: nonfatal launch must not register a vanished worker.
        const auto status = pendingCoprocs->pop_wait_for(coproc, std::chrono::seconds(10));
        if (status == boost::fibers::channel_op_status::closed)
        {
            break;
        }

        if(status == boost::fibers::channel_op_status::timeout)
        {
            continue;
        }
        // we actually popped an item
        --state->pending;
        struct Active
        {
            std::shared_ptr<Quota> state;
            explicit Active(std::shared_ptr<Quota> value) : state(std::move(value)) { ++state->active; }
            ~Active() { --state->active; }
        } active(state);

        try
        {
            coproc->mProc(httpAdapter, coproc->mId);
        }
        catch (const LLCoros::Stop &)
        {
            try { LL_INFOS("LLCoros") << "Coprocedure stop requested; class=" << unsigned(coproc->mKind) << LL_ENDL; }
            catch (const std::bad_alloc&) {}
            throw; // let toplevel handle this as LLContinueError
        }
        catch (...)
        {
            try
            {
                const unsigned kind = (std::min)(unsigned(coproc->mKind), 2U);
                const auto now = std::chrono::steady_clock::now();
                auto& last = state->exceptionLogAt[kind];
                if (last == std::chrono::steady_clock::time_point() || now - last >= std::chrono::seconds(5))
                {
                    last = now;
                    LL_WARNS("LLCoros") << "Coprocedure exception; class=" << unsigned(coproc->mKind)
                        << " active=" << state->active << " pending=" << state->pending
                        << " retained_bytes=" << state->bytes
                        << (coproc->mKind == LLCoprocedureManager::WorkClass::Read
                            ? "; rederivable read released" : "; uncertain write retained without replay") << LL_ENDL;
                }
            }
            catch (...) {}
            if (coproc->mKind != LLCoprocedureManager::WorkClass::Read)
            {
                // This procedure may have submitted a mutation before throwing.
                // Keep the original closure/callback/byte credit in this exact
                // bounded worker frame. Never retry it or move it to another
                // pending list. Closed is the independent shutdown escape.
                ++state->pausedWrites;
                while (!state->closed)
                {
                    try
                    {
                        std::unique_lock<boost::fibers::mutex> lock(state->pauseMutex);
                        state->pauseCondition.wait(lock, [&]() { return state->closed; });
                    }
                    catch (...)
                    {
                        // The normal intrusive fiber wait allocates nothing.
                        // Even an unexpected scheduler exception must not unwind
                        // this last owner of an admitted mutation.
                        boost::this_fiber::yield();
                    }
                }
                --state->pausedWrites;
            }
            continue;
        }
    }
}

void LLCoprocedurePool::close()
{
    mQuota->closed = true;
    mQuota->pauseCondition.notify_all();
    mPendingCoprocs->close();
}
