/**
 * @file slposecreatorpanel.cpp
 * @brief Pose Creator's native window (#1669, #117): the keyframe list over the Pose Studio target,
 *        the animation options, .anim save / upload / local preview, over SLPoseCreator. The classic
 *        floater's controller on the native window (slposestudiodocs.h, slposewindow.h).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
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
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "slposewindow.h"
#include "slposestudiodocs.h"
#include "slposestudioview.h"

#include "lldir.h"
#include "llfilepicker.h"
#include "llfloaterpopout.h"
#include "lllocalanim.h"
#include "llviewermenufile.h"   // LLFilePickerReplyThread, upload_single_file
#include "llviewerobjectlist.h"
#include "llvoavatar.h"
#include "slposecreator.h"
#include "slposestudio.h"

#include <map>

namespace slpose
{
namespace
{
// The classic floater's strings.
const std::map<std::string, std::string> kStrings = {
    { "status_idle", "Pose in Pose Studio, set a time, then Add keyframe." },
    { "status_no_target", "Nothing to capture: pick a target in Pose Studio." },
    { "status_capture_failed", "Could not capture the pose (target gone or not posing)." },
    { "status_need_posing", "Start posing in Pose Studio to apply a keyframe." },
    { "status_stop_posing", "Stop posing in Pose Studio to preview: the poser outranks every animation." },
    { "status_added", "Keyframe [N] added." },
    { "status_updated", "Keyframe [N] updated from the current pose." },
    { "status_saved", "Saved [FILE]." },
    { "status_previewing", "Previewing on the target (Stop to end it)." },
    { "status_preview_failed", "The preview could not be played." },
    { "status_error", "Not written: [REASON]" },
    { "reason_no_keyframes", "there are no keyframes." },
    { "reason_no_bones", "no bone is animated (edit some in Pose Studio, or untick Edited bones only)." },
    { "reason_pack_failed", "the animation could not be encoded." },
    { "reason_write_failed", "the file could not be written." },
    { "reason_read_failed", "the file could not be read." },
    { "reason_not_anim", "that is not a Second Life animation (.anim, version 1.0)." },
    { "reason_capture_failed", "the pose could not be captured." },
    { "status_uploading", "Uploading \"[NAME]\"..." },
    { "status_upload_playing", "Uploaded \"[NAME]\" and playing it on you (posing stopped). It is in your inventory." },
    { "status_upload_failed", "Upload failed: [REASON]. Nothing was retried." },
    { "status_upload_cancelled", "Upload cancelled; nothing was charged." },
    { "status_upload_funds", "Not uploaded: it costs L$[PRICE] and you have L$[BALANCE]." },
    { "status_anim_ease_set", "[FILE]: ease in [IN] s, ease out [OUT] s (was [OLD_IN] / [OLD_OUT])." },
};

bool hasString(const std::string& key)
{
    return kStrings.count(key) != 0;
}

std::string getString(const std::string& key)
{
    const auto it = kStrings.find(key);
    return it != kStrings.end() ? it->second : key;
}

class Creator final : public Window
{
public:
    const char* name() const override { return SLPoseStudioView::CREATOR; }
    const char* title() const override { return "Pose Creator"; }
    const char* model() const override { return "posecreator"; }
    std::string markup() const override { return kCreatorRml; }
    float defaultWidth() const override { return 460.f; }
    float defaultHeight() const override { return 620.f; }
    float minWidth() const override { return 440.f; }
    float minHeight() const override { return 240.f; }

    void loaded() override
    {
        if (!mDefined)
        {
            // The classic spinners' ranges and initial values.
            defineNum("key_time", 0.f, 60.f, 0.1f, 2, 0.f);
            defineNum("duration_spin", 0.f, 60.f, 0.5f, 2, 0.f);
            defineNum("priority_spin", 0.f, 4.f, 1.f, 0, 4.f);
            defineNum("ease_in_spin", 0.f, 10.f, 0.1f, 2, 0.5f);
            defineNum("ease_out_spin", 0.f, 10.f, 0.1f, 2, 0.5f);
            mDefined = true;
        }
        mListDirty = true;
        mStatusDirty = true;
    }

    void onOpened() override
    {
        refreshList(mSelected);
        setStatus("status_idle");
    }

    void onClosed() override
    {
        onStopPreview();
    }

    void refresh() override
    {
        if (mListDirty)
            showList();
        if (mStatusDirty)
        {
            mStatusDirty = false;
            setText("status_text", mStatus);
        }
        for (const auto& [id, on] : mChecks)
            setToggle(id, on);
        selectValue("hand_combo", llformat("%d", mHand));
    }

    void action(const std::string& act, Rml::Element* e, bool dbl) override
    {
        if (act == "row")
        {
            std::string list;
            const S32 row = rowOf(e, list);
            if (row >= 0)
            {
                mSelected = row;
                onSelected();
                if (dbl)
                    onGoTo();
            }
            return;
        }
        if (act == "add") onAdd();
        else if (act == "update") onUpdate();
        else if (act == "delete") onDelete();
        else if (act == "goto") onGoTo();
        else if (act == "clear") onClear();
        else if (act == "save") onSave();
        else if (act == "upload") onUpload();
        else if (act == "upload_play") onUploadAndPlay();
        else if (act == "anim_ease") onSetAnimEase();
        else if (act == "preview") onPreview();
        else if (act == "stop_preview") onStopPreview();
    }

    void choice(const std::string& id, const std::string& value) override
    {
        if (id == "hand_combo")
            mHand = atoi(value.c_str());
    }

    void toggled(const std::string& id, bool on) override
    {
        mChecks[id] = on;
        setToggle(id, on);
    }

    void number(const std::string& id, F32) override
    {
        if (id == "key_time")
            onTimeChanged();
    }


private:
    SLPoseCreator::Options readOptions()
    {
        SLPoseCreator::Options opt;
        opt.mDuration = num("duration_spin").value;
        opt.mLoop = mChecks["loop_check"];
        opt.mPriority = ll_round(num("priority_spin").value);
        opt.mEaseIn = num("ease_in_spin").value;
        opt.mEaseOut = num("ease_out_spin").value;
        opt.mHandPose = (U32)llmax(0, mHand);
        opt.mEditedOnly = mChecks["edited_only_check"];
        opt.mPelvisPosition = mChecks["pelvis_pos_check"];
        return opt;
    }

    void refreshList(S32 select = -1)
    {
        const auto& keys = SLPoseCreator::instance().getKeyframes();
        mSelected = (select >= 0 && select < (S32)keys.size()) ? select : -1;
        mListDirty = true;
        showList();
    }
    void showList()
    {
        mListDirty = false;
        const auto& keys = SLPoseCreator::instance().getKeyframes();
        if (mSelected >= (S32)keys.size())
            mSelected = -1;
        std::vector<std::string> rows;
        for (size_t i = 0; i < keys.size(); ++i)
            rows.push_back(llformat("<span class=\"c\" style=\"width: 30dp;\">%d</span><span class=\"c grow\">%.2f</span>"
                                    "<span class=\"c\" style=\"width: 50dp;\">%d</span>",
                                    (S32)i + 1, keys[i].mTime, (S32)keys[i].mEdited.size()));
        std::vector<S32> sel;
        if (mSelected >= 0)
            sel.push_back(mSelected);
        setRows("key_list", rows, sel);
        const bool any_sel = mSelected >= 0;
        setEnabled("update_btn", any_sel);
        setEnabled("delete_btn", any_sel);
        setEnabled("goto_btn", any_sel);
        const bool any = !keys.empty();
        setEnabled("save_btn", any);
        setEnabled("upload_btn", any);
        setEnabled("upload_play_btn", any);
        setEnabled("preview_btn", any);
        setEnabled("clear_btn", any);
    }

    void setStatus(const std::string& key, const LLSD& args = LLSD())
    {
        std::string text = hasString(key) ? getString(key) : key;
        for (LLSD::map_const_iterator it = args.beginMap(); it != args.endMap(); ++it)
            LLStringUtil::replaceString(text, "[" + it->first + "]", it->second.asString());
        mStatus = text;
        mStatusDirty = true;
    }

    void onAdd()
    {
        LLVOAvatar* avatar = SLPoseStudio::instance().getTarget();
        if (!avatar)
        {
            setStatus("status_no_target");
            return;
        }
        const S32 idx = SLPoseCreator::instance().addKeyframe(avatar, num("key_time").value);
        if (idx < 0)
        {
            setStatus("status_capture_failed");
            return;
        }
        // Next keyframe one second later by default.
        setNum("key_time", llmin(num("key_time").value + 1.f, SLPoseCreator::MAX_DURATION));
        refreshList(idx);
        LLSD args;
        args["N"] = idx + 1;
        setStatus("status_added", args);
    }
    void onUpdate()
    {
        const S32 idx = mSelected;
        LLVOAvatar* avatar = SLPoseStudio::instance().getTarget();
        if (idx < 0 || !avatar || !SLPoseCreator::instance().recapture(idx, avatar))
        {
            setStatus("status_capture_failed");
            return;
        }
        refreshList(idx);
        LLSD args;
        args["N"] = idx + 1;
        setStatus("status_updated", args);
    }
    void onDelete()
    {
        const S32 idx = mSelected;
        SLPoseCreator::instance().removeKeyframe(idx);
        refreshList(llmax(0, idx - 1));
    }
    void onGoTo()
    {
        const S32 idx = mSelected;
        LLVOAvatar* avatar = SLPoseStudio::instance().getTarget();
        if (idx < 0 || !avatar)
            return;
        if (!SLPoseStudio::instance().isPosing(avatar))
        {
            setStatus("status_need_posing");
            return;
        }
        if (!SLPoseCreator::instance().applyKeyframe(idx, avatar))
            setStatus("status_capture_failed");
    }
    void onClear()
    {
        SLPoseCreator::instance().clear();
        setNum("key_time", 0.f);
        refreshList();
    }
    void onTimeChanged()
    {
        const S32 idx = mSelected;
        if (idx < 0)
            return;   // the time of the next Add
        const S32 moved = SLPoseCreator::instance().setKeyframeTime(idx, num("key_time").value);
        refreshList(moved);
    }
    void onSelected()
    {
        const S32 idx = mSelected;
        const auto& keys = SLPoseCreator::instance().getKeyframes();
        if (idx >= 0 && idx < (S32)keys.size())
            setNum("key_time", keys[idx].mTime);
        refreshList(idx);
    }
    void onSave()
    {
        LLFilePickerReplyThread::startPicker(
            [this](const std::vector<std::string>& files, LLFilePicker::ELoadFilter, LLFilePicker::ESaveFilter)
            {
                if (isOpen() && !files.empty())
                    onSaveTo(files.front());
            },
            LLFilePicker::FFSAVE_ANIM, "pose.anim");
    }
    void onSaveTo(const std::string& path)
    {
        std::string error;
        LLSD args;
        if (!SLPoseCreator::instance().exportAnim(path, readOptions(), error))
        {
            args["REASON"] = hasString("reason_" + error) ? getString("reason_" + error) : error;
            setStatus("status_error", args);
            return;
        }
        args["FILE"] = gDirUtilp->getBaseFileName(path);
        setStatus("status_saved", args);
    }
    // Writes the animation to the scratch file; empty on error (status set).
    std::string writeScratch(const std::string& leaf)
    {
        const std::string path = gDirUtilp->getExpandedFilename(LL_PATH_TEMP, leaf);
        std::string error;
        if (!SLPoseCreator::instance().exportAnim(path, readOptions(), error))
        {
            LLSD args;
            args["REASON"] = hasString("reason_" + error) ? getString("reason_" + error) : error;
            setStatus("status_error", args);
            return std::string();
        }
        return path;
    }
    void onUpload()
    {
        const std::string path = writeScratch("slipstream_pose_creator.anim");
        if (path.empty())
            return;
        // The standard upload path: an .anim opens the animation upload floater as it is.
        upload_single_file({ path }, LLFilePicker::FFLOAD_ANIM, LLUUID::null);
    }
    void onUploadAndPlay()
    {
        std::vector<U8> bytes;
        std::string error;
        if (!SLPoseCreator::instance().buildAnim(readOptions(), bytes, error))
        {
            LLSD args;
            args["REASON"] = hasString("reason_" + error) ? getString("reason_" + error) : error;
            setStatus("status_error", args);
            return;
        }
        // Never more than one upload from one click: the button waits for the answer.
        setEnabled("upload_play_btn", false);
        SLPoseCreator::uploadAndPlay(bytes, field("anim_name"),
            [this](const std::string& key, const LLSD& args)
            {
                setStatus(key, args);
                if (key != "status_uploading")
                    setEnabled("upload_play_btn", !SLPoseCreator::instance().getKeyframes().empty());
            });
    }
    void onSetAnimEase()
    {
        LLFilePickerReplyThread::startPicker(
            [this](const std::vector<std::string>& files, LLFilePicker::ELoadFilter, LLFilePicker::ESaveFilter)
            {
                if (isOpen() && !files.empty())
                    onSetAnimEaseFile(files.front());
            },
            LLFilePicker::FFLOAD_ANIM, false);
    }
    void onSetAnimEaseFile(const std::string& path)
    {
        std::string error;
        F32 old_in = 0.f, old_out = 0.f;
        const F32 ease_in = num("ease_in_spin").value;
        const F32 ease_out = num("ease_out_spin").value;
        LLSD args;
        if (!SLPoseCreator::readAnimFileEase(path, old_in, old_out, error)
            || !SLPoseCreator::setAnimFileEase(path, ease_in, ease_out, error))
        {
            args["REASON"] = hasString("reason_" + error) ? getString("reason_" + error) : error;
            setStatus("status_error", args);
            return;
        }
        args["FILE"] = gDirUtilp->getBaseFileName(path);
        args["IN"] = llformat("%.2f", llclamp(ease_in, 0.f, 10.f));
        args["OUT"] = llformat("%.2f", llclamp(ease_out, 0.f, 10.f));
        args["OLD_IN"] = llformat("%.2f", old_in);
        args["OLD_OUT"] = llformat("%.2f", old_out);
        setStatus("status_anim_ease_set", args);
    }
    void onPreview()
    {
        LLVOAvatar* avatar = SLPoseStudio::instance().getTarget();
        if (!avatar)
        {
            setStatus("status_no_target");
            return;
        }
        // The poser's joint overrides outrank every animation: the preview needs posing off.
        if (SLPoseStudio::instance().isPosing(avatar))
        {
            setStatus("status_stop_posing");
            return;
        }
        onStopPreview();
        const std::string path = writeScratch("slipstream_pose_creator_preview.anim");
        if (path.empty())
            return;
        LLLocalAnimMgr& mgr = LLLocalAnimMgr::instance();
        // A fresh unit per preview: the keyframe cache is keyed by the motion id, so re-loading
        // under a new id is what picks the edited animation up.
        const LLUUID old = mgr.getUnitID(path);
        if (old.notNull())
            mgr.delUnit(old);
        const LLUUID id = mgr.addUnit(path);
        if (id.isNull() || !mgr.playOnAvatar(avatar, id))
        {
            setStatus("status_preview_failed");
            return;
        }
        mPreviewAnim = id;
        mPreviewAvatar = avatar->getID();
        // The preview plays on the world avatar, not inside a UI surface.
        LLFloaterPopout::showWorldView();
        setStatus("status_previewing");
    }
    void onStopPreview()
    {
        if (mPreviewAnim.isNull())
            return;
        if (LLVOAvatar* avatar = dynamic_cast<LLVOAvatar*>(gObjectList.findObject(mPreviewAvatar)))
            LLLocalAnimMgr::instance().stopOnAvatar(avatar);
        LLLocalAnimMgr::instance().delUnit(mPreviewAnim);
        mPreviewAnim.setNull();
        mPreviewAvatar.setNull();
        setStatus("status_idle");
    }

    bool mDefined = false;
    S32 mSelected = -1;
    S32 mHand = 0;      // the classic combo started on its first item (Hands: spread)
    bool mListDirty = true, mStatusDirty = true;
    std::string mStatus;
    // The classic check boxes (initial_value="true").
    std::map<std::string, bool> mChecks = { { "loop_check", true }, { "edited_only_check", true }, { "pelvis_pos_check", true } };
    LLUUID mPreviewAnim;     // local anim id of the running preview
    LLUUID mPreviewAvatar;
};
} // namespace

std::unique_ptr<Window> makeCreator()
{
    return std::make_unique<Creator>();
}
} // namespace slpose
