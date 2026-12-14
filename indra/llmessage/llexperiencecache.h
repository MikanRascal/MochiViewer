/**
 * @file llexperiencecache.h
 * @brief Caches information relating to experience keys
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



#ifndef LL_LLEXPERIENCECACHE_H
#define LL_LLEXPERIENCECACHE_H

#include "lladmission.h"
#include "linden_common.h"
#include "llsingleton.h"
#include "llframetimer.h"
#include "llsd.h"
#include "llcorehttputil.h"
#include <boost/function.hpp>
#include <array>
#include <cstddef>
#include <cstdint>

class LLSD;
class LLUUID;


class LLExperienceCache: public LLSingleton < LLExperienceCache >
{
    LLSINGLETON(LLExperienceCache);

public:
    typedef boost::function<std::string(const std::string &)> CapabilityQuery_t;
    // Callbacks retain bounded handles/metadata, not uncharged payload owners.
    // The byte-declaring get overload supports an owning read continuation.
    typedef boost::function<void(const LLSD &)> ExperienceGetFn_t;

    void setCapabilityQuery(CapabilityQuery_t queryfn);
    void cleanup();

    //-------------------------------------------
    // Cache methods
    void erase(const LLUUID& key);
    bool fetch(const LLUUID& key, bool refresh = false);
    void insert(const LLSD& experience_data);
    const LLSD& get(const LLUUID& key);
    // A cached hit may invoke synchronously. Refusal never invokes or takes
    // ownership of slot. Accepted misses coalesce in bounded model demand.
    LLAdmission get(const LLUUID& key, const ExperienceGetFn_t& slot);
    // Default callbacks retain bounded handles/metadata only. A caller with
    // owning payload captures must additionally declare all retained bytes.
    LLAdmission get(const LLUUID& key, const ExperienceGetFn_t& slot, size_t retainedCallbackBytes);

    bool isRequestPending(const LLUUID& public_key);

    //-------------------------------------------
    LLAdmission fetchAssociatedExperience(const LLUUID& objectId, const LLUUID& itemId, const ExperienceGetFn_t& fn);
    LLAdmission fetchAssociatedExperience(const LLUUID& objectId, const LLUUID& itemId, const std::string& url, const ExperienceGetFn_t& fn);
    LLAdmission findExperienceByName(const std::string& text, int page, const ExperienceGetFn_t& fn);
    LLAdmission getGroupExperiences(const LLUUID &groupId, const ExperienceGetFn_t& fn);

    // the Get/Set Region Experiences take a CapabilityQuery to get the capability since
    // the region being queried may not be the region that the agent is standing on.
    LLAdmission getRegionExperiences(const CapabilityQuery_t& regioncaps, const ExperienceGetFn_t& fn);
    LLAdmission setRegionExperiences(const CapabilityQuery_t& regioncaps, const LLSD &experiences, const ExperienceGetFn_t& fn);

    LLAdmission getExperiencePermission(const LLUUID &experienceId, const ExperienceGetFn_t& fn);
    LLAdmission setExperiencePermission(const LLUUID &experienceId, const std::string &permission, const ExperienceGetFn_t& fn);
    LLAdmission forgetExperiencePermission(const LLUUID &experienceId, const ExperienceGetFn_t& fn);

    LLAdmission getExperienceAdmin(const LLUUID &experienceId, const ExperienceGetFn_t& fn);

    // All write refusal leaves source/callback with caller. Accepted terminal
    // success/error preserves the body shape and carries HTTP_RESULTS metadata.
    LLAdmission updateExperience(const LLSD& updateData, const ExperienceGetFn_t& fn);
    //-------------------------------------------
    static const std::string NAME;          // "name"
    static const std::string EXPERIENCE_ID; // "public_id"
    static const std::string AGENT_ID;      // "agent_id"
    static const std::string GROUP_ID;      // "group_id"
    static const std::string PROPERTIES;    // "properties"
    static const std::string EXPIRES;       // "expiration"
    static const std::string DESCRIPTION;   // "description"
    static const std::string QUOTA;         // "quota"
    static const std::string MATURITY;      // "maturity"
    static const std::string METADATA;      // "extended_metadata"
    static const std::string SLURL;         // "slurl"

    static const std::string MISSING;       // "DoesNotExist"

    // should be in sync with experience-api/experiences/models.py
    static const int PROPERTY_INVALID;      // 1 << 0
    static const int PROPERTY_PRIVILEGED;   // 1 << 3
    static const int PROPERTY_GRID;         // 1 << 4
    static const int PROPERTY_PRIVATE;      // 1 << 5
    static const int PROPERTY_DISABLED;     // 1 << 6
    static const int PROPERTY_SUSPENDED;    // 1 << 7

private:
    virtual ~LLExperienceCache();

    virtual void initSingleton() override;

    static constexpr size_t MAX_CALLBACK_KEYS = 512;
    static constexpr size_t MAX_CALLBACKS_PER_KEY = 16;
    static constexpr size_t MAX_CALLBACKS = 1024;
    static constexpr size_t CALLBACK_BYTE_LIMIT = 8 * 1024 * 1024;
    static constexpr size_t CALLBACK_SLOT_CHARGE = 4096;
    static constexpr size_t MAX_REQUESTS = 512;
    static constexpr size_t REQUEST_NODE_CHARGE = 128;
    static constexpr size_t REQUEST_BYTE_LIMIT = MAX_REQUESTS * REQUEST_NODE_CHARGE;
    static constexpr size_t MAX_PENDING = 512;
    static constexpr size_t PENDING_NODE_CHARGE = 128;
    static constexpr size_t PENDING_BYTE_LIMIT = MAX_PENDING * PENDING_NODE_CHARGE;
    static constexpr size_t MAX_CACHE_ENTRIES = 2048;
    static constexpr size_t CACHE_BYTE_LIMIT = 16 * 1024 * 1024;
    static constexpr size_t CACHE_ENTRY_LIMIT = 256 * 1024;
    static constexpr size_t CACHE_NODE_CHARGE = 256; // Both cache/charge-map nodes.
    static constexpr size_t MAX_URL_BYTES = 8192;
    struct CallbackSlot { ExperienceGetFn_t fn; size_t bytes = 0; };
    struct CallbackEntry
    {
        std::array<CallbackSlot, MAX_CALLBACKS_PER_KEY> slots;
        size_t count = 0, bytes = 0;
    };
    typedef std::map<LLUUID, CallbackEntry> signal_map_t;
    typedef std::map<LLUUID, LLSD> cache_t;

    typedef std::map<LLUUID, uint64_t> RequestQueue_t;
    struct PendingEntry { F64 started = 0., retryAt = 0.; uint64_t token = 0; bool active = false; };
    typedef std::map<LLUUID, PendingEntry> PendingQueue_t;
    struct CacheCharge { size_t bytes = 0; bool refresh = false; };
    typedef std::map<LLUUID, CacheCharge> cache_charge_t;

    //--------------------------------------------
    static const std::string PRIVATE_KEY;   // "private_id"

    // default values
    static const F64 DEFAULT_EXPIRATION;    // 600.0
    static const S32 DEFAULT_QUOTA;         // 128 this is megabytes
    static const int SEARCH_PAGE_SIZE;

//--------------------------------------------
    void processExperience(const LLUUID& public_key, const LLSD& experience, uint64_t expectedToken = 0);
    bool storeExperience(const LLUUID& key, const LLSD& experience, bool relativeExpiration);
    void eraseCacheEntry(const LLUUID& key);
    void prunePending();

//--------------------------------------------
    cache_t         mCache;
    signal_map_t    mSignalMap;
    RequestQueue_t  mRequestQueue;
    PendingQueue_t  mPendingQueue;
    cache_charge_t mCacheCharges;
    size_t mCacheBytes = 0;
    uint64_t mDemandSerial = 0;
    size_t mCallbackCount = 0, mCallbackBytes = 0;
    void deliverCallbacks(const LLUUID& key, const LLSD& data);
    void rebuildRequests();
    bool ensureIdle();
    bool mIdleReady = false;
    unsigned mIdleAttempts = 0;
    F64 mIdleRetryAt = 0.;
    LLUUID mRefreshCursor;

    LLFrameTimer    mEraseExpiredTimer;    // Periodically clean out expired entries from the cache
    CapabilityQuery_t mCapability;
    std::string     mCacheFileName;
    static bool     sShutdown; // control for coroutines, they exist out of LLExperienceCache's scope, so they need a static control

    void idleCoro();
    void eraseExpired();
    void requestExperiencesCoro(LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t &, std::string, RequestQueue_t);
    void requestExperiences();

    enum class OperationKind { Associated, Find, Group, RegionGet, RegionSet, PermissionGet, PermissionSet, PermissionForget, Admin, Update };
    struct Operation;
    LLAdmission enqueueOperation(OperationKind kind, const std::string& name,
        const std::string& url, const LLSD& body, const ExperienceGetFn_t& fn);
    static void operationCoro(LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t& adapter, std::shared_ptr<Operation> operation);

    void exportFile(std::ostream& ostr) const;
    void importFile(std::istream& istr);

    //=====================================================================
    inline friend std::ostream &operator << (std::ostream &os, const LLExperienceCache &cache)
    {
        cache.exportFile(os);
        return os;
    }

    inline friend std::istream &operator >> (std::istream &is, LLExperienceCache &cache)
    {
        cache.importFile(is);
        return is;
    }
};

#endif // LL_LLEXPERIENCECACHE_H
