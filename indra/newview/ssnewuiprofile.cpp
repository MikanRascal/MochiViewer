// #703 The native Profile panel (board 9b, decision 7): one panel per person on the window framework
// (ssnewuiwindow.h: floating by default, docks, tabs with other panels), routed from both classic profile
// floaters (ssnewuiwindowroute.h). What it shows and offers is ssnewuiprofilepage.h (ssprofile, host-tested);
// the document is SSNewUIProfileDocs::kProfileRml, its model ssnewuiprofileview.h.
//
// Data: the classic profile's own paths, never a new one. Reading: LLAvatarPropertiesProcessor (the
// AgentProfile capability: sendAvatarPropertiesRequest; the UDP request only for the interests and
// languages its AvatarInterestsReply carries, as the legacy profile asks; sendPickInfoRequest per pick).
// Saving your page: LLPanelProfileTab::saveAgentProfileField (the classic save's PUT, one field a request:
// sl_about_text, fl_about_text, allow_publish, hide_age, notes), sendInterestsInfoUpdate (interests and
// languages), the classic picture paths (LLProfileImagePicker uploads through UploadAgentProfileImage; the
// classic texture picker; sl_image_id / fl_image_id).
//
// RLVa as the classic profile: it shows the person (the classic profile hides nothing under @shownames;
// the ways in that check it, the person card and menus, do not offer Profile for a hidden name), Show on
// map greys under @showworldmap, the actions run and grey as the person card's (SSNewUIPerson::run /
// allowed, the contacts list's rule). An open native profile counts as an open profile for RLVa
// (LLAvatarActions::profileVisible -> ssNewUIProfileOpen).
#include "llviewerprecompiledheaders.h"

#include "ssnewuiwindow.h"
#include "ssnewuifieldfocus.h" // leaving a field as a click elsewhere does
#include "ssnewuiwindowkinds.h"
#include "ssnewuiprofiledocs.h"
#include "ssnewuiprofilepage.h"
#include "ssnewuiprofileview.h"
#include "ssnewuiperson.h"
#include "ssnewuipersoncard.h" // ssperson::initials
#include "ssnewuiavatar.h"
#include "ssnewuiavatarnames.h"
#include "ssnewuichatmarkup.h"
#include "ssnewuichatcards.h"
#include "ssnewuichatpopup.h"
#include "llchat.h"
#include "ssrmluiatlas.h"

#include "llagent.h"
#include "llavataractions.h"
#include "llavatariconctrl.h"
#include "llavatarnamecache.h"
#include "llavatarpropertiesprocessor.h"
#include "llcallingcard.h"
#include "llcallbacklist.h"
#include "lltrans.h"
#include "llclipboard.h"
#include "llfloaterreg.h"
#include "llfloaterworldmap.h"
#include "llgroupactions.h"
#include "llnotificationsutil.h"
#include "llpanelavatar.h"
#include "llprofileimagepicker.h"
#include "lltexturectrl.h"
#include "lltimer.h"
#include "lluictrlfactory.h"
#include "llurlaction.h"
#include "ssnewuitextselect.h"
#include "llviewertexture.h"
#include "llviewerwindow.h"
#include "llrootview.h"
#include "rlvactions.h"
#include "rlvhandler.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <algorithm>
#include <memory>
#include <new>

namespace
{
constexpr F64  kRefreshPeriod = 0.25; // names, presence, actions, pictures: 4x a second while open
constexpr char kKind[]        = "profile";
constexpr char kUploadCap[]   = "UploadAgentProfileImage";
constexpr char kProfileCap[]  = "AgentProfile";

enum class Pop
{
    None,
    Copy = 1,
    More = 2,
    Picture = 3, // your second life picture's
    Text = 4,    // a text's (Copy text)
    FlPicture = 5,
    Group = 6    // a group row's (ssprofile::groupMenu)
};

struct GroupEntry
{
    LLUUID      id, insignia;
    std::string name;
    bool        listed = true; // listed in the profile (your own groups: some are not)
};
struct PickEntry
{
    LLUUID      id, snapshot;
    std::string name, sim, desc;
    LLVector3d  pos;
    bool        info = false, asked = false;
    std::string keep; // the picture source last shown (kept while the atlas has it)
};

std::string decorator(const char* kind, const std::string& source)
{
    return source.empty() ? std::string("none") : std::string(kind) + "('" + source + "')";
}

void copyText(const std::string& text)
{
    if (text.empty())
        return;
    const LLWString w = utf8str_to_wstring(text);
    LLClipboard::instance().copyToClipboard(w, 0, static_cast<S32>(w.size()));
}

ssprofile::Date dateOf(const LLDate& d)
{
    ssprofile::Date r;
    if (d.secondsSinceEpoch() != 0.0)
        d.split(&r.y, &r.m, &r.d);
    return r;
}

class ProfileWindow final : public SSNewUIWindow, public LLAvatarPropertiesObserver
{
public:
    explicit ProfileWindow(const LLUUID& who) : mWho(who), mSelf(who == gAgentID)
    {
        for (ssprofile::Tab t : ssprofile::tabs(mSelf, false)) // (a friend's Permissions once the friendship is known: refresh)
            mV.tabs.push_back(ssprofile::tabLabel(t));
        for (const char* w : ssprofile::kWantLabels)
            mV.wantChips.push_back({ w, false });
        for (const char* w : ssprofile::kSkillLabels)
            mV.skillChips.push_back({ w, false });
        mV.page     = mSelf ? 1 : 0;
        mV.bioEmpty = mSelf ? "You have not written about yourself." : "They have not written anything yet.";
        if (LLAvatarPropertiesProcessor* p = LLAvatarPropertiesProcessor::getInstance())
        {
            p->addObserver(mWho, this);
            mObserving = true;
            p->sendAvatarPropertiesRequest(mWho);       // the AgentProfile capability (the classic profile's)
            p->sendAvatarLegacyPropertiesRequest(mWho); // the interests and languages come with its reply
        }
    }
    ~ProfileWindow() override
    {
        mNameAsk.disconnect();
        stopObserving();
    }

    const LLUUID& who() const { return mWho; }

    const char* rml() const override { return SSNewUIProfileDocs::kProfileRml; }
    const char* model() const override { return "profile"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return ssprofile::bind(m, mV, mEvents.dispatcher());
    }

    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        if (mSelBoxesNow || !mV.selBoxes.empty())
            selectionBoxes(); // #1704
        // notes, saved as you type (a moment after the last key)
        if (mV.notes != mNotesSeen)
        {
            mNotesSeen = mV.notes;
            mNotesSaver.typed(now);
        }
        if (mNotesSaver.fire(now))
            saveNotes();
        // your page: what changed (the footer), only when an edit field or a value changed (not every frame)
        if (mSelf && mEditsDirty)
        {
            mEditsDirty = false;
            const std::vector<ssprofile::Field> c = ssprofile::changed(mSaved, current());
            set(mV.footOn, ssprofile::footerShown(c, page()), "footOn");
            set(mV.footText, ssprofile::footerText(c), "footText");
            if (mV.page == 2 && c != mPreviewedFor) // the preview shows what you are writing
            {
                mPreviewedFor = c;
                fillPage();
            }
        }
        updatePartnerCard(now);
        if (now >= mNextRefresh || mRefreshNow)
        {
            mNextRefresh = now + kRefreshPeriod;
            mRefreshNow  = false;
            refresh();
        }
        return false; // (dirty() marks the window changed)
    }
    void mediaChanged() override { mRefreshNow = true; }

    // The partner pointed at: their card as Chat shows a name's (picture, name, a line), under the name,
    // refreshed at 1 Hz while the pointer stays (their picture and profile arrive); gone when it leaves.
    void updatePartnerCard(F64 now)
    {
        if (!doc || !doc->GetContext())
            return;
        const std::string url = ssnewui::avatarHoverLink(doc);
        const auto ref = ssnewui::chatCardRef(url);
        Rml::Element* popup = doc->GetElementById("avatarHoverCard");
        if (ref.kind != ssnewui::ChatCardKind::Avatar)
        {
            if (popup && popup->IsVisible())
            {
                popup->SetProperty("display", "none");
                changed = true;
            }
            mCardUrl.clear();
            return;
        }
        if (url != mCardUrl || now >= mCardNext)
        {
            mCardNext = now + 1.0;
            mCardUrl  = url;
            LLChat chat;
            const auto view = ssnewui::chatCardView(ref, chat, false);
            popup = ssnewui::avatarHoverCard(doc, view.title, view.text, view.pictureSource, view.imageAspect);
            mCardFrames = 2; // placed once its size is known
            changed = true;
        }
        Rml::Element* who = doc->GetElementById("partnerName");
        if (popup && who && popup->IsVisible() && mCardFrames > 0)
        {
            --mCardFrames;
            const float dp = doc->GetContext()->GetDensityIndependentPixelRatio();
            // (the helper puts it 12 dp right of and 16 dp under a pointer: here 4 dp under the name, at its left)
            ssnewui::positionAvatarHoverCard(doc, popup, who->GetAbsoluteLeft() - 12.f * dp,
                                             who->GetAbsoluteTop() + who->GetOffsetHeight() - 12.f * dp);
            changed = true;
        }
    }

    void reveal(const std::string& arg) override
    {
        const ssprofile::Reveal r = ssprofile::reveal(arg);
        if (!r.tabSet)
            return;
        setTab(r.tab);
        if (!r.pick.empty())
            openPick(LLUUID(r.pick));
    }
    bool showing(const std::string& arg) const override
    {
        const ssprofile::Reveal r = ssprofile::reveal(arg);
        return r.tabSet && int(r.tab) == mV.tab;
    }

    // #1704 a press on a text (pev 'bio') drags a selection; Ctrl+C copies it
    bool wantsDrag(Rml::Element* hover) override
    {
        for (Rml::Element* e = hover; e && e != doc; e = e->GetParentNode())
            if (e->IsClassSet("bio"))
                return true;
        return false;
    }
    void dragMove(S32 dx, S32 dy) override
    {
        const float density = SSNewUIWindows::instance().density();
        mSel.move(mSel.pressX() + float(dx) * density, mSel.pressY() - float(dy) * density);
        mSelBoxesNow = true;
    }
    void dragEnd() override
    {
        if (mSel.release() && !mPressUrl.empty())
            LLUrlAction::clickAction(mPressUrl, false); // (classic's link handling: SLurls, the web)
        mPressUrl.clear();
        mSelBoxesNow = true;
    }
    bool onKey(KEY key, MASK mask) override
    {
        if (key == 'C' && mask == MASK_CONTROL && mSel.on())
        {
            copyText(mSel.text());
            return true;
        }
        return false;
    }
    // the selection's boxes, from the last layout (its text gone: none)
    void selectionBoxes()
    {
        std::vector<ssprofile::SelBox> boxes;
        Rml::Element* root = mSel.root();
        if (mSel.on() && root && doc && doc->GetContext())
        {
            std::vector<ssnewui::TextBox> parts;
            mSel.boxes(root->GetParentNode(), doc->GetContext()->GetDensityIndependentPixelRatio(), parts);
            for (const auto& p : parts)
                boxes.push_back({ p.left, p.top, p.width, p.height });
        }
        set(mV.selBoxes, boxes, "selBoxes");
        mSelBoxesNow = mSel.on();
    }

    bool onReturn(Rml::Element* field, MASK) override
    {
        // a text box of several lines takes Enter as a new line; a line field keeps it
        return field && field->GetTagName() != "textarea";
    }
    bool onFieldKey(Rml::Element* field, KEY key, MASK mask) override
    {
        if (key == KEY_ESCAPE && mask == MASK_NONE && field)
        {
            ssnewui::leaveField(field); // Esc leaves the field; a second Esc lets the window go (rule 2.7)
            return true;
        }
        return false;
    }

    // The close button or a toggle: unsaved changes ask in the window first (Don't Save, Cancel, Save; decision 26).
    bool closeRequested() override
    {
        if (asking())
            return false;
        const bool dirty = mSelf && !ssprofile::changed(mSaved, current()).empty();
        if (ssprofile::onClose(dirty) == ssprofile::CloseStep::Close)
            return true;
        ask(ssnewui::unsavedQuestion(LLTrans::getString("NewUIProfileUnsavedName"), [this](S32 option)
                                     {
                                         const ssprofile::AfterAnswer a = ssprofile::after(ssprofile::answerOf(option));
                                         if (a.save)
                                             save();
                                         if (a.close && !mClosed)
                                             SSNewUIWindows::instance().close(this);
                                     }));
        return false;
    }

    // Discard while editing: "Discard your changes?" asked in the window (owner decision 3: Discard, the destructive
    // answer, never Enter's; Keep editing, Enter's and Esc's). Nothing changed: nothing to ask, nothing to put back.
    void askDiscard()
    {
        if (asking())
            return;
        if (!mSelf || ssprofile::changed(mSaved, current()).empty())
        {
            discard();
            return;
        }
        ask(ssprofile::discardQuestion(LLTrans::getString("NewUIDiscardTitle"), LLTrans::getString("NewUIDiscardDiscard"),
                                       LLTrans::getString("NewUIDiscardKeep"), [this](bool yes) { if (yes && !mClosed) discard(); }));
    }
    void discard()
    {
        putValues(mSaved);
        fillPage();
    }

    void onClosed() override
    {
        mNameAsk.disconnect();
        if (mNotesSaver.flush())
            saveNotes();
        stopObserving();
        for (LLHandle<LLFloater>* h : { &mPicker, &mFlPicker })
            if (LLFloater* f = h->get())
                f->closeFloater();
        mClosed = true;
    }

    // ---- LLAvatarPropertiesObserver ----
    void processProperties(void* data, EAvatarProcessorType type) override
    {
        if (!data || mClosed)
            return;
        try
        {
            if (type == APT_PROPERTIES)
                takeProperties(*static_cast<const LLAvatarData*>(data));
            else if (type == APT_PROPERTIES_LEGACY && !mHaveProps && gAgent.getRegionCapability(kProfileCap).empty())
                takeProperties(LLAvatarData(*static_cast<const LLAvatarLegacyData*>(data))); // no capability: classic's UDP reply
            else if (type == APT_INTERESTS_INFO)
                takeInterests(*static_cast<const LLLegacyInterestsData*>(data));
            else if (type == APT_PICK_INFO)
                takePick(*static_cast<const LLPickData*>(data));
        }
        catch (const std::bad_alloc&)
        {
            // keep what was shown
        }
    }

    // Save: what changed, through the classic paths.
    void save()
    {
        if (!mSelf)
            return;
        const ssprofile::Values                 now = current();
        const std::vector<ssprofile::Field>     c   = ssprofile::changed(mSaved, now);
        const std::vector<std::string>          caps = ssprofile::capFields(c);
        ssprofile::Values                       saved = mSaved;
        for (const std::string& field : caps)
        {
            LLSD value;
            if (field == "sl_about_text")
                value = now.about;
            else if (field == "fl_about_text")
                value = now.firstLife;
            else if (field == "allow_publish")
                value = now.showInSearch;
            else if (field == "hide_age")
                value = now.hideAge;
            const std::string myKey = key;
            const ssprofile::Values before = mSaved;
            const int slot = fieldSlot(field);
            const bool sent = LLPanelProfileTab::saveAgentProfileField(gAgentID, field, value,
                [myKey, field, before, slot](bool ok)
                {
                    ProfileWindow* w = dynamic_cast<ProfileWindow*>(SSNewUIWindows::instance().find(myKey));
                    if (!w || !w->mSelf)
                        return;
                    if (slot >= 0 && w->mFieldInFlight[slot] > 0)
                        --w->mFieldInFlight[slot];
                    if (!ok)
                        w->unsave(field, before); // not saved: the field shows as changed again
                });
            if (!sent)
                continue; // (no capability: it stays changed)
            if (slot >= 0)
                ++mFieldInFlight[slot];
            if (field == "sl_about_text")
                saved.about = now.about;
            else if (field == "fl_about_text")
                saved.firstLife = now.firstLife;
            else if (field == "allow_publish")
                saved.showInSearch = now.showInSearch;
            else if (field == "hide_age")
                saved.hideAge = now.hideAge;
        }
        if (ssprofile::interestsUpdate(c) && mHaveInterests)
        {
            LLLegacyInterestsData d;
            d.agent_id       = gAgentID;
            d.avatar_id      = gAgentID;
            d.want_to_mask   = now.wantMask;
            d.want_to_text   = now.wantText;
            d.skills_mask    = now.skillsMask;
            d.skills_text    = now.skillsText;
            d.languages_text = now.languages;
            LLAvatarPropertiesProcessor::getInstance()->sendInterestsInfoUpdate(&d);
            mInterestsInFlight = true;
            saved.wantMask   = now.wantMask;
            saved.wantText   = now.wantText;
            saved.skillsMask = now.skillsMask;
            saved.skillsText = now.skillsText;
            saved.languages  = now.languages;
        }
        mSaved = saved;
        mEditsDirty = true;
        // what others see is what you saved
        mAbout     = mSaved.about;
        mFirstLife = mSaved.firstLife;
        fillPage();
    }

private:

    // ---- state ----
    LLUUID mWho;
    ssperson::PermGuard mPermGuard; // a friend's switches: one toggle per click
    bool   mSelf = false;
    ssprofile::View mV;
    ssparts::Events mEvents; // the document's events (addEvents)
    bool   mObserving = false, mClosed = false, mPreview = false, mRefreshNow = true;
    bool   mHaveProps = false, mHaveInterests = false;
    F64    mNextRefresh = 0;
    std::string mCardUrl;      // the partner's card showing (updatePartnerCard)
    F64         mCardNext = 0;
    int         mCardFrames = 0;
    // what the server said
    std::string mAbout, mFirstLife, mServerNotes;
    LLUUID      mImage, mFlImage, mPartner;
    LLDate      mBorn;
    bool        mHideAge = false;
    U32         mFlags = 0;
    LLLegacyInterestsData mInterests{};
    std::vector<GroupEntry> mGroups;
    std::vector<PickEntry>  mPicks;
    LLUUID                  mOpenPick, mPickTextId;
    std::string             mPickTextOf;
    // your page
    ssprofile::Values             mSaved;
    std::vector<ssprofile::Field> mPreviewedFor;
    // notes
    ssprofile::NotesSaver mNotesSaver;
    std::string           mNotesSeen;
    int                   mNotesInFlight = 0; // notes PUTs not answered yet (a reply meanwhile keeps the notes)
    // your page: saves not answered yet, per field (a reply asked for before one landed keeps the saved value)
    int  mFieldInFlight[6] = { 0, 0, 0, 0, 0, 0 };
    bool mInterestsInFlight = false; // the interests update (UDP, no answer): the next interests reply keeps them
    bool mEditsDirty = true;          // an edit field or value changed: the footer is worked out again
    LLAvatarNameCache::callback_connection_t mNameAsk; // the name asked for once while unknown
    // its menu: what it was opened for, what each row does
    Pop                      mPop = Pop::None;
    ssnewui::TextSelection   mSel;               // #1704 part of a text selected
    std::string              mPressUrl;          // the link a press on the text was on (acts on a click)
    bool                     mTextMenuSel = false, mSelBoxesNow = false;
    std::vector<std::string> mPopCopies;
    std::vector<ssprofile::Act> mPopActs;
    std::vector<ssprofile::GroupAct> mPopGroupActs; // the group menu's rows' actions, for mPopGroup
    LLUUID                      mPopGroup;
    std::vector<int>         mPopPicture; // 0 upload, 1 inventory, 2 remove
    // pictures
    std::string mPicKeep, mFlKeep, mPickKeep;
    std::vector<std::string> mGroupKeep;
    LLHandle<LLFloater>      mPicker, mFlPicker;

    // ---- helpers ----
    template <typename T> void set(T& field, const T& value, const char* variable)
    {
        if (field == value)
            return;
        field = value;
        dirty(variable);
    }
    ssprofile::Page page() const { return ssprofile::page(mSelf, mPreview); }
    float ratio() const
    {
        const float r = doc && doc->GetContext() ? doc->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        return r > 0.f ? r : 1.f;
    }
    // A texture's source in the atlas at `dp` across (none for a null id); kept while the atlas still has it.
    std::string source(const LLUUID& id, float dp, std::string& keep, LLGLTexture::EBoostLevel boost)
    {
        if (id.isNull())
        {
            keep.clear();
            return std::string();
        }
        const F32   area = dp * dp * ratio() * ratio();
        std::string src  = SSRmlUiAtlas::instance().viewerImageSource(
            LLViewerTextureManager::getFetchedTexture(id, FTT_DEFAULT, true, boost), area);
        if (src.empty() && !keep.empty() && SSRmlUiAtlas::instance().touchViewerImageSource(keep, area))
            src = keep;
        keep = src;
        return src;
    }
    void stopObserving()
    {
        if (mObserving && LLAvatarPropertiesProcessor::instanceExists())
            LLAvatarPropertiesProcessor::getInstance()->removeObserver(mWho, this);
        mObserving = false;
    }
    // The panel the classic picture paths are handed (LLProfileImagePicker's handle, the texture picker's
    // owner): one hidden, disabled panel in the root view for the session, so a picker left open after the
    // profile closed never points at a deleted view; the UI's teardown deletes it.
    static LLPanel* helper()
    {
        static LLHandle<LLPanel> sHelper;
        if (LLPanel* p = sHelper.get())
            return p;
        LLPanel::Params params;
        LLPanel*        p = LLUICtrlFactory::create<LLPanel>(params);
        p->setVisible(false);
        p->setEnabled(false);
        if (LLView* root = gViewerWindow ? gViewerWindow->getRootView() : nullptr)
            root->addChild(p);
        sHelper = p->getHandle();
        return p;
    }

    ssprofile::Values current() const
    {
        ssprofile::Values v;
        v.about        = mV.eAbout;
        v.firstLife    = mV.eFirstLife;
        v.languages    = mV.eLanguages;
        v.wantText     = mV.eWantText;
        v.skillsText   = mV.eSkillsText;
        v.showInSearch = mV.showInSearch;
        v.hideAge      = mV.hideAge;
        for (size_t i = 0; i < mV.wantChips.size() && i < 32; ++i)
            if (mV.wantChips[i].on)
                v.wantMask |= 1u << i;
        for (size_t i = 0; i < mV.skillChips.size() && i < 32; ++i)
            if (mV.skillChips[i].on)
                v.skillsMask |= 1u << i;
        // bits no chip shows stay as they were
        v.wantMask |= mSaved.wantMask & ~((1u << ssprofile::kWantCount) - 1u);
        v.skillsMask |= mSaved.skillsMask & ~((1u << ssprofile::kSkillCount) - 1u);
        return v;
    }
    void putValues(const ssprofile::Values& v)
    {
        mEditsDirty = true;
        set(mV.eAbout, v.about, "eAbout");
        set(mV.eFirstLife, v.firstLife, "eFirstLife");
        set(mV.eLanguages, v.languages, "eLanguages");
        set(mV.eWantText, v.wantText, "eWantText");
        set(mV.eSkillsText, v.skillsText, "eSkillsText");
        set(mV.showInSearch, v.showInSearch, "showInSearch");
        set(mV.hideAge, v.hideAge, "hideAge");
        std::vector<ssprofile::Chip> want = mV.wantChips, skills = mV.skillChips;
        for (size_t i = 0; i < want.size(); ++i)
            want[i].on = (v.wantMask >> i) & 1u;
        for (size_t i = 0; i < skills.size(); ++i)
            skills[i].on = (v.skillsMask >> i) & 1u;
        set(mV.wantChips, want, "wantChips");
        set(mV.skillChips, skills, "skillChips");
    }
    // A save that did not go through: that field is as it was (it shows as changed again).
    void unsave(const std::string& field, const ssprofile::Values& before)
    {
        if (field == "sl_about_text")
            mSaved.about = before.about;
        else if (field == "fl_about_text")
            mSaved.firstLife = before.firstLife;
        else if (field == "allow_publish")
            mSaved.showInSearch = before.showInSearch;
        else if (field == "hide_age")
            mSaved.hideAge = before.hideAge;
        mEditsDirty = true;
        LL_WARNS("AvatarProperties") << "Profile: " << field << " was not saved" << LL_ENDL;
    }

    // The slot of an AgentProfile field in mFieldInFlight (-1 none).
    static int fieldSlot(const std::string& field)
    {
        return field == "sl_about_text" ? int(ssprofile::Field::About)
             : field == "fl_about_text" ? int(ssprofile::Field::FirstLife)
             : field == "allow_publish" ? int(ssprofile::Field::ShowInSearch)
             : field == "hide_age"      ? int(ssprofile::Field::HideAge)
                                        : -1;
    }
    std::vector<ssprofile::Field> inFlight() const
    {
        std::vector<ssprofile::Field> f;
        for (int i = 0; i < 6; ++i)
            if (mFieldInFlight[i] > 0)
                f.push_back(ssprofile::Field(i));
        return f;
    }

    // ---- data in ----
    void takeProperties(const LLAvatarData& d)
    {
        if (d.avatar_id != mWho)
            return;
        mHaveProps = true;
        mAbout     = d.about_text;
        mFirstLife = d.fl_about_text;
        mImage     = d.image_id;
        mFlImage   = d.fl_image_id;
        mPartner   = d.partner_id;
        mBorn      = d.born_on;
        mHideAge   = d.hide_age;
        mFlags     = d.flags;
        if (mImage.notNull())
            LLAvatarIconIDCache::getInstance()->add(mWho, mImage);
        if (!mSelf)   // (your own: the reply leaves them out; takeOwnGroups)
        {
            mGroups.clear();
            for (const LLAvatarData::LLGroupData& g : d.group_list)
                mGroups.push_back({ g.group_id, g.group_insignia_id, g.group_name });
        }
        std::vector<PickEntry> picks;
        for (const auto& p : d.picks_list)
        {
            PickEntry e;
            e.id   = p.first;
            e.name = p.second;
            for (const PickEntry& old : mPicks)
                if (old.id == e.id)
                    e = old, e.name = p.second;
            picks.push_back(e);
        }
        mPicks.swap(picks);
        for (PickEntry& p : mPicks)
            askPick(p);
        // notes: theirs about them, yours alone; a reply never overwrites what you are typing, nor a save on its way
        if (mServerNotes != d.notes && !mNotesSaver.pending && mNotesInFlight == 0)
        {
            mServerNotes = d.notes;
            set(mV.notes, d.notes, "notes");
            mNotesSeen = mV.notes;
        }
        mNotesSaver.loaded = true; // (typing saves from now on: before, it would overwrite the notes)
        if (mSelf)
        {
            ssprofile::Values reply = mSaved;
            reply.about        = d.about_text;
            reply.firstLife    = d.fl_about_text;
            reply.showInSearch = (d.flags & AVATAR_ALLOW_PUBLISH) != 0;
            reply.hideAge      = d.hide_age;
            const ssprofile::Values next = ssprofile::incoming(reply, mSaved, inFlight());
            putValues(ssprofile::adopt(current(), mSaved, next));
            mSaved     = next;
            mAbout     = next.about;
            mFirstLife = next.firstLife;
            set(mV.hideAgeOffered, hideAgeOffered(), "hideAgeOffered");
        }
        set(mV.loading, false, "loading");
        fillPage();
        mRefreshNow = true;
    }
    void takeInterests(const LLLegacyInterestsData& d)
    {
        if (d.avatar_id != mWho)
            return;
        mInterests     = d;
        mHaveInterests = true;
        if (mSelf)
        {
            ssprofile::Values reply = mSaved;
            reply.wantMask   = d.want_to_mask;
            reply.wantText   = d.want_to_text;
            reply.skillsMask = d.skills_mask;
            reply.skillsText = d.skills_text;
            reply.languages  = d.languages_text;
            // an interests update has no answer: the first reply after one may have been asked for before it
            const ssprofile::Values next = mInterestsInFlight
                                               ? ssprofile::incoming(reply, mSaved, { ssprofile::Field::Interests, ssprofile::Field::Languages })
                                               : reply;
            mInterestsInFlight = false;
            putValues(ssprofile::adopt(current(), mSaved, next));
            mSaved = next;
        }
        set(mV.interestsOn, mSelf, "interestsOn"); // (yours: editable only once the classic reply came)
        fillPage();
    }
    void takePick(const LLPickData& d)
    {
        if (d.creator_id != mWho)
            return;
        for (PickEntry& p : mPicks)
            if (p.id == d.pick_id)
            {
                p.info     = true;
                p.snapshot = d.snapshot_id;
                p.sim      = d.sim_name;
                p.desc     = d.desc;
                p.pos      = d.pos_global;
                if (!d.name.empty())
                    p.name = d.name;
                fillPicks();
                mRefreshNow = true;
                return;
            }
    }
    void askPick(PickEntry& p)
    {
        if (p.asked || p.info)
            return;
        p.asked = true;
        LLAvatarPropertiesProcessor::getInstance()->sendPickInfoRequest(mWho, p.id);
    }
    // Classic: offered when the server supports it and the account is over a year old (once the birth date came).
    bool hideAgeOffered() const
    {
        return ssprofile::hideAgeOffered(mSelf, LLAvatarPropertiesProcessor::getInstance()->isHideAgeSupportedByServer(), mHaveProps,
                                         LLDate::now().secondsSinceEpoch() - mBorn.secondsSinceEpoch());
    }

    // ---- the page ----
    // The text a reader sees (theirs as the server has it; yours as you are writing it, for the preview).
    void fillPage()
    {
        const bool              mine = mSelf;
        const ssprofile::Values now  = current();
        const std::string about = mine ? now.about : mAbout;
        const std::string fl    = mine ? now.firstLife : mFirstLife;
        set(mV.bio, ssnewui::chatMarkup(about), "bio");
        set(mV.flText, ssnewui::chatMarkup(fl), "flText");
        std::vector<ssprofile::Chip> chips;
        if (mine)
            for (const std::string& c : ssprofile::interestChips(now.wantMask, now.wantText, now.skillsMask, now.skillsText))
                chips.push_back({ c, false });
        else if (mHaveInterests)
            for (const std::string& c : ssprofile::interestChips(mInterests.want_to_mask, mInterests.want_to_text, mInterests.skills_mask,
                                                                 mInterests.skills_text))
                chips.push_back({ c, false });
        set(mV.chips, chips, "chips");
        set(mV.languages, mine ? now.languages : (mHaveInterests ? mInterests.languages_text : std::string()), "languages");
        fillGroups();
        fillPicks();
        fillBorn();
    }
    void fillBorn()
    {
        const bool hidden = mSelf ? (mPreview && current().hideAge) : mHideAge;
        set(mV.born, mHaveProps ? ssprofile::bornLine(dateOf(mBorn), dateOf(LLDate::now()), hidden) : std::string(), "born");
    }
    // Your own groups: the profile reply leaves them out, so they are your own list, each with whether the profile lists it.
    void takeOwnGroups()
    {
        std::vector<GroupEntry> own;
        for (const LLGroupData& g : gAgent.mGroups)
            own.push_back({ g.mID, g.mInsigniaID, g.mName, g.mListInProfile });
        std::stable_sort(own.begin(), own.end(), [](const GroupEntry& x, const GroupEntry& y) { return LLStringUtil::compareDict(x.name, y.name) < 0; });
        bool same = own.size() == mGroups.size();
        for (size_t i = 0; same && i < own.size(); ++i)
            same = own[i].id == mGroups[i].id;
        if (!same)
            mGroupKeep.clear(); // (a kept picture belongs to its row)
        mGroups.swap(own);
    }
    void fillGroups()
    {
        if (mSelf)
            takeOwnGroups();
        std::vector<bool> listed;
        for (const GroupEntry& g : mGroups)
            listed.push_back(g.listed);
        const std::vector<size_t> shown = ssprofile::groupsShown(listed, mSelf, mPreview);
        std::vector<ssprofile::GroupRow> rows, about;
        mGroupKeep.resize(mGroups.size());
        for (size_t n = 0; n < shown.size(); ++n)
        {
            const size_t i = shown[n];
            ssprofile::GroupRow r;
            r.name     = mGroups[i].name;
            r.id       = mGroups[i].id.asString();
            r.initials = ssperson::initials(r.name);
            r.hidden   = ssprofile::groupHidden(mGroups[i].listed, mSelf, mPreview);
            r.active   = ssprofile::groupActive(mGroups[i].id == gAgent.getGroupID(), mSelf, mPreview);
            const std::string src = (mV.tab == 0 && n < size_t(ssprofile::kAboutGroups)) || mV.tab == 2
                                        ? source(mGroups[i].insignia, 20.f, mGroupKeep[i], LLGLTexture::BOOST_ICON)
                                        : mGroupKeep[i];
            r.picOn = !src.empty();
            r.pic   = decorator("llphoto", src);
            rows.push_back(r);
            if (n < size_t(ssprofile::kAboutGroups))
                about.push_back(r);
        }
        set(mV.groups, rows, "groups");
        set(mV.aboutGroups, about, "aboutGroups");
        set(mV.showAll, ssprofile::showAllGroups(shown.size()), "showAll");
    }
    void fillPicks()
    {
        std::vector<ssprofile::PickTile> tiles;
        for (PickEntry& p : mPicks)
        {
            ssprofile::PickTile t;
            t.name  = p.name;
            t.where = p.sim;
            t.id    = p.id.asString();
            const std::string src = mV.tab == 1 ? source(p.snapshot, 220.f, p.keep, LLGLTexture::BOOST_PREVIEW) : p.keep;
            t.picOn = !src.empty();
            t.pic   = decorator("llphoto", src);
            tiles.push_back(t);
        }
        set(mV.picks, tiles, "picks");
        const PickEntry* open = nullptr;
        for (const PickEntry& p : mPicks)
            if (p.id == mOpenPick)
                open = &p;
        set(mV.pickOn, open != nullptr, "pickOn");
        if (open)
        {
            set(mV.pickName, open->name, "pickName");
            set(mV.pickWhere, open->sim, "pickWhere");
            if (open->id != mPickTextId || open->desc != mPickTextOf) // (the links found once per text, not at 4 Hz)
            {
                mPickTextId = open->id;
                mPickTextOf = open->desc;
                set(mV.pickText, ssnewui::chatMarkup(open->desc), "pickText");
            }
            set(mV.pickCanTp, !open->pos.isExactlyZero(), "pickCanTp");
            const std::string src = source(open->snapshot, 440.f, mPickKeep, LLGLTexture::BOOST_PREVIEW);
            set(mV.pickPicOn, !src.empty(), "pickPicOn");
            set(mV.pickPic, decorator("llphoto", src), "pickPic");
        }
    }
    void setTab(ssprofile::Tab t)
    {
        closeMenu();
        set(mV.tab, int(t), "tab");
        if (t != ssprofile::Tab::Picks)
            mOpenPick.setNull();
        fillPage();
    }
    void openPick(const LLUUID& id)
    {
        for (PickEntry& p : mPicks)
            if (p.id == id)
                askPick(p);
        mOpenPick = id;
        mPickKeep.clear();
        fillPicks();
    }

    ssprofile::Facts facts() const
    {
        ssprofile::Facts f;
        f.self      = mSelf;
        f.preview   = mPreview;
        f.friendOf  = LLAvatarActions::isFriend(mWho);
        f.blocked   = LLAvatarActions::isBlocked(mWho);
        f.findsThem = (LLAvatarTracker::instance().isBuddyOnline(mWho) && LLAvatarActions::isAgentMappable(mWho)) || gAgent.isGodlike();
        const ssperson::List list = ssperson::List::Contacts;
        f.canMessage       = SSNewUIPerson::allowed("im", mWho, list);
        f.canOfferTeleport = LLAvatarActions::canOfferTeleport(mWho) && SSNewUIPerson::allowed("offer_tp", mWho, list);
        f.canPay           = SSNewUIPerson::allowed("pay", mWho, list);
        f.canMap           = !gRlvHandler.hasBehaviour(RLV_BHVR_SHOWWORLDMAP) && SSNewUIPerson::allowed("map", mWho, list);
        f.canBlock         = LLAvatarActions::canBlock(mWho) && SSNewUIPerson::allowed("block", mWho, list);
        f.canFriend        = SSNewUIPerson::allowed(f.friendOf ? "unfriend" : "friend", mWho, list);
        return f;
    }

    // 4x a second: names, presence, the actions, pictures.
    void refresh()
    {
        LLAvatarName av;
        const bool   known = LLAvatarNameCache::get(mWho, &av);
        if (!known && !mNameAsk.connected()) // asked once (the next refresh after it arrives shows it)
            mNameAsk = LLAvatarNameCache::get(mWho, [](const LLUUID&, const LLAvatarName&) {});
        const std::string name = known ? ssnewui::newuiAvatarName(av, false) : std::string("Loading...");
        set(mV.name, name, "name");
        set(mV.user, known ? ssnewui::newuiAvatarUserName(av) : std::string(), "user");
        set(mV.initials, ssperson::initials(name), "initials");
        setTitle("Profile");
        set(mV.friendMark, !mSelf && ssnewui::avatarNameState(mWho).friendFlag, "friendMark");
        int dot = 0;
        if (!mSelf)
        {
            if (LLAvatarActions::isFriend(mWho))
                dot = LLAvatarTracker::instance().isBuddyOnline(mWho) ? 1 : 2;
            else if (mFlags & AVATAR_ONLINE)
                dot = 1;
        }
        set(mV.dot, dot, "dot");
        // the partner: a name handle
        std::string partner;
        if (mPartner.notNull())
        {
            LLAvatarName pn;
            partner = LLAvatarNameCache::get(mPartner, &pn) ? ssnewui::newuiAvatarName(pn, false) : std::string("Loading...");
        }
        set(mV.partner, partner, "partner");
        set(mV.partnerId, mPartner.notNull() ? mPartner.asString() : std::string(), "partnerId");
        set(mV.partnerFriend, mPartner.notNull() && ssnewui::avatarNameState(mPartner).friendFlag, "partnerFriend");
        set(mV.partnerUrl, mPartner.notNull() && ssnewui::avatarPresentationAllowed(mPartner)
            ? "secondlife:///app/agent/" + mPartner.asString() + "/about" : std::string(), "partnerUrl");
        // the page and the actions
        set(mV.page, int(page()), "page");
        const ssprofile::Facts f = facts();
        std::vector<ssprofile::ActRow> face;
        for (const ssprofile::Item& i : ssprofile::face(f))
            face.push_back({ ssprofile::actLabel(i.act), i.on, i.accent });
        set(mV.face, face, "face");
        set(mV.hasMore, !ssprofile::more(f).empty(), "hasMore");
        // a friend's Friendship switches (the card's) and what they let you
        const LLRelationship* buddy = ssprofile::friendship(f) ? LLAvatarTracker::instance().getBuddyInfo(mWho) : nullptr;
        std::vector<ssprofile::PermRow> perms;
        if (buddy)
        {
            const char* const labels[3] = { "NewUIPersonSeeOnline", "NewUIPersonFindMe", "NewUIPersonEditMine" };
            const S32 rights[3] = { LLRelationship::GRANT_ONLINE_STATUS, LLRelationship::GRANT_MAP_LOCATION, LLRelationship::GRANT_MODIFY_OBJECTS };
            for (int i = 0; i < 3; ++i)
                perms.push_back({ LLTrans::getString(labels[i]), buddy->isRightGrantedTo(rights[i]) });
        }
        set(mV.perms, buddy != nullptr, "perms");
        set(mV.permRows, perms, "permRows");
        set(mV.allow, buddy ? SSNewUIPerson::allows(mWho) : std::string(), "allow");
        // the tabs: a friend's page has Permissions last (the owner, 2026-11-30); shown with no friendship now, About
        std::vector<std::string> tabNames;
        for (ssprofile::Tab t : ssprofile::tabs(mSelf, buddy != nullptr))
            tabNames.push_back(ssprofile::tabLabel(t));
        set(mV.tabs, tabNames, "tabs");
        if (!ssprofile::tabShown(ssprofile::clampTab(mV.tab), mSelf, buddy != nullptr))
            setTab(ssprofile::Tab::About);
        // pictures
        const std::string pic = source(mImage, 512.f, mPicKeep, LLGLTexture::BOOST_PREVIEW);
        set(mV.picOn, !pic.empty(), "picOn");
        set(mV.pic, decorator("llphoto", pic), "pic");
        const std::string fl = mV.tab == 3 ? source(mFlImage, 440.f, mFlKeep, LLGLTexture::BOOST_PREVIEW) : mFlKeep;
        set(mV.flPicOn, !fl.empty(), "flPicOn");
        set(mV.flPic, decorator("llphoto", fl), "flPic");
        fillGroups();
        fillPicks();
        fillBorn();
        if (mSelf)
            set(mV.hideAgeOffered, hideAgeOffered(), "hideAgeOffered");
    }

    // ---- its menus (the window's, decision 26) ----
    static ssparts::MenuRow menuRow(const std::string& label, const std::string& note, bool on, bool sep, bool bad)
    {
        ssparts::MenuRow r;
        r.label = label;
        r.note  = note;
        r.off   = !on;
        r.sep   = sep;
        r.bad   = bad;
        return r;
    }
    // Opens `rows` `width` dp wide under `at` (its left edge; `right`: its right edge at the element's), or at the pointer.
    void openMenuAt(Pop kind, std::vector<ssparts::MenuRow> rows, float width, Rml::Element* at, bool right, const Rml::Event* pointer)
    {
        if (!doc || rows.empty())
            return;
        const float r = ratio();
        float       x = 0.f, y = 0.f;
        if (pointer)
        {
            x = (pointer->GetParameter<float>("mouse_x", 0.f) - doc->GetAbsoluteLeft()) / r;
            y = (pointer->GetParameter<float>("mouse_y", 0.f) - doc->GetAbsoluteTop()) / r;
        }
        else if (at)
        {
            const float left = (at->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / r;
            x = right ? left + at->GetOffsetWidth() / r - width : left;
            y = (at->GetAbsoluteTop() - doc->GetAbsoluteTop() + at->GetOffsetHeight()) / r + 4.f;
        }
        mPop = kind;
        set(mV.menuKind, int(kind), "menuKind");
        showMenu(std::move(rows), x, y, [this, kind](int i) { menuPick(kind, i); }, width);
    }
    bool menuFor(Pop kind) const { return menuOpen() && mPop == kind; }
    void openCopy(Rml::Element* at)
    {
        LLAvatarName av;
        const bool   known = LLAvatarNameCache::get(mWho, &av);
        const std::string user = known ? ssnewui::newuiAvatarUserName(av) : std::string();
        const std::vector<ssprofile::CopyRow> rows =
            ssprofile::copyRows(mWho.asString(), user, known ? ssnewui::newuiAvatarName(av, false) : std::string(),
                                user.empty() ? std::string() : getProfileURL(user),
                                !RlvActions::canShowName(RlvActions::SNC_DEFAULT, mWho)); // (RLVa @shownames: classic greys them)
        std::vector<ssparts::MenuRow> view;
        mPopCopies.clear();
        for (const ssprofile::CopyRow& c : rows)
        {
            view.push_back(menuRow(c.label, c.shows, c.on, false, false));
            mPopCopies.push_back(c.copies);
        }
        openMenuAt(Pop::Copy, std::move(view), 280.f, at, false, nullptr);
    }
    void openMore(Rml::Element* at)
    {
        std::vector<ssparts::MenuRow> view;
        mPopActs.clear();
        for (const ssprofile::Item& i : ssprofile::more(facts()))
        {
            view.push_back(menuRow(ssprofile::actLabel(i.act), std::string(), i.on, i.groupStart, i.bad));
            mPopActs.push_back(i.act);
        }
        openMenuAt(Pop::More, std::move(view), 212.f, at, true, nullptr);
    }
    void openPicture(Pop kind, Rml::Element* at)
    {
        const bool  sl      = kind == Pop::Picture;
        const bool  upload  = !gAgent.getRegionCapability(kUploadCap).empty();
        const bool  profile = !gAgent.getRegionCapability(kProfileCap).empty();
        const LLUUID& now   = sl ? mImage : mFlImage;
        std::vector<ssparts::MenuRow> view = { menuRow("Upload a photo...", "", upload, false, false),
                                               menuRow("Choose from inventory...", "", profile, false, false),
                                               menuRow("Remove picture", "", profile && now.notNull(), true, false) };
        openMenuAt(kind, std::move(view), 212.f, at, false, nullptr);
    }
    // A group row's menu at the pointer (ssprofile::groupMenu).
    void openGroupMenu(const LLUUID& id, const Rml::Event& e)
    {
        LLGroupData data;
        const bool member = gAgent.getGroupData(id, data);
        ssprofile::GroupFacts g;
        g.self            = mSelf;
        g.preview         = mPreview;
        g.member          = member;
        g.active          = member && gAgent.getGroupID() == id;
        g.listed          = !member || data.mListInProfile;
        g.canChangeActive = RlvActions::canChangeActiveGroup();
        std::vector<ssparts::MenuRow> view;
        mPopGroupActs.clear();
        for (const ssprofile::GroupItem& i : ssprofile::groupMenu(g))
        {
            view.push_back(menuRow(ssprofile::groupActLabel(i.act), std::string(), i.on, i.groupStart, i.bad));
            mPopGroupActs.push_back(i.act);
        }
        mPopGroup = id;
        openMenuAt(Pop::Group, std::move(view), 212.f, nullptr, false, &e);
    }
    void groupAct(ssprofile::GroupAct a, const LLUUID& id)
    {
        switch (a)
        {
            case ssprofile::GroupAct::Open:       LLGroupActions::show(id); break;
            case ssprofile::GroupAct::Chat:       LLGroupActions::startIM(id); break;
            case ssprofile::GroupAct::Activate:   LLGroupActions::activate(id); break;
            case ssprofile::GroupAct::Deactivate: LLGroupActions::activate(LLUUID::null); break;
            case ssprofile::GroupAct::Join:       LLGroupActions::join(id); break;
            case ssprofile::GroupAct::Leave:      LLGroupActions::leave(id); break;
            case ssprofile::GroupAct::ShowInProfile:
            case ssprofile::GroupAct::HideFromProfile:
            {
                LLGroupData data;
                if (gAgent.getGroupData(id, data)) // (as the classic group window's "Show in my profile")
                    gAgent.setUserGroupFlags(id, data.mAcceptNotices, a == ssprofile::GroupAct::ShowInProfile);
                break;
            }
        }
        mRefreshNow = true; // (the active group changes when the region answers: the refresh after shows it)
    }
    void openTextMenu(const Rml::Event& e)
    {
        // with part of it selected: Copy (that) first (#1704)
        mTextMenuSel = mSel.on();
        std::vector<ssparts::MenuRow> view;   // (not a ?: of temporaries: GCC 16 -Wdangling-pointer)
        if (mTextMenuSel)
        {
            view.push_back(menuRow("Copy", "", true, false, false));
            view.push_back(menuRow("Copy all text", "", true, false, false));
        }
        else
            view.push_back(menuRow("Copy text", "", true, false, false));
        openMenuAt(Pop::Text, std::move(view), 212.f, nullptr, false, &e);
    }
    void menuPick(Pop kind, int i)
    {
        if (i < 0)
            return;
        switch (kind)
        {
            case Pop::Copy:
                if (size_t(i) < mPopCopies.size())
                    copyText(mPopCopies[size_t(i)]);
                break;
            case Pop::More:
                if (size_t(i) < mPopActs.size())
                    act(mPopActs[size_t(i)]);
                break;
            case Pop::Picture:
            case Pop::FlPicture: picture(kind == Pop::Picture, i); break;
            case Pop::Group:
                if (size_t(i) < mPopGroupActs.size())
                    groupAct(mPopGroupActs[size_t(i)], mPopGroup);
                break;
            case Pop::Text:
                if (mTextMenuSel && i == 0)
                {
                    copyText(mSel.text());
                    break;
                }
                copyText(mV.tab == 1 ? pickDesc() : mV.tab == 3 ? (mSelf ? current().firstLife : mFirstLife)
                                                                 : (mSelf ? current().about : mAbout));
                break;
            case Pop::None: break;
        }
    }
    std::string pickDesc() const
    {
        for (const PickEntry& p : mPicks)
            if (p.id == mOpenPick)
                return p.desc;
        return std::string();
    }

    // ---- actions ----
    void act(ssprofile::Act a)
    {
        if (!ssprofile::actsOn(page()))
            return; // what others see: inert
        switch (a)
        {
            case ssprofile::Act::ChangePicture: openPicture(Pop::Picture, firstFaceButton()); break;
            case ssprofile::Act::Preview:
                mEditsDirty = true;
                mPreview = ssprofile::previewToggle(mSelf, mPreview);
                mPreviewedFor.clear();
                set(mV.page, int(page()), "page");
                fillPage();
                mRefreshNow = true;
                break;
            case ssprofile::Act::Classic: ssNewUIOpenClassicProfile(mWho); break;
            default:
                if (*ssprofile::actionId(a))
                    SSNewUIPerson::run(ssprofile::actionId(a), mWho, ssperson::List::Contacts);
                mRefreshNow = true;
                break;
        }
    }
    Rml::Element* firstFaceButton() const
    {
        Rml::Element* row = doc ? doc->QuerySelector(".pca .nbtn") : nullptr;
        return row;
    }
    // Change picture: upload (the classic picker's upload), choose from inventory (the classic texture
    // picker), remove. Each applies at once, as classic: an upload cannot be taken back by Discard.
    void picture(bool sl, int choice)
    {
        if (!mSelf)
            return;
        const std::string myKey = key;
        if (choice == 0)
        {
            (new LLProfileImagePicker(sl ? PROFILE_IMAGE_SL : PROFILE_IMAGE_FL, new LLHandle<LLPanel>(helper()->getHandle()),
                                      [myKey, sl](const LLUUID& id)
                                      {
                                          ProfileWindow* w = dynamic_cast<ProfileWindow*>(SSNewUIWindows::instance().find(myKey));
                                          if (w && w->mSelf && id.notNull())
                                          {
                                              (sl ? w->mImage : w->mFlImage) = id;
                                              w->mRefreshNow = true;
                                          }
                                      }))
                ->getFile();
        }
        else if (choice == 1)
        {
            LLHandle<LLFloater>& handle = sl ? mPicker : mFlPicker;
            if (LLFloater* open = handle.get())
            {
                open->setMinimized(false);
                open->setVisibleAndFrontmost(true);
                return;
            }
            const LLUUID now = sl ? mImage : mFlImage;
            LLFloaterTexturePicker* picker = new LLFloaterTexturePicker(helper(), now, LLUUID::null, now, now, false, false, "SELECT PHOTO",
                                                                        PERM_NONE, PERM_NONE, false, nullptr, PICK_TEXTURE);
            handle = picker->getHandle();
            picker->setOnFloaterCommitCallback(
                [myKey, sl](LLTextureCtrl::ETexturePickOp op, LLPickerSource, const LLUUID& asset, const LLUUID&, const LLUUID&)
                {
                    if (op != LLTextureCtrl::TEXTURE_SELECT)
                        return;
                    if (ProfileWindow* w = dynamic_cast<ProfileWindow*>(SSNewUIWindows::instance().find(myKey)))
                        if (w->mSelf)
                            w->commitPicture(sl, asset);
                });
            picker->setLocalTextureEnabled(false);
            picker->setBakeTextureEnabled(false);
            picker->setCanApply(false, true, false);
            gFloaterView->addChild(picker);
            picker->openFloater();
            picker->setFocus(true);
        }
        else if (choice == 2)
            commitPicture(sl, LLUUID::null);
    }
    void commitPicture(bool sl, const LLUUID& id)
    {
        LLUUID& now = sl ? mImage : mFlImage;
        if (now == id)
            return;
        std::function<void(bool)> done;
        if (sl)
            done = [id](bool ok)
            {
                if (!ok)
                    return;
                LLAvatarIconIDCache::getInstance()->add(gAgentID, id); // (as classic: the icons follow)
                LLAvatarPropertiesProcessor::getInstance()->sendAvatarPropertiesRequest(gAgentID);
            };
        if (LLPanelProfileTab::saveAgentProfileField(gAgentID, sl ? "sl_image_id" : "fl_image_id", id, done))
        {
            now         = id;
            mRefreshNow = true;
        }
    }
    void saveNotes()
    {
        const std::string myKey = key;
        const LLUUID      who   = mWho;
        if (LLPanelProfileTab::saveAgentProfileField(mWho, "notes", mV.notes,
                                                     [myKey, who](bool ok)
                                                     {
                                                         ProfileWindow* w = dynamic_cast<ProfileWindow*>(SSNewUIWindows::instance().find(myKey));
                                                         if (!w || w->who() != who)
                                                             return;
                                                         if (w->mNotesInFlight > 0)
                                                             --w->mNotesInFlight;
                                                         if (!ok)
                                                             w->mNotesSaver.retry(LLTimer::getTotalSeconds()); // tried again
                                                     }))
        {
            mServerNotes = mV.notes;
            ++mNotesInFlight;
        }
        else if (!mClosed)
            mNotesSaver.retry(LLTimer::getTotalSeconds()); // no capability (a teleport): tried again in a moment
    }

    // ---- the document's events ----
    static bool inside(Rml::Element* e, const char* id)
    {
        for (; e; e = e->GetParentNode())
            if (e->GetId() == id)
                return true;
        return false;
    }
    // The open pick's place: a teleport there (classic's pick Teleport), or the map on it.
    void toOpenPick(bool teleport)
    {
        for (const PickEntry& p : mPicks)
            if (p.id == mOpenPick && !p.pos.isExactlyZero())
            {
                LLFloaterWorldMap::getInstance()->trackLocation(p.pos);
                if (teleport)
                    gAgent.teleportViaLocation(p.pos); // (classic's pick Teleport)
                else
                    LLFloaterReg::showInstance("world_map", "center");
            }
    }

    // the document's events (an event table, ssparts::Events), pev('name', ...); a closed window answers none
    void addEvents()
    {
        mEvents.guard([this](Rml::Event&) { return !mClosed; });
        mEvents.on("body", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            // a press ends a selection, but for a right press on it (its menu copies it) (#1704)
            bool onText = false;
            for (Rml::Element* t = e.GetTargetElement(); t && !onText; t = t->GetParentNode())
                onText = t->IsClassSet("bio");
            if (mSel.on() && !onText)
            {
                mSel.clear();
                mSelBoxesNow = true;
            }
        });
        mEvents.on("edit", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            mEditsDirty = true; // (an edit field's text changed)
        });
        mEvents.on("copy", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            const int button = buttonOf(e);
            e.StopPropagation(); // (the body's press would close what this opens)
            if (button != 0)
                return;
            if (menuFor(Pop::Copy)) // (.wmenukeep: Copy toggles its menu)
                closeMenu();
            else
                openCopy(e.GetCurrentElement());
        });
        mEvents.on("more", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            const int button = buttonOf(e);
            e.StopPropagation(); // (the body's press would close what this opens)
            if (button != 0)
                return;
            if (menuFor(Pop::More))
                closeMenu();
            else if (page() != ssprofile::Page::Preview)
                openMore(e.GetCurrentElement());
        });
        mEvents.on("permDouble", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int index = a.num(0);
            mPermGuard.doubled(index, LLTimer::getTotalSeconds()); // (a switch's double click: its second click is not a second toggle)
        });
        mEvents.on("perm", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            const int button = buttonOf(e);
            const int index = a.num(0);
            // the shared toggle (ssnewuiperson.cpp): editing your objects asks first, as classic
            if (button == 0 && page() == ssprofile::Page::Read && ssprofile::friendship(facts()) &&
                mPermGuard.allow(index, false, LLTimer::getTotalSeconds()) && SSNewUIPerson::togglePermission(mWho, index))
                mNextRefresh = 0;
        });
        mEvents.on("act", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            const int index = a.num(0);
            const std::vector<ssprofile::Item> f = ssprofile::face(facts());
            if (ssprofile::actsOn(page()) && index >= 0 && size_t(index) < f.size() && f[size_t(index)].on)
            {
                if (f[size_t(index)].act == ssprofile::Act::ChangePicture)
                    openPicture(Pop::Picture, e.GetCurrentElement());
                else
                    act(f[size_t(index)].act);
            }
        });
        mEvents.on("partner", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            const int button = buttonOf(e);
            e.StopPropagation(); // (the body's press would close what this opens)
            closeMenu();
            if (mPartner.isNull())
                return;
            if (button == 0)
                SSNewUIPerson::instance().openCard(mPartner, e.GetCurrentElement(), false, 0.f, ssperson::List::Contacts);
            else if (button == 1)
                SSNewUIPerson::instance().openMenu(mPartner, e, ssperson::List::Contacts);
        });
        mEvents.on("bio", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            const int button = buttonOf(e);
            e.StopPropagation(); // (the body's press would close what this opens)
            closeMenu();
            if (button == 1)
                openTextMenu(e);
            else if (button == 0)
            {
                // #1704 a press selects from here; a link acts when it is let go without a drag (dragEnd)
                mPressUrl.clear();
                for (Rml::Element* t = e.GetTargetElement(); t; t = t->GetParentNode())
                {
                    const Rml::String url = t->GetAttribute<Rml::String>("chat-url", "");
                    if (!url.empty())
                    {
                        mPressUrl = url;
                        break;
                    }
                }
                mSel.press(e.GetCurrentElement(), e.GetParameter<float>("mouse_x", 0.f), e.GetParameter<float>("mouse_y", 0.f));
                mSelBoxesNow = true;
            }
        });
        mEvents.on("tab", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int index = a.num(0);
            setTab(ssprofile::clampTab(index));
        });
        mEvents.on("allGroups", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            setTab(ssprofile::Tab::Groups);
        });
        mEvents.on("group", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int index = a.num(0);
            const std::vector<ssprofile::GroupRow>& rows = mV.tab == 0 ? mV.aboutGroups : mV.groups;
            if (index >= 0 && size_t(index) < rows.size())
                LLGroupActions::show(LLUUID(rows[size_t(index)].id));
        });
        mEvents.on("groupMenu", [this](Rml::Event& e, const ssparts::EvArgs& a) // right-click: the group's menu
        {
            if (buttonOf(e) != 1)
                return;
            e.StopPropagation(); // (the body's press would close what this opens)
            closeMenu();
            const int index = a.num(0);
            const std::vector<ssprofile::GroupRow>& rows = mV.tab == 0 ? mV.aboutGroups : mV.groups;
            if (index >= 0 && size_t(index) < rows.size())
                openGroupMenu(LLUUID(rows[size_t(index)].id), e);
        });
        mEvents.on("pick", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int index = a.num(0);
            if (index >= 0 && size_t(index) < mPicks.size())
                openPick(mPicks[size_t(index)].id);
        });
        mEvents.on("pickBack", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            mOpenPick.setNull();
            fillPicks();
        });
        mEvents.on("teleport", [this](Rml::Event&, const ssparts::EvArgs&) { toOpenPick(true); });
        mEvents.on("pickMap", [this](Rml::Event&, const ssparts::EvArgs&) { toOpenPick(false); });
        mEvents.on("zoomPic", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            if (buttonOf(e) == 0 && mImage.notNull())
                ssNewUIShowTexturePreview(mImage, mV.name);
        });
        mEvents.on("zoomFlPic", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            if (buttonOf(e) == 0 && mFlImage.notNull())
                ssNewUIShowTexturePreview(mFlImage, mV.name);
        });
        mEvents.on("zoomPickPic", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            if (buttonOf(e) != 0)
                return;
            for (const PickEntry& p : mPicks)
                if (p.id == mOpenPick && p.snapshot.notNull())
                {
                    ssNewUIShowTexturePreview(p.snapshot, p.name);
                    break;
                }
        });
        mEvents.on("flPicture", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            const int button = buttonOf(e);
            e.StopPropagation(); // (the body's press would close what this opens)
            if (button == 0 && mSelf && page() == ssprofile::Page::Edit)
                openPicture(Pop::FlPicture, e.GetCurrentElement());
        });
        mEvents.on("want", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int index = a.num(0);
            if (!(mSelf && page() == ssprofile::Page::Edit))
                return;
            std::vector<ssprofile::Chip>& chips = mV.wantChips;
            if (index >= 0 && size_t(index) < chips.size())
            {
                chips[size_t(index)].on = !chips[size_t(index)].on;
                dirty("wantChips");
                mEditsDirty = true;
            }
        });
        mEvents.on("skill", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int index = a.num(0);
            if (!(mSelf && page() == ssprofile::Page::Edit))
                return;
            std::vector<ssprofile::Chip>& chips = mV.skillChips;
            if (index >= 0 && size_t(index) < chips.size())
            {
                chips[size_t(index)].on = !chips[size_t(index)].on;
                dirty("skillChips");
                mEditsDirty = true;
            }
        });
        mEvents.on("search", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!(mSelf && page() == ssprofile::Page::Edit))
                return;
            set(mV.showInSearch, !mV.showInSearch, "showInSearch");
            mEditsDirty = true;
        });
        mEvents.on("hideAge", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!(mSelf && page() == ssprofile::Page::Edit))
                return;
            set(mV.hideAge, !mV.hideAge, "hideAge");
            mEditsDirty = true;
        });
        mEvents.on("discard", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!(mSelf && page() == ssprofile::Page::Edit))
                return;
            askDiscard(); // the dialog audit: Discard asks first (Discard never on Enter, Keep editing on Esc)
        });
        mEvents.on("save", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!(mSelf && page() == ssprofile::Page::Edit))
                return;
            save();
        });
        mEvents.on("back", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!mSelf)
                return;
            mEditsDirty = true;
            mPreview = ssprofile::previewToggle(mSelf, mPreview);
            set(mV.page, int(page()), "page");
            fillPage();
            mRefreshNow = true;
        });
    }
};

ProfileWindow* findProfile(const LLUUID& who)
{
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (w && w->kind == kKind)
            if (ProfileWindow* p = dynamic_cast<ProfileWindow*>(w))
                if (p->who() == who)
                    return p;
    return nullptr;
}
} // namespace

namespace
{
// Opens (or toggles) the profile window; run from the idle loop, never inside a click (ssNewUIShowProfile).
void showProfileNow(const LLUUID& who, const std::string& view, bool toggle);
}

bool ssNewUIShowProfile(const LLUUID& who, const std::string& view, bool toggle)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!ssroute::opensNative(kKind, windows.routeState()))
        return false; // the classic profile, as before (or inside the bypass: a classic path that needs it)
    if (who.isNull())
        return true;
    if (!LLFloaterReg::canShowInstance("profile", LLSD().with("id", who)))
        return true; // refused as the classic one would be: nothing opens
    // Opened at the next idle, never here: a profile is asked for from inside RmlUi clicks (a name, a
    // person row, a card's Profile), and opening the window there changed the document the click's own
    // data-event expression lives in while Rml::DataExpression::Run was still executing it -- the viewer
    // hung, then crashed (SIGSEGV in DataExpression::Run under ProcessMouseButtonUp), on every profile.
    doOnIdleOneTime([who, view, toggle]() { showProfileNow(who, view, toggle); });
    return true;
}

namespace
{
void showProfileNow(const LLUUID& who, const std::string& view, bool toggle)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!windows.active() || !LLFloaterReg::canShowInstance("profile", LLSD().with("id", who)))
        return;
    ProfileWindow* open = findProfile(who);
    if (toggle && open)
    {
        // open and in front: it closes (asking first); else it comes up
        if (windows.activeWindow() == open && !open->mMinimised)
        {
            if (open->closeRequested())
                windows.close(open);
            return;
        }
    }
    SSNewUIWindow* w = windows.open(kKind, who.asString(), open == nullptr);
    if (w && !view.empty())
        w->reveal(view);
}
} // namespace

bool ssNewUIProfileOpen(const LLUUID& who)
{
    // shown, as classic's isShown(): open, not minimised, not folded to its edge tab, not behind another tab
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (who.isNull() || !windows.active())
        return false;
    const ProfileWindow* p = findProfile(who);
    return p && !p->mMinimised && !windows.collapsed(p) && !windows.hiddenTab(p);
}

LLUUID ssNewUIProfileWho(const SSNewUIWindow* w)
{
    const ProfileWindow* p = dynamic_cast<const ProfileWindow*>(w);
    return p ? p->who() : LLUUID::null;
}

void ssNewUICloseProfile(const LLUUID& who)
{
    if (!SSNewUIWindows::instance().active())
        return;
    if (ProfileWindow* p = findProfile(who))
        SSNewUIWindows::instance().close(p);
}

void ssNewUIOpenClassicProfile(const LLUUID& who)
{
    if (who.isNull())
        return;
    SSNewUIClassicProfile classic;
    LLAvatarActions::showProfile(who); // (the skin's LegacyProfile picks which classic profile)
}

void ssNewUIRegisterProfile(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind    = kKind;
    k.title   = "Profile";
    k.place   = { 16.f, 40.f, ssprofile::kPanelW, ssprofile::kPanelH }; // top left, under the bar (board 9b)
    k.minW    = 360.f;
    k.minH    = 320.f;
    k.multi   = true;  // one per person
    k.restore = false; // not reopened at login (as the classic profile)
    k.make    = [](const std::string& arg) -> std::unique_ptr<SSNewUIWindow>
    {
        LLUUID who;
        if (arg.empty() || !who.set(arg, false) || who.isNull())
            who = gAgentID; // (a plain open: your own)
        return std::make_unique<ProfileWindow>(who);
    };
    windows.registerKind(k);
}
