/**
 * @file llexperiencecache.cpp
 * @brief llexperiencecache and related class definitions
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
#include "linden_common.h"

#include "llexperiencecache.h"
#include "lladmissionutil.h"

#include "llavatarname.h"
#include "llsdserialize.h"
#include "llcoros.h"
#include "lleventcoro.h"
#include "lleventfilter.h"
#include "llcoproceduremanager.h"
#include "lldir.h"
#include <set>
#include <map>
#include <algorithm>
#include <cmath>
#include <limits>
#include <boost/tokenizer.hpp>
#include <boost/concept_check.hpp>

//=========================================================================
namespace LLExperienceCacheImpl
{
    F64 getErrorRetryDeltaTime(S32 status, LLSD headers);
    bool maxAgeFromCacheControl(const std::string& cache_control, S32 *max_age);


    static const std::string MAX_AGE("max-age");
    static const boost::char_separator<char> EQUALS_SEPARATOR("=");
    static const boost::char_separator<char> COMMA_SEPARATOR(",");


}

namespace
{
LLSD experienceFailure(short, const char*, bool, bool);
bool experienceLocalBackpressure(const LLSD&);
}

//=========================================================================
const std::string LLExperienceCache::PRIVATE_KEY    = "private_id";
const std::string LLExperienceCache::MISSING        = "DoesNotExist";

const std::string LLExperienceCache::AGENT_ID      = "agent_id";
const std::string LLExperienceCache::GROUP_ID      = "group_id";
const std::string LLExperienceCache::EXPERIENCE_ID  = "public_id";
const std::string LLExperienceCache::NAME           = "name";
const std::string LLExperienceCache::PROPERTIES     = "properties";
const std::string LLExperienceCache::EXPIRES        = "expiration";
const std::string LLExperienceCache::DESCRIPTION    = "description";
const std::string LLExperienceCache::QUOTA          = "quota";
const std::string LLExperienceCache::MATURITY      = "maturity";
const std::string LLExperienceCache::METADATA      = "extended_metadata";
const std::string LLExperienceCache::SLURL          = "slurl";

// should be in sync with experience-api/experiences/models.py
const int LLExperienceCache::PROPERTY_INVALID       = 1 << 0;
const int LLExperienceCache::PROPERTY_PRIVILEGED    = 1 << 3;
const int LLExperienceCache::PROPERTY_GRID          = 1 << 4;
const int LLExperienceCache::PROPERTY_PRIVATE       = 1 << 5;
const int LLExperienceCache::PROPERTY_DISABLED  = 1 << 6;
const int LLExperienceCache::PROPERTY_SUSPENDED = 1 << 7;

// default values
const F64 LLExperienceCache::DEFAULT_EXPIRATION = 600.0;
const S32 LLExperienceCache::DEFAULT_QUOTA          = 128; // this is megabytes
const int LLExperienceCache::SEARCH_PAGE_SIZE     = 30;

bool LLExperienceCache::sShutdown = false;

//=========================================================================
LLExperienceCache::LLExperienceCache()
{
}

LLExperienceCache::~LLExperienceCache()
{
    // can exit without cleanup()
    sShutdown = true;
}

void LLExperienceCache::initSingleton()
{
    mCacheFileName = gDirUtilp->getExpandedFilename(LL_PATH_CACHE, "experience_cache.xml");

    LL_INFOS("ExperienceCache") << "Loading bounded experience cache" << LL_ENDL;
    llifstream cache_stream(mCacheFileName.c_str());

    if (cache_stream.is_open())
    {
        cache_stream >> (*this);
    }

    constexpr size_t CORO_QUEUE_SIZE = 2048;
    LLCoprocedureManager::instance().initializePool("ExpCache", CORO_QUEUE_SIZE,
        LLCoprocedureManager::instance().getBulkPolicy());

    (void)ensureIdle();

}

void LLExperienceCache::cleanup()
{
    sShutdown = true;
    LL_INFOS("ExperienceCache") << "Saving bounded experience cache" << LL_ENDL;

    llofstream cache_stream(mCacheFileName.c_str());
    if (cache_stream.is_open())
    {
        cache_stream << (*this);
    }
    sShutdown = true;
}

//-------------------------------------------------------------------------
void LLExperienceCache::importFile(std::istream& istr) try
{
    // Disk cache is rederivable. Bound parsing too, not just retained rows.
    const auto start = istr.tellg();
    if (start == std::istream::pos_type(-1)) return;
    istr.seekg(0, std::ios::end);
    const auto end = istr.tellg();
    istr.seekg(start);
    if (!istr || end < start || end - start > 64 * 1024 * 1024)
    {
        LL_WARNS("ExperienceCache") << "Ignoring oversized/unreadable disk cache" << LL_ENDL;
        return;
    }
    LLSD data;
    if (LLSDSerialize::fromXMLDocument(data, istr, false) < 1) return;
    const auto& experiences = static_cast<const LLSD&>(data)["experiences"];
    size_t inspected = 0;
    for (auto it = experiences.beginMap(); it != experiences.endMap() && inspected < MAX_CACHE_ENTRIES; ++it, ++inspected)
    {
        LLUUID key; key.set(it->first);
        if (!key.isNull()) (void)storeExperience(key, it->second, false);
    }
}
catch (const std::bad_alloc&)
{
    LL_WARNS("ExperienceCache") << "Disk cache allocation deferred; rows remain rederivable" << LL_ENDL;
}

void LLExperienceCache::exportFile(std::ostream& ostr) const
{
    LLSD experiences;

    cache_t::const_iterator it = mCache.begin();
    for (; it != mCache.end(); ++it)
    {
        if (!it->second.has(EXPERIENCE_ID) || it->second[EXPERIENCE_ID].asUUID().isNull() ||
            it->second.has("DoesNotExist") || (it->second.has(PROPERTIES) && it->second[PROPERTIES].asInteger() & PROPERTY_INVALID))
            continue;

        experiences[it->first.asString()] = it->second;
    }

    LLSD data;
    data["experiences"] = experiences;

    LLSDSerialize::toPrettyXML(data, ostr);
}

//=========================================================================
void LLExperienceCache::eraseCacheEntry(const LLUUID& key)
{
    const auto charge = mCacheCharges.find(key);
    if (charge != mCacheCharges.end())
    {
        mCacheBytes -= charge->second.bytes;
        mCacheCharges.erase(charge);
    }
    mCache.erase(key);
}

bool LLExperienceCache::storeExperience(const LLUUID& key, const LLSD& experience, bool relativeExpiration) try
{
    if (key.isNull() || llAdmissionPayloadBytes(experience, CACHE_ENTRY_LIMIT) > CACHE_ENTRY_LIMIT)
    {
        LL_WARNS("ExperienceCache") << "Oversized cache row not retained; model may rederive" << LL_ENDL;
        return false;
    }
    LLSD row(experience);
    if (relativeExpiration && row.has(EXPIRES))
    {
        const F64 lifetime = row[EXPIRES].asReal();
        row[EXPIRES] = LLFrameTimer::getTotalSeconds()
            + (std::isfinite(lifetime) ? std::clamp(lifetime, 0., 86400.) : DEFAULT_EXPIRATION);
    }
    const size_t payload = llAdmissionPayloadBytes(row, CACHE_ENTRY_LIMIT);
    if (payload > CACHE_ENTRY_LIMIT) return false;
    const size_t bytes = payload + CACHE_NODE_CHARGE;
    const auto oldCharge = mCacheCharges.find(key);
    const size_t oldBytes = oldCharge == mCacheCharges.end() ? 0 : oldCharge->second.bytes;
    const bool isNew = oldCharge == mCacheCharges.end();
    bool evicted = false;
    while ((isNew && mCache.size() >= MAX_CACHE_ENTRIES) || mCacheBytes - oldBytes > CACHE_BYTE_LIMIT - bytes)
    {
        auto victim = mCache.begin();
        if (victim != mCache.end() && victim->first == key) ++victim;
        if (victim == mCache.end()) return false;
        const auto victimKey = victim->first;
        eraseCacheEntry(victimKey);
        evicted = true;
    }
    if (evicted) LL_DEBUGS("ExperienceCache") << "Cache budget evicted rederivable rows" << LL_ENDL;
    // Both nodes commit together. Allocation failure never leaves an uncharged row.
    if (isNew)
    {
        const auto charge = mCacheCharges.emplace(key, CacheCharge{bytes, false});
        try { mCache.emplace(key, std::move(row)); }
        catch (...) { mCacheCharges.erase(charge.first); throw; }
    }
    else
    {
        mCache.find(key)->second = std::move(row);
        oldCharge->second = CacheCharge{bytes, false};
    }
    mCacheBytes = mCacheBytes - oldBytes + bytes;
    return true;
}
catch (const std::bad_alloc&)
{
    LL_WARNS("ExperienceCache") << "Cache allocation deferred; row remains rederivable" << LL_ENDL;
    return false;
}

void LLExperienceCache::processExperience(const LLUUID& key, const LLSD& experience, uint64_t expectedToken)
{
    const auto pending = mPendingQueue.find(key);
    if (expectedToken && (pending == mPendingQueue.end() || !pending->second.active || pending->second.token != expectedToken))
        return; // A timed-out read must not overwrite a newer source generation.
    (void)storeExperience(key, experience, true);
    if (pending != mPendingQueue.end()) mPendingQueue.erase(pending);
    // Even a row too large to retain is a real response, never fake not-found.
    deliverCallbacks(key, experience);
}

void LLExperienceCache::requestExperiencesCoro(LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t& adapter,
    std::string url, RequestQueue_t requests)
{
    const auto postpone = [&](F64 delay)
    {
        const F64 now = LLFrameTimer::getTotalSeconds();
        for (const auto& request : requests)
        {
            const auto pending = mPendingQueue.find(request.first);
            if (pending != mPendingQueue.end() && pending->second.token == request.second)
            {
                pending->second.active = false;
                pending->second.retryAt = now + delay;
            }
        }
    };
    try
    {
        if (sShutdown) { postpone(0.); return; }
        auto request = std::make_shared<LLCore::HttpRequest>();
        auto options = std::make_shared<LLCore::HttpOptions>();
        options->setRetries(0);
        const LLSD result = adapter->getAndSuspend(request, url, options);
        using Adapter = LLCoreHttpUtil::HttpCoroutineAdapter;
        const auto& codes = result[Adapter::HTTP_RESULTS];
        if (!codes.has(Adapter::HTTP_RESULTS_TYPE) || !codes.has(Adapter::HTTP_RESULTS_STATUS))
        { postpone(1.); return; }
        const auto status = Adapter::getStatusFromLLSD(codes);
        if (!status)
        {
            if (experienceLocalBackpressure(result)) { postpone(0.5); return; }
            const F64 delay = std::clamp(LLExperienceCacheImpl::getErrorRetryDeltaTime(
                status.getType(), codes[Adapter::HTTP_RESULTS_HEADERS]), 1., 3600.);
            postpone(delay);
            // Explicit failure is visible; local pressure never fabricates a cache row.
            for (const auto& item : requests)
            {
                const auto pending = mPendingQueue.find(item.first);
                if (pending != mPendingQueue.end() && pending->second.token == item.second)
                    deliverCallbacks(item.first, result);
            }
            return;
        }
        const auto& rows = result["experience_keys"];
        size_t inspected = 0;
        for (auto it = rows.beginArray(); it != rows.endArray() && inspected < 80; ++it, ++inspected)
        {
            const LLUUID key = (*it)[EXPERIENCE_ID].asUUID();
            const auto wanted = requests.find(key);
            if (wanted != requests.end()) processExperience(key, *it, wanted->second);
        }
        const auto& errors = result["error_ids"];
        inspected = 0;
        for (auto it = errors.beginArray(); it != errors.endArray() && inspected < 80; ++it, ++inspected)
        {
            const auto key = it->asUUID();
            const auto wanted = requests.find(key);
            if (wanted == requests.end()) continue;
            LLSD row; row[EXPIRES] = DEFAULT_EXPIRATION; row[EXPERIENCE_ID] = key;
            row[PROPERTIES] = PROPERTY_INVALID; row[MISSING] = true; row[QUOTA] = DEFAULT_QUOTA;
            processExperience(key, row, wanted->second); // Only explicit server not-found.
        }
        postpone(1.); // Omitted rows remain model demand, with bounded cadence.
    }
    catch (const LLCoros::Stop&) { postpone(0.); throw; }
    catch (const std::bad_alloc&)
    {
        postpone(0.5);
        LL_WARNS("ExperienceCache") << "Read allocation deferred; bounded demand remains in model" << LL_ENDL;
    }
}

void LLExperienceCache::requestExperiences() try
{
    if (mCapability.empty() || sShutdown) return;
    prunePending();
    const std::string base = mCapability("GetExperienceInfo");
    if (base.empty() || base.size() > MAX_URL_BYTES - 128) return;
    // At most one bounded batch per idle tick. No eager drain or blind retry.
    RequestQueue_t batch;
    std::string url = base + (base.back() == '/' ? "" : "/") + "id/?page_size=80";
    const F64 now = LLFrameTimer::getTotalSeconds();
    for (auto it = mRequestQueue.begin(); it != mRequestQueue.end() && batch.size() < 80; ++it)
    {
        if (mPendingQueue.find(it->first) != mPendingQueue.end()) continue;
        if (url.size() + 64 > MAX_URL_BYTES || mPendingQueue.size() + batch.size() >= MAX_PENDING
            || (mPendingQueue.size() + batch.size() + 1) * PENDING_NODE_CHARGE > PENDING_BYTE_LIMIT) break;
        batch.insert(*it);
        url += "&" + EXPERIENCE_ID + "=" + it->first.asString();
    }
    if (batch.empty()) return;
    struct Rollback
    {
        LLExperienceCache& cache; RequestQueue_t& batch; bool accepted = false;
        ~Rollback()
        {
            if (accepted) return;
            for (const auto& item : batch)
            {
                const auto pending = cache.mPendingQueue.find(item.first);
                if (pending != cache.mPendingQueue.end() && pending->second.token == item.second)
                    cache.mPendingQueue.erase(pending);
            }
        }
    } rollback{*this, batch};
    for (const auto& item : batch)
        mPendingQueue.emplace(item.first, PendingEntry{now, 0., item.second, true});
    const auto construct = [&]() -> LLCoprocedureManager::CoProcedure_t
    {
        return [this, url, batch](LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t& adapter, const LLUUID&)
        { requestExperiencesCoro(adapter, url, batch); };
    };
    const auto admission = LLCoprocedureManager::instance().enqueueCoprocedure("ExpCache", "RequestExperiences",
        LLCoprocedureManager::WorkClass::Read, 2 * url.size() + batch.size() * 128, construct);
    if (!admission.accepted()) return;
    rollback.accepted = true;
    for (const auto& item : batch)
    {
        const auto source = mRequestQueue.find(item.first);
        if (source != mRequestQueue.end() && source->second == item.second) mRequestQueue.erase(source);
    }
}
catch (const std::bad_alloc&)
{
    LL_DEBUGS("ExperienceCache") << "Fetch batch allocation deferred; source IDs retained" << LL_ENDL;
}

void LLExperienceCache::prunePending()
{
    const F64 now = LLFrameTimer::getTotalSeconds();
    for (auto it = mPendingQueue.begin(); it != mPendingQueue.end(); )
    {
        if ((it->second.active && now - it->second.started >= 300.)
            || (!it->second.active && now >= it->second.retryAt)) it = mPendingQueue.erase(it);
        else ++it;
    }
}

bool LLExperienceCache::isRequestPending(const LLUUID& key)
{
    const auto found = mPendingQueue.find(key);
    return found != mPendingQueue.end() && found->second.active
        && LLFrameTimer::getTotalSeconds() - found->second.started < 300.;
}

bool LLExperienceCache::ensureIdle()
{
    if (sShutdown) return false;
    if (mIdleReady) return true;
    const F64 now = LLFrameTimer::getTotalSeconds();
    if (mIdleAttempts >= 3 || now < mIdleRetryAt) return false;
    ++mIdleAttempts; mIdleRetryAt = now + 0.25;
    const auto launched = LLCoros::instance().tryLaunch("LLExperienceCache::idleCoro", [this] { idleCoro(); });
    mIdleReady = launched.status == LLCoros::LaunchStatus::Started;
    if (!mIdleReady && mIdleAttempts == 3)
        LL_WARNS("ExperienceCache") << "Idle launch unavailable; callers retain refused demand" << LL_ENDL;
    return mIdleReady;
}

void LLExperienceCache::setCapabilityQuery(LLExperienceCache::CapabilityQuery_t queryfn)
{
    mCapability = queryfn;
}


void LLExperienceCache::idleCoro()
{
    const F32 SECS_BETWEEN_REQUESTS = 0.5f;
    const F32 ERASE_EXPIRED_TIMEOUT = 60.f; // seconds

    LL_INFOS("ExperienceCache") << "Launching Experience cache idle coro." << LL_ENDL;
    do
    {
        try
        {
            if (mEraseExpiredTimer.checkExpirationAndReset(ERASE_EXPIRED_TIMEOUT)) eraseExpired();
            // Re-derive coalesced admitted reads after lane backpressure.
            rebuildRequests();
            if (!mRequestQueue.empty()) requestExperiences();
        }
        catch (const LLCoros::Stop&) { mIdleReady = false; throw; }
        catch (...)
        {
            LL_WARNS("ExperienceCache") << "Read maintenance deferred; bounded source demand retained" << LL_ENDL;
        }

        llcoro::suspendUntilTimeout(SECS_BETWEEN_REQUESTS);

    } while (!sShutdown);

    // The coroutine system will likely be shut down by the time we get to this point
    // (or at least no further cycling will occur on it since the user has decided to quit.)
}

void LLExperienceCache::erase(const LLUUID& key)
{
    eraseCacheEntry(key);
}

void LLExperienceCache::eraseExpired()
{
    // Expired good rows stay available while the model refresh waits for credit.
    const F64 now = LLFrameTimer::getTotalSeconds();
    for (auto it = mCache.begin(); it != mCache.end(); )
    {
        const auto current = it++;
        const auto& row = static_cast<const LLSD&>(current->second);
        if (!row.has(EXPIRES) || row[EXPIRES].asReal() >= now) continue;
        if (row.has(MISSING))
        {
            const auto key = current->first;
            eraseCacheEntry(key);
        }
        else
        {
            const auto charge = mCacheCharges.find(current->first);
            if (charge != mCacheCharges.end()) charge->second.refresh = true;
        }
    }
}

bool LLExperienceCache::fetch(const LLUUID& key, bool refresh/* = false*/) try
{
    if (sShutdown || key.isNull() || !ensureIdle()) return false;
    const auto cached = mCache.find(key);
    if (!refresh && cached != mCache.end()) return false;
    if (refresh)
    {
        const auto charge = mCacheCharges.find(key);
        if (charge != mCacheCharges.end()) charge->second.refresh = true;
    }
    if (mPendingQueue.find(key) != mPendingQueue.end()) return true;
    const auto queued = mRequestQueue.find(key);
    if (queued != mRequestQueue.end())
    {
        if (refresh && mDemandSerial != (std::numeric_limits<uint64_t>::max)())
            queued->second = ++mDemandSerial; // Preserve reentrant newer demand at handoff.
        return true;
    }
    if (mRequestQueue.size() >= MAX_REQUESTS
        || mRequestQueue.size() * REQUEST_NODE_CHARGE > REQUEST_BYTE_LIMIT - REQUEST_NODE_CHARGE
        || mDemandSerial == (std::numeric_limits<uint64_t>::max)()) return false;
    mRequestQueue.emplace(key, ++mDemandSerial);
    return true;
}
catch (const std::bad_alloc&)
{
    return false; // Callback/cache model rederives reads; never invent missing.
}

void LLExperienceCache::rebuildRequests()
{
    prunePending();
    for (const auto& callbacks : mSignalMap) (void)fetch(callbacks.first);
    // Walk a bounded slice and retain just a scalar cursor, never an overflow list.
    auto it = mCache.upper_bound(mRefreshCursor);
    if (it == mCache.end()) it = mCache.begin();
    for (size_t visited = 0; it != mCache.end() && visited < 64; ++visited, ++it)
    {
        mRefreshCursor = it->first;
        const auto charge = mCacheCharges.find(it->first);
        const auto& row = static_cast<const LLSD&>(it->second);
        const bool expired = row.has(EXPIRES) && row[EXPIRES].asReal() < LLFrameTimer::getTotalSeconds();
        if ((charge != mCacheCharges.end() && charge->second.refresh) || expired) (void)fetch(it->first, true);
    }
}

void LLExperienceCache::insert(const LLSD& experience_data)
{
    if(experience_data.has(EXPERIENCE_ID))
    {
        processExperience(experience_data[EXPERIENCE_ID].asUUID(), experience_data);
    }
    else
    {
        LL_WARNS("ExperienceCache") << ": Ignoring cache insert of experience which is missing " << EXPERIENCE_ID << LL_ENDL;
    }
}

const LLSD& LLExperienceCache::get(const LLUUID& key)
{
    static const LLSD empty;

    if(key.isNull())
        return empty;
    cache_t::const_iterator it = mCache.find(key);

    if (it != mCache.end())
    {
        return it->second;
    }
    fetch(key);

    return empty;
}

LLAdmission LLExperienceCache::get(const LLUUID& key, const ExperienceGetFn_t& slot)
{
    return get(key, slot, 0);
}

LLAdmission LLExperienceCache::get(const LLUUID& key, const ExperienceGetFn_t& slot,
    size_t retainedCallbackBytes)
{
    if (sShutdown) return LLAdmission::refused(LLAdmission::Code::Closed);
    if (key.isNull()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    const auto cached = mCache.find(key);
    if (cached != mCache.end())
    {
        // Keep the row alive across reentrant cache mutation. Invocation is
        // outside the refusal catch: a throwing callback has already run.
        const LLSD ready(cached->second);
        if (slot) slot(ready);
        return LLAdmission::admitted(key);
    }
    if (!slot)
        return fetch(key) ? LLAdmission::admitted(key) : LLAdmission::refused(LLAdmission::Code::Busy);
    if (!ensureIdle()) return LLAdmission::refused(mIdleAttempts < 3
        ? LLAdmission::Code::AllocationDeferred : LLAdmission::Code::Unavailable);
    if (retainedCallbackBytes > CALLBACK_BYTE_LIMIT - CALLBACK_SLOT_CHARGE)
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    constexpr size_t ENTRY_CHARGE = sizeof(CallbackEntry) + 128;
    const size_t slotCharge = CALLBACK_SLOT_CHARGE + retainedCallbackBytes;
    if (slotCharge > CALLBACK_BYTE_LIMIT - ENTRY_CHARGE)
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    auto found = mSignalMap.find(key);
    const bool newKey = found == mSignalMap.end();
    if ((newKey && mSignalMap.size() >= MAX_CALLBACK_KEYS)
        || (!newKey && found->second.count >= MAX_CALLBACKS_PER_KEY)
        || mCallbackCount >= MAX_CALLBACKS)
        return LLAdmission::refused(LLAdmission::Code::Busy);
    const size_t charge = slotCharge + (newKey ? ENTRY_CHARGE : 0);
    if (charge > CALLBACK_BYTE_LIMIT || mCallbackBytes > CALLBACK_BYTE_LIMIT - charge)
        return LLAdmission::refused(LLAdmission::Code::Busy);
    try
    {
        // Reserve before copying the opaque callback. A refused source remains
        // owned by its caller; captured owners are released before quota.
        struct Reservation
        {
            LLExperienceCache& cache;
            size_t bytes;
            bool armed = true;
            Reservation(LLExperienceCache& c, size_t b) : cache(c), bytes(b)
            { ++cache.mCallbackCount; cache.mCallbackBytes += bytes; }
            ~Reservation()
            { if (armed) { --cache.mCallbackCount; cache.mCallbackBytes -= bytes; } }
        } reservation(*this, charge);
        // Final installation moves only a known shared-pointer wrapper. An
        // opaque user functor is copied while no map reference is exposed.
        auto source = std::make_shared<ExperienceGetFn_t>(slot);
        ExperienceGetFn_t captured = [source](const LLSD& data) { (*source)(data); };
        // A user-defined copy/destructor can reenter. Recheck its model view.
        found = mSignalMap.find(key);
        const bool nowNew = found == mSignalMap.end();
        if ((nowNew && mSignalMap.size() >= MAX_CALLBACK_KEYS)
            || (!nowNew && found->second.count >= MAX_CALLBACKS_PER_KEY))
            return LLAdmission::refused(LLAdmission::Code::Busy);
        if (nowNew && !newKey)
        {
            if (mCallbackBytes > CALLBACK_BYTE_LIMIT - ENTRY_CHARGE)
                return LLAdmission::refused(LLAdmission::Code::Busy);
            mCallbackBytes += ENTRY_CHARGE; reservation.bytes += ENTRY_CHARGE;
        }
        else if (!nowNew && newKey)
        { mCallbackBytes -= ENTRY_CHARGE; reservation.bytes -= ENTRY_CHARGE; }
        bool created = false;
        try
        {
            if (nowNew)
            {
                auto inserted = mSignalMap.emplace(key, CallbackEntry{});
                found = inserted.first; created = inserted.second;
                found->second.bytes = ENTRY_CHARGE;
            }
            auto& entry = found->second;
            entry.slots[entry.count].fn.swap(captured);
            entry.slots[entry.count].bytes = slotCharge;
            ++entry.count; entry.bytes += slotCharge;
            reservation.armed = false;
        }
        catch (...)
        {
            if (created && found->second.count == 0) mSignalMap.erase(found);
            throw;
        }
    }
    catch (const std::bad_alloc&)
    {
        return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    }
    // Acceptance owns the bounded callback demand even when the fetch lane is
    // full. idleCoro re-derives that ID; there is no overflow listener list.
    const auto ready = mCache.find(key);
    if (ready != mCache.end()) deliverCallbacks(key, ready->second);
    else (void)fetch(key);
    return LLAdmission::admitted(key);
}

void LLExperienceCache::deliverCallbacks(const LLUUID& key, const LLSD& data)
{
    const LLSD stable(data); // A callback may erase a row aliased by data.
    const auto found = mSignalMap.find(key);
    if (found == mSignalMap.end()) return;
    CallbackEntry delivery(std::move(found->second));
    mSignalMap.erase(found); // Reentrant gets belong to a fresh model entry.
    struct Release
    {
        LLExperienceCache& cache; CallbackEntry& entry;
        ~Release()
        {
            // Destructors may reenter too. Keep all credit until owners leave.
            for (auto& slot : entry.slots) slot.fn.clear();
            cache.mCallbackCount -= entry.count;
            cache.mCallbackBytes -= entry.bytes;
        }
    } release{*this, delivery};
    for (size_t i = 0; i < delivery.count; ++i)
    {
        try { if (delivery.slots[i].fn) delivery.slots[i].fn(stable); }
        catch (const LLCoros::Stop&) { throw; }
        catch (...)
        {
            try { LL_WARNS("ExperienceCache") << "Experience callback failed; cached/model data remains available" << LL_ENDL; }
            catch (...) {}
        }
    }
}

//=========================================================================
namespace
{
LLSD experienceFailure(short code, const char* message, bool notSubmitted, bool uncertain)
{
    using Adapter = LLCoreHttpUtil::HttpCoroutineAdapter;
    LLSD result;
    auto& codes = result[Adapter::HTTP_RESULTS];
    codes[Adapter::HTTP_RESULTS_SUCCESS] = false;
    codes[Adapter::HTTP_RESULTS_TYPE] = LLCore::HttpStatus::LLCORE;
    codes[Adapter::HTTP_RESULTS_STATUS] = code;
    codes[Adapter::HTTP_RESULTS_MESSAGE] = message;
    codes[Adapter::HTTP_RESULTS_NOT_SUBMITTED] = notSubmitted;
    codes[Adapter::HTTP_RESULTS_MAY_HAVE_BEEN_SENT] = uncertain;
    return result;
}

bool experienceLocalBackpressure(const LLSD& result)
{
    using Adapter = LLCoreHttpUtil::HttpCoroutineAdapter;
    const auto& codes = result[Adapter::HTTP_RESULTS];
    const auto& proof = codes[Adapter::HTTP_RESULTS_NOT_SUBMITTED];
    const auto status = Adapter::getStatusFromLLSD(codes);
    return proof.isBoolean() && proof.asBoolean() && !status.mayHaveBeenSent()
        && (status.getType() == 503 || (status.getType() == LLCore::HttpStatus::LLCORE
            && (status.getStatus() == LLCore::HE_QUEUE_FULL || status.getStatus() == LLCore::HE_BAD_ALLOC)));
}
}

struct LLExperienceCache::Operation
{
    OperationKind kind;
    std::string url;
    LLSD body, uncertainFailure, cancelledFailure, protocolFailure, lookupFailure;
    LLCore::HttpRequest::ptr_t request;
    LLCore::HttpOptions::ptr_t options;
    LLCore::HttpHeaders::ptr_t headers;
    ExperienceGetFn_t callback;
    size_t retainedBytes = 0;
    bool completed = false;
    bool write = false;

    void finish(const LLSD& result)
    {
        if (completed) return;
        completed = true; // A throwing callback must not be invoked twice.
        if (callback) callback(result);
    }
    // No destructor callback: refusal/capture rollback cannot fabricate success.
};

LLAdmission LLExperienceCache::enqueueOperation(OperationKind kind, const std::string& name,
    const std::string& url, const LLSD& body, const ExperienceGetFn_t& fn) try
{
    if (sShutdown) return LLAdmission::refused(LLAdmission::Code::Closed);
    if (url.empty()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    constexpr size_t METADATA_CHARGE = 16 * 1024; // resources, bounded callback metadata and fallback envelopes
    if (url.size() > MAX_URL_BYTES) return LLAdmission::refused(LLAdmission::Code::TooLarge);
    const size_t payloadBytes = llAdmissionPayloadBytes(body);
    if (payloadBytes > LL_ADMISSION_BYTE_LIMIT - METADATA_CHARGE - 2 * url.size())
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    const size_t charge = payloadBytes + METADATA_CHARGE + 2 * url.size();
    const bool write = kind == OperationKind::RegionSet || kind == OperationKind::PermissionSet
        || kind == OperationKind::PermissionForget || kind == OperationKind::Update;
    const auto construct = [&]() -> LLCoprocedureManager::CoProcedure_t
    {
        // The factory is borrowed and runs only AFTER the pool reserves count
        // and bytes. All setup/fallback allocation precedes callback ownership.
        auto operation = std::make_shared<Operation>();
        operation->kind = kind; operation->write = write; operation->retainedBytes = charge;
        operation->url = url; operation->body = body;
        if (kind == OperationKind::Update)
        {
            operation->body.erase(QUOTA); operation->body.erase(EXPIRES); operation->body.erase(AGENT_ID);
        }
        operation->request = std::make_shared<LLCore::HttpRequest>();
        operation->options = std::make_shared<LLCore::HttpOptions>();
        operation->options->setRetries(0); // No hidden write replay; reads rederive at source.
        operation->headers = std::make_shared<LLCore::HttpHeaders>();
        operation->uncertainFailure = experienceFailure(LLCore::HE_BAD_ALLOC,
            "Experience operation failed; outcome may be uncertain", false, write);
        operation->cancelledFailure = experienceFailure(LLCore::HE_OP_CANCELED,
            "Experience operation cancelled before submission", true, false);
        operation->protocolFailure = experienceFailure(LLCore::HE_INVALID_ARG,
            "Experience response is incomplete", false, false);
        operation->lookupFailure = experienceFailure(LLCore::HE_QUEUE_FULL,
            "Experience lookup backpressured; refresh later", false, false);
        operation->callback = fn;
        return [operation](LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t& adapter, const LLUUID&)
        { LLExperienceCache::operationCoro(adapter, operation); };
    };
    return LLCoprocedureManager::instance().enqueueCoprocedure("ExpCache", name,
        write ? LLCoprocedureManager::WorkClass::Write : LLCoprocedureManager::WorkClass::Read,
        charge, construct);
}
catch (const std::bad_alloc&)
{
    return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
}

void LLExperienceCache::operationCoro(LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t& adapter,
    std::shared_ptr<Operation> operation) try
{
    if (sShutdown) { operation->finish(operation->cancelledFailure); return; }
    LLSD result;
    try
    {
        unsigned localRetries = 0;
        for (;;)
        {
            if (operation->kind == OperationKind::RegionSet || operation->kind == OperationKind::Update
                || operation->kind == OperationKind::Associated)
                result = adapter->postAndSuspend(operation->request, operation->url, operation->body,
                    operation->options, operation->headers);
            else if (operation->kind == OperationKind::PermissionSet)
                result = adapter->putAndSuspend(operation->request, operation->url, operation->body,
                    operation->options, operation->headers);
            else if (operation->kind == OperationKind::PermissionForget)
                result = adapter->deleteAndSuspend(operation->request, operation->url,
                    operation->options, operation->headers);
            else
                result = adapter->getAndSuspend(operation->request, operation->url,
                    operation->options, operation->headers);
            if (!operation->write || !experienceLocalBackpressure(result) || sShutdown || localRetries++ >= 2) break;
            // Retain this SAME accepted source in its existing active quota.
            // Only positive proof of local non-submission permits re-admission.
            llcoro::suspendUntilTimeout(0.25f);
            if (sShutdown) { result = operation->cancelledFailure; break; }
        }
    }
    catch (const LLCoros::Stop&)
    {
        // Cancellation after adapter entry is uncertain, never proof to replay.
        try { operation->finish(operation->uncertainFailure); } catch (...) {}
        throw;
    }
    catch (...)
    {
        // Prebuilt before acceptance: OOM while handling a response cannot
        // silently destroy an accepted callback or resubmit a possible write.
        result = operation->uncertainFailure;
    }
    using Adapter = LLCoreHttpUtil::HttpCoroutineAdapter;
    const auto& codes = static_cast<const LLSD&>(result)[Adapter::HTTP_RESULTS];
    if (!codes.has(Adapter::HTTP_RESULTS_TYPE) || !codes.has(Adapter::HTTP_RESULTS_STATUS))
    { operation->finish(operation->protocolFailure); return; }
    const auto status = Adapter::getStatusFromLLSD(codes);
    if (status && operation->kind == OperationKind::Associated)
    {
        if (!result.has("experience") || result["experience"].asUUID().isNull())
        { operation->finish(operation->protocolFailure); return; }
        const ExperienceGetFn_t completion = [operation](const LLSD& data) { operation->finish(data); };
        const auto admission = LLExperienceCache::instance().get(result["experience"].asUUID(),
            completion, operation->retainedBytes);
        if (admission.accepted()) return;
        // A read continuation must not occupy every worker while waiting for
        // its own fetch lane. Its caller can rederive; never invent not-found.
        operation->finish(operation->lookupFailure);
        return;
    }
    if (status && !sShutdown && operation->kind == OperationKind::Find)
    {
        size_t count = 0;
        const auto& rows = static_cast<const LLSD&>(result)["experience_keys"];
        for (auto it = rows.beginArray(); it != rows.endArray() && count < SEARCH_PAGE_SIZE; ++it, ++count)
            LLExperienceCache::instance().insert(*it);
    }
    if (status && operation->kind == OperationKind::Group)
    { operation->finish(static_cast<const LLSD&>(result)["experience_ids"]); return; }
    // Includes all accepted terminal failures. Preserve old success body fields
    // and HTTP_RESULTS metadata. Refusal never reaches this coroutine.
    operation->finish(result);
}
catch (const LLCoros::Stop&)
{
    if (!operation->completed) { try { operation->finish(operation->uncertainFailure); } catch (...) {} }
    throw;
}
catch (...)
{
    if (operation->completed) throw; // A user callback already ran; never convert it to refusal.
    operation->finish(operation->uncertainFailure);
}

LLAdmission LLExperienceCache::fetchAssociatedExperience(const LLUUID& objectId, const LLUUID& itemId, const ExperienceGetFn_t& fn)
{
    return fetchAssociatedExperience(objectId, itemId, std::string(), fn);
}

LLAdmission LLExperienceCache::fetchAssociatedExperience(const LLUUID& objectId, const LLUUID& itemId,
    const std::string& suppliedUrl, const ExperienceGetFn_t& fn) try
{
    const std::string url = suppliedUrl.empty() && !mCapability.empty() ? mCapability("GetMetadata") : suppliedUrl;
    if (url.empty()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    LLSD body; body["object-id"] = objectId; body["item-id"] = itemId;
    body["fields"].append("experience");
    return enqueueOperation(OperationKind::Associated, "Fetch Associated", url, body, fn);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

LLAdmission LLExperienceCache::findExperienceByName(const std::string& text, int page, const ExperienceGetFn_t& fn) try
{
    if (mCapability.empty()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    const std::string base = mCapability("FindExperienceByName");
    if (base.empty()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (text.size() > MAX_URL_BYTES / 3 || base.size() > MAX_URL_BYTES)
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    const std::string url = base + "?page=" + std::to_string(page) + "&page_size="
        + std::to_string(SEARCH_PAGE_SIZE) + "&query=" + LLURI::escape(text);
    return enqueueOperation(OperationKind::Find, "Search Name", url, LLSD(), fn);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

LLAdmission LLExperienceCache::getGroupExperiences(const LLUUID& groupId, const ExperienceGetFn_t& fn) try
{
    const std::string base = mCapability.empty() ? std::string() : mCapability("GroupExperiences");
    if (base.empty()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    return enqueueOperation(OperationKind::Group, "Group Experiences", base + "?" + groupId.asString(), LLSD(), fn);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

LLAdmission LLExperienceCache::getRegionExperiences(const CapabilityQuery_t& regioncaps, const ExperienceGetFn_t& fn) try
{
    const std::string url = regioncaps.empty() ? std::string() : regioncaps("RegionExperiences");
    return enqueueOperation(OperationKind::RegionGet, "Region Experiences", url, LLSD(), fn);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

LLAdmission LLExperienceCache::setRegionExperiences(const CapabilityQuery_t& regioncaps,
    const LLSD& experiences, const ExperienceGetFn_t& fn) try
{
    const std::string url = regioncaps.empty() ? std::string() : regioncaps("RegionExperiences");
    return enqueueOperation(OperationKind::RegionSet, "Set Region Experiences", url, experiences, fn);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

LLAdmission LLExperienceCache::getExperiencePermission(const LLUUID& experienceId, const ExperienceGetFn_t& fn) try
{
    const std::string base = mCapability.empty() ? std::string() : mCapability("ExperiencePreferences");
    if (base.empty()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    return enqueueOperation(OperationKind::PermissionGet, "Preferences Get", base + "?" + experienceId.asString(), LLSD(), fn);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

LLAdmission LLExperienceCache::setExperiencePermission(const LLUUID& experienceId,
    const std::string& permission, const ExperienceGetFn_t& fn) try
{
    const std::string url = mCapability.empty() ? std::string() : mCapability("ExperiencePreferences");
    if (url.empty()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (permission.size() > MAX_URL_BYTES) return LLAdmission::refused(LLAdmission::Code::TooLarge);
    LLSD body; body[experienceId.asString()]["permission"] = permission;
    return enqueueOperation(OperationKind::PermissionSet, "Preferences Set", url, body, fn);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

LLAdmission LLExperienceCache::forgetExperiencePermission(const LLUUID& experienceId, const ExperienceGetFn_t& fn) try
{
    const std::string base = mCapability.empty() ? std::string() : mCapability("ExperiencePreferences");
    if (base.empty()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    return enqueueOperation(OperationKind::PermissionForget, "Preferences Forget", base + "?" + experienceId.asString(), LLSD(), fn);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

LLAdmission LLExperienceCache::getExperienceAdmin(const LLUUID& experienceId, const ExperienceGetFn_t& fn) try
{
    const std::string base = mCapability.empty() ? std::string() : mCapability("IsExperienceAdmin");
    if (base.empty()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    return enqueueOperation(OperationKind::Admin, "IsAdmin", base + "?experience_id=" + experienceId.asString(), LLSD(), fn);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

LLAdmission LLExperienceCache::updateExperience(const LLSD& updateData, const ExperienceGetFn_t& fn) try
{
    const std::string url = mCapability.empty() ? std::string() : mCapability("UpdateExperience");
    return enqueueOperation(OperationKind::Update, "Update Experience", url, updateData, fn);
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

// Return time to retry a request that generated an error, based on
// error type and headers.  Return value is seconds-since-epoch.
F64 LLExperienceCacheImpl::getErrorRetryDeltaTime(S32 status, LLSD headers)
{

    // Retry-After takes priority
    LLSD retry_after = headers["retry-after"];
    if (retry_after.isDefined())
    {
        // We only support the delta-seconds type
        S32 delta_seconds = retry_after.asInteger();
        if (delta_seconds > 0)
        {
            // ...valid delta-seconds
            return F64(delta_seconds);
        }
    }

    // If no Retry-After, look for Cache-Control max-age
    // Allow the header to override the default
    LLSD cache_control_header = headers["cache-control"];
    if (cache_control_header.isDefined())
    {
        S32 max_age = 0;
        std::string cache_control = cache_control_header.asString();
        if (LLExperienceCacheImpl::maxAgeFromCacheControl(cache_control, &max_age))
        {
            LL_WARNS("ExperienceCache")
                << "got EXPIRES from headers, max_age " << max_age
                << LL_ENDL;
            return (F64)max_age;
        }
    }

    // No information in header, make a guess
    if (status == 503)
    {
        // ...service unavailable, retry soon
        const F64 SERVICE_UNAVAILABLE_DELAY = 600.0; // 10 min
        return SERVICE_UNAVAILABLE_DELAY;
    }
    else if (status == 499)
    {
        // ...we were probably too busy, retry quickly
        const F64 BUSY_DELAY = 10.0; // 10 seconds
        return BUSY_DELAY;

    }
    else
    {
        // ...other unexpected error
        const F64 DEFAULT_DELAY = 3600.0; // 1 hour
        return DEFAULT_DELAY;
    }
}

bool LLExperienceCacheImpl::maxAgeFromCacheControl(const std::string& cache_control, S32 *max_age)
{
    // Split the string on "," to get a list of directives
    typedef boost::tokenizer<boost::char_separator<char> > tokenizer;
    tokenizer directives(cache_control, COMMA_SEPARATOR);

    tokenizer::iterator token_it = directives.begin();
    for ( ; token_it != directives.end(); ++token_it)
    {
        // Tokens may have leading or trailing whitespace
        std::string token = *token_it;
        LLStringUtil::trim(token);

        if (token.compare(0, MAX_AGE.size(), MAX_AGE) == 0)
        {
            // ...this token starts with max-age, so let's chop it up by "="
            tokenizer subtokens(token, EQUALS_SEPARATOR);
            tokenizer::iterator subtoken_it = subtokens.begin();

            // Must have a token
            if (subtoken_it == subtokens.end()) return false;
            std::string subtoken = *subtoken_it;

            // Must exactly equal "max-age"
            LLStringUtil::trim(subtoken);
            if (subtoken != MAX_AGE) return false;

            // Must have another token
            ++subtoken_it;
            if (subtoken_it == subtokens.end()) return false;
            subtoken = *subtoken_it;

            // Must be a valid integer
            // *NOTE: atoi() returns 0 for invalid values, so we have to
            // check the string first.
            // *TODO: Do servers ever send "0000" for zero?  We don't handle it
            LLStringUtil::trim(subtoken);
            if (subtoken == "0")
            {
                *max_age = 0;
                return true;
            }
            S32 val = atoi( subtoken.c_str() );
            if (val > 0 && val < S32_MAX)
            {
                *max_age = val;
                return true;
            }
            return false;
        }
    }
    return false;
}




