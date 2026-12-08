/**
 * @file slposestudiopanel.cpp
 * @brief Pose Studio's native window (#1669, #500): the figure bone picker, the OP Pose HUD dials,
 *        the side tools, the pose library, the sequence, look-at sync and the IK options, over
 *        SLPoseStudio / SLPoseIK / SLPoseSync / SLPoseLookAt. The classic floater's controller,
 *        moved onto the native window: the same calls, in the same order, with the same refresh
 *        rules; only the drawing is the kit's (slposestudiodocs.h, slposewindow.h).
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

#include "llagent.h"
#include "llavatarname.h"
#include "llavatarnamecache.h"
#include "llcharacter.h"
#include "llcontrolavatar.h"
#include "lldir.h"
#include "lldiriterator.h"
#include "llfloateravatarpicker.h"
#include "llfloaterreg.h"
#include "llinventorymodel.h"
#include "llnotificationsutil.h"
#include "llsdserialize.h"
#include "llsdutil.h"
#include "lltrans.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"
#include "llvoavatarself.h"
#include "llvovolume.h"
#include "slbridge.h"
#include "slposecreator.h"
#include "slposedialmath.h"
#include "slposeik.h"
#include "slposelookat.h"
#include "slposestudio.h"
#include "slposesync.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace slpose
{
namespace
{
constexpr S32 TARGET_REFRESH_FRAMES = 120;
constexpr F32 FIGURE_W = 300.f, FIGURE_H = 330.f;
constexpr F32 FIGURE_MARGIN = 6.f;
constexpr F32 DOT_RADIUS = 5.f;
constexpr F32 PICK_SLOP = 1.8f;     // pick radius as a multiple of the dot radius
constexpr S32 DIAL_SEGMENTS = 36;   // the ring: a dot every 5 degrees of the half circle

enum EDial { DIAL_X = 0, DIAL_Y, DIAL_Z, DIAL_COUNT };
const char* const DIAL_NAMES[] = { "dial_x", "dial_y", "dial_z" };
const char* const SPINNER_NAMES[] = { "spin_x", "spin_y", "spin_z" };
const char* const POS_NAMES[] = { "pos_x", "pos_y", "pos_z" };
const char* const SCALE_NAMES[] = { "scale_x", "scale_y", "scale_z" };

// The classic floater's strings.
const std::map<std::string, std::string> kStrings = {
    { "pose_start_label", "Pose" },
    { "pose_stop_label", "Stop posing" },
    { "status_no_target", "Nothing to pose here." },
    { "status_not_posing", "Not posing. Press Pose to start." },
    { "status_posing", "Posing. Pick a bone, then turn the dials." },
    { "status_playing", "Playing the pose sequence." },
    { "bridge_starting", "Starting the helper..." },
    { "bridge_ready", "Helper ready." },
    { "bridge_unavailable", "Sharing unavailable: [REASON]" },
    { "unignore_label", "Show again" },
    { "ignore_label", "Ignore" },
    { "unblock_label", "Allow requests" },
    { "ignored_suffix", "ignored" },
    { "blocked_suffix", "requests blocked" },
    { "no_synced", "(nobody shares a pose)" },
    { "reason_not_someone_else", "Pick someone other than yourself." },
    { "reason_not_here", "They need to be in this region with you." },
    { "reason_already_granted", "They already let you pose them; pick them under Posing." },
    { "reason_wait", "You asked them less than a minute ago." },
    { "reason_starting", "The helper is starting; try again in a few seconds." },
    { "reason_unavailable", "The helper cannot run here (no scripts, or RLV)." },
    { "reason_rlv", "RLV does not let you send pose requests right now." },
    { "status_asked", "Request sent. When they accept, pick them under Posing." },
    { "status_posed_by", "People posing you: [COUNT]." },
    { "lookat_auto", "Auto ([MAP])" },
    { "lookat_none", "(nobody sends look-at)" },
    { "lookat_mute_label", "Mute" },
    { "lookat_unmute_label", "Unmute" },
    { "lookat_muted_suffix", "muted" },
    { "lookat_status_sending", "Sending your look-at ([MAP])." },
    { "lookat_status_no_target", "Sending ([MAP]); not looking at anything right now." },
    { "lookat_status_helper", "Not sending yet: waiting for the helper object." },
    { "lookat_status_rlv", "Not sending: RLV restricts the pose channel." },
    { "lookat_status_disabled", "Not sending: \"Disable Look At Animation\" is on." },
    { "lookat_status_ao", "Not sending: your AO keeps your head still (AO option \"Keep head still\")." },
    { "status_ease_set", "[POSE]: ease-in set to [EASE] s (the bones were not re-saved)." },
    { "status_upload_need_self", "Upload and play works on yourself: pick yourself under Posing and pose." },
    { "status_uploading", "Uploading \"[NAME]\"..." },
    { "status_upload_playing", "Uploaded \"[NAME]\" and playing it on you (posing stopped). It is in your inventory." },
    { "status_upload_failed", "Upload failed: [REASON]. Nothing was retried." },
    { "status_upload_cancelled", "Upload cancelled; nothing was charged." },
    { "upload_reason_no_bones", "no bone is posed (edit some first)" },
    { "upload_reason_capture_failed", "the pose could not be captured" },
    { "upload_reason_pack_failed", "the animation could not be encoded" },
    { "status_upload_funds", "Not uploaded: it costs L$[PRICE] and you have L$[BALANCE]." },
};

bool hasString(const std::string& key)
{
    return kStrings.count(key) != 0;
}

std::string getString(const std::string& key, const LLStringUtil::format_map_t& args = LLStringUtil::format_map_t())
{
    const auto it = kStrings.find(key);
    std::string text = it != kStrings.end() ? it->second : key;
    if (!args.empty())
        LLStringUtil::format(text, args);
    return text;
}

std::string targetName(LLVOAvatar* avatar)
{
    if (!avatar)
        return std::string();
    if (avatar->isSelf())
        return LLTrans::getString("SLPoseStudioMyself");
    if (avatar->isControlAvatar())
    {
        LLControlAvatar* control_av = dynamic_cast<LLControlAvatar*>(avatar);
        const LLVOVolume* root_volume = control_av ? control_av->mRootVolp : nullptr;
        const LLViewerObject* root_edit = root_volume ? root_volume->getRootEdit() : nullptr;
        if (root_edit && root_edit->isAttachment())
        {
            if (const LLViewerInventoryItem* item = gInventory.getItem(root_edit->getAttachmentItemID()))
                return item->getName();
        }
        return LLTrans::getString("SLPoseStudioAnimesh") + " " + avatar->getID().asString().substr(0, 8);
    }
    return avatar->getFullname();
}

// The figure is data, not art (classic SLPoseFigureCtrl): app_settings/posestudio/<figure_file>
// lists views (body, hands, face, ...) and per view the bones as normalised hotspots with an
// optional parent to draw a line to and an optional UI image behind them.
struct FigureBone
{
    std::string mJoint, mLabel, mParent;
    F32 mX = 0.5f, mY = 0.5f;
};
struct FigureView
{
    std::string mId, mLabel, mImage;
    F32 mAspect = 1.f;
    std::vector<FigureBone> mBones;
};
enum EBoneState { BONE_NORMAL = 0, BONE_CHANGED, BONE_MISSING };

// Settings the classic XUI bound to its controls (control_name / visibility_control).
struct BoundCheck { const char* id; const char* control; };
const BoundCheck kBoundChecks[] = {
    { "ik_check", "SLPoseStudioIKHandles" },
    { "fk_bones_check", "SLPoseStudioFKBones" },
    { "fk_all_bento_check", "SLPoseStudioFKAllBento" },
    { "ik_bento_check", "SLPoseStudioIKBentoChains" },
    { "bone_alone_check", "SLPoseStudioBoneAlone" },
    { "lookat_send_check", "SLLookAtSyncSend" },
    { "lookat_show_check", "SLLookAtSyncShow" },
    { "lookat_self_check", "SLLookAtSyncShowSelf" },
    { "lookat_move_eyes_check", "SLLookAtMoveEyes" },
    { "ik_follow_check", "SLPoseStudioIKFollowRoot" },
};
struct BoundNum { const char* id; const char* control; F32 lo, hi, inc; S32 digits; };
const BoundNum kBoundNums[] = {
    { "edit_ease_spin", "SLPoseStudioEditEase", 0.f, 5.f, 0.05f, 2 },
    { "lookat_strength_spin", "SLLookAtSyncStrength", 0.f, 1.f, 0.05f, 2 },
    { "lookat_limit_spin", "SLLookAtSyncLimitScale", 0.25f, 1.5f, 0.05f, 2 },
    { "lookat_ease_spin", "SLLookAtSyncEase", 0.f, 5.f, 0.1f, 2 },
    { "lookat_eye_range_spin", "SLLookAtEyeRange", 0.f, 45.f, 1.f, 0 },
};

class Studio final : public Window
{
public:
    Studio()
    {
        // The dials' classic ranges until a bone sets them.
        mDials[DIAL_X].setRange(-180.f, 180.f);
        mDials[DIAL_Y].setRange(-90.f, 90.f);
        mDials[DIAL_Z].setRange(-180.f, 180.f);
        for (S32 i = 0; i < DIAL_COUNT; ++i)
            mDials[i].mLabel = std::string(1, (char)('X' + i));
        // Classic postBuild: the controller's connections and state, made once.
        SLPoseStudio& studio = SLPoseStudio::instance();
        mChangedConnection = studio.setChangedCallback([this]()
            {
                mRefreshPending = true;
                mPoseListDirty = true;
                mSequenceDirty = true;
            });
        mEditedConnection = studio.setEditedCallback([this](const LLUUID&, bool)
            {
                // Our own dial drags already show their values; anything else (load, reset,
                // mirror partner, sync) re-reads the bone.
                if (!mApplyingDials)
                    mRefreshPending = true;
                mUploadStatus.clear();
            });
        mSyncConnection = SLPoseSync::instance().setChangedCallback([this]() { mSyncDirty = true; mRefreshPending = true; });
        mLookAtConnection = SLPoseLookAt::instance().setChangedCallback([this]() { mLookAtDirty = true; });
        // IK handles (#530)
        SLPoseIK::instance();

        refreshFigureList();
        const std::string figure = gSavedSettings.getString("SLPoseStudioFigure");
        if (figure.empty() || figure == "figure_human.xml" || !loadFigure(figure))
            loadFigure("figure_human.xml");
        mFigureFile = figure;
        mSnap = (F32)(S32)gSavedSettings.getF32("SLPoseStudioSnapDegrees");
        applyDialSettings();
    }

    const char* name() const override { return SLPoseStudioView::STUDIO; }
    const char* title() const override { return "Pose Studio"; }
    const char* model() const override { return "posestudio"; }
    std::string markup() const override { return kStudioRml; }
    float defaultWidth() const override { return 760.f; }
    float defaultHeight() const override { return 800.f; }
    float minWidth() const override { return 740.f; }
    float minHeight() const override { return 300.f; }

    void loaded() override
    {
        for (S32 i = 0; i < DIAL_COUNT; ++i)
        {
            const Dial& d = mDials[i];
            defineNum(SPINNER_NAMES[i], d.mMin, d.mMax, 1.f, 1, d.mValue);
            buildDial((EDial)i);
        }
        for (S32 i = 0; i < 3; ++i)
        {
            defineNum(POS_NAMES[i], -1.f, 1.f, 0.005f, 3, num(POS_NAMES[i]).value);
            defineNum(SCALE_NAMES[i], -1.f, 2.f, 0.01f, 3, num(SCALE_NAMES[i]).value);
        }
        for (const BoundNum& b : kBoundNums)
            defineNum(b.id, b.lo, b.hi, b.inc, b.digits, gSavedSettings.getF32(b.control));
        defineNum("save_ease_spin", 0.f, 5.f, 0.1f, 2, mSaveEaseSet ? num("save_ease_spin").value : 0.5f);
        defineNum("hold_spin", 0.25f, 600.f, 0.5f, 1, mHoldSet ? num("hold_spin").value : 3.f);
        defineNum("seq_ease_spin", -1.f, 5.f, 0.1f, 1, mSeqEaseSet ? num("seq_ease_spin").value : -1.f);
        mSaveEaseSet = mHoldSet = mSeqEaseSet = true;
        setDialSteps();
        mFigureBuilt = false;
        mTargetEntries.clear();
        mRefreshPending = mPoseListDirty = mSequenceDirty = mSyncDirty = mLookAtDirty = true;
        mTargetRefreshCountdown = 0;
        mLookAtStatusCountdown = 0;
        mFiguresShown = false;
    }

    void onOpened() override
    {
        SLPoseStudio& studio = SLPoseStudio::instance();
        studio.createUserPoseDirectoryIfNeeded();
        refreshTargets();

        static LLCachedControl<bool> auto_start(gSavedSettings, "SLPoseStudioAutoStart", true);
        if (auto_start)
        {
            LLVOAvatar* avatar = getTarget();
            if (avatar && !studio.isPosing(avatar))
                studio.startPosing(avatar);
        }

        if (mSelected.empty())
        {
            mSelected = "mHead";
            onBoneSelected();
        }
        mRefreshPending = mPoseListDirty = mSequenceDirty = true;
    }

    void onClosed() override
    {
        for (Dial& d : mDials)
            d.mDragging = false;
        mDragDial = -1;
        // The person picker "Pose other..." opened goes with the studio (a classic dependent floater).
        LLFloaterReg::hideInstance("avatar_picker", LLSD(std::string(name())));
        if (SLPoseIK::instanceExists())
            SLPoseIK::instance().reset();   // pins, poles and drag history end with the studio
        if (gSavedSettings.getBOOL("SLPoseStudioStopOnClose"))
            SLPoseStudio::instance().stopAll();
    }

    // The classic draw(): the same refreshes on the same counters and flags.
    void refresh() override
    {
        if (!doc)
            return;
        if (--mTargetRefreshCountdown <= 0)
        {
            mTargetRefreshCountdown = TARGET_REFRESH_FRAMES;
            refreshTargets();
        }
        if (!mFiguresShown)
        {
            showFigureChoices();
            mFiguresShown = true;
        }
        if (mPoseListDirty)
            refreshPoseList();
        if (mSequenceDirty)
            refreshSequence();
        if (mSyncDirty)
        {
            mSyncDirty = false;
            refreshSync();
        }
        if (mLookAtDirty)
        {
            mLookAtDirty = false;
            refreshLookAt();
        }
        if (--mLookAtStatusCountdown <= 0)
        {
            mLookAtStatusCountdown = TARGET_REFRESH_FRAMES;
            refreshLookAtStatus();
        }
        if (mRefreshPending)
        {
            mRefreshPending = false;
            refreshPosingState();
            refreshBoneControls();
        }
        refreshBound();
        refreshFigure();
        for (S32 i = 0; i < DIAL_COUNT; ++i)
            showDial((EDial)i);
    }

    // ---- input ----
    void action(const std::string& act, Rml::Element* e, bool dbl) override
    {
        if (act == "row")
        {
            std::string list;
            const S32 row = rowOf(e, list);
            const MASK mask = gKeyboard ? gKeyboard->currentMask(false) : MASK_NONE;
            if (list == "pose_list")
            {
                if (row >= 0 && row < (S32)mPoseNames.size())
                {
                    mPoseSel = mPoseNames[row];
                    showPoseList();
                    onPoseSelected();
                    if (dbl)
                        onLoadPose();
                }
            }
            else if (list == "sequence_list" && !dbl)
            {
                clickSequence(row, mask);
                onSequenceSelected();
            }
            return;
        }
        if (act == "pose") onPoseToggle();
        else if (act == "stop_posed") onStopBeingPosed();
        else if (act == "undo") onUndo();
        else if (act == "redo") onRedo();
        else if (act == "reset_bone") onResetBone();
        else if (act == "reset_all") onResetAll();
        else if (act == "ik_unpin") SLPoseIK::instance().clearPins();
        else if (act == "ik_snap") SLPoseIK::instance().snapToBones();
        else if (act == "export") onExport();
        else if (act == "pose_other") onPoseOther();
        else if (act == "release") onRelease();
        else if (act == "ignore") onIgnoreToggled();
        else if (act == "classic") LLFloaterReg::showInstance("fs_poser");
        else if (act == "creator") openWindow(SLPoseStudioView::CREATOR);
        else if (act == "save") onSavePose();
        else if (act == "load") onLoadPose();
        else if (act == "delete") onDeletePose();
        else if (act == "add_seq") onAddToSequence();
        else if (act == "set_ease") onSetPoseEase();
        else if (act == "prev") SLPoseStudio::instance().stepSequence(-1);
        else if (act == "next") SLPoseStudio::instance().stepSequence(1);
        else if (act == "play") SLPoseStudio::instance().play();
        else if (act == "stop") SLPoseStudio::instance().stopPlayback();
        else if (act == "seq_up") onSequenceMove(-1);
        else if (act == "seq_down") onSequenceMove(1);
        else if (act == "seq_remove") onSequenceRemove();
        else if (act == "lookat_mute") onLookAtMuteToggled();
        else if (act == "upload_play") onUploadAndPlay();
    }

    void choice(const std::string& id, const std::string& value) override
    {
        if (id == "target_combo") onTargetSelected(value);
        else if (id == "figure_combo") onFigureSelected(value);
        else if (id == "view_combo") onViewSelected(value);
        else if (id == "snap_combo") onSnapChanged(value);
        else if (id == "dial_frame_combo")
        {
            // #1566: dial frame (HUD / local / parent / world), bound to SLPoseStudioDialFrame.
            gSavedSettings.setS32("SLPoseStudioDialFrame", atoi(value.c_str()));
            mFrameJoint.clear();    // start over from the bone as it is
            mRefreshPending = true;
        }
        else if (id == "ik_eyes_combo")
            gSavedSettings.setS32("SLPoseStudioIKEyeBones", atoi(value.c_str())); // #1566 SLPoseStudioIKEyeBones
        else if (id == "synced_combo") mSyncDirty = true;
        else if (id == "lookat_map_combo") onLookAtMapSelected(value);
        else if (id == "lookat_people_combo") mLookAtDirty = true;
    }

    void toggled(const std::string& id, bool on) override
    {
        for (const BoundCheck& b : kBoundChecks)
            if (id == b.id)
            {
                gSavedSettings.setBOOL(b.control, on);
                setToggle(id, on);
                return;
            }
        if (id == "mirror_check") SLPoseStudio::instance().setMirror(on);
        else if (id == "freeze_check") SLPoseStudio::instance().setFreeze(on);
        else if (id == "loop_check") SLPoseStudio::instance().setLoop(on);
        else if (id == "share_check") SLPoseSync::instance().setSharing(on);
        else if (id == "show_others_check") SLPoseSync::instance().setShowingOthers(on);
        setToggle(id, on);
        mRefreshPending = true;
    }

    void number(const std::string& id, F32 value) override
    {
        for (const BoundNum& b : kBoundNums)
            if (id == b.id)
            {
                gSavedSettings.setF32(b.control, value);
                return;
            }
        for (S32 i = 0; i < DIAL_COUNT; ++i)
            if (id == SPINNER_NAMES[i])
            {
                onSpinnerChanged((EDial)i, value);
                return;
            }
        for (S32 i = 0; i < 3; ++i)
        {
            if (id == POS_NAMES[i])
            {
                onPositionChanged();
                return;
            }
            if (id == SCALE_NAMES[i])
            {
                onScaleChanged();
                return;
            }
        }
        if (id == "hold_spin") onSequenceHoldChanged();
        else if (id == "seq_ease_spin")
            // #1566: every selected step at once (the pose files are not touched).
            SLPoseStudio::instance().setSequenceEases(selectedSequenceIndices(), value);
    }

    // The dials and the figure take their own presses.
    bool press(Rml::Element* hover, float x, float y, MASK mask) override
    {
        const S32 dial = dialUnder(hover);
        if (dial >= 0)
        {
            dialPress((EDial)dial, x, y);
            return true;
        }
        for (Rml::Element* e = hover; e; e = e->GetParentNode())
            if (e->GetId() == "figure")
            {
                figurePress(e, x, y);
                return true;
            }
        return false;
    }
    void drag(float x, float y, MASK mask) override
    {
        if (mDragDial >= 0)
            dialDrag((EDial)mDragDial, x, y, mask);
    }
    void release(float, float, MASK) override { endDialDrag(); }
    void captureLost() override { endDialDrag(); }
    bool wheelControl(Rml::Element* hover, S32 clicks, MASK mask) override
    {
        const S32 dial = dialUnder(hover);
        if (dial < 0)
            return false;
        dialWheel((EDial)dial, clicks, mask);
        return true;
    }

    // #1566: pick this bone in the figure (an FK bone clicked in the world).
    void selectBone(const std::string& joint_name)
    {
        if (joint_name.empty() || mSelected == joint_name)
            return;
        mSelected = joint_name;
        onBoneSelected();
    }

private:
    // ---- figure ----
    bool loadFigure(const std::string& file_name)
    {
        mViews.clear();
        mViewIndex = 0;
        const std::string path = gDirUtilp->getExpandedFilename(LL_PATH_APP_SETTINGS, "posestudio", file_name);
        llifstream infile(path.c_str());
        if (!infile.is_open())
        {
            LL_WARNS("PoseStudio") << "Cannot open pose figure " << path << LL_ENDL;
            return false;
        }
        LLSD data;
        if (LLSDSerialize::fromXML(data, infile) == LLSDParser::PARSE_FAILURE || !data.isMap())
        {
            LL_WARNS("PoseStudio") << "Cannot parse pose figure " << path << LL_ENDL;
            return false;
        }
        for (const LLSD& view_data : llsd::inArray(data["views"]))
        {
            FigureView view;
            view.mId = view_data["id"].asString();
            view.mLabel = view_data["label"].asString();
            view.mAspect = view_data.has("aspect") ? llclamp((F32)view_data["aspect"].asReal(), 0.2f, 5.f) : 1.f;
            view.mImage = view_data["image"].asString();
            for (const LLSD& bone_data : llsd::inArray(view_data["bones"]))
            {
                FigureBone bone;
                bone.mJoint = bone_data["joint"].asString();
                bone.mLabel = bone_data.has("label") ? bone_data["label"].asString() : bone.mJoint;
                bone.mParent = bone_data["parent"].asString();
                bone.mX = llclamp((F32)bone_data["x"].asReal(), 0.f, 1.f);
                bone.mY = llclamp((F32)bone_data["y"].asReal(), 0.f, 1.f);
                if (!bone.mJoint.empty())
                    view.mBones.push_back(bone);
            }
            if (!view.mBones.empty())
                mViews.push_back(view);
        }
        mFigureBuilt = false;
        return !mViews.empty();
    }
    const FigureView* currentView() const
    {
        return (mViewIndex >= 0 && mViewIndex < (S32)mViews.size()) ? &mViews[mViewIndex] : nullptr;
    }
    std::string viewId() const
    {
        const FigureView* view = currentView();
        return view ? view->mId : std::string();
    }
    void setView(const std::string& id)
    {
        for (S32 i = 0; i < (S32)mViews.size(); ++i)
            if (mViews[i].mId == id && i != mViewIndex)
            {
                mViewIndex = i;
                mFigureBuilt = false;
                return;
            }
    }
    // Switches to the first view that has the joint, if the current one does not.
    void showJoint(const std::string& joint)
    {
        if (const FigureView* view = currentView())
            for (const FigureBone& bone : view->mBones)
                if (bone.mJoint == joint)
                    return;
        for (S32 i = 0; i < (S32)mViews.size(); ++i)
            for (const FigureBone& bone : mViews[i].mBones)
                if (bone.mJoint == joint)
                {
                    mViewIndex = i;
                    mFigureBuilt = false;
                    return;
                }
    }
    // Largest rect of the view's aspect that fits, centred (classic y-up frame, dp).
    static void figureRect(const FigureView& view, F32& left, F32& bottom, F32& w, F32& h)
    {
        const F32 avail_w = FIGURE_W - 2.f * FIGURE_MARGIN, avail_h = FIGURE_H - 2.f * FIGURE_MARGIN;
        w = avail_w;
        h = (F32)ll_round(w / view.mAspect);
        if (h > avail_h)
        {
            h = avail_h;
            w = (F32)ll_round(h * view.mAspect);
        }
        left = (F32)(S32)((FIGURE_W - w) / 2.f);
        bottom = (F32)(S32)((FIGURE_H - h) / 2.f);
    }
    static void bonePos(const FigureView& view, const FigureBone& bone, F32& x, F32& y_up)
    {
        F32 left, bottom, w, h;
        figureRect(view, left, bottom, w, h);
        x = left + bone.mX * w;
        y_up = bottom + bone.mY * h;
    }
    S32 boneAt(F32 x, F32 y_up) const
    {
        const FigureView* view = currentView();
        if (!view)
            return -1;
        const F32 pick = DOT_RADIUS * PICK_SLOP;
        F32 best = pick * pick;
        S32 found = -1;
        for (S32 i = 0; i < (S32)view->mBones.size(); ++i)
        {
            F32 bx, by;
            bonePos(*view, view->mBones[i], bx, by);
            const F32 dx = x - bx, dy = y_up - by;
            const F32 d2 = dx * dx + dy * dy;
            if (d2 <= best)
            {
                best = d2;
                found = i;
            }
        }
        return found;
    }
    EBoneState boneState(const std::string& joint_name) const
    {
        LLVOAvatar* avatar = getTarget();
        const SLPoseStudio::joint_t* joint = SLPoseStudio::instance().findJoint(joint_name);
        if (!avatar || !joint || !SLPoseStudio::instance().avatarHasJoint(avatar, *joint))
            return BONE_MISSING;
        return SLPoseStudio::instance().isBoneChanged(avatar, *joint) ? BONE_CHANGED : BONE_NORMAL;
    }
    // The view's lines and dots (once per view), then each dot's state (each frame, as classic drew).
    void refreshFigure()
    {
        const FigureView* view = currentView();
        Rml::Element* box = el("figure");
        if (!box)
            return;
        if (!mFigureBuilt)
        {
            mFigureBuilt = true;
            std::string inner;
            if (view)
            {
                F32 left, bottom, w, h;
                figureRect(*view, left, bottom, w, h);
                if (!view->mImage.empty())
                    inner += llformat("<div class=\"fimg\" style=\"position: absolute; left: %.1fdp; top: %.1fdp; width: %.1fdp; height: %.1fdp; "
                                      "decorator: llimage(%s);\"></div>",
                                      left, FIGURE_H - bottom - h, w, h, escape(view->mImage).c_str());
                std::map<std::string, std::pair<F32, F32>> at;
                for (const FigureBone& bone : view->mBones)
                {
                    F32 x, y;
                    bonePos(*view, bone, x, y);
                    at[bone.mJoint] = { x, FIGURE_H - y };
                }
                // Bones first, then the dots on top of them.
                for (const FigureBone& bone : view->mBones)
                {
                    const auto parent = at.find(bone.mParent);
                    if (bone.mParent.empty() || parent == at.end())
                        continue;
                    const auto [ax, ay] = at[bone.mJoint];
                    const auto [bx, by] = parent->second;
                    const F32 length = sqrtf((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
                    if (length < 0.5f)
                        continue;
                    const F32 degrees = atan2f(by - ay, bx - ax) * RAD_TO_DEG;
                    inner += llformat("<div class=\"ln\" style=\"left: %.1fdp; top: %.1fdp; width: %.1fdp; transform: rotate(%.2fdeg);\"></div>",
                                      ax, ay - 0.75f, length, degrees);
                }
                for (size_t i = 0; i < view->mBones.size(); ++i)
                {
                    const auto [x, y] = at[view->mBones[i].mJoint];
                    inner += llformat("<div id=\"bone-%d\" class=\"psdot\" title=\"%s\" style=\"left: %.1fdp; top: %.1fdp;\"></div>", (S32)i,
                                      escape(view->mBones[i].mLabel).c_str(), x, y);
                }
            }
            box->SetInnerRML(inner);
            mDotState.assign(view ? view->mBones.size() : 0, -1);
            markChanged();
        }
        if (!view)
            return;
        for (size_t i = 0; i < view->mBones.size(); ++i)
        {
            const FigureBone& bone = view->mBones[i];
            const EBoneState state = boneState(bone.mJoint);
            const bool selected = bone.mJoint == mSelected;
            const S32 code = (S32)state | (selected ? 4 : 0);
            if (mDotState[i] == code)
                continue;
            mDotState[i] = code;
            if (Rml::Element* dot = box->GetElementById(llformat("bone-%d", (S32)i)))
            {
                dot->SetClass("miss", state == BONE_MISSING);
                dot->SetClass("ch", state == BONE_CHANGED && !selected);
                dot->SetClass("sel", selected && state != BONE_MISSING);
            }
            markChanged();
        }
    }
    void figurePress(Rml::Element* box, F32 x, F32 y)
    {
        F32 lx, ly;
        localUp(box, x, y, lx, ly);
        const S32 index = boneAt(lx, ly);
        const FigureView* view = currentView();
        if (index < 0 || !view)
            return;
        const FigureBone& bone = view->mBones[index];
        if (boneState(bone.mJoint) == BONE_MISSING)
            return;
        mSelected = bone.mJoint;
        onBoneSelected();
    }
    void refreshFigureViews()
    {
        Choices choices;
        for (const FigureView& view : mViews)
            choices.emplace_back(view.mId, view.mLabel);
        setChoices("view_combo", choices);
        selectValue("view_combo", viewId());
    }
    void refreshFigureList()
    {
        // Every figure_*.xml in app_settings/posestudio, by its display name.
        mFigures.clear();
        const std::string dir = gDirUtilp->getExpandedFilename(LL_PATH_APP_SETTINGS, "posestudio", "");
        std::string file;
        LLDirIterator iter(dir, "figure_*.xml");
        std::vector<std::pair<std::string, std::string>> figures;
        while (iter.next(file))
        {
            std::string label = file;
            llifstream infile(gDirUtilp->add(dir, file).c_str());
            LLSD data;
            if (infile.is_open() && LLSDSerialize::fromXML(data, infile) != LLSDParser::PARSE_FAILURE && data.has("name"))
                label = data["name"].asString();
            figures.emplace_back(label, file);
        }
        std::sort(figures.begin(), figures.end());
        for (const auto& [label, file_name] : figures)
            mFigures.emplace_back(file_name, label);
    }
    void showFigureChoices()
    {
        setChoices("figure_combo", mFigures);
        selectValue("figure_combo", mFigureFile);
        refreshFigureViews();
        selectValue("snap_combo", llformat("%d", (S32)mSnap));
        selectValue("dial_frame_combo", llformat("%d", gSavedSettings.getS32("SLPoseStudioDialFrame")));
        selectValue("ik_eyes_combo", llformat("%d", gSavedSettings.getS32("SLPoseStudioIKEyeBones")));
    }
    void onFigureSelected(const std::string& file)
    {
        if (file.empty() || !loadFigure(file))
            return;
        mFigureFile = file;
        gSavedSettings.setString("SLPoseStudioFigure", file);
        refreshFigureViews();
        mSelected = "mHead";
        onBoneSelected();
    }
    void onViewSelected(const std::string& id)
    {
        setView(id);
    }
    void onBoneSelected()
    {
        // A field still being typed in shows the previous bone's value and would commit it later,
        // to whichever bone is selected then. Finish that edit now, on the bone the controls still
        // show (the classic floater took the keyboard focus away for the same reason).
        if (Rml::Element* focus = doc && doc->GetContext() ? doc->GetContext()->GetFocusElement() : nullptr)
            if (focus->GetOwnerDocument() == doc && focus->HasAttribute("num"))
                focus->Blur();
        showJoint(mSelected);
        selectValue("view_combo", viewId());
        // The FK bones view highlights (and rings) the same bone (#1566).
        SLPoseIK::instance().setSelectedBone(mSelected);
        mRefreshPending = true;
    }

    // ---- target / posing ----
    LLVOAvatar* getTarget() const { return SLPoseStudio::instance().getTarget(); }
    const SLPoseStudio::joint_t* getSelectedJoint() const { return SLPoseStudio::instance().findJoint(mSelected); }
    // The bone the dials / fields currently show (set when they are refreshed): their edits go here,
    // so a commit arriving between a figure click and the refresh cannot land the previous bone's
    // values on the newly selected one.
    const SLPoseStudio::joint_t* getControlsJoint() const
    {
        return mControlsJoint.empty() ? nullptr : SLPoseStudio::instance().findJoint(mControlsJoint);
    }

    void refreshTargets()
    {
        SLPoseStudio& studio = SLPoseStudio::instance();
        const std::vector<LLUUID> ids = studio.getPoseableNearby();
        const LLUUID selected = studio.getTargetID().isNull() ? gAgentID : studio.getTargetID();

        // Rebuild only when something changed, so an open list is not yanked away.
        std::vector<std::pair<LLUUID, std::string>> entries;
        bool found = false;
        for (const LLUUID& id : ids)
        {
            LLVOAvatar* avatar = nullptr;
            if (id == gAgentID)
            {
                avatar = isAgentAvatarValid() ? gAgentAvatarp.get() : nullptr;
            }
            else
            {
                for (LLCharacter* character : LLCharacter::sInstances)
                {
                    if (character && character->getID() == id)
                    {
                        avatar = dynamic_cast<LLVOAvatar*>(character);
                        break;
                    }
                }
            }
            if (!avatar)
                continue;
            std::string label = targetName(avatar);
            if (studio.isPosing(avatar))
                label += " *";
            entries.emplace_back(id, label);
            found |= (id == selected);
        }
        // (setChoices rebuilds only when they changed, and never while the list is open)
        mTargetEntries = entries;
        Choices choices;
        for (const auto& entry : entries)
            choices.emplace_back(entry.first.asString(), entry.second);
        setChoices("target_combo", choices);
        if (found)
        {
            selectValue("target_combo", selected.asString());
        }
        else
        {
            // The target went away (derezzed, out of range): fall back to self.
            studio.setTarget(gAgentID);
            selectValue("target_combo", gAgentID.asString());
        }
    }
    void onTargetSelected(const std::string& value)
    {
        SLPoseStudio::instance().setTarget(LLUUID(value));
        mRefreshPending = true;
    }
    void onPoseToggle()
    {
        SLPoseStudio& studio = SLPoseStudio::instance();
        LLVOAvatar* avatar = getTarget();
        if (!avatar)
            return;
        if (studio.isPosing(avatar))
            studio.stopPosing(avatar);
        else
            studio.startPosing(avatar);
        mTargetRefreshCountdown = 0;
    }
    void onRelease()
    {
        SLPoseStudio::instance().stopAll();
        mTargetRefreshCountdown = 0;
    }

    void refreshPosingState()
    {
        SLPoseStudio& studio = SLPoseStudio::instance();
        LLVOAvatar* avatar = getTarget();
        const bool posing = studio.isPosing(avatar);

        setText("pose_btn", getString(posing ? "pose_stop_label" : "pose_start_label"));
        setToggle("pose_btn", posing);
        setEnabled("pose_btn", avatar != nullptr && studio.canPose(avatar));

        setToggle("mirror_check", studio.getMirror());
        setToggle("freeze_check", studio.getFreeze());
        setToggle("loop_check", studio.getLoop());

        mPosing = posing;
        for (S32 i = 0; i < DIAL_COUNT; ++i)
        {
            mDials[i].mEnabled = posing;
            setNumEnabled(SPINNER_NAMES[i], posing);
        }
        for (S32 i = 0; i < 3; ++i)
        {
            setNumEnabled(POS_NAMES[i], posing);
            setNumEnabled(SCALE_NAMES[i], posing);
        }
        setEnabled("reset_bone_btn", posing);
        setEnabled("reset_all_btn", posing);
        setEnabled("undo_btn", posing);
        setEnabled("redo_btn", posing);
        setEnabled("save_btn", posing);
        setNumEnabled("save_ease_spin", posing);

        setEnabled("play_btn", !studio.getSequence().empty() && !studio.isPlaying());
        setEnabled("stop_btn", studio.isPlaying());

        std::string status;
        if (!avatar)
            status = getString("status_no_target");
        else if (!posing)
            status = getString("status_not_posing");
        else if (studio.isPlaying())
            status = getString("status_playing");
        else
            status = getString("status_posing");

        const S32 posers = (S32)SLPoseSync::instance().getPosers().size();
        setVisible("stop_posed_btn", posers > 0);
        if (posers > 0)
        {
            LLStringUtil::format_map_t args;
            args["[COUNT]"] = llformat("%d", posers);
            status += " " + getString("status_posed_by", args);
        }

        // Bridge state, while sharing or showing others' poses.
        if (SLBridge::instanceExists() && SLBridge::instance().isWanted())
        {
            const SLBridge& bridge = SLBridge::instance();
            std::string line;
            if (bridge.getState() == SLBridge::STATE_READY)
            {
                line = getString("bridge_ready");
            }
            else if (bridge.getState() == SLBridge::STATE_UNAVAILABLE)
            {
                LLStringUtil::format_map_t args;
                args["[REASON]"] = bridge.getReason();
                line = getString("bridge_unavailable", args);
            }
            else
            {
                line = getString("bridge_starting");
            }
            status += " " + line;
        }
        // An upload's outcome (#1566) stays visible until something else is edited.
        if (!mUploadStatus.empty())
            status = mUploadStatus + " " + status;
        setText("status_text", status);
    }

    // The settings the classic XUI bound to controls, as they are now (changed from anywhere).
    void refreshBound()
    {
        for (const BoundCheck& b : kBoundChecks)
            setToggle(b.id, gSavedSettings.getBOOL(b.control));
        for (const BoundNum& b : kBoundNums)
            setNum(b.id, gSavedSettings.getF32(b.control));
        static LLCachedControl<bool> private_lookat(gSavedSettings, "EnableLookAtTarget", false);
        setVisible("lookat_privacy_note", (bool)private_lookat);
    }

    // ---- bone controls ----
    void refreshBoneControls()
    {
        SLPoseStudio& studio = SLPoseStudio::instance();
        LLVOAvatar* avatar = getTarget();
        const SLPoseStudio::joint_t* joint = getSelectedJoint();

        std::string label = joint ? joint->jointName() : std::string();
        for (const FigureView& view : mViews)
            for (const FigureBone& bone : view.mBones)
                if (joint && bone.mJoint == joint->jointName())
                    label = bone.mLabel;
        setText("bone_name", label);

        // Per-bone dial ranges (the HUD's), in HUD numbers; a frame mode turns +-180 about fixed
        // axes (#1566).
        const S32 frame = dialFrame();
        const SLBoneModel& model = studio.getBoneModel(joint ? joint->jointName() : std::string());
        static const char* const FRAME_SUFFIX[] = { "", " local", " parent", " world" };
        static const char* const AXIS_NAME[] = { "X", "Y", "Z" };
        for (S32 i = 0; i < DIAL_COUNT; ++i)
        {
            const F32 lo = frame ? -180.f : model.mMin.mV[i];
            const F32 hi = frame ? 180.f : model.mMax.mV[i];
            mDials[i].setRange(lo, hi);
            mDials[i].mLabel = std::string(AXIS_NAME[i]) + FRAME_SUFFIX[llclamp(frame, 0, 3)];
            setNumRange(SPINNER_NAMES[i], lo, hi);
        }
        applyDialSettings();

        // The controls now show this bone: their edits go to it (see getControlsJoint).
        mControlsJoint = joint ? joint->jointName() : std::string();

        // Edited bone: the dial values the studio remembers for it. An unedited bone shows its
        // current pose decoded into dial values (#1459), the same values a dial turn starts from
        // (applyAxis); a value outside the bone's dial range shows at the end of the dial.
        SLPoseAngles angles;
        if (frame)
        {
            // Frame mode: the dials show how far the bone was turned about each axis since it was
            // picked (or last changed some other way), from 0.
            if (avatar && joint)
            {
                const LLQuaternion now = studio.boneTargetRotation(avatar, *joint);
                if (mFrameJoint != joint->jointName() || llabs(dot(now, mFrameLast)) < 0.99999f)
                {
                    mFrameJoint = joint->jointName();
                    mFrameBase = mFrameLast = now;
                    mFrameAngles = SLPoseAngles();
                }
                angles = mFrameAngles;
            }
        }
        else if (!avatar || !joint || !studio.getShownBoneAngles(avatar, *joint, angles))
        {
            angles = SLPoseAngles();
        }
        for (S32 i = 0; i < DIAL_COUNT; ++i)
        {
            if (!mDials[i].mDragging)
                mDials[i].setValue(angles.get(i));
            setNum(SPINNER_NAMES[i], angles.get(i));
        }

        const LLVector3 pos = (avatar && joint) ? studio.getBonePosition(avatar, *joint) : LLVector3::zero;
        const LLVector3 scale = (avatar && joint) ? studio.getBoneScale(avatar, *joint) : LLVector3::zero;
        for (S32 i = 0; i < 3; ++i)
        {
            setNum(POS_NAMES[i], pos.mV[i]);
            setNum(SCALE_NAMES[i], scale.mV[i]);
        }
    }

    // Dial frame (#1566 item 11): 0 the HUD's model, 1 local, 2 parent, 3 world axes.
    static S32 dialFrame()
    {
        static LLCachedControl<S32> frame(gSavedSettings, "SLPoseStudioDialFrame", 0);
        return llclamp((S32)frame, 0, 3);
    }

    void applyFrameAxis(EDial dial, F32 dial_degrees, bool committed)
    {
        // #1566 (#1459): a dial turns the bone about one fixed axis -- the bone's own (local), its
        // parent's, or the world's -- from where it was when this turn began. X red, Y green, Z
        // blue, as on the FK bones' rotation rings. Never the HUD's spherical model, so the axis a
        // dial turns about never depends on the other two dials.
        LLVOAvatar* avatar = getTarget();
        const SLPoseStudio::joint_t* joint = getControlsJoint();
        if (!avatar || !joint)
            return;
        SLPoseStudio& studio = SLPoseStudio::instance();
        if (mFrameJoint != joint->jointName())
        {
            mFrameJoint = joint->jointName();
            mFrameBase = mFrameLast = studio.boneTargetRotation(avatar, *joint);
            mFrameAngles = SLPoseAngles();
        }
        const F32 angle = (dial_degrees - mFrameAngles.get(dial)) * DEG_TO_RAD;
        LLVector3 axis;
        axis.mV[dial] = 1.f;
        LLQuaternion rot;
        switch (dialFrame())
        {
            case 1:     // the bone's own axes: turn first, then the bone's rotation (LL order)
                rot = LLQuaternion(angle, axis) * mFrameBase;
                break;
            case 3:     // world axes, expressed in the parent's frame
            {
                LLJoint* lljoint = avatar->getJoint(joint->jointName());
                const LLQuaternion parent = (lljoint && lljoint->getParent()) ? lljoint->getParent()->getWorldRotation() : LLQuaternion::DEFAULT;
                LLVector3 in_parent = axis * ~parent;
                in_parent.normVec();
                rot = mFrameBase * LLQuaternion(angle, in_parent);
                break;
            }
            default:    // the parent's axes
                rot = mFrameBase * LLQuaternion(angle, axis);
                break;
        }
        rot.normalize();
        mApplyingDials = true;
        if (SLPoseStudio::isBoneAlone())
            studio.setBoneRotationKeepChildren(avatar, *joint, rot, committed);
        else
            studio.setBoneRotation(avatar, *joint, rot, committed);
        mApplyingDials = false;
        mFrameLast = rot;
        if (committed)
        {
            // The next turn (any dial) starts from here.
            mFrameBase = rot;
            mFrameAngles.set(dial, dial_degrees);
        }
    }

    void seedAngles(LLVOAvatar* avatar, const SLPoseStudio::joint_t& joint, SLPoseAngles& out) const
    {
        // An edited bone's remembered dial values; an unedited bone's current pose (the animation's
        // frame) decoded into dial values, so a turn starts from where the bone is instead of
        // snapping the other two axes to zero (#1459).
        SLPoseStudio& studio = SLPoseStudio::instance();
        const bool edited = studio.isBoneEdited(avatar->getID(), joint.jointName());
        if (!(edited && studio.getRememberedAngles(avatar->getID(), joint.jointName(), out))
            && !studio.getShownBoneAngles(avatar, joint, out))
            out = SLPoseAngles();
    }

    void applyAxis(EDial dial, F32 dial_degrees, bool committed)
    {
        if (dialFrame() != 0)
        {
            applyFrameAxis(dial, dial_degrees, committed);
            return;
        }
        LLVOAvatar* avatar = getTarget();
        const SLPoseStudio::joint_t* joint = getControlsJoint();
        if (!avatar || !joint)
            return;

        // Only the axis being turned changes, so the other two are never clamped or re-derived
        // under the user's hand. An unedited bone starts from the decode its dial press showed (the
        // dragged value is that plus the turn); a later frame would not match it.
        SLPoseStudio& studio = SLPoseStudio::instance();
        SLPoseAngles angles;
        if (mHasPressSeed && mPressSeedJoint == joint->jointName() && !studio.isBoneEdited(avatar->getID(), joint->jointName()))
            angles = mPressSeed;
        else
            seedAngles(avatar, *joint, angles);
        angles.set(dial, dial_degrees);
        if (committed)
            mHasPressSeed = false;

        mApplyingDials = true;
        studio.setBoneAngles(avatar, *joint, angles, committed);
        mApplyingDials = false;

        // Show what was applied (refresh is held off while the dials apply): the other axes' values
        // are now the bone's remembered ones.
        for (S32 i = 0; i < DIAL_COUNT; ++i)
        {
            if (!mDials[i].mDragging)
                mDials[i].setValue(angles.get(i));
            setNum(SPINNER_NAMES[i], angles.get(i));
        }
    }

    void onDialPressed(EDial dial)
    {
        // One fresh decode of the frame on screen on every dial and field: the drag (or hub reset)
        // of this dial starts from it, and the first step applies on top of it.
        mHasPressSeed = false;
        LLVOAvatar* avatar = getTarget();
        const SLPoseStudio::joint_t* joint = getControlsJoint();
        if (!avatar || !joint)
            return;
        SLPoseAngles angles;
        seedAngles(avatar, *joint, angles);
        mPressSeed = angles;
        mPressSeedJoint = joint->jointName();
        mHasPressSeed = true;
        for (S32 i = 0; i < DIAL_COUNT; ++i)
        {
            mDials[i].setValue(angles.get(i));
            setNum(SPINNER_NAMES[i], angles.get(i));
        }
    }
    void onDialChanged(EDial dial)
    {
        setNum(SPINNER_NAMES[dial], mDials[dial].mValue);
        applyAxis(dial, mDials[dial].mValue, !mDials[dial].mDragging);
    }
    void onDialReleased(EDial dial)
    {
        // Preview while dragging, send on release.
        applyAxis(dial, mDials[dial].mValue, true);
    }
    void onSpinnerChanged(EDial dial, F32 value)
    {
        mHasPressSeed = false;  // typed: start from the bone as it is now
        mDials[dial].setValue(value);
        applyAxis(dial, mDials[dial].mValue, true);
    }
    void onSnapChanged(const std::string& value)
    {
        mSnap = (F32)atof(value.c_str());
        gSavedSettings.setF32("SLPoseStudioSnapDegrees", mSnap);
        applyDialSettings();
    }
    void applyDialSettings()
    {
        // Snap: off (0, the default: smooth, full precision), a fixed step, or the HUD's own per-bone
        // steps (-1).
        const SLPoseStudio::joint_t* joint = getSelectedJoint();
        const SLBoneModel& model = SLPoseStudio::instance().getBoneModel(joint ? joint->jointName() : std::string());
        for (S32 i = 0; i < DIAL_COUNT; ++i)
        {
            const F32 step = (mSnap < 0.f) ? model.mSteps.mV[i] : mSnap;
            mDials[i].mSnap = llmax(0.f, step);
            mSpinStep[i] = step > 0.f ? step : 1.f;
        }
        setDialSteps();
    }
    void setDialSteps()
    {
        if (!doc)
            return;
        for (S32 i = 0; i < DIAL_COUNT; ++i)
            setNumIncrement(SPINNER_NAMES[i], mSpinStep[i]);
    }
    void onPositionChanged()
    {
        LLVOAvatar* avatar = getTarget();
        const SLPoseStudio::joint_t* joint = getControlsJoint();
        if (!avatar || !joint)
            return;
        const LLVector3 pos(num(POS_NAMES[0]).value, num(POS_NAMES[1]).value, num(POS_NAMES[2]).value);
        SLPoseStudio::instance().setBonePosition(avatar, *joint, pos);
    }
    void onScaleChanged()
    {
        LLVOAvatar* avatar = getTarget();
        const SLPoseStudio::joint_t* joint = getControlsJoint();
        if (!avatar || !joint)
            return;
        const LLVector3 scale(num(SCALE_NAMES[0]).value, num(SCALE_NAMES[1]).value, num(SCALE_NAMES[2]).value);
        SLPoseStudio::instance().setBoneScale(avatar, *joint, scale);
    }

    // ---- the dials' pointer (classic SLPoseDialCtrl) ----
    S32 dialUnder(Rml::Element* e) const
    {
        for (; e; e = e->GetParentNode())
            for (S32 i = 0; i < DIAL_COUNT; ++i)
                if (e->GetId() == DIAL_NAMES[i])
                    return i;
        return -1;
    }
    void dialSetFromUser(EDial i, F32 value, F32 lo, F32 hi)
    {
        Dial& d = mDials[i];
        value = d.applySnap(value, lo, hi);
        if (value == d.mValue)
            return;
        d.mValue = value;
        onDialChanged(i);   // the commit signal
    }
    void dialPress(EDial i, F32 x, F32 y)
    {
        Dial& d = mDials[i];
        if (!d.mEnabled)
            return;
        // The owner refreshes the value first: what is shown may be an older frame.
        onDialPressed(i);
        F32 lx, ly;
        localUp(el(DIAL_NAMES[i]), x, y, lx, ly);
        if (d.onHub(lx, ly))
        {
            // The hub resets this axis. Already zero: nothing to commit (no edit, undo step or sync
            // for an unedited bone); otherwise the commit signal commits it (no drag), once.
            const F32 zero = llclamp(0.f, d.mMin, d.mMax);
            if (zero != d.mValue)
            {
                d.mValue = zero;
                onDialChanged(i);
            }
            return;
        }
        // A press only grabs the dial: the value moves by how far the pointer is turned from here
        // (#1459), never to the point clicked.
        F32 cx, cy, radius;
        Dial::geometry(cx, cy, radius);
        d.mHasAngle = SLPoseDial::pointerAngle(lx, ly, cx, cy, Dial::DRAG_DEAD_RADIUS, d.mLastAngle);
        d.mDragValue = d.mValue;
        SLPoseDial::dragLimits(d.mValue, d.mMin, d.mMax, d.mDragLo, d.mDragHi);
        d.mMoved = false;
        d.mChanged = false;
        d.mPressX = lx;
        d.mPressY = ly;
        d.mDragging = true;
        mDragDial = i;
    }
    void dialDrag(EDial i, F32 x, F32 y, MASK mask)
    {
        Dial& d = mDials[i];
        if (!d.mDragging)
            return;
        F32 lx, ly;
        localUp(el(DIAL_NAMES[i]), x, y, lx, ly);
        if (!d.mMoved && llabs(lx - d.mPressX) + llabs(ly - d.mPressY) < 3.f)
            return;
        d.mMoved = true;
        F32 cx, cy, radius;
        Dial::geometry(cx, cy, radius);
        F32 angle = 0.f;
        if (SLPoseDial::pointerAngle(lx, ly, cx, cy, Dial::DRAG_DEAD_RADIUS, angle))
        {
            if (d.mHasAngle)
            {
                d.mDragValue = SLPoseDial::dragValue(d.mDragValue, d.mLastAngle, angle, d.mMin, d.mMax, (mask & MASK_SHIFT) != 0,
                                                     d.mDragLo, d.mDragHi);
                const F32 before = d.mValue;
                dialSetFromUser(i, d.mDragValue, d.mDragLo, d.mDragHi);
                d.mChanged = d.mChanged || d.mValue != before;
            }
            d.mLastAngle = angle;
            d.mHasAngle = true;
        }
    }
    void endDialDrag()
    {
        // Released, or the pointer taken away mid-drag: end the drag, committing what it previewed.
        // A click that changed nothing commits nothing.
        if (mDragDial < 0)
            return;
        const EDial i = (EDial)mDragDial;
        mDragDial = -1;
        Dial& d = mDials[i];
        if (!d.mDragging)
            return;
        d.mDragging = false;
        if (d.mChanged)
            onDialReleased(i);  // the release signal
        d.mChanged = false;
    }
    void dialWheel(EDial i, S32 clicks, MASK mask)
    {
        Dial& d = mDials[i];
        if (!d.mEnabled)
            return;
        F32 step = (d.mSnap > 0.f) ? d.mSnap : 1.f;
        if (mask & MASK_SHIFT)
            step *= 10.f;
        // Like a press: the owner refreshes the value first, and a value past an end is not snapped
        // to it. Wheel up turns the pointer clockwise, i.e. toward max. Not dragging, so the commit
        // signal already commits it (no release signal on top).
        onDialPressed(i);
        F32 lo = d.mMin, hi = d.mMax;
        SLPoseDial::dragLimits(d.mValue, d.mMin, d.mMax, lo, hi);
        const F32 old_snap = d.mSnap;
        d.mSnap = 0.f;
        dialSetFromUser(i, d.mValue - (F32)clicks * step, lo, hi);
        d.mSnap = old_snap;
    }
    // The ring's dots, the zero mark, the pointer and the hub (once per document).
    void buildDial(EDial i)
    {
        Rml::Element* box = el(DIAL_NAMES[i]);
        if (!box)
            return;
        F32 cx, cy, radius;
        Dial::geometry(cx, cy, radius);
        const F32 top = Dial::HEIGHT - cy, r = radius - Dial::RING * 0.5f;
        std::string inner;
        for (S32 k = 0; k <= DIAL_SEGMENTS; ++k)
        {
            const F32 a = F_PI * (F32)k / (F32)DIAL_SEGMENTS;
            inner += llformat("<div id=\"%s-s%d\" class=\"sg\" style=\"left: %.2fdp; top: %.2fdp;\"></div>", DIAL_NAMES[i], k,
                              cx + cosf(a) * r, top - sinf(a) * r);
        }
        inner += llformat("<div id=\"%s-z\" class=\"sg z\"></div><div id=\"%s-p\" class=\"pt\" style=\"left: %.2fdp; top: %.2fdp; width: %.2fdp;\"></div>"
                          "<div id=\"%s-k\" class=\"kn\"></div><div class=\"hub\"></div><div id=\"%s-c\" class=\"cap\"></div>",
                          DIAL_NAMES[i], DIAL_NAMES[i], cx, top, r, DIAL_NAMES[i], DIAL_NAMES[i]);
        box->SetInnerRML(inner);
    }
    void showDial(EDial i)
    {
        const Dial& d = mDials[i];
        const std::string id = DIAL_NAMES[i];
        setClass(id, "off", !d.mEnabled);
        setClass(id, "drag", d.mDragging);
        F32 cx, cy, radius;
        Dial::geometry(cx, cy, radius);
        const F32 top = Dial::HEIGHT - cy, r = radius - Dial::RING * 0.5f;
        const F32 zero_angle = d.valueToAngle(llclamp(0.f, d.mMin, d.mMax));
        const F32 value_angle = d.valueToAngle(SLPoseDial::shownValue(d.mValue, d.mMin, d.mMax));
        const F32 a0 = llmin(zero_angle, value_angle) - 0.001f, a1 = llmax(zero_angle, value_angle) + 0.001f;
        for (S32 k = 0; k <= DIAL_SEGMENTS; ++k)
        {
            const F32 a = F_PI * (F32)k / (F32)DIAL_SEGMENTS;
            setClass(llformat("%s-s%d", id.c_str(), k), "on", a >= a0 && a <= a1 && a1 - a0 > 0.01f);
        }
        const std::string zid = id + "-z";
        setProperty(zid, "left", llformat("%.2fdp", cx + cosf(zero_angle) * r));
        setProperty(zid, "top", llformat("%.2fdp", top - sinf(zero_angle) * r));
        setProperty(zid, "transform", llformat("rotate(%.2fdeg)", 90.f - zero_angle * RAD_TO_DEG));
        setProperty(id + "-p", "transform", llformat("rotate(%.2fdeg)", -value_angle * RAD_TO_DEG));
        setProperty(id + "-k", "left", llformat("%.2fdp", cx + cosf(value_angle) * r));
        setProperty(id + "-k", "top", llformat("%.2fdp", top - sinf(value_angle) * r));
        setText(id + "-c", d.mLabel.empty() ? llformat("%.1f", d.mValue) : llformat("%s  %.1f", d.mLabel.c_str(), d.mValue));
    }

    // ---- side tools ----
    void onResetBone()
    {
        LLVOAvatar* avatar = getTarget();
        const SLPoseStudio::joint_t* joint = getSelectedJoint();
        if (avatar && joint)
        {
            SLPoseStudio::instance().resetBone(avatar, *joint);
            SLPoseIK::instance().onBonesReset(avatar, joint->jointName());   // its chains' handles too (#1566)
        }
        mRefreshPending = true;
    }
    void onResetAll()
    {
        LLVOAvatar* avatar = getTarget();
        SLPoseStudio::instance().resetAll(avatar);
        // Every IK handle, pin, pole and look-at point back to rest, cached solver state dropped (#1566).
        SLPoseIK::instance().onBonesReset(avatar, std::string());
        mRefreshPending = true;
    }
    void onUndo()
    {
        LLVOAvatar* avatar = getTarget();
        // The last edits were IK handle drags: undo the whole drag (every bone it moved).
        if (SLPoseIK::instance().canUndo(avatar))
        {
            SLPoseIK::instance().undo(avatar);
            mRefreshPending = true;
            return;
        }
        const SLPoseStudio::joint_t* joint = getSelectedJoint();
        if (avatar && joint)
            SLPoseStudio::instance().undoBone(avatar, *joint);
        mRefreshPending = true;
    }
    void onRedo()
    {
        LLVOAvatar* avatar = getTarget();
        if (SLPoseIK::instance().canRedo(avatar))
        {
            SLPoseIK::instance().redo(avatar);
            mRefreshPending = true;
            return;
        }
        const SLPoseStudio::joint_t* joint = getSelectedJoint();
        if (avatar && joint)
            SLPoseStudio::instance().redoBone(avatar, *joint);
        mRefreshPending = true;
    }
    void onUploadAndPlay()
    {
        // #1566: the current pose as a static animation, uploaded and played on yourself.
        LLVOAvatar* avatar = getTarget();
        if (!avatar || !avatar->isSelf() || !SLPoseStudio::instance().isPosing(avatar))
        {
            setText("status_text", getString("status_upload_need_self"));
            return;
        }
        SLPoseCreator::Options opt;
        opt.mEaseIn = num("save_ease_spin").value;
        std::vector<U8> bytes;
        std::string error;
        if (!SLPoseCreator::instance().buildPoseAnim(avatar, opt, bytes, error))
        {
            LLStringUtil::format_map_t args;
            args["[REASON]"] = hasString("upload_reason_" + error) ? getString("upload_reason_" + error) : error;
            setText("status_text", getString("status_upload_failed", args));
            return;
        }
        mUploadStatus.clear();
        std::string pose_name = field("pose_name");
        LLStringUtil::trim(pose_name);
        setEnabled("upload_play_btn", false);      // one upload per click; re-enabled by the answer
        SLPoseCreator::uploadAndPlay(bytes, pose_name,
            [this](const std::string& key, const LLSD& sd_args)
            {
                LLStringUtil::format_map_t args;
                for (LLSD::map_const_iterator it = sd_args.beginMap(); it != sd_args.endMap(); ++it)
                    args["[" + it->first + "]"] = it->second.asString();
                // Kept on the status line until the next refresh that is not about posing stopping
                // (stopPosing refreshes it right after a successful upload).
                mUploadStatus = getString(key, args);
                setText("status_text", mUploadStatus);
                if (key != "status_uploading")
                    setEnabled("upload_play_btn", true);
            });
    }
    void onExport()
    {
        // Pose files are plain XML in the poses folder; sharing a file is copying it.
        SLPoseStudio::instance().createUserPoseDirectoryIfNeeded();
        gDirUtilp->openDir(SLPoseStudio::getPoseDirectory());
    }
    void onPoseOther()
    {
        LLFloaterAvatarPicker::show([this](const uuid_vec_t& ids, const std::vector<LLAvatarName>&)
            {
                if (isOpen() && !ids.empty())
                    onPoseOtherPicked(ids.front());
            }, false, true, true, name());
    }
    void onPoseOtherPicked(const LLUUID& target)
    {
        std::string reason;
        if (SLPoseSync::instance().requestPose(target, reason))
        {
            setText("status_text", getString("status_asked"));
            return;
        }
        const std::string key = "reason_" + reason;
        LLSD args;
        args["REASON"] = hasString(key) ? getString(key) : reason;
        LLNotificationsUtil::add("SLPoseStudioRequestFailed", args);
    }
    void onStopBeingPosed()
    {
        SLPoseSync::instance().stopBeingPosed();
        mRefreshPending = true;
    }
    void onIgnoreToggled()
    {
        const LLUUID id(selectedValue("synced_combo"));
        if (id.isNull())
            return;
        SLPoseSync& sync = SLPoseSync::instance();
        if (sync.isRequestBlocked(id))
            sync.setRequestBlocked(id, false);      // "Allow requests" for a blocked requester
        else
            sync.setIgnored(id, !sync.isIgnored(id));
        mSyncDirty = true;
    }
    void refreshSync()
    {
        SLPoseSync& sync = SLPoseSync::instance();
        setToggle("share_check", sync.isSharing());
        setToggle("show_others_check", sync.isShowingOthers());

        // Currently synced people plus the ignored ones, so an ignore can be undone.
        const LLUUID selected(selectedValue("synced_combo"));
        std::set<LLUUID> ids;
        for (const LLUUID& id : sync.getSyncedAvatars())
            ids.insert(id);
        for (const LLUUID& id : sync.getIgnoredList())
            ids.insert(id);
        for (const LLUUID& id : sync.getBlockedRequesters())
            ids.insert(id);

        Choices choices;
        for (const LLUUID& id : ids)
        {
            LLAvatarName av_name;
            std::string label = LLAvatarNameCache::get(id, &av_name) ? av_name.getCompleteName() : id.asString();
            if (sync.isRequestBlocked(id))
                label += " (" + getString("blocked_suffix") + ")";
            else if (sync.isIgnored(id))
                label += " (" + getString("ignored_suffix") + ")";
            choices.emplace_back(id.asString(), label);
        }
        if (ids.empty())
            choices.emplace_back(std::string(), getString("no_synced"));
        setChoices("synced_combo", choices);
        if (ids.empty())
            selectValue("synced_combo", std::string());
        else if (selected.notNull() && ids.count(selected))
            selectValue("synced_combo", selected.asString());
        else
            selectValue("synced_combo", ids.begin()->asString());

        const LLUUID current(selectedValue("synced_combo"));
        setEnabled("ignore_btn", current.notNull());
        setText("ignore_btn", getString(sync.isRequestBlocked(current) ? "unblock_label"
                                                                        : (sync.isIgnored(current) ? "unignore_label" : "ignore_label")));
    }

    // ---- look-at sync (#902) ----
    void onLookAtMapSelected(const std::string& id)
    {
        gSavedSettings.setString("SLLookAtSyncMap", id.empty() ? std::string("auto") : id);
        mLookAtDirty = true;
    }
    void onLookAtMuteToggled()
    {
        const LLUUID id(selectedValue("lookat_people_combo"));
        if (id.isNull())
            return;
        SLPoseLookAt& lookat = SLPoseLookAt::instance();
        lookat.setMuted(id, !lookat.isMuted(id));
        mLookAtDirty = true;
    }
    void refreshLookAt()
    {
        SLPoseLookAt& lookat = SLPoseLookAt::instance();

        // Body map: Auto (showing what it found) plus every preset.
        const std::string setting = gSavedSettings.getString("SLLookAtSyncMap");
        Choices maps;
        const SLLookAtMap* detected = lookat.findMap(lookat.getDetectedMapId());
        LLStringUtil::format_map_t args;
        args["[MAP]"] = detected ? detected->mLabel : std::string("Human");
        maps.emplace_back("auto", getString("lookat_auto", args));
        bool known = false;
        for (const SLLookAtMap& map : lookat.getMaps())
        {
            maps.emplace_back(map.mId, map.mLabel);
            known |= (map.mId == setting);
        }
        setChoices("lookat_map_combo", maps);
        selectValue("lookat_map_combo", known ? setting : std::string("auto"));

        // People whose look-at we show, plus the muted ones so a mute can be undone.
        const LLUUID selected(selectedValue("lookat_people_combo"));
        std::set<LLUUID> ids;
        for (const LLUUID& id : lookat.getSenders())
            ids.insert(id);
        for (const LLUUID& id : lookat.getMutedList())
            ids.insert(id);
        Choices people;
        for (const LLUUID& id : ids)
        {
            LLAvatarName av_name;
            std::string label = LLAvatarNameCache::get(id, &av_name) ? av_name.getCompleteName() : id.asString();
            if (lookat.isMuted(id))
                label += " (" + getString("lookat_muted_suffix") + ")";
            people.emplace_back(id.asString(), label);
        }
        if (ids.empty())
            people.emplace_back(std::string(), getString("lookat_none"));
        setChoices("lookat_people_combo", people);
        if (ids.empty())
            selectValue("lookat_people_combo", std::string());
        else if (selected.notNull() && ids.count(selected))
            selectValue("lookat_people_combo", selected.asString());
        else
            selectValue("lookat_people_combo", ids.begin()->asString());

        const LLUUID current(selectedValue("lookat_people_combo"));
        setEnabled("lookat_mute_btn", current.notNull());
        setText("lookat_mute_btn", getString(lookat.isMuted(current) ? "lookat_unmute_label" : "lookat_mute_label"));
    }
    void refreshLookAtStatus()
    {
        // Never silently nothing (#902): say why "Send where I look" is not sending. "Send where I
        // look" is greyed out while the privacy option blocks it, but only while it is off: one
        // already on must stay switchable off from here.
        static LLCachedControl<bool> private_lookat(gSavedSettings, "EnableLookAtTarget", false);
        static LLCachedControl<bool> send(gSavedSettings, "SLLookAtSyncSend", false);
        setEnabled("lookat_send_check", !(bool)private_lookat || (bool)send);
        if (!SLPoseLookAt::instanceExists())
            return;
        SLPoseLookAt& lookat = SLPoseLookAt::instance();
        std::string key;
        switch (lookat.getBlockReason())
        {
        case SLPoseLookAt::BLOCK_NONE:            key = "lookat_status_sending"; break;
        case SLPoseLookAt::BLOCK_RLV:             key = "lookat_status_rlv"; break;
        case SLPoseLookAt::BLOCK_BRIDGE:          key = "lookat_status_helper"; break;
        case SLPoseLookAt::BLOCK_LOOKAT_DISABLED: key = "lookat_status_disabled"; break;
        case SLPoseLookAt::BLOCK_AO:              key = "lookat_status_ao"; break;
        case SLPoseLookAt::BLOCK_NO_TARGET:       key = "lookat_status_no_target"; break;
        default:                                  break;     // off, privacy: nothing to add
        }
        std::string text;
        if (!key.empty())
        {
            const SLLookAtMap* map = lookat.findMap(lookat.getOwnMapId());
            LLStringUtil::format_map_t args;
            args["[MAP]"] = map ? map->mLabel : lookat.getOwnMapId();
            text = getString(key, args);
        }
        setText("lookat_status_text", text);
    }

    // ---- pose library ----
    void refreshPoseList()
    {
        mPoseListDirty = false;
        mPoseNames = SLPoseStudio::instance().listPoses();
        if (std::find(mPoseNames.begin(), mPoseNames.end(), mPoseSel) == mPoseNames.end())
            mPoseSel.clear();
        showPoseList();
    }
    void showPoseList()
    {
        std::vector<std::string> rows;
        std::vector<S32> sel;
        for (size_t i = 0; i < mPoseNames.size(); ++i)
        {
            rows.push_back("<span class=\"c grow\">" + escape(mPoseNames[i]) + "</span>");
            if (mPoseNames[i] == mPoseSel)
                sel.push_back((S32)i);
        }
        setRows("pose_list", rows, sel);
    }
    void onPoseSelected()
    {
        if (!mPoseSel.empty())
        {
            setField("pose_name", mPoseSel);
            setNum("save_ease_spin", SLPoseStudio::instance().getPoseEaseIn(mPoseSel));
        }
    }
    void onSavePose()
    {
        std::string pose_name = field("pose_name");
        LLStringUtil::trim(pose_name);
        LLVOAvatar* avatar = getTarget();
        if (pose_name.empty() || !avatar)
            return;
        // Keep the name a plain file name.
        if (pose_name.find_first_of("/\\:*?\"<>|") != std::string::npos)
        {
            LLNotificationsUtil::add("SLPoseStudioBadName");
            return;
        }
        if (SLPoseStudio::instance().poseExists(pose_name))
        {
            LLSD args;
            args["POSE_NAME"] = pose_name;
            const F32 ease = num("save_ease_spin").value;
            LLNotificationsUtil::add("SLPoseStudioConfirmOverwrite", args, LLSD(),
                [this, pose_name, ease](const LLSD& notification, const LLSD& response)
                {
                    if (LLNotificationsUtil::getSelectedOption(notification, response) == 0)
                        doSavePose(pose_name, ease);
                });
            return;
        }
        doSavePose(pose_name, num("save_ease_spin").value);
    }
    void doSavePose(const std::string& pose_name, F32 ease)
    {
        if (!SLPoseStudio::instance().savePose(getTarget(), pose_name, ease))
        {
            LLSD args;
            args["POSE_NAME"] = pose_name;
            LLNotificationsUtil::add("SLPoseStudioSaveFailed", args);
        }
    }
    void onLoadPose()
    {
        if (mPoseSel.empty())
            return;
        SLPoseStudio::instance().stopPlayback();
        SLPoseStudio::instance().loadPoseRetrying(mPoseSel);
        mRefreshPending = true;
    }
    void onDeletePose()
    {
        const std::string pose_name = mPoseSel;
        if (pose_name.empty())
            return;
        LLSD args;
        args["POSE_NAME"] = pose_name;
        LLNotificationsUtil::add("SLPoseStudioConfirmDelete", args, LLSD(),
            [pose_name](const LLSD& notification, const LLSD& response)
            {
                if (LLNotificationsUtil::getSelectedOption(notification, response) == 0)
                    SLPoseStudio::instance().deletePose(pose_name);
            });
    }
    void onSetPoseEase()
    {
        // #1566: change a saved pose's ease-in without re-saving its bones.
        const std::string pose_name = mPoseSel;
        if (pose_name.empty())
            return;
        const F32 ease = num("save_ease_spin").value;
        if (!SLPoseStudio::instance().setPoseEaseIn(pose_name, ease))
        {
            LLSD args;
            args["POSE_NAME"] = pose_name;
            LLNotificationsUtil::add("SLPoseStudioSaveFailed", args);
            return;
        }
        LLStringUtil::format_map_t args;
        args["[POSE]"] = pose_name;
        args["[EASE]"] = llformat("%.2f", llclamp(ease, 0.f, SLPoseStudio::MAX_EASE_IN));
        setText("status_text", getString("status_ease_set", args));
    }

    // ---- sequence ----
    void refreshSequence()
    {
        mSequenceDirty = false;
        const S32 count = (S32)SLPoseStudio::instance().getSequence().size();
        mSeqSel.erase(std::remove_if(mSeqSel.begin(), mSeqSel.end(), [count](S32 i) { return i < 0 || i >= count; }), mSeqSel.end());
        showSequence();
    }
    void showSequence()
    {
        SLPoseStudio& studio = SLPoseStudio::instance();
        const auto& sequence = studio.getSequence();
        std::vector<std::string> rows;
        for (S32 i = 0; i < (S32)sequence.size(); ++i)
        {
            const std::string ease = (sequence[i].mEase < 0.f) ? std::string("file") : llformat("%.1f", sequence[i].mEase);
            rows.push_back(llformat("<span class=\"c\" style=\"width: 14dp;\">%s</span><span class=\"c grow\">%s</span>"
                                    "<span class=\"c\" style=\"width: 50dp;\">%s</span><span class=\"c\" style=\"width: 40dp;\">%s</span>",
                                    (i == studio.getSequenceIndex()) ? "&gt;" : "", escape(sequence[i].mPose).c_str(),
                                    llformat("%.1f s", sequence[i].mHold).c_str(), ease.c_str()));
        }
        setRows("sequence_list", rows, mSeqSel);
    }
    // Ctrl-click adds or drops a step, Shift-click a range from the last click, a click alone one.
    void clickSequence(S32 row, MASK mask)
    {
        if (row < 0)
            return;
        if (mask & MASK_CONTROL)
        {
            auto it = std::find(mSeqSel.begin(), mSeqSel.end(), row);
            if (it != mSeqSel.end())
                mSeqSel.erase(it);
            else
                mSeqSel.push_back(row);
            mSeqAnchor = row;
        }
        else if ((mask & MASK_SHIFT) && mSeqAnchor >= 0)
        {
            mSeqSel.clear();
            for (S32 i = llmin(mSeqAnchor, row); i <= llmax(mSeqAnchor, row); ++i)
                mSeqSel.push_back(i);
        }
        else
        {
            mSeqSel = { row };
            mSeqAnchor = row;
        }
        std::sort(mSeqSel.begin(), mSeqSel.end());
        showSequence();
    }
    std::vector<S32> selectedSequenceIndices() const { return mSeqSel; }
    void onAddToSequence()
    {
        if (!mPoseSel.empty())
            SLPoseStudio::instance().addToSequence(mPoseSel, num("hold_spin").value);
    }
    void onSequenceRemove()
    {
        SLPoseStudio::instance().removeFromSequence(selectedSequenceIndices());
    }
    void onSequenceMove(S32 delta)
    {
        const S32 index = mSeqSel.empty() ? -1 : mSeqSel.front();
        if (index < 0)
            return;
        SLPoseStudio::instance().moveSequenceEntry(index, delta);
        refreshSequence();
        const S32 count = (S32)SLPoseStudio::instance().getSequence().size();
        if (index + delta >= 0 && index + delta < count)
        {
            mSeqSel = { index + delta };
            mSeqAnchor = index + delta;
        }
        showSequence();
    }
    void onSequenceSelected()
    {
        const S32 index = mSeqSel.empty() ? -1 : mSeqSel.front();
        const auto& sequence = SLPoseStudio::instance().getSequence();
        if (index >= 0 && index < (S32)sequence.size())
        {
            setNum("hold_spin", sequence[index].mHold);
            setNum("seq_ease_spin", sequence[index].mEase);
        }
    }
    void onSequenceHoldChanged()
    {
        SLPoseStudio::instance().setSequenceHolds(selectedSequenceIndices(), num("hold_spin").value);
    }

    // ---- state ----
    Dial mDials[DIAL_COUNT];
    F32 mSpinStep[DIAL_COUNT] = { 1.f, 1.f, 1.f };
    S32 mDragDial = -1;
    F32 mSnap = 0.f;
    bool mPosing = false;
    std::vector<FigureView> mViews;
    S32 mViewIndex = 0;
    bool mFigureBuilt = false;
    std::vector<S32> mDotState;
    std::string mSelected;          // the figure's value: the selected joint
    std::string mFigureFile;
    Choices mFigures;
    bool mFiguresShown = false;

    std::string mFrameJoint;        // the bone the frame turn below belongs to
    LLQuaternion mFrameBase;        // its local rotation where the current turn began
    LLQuaternion mFrameLast;        // what the dials last set
    SLPoseAngles mFrameAngles;      // the dial values at mFrameBase
    std::string mUploadStatus;      // Upload and play's last outcome (kept on the status line)

    std::vector<std::string> mPoseNames;
    std::string mPoseSel;
    std::vector<S32> mSeqSel;
    S32 mSeqAnchor = -1;
    bool mSaveEaseSet = false, mHoldSet = false, mSeqEaseSet = false;

    std::string mControlsJoint;     // see getControlsJoint
    bool mRefreshPending = true;
    bool mPoseListDirty = true;
    bool mSequenceDirty = true;
    bool mSyncDirty = true;
    bool mLookAtDirty = true;
    bool mApplyingDials = false;
    // The decode a dial press put on the dials (unedited bone): the drag's first step applies on
    // top of exactly these values, not a later frame (#1459).
    bool mHasPressSeed = false;
    std::string mPressSeedJoint;
    SLPoseAngles mPressSeed;
    S32 mTargetRefreshCountdown = 0;
    S32 mLookAtStatusCountdown = 0;
    std::vector<std::pair<LLUUID, std::string>> mTargetEntries;

    boost::signals2::scoped_connection mChangedConnection;
    boost::signals2::scoped_connection mEditedConnection;
    boost::signals2::scoped_connection mSyncConnection;
    boost::signals2::scoped_connection mLookAtConnection;

};
} // namespace

std::unique_ptr<Window> makeStudio()
{
    return std::make_unique<Studio>();
}

void studioSelectBone(Window* studio, const std::string& joint)
{
    if (Studio* s = dynamic_cast<Studio*>(studio))
        s->selectBone(joint);
}
} // namespace slpose
