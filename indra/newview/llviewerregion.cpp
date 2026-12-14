/**
 * @file llviewerregion.cpp
 * @brief Implementation of the LLViewerRegion class.
 *
 * $LicenseInfo:firstyear=2000&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010-2013, Linden Research, Inc.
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

#include "llviewerprecompiledheaders.h"
#include "llcrossingtrace.h"

#include "llviewerregion.h"
#include "llsafeurldisplay.h"
#include "llseedcapabilities.h"
#include "llthread.h"
#include "llnetworkmetrics.h"
#include <memory>

#include <algorithm>

// linden libraries
#include "indra_constants.h"
#include "llaisapi.h"
#include "llavatarnamecache.h"      // name lookup cap url
#include "llfloaterreg.h"
#include "llmath.h"
#include "llregionflags.h"
#include "llregionhandle.h"
#include "llsurface.h"
#include "message.h"
#include "v3math.h"
#include "v4math.h"

#include "llagent.h"
#include "llagentcamera.h"
#include "llappviewer.h"
#include "llavatarrenderinfoaccountant.h"
#include "llcallingcard.h"
#include "llcommandhandler.h"
#include "lldir.h"
#include "lleventpoll.h"
#include "llfloatergodtools.h"
#include "llfloaterreporter.h"
#include "llfloaterregioninfo.h"
#include "llgltfmateriallist.h"
#include "llhttpnode.h"
#include "llpbrterrainfeatures.h"
#include "llregioninfomodel.h"
#include "llsdutil.h"
#include "llstartup.h"
#include "lltrans.h"
#include "llurldispatcher.h"
#include "llviewerobjectlist.h"
#include "llviewerparceloverlay.h"
#include "llviewerstatsrecorder.h"
#include "llvlmanager.h"
#include "llvlcomposition.h"
#include "llvoavatarself.h"
#include "llvocache.h"
#include "llcullcamera.h"
#include "llworld.h"
#include "pipeline.h"
#include "stringize.h"
#include "llviewercontrol.h"
#include "llsdserialize.h"
#include "llfloaterperms.h"
#include "llviewerdisplay.h"
#include "llviewerwindow.h"
#include "llprogressview.h"
#include "llvkhitch.h"
#include "llcoros.h"
#include "lleventcoro.h"
#include "llcorehttputil.h"
#include "llsettingsdaycycle.h"
#include "llslurl.h"
#include "sldatausage.h"

#include <boost/regex.hpp>

#ifdef LL_WINDOWS
    #pragma warning(disable:4355)
#endif

const U32 DEFAULT_MAX_REGION_WIDE_PRIM_COUNT = 15000;

namespace
{
// Main-only fixed admission also bounds workers whose region was torn down
// while an HTTP cancellation is still retiring.
LLSeedCapabilities::WorkerTable sSeedWorkers;
U64 sSeedRequestSerial = 0;
U64 next_seed_serial()
{
    if (++sSeedRequestSerial == 0) ++sSeedRequestSerial;
    return sSeedRequestSerial;
}
} // anonymous namespace

bool LLViewerRegion::sVOCacheCullingEnabled = false;
U32 LLViewerRegion::sVramReingests = 0;
U32 LLViewerRegion::sVramReingestsFast = 0;
S32  LLViewerRegion::sLastCameraUpdated = 0;
S32  LLViewerRegion::sNewObjectCreationThrottle = -1;
LLViewerRegion::vocache_entry_map_t LLViewerRegion::sRegionCacheCleanup;

typedef std::map<std::string, std::string> CapabilityMap;

static void log_capabilities(const CapabilityMap &capmap);

namespace
{

void newRegionEntry(LLViewerRegion& region)
{
    LL_INFOS("LLViewerRegion") << "Entering region [" << region.getName() << "]" << LL_ENDL;
    gDebugInfo["CurrentRegion"] = region.getName();
    LLAppViewer::instance()->writeDebugInfo();
}

} // anonymous namespace

// support for secondlife:///app/region/{REGION} SLapps
// N.B. this is defined to work exactly like the classic secondlife://{REGION}
// However, the later syntax cannot support spaces in the region name because
// spaces (and %20 chars) are illegal in the hostname of an http URL. Some
// browsers let you get away with this, but some do not (such as Qt's Webkit).
// Hence we introduced the newer secondlife:///app/region alternative.
class LLRegionHandler : public LLCommandHandler
{
public:
    // requests will be throttled from a non-trusted browser
    LLRegionHandler() : LLCommandHandler("region", UNTRUSTED_THROTTLE) {}

    bool handle(const LLSD& params, const LLSD& query_map, const std::string& grid, LLMediaCtrl* web)
    {
        // make sure that we at least have a region name
        auto num_params = params.size();
        if (num_params < 1)
        {
            return false;
        }

        // build a secondlife://{PLACE} SLurl from this SLapp
        std::string url = "secondlife://";
        if (!grid.empty())
        {
            url += grid + "/secondlife/";
        }
        static const boost::regex name_rx("[A-Za-z0-9()_%]+");
        boost::regex coord_rx("[0-9]+");
        for (size_t i = 0; i < num_params; i++)
        {
            if (i > 0)
            {
                url += "/";
            }
            if (!boost::regex_match(params[i].asString(), i > 0 ? coord_rx : name_rx))
            {
                return false;
            }

            url += params[i].asString();
        }

        // Process the SLapp as if it was a secondlife://{PLACE} SLurl
        LLURLDispatcher::dispatch(url, LLCommandHandler::NAV_TYPE_CLICKED, web, true);
        return true;
    }

};
LLRegionHandler gRegionHandler;


class LLViewerRegionImpl
{
public:
    LLViewerRegionImpl(LLViewerRegion * region, LLHost const & host):
        mHost(host),
        mCompositionp(NULL),
        mEventPoll(NULL),
        mHttpResponderID(0),
        mLastCameraUpdate(0),
        mLastCameraOrigin(),
        mVOCachePartition(NULL),
        mLandp(NULL)
    {}

    static void buildCapabilityNames(LLSD& capabilityNames);

    // The surfaces and other layers
    LLSurface*  mLandp;

    // Region geometry data
    LLVector3d  mOriginGlobal;  // Location of southwest corner of region (meters)
    LLVector3d  mCenterGlobal;  // Location of center in world space (meters)
    LLHost      mHost;

    // The unique ID for this region.
    LLUUID mRegionID;

    // region/estate owner - usually null.
    LLUUID mOwnerID;

    // Network statistics for the region's circuit...
    LLTimer mLastNetUpdate;

    // Misc
    LLVLComposition *mCompositionp;     // Composition layer for the surface

    LLVOCacheEntry::vocache_entry_map_t   mCacheMap; //all cached entries
    LLVOCacheEntry::vocache_entry_set_t   mActiveSet; //all active entries;
    LLVOCacheEntry::vocache_entry_set_t   mWaitingSet; //entries waiting for LLDrawable to be generated.
    LLVOCachePartition*                   mVOCachePartition = nullptr; //the object cache's grid cull (owned)
    LLVOCacheEntry::vocache_entry_set_t   mVisibleEntries; //must-be-created visible entries wait for objects creation.
    // Transient: the visible entries waiting for object creation, sorted by priority as
    // createVisibleObjects consumes them (#321). Rebuilt per frame; high-water buffer, at
    // most the region's entry count.
    std::vector<LLVOCacheEntry*>          mWaitingList;
    // #479 grid cull output: root entries selected since the last idleUpdate,
    // de-duplicated by mGridVisibleGen (LLVOCacheEntry::mGridListGen). High-water buffer,
    // at most the grid's size.
    std::vector<LLVOCacheEntry*>          mGridVisibleEntries;
    U32                                   mGridVisibleGen = 1;
    std::set<U32>                          mNonCacheableCreatedList; //list of local ids of all non-cacheable objects
    // #533 linkset hand-off check (LLViewerRegion::checkLinksetHandoff): when the next check
    // runs (0 = cache not loaded yet), and the cached children it re-queued with the time
    // (pruned after 5 min, at most HANDOFF_MAX_TRACKED ids).
    F64                                    mHandoffNextCheck = 0.0;
    std::map<U32, F64>                     mHandoffHealed;
    LLVOCacheEntry::vocache_gltf_overrides_map_t mGLTFOverridesLLSD; // for materials

    // (#312) The object cache load in flight (LLViewerRegion::loadObjectCache).
    U64     mCacheLoadToken = 0;
    U32     mHandshakeRepliesOwed = 0;
    LLHost  mHandshakeReplyHost;

    // time?
    // LRU info?

    // Cache ID is unique per-region, across renames, moving locations,
    // etc.
    LLUUID mCacheID;

    CapabilityMap mCapabilities;

    LLEventPoll* mEventPoll;

    S32 mHttpResponderID;
    LLSeedCapabilities::Client mSeedClient;
    LLCoreHttpUtil::HttpCoroutineAdapter::wptr_t mSeedAdapter;
    std::string mSeedEventURL;
    std::array<char, LLSeedCapabilities::MAX_URL_BYTES> mSeedURL{};
    size_t mSeedURLSize = 0;
    bool mSeedErrorLogged = false;
    U64 mFeatureWorkerSerial = 0;
    U64 mFeatureNextDue = 0;
    unsigned mFeatureStartFailures = 0;
    bool mFeaturePending = false;

    LLVector3   mLastCameraOrigin;
    U32         mLastCameraUpdate;

    static LLViewerRegion* seedRegion(U64 handle, U64 serial, U64 generation);
    static void requestBaseCapabilitiesCoro(U64 regionHandle, U64 serial, U64 generation);
    static LLViewerRegion* featureRegion(U64 handle, U64 serial, U64 generation);
    static void requestSimulatorFeatureCoro(std::string url, U64 handle, U64 serial, U64 generation);
};

namespace
{
// The table lease is released even if the region/world no longer exists.
class SeedRequestScope
{
public:
    SeedRequestScope(U64 handle, U64 serial, bool feature = false)
        : mHandle(handle), mSerial(serial), mFeature(feature) {}
    ~SeedRequestScope()
    {
        sSeedWorkers.release(mSerial);
        if (!LLWorld::instanceExists()) return;
        if (auto region = LLWorld::getInstance()->getRegionFromHandle(mHandle))
        {
            auto impl = region->getRegionImplNC();
            if (mFeature)
            {
                if (impl->mFeatureWorkerSerial == mSerial) impl->mFeatureWorkerSerial = 0;
            }
            else impl->mSeedClient.releaseWorker(mSerial);
        }
    }
private:
    U64 mHandle, mSerial;
    bool mFeature;
};
} // anonymous namespace

LLViewerRegion* LLViewerRegionImpl::seedRegion(U64 handle, U64 serial, U64 generation)
{
    if (!LLWorld::instanceExists()) return nullptr;
    auto region = LLWorld::getInstance()->getRegionFromHandle(handle);
    if (!region || region->mDead || !region->mImpl->mSeedClient.live() || region->mImpl->mSeedClient.stopped() ||
        !region->mImpl->mSeedClient.ownsWorker(serial) ||
        region->mImpl->mSeedClient.generation() != generation) return nullptr;
    return region;
}

void LLViewerRegionImpl::requestBaseCapabilitiesCoro(U64 handle, U64 serial, U64 generation)
{
    using namespace LLSeedCapabilities;
    SeedRequestScope scope(handle, serial);
    unsigned allocationFailures = 0;
    try
    {
        while (true)
        {
            auto region = seedRegion(handle, serial, generation);
            if (!region) return;
            auto& client = region->mImpl->mSeedClient;
            if (LLApp::isExiting() || gDisconnected || STATE_WORLD_INIT > LLStartUp::getStartupState())
            {
                client.stop();
                return;
            }
            auto now = LLNetworkMetrics::nowUsec();
            if (!client.pending()) return;
            if (!client.due(now))
            {
                if (client.stopped()) { region->setCapabilitiesError(); return; }
                const auto wait = client.nextDue() - now;
                region = nullptr;
                llcoro::suspendUntilTimeout(F32(wait) / 1'000'000.f);
                continue;
            }
            auto ticket = client.begin(now, gAgent.getRegion() == region);
            if (!ticket) return;
            LLSD names, result;
            bool mayBeSubmitted = false;
            try
            {
                const std::string url(region->mImpl->mSeedURL.data(), region->mImpl->mSeedURLSize);
                if (client.attempts() == 1 && ticket.critical) newRegionEntry(*region);
                if (ticket.shape == Shape::Full) buildCapabilityNames(names);
                else for (auto name : CHILD_CAPS) names.append(std::string(name));
                if (url.empty() || url.size() > MAX_URL_BYTES || names.size() > MAX_CAPS)
                {
                    client.finish(ticket, Result::Fatal, now);
                    region->setCapabilitiesError();
                    return;
                }
                const auto policy = LLAppViewer::instance()->getAppCoreHttp().getPolicy(LLAppCoreHttp::AP_CAPS);
                auto adapter = std::make_shared<LLCoreHttpUtil::HttpCoroutineAdapter>("SeedCapabilities", policy);
                auto request = std::make_shared<LLCore::HttpRequest>();
                auto options = std::make_shared<LLCore::HttpOptions>();
                options->setRetries(0); // one owner: this explicit read-like seed loop
                options->setTimeout(ticket.timeoutSec);
                options->setPriority(ticket.critical ? LLCore::HttpOptions::Priority::Critical : LLCore::HttpOptions::Priority::Normal);
                region->mImpl->mSeedAdapter = adapter;
                ++region->mImpl->mHttpResponderID;
                LL_INFOS("Capabilities") << "Seed request shape=" << (ticket.shape == Shape::Full ? "full" : "child")
                    << " host=" << LLSafeLog::host(url) << " attempt=" << client.attempts() << LL_ENDL;
                region = nullptr;
                mayBeSubmitted = true;
                result = adapter->postAndSuspend(request, url, names, options);
            }
            catch (const std::bad_alloc&)
            {
                region = seedRegion(handle, serial, generation);
                if (!region) return;
                const bool retry = !mayBeSubmitted && ++allocationFailures < MAX_START_FAILURES;
                const auto done = region->mImpl->mSeedClient.finish(ticket, retry ? Result::Retry : Result::Fatal,
                                                                  LLNetworkMetrics::nowUsec());
                if (done == Completion::Stopped)
                {
                    region->setCapabilitiesError();
                    LL_WARNS("Capabilities") << "Seed allocation failure; submitted=" << mayBeSubmitted << "; no uncertain request replay" << LL_ENDL;
                    return;
                }
                continue;
            }
            region = seedRegion(handle, serial, generation);
            if (!region) return;
            auto& current = region->mImpl->mSeedClient;
            now = LLNetworkMetrics::nowUsec();
            const auto status = LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(result["http_result"]);
            if (status.getType() == LLCore::HttpStatus::LLCORE && status.getStatus() == LLCore::HE_BAD_ALLOC)
            {
                current.finish(ticket, Result::Fatal, now);
                region->setCapabilitiesError();
                LL_WARNS("Capabilities") << "Seed completion allocation failure; uncertain submission is not replayed" << LL_ENDL;
                return;
            }
            if (current.upgradePending(ticket))
            {
                current.finish(ticket, Result::Success, now); // discard short result before any publication
                continue;
            }
            const bool mapOkay = result.isMap() && !result.has("error");
            Result outcome = Result::Retry;
            if (status)
            {
                outcome = validateGrant(ticket.shape, mapOkay, result.size() ? result.size() - 1 : 0,
                    [&](std::string_view name)
                    {
                        const auto& value = result[std::string(name)];
                        return value.isString() && !value.asStringRef().empty() && value.asStringRef().size() <= MAX_URL_BYTES;
                    });
            }
            else if (ticket.shape == Shape::Child &&
                     (status.getType() == 400 || status.getType() == 405 || status.getType() == 422 || status.getType() == 501))
                outcome = Result::SubsetUnsupported;
            if (outcome != Result::Success)
            {
                const auto done = current.finish(ticket, outcome, now);
                if (done == Completion::Stopped) { region->setCapabilitiesError(); return; }
                continue;
            }

            // Retry only retained response publication, never the seed POST, when
            // a local map/poll allocation fails. Every suspension rechecks identity.
            bool published = false;
            for (unsigned attempt = 0; attempt < MAX_START_FAILURES; ++attempt)
            {
                region = seedRegion(handle, serial, generation);
                if (!region) return;
                if (region->mImpl->mSeedClient.upgradePending(ticket)) break;
                try
                {
                    region->stageSeedCapabilities(result, names);
                    std::string eventURL = region->mImpl->mCapabilities.at("EventQueueGet");
                    if (!region->mImpl->mEventPoll || region->mImpl->mSeedEventURL != eventURL)
                    {
                        delete region->mImpl->mEventPoll;
                        region->mImpl->mEventPoll = nullptr;
                        const auto host = region->getHost();
                        region = nullptr;
                        auto poll = std::make_unique<LLEventPoll>(eventURL, host);
                        region = seedRegion(handle, serial, generation);
                        if (!region) return;
                        region->mImpl->mEventPoll = poll.release();
                        region->mImpl->mSeedEventURL.swap(eventURL);
                    }
                    // Allocate notification storage before committing readiness.
                    // A failed allocation retries this retained grant, not HTTP.
                    LLViewerRegion::caps_received_signal_t ready;
                    LLCrossingTrace::regionEvent("caps_received " + LLCrossingTrace::regionLabel(region));
                    const auto done = region->mImpl->mSeedClient.finish(ticket, Result::Success, LLNetworkMetrics::nowUsec());
                    if (done == Completion::Publish)
                    {
                        ready.swap(region->mCapabilitiesReceivedSignal);
                        // Signal once. New listeners registered during callbacks
                        // remain in the region for the later full upgrade.
                        published = true;
                        region->publishSeedReady(ready);
                        region = seedRegion(handle, serial, generation);
                        if (region)
                        {
                            region->requestSimulatorFeatures(); // non-yielding marker
                            region->launchSimulatorFeatures(); // caller owns only stable IDs
                        }
                    }
                    break;
                }
                catch (const std::bad_alloc&)
                {
                    if (published)
                    {
                        LL_WARNS("Capabilities") << "Seed ready listener allocation failed; notification not replayed" << LL_ENDL;
                        return;
                    }
                    region = seedRegion(handle, serial, generation);
                    if (!region) return;
                    if (attempt + 1 == MAX_START_FAILURES)
                    {
                        region->mImpl->mSeedClient.finish(ticket, Result::Fatal, LLNetworkMetrics::nowUsec());
                        region->setCapabilitiesError();
                        LL_WARNS("Capabilities") << "Seed grant publication allocation exhausted" << LL_ENDL;
                        return;
                    }
                    region = nullptr;
                    llcoro::suspendUntilTimeout(.25f);
                }
            }
            region = seedRegion(handle, serial, generation);
            if (!region) return;
            if (region->mImpl->mSeedClient.pending() && region->mImpl->mSeedClient.wantedFull() &&
                !region->mImpl->mSeedClient.inFlight()) continue;
            if (region->mImpl->mSeedClient.upgradePending(ticket))
            {
                region->mImpl->mSeedClient.finish(ticket, Result::Success, LLNetworkMetrics::nowUsec());
                continue;
            }
            return;
        }
    }
    catch (const LLCoros::Stop&)
    {
        if (auto region = seedRegion(handle, serial, generation)) region->mImpl->mSeedClient.stop();
        throw;
    }
    catch (const std::bad_alloc&)
    {
        if (auto region = seedRegion(handle, serial, generation))
        {
            region->mImpl->mSeedClient.stop();
            region->setCapabilitiesError();
        }
        try { LL_WARNS("Capabilities") << "Seed completion allocation failed; no uncertain request replay" << LL_ENDL; }
        catch (const std::bad_alloc&) {}
    }
}

LLViewerRegion* LLViewerRegionImpl::featureRegion(U64 handle, U64 serial, U64 generation)
{
    if (!LLWorld::instanceExists()) return nullptr;
    auto region = LLWorld::getInstance()->getRegionFromHandle(handle);
    if (!region || region->mDead || !region->mImpl->mSeedClient.live() ||
        region->mImpl->mSeedClient.generation() != generation || region->mImpl->mFeatureWorkerSerial != serial)
        return nullptr;
    return region;
}

void LLViewerRegionImpl::requestSimulatorFeatureCoro(std::string url, U64 handle, U64 serial, U64 generation)
{
    SeedRequestScope scope(handle, serial, true);
    bool publicationEntered = false;
    try
    {
        // One HTTP budget across all allocation retries. Retain a received
        // result when only local status/preparation allocation failed.
        const auto deadline = LLSeedCapabilities::after(LLNetworkMetrics::nowUsec(), LLSeedCapabilities::BUDGET_USEC);
        std::shared_ptr<LLCoreHttpUtil::HttpCoroutineAdapter> adapter;
        std::shared_ptr<LLCore::HttpRequest> request;
        std::shared_ptr<LLCore::HttpOptions> options;
        LLSD result;
        bool retained = false;
        unsigned attempts = 0, allocationFailures = 0;
        while (true)
        {
            auto region = featureRegion(handle, serial, generation);
            if (!region || LLApp::isExiting() || gDisconnected || gDoDisconnect ||
                LLNetworkMetrics::nowUsec() >= deadline) break;
            try
            {
                if (region->getCapability("SimulatorFeatures") != url) break;
                if (!adapter) adapter = std::make_shared<LLCoreHttpUtil::HttpCoroutineAdapter>(
                    "SimulatorFeatures", LLCore::HttpRequest::DEFAULT_POLICY_ID);
                if (!request) request = std::make_shared<LLCore::HttpRequest>();
                if (!options)
                {
                    options = std::make_shared<LLCore::HttpOptions>();
                    options->setRetries(0);
                    options->setTimeout(LLSeedCapabilities::ATTEMPT_TIMEOUT_SEC);
                }
                if (!retained)
                {
                    if (attempts == LLSeedCapabilities::MAX_START_FAILURES) break;
                    ++attempts;
                    region = nullptr;
                    result = adapter->getAndSuspend(request, url, options);
                    retained = true;
                }
                region = featureRegion(handle, serial, generation);
                if (!region || LLApp::isExiting() || gDisconnected || gDoDisconnect ||
                    LLNetworkMetrics::nowUsec() >= deadline || region->getCapability("SimulatorFeatures") != url) break;
                const auto status = LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(result["http_result"]);
                if (!status || !result.isMap())
                {
                    retained = false;
                    if (attempts == LLSeedCapabilities::MAX_START_FAILURES) break;
                    region = nullptr;
                    llcoro::suspendUntilTimeout(.25f * F32(attempts));
                    continue;
                }
                region->mImpl->mFeaturePending = false;
                // Set BEFORE entry: partial preparation/observers may have
                // effects. An exception from this call never repeats it.
                publicationEntered = true;
                region->setSimulatorFeatures(result);
                return;
            }
            catch (const std::bad_alloc&)
            {
                if (publicationEntered || ++allocationFailures >= LLSeedCapabilities::MAX_START_FAILURES)
                {
                    if (auto current = featureRegion(handle, serial, generation)) current->mImpl->mFeaturePending = false;
                    try { LL_WARNS("SimulatorFeatures") << "SimulatorFeatures allocation exhausted; publication_entered="
                        << publicationEntered << LL_ENDL; }
                    catch (const std::bad_alloc&) {}
                    return;
                }
                region = nullptr;
                llcoro::suspendUntilTimeout(.25f);
            }
        }
        if (auto region = featureRegion(handle, serial, generation)) region->mImpl->mFeaturePending = false;
        LL_WARNS("SimulatorFeatures") << "SimulatorFeatures read budget exhausted or generation retired" << LL_ENDL;
    }
    catch (const LLCoros::Stop&)
    {
        if (auto region = featureRegion(handle, serial, generation)) region->mImpl->mFeaturePending = false;
        throw;
    }
    catch (const std::bad_alloc&)
    {
        if (auto region = featureRegion(handle, serial, generation)) region->mImpl->mFeaturePending = false;
        try { LL_WARNS("SimulatorFeatures") << "SimulatorFeatures completion allocation failed; publication not replayed" << LL_ENDL; }
        catch (const std::bad_alloc&) {}
    }
}


LLViewerRegion::LLViewerRegion(const U64 &handle,
                               const LLHost &host,
                               const U32 grids_per_region_edge,
                               const U32 grids_per_patch_edge,
                               const F32 region_width_meters)
:   mImpl(new LLViewerRegionImpl(this, host)),
    mHandle(handle),
    mTimeDilation(1.0f),
    mName(""),
    mZoning(""),
    mIsEstateManager(false),
    mRegionFlags( REGION_FLAGS_DEFAULT ),
    mRegionProtocols( 0 ),
    mSimAccess( SIM_ACCESS_MIN ),
    mBillableFactor(1.0),
    mMaxTasks(DEFAULT_MAX_REGION_WIDE_PRIM_COUNT),
    mCentralBakeVersion(1),
    mClassID(0),
    mCPURatio(0),
    mColoName("unknown"),
    mProductSKU("unknown"),
    mProductName("unknown"),
    mViewerAssetUrl(""),
    mCacheLoaded(false),
    mCacheLoadPending(false),
    mCacheDirty(false),
    mReleaseNotesRequested(false),
    mCapabilitiesState(CAPABILITIES_STATE_INIT),
    mSimulatorFeaturesReceived(false),
    mBitsReceived(0.f),
    mPacketsReceived(0.f),
    mDead(false),
    mPaused(false),
    mRegionCacheHitCount(0),
    mRegionCacheMissCount(0),
    mInterestListMode(IL_MODE_DEFAULT)
{
    mWidth = region_width_meters;
    mCreatedAt = LLFrameTimer::getElapsedSeconds();   // #850
    mImpl->mOriginGlobal = from_region_handle(handle);
    updateRenderMatrix();

    mImpl->mLandp = new LLSurface('l', NULL);

    // Create the composition layer for the surface
    mImpl->mCompositionp =
        new LLVLComposition(mImpl->mLandp,
                            grids_per_region_edge,
                            region_width_meters / grids_per_region_edge);
    mImpl->mCompositionp->setSurface(mImpl->mLandp);

    // Create the surfaces
    mImpl->mLandp->setRegion(this);
    mImpl->mLandp->create(grids_per_region_edge,
                    grids_per_patch_edge,
                    mImpl->mOriginGlobal,
                    mWidth);

    mParcelOverlay = new LLViewerParcelOverlay(this, region_width_meters);

    setOriginGlobal(from_region_handle(handle));
    calculateCenterGlobal();

    // Create the object lists
    initStats();

    //the object cache's selection (#479 grid); the region keeps no object octrees (#480)
    mImpl->mVOCachePartition = new LLVOCachePartition(this);

    setCapabilitiesReceivedCallback(boost::bind(&LLAvatarRenderInfoAccountant::scanNewRegion, _1));
}


void LLViewerRegion::initStats()
{
    mImpl->mLastNetUpdate.reset();
    mPacketsIn = 0;
    mBitsIn = (U32Bits)0;
    mLastBitsIn = (U32Bits)0;
    mLastPacketsIn = 0;
    mPacketsOut = 0;
    mLastPacketsOut = 0;
    mPacketsLost = 0;
    mLastPacketsLost = 0;
    mPingDelay = (U32Seconds)0;
    mAlive = false;                 // can become false if circuit disconnects
}

static LLTrace::BlockTimerStatHandle FTM_CLEANUP_REGION_OBJECTS("Cleanup Region Objects");
static LLTrace::BlockTimerStatHandle FTM_SAVE_REGION_CACHE("Save Region Cache");

LLViewerRegion::~LLViewerRegion()
{
    LL_PROFILE_ZONE_SCOPED;
    LLCrossingTrace::RegionTimed crossing_evt("destroy", this);   // #568
    mDead = true;
    mImpl->mSeedClient.retire();
    cancelSeedCapabilities();
    mImpl->mActiveSet.clear();
    mImpl->mVisibleEntries.clear();
    mImpl->mGridVisibleEntries.clear();
    mImpl->mWaitingSet.clear();

    gVLManager.cleanupData(this);
    // Can't do this on destruction, because the neighbor pointers might be invalid.
    // This should be reference counted...
    disconnectAllNeighbors();
    LLViewerPartSim::getInstance()->cleanupRegion(this);

    {
        LL_RECORD_BLOCK_TIME(FTM_CLEANUP_REGION_OBJECTS);
        const double crossing_t0 = LLCrossingTrace::nowMs();
        gObjectList.killObjects(this);
        crossing_evt.note("killObjects", LLCrossingTrace::nowMs() - crossing_t0);
    }

    delete mImpl->mCompositionp;
    delete mParcelOverlay;
    delete mImpl->mLandp;
    delete mImpl->mEventPoll;
#if 0
    LLHTTPSender::clearSender(mImpl->mHost);
#endif
    delete mImpl->mVOCachePartition;
    mImpl->mVOCachePartition = nullptr;

    if (!mCacheSavedForDestroy)   // (#568: the incremental teardown saved it already)
    {
        LL_RECORD_BLOCK_TIME(FTM_SAVE_REGION_CACHE);
        const double crossing_t0 = LLCrossingTrace::nowMs();
        saveObjectCache();
        crossing_evt.note("saveObjectCache", LLCrossingTrace::nowMs() - crossing_t0);
    }

    delete mImpl;
    mImpl = NULL;
}

void LLViewerRegion::stopEventPoll()
{
    mImpl->mSeedClient.retire();
    cancelSeedCapabilities();
    delete mImpl->mEventPoll;   // ~LLEventPoll -> stop(): cancels the poll coroutine
    mImpl->mEventPoll = NULL;
}

/*virtual*/
const LLHost&   LLViewerRegion::getHost() const
{
    return mImpl->mHost;
}

LLSurface & LLViewerRegion::getLand() const
{
    return *mImpl->mLandp;
}

const LLUUID& LLViewerRegion::getRegionID() const
{
    return mImpl->mRegionID;
}

void LLViewerRegion::setRegionID(const LLUUID& region_id)
{
    mImpl->mRegionID = region_id;
}

// (#312) Identifies one cache load, so a read that completes after its region is gone is
// dropped.
static U64 sNextCacheLoadToken = 0;

void LLViewerRegion::loadObjectCache(const LLHost& reply_host)
{
    LL_PROFILE_ZONE_SCOPED;
    if (mCacheLoadPending)
    {
        // A handshake resent while the read is in flight: answered when it lands.
        ++mImpl->mHandshakeRepliesOwed;
        mImpl->mHandshakeReplyHost = reply_host;
        return;
    }
    if (mCacheLoaded)
    {
        sendRegionHandshakeReply(reply_host);
        return;
    }

    mImpl->mHandoffNextCheck = LLFrameTimer::getElapsedSeconds() + 30.0;   // #533
    if (!LLVOCache::instanceExists())
    {
        mCacheLoaded = true;
        sendRegionHandshakeReply(reply_host);
        return;
    }

    // The cache files are read on the VO cache's I/O thread. The reply waits for them: its
    // flags tell the sim whether we hold a cache to probe, and the sim sends no objects
    // until it has the reply.
    mCacheLoadPending = true;
    mImpl->mHandshakeRepliesOwed = 1;
    mImpl->mHandshakeReplyHost = reply_host;
    const U64 token = ++sNextCacheLoadToken;
    mImpl->mCacheLoadToken = token;
    LLViewerRegion* self = this;
    LLVOCache::instance().readFromCacheAsync(mHandle, mImpl->mCacheID,
        [self, token](LLVOCacheReadResult& result)   // main thread
        {
            // (listed first: only then is self safe to dereference; the token then rules
            // out a new region at the same address)
            if (LLWorld::instanceExists() && LLWorld::getInstance()->isRegionListed(self)
                && self->mCacheLoadPending && self->mImpl->mCacheLoadToken == token)
            {
                self->onObjectCacheRead(result);
            }
        });
}

void LLViewerRegion::onObjectCacheRead(LLVOCacheReadResult& result)
{
    LL_PROFILE_ZONE_SCOPED;
    // #568: main-thread apply of the async read (disk time is logged by VOCache)
    LLCrossingTrace::RegionTimed crossing_evt("loadObjectCache(apply)", this);
    // Presume success.  If it fails, we don't want to try again.
    mCacheLoadPending = false;
    mCacheLoaded = true;

    if (LLVOCache::instanceExists())
    {
        // Without this a "corrupted" vocache persists until a cache clear or other rewrite. Mark as dirty hereif read fails to force a rewrite.
        mCacheDirty = !LLVOCache::instance().applyRead(mHandle, result, mImpl->mCacheMap, mImpl->mGLTFOverridesLLSD, this);

        if (mImpl->mCacheMap.empty())
        {
            mCacheDirty = true;
        }
        SLDataUsage::noteRegionCacheLoad(!mCacheDirty, (U32)mImpl->mCacheMap.size());   // #529
        crossing_evt.noteCount("entries", (U32)mImpl->mCacheMap.size());
    }

    const U32 replies = mImpl->mHandshakeRepliesOwed;
    mImpl->mHandshakeRepliesOwed = 0;
    for (U32 i = 0; i < replies; ++i)
    {
        sendRegionHandshakeReply(mImpl->mHandshakeReplyHost);
    }
}


void LLViewerRegion::saveObjectCache()
{
    if (!mCacheLoaded)
    {
        return;
    }

    if (mImpl->mCacheMap.empty())
    {
        return;
    }

    if(LLVOCache::instanceExists())
    {
        const F32 start_time_threshold = 600.0f; //seconds
        bool removal_enabled = sVOCacheCullingEnabled && (mRegionTimer.getElapsedTimeF32() > start_time_threshold); //allow to remove invalid objects from object cache file.

        LLVOCache & instance = LLVOCache::instance();

        instance.writeToCache(mHandle, mImpl->mCacheID, mImpl->mCacheMap, mCacheDirty, removal_enabled);
        instance.writeGenericExtrasToCache(mHandle, mImpl->mCacheID, mImpl->mGLTFOverridesLLSD, mCacheDirty, removal_enabled);
        mCacheDirty = false;
    }

    if (LLAppViewer::instance()->isQuitting())
    {
        mImpl->mCacheMap.clear();
    }
    else
    {
        // Map of LLVOCacheEntry takes time to release, store map for cleanup on idle
        sRegionCacheCleanup.insert(mImpl->mCacheMap.begin(), mImpl->mCacheMap.end());
        mImpl->mCacheMap.clear();
        // TODO - probably need to do the same for overrides cache
    }
}

void LLViewerRegion::sendMessage()
{
    gMessageSystem->sendMessage(mImpl->mHost);
}

void LLViewerRegion::sendReliableMessage()
{
    gMessageSystem->sendReliable(mImpl->mHost);
}

void LLViewerRegion::setWaterHeight(F32 water_level)
{
    mImpl->mLandp->setWaterHeight(water_level);
}

F32 LLViewerRegion::getWaterHeight() const
{
    return mImpl->mLandp->getWaterHeight();
}

bool LLViewerRegion::isVoiceEnabled() const
{
    return getRegionFlag(REGION_FLAGS_ALLOW_VOICE);
}

void LLViewerRegion::setRegionFlags(U64 flags)
{
    mRegionFlags = flags;
}


void LLViewerRegion::setOriginGlobal(const LLVector3d &origin_global)
{
    mImpl->mOriginGlobal = origin_global;
    mOriginAgentGen.store(0, std::memory_order_release);   // getPosAgentFromRegion cache
    updateRenderMatrix();
    mImpl->mLandp->setOriginGlobal(origin_global);
    mWind.setOriginGlobal(origin_global);
    calculateCenterGlobal();
}

void LLViewerRegion::updateRenderMatrix()
{
    mRenderMatrix.setTranslation(getOriginAgent());
}

void LLViewerRegion::setTimeDilation(F32 time_dilation)
{
    mTimeDilation = time_dilation;
}

const LLVector3d & LLViewerRegion::getOriginGlobal() const
{
    return mImpl->mOriginGlobal;
}

LLVector3 LLViewerRegion::getOriginAgent() const
{
    return gAgent.getPosAgentFromGlobal(mImpl->mOriginGlobal);
}

const LLVector3d & LLViewerRegion::getCenterGlobal() const
{
    return mImpl->mCenterGlobal;
}

LLVector3 LLViewerRegion::getCenterAgent() const
{
    return gAgent.getPosAgentFromGlobal(mImpl->mCenterGlobal);
}

void LLViewerRegion::setOwner(const LLUUID& owner_id)
{
    mImpl->mOwnerID = owner_id;
}

const LLUUID& LLViewerRegion::getOwner() const
{
    return mImpl->mOwnerID;
}

void LLViewerRegion::setRegionNameAndZone   (const std::string& name_zone)
{
    std::string::size_type pipe_pos = name_zone.find('|');
    auto length   = name_zone.size();
    if (pipe_pos != std::string::npos)
    {
        mName   = name_zone.substr(0, pipe_pos);
        mZoning = name_zone.substr(pipe_pos+1, length-(pipe_pos+1));
    }
    else
    {
        mName   = name_zone;
        mZoning = "";
    }

    LLStringUtil::stripNonprintable(mName);
    LLStringUtil::stripNonprintable(mZoning);
}

bool LLViewerRegion::canManageEstate() const
{
    return gAgent.isGodlike()
        || isEstateManager()
        || gAgent.getID() == getOwner();
}

const std::string LLViewerRegion::getSimAccessString() const
{
    return accessToString(mSimAccess);
}

std::string LLViewerRegion::getLocalizedSimProductName() const
{
    std::string localized_spn;
    return LLTrans::findString(localized_spn, mProductName) ? localized_spn : mProductName;
}

// static
std::string LLViewerRegion::regionFlagsToString(U64 flags)
{
    std::string result;

    if (flags & REGION_FLAGS_SANDBOX)
    {
        result += "Sandbox";
    }

    if (flags & REGION_FLAGS_ALLOW_DAMAGE)
    {
        result += " Not Safe";
    }

    return result;
}

// static
std::string LLViewerRegion::accessToString(U8 sim_access)
{
    switch(sim_access)
    {
    case SIM_ACCESS_PG:
        return LLTrans::getString("SIM_ACCESS_PG");

    case SIM_ACCESS_MATURE:
        return LLTrans::getString("SIM_ACCESS_MATURE");

    case SIM_ACCESS_ADULT:
        return LLTrans::getString("SIM_ACCESS_ADULT");

    case SIM_ACCESS_DOWN:
        return LLTrans::getString("SIM_ACCESS_DOWN");

    case SIM_ACCESS_MIN:
    default:
        return LLTrans::getString("SIM_ACCESS_MIN");
    }
}

// static
std::string LLViewerRegion::getAccessIcon(U8 sim_access)
{
    switch(sim_access)
    {
    case SIM_ACCESS_MATURE:
        return "Parcel_M_Dark";

    case SIM_ACCESS_ADULT:
        return "Parcel_R_Light";

    case SIM_ACCESS_PG:
        return "Parcel_PG_Light";

    case SIM_ACCESS_MIN:
    default:
        return "";
    }
}

// static
std::string LLViewerRegion::accessToShortString(U8 sim_access)
{
    switch(sim_access)      /* Flawfinder: ignore */
    {
    case SIM_ACCESS_PG:
        return "PG";

    case SIM_ACCESS_MATURE:
        return "M";

    case SIM_ACCESS_ADULT:
        return "A";

    case SIM_ACCESS_MIN:
    default:
        return "U";
    }
}

// static
U8 LLViewerRegion::shortStringToAccess(const std::string &sim_access)
{
    U8 accessValue;

    if (LLStringUtil::compareStrings(sim_access, "PG") == 0)
    {
        accessValue = SIM_ACCESS_PG;
    }
    else if (LLStringUtil::compareStrings(sim_access, "M") == 0)
    {
        accessValue = SIM_ACCESS_MATURE;
    }
    else if (LLStringUtil::compareStrings(sim_access, "A") == 0)
    {
        accessValue = SIM_ACCESS_ADULT;
    }
    else
    {
        accessValue = SIM_ACCESS_MIN;
    }

    return accessValue;
}

// static
void LLViewerRegion::processRegionInfo(LLMessageSystem* msg, void**)
{
    // send it to 'observers'
    // *TODO: switch the floaters to using LLRegionInfoModel
    LL_INFOS() << "Processing region info" << LL_ENDL;
    LLRegionInfoModel::instance().update(msg);
    LLFloaterGodTools::processRegionInfo(msg);
    LLFloaterRegionInfo::processRegionInfo(msg);
}

void LLViewerRegion::setCacheID(const LLUUID& id)
{
    mImpl->mCacheID = id;
}

void LLViewerRegion::renderPropertyLines()
{
    if (mParcelOverlay)
    {
        mParcelOverlay->renderPropertyLines();
    }
}

void LLViewerRegion::renderPropertyLinesOnMinimap(F32 scale_pixels_per_meter, const F32 *parcel_outline_color)
{
    if (mParcelOverlay)
    {
        mParcelOverlay->renderPropertyLinesOnMinimap(scale_pixels_per_meter, parcel_outline_color);
    }
}


// This gets called when the height field changes.
void LLViewerRegion::dirtyHeights()
{
    // Property lines need to be reconstructed when the land changes.
    if (mParcelOverlay)
    {
        mParcelOverlay->setDirty();
    }
}

void LLViewerRegion::dirtyAllPatches()
{
    getLand().dirtyAllPatches();
}

//physically delete the cache entry
void LLViewerRegion::killCacheEntry(LLVOCacheEntry* entry, bool for_rendering)
{
    if(!entry || !entry->isValid())
    {
        return;
    }

    if(for_rendering && !entry->isState(LLVOCacheEntry::ACTIVE))
    {
        addNewObject(entry); //force to add to rendering pipeline
    }

    //remove from active list and waiting list
    if(entry->isState(LLVOCacheEntry::ACTIVE))
    {
        mImpl->mActiveSet.erase(entry);
    }
    else
    {
        if(entry->isState(LLVOCacheEntry::WAITING))
        {
            mImpl->mWaitingSet.erase(entry);
        }

        //remove from mVOCachePartition
        removeFromVOCacheTree(entry);
    }

    //remove from the forced visible list
    mImpl->mVisibleEntries.erase(entry);

    //disconnect from parent if it is a child
    if(entry->getParentID() > 0)
    {
        LLVOCacheEntry* parent = getCacheEntry(entry->getParentID());
        if(parent)
        {
            parent->removeChild(entry);
        }
    }
    else if(entry->getNumOfChildren() > 0)//remove children from cache if has any
    {
        LLVOCacheEntry* child = entry->getChild();
        while(child != NULL)
        {
            killCacheEntry(child, for_rendering);
            child = entry->getChild();
        }
    }
    // Kill the assocaited overrides
    mImpl->mGLTFOverridesLLSD.erase(entry->getLocalID());
    //will remove it from the object cache, real deletion
    entry->setState(LLVOCacheEntry::INACTIVE);
    entry->removeSpatialEntry();
    entry->setValid(false);

}

//physically delete the cache entry
void LLViewerRegion::killCacheEntry(U32 local_id)
{
    killCacheEntry(getCacheEntry(local_id));
}

U32 LLViewerRegion::getNumOfActiveCachedObjects() const
{
    return static_cast<U32>(mImpl->mActiveSet.size());
}

void LLViewerRegion::addActiveCacheEntry(LLVOCacheEntry* entry)
{
    if(!entry || mDead)
    {
        return;
    }
    if(entry->isState(LLVOCacheEntry::ACTIVE))
    {
        return; //already inserted.
    }

    if(entry->isState(LLVOCacheEntry::WAITING))
    {
        mImpl->mWaitingSet.erase(entry);
    }

    entry->setState(LLVOCacheEntry::ACTIVE);
    entry->setVisible();

    llassert(entry->getEntry()->hasDrawable());
    mImpl->mActiveSet.insert(entry);
    LLVOCacheMetrics::onActivated(entry);   // #479 pop-in latency (clears the eligible stamp)

    // VRAM ladder far geometry (#405): a root the ladder unloaded is back (the camera came
    // near / the distance rose -- or a server update re-created it). Counted for the log;
    // "fast" = within 30 s of its kill (what kill / reload churn looks like).
    if (const F64 killed_at = entry->takeVramKillTime())
    {
        const F64 now = LLFrameTimer::getElapsedSeconds();
        ++sVramReingests;
        if (now - killed_at < 30.0) ++sVramReingestsFast;
    }
}

void LLViewerRegion::removeActiveCacheEntry(LLVOCacheEntry* entry, LLDrawable* drawablep)
{
    if(mDead || !entry || !entry->isValid())
    {
        return;
    }
    if(!entry->isState(LLVOCacheEntry::ACTIVE))
    {
        return; //not an active entry.
    }

    //shift to the local regional space from agent space
    if(drawablep != NULL && drawablep->getVObj().notNull())
    {
        const LLVector3& pos = drawablep->getVObj()->getPositionRegion();
        LLVector4a shift;
        shift.load3(pos.mV);
        shift.sub(entry->getPositionGroup());
        entry->shift(shift);
    }

    if(entry->getParentID() > 0) //is a child
    {
        LLVOCacheEntry* parent = getCacheEntry(entry->getParentID());
        if(parent)
        {
            parent->addChild(entry);
        }
        else //parent not in cache.
        {
            //this happens only when parent is not cacheable.
            addOrphanEntry(entry->getParentID(), entry->getLocalID());
        }
    }
    else //insert to vo cache tree.
    {
        entry->updateParentBoundingInfo();
        entry->saveBoundingSphere();
        addToVOCacheTree(entry);
    }

    mImpl->mVisibleEntries.erase(entry);
    mImpl->mActiveSet.erase(entry);
    mImpl->mWaitingSet.erase(entry);
    entry->setState(LLVOCacheEntry::INACTIVE);
}

void LLViewerRegion::addGridVisibleEntry(LLVOCacheEntry* entry)
{
    if (mDead || !entry)
    {
        return;
    }
    entry->mSelectedFrame = (U32)LLSpatialEntryData::getCurrentFrame();
    if (entry->mGridListGen == mImpl->mGridVisibleGen)
    {
        return;   // already listed since the last idleUpdate
    }
    entry->mGridListGen = mImpl->mGridVisibleGen;
    mImpl->mGridVisibleEntries.push_back(entry);
}

U32 LLViewerRegion::getNumOfGridVisibleEntries() const
{
    return mImpl ? static_cast<U32>(mImpl->mGridVisibleEntries.size()) : 0;
}

const std::set<LLVOCacheEntry*>& LLViewerRegion::getActiveCacheEntries() const
{
    return mImpl->mActiveSet;
}

// Empties the grid cull's entry list (#479); a new generation invalidates every entry's
// de-dup stamp at once.
static void clear_grid_visible_entries(std::vector<LLVOCacheEntry*>& entries, U32& gen)
{
    entries.clear();
    if (++gen == 0)
    {
        gen = 1;   // 0 is every entry's initial stamp
    }
}

void LLViewerRegion::addToVOCacheTree(LLVOCacheEntry* entry)
{
    if(!sVOCacheCullingEnabled)
    {
        return;
    }

    if(mDead || !entry || !entry->getEntry() || !entry->isValid())
    {
        return;
    }
    if(entry->getParentID() > 0)
    {
        return; //no child prim in cache octree.
    }

    if(entry->hasState(LLVOCacheEntry::IN_VO_TREE))
    {
        return; //already in the tree.
    }

    llassert(!entry->mGrid); //not in the cache grid.
    llassert(!entry->getEntry()->hasDrawable()); //not have drawables

    if(mImpl->mVOCachePartition->addEntry(entry))
    {
        entry->setState(LLVOCacheEntry::IN_VO_TREE);
    }
}

void LLViewerRegion::removeFromVOCacheTree(LLVOCacheEntry* entry)
{
    if(mDead || !entry || !entry->getEntry())
    {
        return;
    }

    if(!entry->hasState(LLVOCacheEntry::IN_VO_TREE))
    {
        return; //not in the tree.
    }
    entry->clearState(LLVOCacheEntry::IN_VO_TREE);

    mImpl->mVOCachePartition->removeEntry(entry);
}

//add child objects as visible entries
void LLViewerRegion::addVisibleChildCacheEntry(LLVOCacheEntry* parent, LLVOCacheEntry* child)
{
    if(mDead)
    {
        return;
    }

    if(parent && (!parent->isValid() || !parent->isState(LLVOCacheEntry::ACTIVE)))
    {
        return; //parent must be valid and in rendering pipeline
    }

    // #533: an IN_QUEUE child that is not in the visible queue was lost by a container hand-off
    // (e.g. parked back in its parent's list still IN_QUEUE): it is not in the pipeline, so
    // queue it again instead of dropping it -- getChild() above already took it off the list.
    if(child && child->isState(LLVOCacheEntry::IN_QUEUE) && !mImpl->mVisibleEntries.count(child)
       && child->getEntry() && !child->getEntry()->hasDrawable())
    {
        child->setState(LLVOCacheEntry::INACTIVE);
    }

    if(child && (!child->getEntry() || !child->isValid() || !child->isState(LLVOCacheEntry::INACTIVE)))
    {
        return; //child must be valid and not in the rendering pipeline
    }

    if(child)
    {
        child->setState(LLVOCacheEntry::IN_QUEUE);
        mImpl->mVisibleEntries.insert(child);
    }
    else if(parent && parent->getNumOfChildren() > 0) //add all children
    {
        child = parent->getChild();
        while(child != NULL)
        {
            addVisibleChildCacheEntry(NULL, child);
            child = parent->getChild();
        }
    }
}

S32 LLViewerRegion::loadCachedObjectNow(U32 local_id)
{
    if (mDead)
    {
        return -1;
    }
    LLVOCacheEntry* entry = getCacheEntry(local_id);
    if (entry && entry->getParentID() > 0)
    {
        // A child prim loads with its root (lldrawable.cpp queues the children).
        entry = getCacheEntry(entry->getParentID());
    }
    if (!entry || !entry->getEntry())
    {
        return -1;
    }
    if (!entry->isState(LLVOCacheEntry::INACTIVE))
    {
        return 0;   // queued, waiting for creation or created
    }
    // updateVisibleEntries forces every queued entry in (LARGE_SCENE_CONTRIBUTION).
    entry->setState(LLVOCacheEntry::IN_QUEUE);
    mImpl->mVisibleEntries.insert(entry);
    return 1;
}

void LLViewerRegion::updateVisibleEntries(F32 max_time)
{
    LL_PROFILE_ZONE_SCOPED;
    if(mDead)
    {
        return;
    }

    if(mImpl->mVisibleEntries.empty() && mImpl->mGridVisibleEntries.empty())
    {
        return;
    }

    if(!sNewObjectCreationThrottle)
    {
        return;
    }

    const F32 LARGE_SCENE_CONTRIBUTION = 1000.f; //a large number to force to load the object.
    // #479: the culling camera (the live world camera, or the frozen debug one).
    const LLVector3 camera_origin = LLCullCamera::getOrigin();
    const U32 cur_frame = LLSpatialEntryData::getCurrentFrame();
    bool needs_update = ((cur_frame - mImpl->mLastCameraUpdate) > 5) && ((camera_origin - mImpl->mLastCameraOrigin).lengthSquared() > 10.f);
    U32 last_update = mImpl->mLastCameraUpdate;
    LLVector4a local_origin;
    local_origin.load3((camera_origin - getOriginAgent()).mV);

    //process visible entries
    for(LLVOCacheEntry::vocache_entry_set_t::iterator iter = mImpl->mVisibleEntries.begin(); iter != mImpl->mVisibleEntries.end();)
    {
        LLVOCacheEntry* vo_entry = *iter;

        if(vo_entry->isValid() && vo_entry->getState() < LLVOCacheEntry::WAITING)
        {
            //set a large number to force to load this object.
            vo_entry->setSceneContribution(LARGE_SCENE_CONTRIBUTION);

            mImpl->mWaitingList.push_back(vo_entry);
            ++iter;
        }
        else
        {
            LLVOCacheEntry::vocache_entry_set_t::iterator next_iter = iter;
            ++next_iter;
            mImpl->mVisibleEntries.erase(iter);
            iter = next_iter;
        }
    }

    //
    //process the entries the grid cull selected (#479)
    //
    //object projected area threshold
    F32 projection_threshold = LLVOCacheEntry::getSquaredPixelThreshold(mImpl->mVOCachePartition->isFrontCull());
    F32 dist_threshold = mImpl->mVOCachePartition->isFrontCull() ? gAgentCamera.mDrawDistance : LLVOCacheEntry::sRearFarRadius;
    // VRAM ladder far geometry (#405): roots killed for distance stay out until the kill
    // test itself no longer holds (LLVOCacheEntry::setVramHold).
    static LLCachedControl<F32> s_far_setting(gSavedSettings, "RenderFarClip", 128.f);
    const bool distance_restored = gAgentCamera.mDrawDistance >= (F32)s_far_setting - 1.f;
    const LLVector3 camera_region = camera_origin - getOriginAgent();
    // Look-ahead priority (#479, off by default): an entry within draw
    // distance ranks by the larger of its contribution from the camera and from the
    // point the camera reaches shortly (entries beyond draw distance stay at 0).
    const bool look_ahead = LLVOCacheLookAhead::isActive();
    LLVector4a ahead_origin;
    ahead_origin.load3((LLVOCacheLookAhead::getPointAgent() - getOriginAgent()).mV);

    // The per-root rule (unchanged from LL's visible-group loop): roots only,
    // valid, the VRAM hold, the scene contribution (with the camera-move update rule),
    // and the pixel threshold for the waiting list.
    auto consider_entry = [&](LLVOCacheEntry* vo_entry)
    {
        if(vo_entry->getParentID() > 0) //is a child
        {
            //child visibility depends on its parent.
            return;
        }
        if(!vo_entry->isValid())
        {
            return; //skip invalid entry.
        }

        if (vo_entry->isVramHeld())
        {
            if (!vo_entry->releaseVramHold(camera_region, gAgentCamera.mDrawDistance, distance_restored))
            {
                return;
            }
            // Released: a fresh contribution (the cached one may predate the kill).
            vo_entry->calcSceneContribution(local_origin, true, last_update, dist_threshold);
        }
        else
        {
            vo_entry->calcSceneContribution(local_origin, needs_update, last_update, dist_threshold);
        }
        if (look_ahead && vo_entry->getSceneContribution() > 0.f)
        {
            const F32 ahead = vo_entry->sceneContributionFrom(ahead_origin, dist_threshold);
            if (ahead > vo_entry->getSceneContribution())
            {
                vo_entry->setSceneContribution(ahead);
            }
        }
        if(vo_entry->getSceneContribution() > projection_threshold)
        {
            mImpl->mWaitingList.push_back(vo_entry);
        }
    };

    // An entry that left the cache since it was selected (instantiated, killed) is no
    // longer IN_VO_TREE.
    for (LLVOCacheEntry* vo_entry : mImpl->mGridVisibleEntries)
    {
        if (vo_entry->hasState(LLVOCacheEntry::IN_VO_TREE))
        {
            consider_entry(vo_entry);
        }
    }

    if(needs_update)
    {
        mImpl->mLastCameraOrigin = camera_origin;
        mImpl->mLastCameraUpdate = cur_frame;
    }

    return;
}

void LLViewerRegion::createVisibleObjects(F32 max_time)
{
    LL_PROFILE_ZONE_SCOPED;
    if(mDead)
    {
        return;
    }
    if(mImpl->mWaitingList.empty())
    {
        mImpl->mVOCachePartition->setCullHistory(false);
        return;
    }

    // #485: the time budget always applies (checked every few creations), and
    // NewObjectCreationThrottle (> 0) is a per-frame COUNT CAP on top of it. It used to be
    // a minimum: at least `throttle` objects before the first time check (#322), so a
    // throttle of 200 forced 200 creations whatever they cost, and a disabled throttle
    // (-1 setting, or -2 for 2 s after the teleport screen lifts) came with LL's 1 s
    // budget from updateRegions -- 230-450 ms LL_updateRegions frames after a teleport.
    // At least TIME_CHECK_INTERVAL objects per call, so creation never stalls.
    constexpr U32 TIME_CHECK_INTERVAL = 8;
    const U32 count_cap = sNewObjectCreationThrottle > 0 ? (U32)sNewObjectCreationThrottle : 0u;
    bool has_new_obj = false;
    U32 created = 0;
    LLTimer update_timer;
    // (#321) Sorted a chunk at a time, as far as the loop gets: it usually stops on the
    // throttle/time budget long before the end. An entry can be queued twice (a forced
    // child that is also a grid pick); equal entries sort adjacent, so skip repeats.
    constexpr size_t SORT_CHUNK = 256;
    std::vector<LLVOCacheEntry*>& waiting = mImpl->mWaitingList;
    const LLVOCacheEntry::CompareVOCacheEntry by_priority{};
    size_t sorted_end = 0;
    LLVOCacheEntry* prev_entry = nullptr;
    for (size_t i = 0; i < waiting.size(); ++i)
    {
        if (i == sorted_end)
        {
            sorted_end = llmin(waiting.size(), i + SORT_CHUNK);
            if (sorted_end == waiting.size())
            {
                std::sort(waiting.begin() + i, waiting.end(), by_priority);
            }
            else
            {
                std::partial_sort(waiting.begin() + i, waiting.begin() + sorted_end, waiting.end(), by_priority);
            }
        }
        LLVOCacheEntry* vo_entry = waiting[i];
        if (vo_entry == prev_entry)
        {
            continue;
        }
        prev_entry = vo_entry;

        if(vo_entry->getState() < LLVOCacheEntry::WAITING)
        {
            if (addNewObject(vo_entry))
            {
                LLVOCacheMetrics::onCreatedFromCache();   // #479 objects instantiated / s
            }
            has_new_obj = true;
            ++created;
            if (count_cap > 0 && created >= count_cap)
            {
                break;
            }
            if ((created % TIME_CHECK_INTERVAL) == 0
                && update_timer.getElapsedTimeF32() > max_time)
            {
                break;
            }
        }
    }
    LLVKHitch::count("rgnObjsCreated", created);

    mImpl->mVOCachePartition->setCullHistory(has_new_obj);

    return;
}

void LLViewerRegion::clearCachedVisibleObjects()
{
    mImpl->mWaitingList.clear();
    clear_grid_visible_entries(mImpl->mGridVisibleEntries, mImpl->mGridVisibleGen);

    mPaused = true;

    //clean visible entries
    for(LLVOCacheEntry::vocache_entry_set_t::iterator iter = mImpl->mVisibleEntries.begin(); iter != mImpl->mVisibleEntries.end();)
    {
        LLVOCacheEntry* entry = *iter;
        LLVOCacheEntry* parent = getCacheEntry(entry->getParentID());

        if(!entry->getParentID() || parent) //no child or parent is cache-able
        {
            if(parent) //has a cache-able parent
            {
                // #533: parked back in the parent's list, it is no longer queued; leaving it
                // IN_QUEUE made the parent's next load (addVisibleChildCacheEntry) drop it.
                entry->setState(LLVOCacheEntry::INACTIVE);
                parent->addChild(entry);
            }

            LLVOCacheEntry::vocache_entry_set_t::iterator next_iter = iter;
            ++next_iter;
            mImpl->mVisibleEntries.erase(iter);
            iter = next_iter;
        }
        else //parent is not cache-able, leave it.
        {
            ++iter;
        }
    }

    //remove all visible entries.
    std::vector<LLDrawable*> delete_list;
    for(LLVOCacheEntry::vocache_entry_set_t::iterator iter = mImpl->mActiveSet.begin();
        iter != mImpl->mActiveSet.end(); ++iter)
    {
        LLVOCacheEntry* vo_entry = *iter;
        if (!vo_entry || !vo_entry->getEntry())
        {
            continue;
        }
        LLDrawable* drawablep = (LLDrawable*)vo_entry->getEntry()->getDrawable();

        if(drawablep && !drawablep->getParent())
        {
            delete_list.push_back(drawablep);
        }
    }

    if(!delete_list.empty())
    {
        for(S32 i = 0; i < delete_list.size(); i++)
        {
            gObjectList.killObject(delete_list[i]->getVObj());
        }
        delete_list.clear();
    }

    return;
}

//perform some necessary but very light updates.
//to replace the function idleUpdate(...) in case there is no enough time.
void LLViewerRegion::lightIdleUpdate()
{
    if(!sVOCacheCullingEnabled)
    {
        return;
    }
    if(mImpl->mCacheMap.empty())
    {
        return;
    }

}

void LLViewerRegion::idleUpdate(F32 max_update_time)
{
    LL_PROFILE_ZONE_SCOPED;
    LLTimer update_timer;
    F32 max_time;

    mLastUpdate = LLSpatialEntryData::getCurrentFrame();

    static LLCachedControl<bool> pbr_terrain_enabled(gSavedSettings, "RenderTerrainPBREnabled", false);
    static LLCachedControl<bool> pbr_terrain_experimental_normals(gSavedSettings, "RenderTerrainPBRNormalsEnabled", false);
    bool pbr_material = mImpl->mCompositionp && (mImpl->mCompositionp->getMaterialType() == LLTerrainMaterials::Type::PBR);
    bool pbr_land = pbr_material && pbr_terrain_enabled && pbr_terrain_experimental_normals;

    {
        VK_HITCH_SCOPE("rgn_land");   // #485: terrain patch normals / textures
        if (!pbr_land)
        {
            mImpl->mLandp->idleUpdate</*PBR=*/false>(max_update_time);
        }
        else
        {
            mImpl->mLandp->idleUpdate</*PBR=*/true>(max_update_time);
        }
    }

    if (mParcelOverlay)
    {
        // Hopefully not a significant time sink...
        mParcelOverlay->idleUpdate();
    }

    if(!sVOCacheCullingEnabled)
    {
        return;
    }
    if(mImpl->mCacheMap.empty())
    {
        return;
    }
    if(mPaused)
    {
        mPaused = false; //unpause.
    }

    LLViewerCamera::eCameraID old_camera_id = LLViewerCamera::sCurCameraID;
    LLViewerCamera::sCurCameraID = LLViewerCamera::CAMERA_WORLD;


    max_time = max_update_time - update_timer.getElapsedTimeF32();

    {
        VK_HITCH_SCOPE("rgn_visEntries");   // #485
        updateVisibleEntries(max_time);
    }
    LLVOCacheMetrics::onWaitingList((U32)mImpl->mWaitingList.size());   // #479
    max_time = max_update_time - update_timer.getElapsedTimeF32();

    {
        VK_HITCH_SCOPE("rgn_createObjs");   // #485
        createVisibleObjects(max_time);
    }

    mImpl->mWaitingList.clear();
    clear_grid_visible_entries(mImpl->mGridVisibleEntries, mImpl->mGridVisibleGen);

    LLViewerCamera::sCurCameraID = old_camera_id;
    return;
}

// static
void LLViewerRegion::idleCleanup(F32 max_update_time)
{
    LLTimer update_timer;
    while (!sRegionCacheCleanup.empty() && (max_update_time - update_timer.getElapsedTimeF32() > 0))
    {
        sRegionCacheCleanup.erase(sRegionCacheCleanup.begin());
    }
}

//update the throttling number for new object creation
void LLViewerRegion::calcNewObjectCreationThrottle()
{
    static LLCachedControl<S32> new_object_creation_throttle(gSavedSettings,"NewObjectCreationThrottle");
    static LLCachedControl<F32> throttle_delay_time(gSavedSettings,"NewObjectCreationThrottleDelayTime");
    static LLFrameTimer timer;

    //
    //sNewObjectCreationThrottle =
    //-2: throttle is disabled because either the screen is showing progress view, or immediate after the screen is not black
    //-1: throttle is disabled by the debug setting
    //0:  no new object creation is allowed
    //>0: valid throttling number
    //

    if(gViewerWindow->getProgressView()->getVisible() && throttle_delay_time > 0.f)
    {
        sNewObjectCreationThrottle = -2; //cancel the throttling
        timer.reset();
    }
    else if(sNewObjectCreationThrottle < -1) //just recoved from the login/teleport screen
    {
        if(timer.getElapsedTimeF32() > throttle_delay_time) //wait for throttle_delay_time to reset the throttle
        {
            sNewObjectCreationThrottle = new_object_creation_throttle; //reset
            if(sNewObjectCreationThrottle < -1)
            {
                sNewObjectCreationThrottle = -1;
            }
        }
    }

    //update some LLVOCacheEntry debug setting factors.
    LLVOCacheEntry::updateDebugSettings();
}

// static
F32 LLViewerRegion::regionUpdateBudget(F32 base_seconds)
{
    // #485: LL loosened the whole updateRegions budget to 1 s whenever the creation
    // throttle was off -- behind the progress screen (fine: nobody sees those frames),
    // but also for NewObjectCreationThrottleDelayTime after it lifts and for good with
    // NewObjectCreationThrottle -1, i.e. 250 ms per region per frame in view.
    static LLCachedControl<F32> s_budget_ms(gSavedSettings, "SLRegionUpdateBudgetMs", 4.f);
    if (gViewerWindow && gViewerWindow->getProgressView() && gViewerWindow->getProgressView()->getVisible())
    {
        return llmax(base_seconds, 1.0f);
    }
    return llmax(base_seconds, llmax((F32)s_budget_ms, 0.1f) * 0.001f);
}

bool LLViewerRegion::isViewerCameraStatic()
{
    return sLastCameraUpdated < LLSpatialEntryData::getCurrentFrame();
}

U32 LLViewerRegion::killCachedObjectsBeyond(const LLVector3& camera_agent, F32 dist, U32 max_kills)
{
    if (mDead || !sVOCacheCullingEnabled || mImpl->mActiveSet.empty() || max_kills == 0)
    {
        return 0;   // without the cache cull nothing would bring them back
    }
    // Hysteresis: a killed root is held out of the cache's reload pass until the camera is
    // within dist + its bin radius (this test minus the margin; LLVOCacheEntry::setVramHold).
    // The cache's own reload test (calcSceneContribution) measures the linkset bbox centre
    // against a much larger cache bin radius, so without the hold most kills reloaded at once.
    constexpr F32 KILL_MARGIN = 16.f;
    std::vector<LLDrawable*> delete_list;
    for (LLVOCacheEntry* vo_entry : mImpl->mActiveSet)
    {
        if (delete_list.size() >= max_kills)
        {
            break;
        }
        if (!vo_entry || vo_entry->getParentID() > 0 || !vo_entry->getEntry())
        {
            continue;   // children go with their parent
        }
        LLDrawable* drawablep = (LLDrawable*)vo_entry->getEntry()->getDrawable();
        if (!drawablep || drawablep->getParent() || drawablep->getRegion() != this || drawablep->getVObj().isNull())
        {
            continue;
        }
        const F32 reach = dist + vo_entry->getEntry()->getBinRadius() + KILL_MARGIN;
        if ((drawablep->getPositionAgent() - camera_agent).lengthSquared() <= reach * reach)
        {
            continue;
        }
        LLViewerObject* v_obj = drawablep->getVObj();
        if (v_obj->isSelected() || v_obj->isAttachment()
            || (v_obj->flagAnimSource() && isAgentAvatarValid() && gAgentAvatarp->hasMotionFromSource(v_obj->getID())))
        {
            continue;
        }
        bool keep = false;
        for (LLViewerObject* child : v_obj->getChildren())
        {
            if (child->mDrawable
                && (!child->mDrawable->getEntry() || !child->mDrawable->getEntry()->hasVOCacheEntry() || child->isSelected()
                    || (child->flagAnimSource() && isAgentAvatarValid() && gAgentAvatarp->hasMotionFromSource(child->getID()))))
            {
                keep = true;   // a non-cacheable child (a seated avatar), selected or animating
                break;
            }
        }
        if (!keep)
        {
            // Held out of the cache's reload pass until the camera comes within dist +
            // this radius of the root (the kill test minus its margin), see setVramHold.
            vo_entry->setVramHold(v_obj->getPositionRegion(), vo_entry->getEntry()->getBinRadius(),
                                  LLFrameTimer::getElapsedSeconds());
            delete_list.push_back(drawablep);
        }
    }
    for (LLDrawable* drawablep : delete_list)
    {
        gObjectList.killObject(drawablep->getVObj());
    }
    return (U32)delete_list.size();
}

LLViewerObject* LLViewerRegion::addNewObject(LLVOCacheEntry* entry)
{
    if(!entry || !entry->getEntry())
    {
        if(entry)
        {
            mImpl->mVisibleEntries.erase(entry);
            entry->setState(LLVOCacheEntry::INACTIVE);
        }
        return NULL;
    }

    LLViewerObject* obj = NULL;
    if(!entry->getEntry()->hasDrawable()) //not added to the rendering pipeline yet
    {
        //add the object
        obj = gObjectList.processObjectUpdateFromCache(entry, this);
        if(obj)
        {
            if(!entry->isState(LLVOCacheEntry::ACTIVE))
            {
                mImpl->mWaitingSet.insert(entry);
                entry->setState(LLVOCacheEntry::WAITING);
            }
        }
    }
    else
    {
        LLViewerRegion* old_regionp = ((LLDrawable*)entry->getEntry()->getDrawable())->getRegion();
        if(old_regionp != this)
        {
            //this object exists in two regions at the same time;
            //this case can be safely ignored here because
            //server should soon send update message to remove one region for this object.

            LL_WARNS() << "Entry: " << entry->getLocalID() << " exists in two regions at the same time." << LL_ENDL;
            return NULL;
        }

        LL_WARNS() << "Entry: " << entry->getLocalID() << " in rendering pipeline but not set to be active." << LL_ENDL;

        //should not hit here any more, but does not hurt either, just put it back to active list
        addActiveCacheEntry(entry);
    }

    return obj;
}

//update object cache if the object receives a full-update or terse update
//update_type == EObjectUpdateType::OUT_TERSE_IMPROVED or EObjectUpdateType::OUT_FULL
LLViewerObject* LLViewerRegion::updateCacheEntry(U32 local_id, LLViewerObject* objectp)
{
    LLVOCacheEntry* entry = getCacheEntry(local_id);
    if (!entry)
    {
        return objectp; //not in the cache, do nothing.
    }
    if(!objectp) //object not created
    {
        //create a new object from cache.
        objectp = addNewObject(entry);
    }

    //remove from cache.
    killCacheEntry(entry, true);

    return objectp;
}

// As above, but forcibly do the update.
void LLViewerRegion::forceUpdate()
{
    constexpr F32 max_update_time = 0.f;

    static LLCachedControl<bool> pbr_terrain_enabled(gSavedSettings, "RenderTerrainPBREnabled", false);
    static LLCachedControl<bool> pbr_terrain_experimental_normals(gSavedSettings, "RenderTerrainPBRNormalsEnabled", false);
    bool pbr_material = mImpl->mCompositionp && (mImpl->mCompositionp->getMaterialType() == LLTerrainMaterials::Type::PBR);
    bool pbr_land = pbr_material && pbr_terrain_enabled && pbr_terrain_experimental_normals;

    if (!pbr_land)
    {
        mImpl->mLandp->idleUpdate</*PBR=*/false>(max_update_time);
    }
    else
    {
        mImpl->mLandp->idleUpdate</*PBR=*/true>(max_update_time);
    }

    if (mParcelOverlay)
    {
        mParcelOverlay->idleUpdate(true);
    }
}

void LLViewerRegion::connectNeighbor(LLViewerRegion *neighborp, U32 direction)
{
    mImpl->mLandp->connectNeighbor(neighborp->mImpl->mLandp, direction);
}


void LLViewerRegion::disconnectAllNeighbors()
{
    mImpl->mLandp->disconnectAllNeighbors();
}

LLVLComposition * LLViewerRegion::getComposition() const
{
    return mImpl->mCompositionp;
}

F32 LLViewerRegion::getCompositionXY(const S32 x, const S32 y) const
{
    if (x >= 256)
    {
        if (y >= 256)
        {
            LLVector3d center = getCenterGlobal() + LLVector3d(256.f, 256.f, 0.f);
            LLViewerRegion *regionp = LLWorld::getInstance()->getRegionFromPosGlobal(center);
            if (regionp)
            {
                // OK, we need to do some hackery here - different simulators no longer use
                // the same composition values, necessarily.
                // If we're attempting to blend, then we want to make the fractional part of
                // this region match the fractional of the adjacent.  For now, just minimize
                // the delta.
                F32 our_comp = getComposition()->getValueScaled(255, 255);
                F32 adj_comp = regionp->getComposition()->getValueScaled(x - 256.f, y - 256.f);
                while (llabs(our_comp - adj_comp) >= 1.f)
                {
                    if (our_comp > adj_comp)
                    {
                        adj_comp += 1.f;
                    }
                    else
                    {
                        adj_comp -= 1.f;
                    }
                }
                return adj_comp;
            }
        }
        else
        {
            LLVector3d center = getCenterGlobal() + LLVector3d(256.f, 0, 0.f);
            LLViewerRegion *regionp = LLWorld::getInstance()->getRegionFromPosGlobal(center);
            if (regionp)
            {
                // OK, we need to do some hackery here - different simulators no longer use
                // the same composition values, necessarily.
                // If we're attempting to blend, then we want to make the fractional part of
                // this region match the fractional of the adjacent.  For now, just minimize
                // the delta.
                F32 our_comp = getComposition()->getValueScaled(255.f, (F32)y);
                F32 adj_comp = regionp->getComposition()->getValueScaled(x - 256.f, (F32)y);
                while (llabs(our_comp - adj_comp) >= 1.f)
                {
                    if (our_comp > adj_comp)
                    {
                        adj_comp += 1.f;
                    }
                    else
                    {
                        adj_comp -= 1.f;
                    }
                }
                return adj_comp;
            }
        }
    }
    else if (y >= 256)
    {
        LLVector3d center = getCenterGlobal() + LLVector3d(0.f, 256.f, 0.f);
        LLViewerRegion *regionp = LLWorld::getInstance()->getRegionFromPosGlobal(center);
        if (regionp)
        {
            // OK, we need to do some hackery here - different simulators no longer use
            // the same composition values, necessarily.
            // If we're attempting to blend, then we want to make the fractional part of
            // this region match the fractional of the adjacent.  For now, just minimize
            // the delta.
            F32 our_comp = getComposition()->getValueScaled((F32)x, 255.f);
            F32 adj_comp = regionp->getComposition()->getValueScaled((F32)x, y - 256.f);
            while (llabs(our_comp - adj_comp) >= 1.f)
            {
                if (our_comp > adj_comp)
                {
                    adj_comp += 1.f;
                }
                else
                {
                    adj_comp -= 1.f;
                }
            }
            return adj_comp;
        }
    }

    return getComposition()->getValueScaled((F32)x, (F32)y);
}

void LLViewerRegion::calculateCenterGlobal()
{
    mImpl->mCenterGlobal = mImpl->mOriginGlobal;
    mImpl->mCenterGlobal.mdV[VX] += 0.5 * mWidth;
    mImpl->mCenterGlobal.mdV[VY] += 0.5 * mWidth;
    mImpl->mCenterGlobal.mdV[VZ] = 0.5 * mImpl->mLandp->getMinZ() + mImpl->mLandp->getMaxZ();
}

void LLViewerRegion::calculateCameraDistance()
{
    mCameraDistanceSquared = (F32)(gAgentCamera.getCameraPositionGlobal() - getCenterGlobal()).magVecSquared();
}

std::ostream& operator<<(std::ostream &s, const LLViewerRegion &region)
{
    s << "{ ";
    s << region.mImpl->mHost;
    s << " mOriginGlobal = " << region.getOriginGlobal()<< "\n";
    std::string name(region.getName()), zone(region.getZoning());
    if (! name.empty())
    {
        s << " mName         = " << name << '\n';
    }
    if (! zone.empty())
    {
        s << " mZoning       = " << zone << '\n';
    }
    s << "}";
    return s;
}


// ---------------- Protected Member Functions ----------------

void LLViewerRegion::updateNetStats()
{
    LLTransportCircuitSnapshot circuit;
    if (!gMessageSystem || !gMessageSystem->getCircuitSnapshot(mImpl->mHost, circuit)
        || circuit.state == LLTransportSnapshotState::Unavailable)
    {
        // Contention or a not-yet-published owner sample is not a dead circuit.
        // Keep the elapsed interval and prior values until a coherent read.
        return;
    }
    F32 dt = mImpl->mLastNetUpdate.getElapsedTimeAndResetF32();
    if (circuit.state != LLTransportSnapshotState::Present)
    {
        mAlive = false;
        mLastKnownTransportLost = 0;
        return;
    }

    if (mHasTransportStats && mTransportStatsIncarnation != circuit.incarnation)
    {
        // The same host can acquire a new circuit with counters starting at zero.
        // Count its new traffic from zero, not an unsigned delta against old data.
        mPacketsIn = mPacketsOut = 0;
        mBitsIn = U32Bits(0);
        mPacketsLost = 0;
    }
    mHasTransportStats = true;
    mTransportStatsIncarnation = circuit.incarnation;

    mAlive = true;
    mDeltaTime = dt;

    mLastPacketsIn =    mPacketsIn;
    mLastBitsIn =       mBitsIn;
    mLastPacketsOut =   mPacketsOut;
    mLastPacketsLost =  mPacketsLost;

    mPacketsIn = circuit.packetsIn;
    mBitsIn = U32Bits(static_cast<U32>(circuit.bytesIn) * U32{8});
    mPacketsOut = circuit.packetsOut;
    mPacketsLost = static_cast<S32>(circuit.packetsLost);
    mLastKnownTransportLost = circuit.packetsLost;
    mPingDelay = U32Milliseconds(circuit.pingMilliseconds);

    mBitsReceived += mBitsIn - mLastBitsIn;
    mPacketsReceived += mPacketsIn - mLastPacketsIn;
}


U32 LLViewerRegion::getPacketsLost() const
{
    LLTransportCircuitSnapshot circuit;
    if (!gMessageSystem || !gMessageSystem->getCircuitSnapshot(mImpl->mHost, circuit)
        || circuit.state == LLTransportSnapshotState::Unavailable)
    {
        return mLastKnownTransportLost;
    }
    if (circuit.state != LLTransportSnapshotState::Present)
    {
        LL_INFOS() << "LLViewerRegion::getPacketsLost couldn't find circuit for " << mImpl->mHost << LL_ENDL;
        mLastKnownTransportLost = 0;
        return 0;
    }
    else
    {
        // Legacy numeric API is a lower bound if loss bookkeeping saturated.
        // Diagnostics needing exactness must also inspect snapshot.lossQuality.
        mLastKnownTransportLost = circuit.packetsLost;
        return mLastKnownTransportLost;
    }
}

S32 LLViewerRegion::getHttpResponderID() const
{
    return mImpl->mHttpResponderID;
}

bool LLViewerRegion::pointInRegionGlobal(const LLVector3d &point_global) const
{
    LLVector3 pos_region = getPosRegionFromGlobal(point_global);

    if (pos_region.mV[VX] < 0)
    {
        return false;
    }
    if (pos_region.mV[VX] >= mWidth)
    {
        return false;
    }
    if (pos_region.mV[VY] < 0)
    {
        return false;
    }
    if (pos_region.mV[VY] >= mWidth)
    {
        return false;
    }
    return true;
}

LLVector3 LLViewerRegion::getPosRegionFromGlobal(const LLVector3d &point_global) const
{
    LLVector3 pos_region;
    pos_region.setVec(point_global - mImpl->mOriginGlobal);
    return pos_region;
}

LLVector3d LLViewerRegion::getPosGlobalFromRegion(const LLVector3 &pos_region) const
{
    LLVector3d pos_region_d;
    pos_region_d.setVec(pos_region);
    return pos_region_d + mImpl->mOriginGlobal;
}

LLVector3 LLViewerRegion::getPosAgentFromRegion(const LLVector3 &pos_region) const
{
    // Hot (every getPositionAgent: movers, attachments, particles, text, lights): use
    // the cached agent-space origin instead of double global math per call. Filled on
    // the main thread only; another thread with a stale cache takes the double path.
    const U32 gen = LLAgent::getOriginGen();
    if (mOriginAgentGen.load(std::memory_order_acquire) == gen)
        return pos_region + mOriginAgentCache;
    const LLVector3 origin_agent = gAgent.getPosAgentFromGlobal(mImpl->mOriginGlobal);
    if (on_main_thread())
    {
        mOriginAgentCache = origin_agent;
        mOriginAgentGen.store(gen, std::memory_order_release);
    }
    LLVector3d pos_global = getPosGlobalFromRegion(pos_region);
    return gAgent.getPosAgentFromGlobal(pos_global);
}

LLVector3 LLViewerRegion::getPosRegionFromAgent(const LLVector3 &pos_agent) const
{
    return pos_agent - getOriginAgent();
}

F32 LLViewerRegion::getLandHeightRegion(const LLVector3& region_pos)
{
    return mImpl->mLandp->resolveHeightRegion( region_pos );
}

bool LLViewerRegion::isAlive()
{
    return mAlive;
}

bool LLViewerRegion::isOwnedSelf(const LLVector3& pos) const
{
    if (mParcelOverlay)
    {
        return mParcelOverlay->isOwnedSelf(pos);
    } else {
        return false;
    }
}

// Owned by a group you belong to?  (officer or member)
bool LLViewerRegion::isOwnedGroup(const LLVector3& pos) const
{
    if (mParcelOverlay)
    {
        return mParcelOverlay->isOwnedGroup(pos);
    } else {
        return false;
    }
}

// the new TCP coarse location handler node
class CoarseLocationUpdate : public LLHTTPNode
{
public:
    virtual void post(
        ResponsePtr responder,
        const LLSD& context,
        const LLSD& input) const
    {
        LLHost host(input["sender"].asString());

        LLWorld *world_inst = LLWorld::getInstance(); // Not a singleton!
        if (!world_inst)
        {
            return;
        }

        LLViewerRegion* region = world_inst->getRegion(host);
        if( !region )
        {
            return;
        }

        S32 target_index = input["body"]["Index"][0]["Prey"].asInteger();
        S32 you_index    = input["body"]["Index"][0]["You" ].asInteger();

        std::vector<U32>* avatar_locs = &region->mMapAvatars;
        std::vector<LLUUID>* avatar_ids = &region->mMapAvatarIDs;
        avatar_locs->clear();
        avatar_ids->clear();

        //LL_INFOS() << "coarse locations agent[0] " << input["body"]["AgentData"][0]["AgentID"].asUUID() << LL_ENDL;
        //LL_INFOS() << "my agent id = " << gAgent.getID() << LL_ENDL;
        //LL_INFOS() << ll_pretty_print_sd(input) << LL_ENDL;

        LLSD
            locs   = input["body"]["Location"],
            agents = input["body"]["AgentData"];
        LLSD::array_iterator
            locs_it = locs.beginArray(),
            agents_it = agents.beginArray();
        bool has_agent_data = input["body"].has("AgentData");

        for(int i=0;
            locs_it != locs.endArray();
            i++, locs_it++)
        {
            U8
                x = locs_it->get("X").asInteger(),
                y = locs_it->get("Y").asInteger(),
                z = locs_it->get("Z").asInteger();
            // treat the target specially for the map, and don't add you or the target
            if(i == target_index)
            {
                LLVector3d global_pos(region->getOriginGlobal());
                global_pos.mdV[VX] += (F64)x;
                global_pos.mdV[VY] += (F64)y;
                global_pos.mdV[VZ] += (F64)z * 4.0;
                LLAvatarTracker::instance().setTrackedCoarseLocation(global_pos);
            }
            else if( i != you_index)
            {
                U32 pos = 0x0;
                pos |= x;
                pos <<= 8;
                pos |= y;
                pos <<= 8;
                pos |= z;
                avatar_locs->push_back(pos);
                //LL_INFOS() << "next pos: " << x << "," << y << "," << z << ": " << pos << LL_ENDL;
                if(has_agent_data) // for backwards compatibility with old message format
                {
                    LLUUID agent_id(agents_it->get("AgentID").asUUID());
                    //LL_INFOS() << "next agent: " << agent_id.asString() << LL_ENDL;
                    avatar_ids->push_back(agent_id);
                }
            }
            if (has_agent_data)
            {
                agents_it++;
            }
        }
    }
};

// build the coarse location HTTP node under the "/message" URL
LLHTTPRegistration<CoarseLocationUpdate>
   gHTTPRegistrationCoarseLocationUpdate(
       "/message/CoarseLocationUpdate");



// the deprecated coarse location handler
void LLViewerRegion::updateCoarseLocations(LLMessageSystem* msg)
{
    //LL_INFOS() << "CoarseLocationUpdate" << LL_ENDL;
    mMapAvatars.clear();
    mMapAvatarIDs.clear(); // only matters in a rare case but it's good to be safe.


    U8 x_pos = 0;
    U8 y_pos = 0;
    U8 z_pos = 0;

    U32 pos = 0x0;

    S16 agent_index;
    S16 target_index;
    msg->getS16Fast(_PREHASH_Index, _PREHASH_You, agent_index);
    msg->getS16Fast(_PREHASH_Index, _PREHASH_Prey, target_index);

    S32 count = msg->getNumberOfBlocksFast(_PREHASH_Location);
    // AgentData is read in step with Location; a shorter block list would make
    // the message reader fail hard, so only use it when it covers every entry.
    const S32 agent_blocks = msg->has(_PREHASH_AgentData) ? msg->getNumberOfBlocksFast(_PREHASH_AgentData) : 0;
    bool has_agent_data = agent_blocks > 0 && agent_blocks >= count;
    if (agent_blocks > 0 && !has_agent_data)
    {
        LL_WARNS() << "CoarseLocationUpdate has " << count << " locations but " << agent_blocks
                   << " agent ids; ignoring the ids" << LL_ENDL;
    }
    for(S32 i = 0; i < count; i++)
    {
        msg->getU8Fast(_PREHASH_Location, _PREHASH_X, x_pos, i);
        msg->getU8Fast(_PREHASH_Location, _PREHASH_Y, y_pos, i);
        msg->getU8Fast(_PREHASH_Location, _PREHASH_Z, z_pos, i);
        LLUUID agent_id = LLUUID::null;
        if(has_agent_data)
        {
            msg->getUUIDFast(_PREHASH_AgentData, _PREHASH_AgentID, agent_id, i);
        }

        //LL_INFOS() << "  object X: " << (S32)x_pos << " Y: " << (S32)y_pos
        //      << " Z: " << (S32)(z_pos * 4)
        //      << LL_ENDL;

        // treat the target specially for the map
        if(i == target_index)
        {
            LLVector3d global_pos(mImpl->mOriginGlobal);
            global_pos.mdV[VX] += (F64)(x_pos);
            global_pos.mdV[VY] += (F64)(y_pos);
            global_pos.mdV[VZ] += (F64)(z_pos) * 4.0;
            LLAvatarTracker::instance().setTrackedCoarseLocation(global_pos);
        }

        //don't add you
        if( i != agent_index)
        {
            pos = 0x0;
            pos |= x_pos;
            pos <<= 8;
            pos |= y_pos;
            pos <<= 8;
            pos |= z_pos;
            mMapAvatars.push_back(pos);
            if(has_agent_data)
            {
                mMapAvatarIDs.push_back(agent_id);
            }
        }
    }
    // Region enter/leave alerts live in the Firestorm radar (FSRadar, RadarReportSimRange*).
}

void LLViewerRegion::getInfo(LLSD& info)
{
    info["Region"]["Host"] = getHost().getIPandPort();
    info["Region"]["Name"] = getName();
    U32 x, y;
    from_region_handle(getHandle(), &x, &y);
    info["Region"]["Handle"]["x"] = (LLSD::Integer)x;
    info["Region"]["Handle"]["y"] = (LLSD::Integer)y;
}

void LLViewerRegion::requestSimulatorFeatures()
{
    if (!mDead && !LLApp::isExiting() && !gDisconnected) mImpl->mFeaturePending = true;
}

void LLViewerRegion::launchSimulatorFeatures()
{
    const U64 failedHandle = getHandle(), failedGeneration = mImpl->mSeedClient.generation();
    try
    {

        if (mDead || LLApp::isExiting() || gDisconnected) return;
        const auto found = mImpl->mCapabilities.find("SimulatorFeatures");
        if (found == mImpl->mCapabilities.end() || found->second.empty()) return;
        mImpl->mFeaturePending = true;
        const auto now = LLNetworkMetrics::nowUsec();
        if (mImpl->mFeatureWorkerSerial || now < mImpl->mFeatureNextDue || !capabilitiesReceived()) return;
        const U64 handle = getHandle(), serial = next_seed_serial(), generation = mImpl->mSeedClient.generation();
        if (!sSeedWorkers.acquire(serial)) { mImpl->mFeatureNextDue = LLSeedCapabilities::after(now, 250'000); return; }
        mImpl->mFeatureWorkerSerial = serial;
        LLCoros::LaunchResult result;
        try
        {
            result = LLCoros::instance().tryLaunch("SimulatorFeatures", [url = found->second, handle, serial, generation]
            {
                LLViewerRegionImpl::requestSimulatorFeatureCoro(url, handle, serial, generation);
            });
        }
        catch (const std::bad_alloc&) { result.status = LLCoros::LaunchStatus::NotStartedAllocation; }
        if (result.status == LLCoros::LaunchStatus::Started) return;
        sSeedWorkers.release(serial);
        if (auto region = LLViewerRegionImpl::featureRegion(handle, serial, generation))
        {
            auto impl = region->mImpl;
            impl->mFeatureWorkerSerial = 0;
            impl->mFeaturePending = result.status == LLCoros::LaunchStatus::NotStartedAllocation &&
                ++impl->mFeatureStartFailures < LLSeedCapabilities::MAX_START_FAILURES;
            impl->mFeatureNextDue = LLSeedCapabilities::after(LLNetworkMetrics::nowUsec(), 250'000);
            if (!impl->mFeaturePending)
            {
                try { LL_WARNS("SimulatorFeatures") << "SimulatorFeatures startup unavailable after bounded admission" << LL_ENDL; }
                catch (const std::bad_alloc&) {}
            }
        }
    }
    catch (const std::bad_alloc&)
    {
        if (!LLWorld::instanceExists()) return;
        auto region = LLWorld::getInstance()->getRegionFromHandle(failedHandle);
        if (!region || region->mDead || region->mImpl->mSeedClient.generation() != failedGeneration) return;
        auto impl = region->mImpl;
        impl->mFeaturePending = ++impl->mFeatureStartFailures < LLSeedCapabilities::MAX_START_FAILURES;
        impl->mFeatureNextDue = LLSeedCapabilities::after(LLNetworkMetrics::nowUsec(), 250'000);
        if (!impl->mFeaturePending)
        {
            try { LL_WARNS("SimulatorFeatures") << "SimulatorFeatures startup allocation exhausted" << LL_ENDL; }
            catch (const std::bad_alloc&) {}
        }
    }
}

boost::signals2::connection LLViewerRegion::setSimulatorFeaturesReceivedCallback(const caps_received_signal_t::slot_type& cb)
{
    return mSimulatorFeaturesReceivedSignal.connect(cb);
}

void LLViewerRegion::setSimulatorFeaturesReceived(bool received)
{
    mSimulatorFeaturesReceived = received;
    if (received)
    {
        caps_received_signal_t ready;
        ready.swap(mSimulatorFeaturesReceivedSignal);
        const auto regionID = getRegionID();
        ready(regionID, this);
    }
}

bool LLViewerRegion::simulatorFeaturesReceived() const
{
    return mSimulatorFeaturesReceived;
}

void LLViewerRegion::getSimulatorFeatures(LLSD& sim_features) const
{
    sim_features = mSimulatorFeatures;

}

void LLViewerRegion::setSimulatorFeatures(const LLSD& sim_features)
{
    LL_INFOS("SimulatorFeatures") << "SimulatorFeatures received fields=" << sim_features.size() << LL_ENDL;
    mSimulatorFeatures = sim_features;

    // WARNING: this is called from a coroutine, and flipping saved settings has a LOT of side effects, shuttle
    // the work below back to the main loop
    //

    // copy features to lambda in case the region is deleted before the lambda is executed
    LLSD features = mSimulatorFeatures;
    const auto handle = getHandle();
    const auto generation = mImpl->mSeedClient.generation();

    auto work = [features, handle, generation]()
        {
            if (!LLWorld::instanceExists()) return;
            const auto region = LLWorld::getInstance()->getRegionFromHandle(handle);
            if (!region || region->mImpl->mSeedClient.generation() != generation || !region->mImpl->mSeedClient.live()) return;
            // if region has MaxTextureResolution, set max_texture_dimension settings, otherwise use default
            if (features.has("MaxTextureResolution"))
            {
                S32 max_texture_resolution = features["MaxTextureResolution"].asInteger();
                gSavedSettings.setS32("max_texture_dimension_X", max_texture_resolution);
                gSavedSettings.setS32("max_texture_dimension_Y", max_texture_resolution);
            }
            else
            {
                gSavedSettings.setS32("max_texture_dimension_X", 1024);
                gSavedSettings.setS32("max_texture_dimension_Y", 1024);
            }

            if (features.has("PBRTerrainEnabled"))
            {
                bool enabled = features["PBRTerrainEnabled"];
                gSavedSettings.setBOOL("RenderTerrainPBREnabled", enabled);
            }
            else
            {
                gSavedSettings.setBOOL("RenderTerrainPBREnabled", false);
            }

            if (features.has("PBRMaterialSwatchEnabled"))
            {
                bool enabled = features["PBRMaterialSwatchEnabled"];
                gSavedSettings.setBOOL("UIPreviewMaterial", enabled);
            }
            else
            {
                gSavedSettings.setBOOL("UIPreviewMaterial", false);
            }

            if (features.has("GLTFEnabled"))
            {
                bool enabled = features["GLTFEnabled"];

                if (enabled != gSavedSettings.getBOOL("GLTFEnabled"))
                {
                    gSavedSettings.setBOOL("GLTFEnabled", enabled);
                }
            }
            else
            {
                gSavedSettings.setBOOL("GLTFEnabled", false);
            }

            if (features.has("PBRTerrainTransformsEnabled"))
            {
                bool enabled = features["PBRTerrainTransformsEnabled"];
                gSavedSettings.setBOOL("RenderTerrainPBRTransformsEnabled", enabled);
            }
            else
            {
                gSavedSettings.setBOOL("RenderTerrainPBRTransformsEnabled", false);
            }
        };


    LLAppViewer::instance()->postToMainCoro(work);
    setSimulatorFeaturesReceived(true); // final operation: observers can yield/retire this
}

//this is called when the parent is not cacheable.
//move all orphan children out of cache and insert to rendering octree.
void LLViewerRegion::findOrphans(U32 parent_id)
{
    orphan_list_t::iterator iter = mOrphanMap.find(parent_id);
    if(iter != mOrphanMap.end())
    {
        std::vector<U32>* children = &mOrphanMap[parent_id];
        for(S32 i = 0; i < children->size(); i++)
        {
            //parent is visible, so is the child.
            addVisibleChildCacheEntry(NULL, getCacheEntry((*children)[i]));
        }
        children->clear();
        mOrphanMap.erase(parent_id);
    }
}

// #533: a cached child waiting for a parent that is not known yet, recorded once.
void LLViewerRegion::addOrphanEntry(U32 parent_id, U32 child_id)
{
    std::vector<U32>& children = mOrphanMap[parent_id];
    if (std::find(children.begin(), children.end(), child_id) == children.end())
    {
        children.push_back(child_id);
    }
}

bool LLViewerRegion::removeOrphanEntry(U32 parent_id, U32 child_id)
{
    orphan_list_t::iterator iter = mOrphanMap.find(parent_id);
    if (iter == mOrphanMap.end())
    {
        return false;
    }
    std::vector<U32>& children = iter->second;
    std::vector<U32>::iterator child = std::find(children.begin(), children.end(), child_id);
    if (child == children.end())
    {
        return false;
    }
    children.erase(child);
    if (children.empty())
    {
        mOrphanMap.erase(iter);
    }
    return true;
}

bool LLViewerRegion::isOrphanEntry(U32 parent_id, U32 child_id) const
{
    orphan_list_t::const_iterator iter = mOrphanMap.find(parent_id);
    return iter != mOrphanMap.end()
        && std::find(iter->second.begin(), iter->second.end(), child_id) != iter->second.end();
}

LLViewerObject* LLViewerRegion::findObjectByLocalID(U32 local_id) const
{
    if (!local_id)
    {
        return NULL;
    }
    LLUUID id;
    gObjectList.getUUIDFromLocal(id, local_id, getHost().getAddress(), getHost().getPort());
    if (id.isNull())
    {
        return NULL;
    }
    LLViewerObject* objectp = gObjectList.findObject(id);
    return (objectp && !objectp->isDead()) ? objectp : NULL;
}

namespace
{
    constexpr F64    HANDOFF_PERIOD           = 30.0;   // seconds between checks (first: 30 s after the cache load)
    constexpr F64    HANDOFF_REREQUEST_AFTER  = 60.0;   // a child re-queued this long ago and stranded again is re-requested
    constexpr F64    HANDOFF_FORGET_AFTER     = 300.0;  // re-queue records older than this are dropped
    constexpr size_t HANDOFF_MAX_TRACKED      = 512;    // re-queue records per region
    constexpr U32    HANDOFF_MAX_LINES        = 8;      // problem lines per region per check
    constexpr F64    HANDOFF_COUNT_INTERVAL   = 60.0;   // the count line, at most this often

    // Totals since the last count line (all regions).
    U32 sHandoffStranded  = 0;
    U32 sHandoffUnparked  = 0;
    U32 sHandoffGridless  = 0;
    U32 sHandoffRequeued  = 0;
    U32 sHandoffRequested = 0;
    // Late children queued by decodeBoundingInfo because their root OBJECT exists, where the
    // LL routing (by the root's cache entry) would have parked them in mOrphanMap (root entry
    // invalid / absent) or dropped them (root entry IN_QUEUE / WAITING): the #533 path firing.
    U32 sHandoffAdoptedInvalid = 0;
    U32 sHandoffAdoptedQueued  = 0;
    U32 sHandoffAdoptLines     = 0;   // per-event lines since the last count line (at most 5)
    F64 sHandoffCountLogged = 0.0;

    const char* handoff_state_name(U32 state)
    {
        switch (state)
        {
            case LLVOCacheEntry::INACTIVE: return "INACTIVE";
            case LLVOCacheEntry::IN_QUEUE: return "IN_QUEUE";
            case LLVOCacheEntry::WAITING:  return "WAITING";
            case LLVOCacheEntry::ACTIVE:   return "ACTIVE";
            default:                       return "?";
        }
    }

    LLUUID handoff_full_id(LLVOCacheEntry* entry)
    {
        LLUUID id;
        if (entry && entry->getDP())
        {
            LLViewerObject::unpackUUID(entry->getDP(), id, "ID");
        }
        return id;
    }
}

// #533 linkset hand-off check. Walks this region's cache once per HANDOFF_PERIOD and finds
//  - "stranded" children: a valid cached child prim that is neither instantiated nor queued
//    although its root object exists -- the bug: it would never appear (until a re-TP);
//  - "unparked" children: neither instantiated, queued, in the parent entry's children list
//    nor in mOrphanMap, so the root's arrival could not find them;
//  - roots out of the cache grid: valid, not instantiated, but not in the grid, so the
//    cache cull never selects them.
// Each is logged (INFO, "LinksetHandoff") and repaired locally: a stranded child is queued
// for creation from its cache entry, an unparked one parked, a gridless root re-inserted. A
// child found stranded again HANDOFF_REREQUEST_AFTER after its re-queue is re-requested from
// the simulator (RequestMultipleObjects, the ordinary read-only cache-miss request), at most
// once per id per HANDOFF_REREQUEST_AFTER. Nothing is logged when nothing is wrong; the count
// line comes at most once a minute and only after a problem.
void LLViewerRegion::checkLinksetHandoff()
{
    if (mDead || !mImpl || mImpl->mHandoffNextCheck <= 0.0)
    {
        return;
    }
    const F64 now = LLFrameTimer::getElapsedSeconds();
    if (now < mImpl->mHandoffNextCheck)
    {
        return;
    }
    mImpl->mHandoffNextCheck = now + HANDOFF_PERIOD;

    std::map<U32, F64>& healed = mImpl->mHandoffHealed;
    for (std::map<U32, F64>::iterator iter = healed.begin(); iter != healed.end();)
    {
        if (now - iter->second > HANDOFF_FORGET_AFTER)
        {
            iter = healed.erase(iter);
        }
        else
        {
            ++iter;
        }
    }

    // Keep mOrphanMap to live waits: drop ids whose entry was killed or re-parented since.
    for (orphan_list_t::iterator iter = mOrphanMap.begin(); iter != mOrphanMap.end();)
    {
        std::vector<U32>& children = iter->second;
        const U32 parent_id = iter->first;
        children.erase(std::remove_if(children.begin(), children.end(),
                                      [&](U32 child_id)
                                      {
                                          LLVOCacheEntry* child = getCacheEntry(child_id);
                                          return !child || child->getParentID() != parent_id;
                                      }),
                       children.end());
        if (children.empty())
        {
            iter = mOrphanMap.erase(iter);
        }
        else
        {
            ++iter;
        }
    }

    struct Stranded
    {
        LLVOCacheEntry* mEntry;
        const char*     mContainer;
    };
    std::vector<Stranded>        stranded;
    std::vector<LLVOCacheEntry*> unparked;
    std::vector<LLVOCacheEntry*> gridless;

    // Read-only walk; the repairs below touch the containers, never mCacheMap.
    for (LLVOCacheEntry::vocache_entry_map_t::iterator iter = mImpl->mCacheMap.begin(); iter != mImpl->mCacheMap.end(); ++iter)
    {
        LLVOCacheEntry* entry = iter->second;
        if (!entry || !entry->isValid() || !entry->getEntry())
        {
            continue;   // not probed this visit / killed
        }
        const U32 state = entry->getState();
        if (state == LLVOCacheEntry::ACTIVE || state == LLVOCacheEntry::WAITING || entry->getEntry()->hasDrawable())
        {
            continue;   // instantiated
        }
        const U32 parent_id = entry->getParentID();
        if (!parent_id)
        {
            if (sVOCacheCullingEnabled && state == LLVOCacheEntry::INACTIVE
                && (!entry->hasState(LLVOCacheEntry::IN_VO_TREE) || !entry->mGrid))
            {
                gridless.push_back(entry);
            }
            continue;
        }
        if (state == LLVOCacheEntry::IN_QUEUE && mImpl->mVisibleEntries.count(entry))
        {
            continue;   // queued for creation
        }
        LLVOCacheEntry* parent = getCacheEntry(parent_id);
        const bool in_list = parent && parent->hasChild(entry);
        const bool in_orphans = isOrphanEntry(parent_id, entry->getLocalID());
        if (!isNonCacheableObjectCreated(parent_id) && !findObjectByLocalID(parent_id))
        {
            // The root is not instantiated: the child waits where the root's arrival looks.
            if (!in_list && !in_orphans)
            {
                unparked.push_back(entry);
            }
            continue;
        }
        if (findObjectByLocalID(entry->getLocalID()))
        {
            continue;   // the prim exists (created from a network update)
        }
        stranded.push_back({ entry, in_list ? "the parent entry's children list"
                                    : in_orphans ? "the orphan map"
                                    : state == LLVOCacheEntry::IN_QUEUE ? "no container (IN_QUEUE, not in the visible queue)"
                                    : "no container" });
    }

    // A problem is logged when first found and when it leads to a re-request, not on every
    // check while it persists; at most HANDOFF_MAX_LINES lines per region per check.
    U32 lines = 0;
    U32 unlisted = 0;
    for (const Stranded& s : stranded)
    {
        LLVOCacheEntry* entry = s.mEntry;
        const U32 local_id = entry->getLocalID();
        const U32 parent_id = entry->getParentID();
        LLVOCacheEntry* parent = getCacheEntry(parent_id);

        bool request = false;
        bool report = true;
        std::map<U32, F64>::iterator rec = healed.find(local_id);
        if (rec != healed.end())
        {
            report = false;
            if (now - rec->second >= HANDOFF_REREQUEST_AFTER)
            {
                request = report = true;   // re-queued before and stranded again
                rec->second = now;
            }
        }
        else if (healed.size() < HANDOFF_MAX_TRACKED)
        {
            healed[local_id] = now;
        }

        if (report && lines >= HANDOFF_MAX_LINES)
        {
            ++unlisted;
        }
        else if (report)
        {
            ++lines;
            LLViewerObject* parent_obj = findObjectByLocalID(parent_id);
            LL_INFOS("LinksetHandoff") << "Region " << getName() << ": cached child prim " << local_id << " ("
                                       << handoff_full_id(entry) << ") of root " << parent_id << " ("
                                       << (parent_obj ? parent_obj->getID() : LLUUID::null)
                                       << ") was never instantiated although the root object exists; it sat in "
                                       << s.mContainer << ", entry " << handoff_state_name(entry->getState())
                                       << ", root entry " << (parent ? handoff_state_name(parent->getState()) : "invalid/absent")
                                       << (request ? "; re-queued earlier, now re-requested from the simulator" : "; re-queued")
                                       << LL_ENDL;
        }

        if (parent)
        {
            parent->eraseChild(entry);
        }
        removeOrphanEntry(parent_id, local_id);
        if (entry->isState(LLVOCacheEntry::IN_QUEUE))
        {
            entry->setState(LLVOCacheEntry::INACTIVE);   // not in the visible queue (checked above)
        }
        addVisibleChildCacheEntry(NULL, entry);
        if (entry->isState(LLVOCacheEntry::IN_QUEUE))
        {
            ++sHandoffRequeued;
        }
        if (request)
        {
            addCacheMissFull(local_id);   // RequestMultipleObjects on the next requestCacheMisses
            ++sHandoffRequested;
        }
    }
    sHandoffStranded += (U32)stranded.size();

    for (LLVOCacheEntry* entry : unparked)
    {
        const U32 parent_id = entry->getParentID();
        LLVOCacheEntry* parent = getCacheEntry(parent_id);
        if (lines >= HANDOFF_MAX_LINES)
        {
            ++unlisted;
        }
        else
        {
            ++lines;
            LL_INFOS("LinksetHandoff") << "Region " << getName() << ": cached child prim " << entry->getLocalID() << " ("
                                       << handoff_full_id(entry) << ") of root " << parent_id
                                       << " (not instantiated) was in no container its root's arrival searches, entry "
                                       << handoff_state_name(entry->getState()) << ", root entry "
                                       << (parent ? handoff_state_name(parent->getState()) : "invalid/absent") << "; parked" << LL_ENDL;
        }
        if (entry->isState(LLVOCacheEntry::IN_QUEUE))
        {
            entry->setState(LLVOCacheEntry::INACTIVE);
        }
        if (parent)
        {
            parent->addChild(entry);
            if (parent->hasState(LLVOCacheEntry::IN_VO_TREE))
            {
                removeFromVOCacheTree(parent);
                addToVOCacheTree(parent);
            }
        }
        else
        {
            addOrphanEntry(parent_id, entry->getLocalID());
        }
    }
    sHandoffUnparked += (U32)unparked.size();

    U32 gridless_new = 0;
    for (LLVOCacheEntry* entry : gridless)
    {
        // A root whose bounds the grid rejects stays out; it is reported (and counted) once.
        const bool report = !healed.count(entry->getLocalID());
        if (report)
        {
            ++gridless_new;
            if (healed.size() < HANDOFF_MAX_TRACKED)
            {
                healed[entry->getLocalID()] = now;
            }
        }
        if (report && lines >= HANDOFF_MAX_LINES)
        {
            ++unlisted;
        }
        else if (report)
        {
            ++lines;
            LL_INFOS("LinksetHandoff") << "Region " << getName() << ": cached root " << entry->getLocalID() << " ("
                                       << handoff_full_id(entry) << ", " << entry->getNumOfChildren()
                                       << " cached children) is not in the cache grid ("
                                       << (entry->hasState(LLVOCacheEntry::IN_VO_TREE) ? "flagged in, the grid lost it" : "never added")
                                       << "), so the cache cull cannot load it; re-inserted" << LL_ENDL;
        }
        if (entry->hasState(LLVOCacheEntry::IN_VO_TREE) && !entry->mGrid)
        {
            entry->clearState(LLVOCacheEntry::IN_VO_TREE);
        }
        addToVOCacheTree(entry);
    }
    sHandoffGridless += gridless_new;

    if (unlisted)
    {
        LL_INFOS("LinksetHandoff") << "Region " << getName() << ": " << unlisted
                                   << " more linkset hand-off problems this check (not listed)" << LL_ENDL;
    }

    if ((sHandoffStranded || sHandoffUnparked || sHandoffGridless || sHandoffAdoptedInvalid || sHandoffAdoptedQueued)
        && now - sHandoffCountLogged >= HANDOFF_COUNT_INTERVAL)
    {
        LL_INFOS("LinksetHandoff") << "Linkset hand-off, all regions since the last count: late children adopted by a live root "
                                   << (sHandoffAdoptedInvalid + sHandoffAdoptedQueued) << " (root entry invalid: "
                                   << sHandoffAdoptedInvalid << ", root entry queued/waiting: " << sHandoffAdoptedQueued << "); "
                                   << sHandoffStranded << " stranded cached children (" << sHandoffRequeued << " re-queued, "
                                   << sHandoffRequested << " re-requested), " << sHandoffUnparked << " unparked children, "
                                   << sHandoffGridless << " roots out of the cache grid" << LL_ENDL;
        sHandoffStranded = sHandoffUnparked = sHandoffGridless = sHandoffRequeued = sHandoffRequested = 0;
        sHandoffAdoptedInvalid = sHandoffAdoptedQueued = sHandoffAdoptLines = 0;
        sHandoffCountLogged = now;
    }
}

void LLViewerRegion::decodeBoundingInfo(LLVOCacheEntry* entry)
{
    if(!sVOCacheCullingEnabled)
    {
        gObjectList.processObjectUpdateFromCache(entry, this);
        return;
    }
    if(!entry || !entry->isValid())
    {
        return;
    }

    if(!entry->getEntry())
    {
        entry->setSpatialEntry(NULL);
    }

    if(entry->getEntry()->hasDrawable()) //already in the rendering pipeline
    {
        LLViewerRegion* old_regionp = ((LLDrawable*)entry->getEntry()->getDrawable())->getRegion();
        if(old_regionp != this && old_regionp)
        {
            LLViewerObject* obj = ((LLDrawable*)entry->getEntry()->getDrawable())->getVObj();
            if(obj)
            {
                //remove from old region
                old_regionp->killCacheEntry(obj->getLocalID());

                //change region
                obj->setRegion(this);
            }
        }

        addActiveCacheEntry(entry);

        //set parent id
        U32 parent_id = 0;
        if (entry->getDP()) // NULL if nothing cached
        {
            LLViewerObject::unpackParentID(entry->getDP(), parent_id);
        }
        if(parent_id != entry->getParentID())
        {
            entry->setParentID(parent_id);
        }

        //update the object
        gObjectList.processObjectUpdateFromCache(entry, this);
        return; //done
    }

    //must not be active.
    llassert_always(!entry->isState(LLVOCacheEntry::ACTIVE));
    removeFromVOCacheTree(entry); //remove from cache octree if it is in.

    LLVector3 pos;
    LLVector3 scale;
    LLQuaternion rot;

    //decode spatial info and parent info
    U32 parent_id = entry->getDP() ? LLViewerObject::extractSpatialExtents(entry->getDP(), pos, scale, rot) : entry->getParentID();

    U32 old_parent_id = entry->getParentID();
    if(parent_id != old_parent_id) //parent changed.
    {
        if(old_parent_id > 0) //has an old parent, disconnect it
        {
            removeOrphanEntry(old_parent_id, entry->getLocalID());   // #533
            LLVOCacheEntry* old_parent = getCacheEntry(old_parent_id);
            if(old_parent)
            {
                old_parent->removeChild(entry);
                if(!old_parent->isState(LLVOCacheEntry::INACTIVE))
                {
                    mImpl->mVisibleEntries.erase(entry);
                    entry->setState(LLVOCacheEntry::INACTIVE);
                }
            }
        }
        entry->setParentID(parent_id);
    }

    if(parent_id > 0) //has a new parent
    {
        //1, find the parent in cache
        LLVOCacheEntry* parent = getCacheEntry(parent_id);

        // #533: what the child needs is its parent's OBJECT, not the parent's cache entry. The
        // root of a linkset can be instantiated while its entry is invalid -- a terse or
        // uncompressed full update runs updateCacheEntry -> killCacheEntry(entry, true), which
        // keeps the object but invalidates the entry -- and a root created from the cache is
        // not in mNonCacheableCreatedList. LL then parked a late child (a probe or a cache-miss
        // reply arriving after that) in mOrphanMap, which only the root's NEXT update drains:
        // a still root (an idle animesh) never sends one, so the prims never appeared until a
        // re-TP. Likewise a valid parent entry that is IN_QUEUE / WAITING failed
        // addVisibleChildCacheEntry's ACTIVE test and the child was in no container at all.
        const bool noncacheable_parent = isNonCacheableObjectCreated(parent_id);
        const bool parent_object = noncacheable_parent || findObjectByLocalID(parent_id) != NULL;

        if(parent_object || (parent && parent->isState(LLVOCacheEntry::ACTIVE)))
        {
            if(parent ? !parent->isState(LLVOCacheEntry::ACTIVE) : !noncacheable_parent)
            {
                // What LL routed elsewhere: the #533 path. Counted for the LinksetHandoff
                // count line; the first few are listed.
                const bool entry_invalid = !parent;
                ++(entry_invalid ? sHandoffAdoptedInvalid : sHandoffAdoptedQueued);
                if (sHandoffAdoptLines < 5)
                {
                    ++sHandoffAdoptLines;
                    LL_INFOS("LinksetHandoff") << "Region " << getName() << ": cached child prim " << entry->getLocalID()
                                               << " arrived after its root " << parent_id << " was instantiated (root entry "
                                               << (entry_invalid ? "invalid/absent" : handoff_state_name(parent->getState()))
                                               << "); queued with the root object (LL would have "
                                               << (entry_invalid ? "parked it in the orphan map"
                                                   : parent->isState(LLVOCacheEntry::INACTIVE) ? "parked it in the root entry's list"
                                                   : "dropped it") << ")" << LL_ENDL;
                }
            }
            //parent is visible, so is the child.
            entry->setBoundingInfo(pos, scale);
            if(parent)
            {
                parent->eraseChild(entry);
            }
            removeOrphanEntry(parent_id, entry->getLocalID());
            addVisibleChildCacheEntry(NULL, entry);
        }
        else if(parent) //parent in cache, not instantiated yet: its load (LLDrawable::init) takes the children list.
        {
            entry->setBoundingInfo(pos, scale);
            parent->addChild(entry);

            if(parent->hasState(LLVOCacheEntry::IN_VO_TREE)) //re-insert parent to vo-cache tree because its bounding info changed.
            {
                removeFromVOCacheTree(parent);
                addToVOCacheTree(parent);
            }
        }
        else //2, parent is not in the cache, put into the orphan list (once, same parent or not).
        {
            entry->setBoundingInfo(pos, scale);
            addOrphanEntry(parent_id, entry->getLocalID());
        }

        return;
    }

    //
    //no parent
    //
    entry->setBoundingInfo(pos, scale);

    if(!parent_id) //a potential parent
    {
        //find all children and update their bounding info
        orphan_list_t::iterator iter = mOrphanMap.find(entry->getLocalID());
        if(iter != mOrphanMap.end())
        {
            std::vector<U32>* orphans = &mOrphanMap[entry->getLocalID()];
            for (U32 orphan : *orphans)
            {
                LLVOCacheEntry* child = getCacheEntry(orphan);
                if(child)
                {
                    entry->addChild(child);
                }
            }
            orphans->clear();
            mOrphanMap.erase(entry->getLocalID());
        }
    }

    if(!entry->hasState(LLVOCacheEntry::IN_VO_TREE) && entry->isState(LLVOCacheEntry::INACTIVE))
    {
        addToVOCacheTree(entry);
    }
    return ;
}

LLViewerRegion::eCacheUpdateResult LLViewerRegion::cacheFullUpdate(LLDataPackerBinaryBuffer &dp, U32 flags)
{
    eCacheUpdateResult result;
    U32 crc;
    U32 local_id;

    LLViewerObject::unpackU32(&dp, local_id, "LocalID");
    LLViewerObject::unpackU32(&dp, crc, "CRC");

    LLVOCacheEntry* entry = getCacheEntry(local_id, false);

    if (entry)
    {
// [SL:KB] - Patch: World-Derender | Checked: 2014-08-10 (Catznip-3.7)
        // If the entry isn't currently valid then we shouldn't just assume everything's in perfect working order
        bool fUpdateObj = (!entry->isValid()) || (entry->getCRC() != crc);
// [/SL:KB]
        entry->setValid();

        // we've seen this object before
        if (entry->getCRC() == crc)
        {
            LL_DEBUGS("AnimatedObjects") << " got dupe for local_id " << local_id << LL_ENDL;

            // Record a hit
            entry->recordDupe();
            result = CACHE_UPDATE_DUPE;
        }
        else //CRC changed
        {
            LL_DEBUGS("AnimatedObjects") << " got update for local_id " << local_id << LL_ENDL;

            // Update the cache entry
            entry->updateEntry(crc, dp);

//          decodeBoundingInfo(entry);

            result = CACHE_UPDATE_CHANGED;
        }

// [SL:KB] - Patch: World-Derender | Checked: 2014-08-10 (Catznip-3.7)
        if (fUpdateObj)
            decodeBoundingInfo(entry);
// [/SL:KB]
    }
    else
    {
        LL_DEBUGS("AnimatedObjects") << " got first notification for local_id " << local_id << LL_ENDL;

        // we haven't seen this object before
        // Create new entry and add to map
        result = CACHE_UPDATE_ADDED;
        entry = new LLVOCacheEntry(local_id, crc, dp);
        record(LLStatViewer::OBJECT_CACHE_HIT_RATE, LLUnits::Ratio::fromValue(0));

        mImpl->mCacheMap[local_id] = entry;

        decodeBoundingInfo(entry);
    }
    entry->setUpdateFlags(flags);

    return result;
    }

LLViewerRegion::eCacheUpdateResult LLViewerRegion::cacheFullUpdate(LLViewerObject* objectp, LLDataPackerBinaryBuffer &dp, U32 flags)
{
    eCacheUpdateResult result = cacheFullUpdate(dp, flags);

    return result;
}

void LLViewerRegion::cacheFullUpdateGLTFOverride(const LLGLTFOverrideCacheEntry &override_data)
{
    U32 local_id = override_data.mLocalId;
    if (override_data.mSides.size() > 0)
    { // empty override means overrides were removed from this object
        mImpl->mGLTFOverridesLLSD[local_id] = override_data;
    }
    else
    {
        mImpl->mGLTFOverridesLLSD.erase(local_id);
    }
}

void LLViewerRegion::forgetGLTFOverride(U32 local_id)
{
    // An object with a valid cache entry keeps LL's rule: its overrides go with the entry
    // (killCacheEntry, culling mode only). Without cache culling a kept entry can re-create
    // the object from cache later and applyCacheMiscExtras restores the overrides from
    // here, so they must stay. Objects without one (attachments, temp-on-rez,
    // full-update-only) can never be re-created from the cache: drop theirs now.
    if (!getCacheEntry(local_id))
    {
        mImpl->mGLTFOverridesLLSD.erase(local_id);
    }
}

size_t LLViewerRegion::getGLTFOverrideCount() const
{
    return mImpl ? mImpl->mGLTFOverridesLLSD.size() : 0;
}

size_t LLViewerRegion::getCacheMapCount() const
{
    return mImpl ? mImpl->mCacheMap.size() : 0;
}

LLVOCacheEntry* LLViewerRegion::getCacheEntryForDrawable(U32 local_id)
{
    if(!sVOCacheCullingEnabled)
    {
        return NULL;
    }

    LLVOCacheEntry* entry = getCacheEntry(local_id);
    removeFromVOCacheTree(entry);

    return entry;
}

LLVOCacheEntry* LLViewerRegion::getCacheEntry(U32 local_id, bool valid)
{
    LLVOCacheEntry::vocache_entry_map_t::iterator iter = mImpl->mCacheMap.find(local_id);
    if(iter != mImpl->mCacheMap.end())
    {
        if(!valid || iter->second->isValid())
        {
            return iter->second;
        }
    }
    return NULL;
}

void LLViewerRegion::addCacheMiss(U32 id, LLViewerRegion::eCacheMissType cache_miss_type)
{
    mRegionCacheMissCount++;
    mCacheMissList.push_back(CacheMissItem(id, cache_miss_type));
}

//check if a non-cacheable object is already created.
bool LLViewerRegion::isNonCacheableObjectCreated(U32 local_id)
{
    if(mImpl && local_id > 0 && mImpl->mNonCacheableCreatedList.find(local_id) != mImpl->mNonCacheableCreatedList.end())
    {
        return true;
    }
    return false;
}

void LLViewerRegion::removeFromCreatedList(U32 local_id)
{
    if(mImpl && local_id > 0)
    {
        std::set<U32>::iterator iter = mImpl->mNonCacheableCreatedList.find(local_id);
        if(iter != mImpl->mNonCacheableCreatedList.end())
        {
            mImpl->mNonCacheableCreatedList.erase(iter);
        }
    }
    }

void LLViewerRegion::addToCreatedList(U32 local_id)
{
    if(mImpl && local_id > 0)
    {
        mImpl->mNonCacheableCreatedList.insert(local_id);
    }
}

// Get data packer for this object, if we have cached data
// AND the CRC matches. JC
bool LLViewerRegion::probeCache(U32 local_id, U32 crc, U32 flags, U8 &cache_miss_type)
{
    //llassert(mCacheLoaded);  This assert failes often, changing to early-out -- davep, 2010/10/18

    LLVOCacheEntry* entry = getCacheEntry(local_id, false);

    if (entry)
    {
        // we've seen this object before
        if (entry->getCRC() == crc)
        {
            // Record a hit
            mRegionCacheHitCount++;
            entry->recordHit();
            cache_miss_type = CACHE_MISS_TYPE_NONE;
            entry->setUpdateFlags(flags);

            if(entry->isState(LLVOCacheEntry::ACTIVE))
            {
                LLDrawable* drawable = (LLDrawable*)entry->getEntry()->getDrawable();
                if (drawable && drawable->getVObj())
                {
                    drawable->getVObj()->loadFlags(flags);
                }
                return true;
            }

            if(entry->isValid())
            {
                return true; //already probed
            }

            entry->setValid();
            decodeBoundingInfo(entry);

            //loadCacheMiscExtras(local_id, entry, crc);

            return true;
        }
        else
        {
            // LL_INFOS() << "CRC miss for " << local_id << LL_ENDL;

            addCacheMiss(local_id, CACHE_MISS_TYPE_CRC);
            cache_miss_type = CACHE_MISS_TYPE_CRC;
        }
    }
    else
    {   // Total miss, don't have the object in cache
        // LL_INFOS() << "Cache miss for " << local_id << LL_ENDL;
        addCacheMiss(local_id, CACHE_MISS_TYPE_TOTAL);
        cache_miss_type = CACHE_MISS_TYPE_TOTAL;
    }

    return false;
}

void LLViewerRegion::addCacheMissFull(const U32 local_id)
{
    addCacheMiss(local_id, CACHE_MISS_TYPE_TOTAL);
}

void LLViewerRegion::requestCacheMisses()
{
    if (!mCacheMissList.size())
    {
        return;
    }

    LLMessageSystem* msg = gMessageSystem;
    bool start_new_message = true;
    S32 blocks = 0;

    //send requests for all cache-missed objects
    for (CacheMissItem::cache_miss_list_t::iterator iter = mCacheMissList.begin(); iter != mCacheMissList.end(); ++iter)
    {
        if (start_new_message)
        {
            msg->newMessageFast(_PREHASH_RequestMultipleObjects);
            msg->nextBlockFast(_PREHASH_AgentData);
            msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
            msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
            start_new_message = false;
        }

        msg->nextBlockFast(_PREHASH_ObjectData);
        msg->addU8Fast(_PREHASH_CacheMissType, (*iter).mType);
        msg->addU32Fast(_PREHASH_ID, (*iter).mID);

        LL_DEBUGS("AnimatedObjects") << "Requesting cache missed object " << (*iter).mID << LL_ENDL;

        blocks++;

        if (blocks >= 255)
        {
            sendReliableMessage();
            start_new_message = true;
            blocks = 0;
        }
    }

    // finish any pending message
    if (!start_new_message)
    {
        sendReliableMessage();
    }

    mCacheDirty = true ;
    // LL_INFOS() << "KILLDEBUG Sent cache miss full " << full_count << " crc " << crc_count << LL_ENDL;
    LLViewerStatsRecorder::instance().requestCacheMissesEvent(static_cast<S32>(mCacheMissList.size()));

    mCacheMissList.clear();
}

void LLViewerRegion::dumpCache()
{
    const S32 BINS = 4;
    S32 hit_bin[BINS];
    S32 change_bin[BINS];

    S32 i;
    for (i = 0; i < BINS; ++i)
    {
        hit_bin[i] = 0;
        change_bin[i] = 0;
    }

    LLVOCacheEntry *entry;
    for(LLVOCacheEntry::vocache_entry_map_t::iterator iter = mImpl->mCacheMap.begin(); iter != mImpl->mCacheMap.end(); ++iter)
    {
        entry = iter->second ;

        S32 hits = entry->getHitCount();
        S32 changes = entry->getCRCChangeCount();

        hits = llclamp(hits, 0, BINS-1);
        changes = llclamp(changes, 0, BINS-1);

        hit_bin[hits]++;
        change_bin[changes]++;
    }

    LL_INFOS() << "Count " << mImpl->mCacheMap.size() << LL_ENDL;
    for (i = 0; i < BINS; i++)
    {
        LL_INFOS() << "Hits " << i << " " << hit_bin[i] << LL_ENDL;
    }
    for (i = 0; i < BINS; i++)
    {
        LL_INFOS() << "Changes " << i << " " << change_bin[i] << LL_ENDL;
    }
    // TODO - add overrides cache too
}

void LLViewerRegion::clearVOCacheFromMemory()
{
    // The grid cull's list holds raw entry pointers (#479): drop it before the entries.
    clear_grid_visible_entries(mImpl->mGridVisibleEntries, mImpl->mGridVisibleGen);
    mImpl->mCacheMap.clear();
}

void LLViewerRegion::unpackRegionHandshake()
{
    LLCrossingTrace::RegionTimed crossing_evt("handshake(unpack+loadObjectCache+reply)", this);   // #568
    LLMessageSystem *msg = gMessageSystem;

    U64 region_flags = 0;
    U64 region_protocols = 0;
    U8 sim_access;
    std::string sim_name;
    LLUUID sim_owner;
    bool is_estate_manager;
    F32 water_height;
    F32 billable_factor;
    LLUUID cache_id;

    msg->getU8      ("RegionInfo", "SimAccess", sim_access);
    msg->getString  ("RegionInfo", "SimName", sim_name);
    msg->getUUID    ("RegionInfo", "SimOwner", sim_owner);
    msg->getBOOL    ("RegionInfo", "IsEstateManager", is_estate_manager);
    msg->getF32     ("RegionInfo", "WaterHeight", water_height);
    msg->getF32     ("RegionInfo", "BillableFactor", billable_factor);
    msg->getUUID    ("RegionInfo", "CacheID", cache_id );

    if (msg->has(_PREHASH_RegionInfo4))
    {
        msg->getU64Fast(_PREHASH_RegionInfo4, _PREHASH_RegionFlagsExtended, region_flags);
        msg->getU64Fast(_PREHASH_RegionInfo4, _PREHASH_RegionProtocols, region_protocols);
    }
    else
    {
        U32 flags = 0;
        msg->getU32Fast(_PREHASH_RegionInfo, _PREHASH_RegionFlags, flags);
        region_flags = flags;
    }

    setRegionFlags(region_flags);
    setRegionProtocols(region_protocols);
    setSimAccess(sim_access);
    setRegionNameAndZone(sim_name);
    setOwner(sim_owner);
    setIsEstateManager(is_estate_manager);
    setWaterHeight(water_height);
    setBillableFactor(billable_factor);
    setCacheID(cache_id);

    LLUUID region_id;
    msg->getUUID("RegionInfo2", "RegionID", region_id);
    setRegionID(region_id);

    // Retrieve the CR-53 (Homestead/Land SKU) information
    S32 classID = 0;
    S32 cpuRatio = 0;
    std::string coloName;
    std::string productSKU;
    std::string productName;

    // the only reasonable way to decide if we actually have any data is to
    // check to see if any of these fields have positive sizes
    if (msg->getSize("RegionInfo3", "ColoName") > 0 ||
        msg->getSize("RegionInfo3", "ProductSKU") > 0 ||
        msg->getSize("RegionInfo3", "ProductName") > 0)
    {
        msg->getS32     ("RegionInfo3", "CPUClassID",  classID);
        msg->getS32     ("RegionInfo3", "CPURatio",    cpuRatio);
        msg->getString  ("RegionInfo3", "ColoName",    coloName);
        msg->getString  ("RegionInfo3", "ProductSKU",  productSKU);
        msg->getString  ("RegionInfo3", "ProductName", productName);

        mClassID = classID;
        mCPURatio = cpuRatio;
        mColoName = coloName;
        mProductSKU = productSKU;
        mProductName = productName;
    }

    mCentralBakeVersion = region_protocols & 1; // was (S32)gSavedSettings.getBOOL("UseServerTextureBaking");
    LLVLComposition *compp = getComposition();
    if (compp)
    {
        LLUUID tmp_id;

        bool changed = false;

        // Get the 4 textures for land
        msg->getUUID("RegionInfo", "TerrainDetail0", tmp_id);
        changed |= (tmp_id != compp->getDetailAssetID(0));
        compp->setDetailAssetID(0, tmp_id);

        msg->getUUID("RegionInfo", "TerrainDetail1", tmp_id);
        changed |= (tmp_id != compp->getDetailAssetID(1));
        compp->setDetailAssetID(1, tmp_id);

        msg->getUUID("RegionInfo", "TerrainDetail2", tmp_id);
        changed |= (tmp_id != compp->getDetailAssetID(2));
        compp->setDetailAssetID(2, tmp_id);

        msg->getUUID("RegionInfo", "TerrainDetail3", tmp_id);
        changed |= (tmp_id != compp->getDetailAssetID(3));
        compp->setDetailAssetID(3, tmp_id);

        // Get the start altitude and range values for land textures
        F32 tmp_f32;
        msg->getF32("RegionInfo", "TerrainStartHeight00", tmp_f32);
        changed |= (tmp_f32 != compp->getStartHeight(0));
        compp->setStartHeight(0, tmp_f32);

        msg->getF32("RegionInfo", "TerrainStartHeight01", tmp_f32);
        changed |= (tmp_f32 != compp->getStartHeight(1));
        compp->setStartHeight(1, tmp_f32);

        msg->getF32("RegionInfo", "TerrainStartHeight10", tmp_f32);
        changed |= (tmp_f32 != compp->getStartHeight(2));
        compp->setStartHeight(2, tmp_f32);

        msg->getF32("RegionInfo", "TerrainStartHeight11", tmp_f32);
        changed |= (tmp_f32 != compp->getStartHeight(3));
        compp->setStartHeight(3, tmp_f32);


        msg->getF32("RegionInfo", "TerrainHeightRange00", tmp_f32);
        changed |= (tmp_f32 != compp->getHeightRange(0));
        compp->setHeightRange(0, tmp_f32);

        msg->getF32("RegionInfo", "TerrainHeightRange01", tmp_f32);
        changed |= (tmp_f32 != compp->getHeightRange(1));
        compp->setHeightRange(1, tmp_f32);

        msg->getF32("RegionInfo", "TerrainHeightRange10", tmp_f32);
        changed |= (tmp_f32 != compp->getHeightRange(2));
        compp->setHeightRange(2, tmp_f32);

        msg->getF32("RegionInfo", "TerrainHeightRange11", tmp_f32);
        changed |= (tmp_f32 != compp->getHeightRange(3));
        compp->setHeightRange(3, tmp_f32);

        // If this is an UPDATE (params already ready, we need to regenerate
        // all of our terrain stuff, by
        if (compp->getParamsReady())
        {
            // Update if the land changed
            if (changed)
            {
                getLand().dirtyAllPatches();
            }
        }
        else
        {
            compp->setParamsReady();
        }

        std::string cap = getCapability("ModifyRegion"); // needed for queueQuery
        if (cap.empty())
        {
            LLFloaterRegionInfo::sRefreshFromRegion(this);
        }
        else
        {
            LLPBRTerrainFeatures::queueQuery(*this, [](LLUUID region_id, bool success, const LLModifyRegion& composition_changes)
            {
                if (!success) { return; }
                LLViewerRegion* region = LLWorld::getInstance()->getRegionFromID(region_id);
                if (!region) { return; }
                LLVLComposition* compp = region->getComposition();
                if (!compp) { return; }
                compp->apply(composition_changes);
                LLFloaterRegionInfo::sRefreshFromRegion(region);
            });
        }
    }


    // Now that we have the name, we can load the cache file
    // off disk. The reply goes out once it is loaded.
    const LLHost sender = msg->getSender();
    loadObjectCache(sender);
}

// After loading cache, signal that simulator can start
// sending data.
void LLViewerRegion::sendRegionHandshakeReply(const LLHost& host)
{
    // TODO: Send all upstream viewer->sim handshake info here.
    LLMessageSystem* msg = gMessageSystem;
    msg->newMessage("RegionHandshakeReply");
    msg->nextBlock("AgentData");
    msg->addUUID("AgentID", gAgent.getID());
    msg->addUUID("SessionID", gAgent.getSessionID());
    msg->nextBlock("RegionInfo");

    U32 flags = 0;
    flags |= REGION_HANDSHAKE_SUPPORTS_SELF_APPEARANCE;

    if(sVOCacheCullingEnabled)
    {
        flags |= 0x00000001; //set the bit 0 to be 1 to ask sim to send all cacheable objects.
    }
    if(mImpl->mCacheMap.empty())
    {
        flags |= 0x00000002; //set the bit 1 to be 1 to tell sim the cache file is empty, no need to send cache probes.
    }
    msg->addU32("Flags", flags );
    msg->sendReliable(host);

    mRegionTimer.reset(); //reset region timer.
    mHandshakeReplyAt = LLFrameTimer::getElapsedSeconds();   // #850
}

// static
void LLViewerRegionImpl::buildCapabilityNames(LLSD& capabilityNames)
{
    capabilityNames.append("AbuseCategories");
    capabilityNames.append("AcceptFriendship");
    capabilityNames.append("AcceptGroupInvite"); // ReadOfflineMsgs recieved messages only!!!
    capabilityNames.append("AgentPreferences");
    capabilityNames.append("AgentProfile");
    capabilityNames.append("AgentState");
    capabilityNames.append("AttachmentResources");
    capabilityNames.append("AvatarPickerSearch");
    capabilityNames.append("AvatarRenderInfo");
    capabilityNames.append("CharacterProperties");
    capabilityNames.append("ChatSessionRequest");
    capabilityNames.append("CopyInventoryFromNotecard");
    capabilityNames.append("CreateInventoryCategory");
    capabilityNames.append("DeclineFriendship");
    capabilityNames.append("DeclineGroupInvite"); // ReadOfflineMsgs recieved messages only!!!
    capabilityNames.append("DispatchRegionInfo");
    capabilityNames.append("DirectDelivery");
    capabilityNames.append("EnvironmentSettings");
    capabilityNames.append("EstateAccess");
    capabilityNames.append("EstateChangeInfo");
    capabilityNames.append("EventQueueGet");
    capabilityNames.append("ExtEnvironment");

    capabilityNames.append("FetchLib2");
    capabilityNames.append("FetchLibDescendents2");
    capabilityNames.append("FetchInventory2");
    capabilityNames.append("FetchInventoryDescendents2");
    capabilityNames.append("IncrementCOFVersion");
    capabilityNames.append("RequestTaskInventory");
    AISAPI::getCapNames(capabilityNames);

    capabilityNames.append("InterestList");

    capabilityNames.append("InventoryThumbnailUpload");
    capabilityNames.append("GetDisplayNames");
    capabilityNames.append("GetExperiences");
    capabilityNames.append("AgentExperiences");
    capabilityNames.append("FindExperienceByName");
    capabilityNames.append("GetExperienceInfo");
    capabilityNames.append("GetAdminExperiences");
    capabilityNames.append("GetCreatorExperiences");
    capabilityNames.append("ExperiencePreferences");
    capabilityNames.append("GroupExperiences");
    capabilityNames.append("UpdateExperience");
    capabilityNames.append("IsExperienceAdmin");
    capabilityNames.append("IsExperienceContributor");
    capabilityNames.append("RegionExperiences");
    capabilityNames.append("ExperienceQuery");
    capabilityNames.append("GetMetadata");
    capabilityNames.append("GetObjectCost");
    capabilityNames.append("GetObjectPhysicsData");
    capabilityNames.append("GroupAPIv1");
    capabilityNames.append("GroupMemberData");
    capabilityNames.append("GroupProposalBallot");
    capabilityNames.append("HomeLocation");
    capabilityNames.append("LandResources");
    capabilityNames.append("LSLSyntax");
    capabilityNames.append("MapLayer");
    capabilityNames.append("MapLayerGod");
    capabilityNames.append("MeshUploadFlag");
    capabilityNames.append("ModifyMaterialParams");
    capabilityNames.append("ModifyRegion");
    capabilityNames.append("NavMeshGenerationStatus");
    capabilityNames.append("NewFileAgentInventory");
    capabilityNames.append("ObjectAnimation");
    capabilityNames.append("ObjectMedia");
    capabilityNames.append("ObjectMediaNavigate");
    capabilityNames.append("ObjectNavMeshProperties");
    capabilityNames.append("ParcelPropertiesUpdate");
    capabilityNames.append("ParcelVoiceInfoRequest");
    capabilityNames.append("ProductInfoRequest");
    capabilityNames.append("ProvisionVoiceAccountRequest");
    capabilityNames.append("VoiceSignalingRequest");
    capabilityNames.append("ReadOfflineMsgs"); // Requires to respond reliably: AcceptFriendship, AcceptGroupInvite, DeclineFriendship, DeclineGroupInvite
    capabilityNames.append("RegionObjects");
    capabilityNames.append("RegionSchedule");
    capabilityNames.append("RemoteParcelRequest");
    capabilityNames.append("RenderMaterials");
    capabilityNames.append("RequestTextureDownload");
    capabilityNames.append("ResourceCostSelected");
    capabilityNames.append("RetrieveNavMeshSrc");
    capabilityNames.append("SearchStatRequest");
    capabilityNames.append("SearchStatTracking");
    capabilityNames.append("SendPostcard");
    capabilityNames.append("SendUserReport");
    capabilityNames.append("SendUserReportWithScreenshot");
    capabilityNames.append("ServerReleaseNotes");
    capabilityNames.append("SetDisplayName");
    capabilityNames.append("SimConsoleAsync");
    capabilityNames.append("SimulatorFeatures");
    capabilityNames.append("StartGroupProposal");
    capabilityNames.append("TerrainNavMeshProperties");
    capabilityNames.append("TextureStats");
    capabilityNames.append("UntrustedSimulatorMessage");
    capabilityNames.append("UpdateAgentInformation");
    capabilityNames.append("UpdateAgentLanguage");
    capabilityNames.append("UpdateAvatarAppearance");
    capabilityNames.append("UpdateGestureAgentInventory");
    capabilityNames.append("UpdateGestureTaskInventory");
    capabilityNames.append("UpdateNotecardAgentInventory");
    capabilityNames.append("UpdateNotecardTaskInventory");
    capabilityNames.append("UpdateScriptAgent");
    capabilityNames.append("UpdateScriptTask");
    capabilityNames.append("UpdateSettingsAgentInventory");
    capabilityNames.append("UpdateSettingsTaskInventory");
    capabilityNames.append("UploadAgentProfileImage");
    capabilityNames.append("UpdateMaterialAgentInventory");
    capabilityNames.append("UpdateMaterialTaskInventory");
    capabilityNames.append("UploadBakedTexture");
    capabilityNames.append("UserInfo");
    capabilityNames.append("ViewerAsset");
    capabilityNames.append("ViewerBenefits");
    capabilityNames.append("ViewerMetrics");
    capabilityNames.append("ViewerStartAuction");
    capabilityNames.append("ViewerStats");

    // Please add new capabilities alphabetically to reduce
    // merge conflicts.
}

void LLViewerRegion::cancelSeedCapabilities()
{
    if (auto adapter = mImpl->mSeedAdapter.lock())
    {
        try { adapter->cancelSuspendedOperation(); }
        catch (const std::bad_alloc&) { /* Retained HTTP completion retires the fenced worker. */ }
    }
}

void LLViewerRegion::setSeedCapability(const std::string& url)
{
    using namespace LLSeedCapabilities;
    if (mDead || LLApp::isExiting() || gDisconnected) return;
    const std::string_view current(mImpl->mSeedURL.data(), mImpl->mSeedURLSize);
    if (current == url && !url.empty())
    {
        if (gAgent.getRegion() == this) promoteSeedCapabilities();
        serviceSeedCapabilities(); // completed full seed is a no-op; never SH-3895 recheck
        return;
    }
    mImpl->mSeedURLSize = 0;
    mImpl->mSeedClient.retire();
    mImpl->mCapabilities.clear();
    mCapURLMappings.clear();
    mViewerAssetUrl.clear();
    mImpl->mHost.setUntrustedSimulatorCap("");
    mSimulatorFeaturesReceived = false;
    mImpl->mFeaturePending = false;
    mImpl->mFeatureStartFailures = 0;
    mImpl->mFeatureNextDue = 0;
    setCapabilitiesReceived(false);
    delete mImpl->mEventPoll;
    mImpl->mEventPoll = nullptr;
    mImpl->mSeedEventURL.clear();
    if (!url.empty() && url.size() <= MAX_URL_BYTES)
    {
        for (size_t i = 0; i < url.size(); ++i) mImpl->mSeedURL[i] = url[i];
        mImpl->mSeedURLSize = url.size();
        mImpl->mSeedClient.newSeed(next_seed_serial(), LLNetworkMetrics::nowUsec(), gAgent.getRegion() == this);
        mImpl->mSeedErrorLogged = false;
    }
    const auto handle = getHandle();
    const auto generation = mImpl->mSeedClient.generation();
    const auto expected = this;
    cancelSeedCapabilities(); // may resume old work: no borrowed impl after this call
    if (!LLWorld::instanceExists()) return;
    // A cancellation can run callbacks; find the region again by stable identity.
    // This method's caller already allowed dispatch in the original seed path.
    auto region = LLWorld::getInstance()->getRegionFromHandle(handle);
    if (region != expected || region->mDead || region->mImpl->mSeedClient.generation() != generation) return;
    if (!region->mImpl->mSeedURLSize) { region->setCapabilitiesError(); return; }
    region->serviceSeedCapabilities();
}

void LLViewerRegion::promoteSeedCapabilities()
{
    if (mDead || gAgent.getRegion() != this || LLApp::isExiting() || gDisconnected) return;
    mImpl->mSeedClient.promote(LLNetworkMetrics::nowUsec());
    // Mark only: the LLAgent assignment boundary must not dispatch/yield while
    // coordinate-frame and region-changed processing still owns caller state.
}

void LLViewerRegion::serviceSeedClients()
{
    // Called only at normal/paced transport safe points, after borrowed world
    // iteration and message-checker scopes have ended. No new queue or timer.
    static bool servicing = false;
    static size_t cursor = 0;
    if (!on_main_thread() || servicing || LLApp::isExiting() || gDisconnected || gDoDisconnect ||
        !LLWorld::instanceExists() || STATE_WORLD_INIT > LLStartUp::getStartupState()) return;
    servicing = true;
    struct Reset { bool& flag; ~Reset() { flag = false; } } reset{servicing};
    struct Identity { U64 handle, generation; LLViewerRegion* expected; };
    std::array<Identity, LLSeedCapabilities::MAX_WORKERS> snapshot{};
    size_t count = 0;
    {
        const auto& regions = LLWorld::getInstance()->getRegionList();
        // Snapshot without any dispatch. Prefer the current agent, then rotate
        // a bounded child window so a large world cannot starve later entries.
        for (auto region : regions)
            if (region == gAgent.getRegion())
            {
                snapshot[count++] = {region->getHandle(), region->mImpl->mSeedClient.generation(), region};
                break;
            }
        if (!regions.empty())
        {
            cursor %= regions.size();
            auto iter = regions.begin();
            for (size_t skipped = 0; skipped < cursor; ++skipped) ++iter;
            const size_t limit = (std::min)(regions.size(), snapshot.size());
            for (size_t scanned = 0; scanned < limit && count < snapshot.size(); ++scanned)
            {
                auto region = *iter;
                if (region != gAgent.getRegion())
                    snapshot[count++] = {region->getHandle(), region->mImpl->mSeedClient.generation(), region};
                if (++iter == regions.end()) iter = regions.begin();
                if (++cursor == regions.size()) cursor = 0;
            }
        }
    } // No list, iterator or borrowed region state survives into dispatch.
    for (size_t index = 0; index < count; ++index)
    {
        if (LLApp::isExiting() || gDisconnected || gDoDisconnect || !LLWorld::instanceExists()) return;
        const auto identity = snapshot[index];
        auto region = LLWorld::getInstance()->getRegionFromHandle(identity.handle);
        if (region != identity.expected || region->mDead ||
            region->mImpl->mSeedClient.generation() != identity.generation) continue;
        try { region->serviceSeedCapabilities(); }
        catch (const std::bad_alloc&) { /* Derived work remains bounded by its client budget. */ }
    }
}

void LLViewerRegion::serviceSeedCapabilities()
{
    if (mDead || LLApp::isExiting() || gDisconnected) return;
    auto now = LLNetworkMetrics::nowUsec();
    if (!mImpl->mSeedClient.due(now))
    {
        if (mImpl->mSeedClient.stopped() && !mImpl->mSeedErrorLogged)
        {
            mImpl->mSeedErrorLogged = true;
            setCapabilitiesError();
            LL_WARNS("Capabilities") << "Seed retry/admission budget exhausted" << LL_ENDL;
            cancelSeedCapabilities();
            return;
        }
        if (mImpl->mFeaturePending && now >= mImpl->mFeatureNextDue) launchSimulatorFeatures();
        return;
    }
    launchSeedRequest(); // last operation: dispatch may yield or destroy the owner
}

void LLViewerRegion::launchSeedRequest()
{
    const U64 handle = getHandle();
    const U64 serial = next_seed_serial();
    const U64 generation = mImpl->mSeedClient.generation();
    const auto now = LLNetworkMetrics::nowUsec();
    if (!mImpl->mSeedClient.acquireWorker(serial, now)) return;
    if (!sSeedWorkers.acquire(serial))
    {
        mImpl->mSeedClient.releaseWorker(serial);
        mImpl->mSeedClient.defer(now);
        return;
    }
    const auto launched = LLCoros::instance().tryLaunch("SeedCapabilities", [handle, serial, generation]
    {
        LLViewerRegionImpl::requestBaseCapabilitiesCoro(handle, serial, generation);
    });
    if (launched.status == LLCoros::LaunchStatus::Started) return;
    sSeedWorkers.release(serial);
    // Even a failed dispatch boundary must not dereference the initiating this.
    if (auto region = LLViewerRegionImpl::seedRegion(handle, serial, generation))
        region->mImpl->mSeedClient.startFailed(serial, LLNetworkMetrics::nowUsec(),
            launched.status == LLCoros::LaunchStatus::NotStartedAllocation);
}

S32 LLViewerRegion::getNumSeedCapRetries()
{
    return static_cast<S32>(mImpl->mSeedClient.attempts());
}

void LLViewerRegion::stageSeedCapabilities(const LLSD& result, const LLSD& requested)
{
    using namespace LLSeedCapabilities;
    CapabilityMap caps(mImpl->mCapabilities); // preserve valid child grants on a full upgrade
    caps["Seed"] = std::string(mImpl->mSeedURL.data(), mImpl->mSeedURLSize);
    for (auto item = requested.beginArray(); item != requested.endArray(); ++item)
    {
        const auto& name = item->asStringRef();
        const auto& value = result[name];
        if (value.isString() && !value.asStringRef().empty() && value.asStringRef().size() <= MAX_URL_BYTES)
            caps[name] = value.asStringRef();
    }
    if (caps.size() > MAX_CAPS) throw std::bad_alloc();
    url_mapping_t mappings;
    for (const auto& cap : caps) mappings.emplace(get_base_cap_url(cap.second), cap.first);
    std::string asset;
    auto found = caps.find("ViewerAsset");
    if (found != caps.end()) asset = found->second;
    // Preserve the existing test override, with a strict bound on its input.
    if (const char* overrideURL = getenv("VIEWERASSET"))
    {
        size_t length = 0;
        while (length <= MAX_URL_BYTES && overrideURL[length]) ++length;
        if (length <= MAX_URL_BYTES) asset.assign(overrideURL, length);
    }
    // All map/string construction precedes commit; no callbacks/yield in this block.
    mImpl->mCapabilities.swap(caps);
    mCapURLMappings.swap(mappings);
    mViewerAssetUrl.swap(asset);
    found = mImpl->mCapabilities.find("UntrustedSimulatorMessage");
    mImpl->mHost.setUntrustedSimulatorCap(found == mImpl->mCapabilities.end() ? "" : found->second);
}

bool LLViewerRegion::isSpecialCapabilityName(const std::string &name)
{
    return name == "EventQueueGet" || name == "UntrustedSimulatorMessage";
}

std::string LLViewerRegion::getCapability(const std::string& name) const
{
    if (mDead || !mImpl->mSeedClient.live()) return "";
    if (name == "Seed") return std::string(mImpl->mSeedURL.data(), mImpl->mSeedURLSize);
    if (!capabilitiesReceived() && (name!=std::string("Seed")) && (name!=std::string("ObjectMedia")))
    {
        LL_WARNS() << "getCapability called before caps received for " << LLSafeLog::capabilityName(name) << LL_ENDL;
    }

    CapabilityMap::const_iterator iter = mImpl->mCapabilities.find(name);
    if(iter == mImpl->mCapabilities.end())
    {
        return "";
    }

    return iter->second;
}

bool LLViewerRegion::isCapabilityAvailable(const std::string& name) const
{
    if (mDead || !mImpl->mSeedClient.live()) return false;
    if (!capabilitiesReceived() && (name!=std::string("Seed")) && (name!=std::string("ObjectMedia")))
    {
        LL_WARNS() << "isCapabilityAvailable called before caps received for " << LLSafeLog::capabilityName(name) << LL_ENDL;
    }

    CapabilityMap::const_iterator iter = mImpl->mCapabilities.find(name);
    if(iter == mImpl->mCapabilities.end())
    {
        return false;
    }

    return true;
}

std::set<std::string> LLViewerRegion::getCapURLNames(const std::string &cap_url)
{
    std::set<std::string> url_capnames;
    if(mCapURLMappings.count(cap_url) > 0)
    {
        auto range = mCapURLMappings.equal_range(cap_url);

        for (url_mapping_t::iterator iter = range.first; iter != range.second; ++iter)
        {
            url_capnames.insert(iter->second);
        }
    }
    return url_capnames;
}


bool LLViewerRegion::isCapURLMapped(const std::string &cap_url)
{
    return (mCapURLMappings.count(cap_url) > 0);
}

std::set<std::string> LLViewerRegion::getAllCaps()
{
    std::set<std::string> url_capnames;
    for (auto& capability : mImpl->mCapabilities)
    {
        url_capnames.insert(capability.first);
    }
    return url_capnames;
}

bool LLViewerRegion::fullCapabilitiesReceived() const
{
    return !mDead && mImpl->mSeedClient.live() && !mImpl->mSeedClient.stopped() &&
        mCapabilitiesState == CAPABILITIES_STATE_RECEIVED && mImpl->mSeedClient.full();
}

bool LLViewerRegion::capabilitiesReceived() const
{
    return fullCapabilitiesReceived() || (!mDead && mImpl->mSeedClient.live() && !mImpl->mSeedClient.stopped() &&
        mCapabilitiesState == CAPABILITIES_STATE_CHILD_RECEIVED &&
        !mImpl->mSeedClient.wantedFull() && gAgent.getRegion() != this);
}

bool LLViewerRegion::hasEventPoll() const
{
    return mImpl->mEventPoll != nullptr;
}

bool LLViewerRegion::capabilitiesError() const
{
    return mCapabilitiesState == CAPABILITIES_STATE_ERROR;
}

void LLViewerRegion::setCapabilitiesReceived(bool received)
{
    if (!received) { mCapabilitiesState = CAPABILITIES_STATE_INIT; return; }
    caps_received_signal_t ready;
    LLCrossingTrace::regionEvent("caps_received " + LLCrossingTrace::regionLabel(this));
    ready.swap(mCapabilitiesReceivedSignal);
    publishSeedReady(ready);
}

void LLViewerRegion::publishSeedReady(caps_received_signal_t& ready)
{
    const auto handle = getHandle();
    const auto generation = mImpl->mSeedClient.generation();
    const auto expected = this;
    const auto regionID = getRegionID(); // listeners may retire the owning region
    mCapabilitiesState = mImpl->mSeedClient.full() ? CAPABILITIES_STATE_RECEIVED : CAPABILITIES_STATE_CHILD_RECEIVED;
    mCapsReceivedAt = LLFrameTimer::getElapsedSeconds();
    ready(regionID, this);

    if (!LLWorld::instanceExists()) return;
    auto region = LLWorld::getInstance()->getRegionFromHandle(handle);
    if (region != expected || region->mDead || region->mImpl->mSeedClient.generation() != generation) return;
    if (region->fullCapabilitiesReceived() && gAgent.getRegion() == region) LLFloaterPermsDefault::sendInitialPerms();
    if (!LLWorld::instanceExists()) return;
    region = LLWorld::getInstance()->getRegionFromHandle(handle);
    if (region != expected || region->mDead || region->mImpl->mSeedClient.generation() != generation) return;
    region->setInterestListMode(gAgent.getInterestListMode()); // last possible dispatch
}

void LLViewerRegion::setCapabilitiesError()
{
    mCapabilitiesState = CAPABILITIES_STATE_ERROR;
}

boost::signals2::connection LLViewerRegion::setCapabilitiesReceivedCallback(const caps_received_signal_t::slot_type& cb)
{
    return mCapabilitiesReceivedSignal.connect(cb);
}

void LLViewerRegion::logActiveCapabilities() const
{
    log_capabilities(mImpl->mCapabilities);
}


bool LLViewerRegion::requestPostCapability(const std::string& capName, LLSD& postData,
    const httpCallback_t& cbSuccess, const httpCallback_t& cbFailure, size_t callbackBytes)
{
    using Adapter = LLCoreHttpUtil::HttpCoroutineAdapter;
    auto admission = LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    try
    {
        const std::string url = getCapability(capName);
        admission = Adapter::tryCallbackHttpPost(url, gAgent.getAgentPolicy(), postData, cbSuccess, cbFailure, callbackBytes);
    }
    catch (const std::bad_alloc&) {} // URL lookup failed before source admission
    Adapter::reportCallbackHttpRefusal(admission, cbFailure);
    return admission.accepted();
}

bool LLViewerRegion::requestGetCapability(const std::string& capName,
    const httpCallback_t& cbSuccess, const httpCallback_t& cbFailure, size_t callbackBytes)
{
    using Adapter = LLCoreHttpUtil::HttpCoroutineAdapter;
    auto admission = LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    try
    {
        const std::string url = getCapability(capName);
        admission = Adapter::tryCallbackHttpGet(url, gAgent.getAgentPolicy(), cbSuccess, cbFailure, callbackBytes);
    }
    catch (const std::bad_alloc&) {} // URL lookup failed before source admission
    Adapter::reportCallbackHttpRefusal(admission, cbFailure);
    return admission.accepted();
}

bool LLViewerRegion::requestDelCapability(const std::string& capName,
    const httpCallback_t& cbSuccess, const httpCallback_t& cbFailure, size_t callbackBytes)
{
    using Adapter = LLCoreHttpUtil::HttpCoroutineAdapter;
    auto admission = LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    try
    {
        const std::string url = getCapability(capName);
        admission = Adapter::tryCallbackHttpDel(url, gAgent.getAgentPolicy(), cbSuccess, cbFailure, callbackBytes);
    }
    catch (const std::bad_alloc&) {} // URL lookup failed before source admission
    Adapter::reportCallbackHttpRefusal(admission, cbFailure);
    return admission.accepted();
}

void LLViewerRegion::setInterestListMode(const std::string &new_mode)
{
    if (new_mode != mInterestListMode)
    {
        mInterestListMode = new_mode;

        if (mInterestListMode != IL_MODE_DEFAULT && mInterestListMode != IL_MODE_360)
        {
            LL_WARNS("360Capture") << "Region " << getRegionID() << " setInterestListMode() invalid interest list mode: "
                << mInterestListMode << ", setting to default" << LL_ENDL;
            mInterestListMode = IL_MODE_DEFAULT;
        }

        LLSD body;
        body["mode"] = mInterestListMode;
        if (requestPostCapability("InterestList", body,
                                  [](const LLSD &response) {
                                      LL_DEBUGS("360Capture") << "InterestList capability responded: \n"
                                          << "response fields=" << response.size() << LL_ENDL;
                                  }))
        {
            LL_DEBUGS("360Capture") << "Region " << getRegionID()
                                    << " Successfully posted an InterestList capability request with payload: \n"
                                    << "payload fields=" << body.size() << LL_ENDL;
        }
        else
        {
            LL_WARNS("360Capture") << "Region " << getRegionID()
                                   << " Unable to post an InterestList capability request with payload: \n"
                                   << "payload fields=" << body.size() << LL_ENDL;
        }
    }
    else
    {
        LL_DEBUGS("360Capture") << "Region " << getRegionID() << "No change, skipping Interest List mode POST to "
                                << new_mode << " mode" << LL_ENDL;
    }
}


void LLViewerRegion::resetInterestList()
{
    if (requestDelCapability("InterestList", [](const LLSD &response) {
                            LL_DEBUGS("360Capture") << "InterestList capability DEL responded: \n" << "response fields=" << response.size() << LL_ENDL;
                        }))
    {
        LL_DEBUGS("360Capture") << "Region " << getRegionID() << " Successfully reset InterestList capability" << LL_ENDL;
    }
    else
    {
        LL_WARNS("360Capture") << "Region " << getRegionID() << " Unable to DEL InterestList capability request" << LL_ENDL;
    }
}


LLVOCachePartition* LLViewerRegion::getVOCachePartition()
{
    return mImpl ? mImpl->mVOCachePartition : nullptr;
}

// the viewer can not yet distinquish between normal- and estate-owned objects
// so we collapse these two bits and enable the UI if either are set
const U64 ALLOW_RETURN_ENCROACHING_OBJECT = REGION_FLAGS_ALLOW_RETURN_ENCROACHING_OBJECT
                                            | REGION_FLAGS_ALLOW_RETURN_ENCROACHING_ESTATE_OBJECT;

bool LLViewerRegion::objectIsReturnable(const LLVector3& pos, const std::vector<LLBBox>& boxes) const
{
    return (mParcelOverlay != NULL)
        && (mParcelOverlay->isOwnedSelf(pos)
            || mParcelOverlay->isOwnedGroup(pos)
            || (getRegionFlag(ALLOW_RETURN_ENCROACHING_OBJECT)
                && mParcelOverlay->encroachesOwned(boxes)) );
}

bool LLViewerRegion::childrenObjectReturnable( const std::vector<LLBBox>& boxes ) const
{
    bool result = false;
    result = ( mParcelOverlay && mParcelOverlay->encroachesOnUnowned( boxes ) ) ? 1 : 0;
    return result;
}

bool LLViewerRegion::objectsCrossParcel(const std::vector<LLBBox>& boxes) const
{
    return mParcelOverlay && mParcelOverlay->encroachesOnNearbyParcel(boxes);
}

void LLViewerRegion::getNeighboringRegions( std::vector<LLViewerRegion*>& uniqueRegions )
{
    mImpl->mLandp->getNeighboringRegions( uniqueRegions );
}
void LLViewerRegion::getNeighboringRegionsStatus( std::vector<S32>& regions )
{
    mImpl->mLandp->getNeighboringRegionsStatus( regions );
}
void LLViewerRegion::showReleaseNotes()
{
    std::string url = this->getCapability("ServerReleaseNotes");

    if (url.empty()) {
        // HACK haven't received the capability yet, we'll wait until
        // it arives.
        mReleaseNotesRequested = true;
        return;
    }

    LLWeb::loadURL(url);
    mReleaseNotesRequested = false;
}

std::string LLViewerRegion::getDescription() const
{
    return stringize(*this);
}

bool LLViewerRegion::meshUploadEnabled() const
{
    return (mSimulatorFeatures.has("MeshUploadEnabled") &&
        mSimulatorFeatures["MeshUploadEnabled"].asBoolean());
}

bool LLViewerRegion::bakesOnMeshEnabled() const
{
    return (mSimulatorFeatures.has("BakesOnMeshEnabled") &&
        mSimulatorFeatures["BakesOnMeshEnabled"].asBoolean());
}

bool LLViewerRegion::dynamicPathfindingEnabled() const
{
    return ( mSimulatorFeatures.has("DynamicPathfindingEnabled") &&
             mSimulatorFeatures["DynamicPathfindingEnabled"].asBoolean());
}

bool LLViewerRegion::avatarHoverHeightEnabled() const
{
    if (mSimulatorFeaturesReceived)
    {
        return ( mSimulatorFeatures.has("AvatarHoverHeightEnabled") &&
                 mSimulatorFeatures["AvatarHoverHeightEnabled"].asBoolean());
    }
    // Fallback when SimulatorFeatures fails transiently (e.g. login HTTP 503)
    // after seed capabilities have already granted AgentPreferences.
    return !getCapability("AgentPreferences").empty();
}

bool LLViewerRegion::gameControlEnabled() const
{
    // SimulatorFeatures flag for the game_control event (protocol per LL viewer PR #6202)
    return ( mSimulatorFeatures.has("GameControlEnabled") &&
             mSimulatorFeatures["GameControlEnabled"].asBoolean());
}

/* Static Functions */

void log_capabilities(const CapabilityMap &capmap)
{
    S32 count = 0;
    CapabilityMap::const_iterator iter;
    for (iter = capmap.begin(); iter != capmap.end(); ++iter, ++count)
    {
        if (!iter->second.empty())
        {
            LL_INFOS() << "log_capabilities: " << LLSafeLog::capabilityName(iter->first) << " host " << LLSafeLog::host(iter->second) << LL_ENDL;
        }
    }
    LL_INFOS() << "log_capabilities: Dumped " << count << " entries." << LL_ENDL;
}
void LLViewerRegion::resetMaterialsCapThrottle()
{
    F32 requests_per_sec =  1.0f; // original default;
    if (   mSimulatorFeatures.has("RenderMaterialsCapability")
        && mSimulatorFeatures["RenderMaterialsCapability"].isReal() )
    {
        requests_per_sec = (F32)mSimulatorFeatures["RenderMaterialsCapability"].asReal();
        if ( requests_per_sec == 0.0f )
        {
            requests_per_sec = 1.0f;
            LL_WARNS("Materials")
                << "region '" << getName()
                << "' returned zero for RenderMaterialsCapability; using default "
                << requests_per_sec << " per second"
                << LL_ENDL;
        }
        LL_DEBUGS("Materials") << "region '" << getName()
                               << "' RenderMaterialsCapability " << requests_per_sec
                               << LL_ENDL;
    }
    else
    {
        LL_DEBUGS("Materials")
            << "region '" << getName()
            << "' did not return RenderMaterialsCapability, using default "
            << requests_per_sec << " per second"
            << LL_ENDL;
    }

    mMaterialsCapThrottleTimer.resetWithExpiry( 1.0f / requests_per_sec );
}

U32 LLViewerRegion::getMaxMaterialsPerTransaction() const
{
    U32 max_entries = 50; // original hard coded default
    if (   mSimulatorFeatures.has( "MaxMaterialsPerTransaction" )
        && mSimulatorFeatures[ "MaxMaterialsPerTransaction" ].isInteger())
    {
        max_entries = mSimulatorFeatures[ "MaxMaterialsPerTransaction" ].asInteger();
    }
    return max_entries;
}

std::string LLViewerRegion::getSimHostName()
{
    if (mSimulatorFeaturesReceived)
    {
        return mSimulatorFeatures.has("HostName") ? mSimulatorFeatures["HostName"].asString() : getHost().getHostName();
    }
    return std::string("...");
}

void LLViewerRegion::applyCacheMiscExtras(LLViewerObject* obj)
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_DISPLAY;
    llassert(obj);

    U32 local_id = obj->getLocalID();
    auto iter = mImpl->mGLTFOverridesLLSD.find(local_id);
    if (iter != mImpl->mGLTFOverridesLLSD.end())
    {
        // UUID can be inserted null, so backfill the UUID if it was left empty
        if (iter->second.mObjectId.isNull())
        {
            iter->second.mObjectId = obj->getID();
        }
        llassert(iter->second.mGLTFMaterial.size() == iter->second.mSides.size());

        for (auto& side : iter->second.mGLTFMaterial)
        {
            obj->setTEGLTFMaterialOverride(side.first, side.second);
        }
    }
}


U32 LLViewerRegion::getChatRange() const
{
     return mSayRange;
}

U32 LLViewerRegion::getShoutRange() const
{
    return mShoutRange;
}

U32 LLViewerRegion::getWhisperRange() const
{
    return mWhisperRange;
}

