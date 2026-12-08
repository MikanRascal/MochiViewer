/**
 * @file llviewerassetstorage.h
 * @brief Class for loading asset data to/from an external source.
 *
 * $LicenseInfo:firstyear=2003&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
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

#ifndef LLVIEWERASSETSTORAGE_H
#define LLVIEWERASSETSTORAGE_H

#include "llassetstorage.h"
#include "llcorehttputil.h"
#include <deque>

class LLFileSystem;

class LLViewerAssetRequest;

class LLViewerAssetStorage : public LLAssetStorage
{
public:
    LLViewerAssetStorage(LLMessageSystem *msg, LLXferManager *xfer, const LLHost &upstream_host);

    LLViewerAssetStorage(LLMessageSystem *msg, LLXferManager *xfer);

    ~LLViewerAssetStorage();

    void storeAssetData(
        const LLTransactionID& tid,
        LLAssetType::EType atype,
        LLStoreAssetCallback callback,
        void* user_data,
        bool temp_file = false,
        bool is_priority = false,
        bool store_local = false,
        bool user_waiting=false,
        F64Seconds timeout=LL_ASSET_STORAGE_TIMEOUT) override;

    void storeAssetData(
        const std::string& filename,
        const LLTransactionID& tid,
        LLAssetType::EType type,
        LLStoreAssetCallback callback,
        void* user_data,
        bool temp_file = false,
        bool is_priority = false,
        bool user_waiting=false,
        F64Seconds timeout=LL_ASSET_STORAGE_TIMEOUT) override;

    // Native legacy admission: refusal retains callback/source and performs no
    // send. Default callback contract is bounded metadata/nonowning references;
    // declare any additional owning graph with retainedBytes.
    LLAdmission tryStoreAssetData(const LLTransactionID& tid, LLAssetType::EType type,
        const LLStoreAssetCallback& callback, void* user_data, bool temp_file = false,
        bool is_priority = false, bool store_local = false, bool user_waiting = false,
        F64Seconds timeout = LL_ASSET_STORAGE_TIMEOUT, size_t retainedBytes = 0) override;
    LLAdmission tryStoreAssetData(const std::string& filename, const LLTransactionID& tid,
        LLAssetType::EType type, const LLStoreAssetCallback& callback, void* user_data,
        bool temp_file = false, bool is_priority = false, bool user_waiting = false,
        F64Seconds timeout = LL_ASSET_STORAGE_TIMEOUT, size_t retainedBytes = 0) override;


protected:
    void _queueDataRequest(const LLUUID& uuid,
                           LLAssetType::EType type,
                           LLGetAssetCallback callback,
                           void *user_data,
                           bool duplicate,
                           bool is_priority) override;

    void queueRequestHttp(const LLUUID& uuid,
                          LLAssetType::EType type,
                          LLGetAssetCallback callback,
                          void *user_data,
                          bool duplicate,
                          bool is_priority);

    void assetRequestCoro(const LLUUID uuid, LLAssetType::EType atype);

    // Reads past the asset pool's queue (a login with hundreds of gestures, each with its
    // animations and sounds) wait here instead of failing: a refused READ is safe to admit
    // later, and the legacy callers (gestures, sounds, notecards) never ask again. Drained in
    // order from checkForTimeouts as the pool frees up. Bounded: past kMaxDeferredReads the
    // read fails as before.
public:
    void checkForTimeouts() override;
protected:
    // Hand a registered pending read to the asset pool; false when the pool refused it.
    bool enqueueRead(const LLUUID& uuid, LLAssetType::EType atype, LLViewerAssetRequest* pending, LLAdmission& admission);
    void drainDeferredReads();
    struct DeferredRead
    {
        LLUUID uuid;
        LLAssetType::EType atype = LLAssetType::AT_NONE;
        // Set only when the pending index itself was full: the whole request waits.
        bool unregistered = false;
        LLGetAssetCallback callback = nullptr;
        void* user_data = nullptr;
        bool is_priority = false;
    };
    static constexpr size_t kMaxDeferredReads = 8192;
    std::deque<DeferredRead> mDeferredReads;
    bool mDeferredLogged = false;

    std::string getAssetURL(const std::string& cap_url, const LLUUID& uuid, LLAssetType::EType atype);

    void logAssetStorageInfo() override;

    static bool isCurrentRequestOwner(const LLViewerAssetStorage* owner, U64 generation) noexcept;
    U64 mRequestGeneration = 0;
    std::string mViewerAssetUrl;
    S32 mCountRequests;
    S32 mCountStarted;
    S32 mCountCompleted;
    S32 mCountSucceeded;
    S64 mTotalBytesFetched;

    static S32 sAssetCoroCount; // coroutine count, static since coroutines can outlive LLViewerAssetStorage
};

#endif
