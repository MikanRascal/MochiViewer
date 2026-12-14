/**
* @file llcoproceduremanager.h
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

#ifndef LL_COPROCEDURE_MANAGER_H
#define LL_COPROCEDURE_MANAGER_H

#include "lleventcoro.h"
#include "llcoros.h"
#include "llcorehttputil.h"
#include "lluuid.h"
#include "lladmission.h"
#include <array>
#include <chrono>

class LLCoprocedurePool;
class LLAdmission;

class LLCoprocedureManager : public LLSingleton < LLCoprocedureManager >
{
    LLSINGLETON(LLCoprocedureManager);
    virtual ~LLCoprocedureManager();

public:
    typedef boost::function<U32(const std::string &)> SettingQuery_t;
    typedef boost::function<void(const std::string &, U32, const std::string &)> SettingUpdate_t;

    typedef boost::function<void(LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t &, const LLUUID &id)> CoProcedure_t;
    enum class WorkClass { Read, Write, LocalControl };

    // Synchronous borrowed factory: no allocation/callback copy to type-erase
    // it, and it is never stored in a queue. The pool invokes it only after
    // reserving count and bytes, while the caller still owns its source state.
    class CoProcedureFactory
    {
    public:
        template<class Factory>
        CoProcedureFactory(const Factory& factory) noexcept
            : mSource(&factory), mConstruct([](const void* source) -> CoProcedure_t
              { return (*static_cast<const Factory*>(source))(); }) {}
        CoProcedure_t operator()() const { return mConstruct(mSource); }
    private:
        const void* mSource;
        CoProcedure_t (*mConstruct)(const void*);
    };

    /// Places the coprocedure on the queue for processing.
    ///
    /// @param name Is used for debugging and should identify this coroutine.
    /// @param proc Is a bound function to be executed
    ///
    /// The source retains proc and its captured state on refusal. retainedBytes
    /// charges all retained payload; quota includes queued AND active operations.
    /// No terminal callback runs on refusal, including allocation failure.
    LLAdmission enqueueCoprocedure(const std::string &pool, const std::string &name,
        WorkClass kind, const CoProcedure_t& proc, size_t retainedBytes);
    LLAdmission enqueueCoprocedure(const std::string& pool, const std::string& name,
        WorkClass kind, size_t retainedBytes, const CoProcedureFactory& construct);

    /// Cancel a coprocedure. If the coprocedure is already being actively executed
    /// this method calls cancelYieldingOperation() on the associated HttpAdapter
    /// If it has not yet been dequeued it is simply removed from the queue.
    //void cancelCoprocedure(const LLUUID &id);

    void setPropertyMethods(SettingQuery_t queryfn, SettingUpdate_t updatefn,
        LLCore::HttpRequest::policy_t bulkPolicy = LLCore::HttpRequest::DEFAULT_POLICY_ID);

    // Application-supplied bulk class; llmessage has no dependency on viewer policy names.
    LLCore::HttpRequest::policy_t getBulkPolicy() const { return mBulkPolicy; }

    /// Returns the number of coprocedures in the queue awaiting processing.
    ///
    size_t countPending() const;
    size_t countPending(const std::string &pool) const;

    /// Returns the number of coprocedures actively being processed.
    ///
    size_t countActive() const;
    size_t countActive(const std::string &pool) const;

    /// Returns the total number of coprocedures either queued or in active processing.
    ///
    size_t count() const;
    size_t count(const std::string &pool) const;

    void close();
    void close(const std::string &pool);

    void initializePool(const std::string &poolName, size_t queue_size = DEFAULT_QUEUE_SIZE,
        LLCore::HttpRequest::policy_t policy = LLCore::HttpRequest::DEFAULT_POLICY_ID);

private:

    typedef std::shared_ptr<LLCoprocedurePool> poolPtr_t;
    typedef std::map<std::string, poolPtr_t> poolMap_t;

    poolMap_t mPoolMap;
    // Configuration only: never stores operations or callbacks. A failed pool
    // can retry startup later without admitting work into an overflow list.
    struct PoolDescriptor
    {
        std::array<char, 64> name{};
        size_t queueSize = 0;
        LLCore::HttpRequest::policy_t policy = LLCore::HttpRequest::DEFAULT_POLICY_ID;
        unsigned attempts = 0;
        bool closed = false;
        std::chrono::steady_clock::time_point retryAt{};
    };
    std::array<PoolDescriptor, 8> mPoolDescriptors{};
    bool mClosed = false;
    PoolDescriptor* findPoolDescriptor(const std::string& name);
    LLAdmission::Code startPool(PoolDescriptor& descriptor);
    LLCore::HttpRequest::policy_t mBulkPolicy = LLCore::HttpRequest::DEFAULT_POLICY_ID;

    SettingQuery_t mPropertyQueryFn;
    SettingUpdate_t mPropertyDefineFn;

public:
    static const U32 DEFAULT_QUEUE_SIZE;
};

#endif
