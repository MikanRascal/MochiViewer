/**
 * @file llviewermenufile.cpp
 * @brief "File" menu in the main menu bar.
 *
 * $LicenseInfo:firstyear=2002&license=viewerlgpl$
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

#include "llviewerprecompiledheaders.h"

#include "llviewermenufile.h"
#include "llfloaterpopout.h"
#include "llnotecardtextupload.h"
#include "llscriptfileupload.h"
#include "llsoundnotecardupload.h"

// project includes
#include "llagent.h"
#include "llagentbenefits.h"
#include "llagentcamera.h"
#include "llfilepicker.h"
#include "llfloaterreg.h"
#include "llbuycurrencyhtml.h"
#include "llfloatermap.h"
#include "llfloatermeshbulkupload.h"
#include "llfloatermodelpreview.h"
#include "llmaterialeditor.h"
#include "llfloaterperms.h"
#include "llfloatersnapshot.h"
#include "llfloatersimplesnapshot.h"
#include "llimage.h"
#include "llimagebmp.h"
#include "llimagepng.h"
#include "llimagej2c.h"
#include "llimagejpeg.h"
#include "llimagetga.h"
#include "llinventorymodel.h"   // gInventory
#include "llpluginclassmedia.h"
#include "llresourcedata.h"
#include "llstatusbar.h"
#include "lltoast.h"
#include "llviewercontrol.h"    // gSavedSettings
#include "llviewertexturelist.h"
#include "lluictrlfactory.h"
#include "llviewerinventory.h"
#include "llviewermenu.h"   // gMenuHolder
#include "llviewerparcelmgr.h"
#include "llviewerregion.h"
#include "llviewerstats.h"
#include "llviewerwindow.h"
#include "llappviewer.h"
#include "lluploadqueue.h"
#include "lladmissionutil.h"
#include "lltrans.h"
#include "llfloaterbuycurrency.h"
#include "llviewerassetupload.h"

// linden libraries
#include "llfilesystem.h"
#include "llnotificationsutil.h"
#include "llsdserialize.h"
#include "llsdutil.h"
#include "llstring.h"
#include "lltransactiontypes.h"
#include "lluuid.h"
#include "llvorbisencode.h"
#include "llaudiofiledecode.h"
#include "llfloaternamedesc.h"
#include "message.h"

// system libraries
#include <boost/tokenizer.hpp>
#include <memory>

class LLFileEnableUpload : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        return true;
    }
};

class LLFileEnableUploadModel : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        LLFloaterModelPreview* fmp = (LLFloaterModelPreview*) LLFloaterReg::findInstance("upload_model");
        if (fmp && !fmp->isDead() && fmp->isModelLoading())
        {
            return false;
        }

        return true;
    }
};

class LLFileEnableUploadMaterial : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        if (gAgent.getRegionCapability("UpdateMaterialAgentInventory").empty())
        {
            return false;
        }

        return true;
    }
};

class LLMeshEnabled : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        return gSavedSettings.getBOOL("MeshEnabled");
    }
};

class LLMeshUploadVisible : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        return gMeshRepo.meshUploadEnabled();
    }
};

LLMutex* LLFilePickerThread::sMutex = NULL;
std::queue<LLFilePickerThread*> LLFilePickerThread::sDeadQ;

void LLFilePickerThread::getFile()
{
#if LL_DARWIN || LL_SDL_WINDOW
    runModeless();
#elif LL_WINDOWS
    // Todo: get rid of LLFilePickerThread and make this modeless
    start();
#else
    run();
#endif
}

//virtual
void LLFilePickerThread::run()
{
#if LL_WINDOWS
    bool blocking = false;
#else
    bool blocking = true; // modal
#endif

    LLFilePicker picker;

    if (mIsSaveDialog)
    {
        if (picker.getSaveFile(mSaveFilter, mProposedName, blocking))
        {
            mResponses.push_back(picker.getFirstFile());
        }
    }
    else
    {
        bool result = mIsGetMultiple ? picker.getMultipleOpenFiles(mLoadFilter, blocking) : picker.getOpenFile(mLoadFilter, blocking);
        if (result)
        {
            std::string filename = picker.getFirstFile(); // consider copying mFiles directly
            do
            {
                mResponses.push_back(filename);
                filename = picker.getNextFile();
            }
            while (mIsGetMultiple && !filename.empty());
        }
    }

    {
        LLMutexLock lock(sMutex);
        sDeadQ.push(this);
    }
}

void LLFilePickerThread::runModeless()
{
    bool result = false;
    LLFilePicker picker;

    if (mIsSaveDialog)
    {
        result = picker.getSaveFileModeless(mSaveFilter,
                                            mProposedName,
                                            modelessStringCallback,
                                            this);
    }
    else if (mIsGetMultiple)
    {
        result = picker.getMultipleOpenFilesModeless(mLoadFilter, modelessVectorCallback, this);
    }
    else
    {
        result = picker.getOpenFileModeless(mLoadFilter, modelessVectorCallback, this);
    }

    if (!result)
    {
        LLMutexLock lock(sMutex);
        sDeadQ.push(this);
    }
}

void LLFilePickerThread::modelessStringCallback(bool success,
                                          std::string &response,
                                          void *user_data)
{
    LLFilePickerThread *picker = (LLFilePickerThread*)user_data;
    if (success)
    {
        picker->mResponses.push_back(response);
    }

    {
        LLMutexLock lock(sMutex);
        sDeadQ.push(picker);
    }
}

void LLFilePickerThread::modelessVectorCallback(bool success,
                                          std::vector<std::string> &responses,
                                          void *user_data)
{
    LLFilePickerThread *picker = (LLFilePickerThread*)user_data;
    if (success)
    {
        if (picker->mIsGetMultiple)
        {
            picker->mResponses = responses;
        }
        else
        {
            std::vector<std::string>::iterator iter = responses.begin();
            while (iter != responses.end())
            {
                if (!iter->empty())
                {
                    picker->mResponses.push_back(*iter);
                    break;
                }
                iter++;
            }
        }
    }

    {
        LLMutexLock lock(sMutex);
        sDeadQ.push(picker);
    }
}

//static
void LLFilePickerThread::initClass()
{
    sMutex = new LLMutex();
}

//static
void LLFilePickerThread::cleanupClass()
{
    clearDead();

    delete sMutex;
    sMutex = NULL;
}

//static
void LLFilePickerThread::clearDead()
{
    if (!sDeadQ.empty())
    {
        LLMutexLock lock(sMutex);
        while (!sDeadQ.empty())
        {
            LLFilePickerThread* thread = sDeadQ.front();
            thread->notify(thread->mResponses);
            delete thread;
            sDeadQ.pop();
        }
    }
}

LLFilePickerReplyThread::LLFilePickerReplyThread(const file_picked_signal_t::slot_type& cb, LLFilePicker::ELoadFilter filter, bool get_multiple, const file_picked_signal_t::slot_type& failure_cb)
    : LLFilePickerThread(filter, get_multiple),
    mLoadFilter(filter),
    mSaveFilter(LLFilePicker::FFSAVE_ALL),
    mFilePickedSignal(NULL),
    mFailureSignal(NULL)
{
    mFilePickedSignal = new file_picked_signal_t();
    mFilePickedSignal->connect(cb);

    mFailureSignal = new file_picked_signal_t();
    mFailureSignal->connect(failure_cb);
}

LLFilePickerReplyThread::LLFilePickerReplyThread(const file_picked_signal_t::slot_type& cb, LLFilePicker::ESaveFilter filter, const std::string &proposed_name, const file_picked_signal_t::slot_type& failure_cb)
    : LLFilePickerThread(filter, proposed_name),
    mLoadFilter(LLFilePicker::FFLOAD_ALL),
    mSaveFilter(filter),
    mFilePickedSignal(NULL),
    mFailureSignal(NULL)
{
    mFilePickedSignal = new file_picked_signal_t();
    mFilePickedSignal->connect(cb);

    mFailureSignal = new file_picked_signal_t();
    mFailureSignal->connect(failure_cb);
}

LLFilePickerReplyThread::~LLFilePickerReplyThread()
{
    delete mFilePickedSignal;
    delete mFailureSignal;
}

void LLFilePickerReplyThread::startPicker(const file_picked_signal_t::slot_type & cb, LLFilePicker::ELoadFilter filter, bool get_multiple, const file_picked_signal_t::slot_type & failure_cb)
{
    (new LLFilePickerReplyThread(cb, filter, get_multiple, failure_cb))->getFile();
}

void LLFilePickerReplyThread::startPicker(const file_picked_signal_t::slot_type & cb, LLFilePicker::ESaveFilter filter, const std::string & proposed_name, const file_picked_signal_t::slot_type & failure_cb)
{
    // Remove invalid characters
    std::string sanitized_name = LLDir::getScrubbedFileName(proposed_name);
    (new LLFilePickerReplyThread(cb, filter, sanitized_name, failure_cb))->getFile();
}

void LLFilePickerReplyThread::notify(const std::vector<std::string>& filenames)
{
    if (filenames.empty())
    {
        if (mFailureSignal)
        {
            (*mFailureSignal)(filenames, mLoadFilter, mSaveFilter);
        }
    }
    else
    {
        if (mFilePickedSignal)
        {
            (*mFilePickedSignal)(filenames, mLoadFilter, mSaveFilter);
        }
    }
}


LLMediaFilePicker::LLMediaFilePicker(LLPluginClassMedia* plugin, LLFilePicker::ELoadFilter filter, bool get_multiple)
    : LLFilePickerThread(filter, get_multiple),
    mPlugin(plugin->getSharedPtr())
{
}

LLMediaFilePicker::LLMediaFilePicker(LLPluginClassMedia* plugin, LLFilePicker::ESaveFilter filter, const std::string &proposed_name)
    : LLFilePickerThread(filter, proposed_name),
    mPlugin(plugin->getSharedPtr())
{
}

void LLMediaFilePicker::notify(const std::vector<std::string>& filenames)
{
    mPlugin->sendPickFileResponse(mResponses);
    mPlugin = NULL;
}

//============================================================================

#if LL_WINDOWS
static std::string SOUND_EXTENSIONS = "wav ogg mp3 opus flac";
static std::string IMAGE_EXTENSIONS = "tga bmp jpg jpeg png tif tiff";
static std::string ANIM_EXTENSIONS =  "bvh anim";
static std::string XML_EXTENSIONS = "xml";
static std::string SLOBJECT_EXTENSIONS = "slobject";
#endif
static std::string ALL_FILE_EXTENSIONS = "*.*";
static std::string MODEL_EXTENSIONS = "dae fbx gltf glb";
static std::string MATERIAL_EXTENSIONS = "gltf glb";

std::string build_extensions_string(LLFilePicker::ELoadFilter filter)
{
    switch(filter)
    {
#if LL_WINDOWS
    case LLFilePicker::FFLOAD_IMAGE:
        return IMAGE_EXTENSIONS;
    case LLFilePicker::FFLOAD_WAV:
        return SOUND_EXTENSIONS;
    case LLFilePicker::FFLOAD_ANIM:
        return ANIM_EXTENSIONS;
    case LLFilePicker::FFLOAD_SLOBJECT:
        return SLOBJECT_EXTENSIONS;
    case LLFilePicker::FFLOAD_MODEL:
        return MODEL_EXTENSIONS;
    case LLFilePicker::FFLOAD_MATERIAL:
        return MATERIAL_EXTENSIONS;
    case LLFilePicker::FFLOAD_XML:
        return XML_EXTENSIONS;
    case LLFilePicker::FFLOAD_ALL:
    case LLFilePicker::FFLOAD_EXE:
        return ALL_FILE_EXTENSIONS;
#endif
    default:
    return ALL_FILE_EXTENSIONS;
    }
}


const bool check_file_extension(const std::string& filename, LLFilePicker::ELoadFilter type)
{
    std::string ext = gDirUtilp->getExtension(filename);

    //strincmp doesn't like NULL pointers
    if (ext.empty())
    {
        std::string short_name = gDirUtilp->getBaseFileName(filename);

        // No extension
        LLSD args;
        args["FILE"] = short_name;
        LLNotificationsUtil::add("NoFileExtension", args);
        return false;
    }
    else
    {
        //so there is an extension
        //loop over the valid extensions and compare to see
        //if the extension is valid

        //now grab the set of valid file extensions
        std::string valid_extensions = build_extensions_string(type);

        bool ext_valid = false;

        typedef boost::tokenizer<boost::char_separator<char> > tokenizer;
        boost::char_separator<char> sep(" ");
        tokenizer tokens(valid_extensions, sep);
        tokenizer::iterator token_iter;

        //now loop over all valid file extensions
        //and compare them to the extension of the file
        //to be uploaded
        for (token_iter = tokens.begin();
            token_iter != tokens.end() && !ext_valid;
            ++token_iter)
        {
            const std::string& cur_token = *token_iter;

            if (cur_token == ext || cur_token == "*.*")
            {
                //valid extension
                //or the acceptable extension is any
                ext_valid = true;
            }
        }//end for (loop over all tokens)

        if (!ext_valid)
        {
            //should only get here if the extension exists
            //but is invalid
            LLSD args;
            args["EXTENSION"] = ext;
            args["VALIDS"] = valid_extensions;
            LLNotificationsUtil::add("InvalidFileExtension", args);
            return false;
        }
    }//end else (non-null extension)
    return true;
}

void upload_single_file(
    const std::vector<std::string>& filenames,
    LLFilePicker::ELoadFilter type,
    const LLUUID& dest)
{
    std::string filename = filenames[0];
    if (!check_file_extension(filename, type)) return;

    if (!filename.empty())
    {
        LLSD args;
        args["filename"] = filename;
        args["dest"] = dest;
        if (type == LLFilePicker::FFLOAD_WAV)
        {
            // Sounds: WAV, Ogg Vorbis, Opus, MP3 and FLAC are all decoded (the length limit
            // applies to the decoded audio, not to header claims) and shown in the preview
            // floater before upload. #1443: the decode runs on the upload pool.
            std::string ext_lc = gDirUtilp->getExtension(filename);
            LLStringUtil::toLower(ext_lc);
            std::shared_ptr<LLAudioClip> clip = std::make_shared<LLAudioClip>();
            auto error_msg = std::make_shared<std::string>();
            auto decoded = std::make_shared<bool>(false);
            auto decode = [filename, ext_lc, clip, error_msg, decoded]()
            {
                if (ext_lc == "wav")
                {
                    // Same pre-qualification as always; only the length cap is raised so a long
                    // clip can reach the preview (decode re-checks the real length).
                    if (check_for_invalid_wav_formats(filename, *error_msg, (F32)LLAUDIO_DECODE_MAX_SECONDS))
                    {
                        LL_INFOS() << *error_msg << ": " << filename << LL_ENDL;
                        if (*error_msg == "SoundFileInvalidTooLong")
                        {
                            *error_msg = "SoundFileTooLongToSplit";   // this path's cap is the 10 minute split limit
                        }
                        return;
                    }
                }
                if (llaudio_decode_file(filename, *clip, *error_msg) != LLAUDIO_DEC_OK)
                {
                    LL_WARNS() << "Sound decode failed (" << *error_msg << "): " << filename << LL_ENDL;
                    return;
                }
                *decoded = true;
            };
            auto show = [filename, args, clip, error_msg, decoded]()
            {
                if (!*decoded)
                {
                    LLSD err_args;
                    err_args["FILE"] = filename;
                    LLNotificationsUtil::add(*error_msg, err_args);
                    return;
                }
                LL_INFOS() << "Decoded " << clip->mFormatName << " " << filename << ": "
                    << clip->getDuration() << " s, " << clip->mSourceRate << " Hz, "
                    << clip->mSourceChannels << " ch" << LL_ENDL;
                if (LLFloaterSoundPreview* floater = LLFloaterReg::showTypedInstance<LLFloaterSoundPreview>("upload_sound", args))
                {
                    floater->setAudioClip(clip);
                }
            };
            LLUploadQueue::instance().runOnWorker(decode, show);
            return;
        }

        std::string floater_name;

        switch (type)
        {
        case LLFilePicker::FFLOAD_ANIM:
        {
            std::string filename_lc(filename);
            LLStringUtil::toLower(filename_lc);
            floater_name = (filename_lc.rfind(".anim") != std::string::npos) ? "upload_anim_anim" : "upload_anim_bvh";
        }
        break;
        case LLFilePicker::FFLOAD_IMAGE:
            floater_name = "upload_image";
            break;
        case LLFilePicker::FFLOAD_WAV:
            floater_name = "upload_sound";
            break;
        case LLFilePicker::FFLOAD_MODEL:
            LLFloaterModelPreview::showModelFile(filename);
            return;
        case LLFilePicker::FFLOAD_GLTF:
            LLMaterialEditor::loadMaterialFromFile(filename, -1);
            return;
        default:
            break;
        }

        if (!floater_name.empty())
        {
            LLFloaterReg::showInstance(floater_name, args);
        }
    }
    return;
}

void upload_bulk(const std::vector<std::string>& filtered_filenames, bool allow_2k, const LLUUID& dest)
{
    // #1443: the list opens at once. Reading the files for the quote (image sizes, the glTF
    // materials) happens on the upload pool as the floater fills in; the costs, the 2K choice
    // and the confirmation are the floater's, and nothing is uploaded before its Upload.
    if (filtered_filenames.empty())
    {
        LLNotificationsUtil::add("BulkUploadNoCompatibleFiles");
        return;
    }
    LLSD key;
    key["dest"] = dest;
    LLSD array;
    for (const std::string& str : filtered_filenames)
    {
        array.append(str);
    }
    key["files"] = array;
    LLFloaterReg::showInstance("bulk_upload", key);
}

void upload_bulk(const std::vector<std::string>& filenames, LLFilePicker::ELoadFilter type, bool allow_2k, const LLUUID& dest)
{
    // TODO:
    // Check user balance for entire cost
    // Charge user entire cost
    // Loop, uploading
    // If an upload fails, refund the user for that one
    //
    // Also fix single upload to charge first, then refund

    // FIXME PREMIUM what about known types that can't be bulk uploaded
    // (bvh)? These will fail in the item by item upload but won't be
    // mentioned in the notification.
    std::vector<std::string> filtered_filenames;
    for (std::vector<std::string>::const_iterator in_iter = filenames.begin(); in_iter != filenames.end(); ++in_iter)
    {
        const std::string& filename = *in_iter;
        if (check_file_extension(filename, type))
        {
            filtered_filenames.push_back(filename);
        }
    }
    upload_bulk(filtered_filenames, allow_2k, dest);
}

class LLFileUploadImage : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        if (gAgentCamera.cameraMouselook())
        {
            gAgentCamera.changeCameraToDefault();
        }
        LLFilePickerReplyThread::startPicker(boost::bind(&upload_single_file, _1, _2, LLUUID::null), LLFilePicker::FFLOAD_IMAGE, false);
        return true;
    }
};

class LLFileUploadModel : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        LLFloaterModelPreview::showModelPreview();
        return true;
    }
};

// #780: several models at once, each through the model uploader
class LLFileUploadModelBulk : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        LLFloaterMeshBulkUpload::showBulkUpload();
        return true;
    }
};

class LLFileUploadMaterial : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        LLMaterialEditor::importMaterial();
        return true;
    }
};

class LLFileUploadSound : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        if (gAgentCamera.cameraMouselook())
        {
            gAgentCamera.changeCameraToDefault();
        }
        LLFilePickerReplyThread::startPicker(boost::bind(&upload_single_file, _1, _2, LLUUID::null), LLFilePicker::FFLOAD_WAV, false);
        return true;
    }
};

class LLFileUploadAnim : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        if (gAgentCamera.cameraMouselook())
        {
            gAgentCamera.changeCameraToDefault();
        }
        LLFilePickerReplyThread::startPicker(boost::bind(&upload_single_file, _1, _2, LLUUID::null), LLFilePicker::FFLOAD_ANIM, false);
        return true;
    }
};

class LLFileUploadBulk : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        if (gAgentCamera.cameraMouselook())
        {
            gAgentCamera.changeCameraToDefault();
        }
        LLFilePickerReplyThread::startPicker(boost::bind(&upload_bulk, _1, _2, true, LLUUID::null), LLFilePicker::FFLOAD_ALL, true);
        return true;
    }
};

// Bulk-upload sounds and emit a music-player notecard (llsoundnotecardupload.cpp; ported from
// GunMetal-DX, squeedledorf, LGPL 2.1, v0.3.0 cf5f1f4, SoapStorm lineage)
class LLFileUploadSoundNotecard : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        if (gAgentCamera.cameraMouselook())
        {
            gAgentCamera.changeCameraToDefault();
        }
        LLFilePickerReplyThread::startPicker(boost::bind(&start_sound_notecard_upload, _1), LLFilePicker::FFLOAD_WAV, true);
        return true;
    }
};

// #1519: upload plain-text files as notecards named after the file (llnotecardtextupload.cpp)
class LLFileUploadTextNotecard : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        if (gAgentCamera.cameraMouselook())
        {
            gAgentCamera.changeCameraToDefault();
        }
        LLFilePickerReplyThread::startPicker(boost::bind(&start_text_notecard_upload, _1), LLFilePicker::FFLOAD_TEXT, true);
        return true;
    }
};

// #1531: upload .lsl / .txt files as compiled LSL scripts named after the file (llscriptfileupload.cpp)
class LLFileUploadScriptFile : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        if (gAgentCamera.cameraMouselook())
        {
            gAgentCamera.changeCameraToDefault();
        }
        LLFilePickerReplyThread::startPicker(boost::bind(&start_script_file_upload, _1), LLFilePicker::FFLOAD_LSL_FILE, true);
        return true;
    }
};

void upload_error(const std::string& error_message, const std::string& label, const std::string& filename, const LLSD& args)
{
    LL_WARNS() << error_message << LL_ENDL;
    LLNotificationsUtil::add(label, args);
    if(LLFile::remove(filename) == -1)
    {
        LL_DEBUGS() << "unable to remove temp file" << LL_ENDL;
    }
    LLFilePicker::instance().reset();
}

class LLFileEnableCloseWindow : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        bool frontmost_fl_exists = (NULL != gFloaterView->getFrontmostClosableFloater());
        bool frontmost_snapshot_fl_exists = (NULL != gSnapshotFloaterView->getFrontmostClosableFloater());

        return !LLNotificationsUI::LLToast::isAlertToastShown() && (frontmost_fl_exists || frontmost_snapshot_fl_exists);
    }
};

class LLFileCloseWindow : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        bool frontmost_fl_exists = (NULL != gFloaterView->getFrontmostClosableFloater());
        LLFloater* snapshot_floater = gSnapshotFloaterView->getFrontmostClosableFloater();

        if(snapshot_floater && (!frontmost_fl_exists || snapshot_floater->hasFocus()))
        {
            snapshot_floater->closeFloater();
            if (gFocusMgr.getKeyboardFocus() == NULL)
            {
                gFloaterView->focusFrontFloater();
            }
        }
        else
        {
            LLFloater::closeFrontmostFloater();
        }
        if (gMenuHolder) gMenuHolder->hideMenus();
        return true;
    }
};

class LLFileEnableCloseAllWindows : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        LLFloaterSnapshot* floater_snapshot = LLFloaterSnapshot::findInstance();
        bool is_floaters_snapshot_opened = (floater_snapshot && floater_snapshot->isInVisibleChain());
        bool open_children = gFloaterView->allChildrenClosed() && !is_floaters_snapshot_opened && !LLFloaterPopout::hasWork();
        return !open_children && !LLNotificationsUI::LLToast::isAlertToastShown();
    }
};

class LLFileCloseAllWindows : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        bool app_quitting = false;
        LLFloaterPopout::closeAll();
        gFloaterView->closeAllChildren(app_quitting);
        LLFloaterSnapshot* floater_snapshot = LLFloaterSnapshot::findInstance();
        if (floater_snapshot)
            floater_snapshot->closeFloater(app_quitting);
        if (gMenuHolder) gMenuHolder->hideMenus();
        return true;
    }
};

class LLFileTakeSnapshotToDisk : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        LLPointer<LLImageRaw> raw = new LLImageRaw;

        S32 width = gViewerWindow->getWindowWidthRaw();
        S32 height = gViewerWindow->getWindowHeightRaw();

        bool render_ui = gSavedSettings.getBOOL("RenderUIInSnapshot");
        bool render_hud = gSavedSettings.getBOOL("RenderHUDInSnapshot");
        bool render_no_post = gSavedSettings.getBOOL("RenderSnapshotNoPost");
        bool render_balance = gSavedSettings.getBOOL("RenderBalanceInSnapshot");

        bool high_res = gSavedSettings.getBOOL("HighResSnapshot");
        if (high_res)
        {
            width *= 2;
            height *= 2;
            // not compatible with UI/HUD
            render_ui = false;
            render_hud = false;
        }

        if (gViewerWindow->rawSnapshot(raw,
                                       width,
                                       height,
                                       true,
                                       false,
                                       render_ui,
                                       render_hud,
                                       false,
                                       render_no_post,
                                       render_balance,
                                       LLSnapshotModel::SNAPSHOT_TYPE_COLOR,
                                       high_res ? S32_MAX : MAX_SNAPSHOT_IMAGE_SIZE)) //per side
        {
            LLPointer<LLImageFormatted> formatted;
            LLSnapshotModel::ESnapshotFormat fmt = (LLSnapshotModel::ESnapshotFormat) gSavedSettings.getS32("SnapshotFormat");
            switch (fmt)
            {
            case LLSnapshotModel::SNAPSHOT_FORMAT_JPEG:
                formatted = new LLImageJPEG(gSavedSettings.getS32("SnapshotQuality"));
                break;
            default:
                LL_WARNS() << "Unknown local snapshot format: " << fmt << LL_ENDL;
            case LLSnapshotModel::SNAPSHOT_FORMAT_PNG:
                formatted = new LLImagePNG;
                break;
            case LLSnapshotModel::SNAPSHOT_FORMAT_BMP:
                formatted = new LLImageBMP;
                break;
            }
            formatted->enableOverSize() ;
            formatted->encode(raw, 0);
            formatted->disableOverSize() ;
            LLSnapshotLivePreview::saveLocal(formatted);
        }
        return true;
    }
};

class LLFileQuit : public view_listener_t
{
    bool handleEvent(const LLSD& userdata)
    {
        LLAppViewer::instance()->userQuit();
        return true;
    }
};


void handle_compress_image()
{
    LLFilePicker& picker = LLFilePicker::instance();
    if (picker.getMultipleOpenFiles(LLFilePicker::FFLOAD_IMAGE))
    {
        std::string infile = picker.getFirstFile();
        while (!infile.empty())
        {
            std::string outfile = infile + ".j2c";

            LL_INFOS() << "Input:  " << infile << LL_ENDL;
            LL_INFOS() << "Output: " << outfile << LL_ENDL;

            bool success;

            success = LLViewerTextureList::createUploadFile(infile, outfile, IMG_CODEC_TGA);

            if (success)
            {
                LL_INFOS() << "Compression complete" << LL_ENDL;
            }
            else
            {
                LL_INFOS() << "Compression failed: " << LLImage::getLastThreadError() << LL_ENDL;
            }

            infile = picker.getNextFile();
        }
    }
}

// No convinient check in LLFile, and correct way would be something
// like GetFileSizeEx, which is too OS specific for current purpose
// so doing dirty, but OS independent fopen and fseek
size_t get_file_size(std::string &filename)
{
    LLFILE* file = LLFile::fopen(filename, "rb");       /*Flawfinder: ignore*/
    if (!file)
    {
        LL_WARNS() << "Error opening " << filename << LL_ENDL;
        return 0;
    }

    // read in the whole file
    fseek(file, 0L, SEEK_END);
    size_t file_length = (size_t)ftell(file);
    fclose(file);
    return file_length;
}

void handle_compress_file_test()
{
    LLFilePicker& picker = LLFilePicker::instance();
    if (picker.getOpenFile())
    {
        std::string infile = picker.getFirstFile();
        if (!infile.empty())
        {
            std::string packfile = infile + ".pack_test";
            std::string unpackfile = infile + ".unpack_test";

            S64Bytes initial_size = S64Bytes(get_file_size(infile));

            bool success;

            F64 total_seconds = LLTimer::getTotalSeconds();
            success = gzip_file(infile, packfile);
            F64 result_pack_seconds = LLTimer::getTotalSeconds() - total_seconds;

            if (success)
            {
                S64Bytes packed_size = S64Bytes(get_file_size(packfile));

                LL_INFOS() << "Packing complete, time: " << result_pack_seconds << " size: " << packed_size << LL_ENDL;
                total_seconds = LLTimer::getTotalSeconds();
                success = gunzip_file(packfile, unpackfile);
                F64 result_unpack_seconds = LLTimer::getTotalSeconds() - total_seconds;

                if (success)
                {
                    S64Bytes unpacked_size = S64Bytes(get_file_size(unpackfile));

                    LL_INFOS() << "Unpacking complete, time: " << result_unpack_seconds << " size: " << unpacked_size << LL_ENDL;

                    LLSD args;
                    args["FILE"] = infile;
                    args["PACK_TIME"] = result_pack_seconds;
                    args["UNPACK_TIME"] = result_unpack_seconds;
                    args["SIZE"] = LLSD::Integer(initial_size.valueInUnits<LLUnits::Kilobytes>());
                    args["PSIZE"] = LLSD::Integer(packed_size.valueInUnits<LLUnits::Kilobytes>());
                    args["USIZE"] = LLSD::Integer(unpacked_size.valueInUnits<LLUnits::Kilobytes>());
                    LLNotificationsUtil::add("CompressionTestResults", args);

                    LLFile::remove(packfile);
                    LLFile::remove(unpackfile);
                }
                else
                {
                    LL_INFOS() << "Failed to uncompress file: " << packfile << LL_ENDL;
                    LLFile::remove(packfile);
                }

            }
            else
            {
                LL_INFOS() << "Failed to compres file: " << infile << LL_ENDL;
            }
        }
        else
        {
            LL_INFOS() << "Failed to open file" << LL_ENDL;
        }
    }
    else
    {
        LL_INFOS() << "Failed to open file" << LL_ENDL;
    }
}


LLUUID upload_new_resource(
    const std::string& src_filename,
    std::string name,
    std::string desc,
    S32 compression_info,
    LLFolderType::EType destination_folder_type,
    LLInventoryType::EType inv_type,
    U32 next_owner_perms,
    U32 group_perms,
    U32 everyone_perms,
    const std::string& display_name,
    LLAssetStorage::LLStoreAssetCallback callback,
    S32 expected_upload_cost,
    void *userdata,
    bool show_inventory)
{

    LLResourceUploadInfo::ptr_t uploadInfo(std::make_shared<LLNewFileResourceUploadInfo>(
        src_filename,
        name, desc, compression_info,
        destination_folder_type, inv_type,
        next_owner_perms, group_perms, everyone_perms,
        expected_upload_cost, LLUUID::null, show_inventory));
    LLViewerAssetUpload::CheckAdmission(upload_new_resource(uploadInfo, callback, userdata));

    return LLUUID::null;
}

// Native store completion has no ownership/charge/create side effects. The
// bounded source below survives synchronous callbacks and every later Busy.
void upload_done_callback(const LLUUID& uuid, void* user_data, S32 result, LLExtStat ext_status)
{
    auto* data = static_cast<LLResourceData*>(user_data);
    if (!data || data->mStoreComplete) return;
    data->mStoredAsset = uuid;
    data->mStoreResult = result;
    data->mStoreExt = ext_status;
    data->mStoreComplete = true;
}

namespace
{
class LLLegacyUploadSource
{
public:
    static constexpr size_t NEXT_SOURCE_BYTES = 512 * 1024;
    LLResourceUploadInfo::ptr_t info;
    LLAssetStorage::LLStoreAssetCallback callback;
    std::unique_ptr<LLResourceData> data;
    size_t retained = 0;

    LLAdmission advance(std::function<void()> release) try
    {
        if (preparationUnknown || chargeUnknown) return LLAdmission::refused(LLAdmission::Code::Unavailable);
        if (!prepared)
        {
            LLSD result;
            try { result = info->prepareUpload(); }
            catch (const std::bad_alloc&)
            {
                // A local cache producer may have appended before throwing.
                // Retain the original source; never repeat uncertain preparation.
                preparationUnknown = true;
                LL_WARNS("UploadQueue") << "Legacy upload preparation uncertain; source retained" << LL_ENDL;
                return LLAdmission::refused(LLAdmission::Code::Unavailable);
            }
            prepared = true;
            data->mAssetInfo.mTransactionID = info->getTransactionId();
            data->mAssetInfo.mUuid = info->getAssetId();
            if (result.has("error"))
                upload_done_callback(info->getAssetId(), data.get(), LL_ERR_ASSET_REQUEST_FAILED, LLExtStat::NONE);
        }
        if (!storeAccepted && !data->mStoreComplete)
        {
            if (!gAssetStorage) return LLAdmission::refused(LLAdmission::Code::Unavailable);
            const auto admission = gAssetStorage->tryStoreAssetData(data->mAssetInfo.mTransactionID,
                data->mAssetInfo.mType, &upload_done_callback, data.get(), false, false, false, false,
                LL_ASSET_STORAGE_TIMEOUT, retained);
            if (!admission.accepted()) return admission;
            storeAccepted = true; // callback may already have recorded its result
        }
        if (!data->mStoreComplete) return LLAdmission::refused(LLAdmission::Code::Busy);
        if (callback)
        {
            // Existing custom callback contract is unchanged: raw LLResourceData
            // ownership transfers to it, with mUserData exactly as supplied.
            // Mark before entry: it can delete data or throw after doing work.
            if (!callbackEntered)
            {
                callbackEntered = true;
                auto* raw = data.release();
                const auto id = raw->mStoredAsset;
                const auto status = raw->mStoreResult;
                const auto ext = raw->mStoreExt;
                try { callback(id, raw, status, ext); }
                catch (...)
                {
                    try { LL_WARNS("UploadQueue") << "Legacy custom completion entered; not replayed" << LL_ENDL; }
                    catch (const std::bad_alloc&) {}
                }
            }
            release();
            return LLAdmission::admitted();
        }
        if (!defaultComplete)
        {
            if (data->mStoreResult < 0)
            {
                if (!failureNotified)
                {
                    failureNotified = true;
                    LLSD args;
                    args["FILE"] = LLInventoryType::lookupHumanReadable(data->mInventoryType);
                    args["REASON"] = LLAssetStorage::getErrorString(data->mStoreResult);
                    LLNotificationsUtil::add("CannotUploadReason", args);
                }
                if (data->mStoreResult == LL_ERR_ASSET_REQUEST_UNCERTAIN)
                    return LLAdmission::refused(LLAdmission::Code::Unavailable); // held, never re-store
                defaultComplete = true;
            }
            else
            {
                const auto type = data->mAssetInfo.mType;
                const bool chargedType = type == LLAssetType::AT_SOUND || type == LLAssetType::AT_TEXTURE || type == LLAssetType::AT_ANIMATION;
                if (chargedType && !chargeSent)
                {
                    if (!can_afford_transaction(data->mExpectedUploadCost))
                    {
                        if (!fundsNotified)
                        {
                            fundsNotified = true;
                            LLBuyCurrencyHTML::openCurrencyFloater("", data->mExpectedUploadCost);
                        }
                        return LLAdmission::refused(LLAdmission::Code::Busy); // confirmed asset remains owned
                    }
                    auto* region = gAgent.getRegion();
                    auto& msg = gMessageSystem;
                    if (!region || !msg) return LLAdmission::refused(LLAdmission::Code::Unavailable);
                    // Build before debit/send. A preparation allocation failure
                    // can be retried locally without a duplicate charge.
                    msg->newMessageFast(_PREHASH_MoneyTransferRequest);
                    msg->nextBlockFast(_PREHASH_AgentData);
                    msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
                    msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
                    msg->nextBlockFast(_PREHASH_MoneyData);
                    msg->addUUIDFast(_PREHASH_SourceID, gAgent.getID());
                    msg->addUUIDFast(_PREHASH_DestID, LLUUID::null);
                    msg->addU8("Flags", 0);
                    msg->addS32Fast(_PREHASH_Amount, data->mExpectedUploadCost);
                    msg->addU8Fast(_PREHASH_AggregatePermNextOwner, (U8)LLAggregatePermissions::AP_EMPTY);
                    msg->addU8Fast(_PREHASH_AggregatePermInventory, (U8)LLAggregatePermissions::AP_EMPTY);
                    msg->addS32Fast(_PREHASH_TransactionType, TRANS_UPLOAD_CHARGE);
                    msg->addStringFast(_PREHASH_Description, NULL);
                    try
                    {
                        if (msg->sendReliable(region->getHost()) <= 0)
                        {
                            // Zero does not prove non-entry (owner offer may
                            // have entered before its completion registry failed).
                            chargeUnknown = true;
                            LL_WARNS("UploadQueue") << "Legacy upload charge not confirmed; source retained without replay" << LL_ENDL;
                            return LLAdmission::refused(LLAdmission::Code::Unavailable);
                        }
                    }
                    catch (...)
                    {
                        chargeUnknown = true; // send may have entered; never replay
                        try { LL_WARNS("UploadQueue") << "Legacy upload charge uncertain; confirmed asset retained" << LL_ENDL; }
                        catch (const std::bad_alloc&) {}
                        return LLAdmission::refused(LLAdmission::Code::Unavailable);
                    }
                    chargeSent = true;
                    // Optional local balance display cannot turn an accepted
                    // charge into another send or a false upload refusal.
                    try { if (gStatusBar) gStatusBar->debitBalance(data->mExpectedUploadCost); }
                    catch (const std::bad_alloc&) {}
                }
                if (!createAccepted)
                {
                    const auto dest = data->mPreferredLocation == LLFolderType::FT_NONE
                        ? LLFolderType::assetTypeToFolderType(type) : data->mPreferredLocation;
                    const LLUUID folder = gInventory.findCategoryUUIDForType(dest);
                    if (folder.isNull()) return LLAdmission::refused(LLAdmission::Code::Unavailable);
                    const U32 permissions = data->mNextOwnerPerm == PERM_NONE ? PERM_MOVE | PERM_TRANSFER : data->mNextOwnerPerm;
                    const auto admission = create_inventory_item(gAgent.getID(), gAgent.getSessionID(), folder,
                        data->mAssetInfo.mTransactionID, data->mAssetInfo.getName(), data->mAssetInfo.getDescription(),
                        type, data->mInventoryType, NO_INV_SUBTYPE, permissions, LLPointer<LLInventoryCallback>(), 0);
                    if (!admission.accepted()) return admission;
                    createAccepted = true; // native child owns this write; no charge/store replay
                }
                defaultComplete = true;
            }
        }
        // Preserve the legacy picker chain, with a source-held next item. Peek
        // before advancing: local refusal must not silently skip a chosen file.
        auto& picker = LLFilePicker::instance();
        if (!nextPeeked)
        {
            const auto file = picker.getCurFile();
            if (file.empty()) { release(); return LLAdmission::admitted(); }
            if (file.capacity() > 65536) return LLAdmission::refused(LLAdmission::Code::TooLarge);
            nextFile = file;
            nextIndex = picker.getCurFileNum();
            nextPeeked = true;
        }
        if (!nextInfo)
        {
            std::string name = gDirUtilp->getBaseFileName(nextFile, true);
            LLStringUtil::replaceNonstandardASCII(name, '?');
            LLStringUtil::replaceChar(name, '|', '?');
            LLStringUtil::stripNonprintable(name);
            LLStringUtil::trim(name);
            nextInfo = std::make_shared<LLNewFileResourceUploadInfo>(nextFile, name, name, 0,
                LLFolderType::FT_NONE, LLInventoryType::IT_NONE, LLFloaterPerms::getNextOwnerPerms("Uploads"),
                LLFloaterPerms::getGroupPerms("Uploads"), LLFloaterPerms::getEveryonePerms("Uploads"), data->mExpectedUploadCost);
            size_t bytes = 0;
            if (!nextInfo->retainedBytes(NEXT_SOURCE_BYTES - 65536, bytes))
            { nextInfo.reset(); return LLAdmission::refused(LLAdmission::Code::TooLarge); }
        }
        if (!nextAccepted)
        {
            const auto admission = upload_new_resource(nextInfo);
            if (!admission.accepted()) return admission;
            nextAccepted = true;
        }
        if (!pickerAdvanced)
        {
            // A new picker selection must not be advanced by an older source.
            if (picker.getCurFileNum() == nextIndex && picker.getCurFile() == nextFile)
            {
                pickerAdvanced = true; // getNextFile increments before copying its result
                try { (void)picker.getNextFile(); }
                catch (const std::bad_alloc&) {} // child accepted; never ask for it twice
            }
        }
        release();
        return LLAdmission::admitted();
    }
    catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

private:
    bool prepared = false, preparationUnknown = false, storeAccepted = false;
    bool callbackEntered = false, chargeSent = false, chargeUnknown = false, createAccepted = false;
    bool fundsNotified = false, failureNotified = false, defaultComplete = false;
    bool nextPeeked = false, nextAccepted = false, pickerAdvanced = false;
    S32 nextIndex = 0;
    std::string nextFile;
    LLResourceUploadInfo::ptr_t nextInfo;
};
}

LLAdmission upload_new_resource(const LLResourceUploadInfo::ptr_t& uploadInfo,
    LLAssetStorage::LLStoreAssetCallback callback, void* userdata) try
{
    if (gDisconnected || LLApp::isExiting() || !uploadInfo) return LLAdmission::refused(LLAdmission::Code::Closed);
    const auto url = gAgent.getRegionCapability("NewFileAgentInventory");
    if (!url.empty()) return LLViewerAssetUpload::EnqueueInventoryUpload(url, uploadInfo);
    if (!gAssetStorage) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    const auto type = uploadInfo->getAssetType();
    if ((type == LLAssetType::AT_SOUND || type == LLAssetType::AT_TEXTURE || type == LLAssetType::AT_ANIMATION) &&
        !can_afford_transaction(uploadInfo->getExpectedUploadCost()))
    {
        LLBuyCurrencyHTML::openCurrencyFloater("", uploadInfo->getExpectedUploadCost());
        return LLAdmission::refused(LLAdmission::Code::Unavailable);
    }
    size_t charge = 0;
    if (!uploadInfo->retainedBytes(LL_ADMISSION_BYTE_LIMIT, charge)) return LLAdmission::refused(LLAdmission::Code::TooLarge);
    auto source = std::make_shared<LLLegacyUploadSource>();
    source->info = uploadInfo;
    using StoreFunction = void (*)(const LLUUID&, void*, S32, LLExtStat);
    const auto defaultCallback = callback.target<StoreFunction>();
    if (!defaultCallback || *defaultCallback != &upload_done_callback) source->callback = callback;
    source->data = std::make_unique<LLResourceData>();
    auto& data = *source->data;
    data.mAssetInfo.mTransactionID = uploadInfo->getTransactionId();
    data.mAssetInfo.mUuid = uploadInfo->getAssetId();
    data.mAssetInfo.mType = uploadInfo->getAssetType();
    data.mAssetInfo.mCreatorID = gAgentID;
    data.mInventoryType = uploadInfo->getInventoryType();
    data.mNextOwnerPerm = uploadInfo->getNextOwnerPerms();
    data.mExpectedUploadCost = uploadInfo->getExpectedUploadCost();
    data.mUserData = userdata;
    data.mAssetInfo.setName(uploadInfo->getName());
    data.mAssetInfo.setDescription(uploadInfo->getDescription());
    data.mPreferredLocation = uploadInfo->getDestinationFolderType();
    const auto add = [&](size_t bytes)
    { if (charge > LL_ADMISSION_BYTE_LIMIT || bytes > LL_ADMISSION_BYTE_LIMIT - charge) return false; charge += bytes; return true; };
    if (!add(sizeof(LLLegacyUploadSource) + sizeof(LLResourceData) + LLLegacyUploadSource::NEXT_SOURCE_BYTES) ||
        !add(data.mAssetInfo.getName().capacity()) || !add(data.mAssetInfo.getDescription().capacity()))
        return LLAdmission::refused(LLAdmission::Code::TooLarge);
    source->retained = charge;
    LLUploadQueue::Job job;
    job.mName = "Legacy upload";
    job.mInfo = uploadInfo;
    job.mRetainedBytes = charge;
    job.mAfter = [source](std::function<void()> release) { return source->advance(std::move(release)); };
    return LLUploadQueue::instance().submit(job); // reserve source BEFORE any store/charge/create
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }


void init_menu_file()
{
    view_listener_t::addCommit(new LLFileUploadImage(), "File.UploadImage");
    view_listener_t::addCommit(new LLFileUploadSound(), "File.UploadSound");
    view_listener_t::addCommit(new LLFileUploadAnim(), "File.UploadAnim");
    view_listener_t::addCommit(new LLFileUploadModel(), "File.UploadModel");
    view_listener_t::addCommit(new LLFileUploadModelBulk(), "File.UploadModelBulk");
    view_listener_t::addCommit(new LLFileUploadMaterial(), "File.UploadMaterial");
    view_listener_t::addCommit(new LLFileUploadBulk(), "File.UploadBulk");
    view_listener_t::addCommit(new LLFileUploadSoundNotecard(), "File.UploadSoundNotecard");
    view_listener_t::addCommit(new LLFileUploadTextNotecard(), "File.UploadTextNotecard");
    view_listener_t::addCommit(new LLFileUploadScriptFile(), "File.UploadScriptFile");
    view_listener_t::addCommit(new LLFileCloseWindow(), "File.CloseWindow");
    view_listener_t::addCommit(new LLFileCloseAllWindows(), "File.CloseAllWindows");
    view_listener_t::addEnable(new LLFileEnableCloseWindow(), "File.EnableCloseWindow");
    view_listener_t::addEnable(new LLFileEnableCloseAllWindows(), "File.EnableCloseAllWindows");
    view_listener_t::addCommit(new LLFileTakeSnapshotToDisk(), "File.TakeSnapshotToDisk");
    view_listener_t::addCommit(new LLFileQuit(), "File.Quit");

    view_listener_t::addEnable(new LLFileEnableUpload(), "File.EnableUpload");
    view_listener_t::addEnable(new LLFileEnableUploadModel(), "File.EnableUploadModel");
    view_listener_t::addEnable(new LLFileEnableUploadMaterial(), "File.EnableUploadMaterial");
    view_listener_t::addMenu(new LLMeshEnabled(), "File.MeshEnabled");
    view_listener_t::addMenu(new LLMeshUploadVisible(), "File.VisibleUploadModel");

    // "File.SaveTexture" moved to llpanelmaininventory so that it can be properly handled.
}
