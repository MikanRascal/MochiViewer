/**
 * @file gltfscenemanager.cpp
 * @brief Builds menus out of items.
 *
 * $LicenseInfo:firstyear=2024&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2024, Linden Research, Inc.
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

#include "gltfscenemanager.h"
#include "llviewermenufile.h"
#include "llappviewer.h"
#include "lltinygltfhelper.h"
#include "llselectmgr.h"
#include "llagent.h"
#include "llnotificationsutil.h"
#include "llvoavatarself.h"
#include "gltf/asset.h"
#include "llviewertexturelist.h"
#include "llimagej2c.h"
#include "llfloaterperms.h"
#include "llfloaterreg.h"
#include "llagentbenefits.h"
#include "llfilesystem.h"
#include "llviewercontrol.h"
#include "boost/json.hpp"
#include "llcleaningest.h"
#include <new>

#define GLTF_SIM_SUPPORT 1

using namespace LL;

// temporary location of LL GLTF Implementation
using namespace LL::GLTF;

void GLTFSceneManager::load()
{
    LLViewerObject* obj = LLSelectMgr::instance().getSelection()->getFirstRootObject();

    if (obj)
    {
        // Load a scene from disk
        LLFilePickerReplyThread::startPicker(
            [](const std::vector<std::string>& filenames, LLFilePicker::ELoadFilter load_filter, LLFilePicker::ESaveFilter save_filter)
            {
                if (LLAppViewer::instance()->quitRequested())
                {
                    return;
                }
                try
                {
                    if (filenames.size() > 0)
                    {
                        GLTFSceneManager::instance().load(filenames[0]);
                    }
                }
                catch (std::bad_alloc&)
                {
                    LLNotificationsUtil::add("CannotOpenFileTooBig");
                }
            },
            LLFilePicker::FFLOAD_GLTF,
            false);
    }
    else
    {
        LLNotificationsUtil::add("GLTFOpenSelection");
    }
}

void GLTFSceneManager::saveAs()
{
    LLViewerObject* obj = LLSelectMgr::instance().getSelection()->getFirstRootObject();
    if (obj && obj->mGLTFAsset)
    {
        LLFilePickerReplyThread::startPicker(
            [](const std::vector<std::string>& filenames, LLFilePicker::ELoadFilter load_filter, LLFilePicker::ESaveFilter save_filter)
            {
                if (LLAppViewer::instance()->quitRequested())
                {
                    return;
                }
                if (filenames.size() > 0)
                {
                    GLTFSceneManager::instance().save(filenames[0]);
                }
            },
            LLFilePicker::FFSAVE_GLTF,
            "scene.gltf");
    }
    else
    {
        LLNotificationsUtil::add("GLTFSaveSelection");
    }
}

void GLTFSceneManager::uploadSelection() try
{
    if (mUploadingAsset || mPendingImageUploads || mPendingBinaryUploads)
    { // upload already in progress
        LLNotificationsUtil::add("GLTFUploadInProgress");
        return;
    }

    LLViewerObject* obj = LLSelectMgr::instance().getSelection()->getFirstRootObject();
    if (obj && obj->mGLTFAsset)
    {
        // make a copy of the asset prior to uploading
        mUploadingAsset = std::make_shared<Asset>();
        mUploadingObject = obj;
        *mUploadingAsset = *obj->mGLTFAsset;

        mUploadImageCursor = mUploadBufferCursor = 0;
        mDeferredUploadInfo.reset();
        mUploadRetryAt = {};
        pumpUploadParts();
    }
    else
    {
        LLNotificationsUtil::add("GLTFUploadSelection");
    }
}
catch (const std::bad_alloc&)
{
    abortPendingUpload();
    try { LL_WARNS("GLTF") << "GLTF source preparation deferred by allocation failure" << LL_ENDL; }
    catch (const std::bad_alloc&) {}
}


void GLTFSceneManager::abortPendingUpload() noexcept
{
    mDeferredUploadInfo.reset();
    mUploadingAsset.reset();
    mUploadingObject = nullptr;
    mPendingImageUploads = mPendingBinaryUploads = 0;
    mPendingGLTFUploads = 0;
    mGLTFUploadPending = false;
}

// One prepared source is retained on local refusal. No accepted prefix is rebuilt
// or replayed. A synchronous terminal callback may finish/abort before admission
// returns, so reserve the expected reply count provisionally and roll it back
// only on a proved no-callback refusal.
bool GLTFSceneManager::submitUploadPart(U32& pending)
{
    const auto source = mUploadingAsset;
    size_t charge = 0;
    if (!mDeferredUploadInfo || !mDeferredUploadInfo->retainedBytes(32 * 1024 * 1024, charge))
    {
        LLViewerAssetUpload::CheckAdmission(LLAdmission::refused(LLAdmission::Code::TooLarge));
        abortPendingUpload();
        return false;
    }
    ++pending;
    const auto admission = upload_new_resource(mDeferredUploadInfo);
    if (!admission.accepted())
    {
        --pending;
        if (admission.retryLater())
            mUploadRetryAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
        else
        {
            LLViewerAssetUpload::CheckAdmission(admission);
            abortPendingUpload();
        }
        return false;
    }
    mDeferredUploadInfo.reset();
    return source == mUploadingAsset;
}

void GLTFSceneManager::pumpUploadParts() try
{
    if (std::chrono::steady_clock::now() < mUploadRetryAt) return;
    const auto source = mUploadingAsset;
    if (!source) return;
    GLTF::Asset& asset = *source;
    const std::weak_ptr<Asset> weak = source;
    unsigned steps = 0;

    for (; mUploadImageCursor < asset.mImages.size(); ++mUploadImageCursor)
    {
        if (++steps > 4) return;
        auto& image = asset.mImages[mUploadImageCursor];
        if (mDeferredUploadInfo)
        {
            if (!submitUploadPart(mPendingImageUploads)) return;
            try { image.clearData(asset); }
            catch (const std::bad_alloc&)
            {
                abortPendingUpload();
                LL_WARNS("GLTF") << "Uploaded image could not be assembled locally; original source is unchanged" << LL_ENDL;
                return;
            }
            continue;
        }
        if (image.mTexture.notNull())
        {

            LLPointer<LLImageRaw> raw;
            bool fetchedRaw = false;

            if (image.mBufferView != INVALID_INDEX)
            {
                BufferView& view = asset.mBufferViews[image.mBufferView];
                Buffer& buffer = asset.mBuffers[view.mBuffer];

                raw = LLViewerTextureManager::getRawImageFromMemory(buffer.mData.data() + view.mByteOffset, view.mByteLength, image.mMimeType);


            }
            else
            {
                raw = image.mTexture->getRawImage();
                fetchedRaw = raw.notNull();
            }

            if (raw.isNull())
            {
                raw = image.mTexture->getSavedRawImage();
                // The texture's own saved image: copied below too, since
                // convertToUploadFile scales and strips a fully opaque alpha in place.
                fetchedRaw = raw.notNull();
            }

            if (raw.isNull())
            {
                abortPendingUpload();
                LL_WARNS("GLTF") << "Image preparation failed; GLTF source is unchanged" << LL_ENDL;
                return;
            }
            if (raw.notNull())
            {
                if (fetchedRaw)
                {
                    try
                    {
                        raw = new LLImageRaw(raw->getData(), raw->getWidth(),
                                             raw->getHeight(), raw->getComponents());
                    }
                    catch (const std::bad_alloc&)
                    {
                        raw = nullptr;
                    }
                    if (raw.isNull() || !raw->getData())
                    {
                        LL_WARNS("GLTF") << "Could not copy fetched image for GLTF upload; defer upload." << LL_ENDL;
                        mUploadRetryAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
                        return;
                    }
                }
                LLPointer<LLImageJ2C> j2c = LLViewerTextureList::convertToUploadFile(raw);
                if (j2c.isNull() || !j2c->getData() || j2c->getDataSize() <= 0)
                {
                    mUploadRetryAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
                    return;
                }

                std::string buffer;
                buffer.assign((const char*)j2c->getData(), j2c->getDataSize());

                LLUUID asset_id = LLUUID::generateNewID();

                std::string name;
                S32 idx = (S32)(&image - &asset.mImages[0]);

                if (image.mName.empty())
                {

                    name = llformat("Image_%d", idx);
                }
                else
                {
                    name = image.mName;
                }

                LLNewBufferedResourceUploadInfo::uploadFailure_f failure = [this, weak](LLUUID assetId, LLSD response, std::string reason)
                    {
                        if (weak.expired() || weak.lock() != mUploadingAsset) return false;
                        abortPendingUpload();
                        return false;
                    };


                LLNewBufferedResourceUploadInfo::uploadFinish_f finish = [this, idx, weak](LLUUID assetId, LLSD response)
                    {
                        if (weak.expired() || weak.lock() != mUploadingAsset) return;
                        try
                        {
                            if (mUploadingAsset && mUploadingAsset->mImages.size() > idx)
                                mUploadingAsset->mImages[idx].mUri = assetId.asString();
                            if (mPendingImageUploads) --mPendingImageUploads;
                        }
                        catch (const std::bad_alloc&)
                        {
                            // The uploaded asset remains on the server. Never
                            // retry its write because local assembly failed.
                            abortPendingUpload();
                            try { LL_WARNS("GLTF") << "Uploaded image could not be assembled locally; original source retained" << LL_ENDL; }
                            catch (const std::bad_alloc&) {}
                        }
                    };

                S32 expected_upload_cost = LLAgentBenefitsMgr::current().getTextureUploadCost(j2c);

                mDeferredUploadInfo = std::make_shared<LLNewBufferedResourceUploadInfo>(
                    buffer,
                    asset_id,
                    name,
                    name,
                    0,
                    LLFolderType::FT_TEXTURE,
                    LLInventoryType::IT_TEXTURE,
                    LLAssetType::AT_TEXTURE,
                    LLFloaterPerms::getNextOwnerPerms("Uploads"),
                    LLFloaterPerms::getGroupPerms("Uploads"),
                    LLFloaterPerms::getEveryonePerms("Uploads"),
                    expected_upload_cost,
                    LLUUID::null,
                    false,
                    finish,
                    failure);

                if (!submitUploadPart(mPendingImageUploads)) return;
                try { image.clearData(asset); }
                catch (const std::bad_alloc&)
                {
                    abortPendingUpload();
                    LL_WARNS("GLTF") << "Uploaded image could not be assembled locally; original source is unchanged" << LL_ENDL;
                    return;
                }
            }
        }
    }

    // upload .bin
    for (; mUploadBufferCursor < asset.mBuffers.size(); ++mUploadBufferCursor)
    {
        if (++steps > 4) return;
        auto& bin = asset.mBuffers[mUploadBufferCursor];
        if (mDeferredUploadInfo)
        {
            if (!submitUploadPart(mPendingBinaryUploads)) return;
            continue;
        }

        S32 idx = (S32)(&bin - &asset.mBuffers[0]);

        std::string buffer;
        buffer.assign((const char*)bin.mData.data(), bin.mData.size());

        LLUUID asset_id = LLUUID::generateNewID();

        LLNewBufferedResourceUploadInfo::uploadFailure_f failure = [this, weak](LLUUID assetId, LLSD response, std::string reason)
            {
                if (weak.expired() || weak.lock() != mUploadingAsset) return false;
                abortPendingUpload();
                LL_WARNS("GLTF") << "GLTF buffer upload failed; original source retained" << LL_ENDL;
                return false;
            };

        LLNewBufferedResourceUploadInfo::uploadFinish_f finish = [this, idx, weak](LLUUID assetId, LLSD response)
            {
                if (weak.expired() || weak.lock() != mUploadingAsset) return;
                try
                {
                    if (mUploadingAsset && mUploadingAsset->mBuffers.size() > idx)
                    {
                        mUploadingAsset->mBuffers[idx].mUri = assetId.asString();
                        // Cache is optional; its allocation failure must not
                        // discard a successfully uploaded buffer identity.
                        try
                        {
                            LLFileSystem cache(assetId, LLAssetType::AT_GLTF_BIN, LLFileSystem::WRITE);
                            const auto& data = mUploadingAsset->mBuffers[idx].mData;
                            if (data.size() <= size_t(S32_MAX))
                                cache.write(data.data(), static_cast<S32>(data.size()));
                        }
                        catch (const std::bad_alloc&) {}
                    }
                    if (mPendingBinaryUploads) --mPendingBinaryUploads;
                }
                catch (const std::bad_alloc&)
                {
                    abortPendingUpload();
                    try { LL_WARNS("GLTF") << "Uploaded buffer could not be assembled locally; original source retained" << LL_ENDL; }
                    catch (const std::bad_alloc&) {}
                }
            };
#if GLTF_SIM_SUPPORT
        S32 expected_upload_cost = 1;

        mDeferredUploadInfo = std::make_shared<LLNewBufferedResourceUploadInfo>(
            buffer,
            asset_id,
            "",
            "",
            0,
            LLFolderType::FT_NONE,
            LLInventoryType::IT_GLTF_BIN,
            LLAssetType::AT_GLTF_BIN,
            LLFloaterPerms::getNextOwnerPerms("Uploads"),
            LLFloaterPerms::getGroupPerms("Uploads"),
            LLFloaterPerms::getEveryonePerms("Uploads"),
            expected_upload_cost,
            LLUUID::null,
            false,
            finish,
            failure);

        if (!submitUploadPart(mPendingBinaryUploads)) return;
#else
        // dummy finish
        ++mPendingBinaryUploads;
        finish(LLUUID::generateNewID(), LLSD());
#endif
    }
}
catch (const std::bad_alloc&)
{
    // Preparation has not submitted this source. Its cursor and the original
    // asset remain owned, and the next attempt cannot replay an accepted prefix.
    mUploadRetryAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
}

void GLTFSceneManager::save(const std::string& filename)
{
    LLViewerObject* obj = LLSelectMgr::instance().getSelection()->getFirstRootObject();
    if (obj && obj->mGLTFAsset)
    {
        Asset* asset = obj->mGLTFAsset.get();
        if (!asset->save(filename))
        {
            LLNotificationsUtil::add("GLTFSaveFailed");
        }
    }
}

void GLTFSceneManager::load(const std::string& filename)
{
    std::shared_ptr<Asset> asset = std::make_shared<Asset>();

    if (asset->load(filename, true))
    {
        asset->updateTransforms();

        // hang the asset off the currently selected object, or off of the avatar if no object is selected
        LLViewerObject* obj = LLSelectMgr::instance().getSelection()->getFirstRootObject();

        if (obj)
        { // assign to self avatar
            obj->mGLTFAsset = asset;
            obj->markForUpdate();
            if (std::find(mObjects.begin(), mObjects.end(), obj) == mObjects.end())
            {
                mObjects.push_back(obj);
            }
            // VK (#39): ingest the local preview next frame, not on the sweep's lap.
            LLCleanIngest::instance().noteObjectChanged(obj);
            LLFloaterReg::showInstance("gltf_asset_editor");
        }
    }
    else
    {
        LLNotificationsUtil::add("GLTFLoadFailed");
    }
}

GLTFSceneManager::~GLTFSceneManager()
{
    mObjects.clear();
}

void GLTFSceneManager::addGLTFObject(LLViewerObject* obj, LLUUID gltf_id)
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_GLTF;
    llassert(obj->getVolume()->getParams().getSculptID() == gltf_id);
    llassert(obj->getVolume()->getParams().getSculptType() == LL_SCULPT_TYPE_GLTF);

    if (obj->mGLTFAsset || obj->mIsGLTFAssetMissing )
    {
        // object already has a GLTF asset or load failed, don't reload it

        // TODO: below assertion fails on dupliate requests for assets -- possibly need to touch up asset loading state machine
        // llassert(std::find(mObjects.begin(), mObjects.end(), obj) != mObjects.end());
        return;
    }

    obj->ref();
    gAssetStorage->getAssetData(gltf_id, LLAssetType::AT_GLTF, onGLTFLoadComplete, obj);
}

//static
void GLTFSceneManager::onGLTFBinLoadComplete(const LLUUID& id, LLAssetType::EType asset_type, void* user_data, S32 status, LLExtStat ext_status)
{
    LLAppViewer::instance()->postToMainCoro([=]()
        {
            LLViewerObject* obj = (LLViewerObject*)user_data;
            llassert(asset_type == LLAssetType::AT_GLTF_BIN);

            if (status == LL_ERR_NOERR)
            {
                if (obj)
                {
                    // find the Buffer with the given id in the asset
                    if (obj->mGLTFAsset)
                    {
                        obj->mGLTFAsset->mPendingBuffers--;


                        if (obj->mGLTFAsset->mPendingBuffers == 0)
                        {
                            bool prepped = false;
                            try
                            {
                                prepped = obj->mGLTFAsset->prep();
                            }
                            catch (const std::exception& e)
                            {
                                LL_WARNS("GLTF") << "Exception preparing GLTF asset " << id << ": " << e.what() << LL_ENDL;
                                prepped = false;
                            }
                            if (prepped)
                            {
                                GLTFSceneManager& mgr = GLTFSceneManager::instance();
                                if (std::find(mgr.mObjects.begin(), mgr.mObjects.end(), obj) == mgr.mObjects.end())
                                {
                                    GLTFSceneManager::instance().mObjects.push_back(obj);
                                }
                                // VK (#39): the asset is drawable now -- ingest it next frame.
                                LLCleanIngest::instance().noteObjectChanged(obj);
                            }
                            else
                            {
                                LL_WARNS("GLTF") << "Failed to prepare GLTF asset: " << id << ". Marking as missing." << LL_ENDL;
                                obj->mIsGLTFAssetMissing = true;
                                obj->mGLTFAsset = nullptr;
                            }
                        }
                    }
                    obj->unref(); // todo: use LLPointer
                }
            }
            else
            {
                LL_WARNS("GLTF") << "Failed to load GLTF asset: " << id << ". Marking as missing." << LL_ENDL;
                obj->mIsGLTFAssetMissing = true;
                obj->unref();
            }
        });
}

//static
void GLTFSceneManager::onGLTFLoadComplete(const LLUUID& id, LLAssetType::EType asset_type, void* user_data, S32 status, LLExtStat ext_status)
{
    LLViewerObject* obj = (LLViewerObject*)user_data;
    llassert(asset_type == LLAssetType::AT_GLTF);

    if (status == LL_ERR_NOERR)
    {
        if (obj)
        {
            LLFileSystem file(id, asset_type, LLFileSystem::READ);
            std::string data;
            S32 file_size = file.getSize();
            // the JSON part of a scene; its geometry lives in separate buffers
            constexpr S32 MAX_GLTF_JSON_BYTES = 64 * 1024 * 1024;
            if (file_size <= 0 || file_size > MAX_GLTF_JSON_BYTES)
            {
                LL_WARNS("GLTF") << "GLTF asset " << id << " has implausible size " << file_size << ". Marking as missing." << LL_ENDL;
                obj->mIsGLTFAssetMissing = true;
                obj->unref();
                return;
            }
            data.resize(file_size);
            file.read((U8*)data.data(), file_size);

            std::shared_ptr<Asset> asset;
            try
            {
                boost::json::value json = boost::json::parse(data);
                asset = std::make_shared<Asset>(json);
            }
            catch (const std::exception& e)
            {
                LL_WARNS("GLTF") << "Failed to parse GLTF asset " << id << ": " << e.what() << ". Marking as missing." << LL_ENDL;
                obj->mIsGLTFAssetMissing = true;
                obj->unref();
                return;
            }

            // Reject a malformed scene before fetching any of its buffers.
            if (!asset->validate())
            {
                LL_WARNS("GLTF") << "Invalid GLTF asset " << id << ". Marking as missing." << LL_ENDL;
                obj->mIsGLTFAssetMissing = true;
                obj->unref();
                return;
            }

            obj->mGLTFAsset = asset;

            for (auto& buffer : asset->mBuffers)
            {
                // for now just assume the buffer is already in the asset cache
                LLUUID buffer_id;
                if (LLUUID::parseUUID(buffer.mUri, &buffer_id))
                {
                    asset->mPendingBuffers++;

                    gAssetStorage->getAssetData(buffer_id, LLAssetType::AT_GLTF_BIN, onGLTFBinLoadComplete, obj);
                }
                else
                {
                    LL_WARNS("GLTF") << "Buffer URI is not a valid UUID: " << buffer.mUri << " for asset id: " << id << ". Marking as missing." << LL_ENDL;
                    obj->mIsGLTFAssetMissing = true;
                    obj->unref();
                    return;
                }
            }
        }
    }
    else
    {
        LL_WARNS("GLTF") << "Failed to load GLTF asset: " << id << ". Marking as missing." << LL_ENDL;
        obj->mIsGLTFAssetMissing = true;
        obj->unref();
    }
}

void GLTFSceneManager::update()
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_GLTF;

    for (U32 i = 0; i < mObjects.size(); ++i)
    {
        if (mObjects[i]->isDead() || mObjects[i]->mGLTFAsset == nullptr)
        {
            mObjects.erase(mObjects.begin() + i);
            --i;
            continue;
        }

        mObjects[i]->mGLTFAsset->update();
    }

    pumpUploadParts();
    pumpJsonUpload();
}

void GLTFSceneManager::pumpJsonUpload() try
{
    const auto source = mUploadingAsset;
    if (!source || mGLTFUploadPending || mPendingImageUploads || mPendingBinaryUploads
        || mUploadImageCursor != source->mImages.size()
        || mUploadBufferCursor != source->mBuffers.size()
        || std::chrono::steady_clock::now() < mUploadRetryAt)
        return;
    if (!mDeferredUploadInfo)
    {
        boost::json::object obj;
        source->serialize(obj);
        std::string buffer = boost::json::serialize(obj, {});
        constexpr size_t limit = 32 * 1024 * 1024;
        if (buffer.size() > limit / 2)
        {
            LLViewerAssetUpload::CheckAdmission(LLAdmission::refused(LLAdmission::Code::TooLarge));
            abortPendingUpload();
            return;
        }
        const std::weak_ptr<Asset> weak = source;
        LLNewBufferedResourceUploadInfo::uploadFailure_f failure =
            [this, weak](LLUUID, LLSD, std::string)
            {
                if (weak.expired() || weak.lock() != mUploadingAsset) return false;
                abortPendingUpload();
                LL_WARNS("GLTF") << "GLTF upload failed; the original object remains unchanged" << LL_ENDL;
                return false;
            };
        LLNewBufferedResourceUploadInfo::uploadFinish_f finish =
            [this, weak, buffer](LLUUID assetId, LLSD)
            {
                if (weak.expired() || weak.lock() != mUploadingAsset) return;
                // Upload finish callbacks already run on the main coroutine.
                // Do not make an uncharged extra copy in the general main queue.
                try
                {
                    LLFileSystem cache(assetId, LLAssetType::AT_GLTF, LLFileSystem::WRITE);
                    cache.write(reinterpret_cast<const U8*>(buffer.data()), static_cast<S32>(buffer.size()));
                }
                catch (const std::bad_alloc&)
                {
                    // The write has completed remotely. A local cache failure
                    // must not turn it into an unsent source or replay it.
                    LL_WARNS("GLTF") << "Uploaded GLTF could not be cached locally" << LL_ENDL;
                }
                try
                {
                    if (mUploadingObject)
                    {
                        mUploadingObject->mGLTFAsset = nullptr;
                        mUploadingObject->mIsGLTFAssetMissing = false;
                        mUploadingObject->setGLTFAsset(assetId);
                        mUploadingObject->markForUpdate();
                    }
                }
                catch (const std::bad_alloc&)
                {
                    LL_WARNS("GLTF") << "Uploaded GLTF could not be applied locally; refresh the object" << LL_ENDL;
                }
                abortPendingUpload();
            };
#if GLTF_SIM_SUPPORT
        mDeferredUploadInfo = std::make_shared<LLNewBufferedResourceUploadInfo>(
            buffer, LLUUID::generateNewID(), "", "", 0,
            LLFolderType::FT_NONE, LLInventoryType::IT_GLTF, LLAssetType::AT_GLTF,
            LLFloaterPerms::getNextOwnerPerms("Uploads"),
            LLFloaterPerms::getGroupPerms("Uploads"),
            LLFloaterPerms::getEveryonePerms("Uploads"),
            1, LLUUID::null, false, finish, failure);
        mDeferredUploadInfo->setAdditionalRetainedBytes(buffer.capacity() + 1);
#else
        finish(LLUUID::generateNewID(), LLSD());
        return;
#endif
    }
    if (submitUploadPart(mPendingGLTFUploads)) mGLTFUploadPending = true;
}
catch (const std::bad_alloc&)
{
    mUploadRetryAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
}

LLMatrix4a inverse(const LLMatrix4a& mat)
{
    glm::mat4 m = glm::make_mat4((F32*)mat.mMatrix);
    m = glm::inverse(m);
    LLMatrix4a ret;
    ret.loadu(glm::value_ptr(m));
    return ret;
}

