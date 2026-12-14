// #703 The item previews in the new interface (board r6 "Item previews"): the windows that open when an
// animation, a sound or a gesture is opened from inventory, one window per item on the window framework
// (ssnewuiwindow.h: floating, docks, tabs with other panels), routed from the classic preview floaters
// (ssnewuiwindowroute.h: preview_anim, preview_sound, preview_gesture). What they show is ssnewuipreviewrules.h (sspreview, host-tested), the
// documents SSNewUIPreviewDocs, their models ssnewuipreviewview.h.
//
// Behaviour is the classic previews' (llpreview.cpp, llpreviewanim.cpp), through the same calls:
//  - the item: an item of yours (gInventory) or of an object's contents (the object's inventory, as
//    LLPreview::getItem); the description is edited in place when LLPreview::canModify allows, and committed
//    as LLPreview::onCommit commits it (LLViewerInventoryItem::updateServer, or the object's updateInventory);
//  - P1 the animation: Play for everyone is the agent's animation request (gAgent.sendAnimationRequest), Play
//    just for me the local motion (startMotion), the end followed as LLPreviewAnim::draw follows it (the motion
//    named after the item once it runs), Stop and the close stop both (LLPreviewAnim::onClose); the motion is
//    preloaded on open (createMotion), Details shows LLPreviewAnim::showAdvanced's numbers.
//  - P2 the sound: the classic player's engine part (SLSoundPreview, shared with SLPanelSoundPlayer) behind the
//    waveform: fetched and decoded as in-world, a local clip only you hear (Master x Sound Effects), one preview
//    playing at a time, paused while the window is folded or hidden; Play for everyone is LLPreviewSound's
//    send_sound_trigger at full volume.
//  - P3 the gesture: LLPreviewGesture's editor -- the asset loaded as it loads it (a new gesture's default steps),
//    LLGestureStep copies edited as its controls edit them, the same permission rules (the steps and the
//    description need the item modifiable; the trigger, the shortcut and the controller button do not; nothing
//    while it previews or loads), its save path (the UpdateGestureAgentInventory / UpdateGestureTaskInventory
//    upload or the legacy store, the active gesture replaced, the size and step limits' notices, the mouse
//    side button kept by the viewer), its preview and activation through the gesture manager, its question on
//    closing with unsaved changes (SaveChanges).
// The where menu's "Open classic animation / sound / gesture" opens the classic preview of the same item once
// (the bypass).
#include "llviewerprecompiledheaders.h"

#include "ssnewuiwindow.h"
#include "ssnewuifieldfocus.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuipreviewdocs.h"
#include "ssnewuipreviewrules.h"
#include "ssnewuipreviewview.h"

#include "llagent.h"
#include "llcallbacklist.h"
#include "llfloaterreg.h"
#include "llinventorydefines.h"
#include "llinventorymodel.h"
#include "llmotion.h"
#include "llpreview.h"
#include "llpreviewanim.h"
#include "llpreviewgesture.h"
#include "llanimationstates.h"
#include "llanimstatelabels.h"
#include "llappviewer.h"
#include "llassetstorage.h"
#include "lldatapacker.h"
#include "lldelayedgestureerror.h"
#include "llfilesystem.h"
#include "llgamecontrol.h"
#include "llgesturemgr.h"
#include "llinventoryfunctions.h"
#include "llinventorymodelbackgroundfetch.h"
#include "llkeyboard.h"
#include "llmultigesture.h"
#include "llnotificationsutil.h"
#include "llviewerassetupload.h"
#include "llviewerregion.h"
#include "llaudioengine.h"
#include "llviewermessage.h" // send_sound_trigger
#include "slkeycommands.h"
#include "slsoundpreview.h"
#include "slsoundscrub.h"
#include "lltrans.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"
#include "llviewerobject.h"
#include "llviewerobjectlist.h"
#include "llvoavatarself.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <cmath>
#include <memory>
#include <new>

namespace
{

constexpr F64  kRefreshPeriod = 0.25; // the item (its name, description, permissions) and Details, 4x a second
constexpr char kAnimKind[]    = "animation";
constexpr char kAnimDetails[] = "UINewPreviewAnimDetails";
constexpr char kSoundKind[]   = "sound";
constexpr F32  kSoundGain     = 1.0f; // LLPreviewSound's SOUND_GAIN: played for everyone at full volume
constexpr char kGestureKind[] = "gesture";

// The classic preview floater each native kind stands for.
struct PreviewKind
{
    const char* floater;
    const char* kind;
};
constexpr PreviewKind kPreviewKinds[] = { { "preview_anim", kAnimKind }, { "preview_sound", kSoundKind }, { "preview_gesture", kGestureKind } };

const char* kindForFloater(const std::string& floater)
{
    for (const PreviewKind& k : kPreviewKinds)
        if (floater == k.floater)
            return k.kind;
    return nullptr;
}
const char* floaterForKind(const std::string& kind)
{
    for (const PreviewKind& k : kPreviewKinds)
        if (kind == k.kind)
            return k.floater;
    return nullptr;
}

// The window's argument: "<item>" or "<item>:<object>" (an item in an object's contents).
std::string argFor(const LLUUID& item, const LLUUID& object)
{
    return object.isNull() ? item.asString() : item.asString() + ":" + object.asString();
}
void parseArg(const std::string& arg, LLUUID& item, LLUUID& object)
{
    const size_t colon = arg.find(':');
    item.set(arg.substr(0, colon), false);
    object.setNull();
    if (colon != std::string::npos)
        object.set(arg.substr(colon + 1), false);
}

// LLPreview::getItem: yours, or the object's.
const LLViewerInventoryItem* findItem(const LLUUID& item, const LLUUID& object)
{
    if (item.isNull())
        return nullptr;
    if (object.isNull())
        return gInventory.getItem(item);
    LLViewerObject* o = gObjectList.findObject(object);
    return o ? dynamic_cast<LLViewerInventoryItem*>(o->getInventoryObject(item)) : nullptr;
}

// What every preview window shares: its item, the description committed as classic commits it, the window
// fitted to its content.
class PreviewWindow : public SSNewUIWindow
{
public:
    PreviewWindow(const LLUUID& item, const LLUUID& object) : mItem(item), mObject(object) {}

    const LLUUID& itemId() const { return mItem; }
    const LLUUID& objectId() const { return mObject; }
    const LLViewerInventoryItem* item() const { return findItem(mItem, mObject); }
    bool canModify() const { return LLPreview::canModify(mObject, item()); }

    // An action asked with the open ("play:Inworld"), and asked again of an open one.
    virtual void runAction(const std::string& action) {}
    // LLPreview::hide(item, true): closes without asking.
    bool mForceClose = false;

protected:
    template <typename T> void set(T& field, const T& value, const char* variable)
    {
        if (field == value)
            return;
        field = value;
        dirty(variable);
    }
    float ratio() const
    {
        const float r = doc && doc->GetContext() ? doc->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        return r > 0.f ? r : 1.f;
    }
    bool focused(const char* id) const
    {
        Rml::Context* c = doc ? doc->GetContext() : nullptr;
        Rml::Element* f = c ? c->GetFocusElement() : nullptr;
        return f && f->GetId() == id;
    }
    void setTitleFromItem(const char* fallback)
    {
        const LLViewerInventoryItem* i = item();
        const std::string            t = i ? i->getName() : std::string(fallback);
        if (t != title)
            setTitle(t);
    }

    // The window at its content's height (#pvfit and the 16 dp inset), floating and open only (a docked panel
    // has its spot's size, a folded one its header's); a few frames after a change, as its layout settles.
    void fitWindow(float minH)
    {
        if (!doc || mSpot != sswin::Spot::None || mMinimised)
            return;
        Rml::Element* fit = doc->GetElementById("pvfit");
        if (!fit)
            return;
        fitTo((fit->GetAbsoluteTop() + fit->GetOffsetHeight() - doc->GetAbsoluteTop()) / ratio(), minH);
    }
    void fitTo(float contentDp, float minH, float maxH = 0.f, float insetDp = 16.f)
    {
        if (!doc || mSpot != sswin::Spot::None || mMinimised)
            return;
        float h = sspreview::fitHeight(contentDp, minH, insetDp);
        if (maxH > 0.f)
            h = std::min(h, std::max(minH, maxH));
        sswin::Rect r       = SSNewUIWindows::instance().rectOf(this);
        if (std::fabs(r.h - h) < 0.5f)
            return;
        r.h = h;
        SSNewUIWindows::instance().place(this, r, true);
    }
    int mFitFrames = 3;

    // LLPreview::onCommit: the description (cleaned as the classic editor's prevalidator) on the item.
    void commitDescription(const std::string& typed)
    {
        const LLViewerInventoryItem* i = item();
        if (!i || !canModify())
            return;
        const std::string text = sspreview::cleanDescription(typed);
        if (text == i->getDescription())
            return;
        if (!i->isFinished())
        {
            LL_WARNS("RmlUi") << "Preview: a description on an item that never loaded (" << i->getUUID() << ")" << LL_ENDL;
            return;
        }
        LLPointer<LLViewerInventoryItem> next = new LLViewerInventoryItem(i);
        next->setDescription(text);
        if (mObject.notNull())
        {
            if (LLViewerObject* o = gObjectList.findObject(mObject))
                o->updateInventory(next, TASK_INVENTORY_ITEM_KEY, false);
        }
        else if (i->getPermissions().getOwner() == gAgent.getID())
        {
            if (!inventory_operation_admitted(next->updateServer(false)))
                return;
            gInventory.updateItem(next);
            gInventory.notifyObservers();
        }
    }

    // The description field (#pvdesc): the view's text and its editable flag (null: the window has none).
    virtual std::string* descText() { return nullptr; }
    virtual bool*        descEditable() { return nullptr; }
    // Each frame: a letter the classic editor would refuse goes (as it never gets in there).
    void descSync()
    {
        std::string* d = descText();
        bool*        e = descEditable();
        if (!d || !e || !*e)
            return;
        const std::string clean = sspreview::cleanDescription(*d);
        if (clean != *d)
            set(*d, clean, "desc");
    }
    // From the item (LLPreview::refreshFromItem): editable as classic allows; its text unless it is being typed.
    void descRefresh()
    {
        std::string* d = descText();
        bool*        e = descEditable();
        if (!d || !e)
            return;
        const LLViewerInventoryItem* i    = item();
        const bool                   edit = i && canModify();
        if (edit != *e)
        {
            set(*e, edit, "descEdit");
            mFitFrames = 3;
        }
        if (i && !focused("pvdesc") && i->getDescription() != *d)
        {
            set(*d, i->getDescription(), "desc");
            mFitFrames = 3; // (a plain text may wrap)
        }
    }

public:
    bool onReturn(Rml::Element* field, MASK) override
    {
        if (field && field->GetId() == "pvdesc" && descText())
        {
            commitDescription(*descText()); // (classic commits on Enter)
            ssnewui::leaveField(field);
        }
        return true;
    }
    bool onFieldKey(Rml::Element* field, KEY key, MASK mask) override
    {
        if (key == KEY_ESCAPE && mask == MASK_NONE && field)
        {
            // Esc leaves the field as it was saved (the classic editor's revert); a second Esc lets the window go
            if (const LLViewerInventoryItem* i = item(); i && field->GetId() == "pvdesc" && descText())
                set(*descText(), i->getDescription(), "desc");
            ssnewui::leaveField(field);
            return true;
        }
        return false;
    }

protected:
    LLUUID mItem, mObject;
    bool   mClosed = false;
    ssparts::Events mEvents; // the document's events (each window's addEvents)
    F64    mNextRefresh = 0.0;
};

sspreview::Words previewWords()
{
    sspreview::Words w;
    w.everyone = LLTrans::getString("NewUIPreviewEveryone");
    w.justMe   = LLTrans::getString("NewUIPreviewJustMe");
    w.stop     = LLTrans::getString("NewUIPreviewStop");
    w.desc     = LLTrans::getString("NewUIPreviewDesc");
    w.descHint = LLTrans::getString("NewUIPreviewDescHint");
    w.descNone = LLTrans::getString("NewUIPreviewDescNone");
    w.details  = LLTrans::getString("NewUIPreviewDetails");
    return w;
}

// ---- P1: the animation ----
class AnimWindow final : public PreviewWindow
{
public:
    AnimWindow(const LLUUID& item, const LLUUID& object) : PreviewWindow(item, object)
    {
        mV.w         = previewWords();
        mV.detailsOn = gSavedSettings.getBOOL(kAnimDetails);
        mWords.priority = LLTrans::getString("NewUIPreviewPriority");
        mWords.length   = LLTrans::getString("NewUIPreviewLength");
        mWords.easeIn   = LLTrans::getString("NewUIPreviewEaseIn");
        mWords.easeOut  = LLTrans::getString("NewUIPreviewEaseOut");
        mWords.loops    = LLTrans::getString("NewUIPreviewLoops");
        mWords.joints   = LLTrans::getString("NewUIPreviewJoints");
        mWords.seconds  = LLTrans::getString("NewUIPreviewSeconds");
        mWords.yes      = LLTrans::getString("PermYes");
        mWords.no       = LLTrans::getString("PermNo");
        // LLPreviewAnim::refreshFromItem: the motion preloaded
        if (const LLViewerInventoryItem* i = this->item(); i && isAgentAvatarValid())
            gAgentAvatarp->createMotion(i->getAssetUUID());
    }

    const char* rml() const override { return SSNewUIPreviewDocs::kAnimRml; }
    const char* model() const override { return "anim"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return sspreview::bind(m, mV, mEvents.dispatcher());
    }

    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        followMotion();
        descSync();
        if (now >= mNextRefresh)
        {
            mNextRefresh = now + kRefreshPeriod;
            refresh();
        }
        if (mFitFrames > 0)
        {
            --mFitFrames;
            fitWindow(sspreview::kAnimMinH);
        }
        return false; // (dirty() marks the window changed)
    }

    void runAction(const std::string& action) override
    {
        // the inventory's Play rows (LLAnimationBridge::performAction -> LLPreviewAnim::play): a press
        if (action == "play:Inworld")
            pressed(sspreview::Play::World);
        else if (action == "play:Locally")
            pressed(sspreview::Play::Local);
    }

    void onClosed() override
    {
        mClosed = true;
        // LLPreviewAnim::onClose: both stopped, whatever played
        if (const LLViewerInventoryItem* i = item(); i && isAgentAvatarValid())
        {
            gAgentAvatarp->stopMotion(i->getAssetUUID());
            gAgent.sendAnimationRequest(i->getAssetUUID(), ANIM_REQUEST_STOP);
        }
    }

private:
    std::string* descText() override { return &mV.desc; }
    bool*        descEditable() override { return &mV.descEdit; }

    // ---- the document's events (an event table, ssparts::Events), pvev('name') ----
    void addEvents()
    {
        mEvents.guard([this](Rml::Event&) { return !mClosed; });
        mEvents.onLeft("world", [this](Rml::Event&, const ssparts::EvArgs&) { pressed(sspreview::Play::World); });
        mEvents.onLeft("local", [this](Rml::Event&, const ssparts::EvArgs&) { pressed(sspreview::Play::Local); });
        mEvents.onLeft("details", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            set(mV.detailsOn, !mV.detailsOn, "detailsOn");
            gSavedSettings.setBOOL(kAnimDetails, mV.detailsOn); // it stays open next time
            refreshDetails();
            mFitFrames = 3;
        });
        mEvents.onLeft("descDone", [this](Rml::Event&, const ssparts::EvArgs&) { commitDescription(mV.desc); });
        mEvents.on("body", [](Rml::Event&, const ssparts::EvArgs&) {}); // (the shared body's press: nothing here; a menu closes by the window's rule)
    }

    void pressed(sspreview::Play button)
    {
        const LLViewerInventoryItem* i = item();
        if (!i || !isAgentAvatarValid())
            return;
        const LLUUID                 asset = i->getAssetUUID();
        const sspreview::PressResult r     = sspreview::press(mPlay, button);
        if (r.stopFirst)
        {
            // LLPreviewAnim::play's stop: the local motion and the in-world request
            gAgentAvatarp->stopMotion(mPlaying.notNull() ? mPlaying : asset);
            gAgent.sendAnimationRequest(mPlaying.notNull() ? mPlaying : asset, ANIM_REQUEST_STOP);
        }
        if (r.start == sspreview::Play::World)
            gAgent.sendAnimationRequest(asset, ANIM_REQUEST_START);
        else if (r.start == sspreview::Play::Local)
            gAgentAvatarp->startMotion(asset);
        mPlay     = r.after;
        mPlaying  = mPlay != sspreview::Play::None ? asset : LLUUID::null;
        mDidStart = false;
        showButtons();
    }

    // LLPreviewAnim::draw: the motion named after the item once it runs; back to Play once it stopped.
    void followMotion()
    {
        if (mPlay == sspreview::Play::None || mPlaying.isNull() || !isAgentAvatarValid())
            return;
        LLMotion* motion = gAgentAvatarp->findMotion(mPlaying);
        if (!motion)
            return;
        if (motion->isStopped() && mDidStart)
        {
            mPlay = sspreview::Play::None;
            mPlaying.setNull();
            mDidStart = false;
            showButtons();
            return;
        }
        if (!mDidStart && gAgentAvatarp->isMotionActive(mPlaying))
        {
            if (const LLViewerInventoryItem* i = item())
                motion->setName(i->getName());
            mDidStart = true;
        }
    }

    void showButtons()
    {
        set(mV.worldStop, sspreview::showsStop(mPlay, sspreview::Play::World), "worldStop");
        set(mV.localStop, sspreview::showsStop(mPlay, sspreview::Play::Local), "localStop");
    }

    void refresh()
    {
        const LLViewerInventoryItem* i = item();
        setTitleFromItem(LLTrans::getString("NewUIPreviewAnimTitle").c_str());
        set(mV.canPlay, i != nullptr && isAgentAvatarValid(), "canPlay");
        descRefresh();
        refreshDetails();
    }

    // LLPreviewAnim::showAdvanced: the motion (createMotion gives the existing one; the viewer may have purged it)
    void refreshDetails()
    {
        if (!mV.detailsOn)
            return;
        sspreview::Motion m;
        const LLViewerInventoryItem* i = item();
        if (LLMotion* motion = i && isAgentAvatarValid() ? gAgentAvatarp->createMotion(i->getAssetUUID()) : nullptr)
        {
            m.known    = true;
            m.priority = S32(motion->getPriority());
            m.length   = motion->getDuration();
            m.easeIn   = motion->getEaseInDuration();
            m.easeOut  = motion->getEaseOutDuration();
            m.loops    = motion->getLoop();
            m.joints   = S32(motion->getNumJointMotions());
        }
        std::vector<sspreview::StatCell> cells;
        for (const sspreview::Stat& s : sspreview::details(m, mWords))
            cells.push_back({ s.label, s.value });
        set(mV.stats, cells, "stats");
    }

    sspreview::AnimView    mV;
    sspreview::DetailWords mWords;
    sspreview::Play        mPlay = sspreview::Play::None;
    LLUUID                 mPlaying; // the asset playing (followed until it stops)
    bool                   mDidStart = false;
};

// ---- P2: the sound ----
// The classic player's engine part (SLSoundPreview: fetched and decoded as in-world, played as a local clip only
// you hear, one preview at a time) behind the waveform; Play for everyone is LLPreviewSound::playSound.
class SoundWindow final : public PreviewWindow
{
public:
    SoundWindow(const LLUUID& item, const LLUUID& object) : PreviewWindow(item, object)
    {
        mV.w        = previewWords();
        mV.loopWord = LLTrans::getString("NewUIPreviewLoop");
        mWords.noAudio     = LLTrans::getString("NewUIPreviewSoundOff");
        mWords.blocked     = LLTrans::getString("NewUIPreviewSoundBlocked");
        mWords.loading     = LLTrans::getString("NewUIPreviewSoundLoading");
        mWords.unavailable = LLTrans::getString("NewUIPreviewSoundUnavailable");
        mPlayer.onChanged  = [this]() { mPlayerChanged = true; }; // another preview started: this one paused
    }
    ~SoundWindow() override { mPlayer.onChanged = nullptr; }

    const char* rml() const override { return SSNewUIPreviewDocs::kSoundRml; }
    const char* model() const override { return "sound"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return sspreview::bind(m, mV, mEvents.dispatcher());
    }

    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        // the classic panel's onVisibilityChange: folded, collapsed to its edge or behind another tab, it does not
        // play on unseen
        SSNewUIWindows& windows = SSNewUIWindows::instance();
        if (mPlayer.playing() && (mMinimised || windows.collapsed(this) || windows.hiddenTab(this)))
            mPlayer.pause();
        mPlayer.forgetStaleEngine();
        if (mPlayer.playing() && mPlayer.state() == SLSoundPreview::BLOCKED)
            mPlayer.blocklistChanged(); // (blocked meanwhile: it stops, nothing more is fetched)
        if (mPlayer.hasWork())
            mPlayer.idle();
        descSync();
        if (now >= mNextRefresh)
        {
            mNextRefresh = now + kRefreshPeriod;
            refresh();
        }
        showPlayer();
        if (mFitFrames > 0)
        {
            --mFitFrames;
            fitWindow(sspreview::kSoundMinH);
        }
        return false;
    }

    // Space plays and stops just for you while the window has the keyboard (board P2's note)
    bool onKey(KEY key, MASK mask) override
    {
        if (SLKeyCommands::instance().matches("preview_sound_play", key, mask))
        {
            toggleLocal();
            return true;
        }
        return false;
    }

    // a press on the waveform puts the playhead under the pointer, a drag moves it; letting go seeks (the classic
    // scrub bar's way)
    bool wantsDrag(Rml::Element* hover) override
    {
        if (!mV.ready)
            return false;
        for (Rml::Element* e = hover; e && e != doc; e = e->GetParentNode())
            if (e->GetId() == "pvwave")
                return true;
        return false;
    }
    void dragMove(S32 dx, S32) override
    {
        if (!mScrub)
            return;
        mScrubAt = sspreview::placeAt(mScrubX + float(dx), mScrubW);
    }
    void dragEnd() override
    {
        if (!mScrub)
            return;
        mScrub = false;
        mPlayer.seek(sspreview::frameAt(mScrubAt, mPlayer.frames()));
    }

    void onClosed() override
    {
        mClosed = true;
        mPlayer.pause();
    }

private:
    std::string* descText() override { return &mV.desc; }
    bool*        descEditable() override { return &mV.descEdit; }

    // ---- the document's events (an event table, ssparts::Events), pvev('name') ----
    void addEvents()
    {
        mEvents.guard([this](Rml::Event&) { return !mClosed; });
        mEvents.onLeft("world", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            // LLPreviewSound::playSound: triggered in world once, at full volume
            const LLViewerInventoryItem* i = item();
            if (i && gAudiop)
                send_sound_trigger(i->getAssetUUID(), kSoundGain);
        });
        mEvents.onLeft("local", [this](Rml::Event&, const ssparts::EvArgs&) { toggleLocal(); });
        mEvents.onLeft("loop", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            set(mV.loopOn, !mV.loopOn, "loopOn");
            mPlayer.setLoop(mV.loopOn);
        });
        mEvents.onLeft("wave", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
            if (mV.ready && pointerIn(e, "pvwave", x, y, w, h))
            {
                mScrub   = true;
                mScrubX  = x;
                mScrubW  = w;
                mScrubAt = sspreview::placeAt(x, w);
            }
        });
        mEvents.onLeft("descDone", [this](Rml::Event&, const ssparts::EvArgs&) { commitDescription(mV.desc); });
        mEvents.on("body", [](Rml::Event&, const ssparts::EvArgs&) {}); // (the shared body's press: nothing here; a menu closes by the window's rule)
    }

    void toggleLocal()
    {
        if (mPlayer.playing())
            mPlayer.pause(); // Stop: where it stopped (a click on the waveform goes anywhere)
        else
            mPlayer.play();
    }

    void refresh()
    {
        const LLViewerInventoryItem* i = item();
        setTitleFromItem(LLTrans::getString("NewUIPreviewSoundTitle").c_str());
        if (i)
            mPlayer.setSound(i->getAssetUUID()); // (LLPreviewSound::refreshFromItem; the same id only checks the engine)
        set(mV.canWorld, i != nullptr && gAudiop != nullptr, "canWorld");
        descRefresh();
    }

    static sspreview::SoundState stateOf(SLSoundPreview::EState s)
    {
        switch (s)
        {
        case SLSoundPreview::NO_AUDIO: return sspreview::SoundState::NoAudio;
        case SLSoundPreview::BLOCKED: return sspreview::SoundState::Blocked;
        case SLSoundPreview::LOADING: return sspreview::SoundState::Loading;
        case SLSoundPreview::UNAVAILABLE: return sspreview::SoundState::Unavailable;
        case SLSoundPreview::READY: return sspreview::SoundState::Ready;
        case SLSoundPreview::NO_SOUND: break;
        }
        return sspreview::SoundState::NoSound;
    }

    // What the waveform, the buttons and the time show now (each set only when it changed: nothing on the window
    // moves unless it plays just for you or the playhead is dragged).
    void showPlayer()
    {
        mPlayerChanged = false;
        const SLSoundPreview::EState st = mPlayer.state();
        const bool                   ready = st == SLSoundPreview::READY;
        set(mV.ready, ready, "ready");
        set(mV.canLocal, ready, "canLocal");
        set(mV.localStop, mPlayer.playing(), "localStop");
        set(mV.note, sspreview::waveNote(stateOf(st), mWords), "note");
        if (!ready)
            return;
        // the bars: the engine's peaks (SLSoundScrub::waveform, the classic bar's) at the well's width
        Rml::Element* wave  = doc ? doc->GetElementById("pvwave") : nullptr;
        const int     count = wave ? sspreview::barCount(wave->GetClientWidth() / ratio()) : 0;
        if (count != mBarCount || mPlayer.pcmGeneration() != mBarPCM)
        {
            mBarCount = count;
            mBarPCM   = mPlayer.pcmGeneration();
            std::vector<sspreview::Bar> bars;
            const std::shared_ptr<const std::vector<S16>>& pcm = mPlayer.pcm();
            if (pcm && count > 0)
                for (const SLSoundScrub::Peak& p : SLSoundScrub::waveform(pcm->data(), mPlayer.frames(), mPlayer.channels(), U32(count)))
                    bars.push_back({ sspreview::barHeight(p.mLow, p.mHigh) });
            set(mV.bars, bars, "bars");
        }
        // while the playhead is dragged: where letting go will seek to
        const U32 frame = mScrub ? sspreview::frameAt(mScrubAt, mPlayer.frames()) : mPlayer.cursor();
        set(mV.headPct, sspreview::fractionAt(frame, mPlayer.frames()) * 100.f, "headPct");
        set(mV.time, sspreview::timeLine(frame, mPlayer.frames(), mPlayer.rate()), "time");
    }

    sspreview::SoundView  mV;
    sspreview::SoundWords mWords;
    SLSoundPreview        mPlayer;
    bool                  mPlayerChanged = false;
    int                   mBarCount = -1;
    U32                   mBarPCM   = U32(-1);
    bool                  mScrub = false; // the playhead pressed or dragged on the waveform
    float                 mScrubX = 0.f, mScrubW = 0.f, mScrubAt = 0.f;
};

// ---- P3: the gesture editor ----
// LLPreviewGesture's editor: the asset loaded as it loads it (a new gesture's default steps when it has none), the
// steps edited as its controls edit them, saved through its save path (the UpdateGesture*Inventory upload, or the
// legacy asset store; the active gesture replaced in the gesture manager), previewed through the gesture manager.
// The steps are LLGestureStep copies, as the classic list's userdata.
class GestureWindow;
GestureWindow* findGesture(const LLUUID& item);

// The legacy save's state until its store returns (LLPreviewGesture's LLSaveInfo).
struct GestureSaveInfo
{
    LLUUID          item, object;
    std::string     desc;
    LLTransactionID tid;
};

class GestureWindow final : public PreviewWindow
{
public:
    GestureWindow(const LLUUID& item, const LLUUID& object) : PreviewWindow(item, object)
    {
        mV.w = previewWords();
        sspreview::GestureUiWords& g = mV.g;
        g.trigger     = LLTrans::getString("NewUIGestureTrigger");
        g.triggerHint = LLTrans::getString("NewUIGestureTriggerHint");
        g.replace     = LLTrans::getString("NewUIGestureReplace");
        g.replaceHint = LLTrans::getString("NewUIGestureReplaceHint");
        g.shortcut    = LLTrans::getString("NewUIGestureShortcut");
        g.pressKeys   = LLTrans::getString("NewUIGesturePressKeys");
        g.pressing    = LLTrans::getString("NewUIGesturePressing");
        g.controller  = LLTrans::getString("NewUIGestureController");
        g.steps       = LLTrans::getString("NewUIGestureSteps");
        g.together    = LLTrans::getString("NewUIGestureTogether");
        g.add         = LLTrans::getString("NewUIGestureAdd");
        g.remove      = LLTrans::getString("NewUIGestureRemove");
        g.active      = LLTrans::getString("NewUIGestureActive");
        g.preview     = LLTrans::getString("NewUIGesturePreview");
        g.save        = LLTrans::getString("NewUIGestureSave");
        g.start       = LLTrans::getString("NewUIGestureStart");
        g.stop        = LLTrans::getString("NewUIPreviewStop");
        g.time        = LLTrans::getString("NewUIGestureTime");
        g.untilAnims  = LLTrans::getString("NewUIGestureUntilAnims");
        g.seconds     = LLTrans::getString("NewUIPreviewSeconds");
        g.keyRelease  = LLTrans::getString("NewUIGestureKeyRelease");
        g.chatHint    = LLTrans::getString("NewUIGestureChatHint");
        g.loading     = LLTrans::getString("NewUIPreviewSoundLoading");
        g.empty       = LLTrans::getString("NewUIGestureEmpty");
        mWords.steps        = LLTrans::getString("NewUIGestureStepsN");
        mWords.oneStep      = LLTrans::getString("NewUIGestureStepsOne");
        mWords.groups       = LLTrans::getString("NewUIGestureGroupsN");
        mWords.oneGroup     = LLTrans::getString("NewUIGestureGroupsOne");
        mWords.start        = g.start;
        mWords.stop         = g.stop;
        mWords.sound        = LLTrans::getString("NewUIGestureSound");
        mWords.chat         = LLTrans::getString("NewUIGestureChat");
        mWords.none         = LLTrans::getString("GestureActionNone");
        mWords.wait         = LLTrans::getString("NewUIGestureWait");
        mWords.waitAnims    = LLTrans::getString("NewUIGestureWaitAnims");
        mWords.waitNone     = LLTrans::getString("NewUIGestureWaitNone");
        mWords.waitKey      = LLTrans::getString("NewUIGestureWaitKey");
        mWords.waitKeyTime  = LLTrans::getString("NewUIGestureWaitKeyTime");
        mWords.waitKeyAnims = LLTrans::getString("NewUIGestureWaitKeyAnims");
        mWords.at           = LLTrans::getString("NewUIGestureAt");
        mAddRows = { { LLTrans::getString("NewUIGestureAddAnimation"), 0 }, { LLTrans::getString("NewUIGestureAddSound"), 1 },
                     { LLTrans::getString("NewUIGestureAddChat"), 2 }, { LLTrans::getString("NewUIGestureAddWait"), 3 } };
        // the controller button (OCOL): kept by the viewer per account, applied at once, never in the asset
        mV.controllerOpts.push_back({ LLTrans::getString("GestureActionNone"), "-1" });
        for (U8 button = 0; button < LLGameControl::BUTTON_21; ++button)
            mV.controllerOpts.push_back({ LLGameControl::buttonDisplayName(button), std::to_string(S32(button)) });
        for (U8 button : { LLGameControl::BUTTON_LEFT_TRIGGER, LLGameControl::BUTTON_RIGHT_TRIGGER })
            mV.controllerOpts.push_back({ LLGameControl::buttonDisplayName(button), std::to_string(S32(button)) });
        // LLPreviewGesture::show: the animations and sounds fetched for the step lists
        LLInventoryModelBackgroundFetch::instance().start(gInventory.findCategoryUUIDForType(LLFolderType::FT_ANIMATION));
        LLInventoryModelBackgroundFetch::instance().start(gInventory.findCategoryUUIDForType(LLFolderType::FT_SOUND));
    }
    ~GestureWindow() override { stopPreview(); }

    const char* rml() const override { return SSNewUIPreviewDocs::kGestureRml; }
    const char* model() const override { return "gesture"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return sspreview::bind(m, mV, mEvents.dispatcher());
    }

    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        load();
        descSync();
        noticeTyping();
        if (now >= mNextRefresh)
        {
            mNextRefresh = now + kRefreshPeriod;
            refresh();
        }
        if (mFitFrames > 0)
        {
            --mFitFrames;
            fitGesture();
        }
        return false;
    }

    // The keys while the window has the keyboard and no field types: the shortcut being pressed first, then Save,
    // the step moves and Delete-free removal stay on their commands.
    bool onKey(KEY key, MASK mask) override
    {
        if (mV.capturing)
            return captureKey(key, mask);
        if (SLKeyCommands::instance().matches("preview_gesture_save", key, mask))
        {
            save();
            return true;
        }
        if (SLKeyCommands::instance().matches("preview_step_up", key, mask))
        {
            moveSelected(sspreview::upFrom(mSel));
            return true;
        }
        if (SLKeyCommands::instance().matches("preview_step_down", key, mask))
        {
            moveSelected(sspreview::downFrom(mSel, int(mSteps.size())));
            return true;
        }
        return false;
    }
    bool onFieldKey(Rml::Element* field, KEY key, MASK mask) override
    {
        if (SLKeyCommands::instance().matches("preview_gesture_save", key, mask))
        {
            save(); // (classic's Ctrl+S works from its fields too)
            return true;
        }
        if (key == KEY_ESCAPE && mask == MASK_NONE && field)
        {
            ssnewui::leaveField(field); // the typed text stays (it is an edit of the gesture, saved with it)
            return true;
        }
        return false;
    }
    bool onReturn(Rml::Element* field, MASK) override
    {
        if (field)
            ssnewui::leaveField(field);
        return true;
    }

    // the drags of the window's own: a step by its row (a click selects it; a drag past 3 dp moves it)
    bool wantsDrag(Rml::Element* hover) override
    {
        mDrag = -1;
        if (!mV.stepsOn)
            return false;
        for (Rml::Element* e = hover; e && e != doc; e = e->GetParentNode())
        {
            if (e->IsClassSet("x") || e->IsClassSet("gedit"))
                return false;
            if (e->IsClassSet("gstep"))
            {
                mDrag      = e->GetAttribute<int>("step", -1);
                mDragMoved = false;
                mDragY0    = -1.f;
                return mDrag >= 0;
            }
        }
        return false;
    }
    void dragMove(S32, S32 dy) override
    {
        if (mDrag < 0 || mDragY0 < 0.f)
            return;
        if (!mDragMoved)
        {
            if (std::fabs(float(dy)) < sspreview::kDragDp)
                return;
            mDragMoved = true;
            // where each row's middle was, and the order, when the drag started
            mDragMids.clear();
            mDragOrder.clear();
            if (Rml::ElementList rows; doc)
            {
                doc->GetElementsByClassName(rows, "gstep");
                std::vector<std::pair<int, float>> at;
                for (Rml::Element* r : rows)
                    at.push_back({ r->GetAttribute<int>("step", -1), (r->GetAbsoluteTop() + r->GetOffsetHeight() / 2.f) / ratio() });
                std::sort(at.begin(), at.end());
                for (const auto& p : at)
                    mDragMids.push_back(p.second);
            }
            for (const auto& s : mSteps)
                mDragOrder.push_back(s.get());
            if (mDragMids.size() != mSteps.size())
            {
                mDrag = -1;
                return;
            }
        }
        const int to = sspreview::dropIndex(mDragMids, mDragY0 - float(dy), mDrag);
        std::vector<LLGestureStep*> order = mDragOrder;
        sspreview::moveItem(order, mDrag, to);
        bool same = true;
        for (size_t i = 0; i < order.size() && same; ++i)
            same = order[i] == mSteps[i].get();
        if (same)
            return;
        LLGestureStep* sel = mSel >= 0 && mSel < int(mSteps.size()) ? mSteps[size_t(mSel)].get() : nullptr;
        std::vector<std::unique_ptr<LLGestureStep>> next;
        for (LLGestureStep* p : order)
            for (auto& s : mSteps)
                if (s.get() == p)
                    next.push_back(std::move(s));
        mSteps = std::move(next);
        for (int i = 0; i < int(mSteps.size()); ++i)
            if (mSteps[size_t(i)].get() == sel)
                mSel = i;
        changedSteps();
    }
    void dragEnd() override
    {
        mDrag      = -1;
        mDragMoved = false;
    }

    // Animations and sounds dropped from your inventory become steps (LLPreviewGesture::handleDragAndDrop).
    void inventoryDropAt(Rml::Element*, MASK, bool drop, EDragAndDropType type, void* cargo, EAcceptance* accept,
                         std::string& tooltip) override
    {
        *accept = ACCEPT_NO;
        if (type != DAD_ANIMATION && type != DAD_SOUND)
        {
            if (tooltip.empty())
                tooltip = LLTrans::getString("NewUIGestureDropKinds");
            return;
        }
        LLInventoryItem* dropped = static_cast<LLInventoryItem*>(cargo);
        if (!dropped || !gInventory.getItem(dropped->getUUID()) || !mV.stepsOn)
            return; // (not yours: an object's contents; or the steps cannot change now)
        if ((dropped->getPermissions().getMaskBase() & PERM_ITEM_UNRESTRICTED) != PERM_ITEM_UNRESTRICTED)
        {
            if (tooltip.empty())
                tooltip = LLTrans::getString("NewUIGestureDropPerms");
            return;
        }
        if (drop)
        {
            if (type == DAD_ANIMATION)
            {
                auto a = std::make_unique<LLGestureStepAnimation>();
                a->mAnimAssetID = dropped->getAssetUUID();
                a->mAnimName    = dropped->getName();
                addStep(std::move(a));
            }
            else
            {
                auto snd = std::make_unique<LLGestureStepSound>();
                snd->mSoundAssetID = dropped->getAssetUUID();
                snd->mSoundName    = dropped->getName();
                addStep(std::move(snd));
            }
        }
        *accept = ACCEPT_YES_COPY_MULTI;
    }

    // Unsaved changes are asked in the window (decision 26): Save saves and closes, Don't Save closes, Cancel stays
    // (the classic SaveChanges' Yes / No / Cancel, sspreview::after).
    bool closeRequested() override
    {
        if (asking())
            return false;
        if (sspreview::onClose(mDirty, mForceClose) == sspreview::CloseStep::Close)
            return true;
        ask(ssnewui::unsavedQuestion(title, [this](S32 option) { answered(option); }));
        return false;
    }
    void onClosed() override
    {
        mClosed = true;
        stopPreview(); // (LLPreviewGesture::onClose)
    }

    // The mouse's side buttons while the shortcut waits for keys: they bind themselves (#1189; your own gestures).
    bool pickSideButton(EMouseClickType button, MASK mask, bool down)
    {
        if (!mV.capturing || mObject.notNull())
            return false;
        if (down)
        {
            mKey   = KEY_NONE;
            mMouse = button;
            mMask  = sspreview::keptMask(mask);
            stopCapture();
            showShortcut();
            markDirty();
        }
        return true;
    }

    // The upload finished (LLPreviewGesture::onUpdateSucceeded): the item has its new asset.
    void saved()
    {
        mSaving = false;
        refresh();
        if (mCloseAfterSave && !mDirty)
            SSNewUIWindows::instance().close(this);
    }
    // The legacy store finished (LLPreviewGesture::onSaveComplete's window part).
    void legacySaved(bool ok)
    {
        mSaving = false;
        if (ok)
        {
            mDirty      = false;
            mDescEdited = false;
            showDirty();
            if (mCloseAfterSave)
                SSNewUIWindows::instance().close(this);
        }
    }

    void onAssetLoaded(const LLUUID& asset, LLAssetType::EType type, S32 status)
    {
        if (status != 0)
        {
            if (LL_ERR_ASSET_REQUEST_NOT_IN_DATABASE == status || LL_ERR_FILE_EMPTY == status)
                LLDelayedGestureError::gestureMissing(mItem);
            else
                LLDelayedGestureError::gestureFailedToLoad(mItem);
            LL_WARNS("RmlUi") << "Problem loading gesture: " << status << LL_ENDL;
            mAsset = Asset::Error;
            refresh();
            return;
        }
        LLFileSystem      file(asset, type, LLFileSystem::READ);
        const S32         size = file.getSize();
        std::vector<char> buffer(size_t(std::max(0, size)) + 1);
        file.read((U8*)buffer.data(), size);
        buffer[size_t(std::max(0, size))] = '\0';
        LLMultiGesture          gesture;
        LLDataPackerAsciiBuffer dp(buffer.data(), size + 1);
        if (gesture.deserialize(dp))
        {
            fromGesture(gesture);
            mDirty = false;
            showDirty();
        }
        else
            LL_WARNS("RmlUi") << "Unable to load gesture" << LL_ENDL;
        mAsset = Asset::Loaded;
        refresh();
    }

private:
    enum class Asset
    {
        Unloaded,
        Loading,
        Loaded,
        Error
    };

    std::string* descText() override { return &mV.desc; }
    bool*        descEditable() override { return &mV.descEdit; }

    // ---- loading (LLPreviewGesture::show / loadAsset) ----
    void load()
    {
        if (mAsset != Asset::Unloaded)
            return;
        LLViewerInventoryItem* i = const_cast<LLViewerInventoryItem*>(item());
        if (!i)
            return; // (not there yet: an object's contents still coming)
        if (!i->isFinished())
        {
            if (!mFetchAsked)
            {
                mFetchAsked = true;
                i->fetchFromServer(); // (LLInventoryGestureAvailable: the editor fills once it is complete)
            }
            return;
        }
        const LLUUID asset = i->getAssetUUID();
        if (asset.isNull())
        {
            // a fresh gesture: the default one (LLPreviewGesture::initDefaultGesture), new content, so changed
            auto a = std::make_unique<LLGestureStepAnimation>();
            a->mAnimAssetID = ANIM_AGENT_HELLO;
            a->mAnimName    = LLTrans::getString("Wave");
            mSteps.push_back(std::move(a));
            auto w    = std::make_unique<LLGestureStepWait>();
            w->mFlags = WAIT_FLAG_ALL_ANIM;
            mSteps.push_back(std::move(w));
            auto c       = std::make_unique<LLGestureStepChat>();
            c->mChatText = LLTrans::getString("HelloAvatar");
            mSteps.push_back(std::move(c));
            mSel   = 0;
            mAsset = Asset::Loaded;
            loadShortcutOnly();
            markDirty();
            changedSteps();
            return;
        }
        mAsset = Asset::Loading;
        LLUUID* idp = new LLUUID(mItem); // (the window may close before the asset comes)
        gAssetStorage->getAssetData(asset, LLAssetType::AT_GESTURE, &GestureWindow::loaded, (void*)idp, true);
    }
    static void loaded(const LLUUID& asset, LLAssetType::EType type, void* data, S32 status, LLExtStat)
    {
        std::unique_ptr<LLUUID> item(static_cast<LLUUID*>(data));
        if (GestureWindow* w = item ? findGesture(*item) : nullptr)
            w->onAssetLoaded(asset, type, status);
    }

    // LLPreviewGesture::loadUIFromGesture
    void fromGesture(const LLMultiGesture& g)
    {
        mV.trigger = g.mTrigger;
        mV.replace = g.mReplaceText;
        dirty("trigger");
        dirty("replace");
        mSeenTrigger = mV.trigger;
        mSeenReplace = mV.replace;
        // a mouse side button shortcut (#1189) is kept by the viewer, with its own modifier
        MASK mouseMask = MASK_NONE;
        mMouse         = LLGestureMgr::instance().getMouseTrigger(mItem, &mouseMask);
        mKey           = mMouse != CLICK_NONE ? KEY_NONE : g.mKey;
        mMask          = sspreview::keptMask(mMouse != CLICK_NONE ? mouseMask : g.mMask);
        showShortcut();
        set(mV.controller, std::to_string(LLGestureMgr::instance().getControllerButton(mItem)), "controller");
        mSteps.clear();
        for (LLGestureStep* step : g.mSteps)
            if (std::unique_ptr<LLGestureStep> copy = copyStep(step))
                mSteps.push_back(std::move(copy));
        mSel = mSteps.empty() ? -1 : 0; // (classic selects the first step)
        changedSteps();
        mFitFrames = 3;
    }
    void loadShortcutOnly()
    {
        MASK mouseMask = MASK_NONE;
        mMouse         = LLGestureMgr::instance().getMouseTrigger(mItem, &mouseMask);
        mMask          = sspreview::keptMask(mMouse != CLICK_NONE ? mouseMask : MASK_NONE);
        showShortcut();
        set(mV.controller, std::to_string(LLGestureMgr::instance().getControllerButton(mItem)), "controller");
    }
    static std::unique_ptr<LLGestureStep> copyStep(LLGestureStep* step)
    {
        switch (step ? step->getType() : STEP_EOF)
        {
        case STEP_ANIMATION: return std::make_unique<LLGestureStepAnimation>(*static_cast<LLGestureStepAnimation*>(step));
        case STEP_SOUND: return std::make_unique<LLGestureStepSound>(*static_cast<LLGestureStepSound*>(step));
        case STEP_CHAT: return std::make_unique<LLGestureStepChat>(*static_cast<LLGestureStepChat*>(step));
        case STEP_WAIT: return std::make_unique<LLGestureStepWait>(*static_cast<LLGestureStepWait*>(step));
        default: break;
        }
        return nullptr;
    }

    // LLPreviewGesture::createGesture: the editor as a gesture (the caller owns it)
    LLMultiGesture* createGesture() const
    {
        LLMultiGesture* g = new LLMultiGesture();
        g->mTrigger       = mV.trigger;
        g->mReplaceText   = mV.replace;
        if (mMouse != CLICK_NONE || mKey == KEY_NONE)
        {
            // other viewers cannot read a mouse button in the gesture: it gets no shortcut, the viewer keeps the button
            g->mKey  = KEY_NONE;
            g->mMask = MASK_NONE;
        }
        else
        {
            g->mKey  = mKey;
            g->mMask = mMask;
        }
        for (const auto& s : mSteps)
            if (std::unique_ptr<LLGestureStep> copy = copyStep(s.get()))
                g->mSteps.push_back(copy.release());
        return g;
    }

    // ---- what the person did: the document's events (an event table, ssparts::Events), pvev('name', ...) ----
    void addEvents()
    {
        mEvents.guard([this](Rml::Event&) { return !mClosed; });
        mEvents.on("body", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            // a press anywhere else closes the shortcut's wait (a menu closes by the window's own rule, decision 26)
            if (mV.capturing && !inside(e.GetTargetElement(), "gkey"))
                stopCapture();
        });
        mEvents.on("step", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
            if (pointerIn(e, "pvbody", x, y, w, h))
                mDragY0 = (e.GetParameter<float>("mouse_y", 0.f)) / ratio(); // (a drag measures from here)
            select(a.num(0));
            if (buttonOf(e) == 1)
            {
                openStepMenu(x, y);
                e.StopPropagation(); // (the body's press would close it)
            }
        });
        // the rest act on the left button only
        mEvents.onLeft("remove", [this](Rml::Event&, const ssparts::EvArgs& a) { removeStep(a.num(0)); });
        mEvents.onLeft("add", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            e.StopPropagation();
            if (menuOpen() && mV.addMenu) // (Add a step is .wmenukeep: it toggles its menu)
                closeMenu();
            else if (mV.stepsOn)
                openAddMenu();
        });
        mEvents.onLeft("key", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            e.StopPropagation();
            if (mV.fieldsOn)
                startCapture();
        });
        mEvents.onLeft("keyClear", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            e.StopPropagation();
            mKey   = KEY_NONE;
            mMask  = MASK_NONE;
            mMouse = CLICK_NONE;
            stopCapture();
            showShortcut();
            markDirty();
        });
        mEvents.onLeft("controller", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            // applied at once, kept by the viewer (never in the asset, so no Save: classic's)
            const S32 chosen = std::atoi(e.GetParameter<Rml::String>("value", mV.controller).c_str());
            if (mV.fieldsOn && chosen != LLGestureMgr::instance().getControllerButton(mItem))
                LLGestureMgr::instance().setControllerButton(mItem, chosen);
        });
        mEvents.onLeft("animStart", [this](Rml::Event&, const ssparts::EvArgs&) { setAnimStop(false); });
        mEvents.onLeft("animStop", [this](Rml::Event&, const ssparts::EvArgs&) { setAnimStop(true); });
        mEvents.onLeft("anim", [this](Rml::Event& e, const ssparts::EvArgs&) { setAnim(e.GetParameter<Rml::String>("value", mV.selAnim)); });
        mEvents.onLeft("sound", [this](Rml::Event& e, const ssparts::EvArgs&) { setSound(e.GetParameter<Rml::String>("value", mV.selSound)); });
        mEvents.onLeft("waitTime", [this](Rml::Event&, const ssparts::EvArgs&) { setWaitMode(sspreview::WaitMode::Time); });
        mEvents.onLeft("waitAnims", [this](Rml::Event&, const ssparts::EvArgs&) { setWaitMode(sspreview::WaitMode::Anims); });
        mEvents.onLeft("waitKey", [this](Rml::Event&, const ssparts::EvArgs&) { setWaitKey(); });
        mEvents.onLeft("active", [this](Rml::Event&, const ssparts::EvArgs&) { toggleActive(); });
        mEvents.onLeft("preview", [this](Rml::Event&, const ssparts::EvArgs&) { preview(); });
        mEvents.onLeft("save", [this](Rml::Event&, const ssparts::EvArgs&) { save(); });
        mEvents.on("descDone", [](Rml::Event&, const ssparts::EvArgs&) {}); // (a gesture's description is saved with it: Save)
    }

    static bool inside(Rml::Element* e, const char* id)
    {
        for (; e; e = e->GetParentNode())
            if (e->GetId() == id)
                return true;
        return false;
    }

    // The fields typed into (two-way): each change is an edit of the gesture (classic's keystroke commits).
    void noticeTyping()
    {
        if (mAsset != Asset::Loaded)
            return;
        const std::string t = sspreview::cutBytes(mV.trigger, sspreview::kTriggerMaxBytes);
        if (t != mV.trigger)
            set(mV.trigger, t, "trigger");
        const std::string r = sspreview::cutBytes(mV.replace, sspreview::kReplaceMaxBytes);
        if (r != mV.replace)
            set(mV.replace, r, "replace");
        if (mV.trigger != mSeenTrigger || mV.replace != mSeenReplace || mV.desc != mSeenDesc)
        {
            mSeenTrigger = mV.trigger;
            mSeenReplace = mV.replace;
            if (mV.desc != mSeenDesc && focused("pvdesc"))
            {
                mDescEdited = true;
                markDirty();
            }
            mSeenDesc = mV.desc;
            if (focused("gtrigger") || focused("greplace"))
                markDirty();
            showState();
        }
        LLGestureStep* s = selected();
        if (s && s->getType() == STEP_CHAT)
        {
            const std::string c = sspreview::cutBytes(mV.selChat, sspreview::kChatMaxBytes);
            LLGestureStepChat* chat = static_cast<LLGestureStepChat*>(s);
            if (c != chat->mChatText && focused("gchat"))
            {
                chat->mChatText = c;
                chat->mFlags    = 0x0;
                markDirty();
                changedSteps(false);
            }
        }
        if (s && s->getType() == STEP_WAIT && focused("gwait") && mV.waitSecs != mSeenSecs)
        {
            mSeenSecs = mV.waitSecs;
            // LLPreviewGesture::onCommitWaitTime: typing a time makes it a timed wait
            LLGestureStepWait* w = static_cast<LLGestureStepWait*>(s);
            w->mWaitSeconds      = sspreview::waitSeconds(mV.waitSecs);
            w->mFlags            = sspreview::withMode(w->mFlags, sspreview::WaitMode::Time);
            markDirty();
            changedSteps(false);
        }
    }

    // ---- the steps ----
    LLGestureStep* selected() const { return mSel >= 0 && mSel < int(mSteps.size()) ? mSteps[size_t(mSel)].get() : nullptr; }
    void select(int index)
    {
        closeMenu();
        if (index == mSel || index < 0 || index >= int(mSteps.size()))
            return;
        mSel = index;
        changedSteps();
    }
    void addStep(std::unique_ptr<LLGestureStep> step)
    {
        mSteps.push_back(std::move(step));
        mSel = int(mSteps.size()) - 1; // (classic selects the new step)
        markDirty();
        changedSteps();
        mFitFrames = 3;
    }
    void addKind(int kind)
    {
        if (!mV.stepsOn)
            return;
        switch (kind)
        {
        case 0: addStep(std::make_unique<LLGestureStepAnimation>()); break;
        case 1: addStep(std::make_unique<LLGestureStepSound>()); break;
        case 2: addStep(std::make_unique<LLGestureStepChat>()); break;
        case 3: addStep(std::make_unique<LLGestureStepWait>()); break;
        default: break;
        }
    }
    void removeStep(int index)
    {
        if (!mV.stepsOn || index < 0 || index >= int(mSteps.size()))
            return;
        mSteps.erase(mSteps.begin() + index);
        if (mSel >= int(mSteps.size()))
            mSel = int(mSteps.size()) - 1;
        markDirty();
        changedSteps();
        mFitFrames = 3;
    }
    void moveSelected(int to)
    {
        if (!mV.stepsOn || to < 0 || !sspreview::moveItem(mSteps, mSel, to))
            return;
        mSel = to;
        markDirty();
        changedSteps();
    }
    void setAnimStop(bool stop)
    {
        LLGestureStep* s = selected();
        if (!mV.stepsOn || !s || s->getType() != STEP_ANIMATION)
            return;
        LLGestureStepAnimation* a = static_cast<LLGestureStepAnimation*>(s);
        const U32 flags = stop ? (a->mFlags | ANIM_FLAG_STOP) : (a->mFlags & ~ANIM_FLAG_STOP);
        if (flags == a->mFlags)
            return;
        a->mFlags = flags;
        markDirty();
        changedSteps();
    }
    // LLPreviewGesture::onCommitAnimation: None clears it; else the list's name and id
    void setAnim(const std::string& value)
    {
        LLGestureStep* s = selected();
        if (!mV.stepsOn || !s || s->getType() != STEP_ANIMATION)
            return;
        LLGestureStepAnimation* a = static_cast<LLGestureStepAnimation*>(s);
        if (value == (a->mAnimAssetID.isNull() ? std::string() : a->mAnimAssetID.asString()))
            return; // (the list showing the step's own: not a choice)
        const Opt* o = optFor(mV.animOpts, value);
        if (!o || o->value.empty())
        {
            a->mAnimName.clear();
            a->mAnimAssetID.setNull();
        }
        else
        {
            a->mAnimName    = o->label;
            a->mAnimAssetID = LLUUID(o->value);
        }
        markDirty();
        changedSteps();
    }
    // LLPreviewGesture::onCommitSound
    void setSound(const std::string& value)
    {
        LLGestureStep* s = selected();
        if (!mV.stepsOn || !s || s->getType() != STEP_SOUND)
            return;
        LLGestureStepSound* snd = static_cast<LLGestureStepSound*>(s);
        if (value == (snd->mSoundAssetID.isNull() ? std::string() : snd->mSoundAssetID.asString()))
            return; // (the list showing the step's own: not a choice)
        const Opt*          o   = optFor(mV.soundOpts, value);
        snd->mSoundName         = o && !o->value.empty() ? o->label : std::string();
        snd->mSoundAssetID      = o && !o->value.empty() ? LLUUID(o->value) : LLUUID::null;
        snd->mFlags             = 0x0;
        markDirty();
        changedSteps();
    }
    void setWaitMode(sspreview::WaitMode m)
    {
        LLGestureStep* s = selected();
        if (!mV.stepsOn || !s || s->getType() != STEP_WAIT)
            return;
        LLGestureStepWait* w = static_cast<LLGestureStepWait*>(s);
        w->mFlags            = sspreview::withMode(w->mFlags, m);
        markDirty();
        changedSteps();
    }
    void setWaitKey()
    {
        LLGestureStep* s = selected();
        if (!mV.stepsOn || !s || s->getType() != STEP_WAIT)
            return;
        LLGestureStepWait* w = static_cast<LLGestureStepWait*>(s);
        w->mFlags            = sspreview::withKey(w->mFlags, !(w->mFlags & WAIT_FLAG_KEY_RELEASE));
        markDirty();
        changedSteps();
    }
    using Opt = sspreview::Opt;
    static const Opt* optFor(const std::vector<Opt>& opts, const std::string& value)
    {
        for (const Opt& o : opts)
            if (o.value == value)
                return &o;
        return nullptr;
    }

    // The step lists: None, the built-in animations, then your animations (sounds) you may give away
    // (LLPreviewGesture::addAnimations / addSounds: full permissions, by name); the step's own when the list
    // lacks it (one you no longer have).
    void fillLists(LLGestureStep* s)
    {
        std::vector<Opt> opts;
        opts.push_back({ LLTrans::getString("NewUIGestureListNone"), std::string() });
        const bool anim = s && s->getType() == STEP_ANIMATION;
        if (anim)
            for (S32 i = 0; i < gUserAnimStatesCount; ++i)
                opts.push_back({ LLAnimStateLabels::getStateLabel(gUserAnimStates[i].mName), gUserAnimStates[i].mID.asString() });
        LLViewerInventoryCategory::cat_array_t cats;
        LLViewerInventoryItem::item_array_t    items;
        LLIsTypeWithPermissions copyable(anim ? LLAssetType::AT_ANIMATION : LLAssetType::AT_SOUND, PERM_ITEM_UNRESTRICTED, gAgent.getID(),
                                         gAgent.getGroupID());
        gInventory.collectDescendentsIf(gInventory.getRootFolderID(), cats, items, LLInventoryModel::EXCLUDE_TRASH, copyable);
        std::vector<LLViewerInventoryItem*> sorted(items.begin(), items.end());
        std::sort(sorted.begin(), sorted.end(), [](const LLViewerInventoryItem* a, const LLViewerInventoryItem* b)
                  { return LLStringUtil::compareDict(a->getName(), b->getName()) < 0; });
        for (const LLViewerInventoryItem* i : sorted)
            opts.push_back({ i->getName(), i->getAssetUUID().asString() });
        LLUUID      id;
        std::string name;
        if (anim)
        {
            id   = static_cast<LLGestureStepAnimation*>(s)->mAnimAssetID;
            name = static_cast<LLGestureStepAnimation*>(s)->mAnimName;
        }
        else if (s && s->getType() == STEP_SOUND)
        {
            id   = static_cast<LLGestureStepSound*>(s)->mSoundAssetID;
            name = static_cast<LLGestureStepSound*>(s)->mSoundName;
        }
        const std::string value = id.isNull() ? std::string() : id.asString();
        if (!optFor(opts, value))
            opts.push_back({ name.empty() ? value : name, value });
        if (anim)
        {
            set(mV.animOpts, opts, "animOpts");
            set(mV.selAnim, value, "selAnim");
        }
        else
        {
            set(mV.soundOpts, opts, "soundOpts");
            set(mV.selSound, value, "selSound");
        }
    }

    // The list and the selected step's settings, after any change to the steps (`lists`: the step lists too).
    void changedSteps(bool lists = true)
    {
        std::vector<sspreview::GStep> steps;
        for (const auto& p : mSteps)
        {
            sspreview::GStep g;
            switch (p->getType())
            {
            case STEP_ANIMATION:
            {
                const auto* a = static_cast<const LLGestureStepAnimation*>(p.get());
                g.kind        = sspreview::StepKind::Animation;
                g.stop        = a->mFlags & ANIM_FLAG_STOP;
                g.name        = a->mAnimName;
                break;
            }
            case STEP_SOUND:
                g.kind = sspreview::StepKind::Sound;
                g.name = static_cast<const LLGestureStepSound*>(p.get())->mSoundName;
                break;
            case STEP_CHAT:
                g.kind = sspreview::StepKind::Chat;
                g.text = static_cast<const LLGestureStepChat*>(p.get())->mChatText;
                break;
            case STEP_WAIT:
            {
                const auto* w = static_cast<const LLGestureStepWait*>(p.get());
                g.kind        = sspreview::StepKind::Wait;
                g.seconds     = w->mWaitSeconds;
                g.flags       = w->mFlags;
                break;
            }
            default: break;
            }
            steps.push_back(g);
        }
        const std::vector<sspreview::Block> blocks = sspreview::layout(steps);
        std::vector<sspreview::StepBlock>   out;
        for (const sspreview::Block& b : blocks)
        {
            sspreview::StepBlock sb;
            sb.wait  = b.wait;
            sb.index = b.index;
            sb.sel   = b.wait && b.index == mSel;
            if (b.wait)
                sb.text = sspreview::waitText(steps[size_t(b.index)], mWords);
            else
                sb.at = sspreview::startText(b, mWords);
            for (int i : b.steps)
                sb.rows.push_back({ i, int(steps[size_t(i)].kind), sspreview::stepKey(steps[size_t(i)], mWords),
                                    sspreview::stepValue(steps[size_t(i)], mWords), i == mSel });
            out.push_back(sb);
        }
        set(mV.blocks, out, "blocks");
        set(mV.caption, mSteps.empty() ? std::string() : sspreview::stepsCaption(int(steps.size()), sspreview::groupCount(blocks), mWords),
            "caption");
        // the selected step's settings
        LLGestureStep* s    = selected();
        const int      kind = s ? int(s->getType()) : -1;
        set(mV.selKind, kind, "selKind");
        if (s && s->getType() == STEP_ANIMATION)
        {
            set(mV.selStop, bool(static_cast<LLGestureStepAnimation*>(s)->mFlags & ANIM_FLAG_STOP), "selStop");
            if (lists)
                fillLists(s);
        }
        else if (s && s->getType() == STEP_SOUND && lists)
            fillLists(s);
        else if (s && s->getType() == STEP_CHAT && !focused("gchat"))
            set(mV.selChat, static_cast<LLGestureStepChat*>(s)->mChatText, "selChat");
        else if (s && s->getType() == STEP_WAIT)
        {
            const auto* w = static_cast<LLGestureStepWait*>(s);
            set(mV.waitMode, int(sspreview::waitMode(w->mFlags)), "waitMode");
            set(mV.waitKey, bool(w->mFlags & WAIT_FLAG_KEY_RELEASE), "waitKey");
            if (!focused("gwait"))
            {
                set(mV.waitSecs, sspreview::seconds1(w->mWaitSeconds), "waitSecs");
                mSeenSecs = mV.waitSecs;
            }
        }
        showState();
        mFitFrames = 3;
    }

    // ---- the menus ----
    // Add a step's menu, the window's context menu (decision 26): over the slot, in line with its middle, with the
    // kinds' icons.
    void openAddMenu()
    {
        Rml::Element* add = doc ? doc->GetElementById("gadd") : nullptr;
        if (!add)
            return;
        const float r  = ratio();
        const float ax = (add->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / r, ay = (add->GetAbsoluteTop() - doc->GetAbsoluteTop()) / r;
        std::vector<ssparts::MenuRow> rows;
        for (const sspreview::MenuRow& a : mAddRows)
        {
            ssparts::MenuRow m;
            m.label = a.label;
            m.icon  = a.kind == 1 ? "gic snd" : a.kind == 2 ? "gic chat" : a.kind == 3 ? "gic wait" : "gic";
            rows.push_back(std::move(m));
        }
        const float h = ssparts::menuHeight(rows);
        showMenu(std::move(rows), ax + add->GetClientWidth() / r / 2.f - ssparts::kMenuWidthDp / 2.f, std::max(0.f, ay - h - 4.f),
                 [this](int row) { if (row >= 0 && size_t(row) < mAddRows.size()) addKind(mAddRows[size_t(row)].kind); });
        set(mV.addMenu, true, "addMenu");
    }
    // A step's menu at the press (x, y in the body, dp): Move up, Move down, Remove.
    void openStepMenu(float x, float y)
    {
        if (!mV.stepsOn)
            return;
        Rml::Element* body = doc ? doc->GetElementById("pvbody") : nullptr;
        if (body)
        {
            x += (body->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / ratio();
            y += (body->GetAbsoluteTop() - doc->GetAbsoluteTop()) / ratio();
        }
        const int n = int(mSteps.size());
        std::vector<ssparts::MenuRow> rows(3);
        rows[0].label = LLTrans::getString("NewUIGestureMoveUp");
        rows[0].off   = sspreview::upFrom(mSel) < 0;
        rows[1].label = LLTrans::getString("NewUIGestureMoveDown");
        rows[1].off   = sspreview::downFrom(mSel, n) < 0;
        rows[2].label = mV.g.remove;
        rows[2].bad   = true;
        showMenu(std::move(rows), x, y + 2.f, [this](int row) { stepMenuRow(row); });
        set(mV.addMenu, false, "addMenu");
    }
    void stepMenuRow(int row)
    {
        if (row == 0)
            moveSelected(sspreview::upFrom(mSel));
        else if (row == 1)
            moveSelected(sspreview::downFrom(mSel, int(mSteps.size())));
        else if (row == 2)
            removeStep(mSel);
        showState();
        mFitFrames = 3;
    }

    // ---- the shortcut: press the keys ----
    void startCapture()
    {
        set(mV.capturing, true, "capturing");
        if (doc)
            doc->Focus(); // (Space and Enter come here rather than pressing a control)
    }
    void stopCapture() { set(mV.capturing, false, "capturing"); }
    bool captureKey(KEY key, MASK mask)
    {
        sspreview::KeyFacts k;
        k.modifier = key == KEY_SHIFT || key == KEY_CONTROL || key == KEY_ALT;
        k.escape   = key == KEY_ESCAPE;
        k.f10      = key == KEY_F10;
        // the classic key list: printable ASCII, and every key with a name of its own
        k.allowed = key < KEY_NONE && ((key >= ' ' && key <= '~') || LLKeyboard::stringFromKey(key, false) != std::string(1, char(key)));
        switch (sspreview::capture(k, mask))
        {
        case sspreview::Capture::Wait: return true;
        case sspreview::Capture::Cancel: stopCapture(); return true;
        case sspreview::Capture::Refuse: return true; // (the field keeps waiting)
        case sspreview::Capture::Accept: break;
        }
        mKey   = key;
        mMask  = sspreview::keptMask(mask);
        mMouse = CLICK_NONE;
        stopCapture();
        showShortcut();
        markDirty();
        return true;
    }
    void showShortcut()
    {
        std::string name;
        if (mMouse != CLICK_NONE)
            name = LLKeyboard::stringFromMouse(mMouse);
        else if (mKey != KEY_NONE)
            name = LLKeyboard::stringFromKey(mKey);
        set(mV.keys, sspreview::keycaps(name, mMask, LLTrans::getString("KBCtrl"), LLTrans::getString("KBShift")), "keys");
    }

    // ---- the footer ----
    void toggleActive()
    {
        if (!mV.activeOn)
            return;
        // LLPreviewGesture::onCommitActive
        if (!LLGestureMgr::instance().isGestureActive(mItem))
            LLGestureMgr::instance().activateGesture(mItem);
        else
            LLGestureMgr::instance().deactivateGesture(mItem);
        if (LLViewerInventoryItem* i = gInventory.getItem(mItem))
        {
            gInventory.updateItem(i); // (the inventory's "(active)" mark)
            gInventory.notifyObservers();
        }
        refresh();
    }
    void preview()
    {
        // LLPreviewGesture::onClickPreview: a temporary gesture played, deleted when done; Stop stops it
        if (!mPreview)
        {
            if (!mV.previewOn)
                return;
            mPreview                = createGesture();
            mPreview->mDoneCallback = &GestureWindow::previewDone;
            mPreview->mCallbackData = this;
            LLGestureMgr::instance().playGesture(mPreview);
        }
        else
            LLGestureMgr::instance().stopGesture(mPreview); // (previewDone follows)
        showState();
    }
    static void previewDone(LLMultiGesture* gesture, void* data)
    {
        GestureWindow* w = static_cast<GestureWindow*>(data);
        if (!w || w->mPreview != gesture)
            return;
        delete w->mPreview;
        w->mPreview = nullptr;
        if (!w->mClosed)
            w->showState();
    }
    void stopPreview()
    {
        if (mPreview)
            LLGestureMgr::instance().stopGesture(mPreview);
    }

    // LLPreviewGesture::saveIfNeeded, its permission and size rules and its two paths
    void save()
    {
        if (!gAssetStorage)
        {
            LL_WARNS("RmlUi") << "Can't save gesture, no asset storage system." << LL_ENDL;
            return;
        }
        if (!mDirty || !mV.saveOn || mSaving)
            return;
        std::unique_ptr<LLMultiGesture> gesture(createGesture());
        const S32               maxSize = gesture->getMaxSerialSize();
        std::unique_ptr<char[]> owner(new char[maxSize]);
        char*                   buffer = owner.get();
        LLDataPackerAsciiBuffer dp(buffer, maxSize);
        const bool              ok = gesture->serialize(dp);
        if (dp.getCurrentSize() > 1000)
        {
            LLNotificationsUtil::add("GestureSaveFailedTooManySteps");
            return;
        }
        if (!ok)
        {
            LLNotificationsUtil::add("GestureSaveFailedTryAgain");
            return;
        }
        // a mouse side button shortcut (#1189) is not in the gesture: the viewer keeps it
        if (mObject.isNull())
            LLGestureMgr::instance().setMouseTrigger(mItem, mMouse, mMask);
        commitDescription(mV.desc); // (LLPreview::onCommit)
        LLViewerInventoryItem* i = const_cast<LLViewerInventoryItem*>(item());
        LLAssetID              assetId;
        bool                   delayed = false, legacyPending = false;
        if (i)
        {
            const LLViewerRegion* region = gAgent.getRegion();
            if (!region)
            {
                LL_WARNS("RmlUi") << "Not connected to a region, cannot save gesture." << LL_ENDL;
                return;
            }
            const std::string agentUrl = region->getCapability("UpdateGestureAgentInventory");
            const std::string taskUrl  = region->getCapability("UpdateGestureTaskInventory");
            if (!agentUrl.empty() && !taskUrl.empty())
            {
                std::string                  url;
                LLResourceUploadInfo::ptr_t info;
                if (mObject.isNull())
                {
                    info = std::make_shared<LLBufferedAssetUploadInfo>(mItem, LLAssetType::AT_GESTURE, buffer,
                                                                       [](LLUUID itemId, LLUUID newAssetId, LLUUID, LLSD)
                                                                       { gestureUploaded(itemId, newAssetId); },
                                                                       nullptr);
                    url  = agentUrl;
                }
                else
                {
                    info = std::make_shared<LLBufferedAssetUploadInfo>(mObject, mItem, LLAssetType::AT_GESTURE, buffer, nullptr, nullptr);
                    url  = taskUrl;
                }
                if (!LLViewerAssetUpload::CheckAdmission(LLViewerAssetUpload::EnqueueInventoryUpload(url, info)))
                    return;
                delayed = true; // (the editor stays usable meanwhile, as classic's)
            }
            else
            {
                // every save gets a new asset id
                LLTransactionID tid;
                tid.generate();
                assetId = tid.makeAssetID(gAgent.getSecureSessionID());
                LLFileSystem file(assetId, LLAssetType::AT_GESTURE, LLFileSystem::APPEND);
                file.write((U8*)buffer, dp.getCurrentSize());
                std::unique_ptr<GestureSaveInfo> si(new GestureSaveInfo{ mItem, mObject, mV.desc, tid });
                const auto admission = gAssetStorage->tryStoreAssetData(tid, LLAssetType::AT_GESTURE, &GestureWindow::legacyStored, si.get(),
                                                                        false, false, false, false, LL_ASSET_STORAGE_TIMEOUT,
                                                                        sizeof(GestureSaveInfo) + si->desc.capacity() + 1);
                if (!LLViewerAssetUpload::CheckAdmission(admission))
                    return;
                si.release();
                legacyPending = true;
                mSaving       = true;
            }
        }
        // an active gesture: the manager's copy replaced (it owns this one now)
        if (!delayed && LLGestureMgr::instance().isGestureActive(mItem))
        {
            LLGestureMgr::instance().replaceGesture(mItem, gesture.release(), assetId);
            gInventory.notifyObservers(); // (replaceGesture may deactivate others)
        }
        if (!legacyPending)
        {
            mDirty      = false;
            mDescEdited = false;
            showDirty();
            if (mCloseAfterSave && !mSaving)
                SSNewUIWindows::instance().close(this);
        }
        refresh();
    }
    // LLPreviewGesture::finishInventoryUpload: the active gesture takes the new asset; the window refreshes
    static void gestureUploaded(LLUUID itemId, LLUUID newAssetId)
    {
        if (LLGestureMgr::instance().isGestureActive(itemId))
        {
            LLGestureMgr::instance().replaceGesture(itemId, newAssetId);
            gInventory.notifyObservers();
        }
        if (GestureWindow* w = findGesture(itemId))
            w->saved();
    }
    // LLPreviewGesture::onSaveComplete
    static void legacyStored(const LLUUID& asset, void* data, S32 status, LLExtStat)
    {
        std::unique_ptr<GestureSaveInfo> si(static_cast<GestureSaveInfo*>(data));
        bool                             admitted = true;
        if (si && status == 0)
        {
            if (si->object.isNull())
            {
                if (LLViewerInventoryItem* i = gInventory.getItem(si->item))
                {
                    LLPointer<LLViewerInventoryItem> next = new LLViewerInventoryItem(i);
                    next->setDescription(si->desc);
                    next->setTransactionID(si->tid);
                    next->setAssetUUID(asset);
                    admitted = inventory_operation_admitted(next->updateServer(false));
                    if (admitted)
                    {
                        gInventory.updateItem(next);
                        gInventory.notifyObservers();
                    }
                }
                else
                    LL_WARNS("RmlUi") << "Inventory item for gesture " << si->item << " is no longer in agent inventory." << LL_ENDL;
            }
            else
            {
                LLViewerObject*        o = gObjectList.findObject(si->object);
                LLViewerInventoryItem* i = o ? dynamic_cast<LLViewerInventoryItem*>(o->getInventoryObject(si->item)) : nullptr;
                if (o && i)
                {
                    i->setDescription(si->desc);
                    i->setAssetUUID(asset);
                    i->setTransactionID(si->tid);
                    o->updateInventory(i, TASK_INVENTORY_ITEM_KEY, false);
                }
                else
                    LLNotificationsUtil::add("GestureSaveFailedObjectNotFound");
            }
            if (GestureWindow* w = findGesture(si->item))
                w->legacySaved(admitted);
            return;
        }
        LL_WARNS("RmlUi") << "Problem saving gesture: " << status << LL_ENDL;
        LLSD args;
        args["REASON"] = std::string(LLAssetStorage::getErrorString(status));
        LLNotificationsUtil::add("GestureSaveFailedReason", args);
        if (GestureWindow* w = si ? findGesture(si->item) : nullptr)
            w->legacySaved(false);
    }

    void answered(S32 option)
    {
        const sspreview::AfterAnswer a = sspreview::after(option);
        if (a.save)
        {
            stopPreview();
            mCloseAfterSave = true;
            save();
            if (mDirty && !mSaving)
                mCloseAfterSave = false; // (refused: it stays open with its changes, and a later Save keeps it open)
            return; // (it closes once saved)
        }
        if (a.close)
        {
            stopPreview();
            mDirty = false; // (No: the changes go)
            SSNewUIWindows::instance().close(this);
        }
        else
            LLAppViewer::instance()->abortQuit(); // (Cancel: a quit that asked did not mean it)
    }

    // ---- what shows ----
    void markDirty()
    {
        if (mAsset != Asset::Loaded)
            return;
        mDirty = true;
        showDirty();
        showState();
    }
    void showDirty() { setHeadStatus(mDirty ? LLTrans::getString("NewUIGestureEdited") : std::string()); }
    void showState()
    {
        const LLViewerInventoryItem* i = item();
        sspreview::EditFacts         f;
        f.complete   = i && i->isFinished() && mAsset == Asset::Loaded && !mSaving;
        f.previewing = mPreview != nullptr;
        f.modifiable = i && canModify();
        f.dirty      = mDirty;
        f.steps      = int(mSteps.size());
        f.trigger    = !mV.trigger.empty();
        f.replace    = !mV.replace.empty();
        const sspreview::EditState st = sspreview::editState(f);
        set(mV.fieldsOn, st.fields, "fieldsOn");
        set(mV.stepsOn, st.steps, "stepsOn");
        set(mV.replaceOn, st.replace, "replaceOn");
        set(mV.saveOn, st.save, "saveOn");
        set(mV.previewOn, st.preview, "previewOn");
        set(mV.activeOn, st.active, "activeOn");
        set(mV.previewing, mPreview != nullptr, "previewing");
        set(mV.loading, mAsset == Asset::Unloaded || mAsset == Asset::Loading, "loading");
        if (!st.fields && mV.capturing)
            stopCapture();
    }
    void refresh()
    {
        setTitleFromItem(LLTrans::getString("NewUIGestureTitle").c_str());
        set(mV.active, LLGestureMgr::instance().isGestureActive(mItem), "isActive");
        showState();
        // the description: from the item until it is typed in (then it is an edit, saved with the gesture)
        const LLViewerInventoryItem* i = item();
        const bool edit = i && canModify() && mV.fieldsOn;
        if (edit != mV.descEdit)
        {
            set(mV.descEdit, edit, "descEdit");
            mFitFrames = 3;
        }
        if (i && !mDescEdited && !focused("pvdesc") && i->getDescription() != mV.desc)
        {
            set(mV.desc, i->getDescription(), "desc");
            mSeenDesc = mV.desc;
        }
        showState();
    }

    // The window at its content's height (the steps' whole list and the footer), up to its usual height: past
    // that the steps scroll.
    void fitGesture()
    {
        Rml::Element* steps = doc ? doc->GetElementById("gsteps") : nullptr;
        Rml::Element* add   = doc ? doc->GetElementById("gadd") : nullptr;
        Rml::Element* foot  = nullptr;
        if (doc)
        {
            Rml::ElementList f;
            doc->GetElementsByClassName(f, "wfoot");
            foot = f.empty() ? nullptr : f.front();
        }
        if (!steps || !add || !foot)
            return;
        // (to Add a step's bottom, the list scrolled back, its 10 dp under it, and the footer)
        const float content =
            (add->GetAbsoluteTop() + add->GetOffsetHeight() + steps->GetScrollTop() - doc->GetAbsoluteTop() + foot->GetOffsetHeight()) / ratio() + 10.f;
        fitTo(content, sspreview::kGestureMinH, sspreview::kGestureH, 2.f);
    }

    sspreview::GestureView                      mV;

    std::vector<sspreview::MenuRow> mAddRows; // Add a step's kinds (its menu, decision 26)
    sspreview::GestureWords                     mWords;
    std::vector<std::unique_ptr<LLGestureStep>> mSteps;
    int                                         mSel = -1;
    Asset                                       mAsset = Asset::Unloaded;
    bool                                        mFetchAsked = false, mDirty = false, mCloseAfterSave = false, mSaving = false;
    bool                                        mDescEdited = false; // the description typed in (saved with the gesture)
    LLMultiGesture*                             mPreview = nullptr;
    KEY                                         mKey   = KEY_NONE;
    MASK                                        mMask  = MASK_NONE;
    EMouseClickType                             mMouse = CLICK_NONE;
    std::string                                 mSeenTrigger, mSeenReplace, mSeenDesc, mSeenSecs;
    // a step dragged by its row
    int                         mDrag = -1;
    bool                        mDragMoved = false;
    float                       mDragY0    = -1.f; // the press, dp from the window's top
    std::vector<float>          mDragMids;
    std::vector<LLGestureStep*> mDragOrder;
};

GestureWindow* findGesture(const LLUUID& item)
{
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (w && w->kind == kGestureKind)
            if (GestureWindow* g = dynamic_cast<GestureWindow*>(w))
                if (g->itemId() == item)
                    return g;
    return nullptr;
}

PreviewWindow* findPreview(const LLUUID& item)
{
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (w && floaterForKind(w->kind))
            if (PreviewWindow* p = dynamic_cast<PreviewWindow*>(w))
                if (p->itemId() == item)
                    return p;
    return nullptr;
}

// Opens (or toggles) the preview; run from the idle loop, never inside a click (ssNewUIShowPreview).
void showPreviewNow(const std::string& floater, const LLUUID& item, const LLUUID& object, const std::string& action, bool toggle)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    const char*     kind    = kindForFloater(floater);
    if (!kind || !windows.active() || !LLFloaterReg::canShowInstance(floater, LLSD(item)))
        return;
    PreviewWindow* open = findPreview(item);
    if (toggle && open && windows.activeWindow() == open && !open->mMinimised)
    {
        if (open->closeRequested())
            windows.close(open);
        return;
    }
    SSNewUIWindow* w = open ? windows.open(open->kind, open->arg, false) : windows.open(kind, argFor(item, object), true);
    if (PreviewWindow* p = dynamic_cast<PreviewWindow*>(w); p && !action.empty())
        p->runAction(action);
}
} // namespace

bool ssNewUIIsPreviewKind(const std::string& kind) { return floaterForKind(kind) != nullptr; }

bool ssNewUIShowPreview(const std::string& floater, const LLUUID& item, const LLUUID& object, const std::string& action, bool toggle)
{
    const char* kind = kindForFloater(floater);
    if (!kind || !ssroute::opensNative(kind, SSNewUIWindows::instance().routeState()))
        return false; // the classic preview, as before (or inside the bypass: the classic row)
    if (item.isNull() || !LLFloaterReg::canShowInstance(floater, LLSD(item)))
        return true; // refused as the classic one would be: nothing opens
    // Opened at the next idle: a preview is asked for from inside RmlUi clicks (the native Inventory's rows and
    // menus), and a window opened there changes documents while the click's own data event still runs (the
    // profile's crash, 36b815a5ff).
    doOnIdleOneTime([floater, item, object, action, toggle]() { showPreviewNow(floater, item, object, action, toggle); });
    return true;
}

void ssNewUIHidePreview(const LLUUID& item, bool noSaving)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (item.isNull() || !windows.active())
        return;
    if (PreviewWindow* p = findPreview(item))
    {
        p->mForceClose = noSaving;
        if (noSaving || p->closeRequested())
            windows.close(p);
    }
}

void ssNewUIOpenClassicPreview(SSNewUIWindow* w)
{
    PreviewWindow* p = dynamic_cast<PreviewWindow*>(w);
    if (!p || !p->closeRequested()) // (unsaved changes ask first)
        return;
    const std::string floater = floaterForKind(p->kind) ? floaterForKind(p->kind) : "";
    const LLUUID      item = p->itemId(), object = p->objectId();
    if (floater.empty() || !LLFloaterReg::canShowInstance(floater, LLSD(item)))
        return;
    SSNewUIWindows::instance().close(p);
    SSNewUIClassicProfile classic; // (the routing table's bypass: the classic floater itself opens)
    if (p->kind == kGestureKind)
    {
        LLPreviewGesture::show(item, object); // (with its fetches and refresh)
        return;
    }
    if (LLPreview* preview = LLFloaterReg::showTypedInstance<LLPreview>(floater, LLSD(item), TAKE_FOCUS_YES); preview && object.notNull())
        preview->setObjectID(object);
}

void ssNewUIRegisterPreviews(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind    = kAnimKind;
    k.title   = "Animation";
    k.place   = { 64.f, 88.f, sspreview::kAnimW, 200.f }; // (its height follows its content)
    k.minW    = 300.f;
    k.minH    = sspreview::kAnimMinH;
    k.multi   = true;  // one per item
    k.restore = false; // not reopened at login (as the classic previews)
    k.make    = [](const std::string& arg) -> std::unique_ptr<SSNewUIWindow>
    {
        LLUUID item, object;
        parseArg(arg, item, object);
        return std::make_unique<AnimWindow>(item, object);
    };
    windows.registerKind(k);

    k.kind  = kSoundKind;
    k.title = "Sound";
    k.place = { 64.f, 88.f, sspreview::kSoundW, 240.f };
    k.minW  = 320.f;
    k.minH  = sspreview::kSoundMinH;
    k.make  = [](const std::string& arg) -> std::unique_ptr<SSNewUIWindow>
    {
        LLUUID item, object;
        parseArg(arg, item, object);
        return std::make_unique<SoundWindow>(item, object);
    };
    windows.registerKind(k);

    k.kind  = kGestureKind;
    k.title = "Gesture";
    k.place = { 64.f, 64.f, sspreview::kGestureW, sspreview::kGestureH };
    k.minW  = sspreview::kGestureMinW;
    k.minH  = sspreview::kGestureMinH;
    k.make  = [](const std::string& arg) -> std::unique_ptr<SSNewUIWindow>
    {
        LLUUID item, object;
        parseArg(arg, item, object);
        return std::make_unique<GestureWindow>(item, object);
    };
    windows.registerKind(k);
}

bool ssNewUIGesturePickSideButton(EMouseClickType button, MASK mask, bool down)
{
    if (!SSNewUIWindows::instance().active())
        return false;
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (w && w->kind == kGestureKind)
            if (GestureWindow* g = dynamic_cast<GestureWindow*>(w); g && g->pickSideButton(button, mask, down))
                return true;
    return false;
}
