// #703 The native Group window (boards 25 and 25b): one window per group on the window framework (ssnewuiwindow.h),
// routed from the classic group floater (ssnewuiwindowroute.h: LLGroupActions::show, a group SLURL, search, a profile's
// group row). What it shows and offers is ssnewuigrouprules.h (ssgroup, host-tested); the document is
// SSNewUIGroupDocs::kGroupRml, its model ssnewuigroupview.h.
//
// Data: the classic group window's own paths, never a new one. Reading: LLGroupMgr (sendGroupPropertiesRequest; the
// titles, sendGroupTitlesRequest, for a member) through an LLGroupMgrObserver; your membership, notices and profile
// listing from gAgent's group data; chat and snooze from LLGroupOptionsMgr; the name tag colour from LLGroupColorMap.
// Your settings apply at once, as the classic General tab's apply does (llpanelgroupgeneral.cpp): the title
// (sendGroupTitleUpdate), notices and profile listing (setUserGroupFlags), chat and snooze (setOption*), the colour
// (setGroupColor / clearGroupColor, picked in the classic colour picker). The actions are LLGroupActions' (RLVa checks
// there); the rows grey where classic would refuse (RlvActions::canStartIM, canChangeActiveGroup).
//
// Roles, Land and Experiences open the classic group floater on that tab (the routing table's bypass); so does
// "Open classic group". Creating a group stays classic.
#include "llviewerprecompiledheaders.h"

#include "ssnewuiwindow.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuigroupdocs.h"
#include "ssnewuigrouprules.h"
#include "ssnewuigroupview.h"
#include "ssnewuiavatar.h"
#include "ssnewuiavatarnames.h"
#include "ssnewuichatmarkup.h"
#include "ssnewuipersoncard.h" // ssperson::initials
#include "ssrmluiatlas.h"

#include "llaccordionctrl.h"
#include "llagent.h"
#include "llavataractions.h"
#include "llavatarnamecache.h"
#include "llcallbacklist.h"
#include "llclipboard.h"
#include "llcolorswatch.h"
#include "llfloatergroupinvite.h"
#include "llfloatergroupprofile.h"
#include "llfloaterreg.h"
#include "llgroupactions.h"
#include "llgroupcolormap.h"
#include "llgroupmgr.h"
#include "llgroupoptions.h"
#include "llagentui.h"
#include "llcachename.h"
#include "llgiveinventory.h"
#include "llinventorymodel.h"
#include "llviewerinventory.h"
#include "llviewermessage.h"
#include "message.h"
#include "llslurl.h"
#include "lltrans.h"
#include "llnotifications.h"
#include "lluictrlfactory.h"
#include "llviewercontrol.h"
#include "llviewertexture.h"
#include "llviewerwindow.h"
#include "llrootview.h"
#include "rlvactions.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <algorithm>
#include <ctime>
#include <map>
#include <memory>
#include <unordered_set>

namespace
{
constexpr F64  kRefreshPeriod = 0.25; // names, presence, your settings, the picture: 4x a second while open
constexpr char kKind[]        = "group";
constexpr float kPanelW = 540.f, kPanelH = 640.f; // board 25

// the window's menus (the view's menuKind: what the open one is for)
enum class Pop
{
    None,
    More,
    Title,
    Snooze,
    Member,
    Notice
};

void copyText(const std::string& text)
{
    if (text.empty())
        return;
    const LLWString w = utf8str_to_wstring(text);
    LLClipboard::instance().copyToClipboard(w, 0, static_cast<S32>(w.size()));
}

std::string decorator(const char* kind, const std::string& source)
{
    return source.empty() ? std::string("none") : std::string(kind) + "('" + source + "')";
}

std::string hexColour(const LLColor4& c)
{
    char hex[8];
    snprintf(hex, sizeof(hex), "#%02x%02x%02x", int(llclamp(c.mV[VRED], 0.f, 1.f) * 255.f + .5f), int(llclamp(c.mV[VGREEN], 0.f, 1.f) * 255.f + .5f),
             int(llclamp(c.mV[VBLUE], 0.f, 1.f) * 255.f + .5f));
    return hex;
}

// The name tag colour's picker: the classic colour picker, opened from one hidden swatch in the root view for the
// session (a picker left open after the window closed never points at a deleted swatch; the UI's teardown deletes it).
// Each open hands it the group it picks for.
LLColorSwatchCtrl* colourSwatch()
{
    static LLHandle<LLView> sSwatch;
    if (LLColorSwatchCtrl* s = dynamic_cast<LLColorSwatchCtrl*>(sSwatch.get()))
        return s;
    LLColorSwatchCtrl::Params p;
    p.name("group_nametag_colour");
    p.rect(LLRect(0, 1, 1, 0));
    p.can_apply_immediately(false);
    LLColorSwatchCtrl* s = LLUICtrlFactory::create<LLColorSwatchCtrl>(p);
    if (!s)
        return nullptr;
    s->setVisible(false);
    if (LLView* root = gViewerWindow ? gViewerWindow->getRootView() : nullptr)
        root->addChild(s);
    sSwatch = s->getHandle();
    return s;
}

// What a window must look at again: the top and About (`refresh`), the members list (`members`: rebuilt from the
// group's data), a name that came (`names`: rebuilt at most twice a second, a big group's names come in thousands).
struct Stale
{
    bool refresh = true, members = true, names = false;
};

// The group's data came (properties, titles, members ...): its window shows it at the next frame. (A member, not a
// base: the frame's `changed` flag and the observer's changed() would share a name.)
class GroupWatch final : public LLGroupMgrObserver
{
public:
    GroupWatch(const LLUUID& group, Stale& stale) : LLGroupMgrObserver(group), mStale(stale) {}
    void changed(LLGroupChange gc) override
    {
        mStale.refresh = true;
        if (gc == GC_MEMBER_DATA || gc == GC_ROLE_MEMBER_DATA || gc == GC_ALL)
            mStale.members = true;
    }

private:
    Stale& mStale;
};

class GroupWindow final : public SSNewUIWindow
{
public:
    explicit GroupWindow(const LLUUID& group) : mGroup(group), mWatch(group, mStale)
    {
        mV.loading = true;
        if (LLGroupMgr* g = LLGroupMgr::getInstance())
        {
            g->addObserver(&mWatch); // (its mID is the group: set by its constructor, before this)
            mObserving = true;
        }
        request();
    }
    ~GroupWindow() override
    {
        *mAlive = false;
        dropOffer();
        stopObserving();
    }

    const LLUUID& group() const { return mGroup; }

    const char* rml() const override { return SSNewUIGroupDocs::kGroupRml; }
    const char* model() const override { return "group"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return ssgroupv::bind(m, mV, mEvents.dispatcher());
    }

    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        if (now >= mNextRefresh || mStale.refresh)
        {
            mNextRefresh = now + kRefreshPeriod;
            mStale.refresh  = false;
            refresh();
        }
        if (mV.tab < int(mTabs.size()) && mTabs[size_t(mV.tab)] == ssgroup::Tab::Members)
            syncMembers(now);
        if (mV.tab < int(mTabs.size()) && mTabs[size_t(mV.tab)] == ssgroup::Tab::Notices)
            syncNotices();
        return false; // (dirty() marks the window changed)
    }
    void mediaChanged() override { mStale.refresh = true; }

    void reveal(const std::string& arg) override
    {
        if (arg == "notices" && mMember)
            setTab(ssgroup::Tab::Notices);
        else if (arg == "members" && mMember)
            setTab(ssgroup::Tab::Members);
        else if (arg == "about")
            setTab(ssgroup::Tab::About);
    }
    bool showing(const std::string& arg) const override
    {
        return (arg == "notices" && mV.tab == int(ssgroup::Tab::Notices)) || (arg == "members" && mV.tab == int(ssgroup::Tab::Members)) ||
               (arg == "about" && mV.tab == int(ssgroup::Tab::About));
    }

    // The classic "refresh" / "refresh_notices" actions (LLGroupActions::refresh, refresh_notices): asked again.
    void action(const std::string& what)
    {
        if (mTabs.empty())
            refresh(); // (a window just opened: its tabs, so a tab can be revealed now)
        if (what == "refresh" || what == "refresh_notices")
            request();
        if (what == "refresh")
            mMembersAsked = false; // (the members asked again, if the group's data lost them)
        if (what == "refresh_notices" && mNoticesAsked)
            askNotices(); // (a notice was sent: the list again)
        if (what == "show_notices" || what == "view_notices")
            reveal("notices");
        mStale.refresh = true;
    }

    void onClosed() override
    {
        *mAlive = false;
        dropOffer();
        stopObserving();
        mClosed = true;
    }

    // The notices list's reply (GroupNoticesListReply, the classic notices tab's processNotices): new ones added.
    void takeNotices(LLMessageSystem* msg)
    {
        if (!mNoticesAsked || mClosed)
            return;
        const S32 count = msg->getNumberOfBlocks("Data");
        for (S32 i = 0; i < count; ++i)
        {
            LLUUID id;
            msg->getUUID("Data", "NoticeID", id, i);
            if (id.isNull() || !mNoticeIds.insert(id).second)
                continue; // (the dummy entry of an empty list; a list that came twice)
            std::string subject, from;
            bool        attachment = false;
            U32         time       = 0;
            msg->getString("Data", "Subject", subject, i);
            msg->getString("Data", "FromName", from, i);
            msg->getBOOL("Data", "HasAttachment", attachment, i);
            msg->getU32("Data", "Timestamp", time, i);
            mNotices.push_back({ id.asString(), subject, LLCacheName::buildUsername(from), time, attachment });
        }
        mNoticesCame = true;
        fillNotices();
    }
    // A notice asked for (GroupNoticeRequest -> IM_GROUP_NOTICE_REQUESTED, LLPanelGroup::showNotice): the one this window
    // opened takes it, and its attachment's offer (answered once: taken by the attachment chip, else declined).
    bool takeNotice(const std::string& subject, const std::string& message, const std::string& itemName, LLOfferInfo* offer)
    {
        if (mClosed || mRequested.isNull() || subject != mRequestedSubject)
            return false;
        dropOffer();
        mRequested.setNull();
        mOffer     = offer;
        mOfferName = offer ? itemName : std::string();
        mOpenBody  = message;
        mOpenLoading = false;
        fillNotices();
        return true;
    }

    // The classic group floater of this group, once (the bypass), on `tab` ("" its first).
    void openClassic(const char* tab)
    {
        LLFloater* f = nullptr;
        {
            SSNewUIClassicWindow classic;
            f = LLFloaterGroupProfile::showInstance(LLSD().with("group_id", mGroup), true);
        }
        if (f && tab && *tab)
            if (LLAccordionCtrl* accordion = f->findChild<LLAccordionCtrl>("groups_accordion", true))
                accordion->expandTab(tab);
    }

private:
    LLUUID              mGroup;
    Stale               mStale; // (before mWatch: it holds a reference)
    GroupWatch          mWatch;
    ssgroupv::View      mV;
    ssparts::Events     mEvents;
    ssgroup::Facts      mFacts;
    std::vector<ssgroup::Tab> mTabs;
    bool                mMember = false, mObserving = false, mClosed = false, mAskedTitles = false;
    F64                 mNextRefresh = 0.0;
    Pop                 mPop = Pop::None;
    std::string         mPicKeep;
    std::shared_ptr<bool> mAlive = std::make_shared<bool>(true); // (a name's answer after the window went: nothing)
    // the Members tab: the group's members (ids beside their rule rows), the shown order, the filter and the search
    // as last applied, the selected one, the names asked for
    std::vector<LLUUID>          mMemIds;
    std::vector<ssgroup::Member> mMem;
    std::vector<size_t>          mMemOrder;
    ssgroup::MemberFilter        mMemFilter = ssgroup::MemberFilter::All;
    std::string                  mMemSearch;
    LLUUID                       mMemSelected;
    std::unordered_set<LLUUID>   mNamesAsked;
    bool                         mMembersAsked = false;
    F64                          mNamesNext = 0.0;
    bool                         mNamesWithUsernames = false; // the name-list option the rows were built under
    int                          mSlotsSeen = 0;
    // the Notices tab: the list as the server sent it (deduplicated), the open one, its body and its attachment's offer
    std::vector<ssgroup::Notice> mNotices;
    std::unordered_set<LLUUID>   mNoticeIds;
    bool                         mNoticesAsked = false, mNoticesCame = false, mOpenLoading = false;
    LLUUID                       mOpenNotice, mRequested;
    std::string                  mRequestedSubject, mOpenBody, mOfferName, mNoticeSearch;
    LLOfferInfo*                 mOffer = nullptr;
    std::map<LLUUID, std::string> mLocalBodies; // the notices sent from here, shown before the list has them
    LLPointer<LLViewerInventoryItem> mAttach; // the item a notice being written carries

    // ---- helpers ----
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
    std::string source(const LLUUID& id, float dp, std::string& keep, LLGLTexture::EBoostLevel boost)
    {
        if (id.isNull())
        {
            keep.clear();
            return std::string();
        }
        const F32   area = dp * dp * ratio() * ratio();
        std::string src  = SSRmlUiAtlas::instance().viewerImageSource(LLViewerTextureManager::getFetchedTexture(id, FTT_DEFAULT, true, boost), area);
        if (src.empty() && !keep.empty() && SSRmlUiAtlas::instance().touchViewerImageSource(keep, area))
            src = keep;
        keep = src;
        return src;
    }
    void stopObserving()
    {
        if (mObserving && LLGroupMgr::instanceExists())
            LLGroupMgr::getInstance()->removeObserver(&mWatch);
        mObserving = false;
    }
    // The classic group window's requests on open: its properties; a member's titles too.
    void request()
    {
        LLGroupMgr* g = LLGroupMgr::getInstance();
        if (!g || mGroup.isNull())
            return;
        g->sendGroupPropertiesRequest(mGroup);
        mAskedTitles = gAgent.isInGroup(mGroup);
        if (mAskedTitles)
            g->sendGroupTitlesRequest(mGroup);
    }
    static int defaultSnoozeMinutes()
    {
        static LLCachedControl<S32> sSnooze(gSavedSettings, "GroupSnoozeTime", 900);
        return llmax(1, S32(sSnooze) / 60);
    }
    LLGroupMgrGroupData* data() const { return LLGroupMgr::instanceExists() ? LLGroupMgr::getInstance()->getGroupData(mGroup) : nullptr; }
    std::string title() const
    {
        if (const LLGroupMgrGroupData* g = data())
            for (const LLGroupTitle& t : g->mTitles)
                if (t.mSelected)
                    return t.mTitle;
        return std::string();
    }

    ssgroup::Facts facts(const LLGroupMgrGroupData* g) const
    {
        ssgroup::Facts f;
        LLGroupData    mine;
        f.member = gAgent.getGroupData(mGroup, mine);
        if (f.member)
        {
            f.active        = gAgent.getGroupID() == mGroup;
            f.listed        = mine.mListInProfile;
            f.acceptNotices = mine.mAcceptNotices;
            f.powers        = mine.mPowers;
            if (const LLGroupOptions* o = LLGroupOptionsMgr::instance().getOptions(mGroup))
            {
                f.receiveChat   = o->mReceiveGroupChat;
                f.snoozeOnClose = o->mSnoozeOnClose;
                f.snoozeMinutes = o->mSnoozeDuration > 0 ? o->mSnoozeDuration / 60 : 0;
            }
        }
        if (g)
        {
            f.openEnrollment = g->mOpenEnrollment;
            f.maturePublish  = g->mMaturePublish;
            f.fee            = g->mMembershipFee;
        }
        f.canChangeActive = RlvActions::canChangeActiveGroup();
        f.canIM           = RlvActions::canStartIM(mGroup);
        return f;
    }

    void refresh()
    {
        LLGroupMgrGroupData* g      = data();
        const bool           loaded = g && g->isGroupPropertiesDataComplete();
        const ssgroup::Facts f      = facts(g);
        if (f.member != mMember || mTabs.empty())
        {
            // joined or left while open: the tabs (and what a member asks for) follow
            mMember = f.member;
            mTabs   = ssgroup::tabs(mMember);
            if (mMember && !mAskedTitles && LLGroupMgr::instanceExists())
            {
                LLGroupMgr::getInstance()->sendGroupTitlesRequest(mGroup);
                mAskedTitles = true;
            }
            if (size_t(mV.tab) >= mTabs.size())
                setTab(ssgroup::Tab::About);
        }
        mFacts = f;
        set(mV.loading, !loaded, "loading");

        std::string name = g ? g->mName : std::string();
        LLGroupData mine;
        if (name.empty() && gAgent.getGroupData(mGroup, mine))
            name = mine.mName;
        setTitle(name.empty() ? std::string("Group") : name);
        set(mV.name, name.empty() ? std::string("Loading...") : name, "name");
        set(mV.initials, ssperson::initials(name), "initials");
        const std::string pic = source(g ? g->mInsigniaID : LLUUID::null, 72.f, mPicKeep, LLGLTexture::BOOST_ICON);
        set(mV.picOn, !pic.empty(), "picOn");
        set(mV.pic, decorator("llphoto", pic), "pic");

        std::string founder;
        if (g && g->mFounderID.notNull())
        {
            LLAvatarName av;
            if (LLAvatarNameCache::get(g->mFounderID, &av))
                founder = ssnewui::newuiAvatarName(av, false);
        }
        set(mV.founder, founder, "founder");
        set(mV.founderId, g ? g->mFounderID.asString() : std::string(), "founderId");
        const int count = g ? g->mMemberCount : 0;
        set(mV.count, count > 0 ? ssgroup::fmtInt(count) + (count == 1 ? " member" : " members") : std::string(), "count");
        set(mV.chips, loaded ? ssgroup::chips(f, title()) : std::vector<std::string>(), "chips");

        std::vector<ssgroupv::ActRow> face;
        for (const ssgroup::Item& i : ssgroup::face(f))
            face.push_back({ ssgroup::actLabel(i.act), i.on, i.accent });
        set(mV.face, face, "face");

        // someone not in the group: the join strip (once the group's terms are known)
        set(mV.joinShown, loaded && !f.member, "joinShown");
        set(mV.joinOn, ssgroup::joinOffered(f), "joinOn");
        set(mV.joinText, ssgroup::joinText(f.openEnrollment ? f.fee : -1), "joinText");
        set(mV.joinLabel, ssgroup::joinLabel(f.fee), "joinLabel");

        // You in this group
        std::vector<ssgroupv::SetRow> rows;
        for (const ssgroup::Setting& s : ssgroup::settings(f, LLGroupColorMap::enabled()))
        {
            ssgroupv::SetRow r;
            r.label = ssgroup::settingLabel(s.kind);
            r.kind  = int(s.kind);
            r.on    = s.on;
            if (s.kind == ssgroup::SettingKind::Title)
            {
                r.value = title();
                if (r.value.empty())
                    r.value = g && !g->mTitles.empty() ? "None" : "Loading...";
            }
            else if (s.kind == ssgroup::SettingKind::Snooze)
                r.value = ssgroup::snoozeValue(s.minutes, defaultSnoozeMinutes());
            else if (s.kind == ssgroup::SettingKind::TagColour && LLGroupColorMap::instance().hasGroupColor(mGroup))
                r.swatch = hexColour(LLGroupColorMap::instance().getGroupColor(mGroup));
            rows.push_back(r);
        }
        set(mV.settings, rows, "settings");

        std::vector<ssgroupv::TabRow> tabs;
        for (ssgroup::Tab t : mTabs)
        {
            ssgroupv::TabRow r;
            r.label = ssgroup::tabLabel(t);
            if (t == ssgroup::Tab::Members && count > 0)
                r.count = ssgroup::fmtInt(count);
            if (t == ssgroup::Tab::Notices && mNoticesCame && !mNotices.empty())
                r.count = ssgroup::fmtInt(static_cast<long long>(mNotices.size()));
            tabs.push_back(r);
        }
        set(mV.tabs, tabs, "tabs");

        set(mV.charter, g ? ssnewui::chatMarkup(g->mCharter) : std::string(), "charter");
        std::vector<ssgroupv::Fact> about;
        if (loaded)
            for (const ssgroup::FactRow& r : ssgroup::aboutFacts(f, g->mShowInList))
                about.push_back({ r.label, r.value });
        set(mV.facts, about, "facts");
        set(mV.canInvite, f.member && (f.powers & ssgroup::kInvite) != 0, "canInvite");
    }

    void setTab(ssgroup::Tab t)
    {
        int index = 0;
        for (size_t i = 0; i < mTabs.size(); ++i)
            if (mTabs[i] == t)
                index = int(i);
        // as the classic tabs' activate(): showing Members or Notices asks again (a member list another window
        // cleared; a power to receive notices gained since)
        if (index != mV.tab && t == ssgroup::Tab::Members)
            mMembersAsked = false;
        if (index != mV.tab && t == ssgroup::Tab::Notices)
            mNoticesAsked = false;
        set(mV.tab, index, "tab");
    }

    // ---- Notices (the classic notices tab: LLPanelGroupNotices) ----
    // A held attachment offer is answered once: declined when another notice opens or the window goes.
    void dropOffer()
    {
        if (mOffer)
            mOffer->forceResponse(IOR_DECLINE);
        mOffer = nullptr;
        mOfferName.clear();
    }
    // As the classic tab: the list asked for when it shows (with the power to receive), again on refresh.
    void askNotices()
    {
        mNoticesAsked = true;
        mNotices.clear();
        mNoticeIds.clear();
        mNoticesCame = false;
        if (ssgroup::canRead(mFacts.powers))
        {
            LLMessageSystem* msg = gMessageSystem;
            msg->newMessage("GroupNoticesListRequest");
            msg->nextBlock("AgentData");
            msg->addUUID("AgentID", gAgent.getID());
            msg->addUUID("SessionID", gAgent.getSessionID());
            msg->nextBlock("Data");
            msg->addUUID("GroupID", mGroup);
            gAgent.sendReliableMessage();
        }
        fillNotices();
    }
    void syncNotices()
    {
        if (!mNoticesAsked && mMember)
            askNotices();
        if (mV.nSearch != mNoticeSearch)
            fillNotices();
        set(mV.sendOn, ssgroup::sendable(mV.cSubject), "sendOn");
    }
    static std::string noticeTime(U32 t)
    {
        const std::time_t tt = std::time_t(t);
        const std::tm*    lt = std::localtime(&tt);
        if (!lt)
            return std::string();
        const int h = lt->tm_hour % 12 ? lt->tm_hour % 12 : 12;
        char      out[16];
        snprintf(out, sizeof(out), "%d:%02d %s", h, lt->tm_min, lt->tm_hour < 12 ? "AM" : "PM");
        return out;
    }
    static std::string noticeWhen(U32 t)
    {
        static const char* kMonths[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
        const std::time_t tt = std::time_t(t), now = std::time(nullptr);
        std::tm           a{}, b{};
        if (const std::tm* x = std::localtime(&tt))
            a = *x;
        if (const std::tm* x = std::localtime(&now))
            b = *x;
        const long days = ssgroup::daysFromCivil(b.tm_year + 1900, b.tm_mon + 1, b.tm_mday) - ssgroup::daysFromCivil(a.tm_year + 1900, a.tm_mon + 1, a.tm_mday);
        std::string date = std::string(kMonths[std::clamp(a.tm_mon, 0, 11)]) + " " + std::to_string(a.tm_mday);
        if (a.tm_year != b.tm_year)
            date += ", " + std::to_string(a.tm_year + 1900);
        return ssgroup::noticeWhen(int(days), noticeTime(t), date);
    }
    void fillNotices()
    {
        mNoticeSearch = mV.nSearch;
        std::vector<ssgroupv::NoticeRow> rows;
        for (size_t i : ssgroup::noticeOrder(mNotices, mNoticeSearch))
        {
            const ssgroup::Notice& n = mNotices[i];
            ssgroupv::NoticeRow    r;
            r.subject = n.subject;
            r.from    = n.from;
            r.when    = noticeWhen(n.time);
            r.id      = n.id;
            r.open    = mOpenNotice.notNull() && n.id == mOpenNotice.asString();
            if (r.open)
            {
                r.loading    = mOpenLoading;
                r.body       = mOpenBody;
                r.attachment = mOfferName;
                r.attachOn   = mOffer != nullptr;
            }
            rows.push_back(r);
        }
        set(mV.notices, rows, "notices");
        const bool reads = ssgroup::canRead(mFacts.powers);
        set(mV.nLoading, reads && mNoticesAsked && !mNoticesCame, "nLoading");
        set(mV.nEmpty, std::string(!reads ? "Your role does not receive this group's notices." : !mNoticeSearch.empty() ? "No notice matches." : "No notices yet."), "nEmpty");
        set(mV.canSend, ssgroup::canSend(mFacts.powers), "canSend");
    }
    // A notice's card: opened (GroupNoticeRequest: its body and attachment come as IM_GROUP_NOTICE_REQUESTED), or closed.
    void openNotice(const LLUUID& id)
    {
        if (id == mOpenNotice)
        {
            mOpenNotice.setNull();
            mRequested.setNull(); // (closed: its reply, if it still comes, is not taken)
            fillNotices();
            return;
        }
        dropOffer(); // (as classic: the previous notice's offer declined)
        mRequested.setNull();
        mOpenNotice  = id;
        if (const auto local = mLocalBodies.find(id); local != mLocalBodies.end())
        {
            // one you sent from here: no server id to ask for; it shows what you wrote
            mOpenBody    = local->second;
            mOpenLoading = false;
            fillNotices();
            return;
        }
        mOpenBody.clear();
        mOpenLoading = true;
        mRequested   = id;
        mRequestedSubject.clear();
        for (const ssgroup::Notice& n : mNotices)
            if (n.id == id.asString())
                mRequestedSubject = n.subject;
        LLMessageSystem* msg = gMessageSystem;
        msg->newMessage("GroupNoticeRequest");
        msg->nextBlock("AgentData");
        msg->addUUID("AgentID", gAgent.getID());
        msg->addUUID("SessionID", gAgent.getSessionID());
        msg->nextBlock("Data");
        msg->addUUID("GroupNoticeID", id);
        gAgent.sendReliableMessage();
        fillNotices();
    }
    void sendNotice()
    {
        if (!ssgroup::canSend(mFacts.powers) || !ssgroup::sendable(mV.cSubject))
            return;
        send_group_notice(mGroup, mV.cSubject, mV.cBody, mAttach.get());
        // as classic: the notice shows at once (yours, now); the list's own copy comes with the next refresh
        std::string me;
        LLAgentUI::buildFullname(me);
        const LLUUID local = LLUUID::generateNewID();
        mNoticeIds.insert(local);
        mLocalBodies[local] = mV.cBody;
        mNotices.push_back({ local.asString(), mV.cSubject, me, U32(std::time(nullptr)), mAttach.notNull() });
        endCompose();
    }
    void endCompose()
    {
        set(mV.composing, false, "composing");
        set(mV.cSubject, std::string(), "cSubject");
        set(mV.cBody, std::string(), "cBody");
        mAttach = nullptr;
        set(mV.cAttach, std::string(), "cAttach");
        fillNotices();
    }
    // An inventory item dropped on the window while a notice is being written: its attachment (the classic drop
    // target's rules: your own item, one the group can be given).
    void inventoryDrop(bool drop, EDragAndDropType type, void* cargo, EAcceptance* accept) override
    {
        *accept = ACCEPT_NO;
        if (!mV.composing || !cargo || type == DAD_CATEGORY || type == DAD_NONE)
            return;
        LLViewerInventoryItem* item = static_cast<LLViewerInventoryItem*>(cargo);
        switch (type)
        {
            case DAD_TEXTURE: case DAD_SOUND: case DAD_LANDMARK: case DAD_SCRIPT: case DAD_OBJECT: case DAD_NOTECARD:
            case DAD_CLOTHING: case DAD_BODYPART: case DAD_ANIMATION: case DAD_GESTURE: case DAD_CALLINGCARD: case DAD_MESH:
            case DAD_SETTINGS: case DAD_MATERIAL:
                if (!gInventory.getItem(item->getUUID()) || !LLGiveInventory::isInventoryGroupGiveAcceptable(item))
                    return;
                *accept = ACCEPT_YES_COPY_SINGLE;
                if (drop)
                {
                    mAttach = item;
                    set(mV.cAttach, item->getName(), "cAttach");
                }
                return;
            default:
                return;
        }
    }

    // ---- Members (the classic members tab's data and rules: LLPanelGroupMembersSubTab) ----
    static constexpr float kRowDp = 36.f;
    static const std::string& onlineWord()
    {
        static const std::string sOnline = LLTrans::getString("group_member_status_online"); // (LLGroupMemberData's)
        return sOnline;
    }
    static ssgroup::Day today()
    {
        const std::time_t t  = std::time(nullptr);
        const std::tm*    lt = std::localtime(&t);
        return lt ? ssgroup::Day{ lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday } : ssgroup::Day{ 1970, 1, 1 };
    }
    // As the classic members tab on its first show: the members (the whole list, as classic's default without
    // UseGroupMemberPagination) and their roles, unless the group's data has them.
    void askMembers()
    {
        if (mMembersAsked || !mMember || !LLGroupMgr::instanceExists())
            return;
        mMembersAsked          = true;
        LLGroupMgr*          m = LLGroupMgr::getInstance();
        LLGroupMgrGroupData* g = data();
        if (!g || (!g->isMemberDataComplete() && !g->isMemberDataPending()))
        {
            static LLCachedControl<bool> sPaged(gSavedSettings, "UseGroupMemberPagination", false);
            m->sendCapGroupMembersRequest(mGroup, sPaged() ? 50 : 0, 0);
        }
        if (!g || !g->isRoleMemberDataComplete())
            m->sendGroupRoleMembersRequest(mGroup);
        mStale.members = true;
    }
    void syncMembers(F64 now)
    {
        askMembers();
        if (ssnewui::newuiShowUsernames() != mNamesWithUsernames)
            mStale.names = true; // (the name-list option changed: the rows follow it live)
        if (mStale.members || (mStale.names && now >= mNamesNext))
        {
            mNamesNext = now + 0.5;
            rebuildMembers();
        }
        else if (mV.mSearch != mMemSearch)
            orderMembers();
        else if (visibleRows("mlist", kRowDp, 200) != mSlotsSeen)
            fillMembers(); // (resized, or the list just showed)
    }
    void rebuildMembers()
    {
        mStale.members = mStale.names = false;
        mNamesWithUsernames = ssnewui::newuiShowUsernames();
        mMemIds.clear();
        mMem.clear();
        std::vector<LLUUID> ask;
        if (LLGroupMgrGroupData* g = data())
        {
            mMemIds.reserve(g->mMembers.size());
            mMem.reserve(g->mMembers.size());
            for (const auto& [id, md] : g->mMembers)
            {
                if (!md)
                    continue;
                LLAvatarName av;
                std::string  name;
                if (LLAvatarNameCache::get(id, &av))
                    name = ssnewui::newuiAvatarName(av, mNamesWithUsernames);
                else if (mNamesAsked.insert(id).second)
                    ask.push_back(id);
                mMemIds.push_back(id);
                mMem.push_back({ name, md->getTitle(), md->getOnlineStatus(), md->isOwner() });
            }
        }
        const std::weak_ptr<bool> alive = mAlive;
        for (const LLUUID& id : ask)
            LLAvatarNameCache::get(id, [this, alive](const LLUUID&, const LLAvatarName&)
                                   {
                                       if (const std::shared_ptr<bool> a = alive.lock(); a && *a)
                                           mStale.names = true;
                                   });
        orderMembers();
    }
    void orderMembers()
    {
        mMemSearch = mV.mSearch;
        mMemOrder  = ssgroup::memberOrder(mMem, mMemFilter, mMemSearch, onlineWord());
        size_t online = 0, owners = 0;
        for (const ssgroup::Member& m : mMem)
        {
            online += m.status == onlineWord();
            owners += m.owner;
        }
        set(mV.mFilters,
            std::vector<ssgroupv::FilterChip>{ { ssgroup::filterLabel(ssgroup::MemberFilter::All, mMem.size()), mMemFilter == ssgroup::MemberFilter::All },
                                               { ssgroup::filterLabel(ssgroup::MemberFilter::Online, online), mMemFilter == ssgroup::MemberFilter::Online },
                                               { ssgroup::filterLabel(ssgroup::MemberFilter::Owners, owners), mMemFilter == ssgroup::MemberFilter::Owners } },
            "mFilters");
        LLGroupMgrGroupData* g       = data();
        const bool           loading = mMem.empty() && (!g || !g->isMemberDataComplete());
        set(mV.mLoading, loading, "mLoading");
        set(mV.mEmpty, std::string(loading ? "Loading members..." : !mMemSearch.empty() ? "No one matches." : "No one here."), "mEmpty");
        fillMembers();
    }
    // The rows in view (a fixed pool of slots, SSNewUIScroll: a big group never builds a row per member).
    void fillMembers()
    {
        mSlotsSeen               = visibleRows("mlist", kRowDp, 200);
        const SSNewUIScroll was  = mV.mScroll;
        mV.mScroll.update(int(mMemOrder.size()), mSlotsSeen);
        const size_t pool = size_t(mV.mScroll.fit) + 1;
        std::vector<ssgroupv::MemRow> rows(std::max(pool, mV.members.size()));
        const ssgroup::Day day = today();
        for (size_t k = 0; k < pool; ++k)
        {
            const size_t at = size_t(mV.mScroll.first) + k;
            if (at >= mMemOrder.size())
                break;
            const size_t           i = mMemOrder[at];
            const ssgroup::Member& m = mMem[i];
            ssgroupv::MemRow&      r = rows[k];
            r.name     = m.name.empty() ? std::string("Loading...") : m.name;
            r.sub      = ssgroup::memberSub(m);
            r.when     = ssgroup::memberWhen(m.status, onlineWord(), day);
            // (the picture's initials come from the display name alone, never the appended " (user.name)")
            r.initials = ssperson::initials(mNamesWithUsernames ? m.name.substr(0, m.name.rfind(" (")) : m.name);
            r.id       = mMemIds[i].asString();
            r.online   = m.status == onlineWord();
            r.used     = true;
            r.selected = mMemIds[i] == mMemSelected;
            r.top      = float(k) * kRowDp;
        }
        set(mV.members, rows, "members");
        if (was.count != mV.mScroll.count)
            dirty("mCount");
        if (was.thumbTop != mV.mScroll.thumbTop)
            dirty("mThumbTop");
        if (was.thumbH != mV.mScroll.thumbH)
            dirty("mThumbH");
    }
    // A member's menu at the pointer (ssgroup::memberMenu: the classic members tab's eject / ban / role rules).
    void openMemberMenu(const LLUUID& id, const Rml::Event& e)
    {
        bool targetOwner = false, agentOwner = false;
        if (LLGroupMgrGroupData* g = data())
        {
            if (const auto it = g->mMembers.find(id); it != g->mMembers.end() && it->second)
                targetOwner = it->second->isOwner();
            if (const auto me = g->mMembers.find(gAgentID); me != g->mMembers.end() && me->second)
                agentOwner = me->second->isOwner();
        }
        std::vector<ssparts::MenuRow> view;
        for (const ssgroup::MItem& i : ssgroup::memberMenu(id == gAgentID, targetOwner, agentOwner, mFacts.powers))
        {
            const ssgroup::MAct a = i.act;
            view.push_back(menuRow(ssgroup::actLabel(a), i.on, i.groupStart, i.bad, [this, a, id]() { if (!mClosed) memberAct(a, id); }));
        }
        openMenuAtPointer(Pop::Member, std::move(view), 200.f, e);
    }
    void memberAct(ssgroup::MAct a, const LLUUID& id)
    {
        switch (a)
        {
            case ssgroup::MAct::Profile:    LLAvatarActions::showProfile(id); break;
            case ssgroup::MAct::Message:    LLAvatarActions::startIM(id); break;
            case ssgroup::MAct::AssignRole: openClassic("group_roles_tab"); break;
            case ssgroup::MAct::Eject:
            case ssgroup::MAct::Ban:        askRemove(a, id); break;
        }
    }
    // Eject / Ban asked in the window (the destroying answer red, never the default; Cancel is), then the classic
    // members tab's calls (handleEjectMembers, handleBanMember).
    void askRemove(ssgroup::MAct a, const LLUUID& id)
    {
        if (asking())
            return;
        LLAvatarName              av;
        const ssgroup::RemoveWords w = ssgroup::removeWords(a, LLAvatarNameCache::get(id, &av) ? ssnewui::newuiAvatarName(av, false) : std::string(), mV.name);
        ssparts::Question q;
        q.title   = w.title;
        q.message = w.message;
        q.buttons = { { "remove", w.button, false, false, true }, { "cancel", "Cancel", true, true, false } };
        q.answer  = [this, a, id](int i) { if (i == 0 && !mClosed) removeMember(a, id); };
        ask(std::move(q));
    }
    void removeMember(ssgroup::MAct a, const LLUUID& id)
    {
        LLGroupMgrGroupData* g = data();
        if (!g || !LLGroupMgr::instanceExists())
            return;
        uuid_vec_t ids{ id }; // (sendGroupMemberEjects takes it to change)
        if (a == ssgroup::MAct::Ban)
        {
            g->createBanEntry(id, LLGroupBanData());
            LLGroupMgr::getInstance()->sendGroupBanRequest(LLGroupMgr::REQUEST_POST, mGroup, LLGroupMgr::BAN_CREATE, ids);
        }
        LLSD args; // (the classic members tab's sendEjectNotifications)
        args["AVATAR_NAME"] = LLSLURL("agent", id, "completename").getSLURLString();
        args["GROUP_NAME"]  = g->mName;
        LLNotifications::instance().add(LLNotification::Params("EjectAvatarFromGroup").substitutions(args));
        LLGroupMgr::sendGroupMemberEjects(mGroup, ids);
        if (mMemSelected == id)
            mMemSelected.setNull();
        mStale.members = true;
    }

    // ---- the actions ----
    void act(ssgroup::Act a)
    {
        switch (a)
        {
            case ssgroup::Act::Chat:        LLGroupActions::startIM(mGroup); break;
            case ssgroup::Act::Call:        LLGroupActions::startCall(mGroup); break;
            case ssgroup::Act::Notices:     setTab(ssgroup::Tab::Notices); break;
            case ssgroup::Act::CopyKey:     copyText(mGroup.asString()); break;
            case ssgroup::Act::CopyLink:    copyText(LLSLURL("group", mGroup, "about").getSLURLString()); break;
            case ssgroup::Act::Activate:    LLGroupActions::activate(mGroup); break;
            case ssgroup::Act::Deactivate:  LLGroupActions::activate(LLUUID::null); break;
            case ssgroup::Act::Invite:      LLFloaterGroupInvite::showForGroup(mGroup, NULL, false); break;
            case ssgroup::Act::Snooze:      LLGroupActions::snoozeIM(mGroup); break;
            case ssgroup::Act::OpenClassic: openClassic(""); break;
            case ssgroup::Act::Leave:       LLGroupActions::leave(mGroup); break; // (classic asks, with its fee warning)
        }
        mStale.refresh = true; // (the active group changes when the region answers: a later refresh shows it)
    }

    // ---- your settings, applied at once (the classic General tab's apply) ----
    void toggleSetting(ssgroup::SettingKind k)
    {
        const ssgroup::Facts& f = mFacts;
        if (!f.member)
            return;
        switch (k)
        {
            case ssgroup::SettingKind::ReceiveNotices: gAgent.setUserGroupFlags(mGroup, !f.acceptNotices, f.listed); break;
            case ssgroup::SettingKind::ShowInProfile:  gAgent.setUserGroupFlags(mGroup, f.acceptNotices, !f.listed); break;
            case ssgroup::SettingKind::ReceiveChat:    LLGroupOptionsMgr::instance().setOptionReceiveChat(mGroup, !f.receiveChat); break;
            case ssgroup::SettingKind::Snooze:         LLGroupOptionsMgr::instance().setOptionSnoozeOnClose(mGroup, !f.snoozeOnClose); break;
            case ssgroup::SettingKind::Title:
            case ssgroup::SettingKind::TagColour:      return; // (their own controls)
        }
        refresh();
    }
    void pickColour()
    {
        LLColorSwatchCtrl* swatch = colourSwatch();
        if (!swatch || !LLGroupColorMap::enabled())
            return;
        const LLUUID group = mGroup;
        auto apply = [group, swatch](LLUICtrl*, const LLSD&) { LLGroupColorMap::instance().setGroupColor(group, swatch->get()); };
        swatch->setCommitCallback(apply);
        swatch->setOnSelectCallback(apply);
        swatch->setOnCancelCallback([](LLUICtrl*, const LLSD&) {}); // (nothing was applied while picking)
        swatch->set(LLGroupColorMap::instance().hasGroupColor(group) ? LLGroupColorMap::instance().getGroupColor(group) : LLColor4::white);
        swatch->showPicker(true);
    }

    // ---- its menus (the window's, decision 26) ----
    static ssparts::MenuRow menuRow(const std::string& label, bool on, bool sep, bool bad, std::function<void()> run, bool check = false)
    {
        ssparts::MenuRow r;
        r.label = label;
        r.off   = !on;
        r.sep   = sep;
        r.bad   = bad;
        r.check = check;
        r.on    = check;
        r.run   = std::move(run);
        return r;
    }
    bool menuFor(Pop kind) const { return menuOpen() && mPop == kind; }
    void openMenuAtPointer(Pop kind, std::vector<ssparts::MenuRow> rows, float width, const Rml::Event& e)
    {
        if (!doc || rows.empty())
            return;
        const float r = ratio();
        mPop          = kind;
        set(mV.menuKind, int(kind), "menuKind");
        showMenu(std::move(rows), (e.GetParameter<float>("mouse_x", 0.f) - doc->GetAbsoluteLeft()) / r,
                 (e.GetParameter<float>("mouse_y", 0.f) - doc->GetAbsoluteTop()) / r, {}, width);
    }
    // Opens `rows` `width` dp wide under `at` (`right`: its right edge at the element's).
    void openMenuAt(Pop kind, std::vector<ssparts::MenuRow> rows, float width, Rml::Element* at, bool right)
    {
        if (!doc || !at || rows.empty())
            return;
        const float r    = ratio();
        const float left = (at->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / r;
        const float x    = right ? left + at->GetOffsetWidth() / r - width : left;
        const float y    = (at->GetAbsoluteTop() - doc->GetAbsoluteTop() + at->GetOffsetHeight()) / r + 4.f;
        mPop             = kind;
        set(mV.menuKind, int(kind), "menuKind");
        showMenu(std::move(rows), x, y, {}, width);
    }
    void openMore(Rml::Element* at)
    {
        std::vector<ssparts::MenuRow> view;
        for (const ssgroup::Item& i : ssgroup::more(mFacts))
        {
            const ssgroup::Act a = i.act;
            view.push_back(menuRow(ssgroup::actLabel(a), i.on, i.groupStart, i.bad, [this, a]() { if (!mClosed) act(a); }));
        }
        openMenuAt(Pop::More, std::move(view), 212.f, at, true);
    }
    void openTitles(Rml::Element* at)
    {
        const LLGroupMgrGroupData* g = data();
        if (!g || !mFacts.member)
            return;
        std::vector<ssparts::MenuRow> view;
        for (const LLGroupTitle& t : g->mTitles)
        {
            const LLUUID role = t.mRoleID;
            view.push_back(menuRow(t.mTitle.empty() ? std::string("(none)") : t.mTitle, true, false, false, [this, role]()
                                   {
                                       if (!mClosed && LLGroupMgr::instanceExists())
                                           LLGroupMgr::getInstance()->sendGroupTitleUpdate(mGroup, role); // (updates the titles' mark)
                                       mStale.refresh = true;
                                   }, t.mSelected));
        }
        openMenuAt(Pop::Title, std::move(view), 220.f, at, true);
    }
    void openSnooze(Rml::Element* at)
    {
        const int def = defaultSnoozeMinutes();
        std::vector<ssparts::MenuRow> view;
        for (int minutes : ssgroup::kSnoozeChoices)
            view.push_back(menuRow(ssgroup::snoozeChoiceLabel(minutes, def), true, false, false, [this, minutes]()
                                   {
                                       if (mClosed)
                                           return;
                                       // (as the classic spinner: stored in seconds, -1 the GroupSnoozeTime setting's)
                                       LLGroupOptionsMgr::instance().setOptionSnoozeDuration(mGroup, minutes > 0 ? minutes * 60 : -1);
                                       mStale.refresh = true;
                                   }, minutes == mFacts.snoozeMinutes));
        openMenuAt(Pop::Snooze, std::move(view), 180.f, at, true);
    }

    // A menu button (pressed, not clicked: .wmenukeep): its menu toggles.
    template <typename Open> void menuButton(Rml::Event& e, Pop kind, Open open)
    {
        const int button = buttonOf(e);
        e.StopPropagation(); // (the body's press would close what this opens)
        if (button != 0)
            return;
        if (menuFor(kind))
            closeMenu();
        else
            open(e.GetCurrentElement());
    }

    void addEvents()
    {
        mEvents.guard([this](Rml::Event&) { return !mClosed; });
        mEvents.on("body", [](Rml::Event&, const ssparts::EvArgs&) {}); // (a press anywhere: the frame closes an open menu)
        mEvents.onLeft("founder", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            const LLUUID founder(mV.founderId);
            if (founder.notNull())
                LLAvatarActions::showProfile(founder);
        });
        mEvents.onLeft("join", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (ssgroup::joinOffered(mFacts))
                LLGroupActions::join(mGroup); // (classic asks, with the fee)
        });
        mEvents.on("more", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, Pop::More, [this](Rml::Element* at) { openMore(at); }); });
        mEvents.onLeft("act", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const std::vector<ssgroup::Item> face = ssgroup::face(mFacts);
            const int                        i    = a.num(0);
            if (i >= 0 && size_t(i) < face.size() && face[size_t(i)].on)
                act(face[size_t(i)].act);
        });
        mEvents.onLeft("set", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            for (Rml::Element* t = e.GetTargetElement(); t; t = t->GetParentNode())
                if (t->IsClassSet("cpb"))
                    return; // (the title's or the snooze's menu button: its press opened the menu, its click is no toggle)
            const int i = a.num(0);
            if (i >= 0 && size_t(i) < mV.settings.size())
                toggleSetting(ssgroup::SettingKind(mV.settings[size_t(i)].kind));
        });
        mEvents.on("title", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, Pop::Title, [this](Rml::Element* at) { openTitles(at); }); });
        mEvents.on("snooze", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, Pop::Snooze, [this](Rml::Element* at) { openSnooze(at); }); });
        mEvents.onLeft("colour", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            e.StopPropagation(); // (the row's click is not a toggle)
            pickColour();
        });
        mEvents.onLeft("colourClear", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            e.StopPropagation();
            LLGroupColorMap::instance().clearGroupColor(mGroup);
            mStale.refresh = true;
        });
        mEvents.onLeft("tab", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i < 0 || size_t(i) >= mTabs.size())
                return;
            const ssgroup::Tab t = mTabs[size_t(i)];
            if (t == ssgroup::Tab::Roles)
                openClassic("group_roles_tab");
            else if (t == ssgroup::Tab::Land)
                openClassic("group_land_tab");
            else if (t == ssgroup::Tab::Experiences)
                openClassic("group_experiences_tab");
            else
                setTab(t);
        });
        mEvents.onLeft("invite", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mV.canInvite)
                LLFloaterGroupInvite::showForGroup(mGroup, NULL, false);
        });
        // the Members tab
        mEvents.onLeft("mFilter", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i < 0 || i > int(ssgroup::MemberFilter::Owners))
                return;
            mMemFilter          = ssgroup::MemberFilter(i);
            mV.mScroll.first    = 0;
            orderMembers();
        });
        mEvents.on("mScroll", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (a.empty())
                return;
            mV.mScroll.first += a.real(0) > 0 ? 3 : -3;
            fillMembers();
        });
        mEvents.on("mPress", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            const int button = buttonOf(e);
            const LLUUID id(a.str(1));
            if (id.isNull() || button > 1)
                return;
            e.StopPropagation(); // (the body's press would close what this opens)
            mMemSelected = id;
            fillMembers();
            if (button == 1)
                openMemberMenu(id, e);
        });
        mEvents.onLeft("mOpen", [](Rml::Event&, const ssparts::EvArgs& a)
        {
            const LLUUID id(a.str(1));
            if (id.notNull())
                LLAvatarActions::showProfile(id);
        });
        // the Notices tab
        mEvents.onLeft("newNotice", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!ssgroup::canSend(mFacts.powers))
                return;
            dropOffer(); // (as classic's New notice)
            mOpenNotice.setNull();
            set(mV.composing, true, "composing");
            fillNotices();
        });
        mEvents.onLeft("notice", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            for (Rml::Element* t = e.GetTargetElement(); t; t = t->GetParentNode())
                if (t->IsClassSet("achip"))
                    return; // (the attachment chip: its own event)
            const int i = a.num(0);
            if (i >= 0 && size_t(i) < mV.notices.size())
                openNotice(LLUUID(mV.notices[size_t(i)].id));
        });
        mEvents.onLeft("attach", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation();
            const int i = a.num(0);
            if (!mOffer || i < 0 || size_t(i) >= mV.notices.size() || !mV.notices[size_t(i)].open)
                return;
            mOffer->forceResponse(IOR_SHOW); // (Show takes a notice's attachment; the offer is gone after its answer)
            mOffer = nullptr;
            fillNotices();
        });
        mEvents.on("cEdit", [this](Rml::Event&, const ssparts::EvArgs&) { set(mV.sendOn, ssgroup::sendable(mV.cSubject), "sendOn"); });
        mEvents.onLeft("cAttachClear", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            mAttach = nullptr;
            set(mV.cAttach, std::string(), "cAttach");
        });
        mEvents.onLeft("cCancel", [this](Rml::Event&, const ssparts::EvArgs&) { endCompose(); });
        mEvents.onLeft("cSend", [this](Rml::Event&, const ssparts::EvArgs&) { sendNotice(); });
    }
};

GroupWindow* findGroup(const LLUUID& group)
{
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (w && w->kind == kKind)
            if (GroupWindow* g = dynamic_cast<GroupWindow*>(w))
                if (g->group() == group)
                    return g;
    return nullptr;
}

// Opens (or toggles) the group's window; run from the idle loop, never inside a click (ssNewUIShowGroup).
void showGroupNow(const LLUUID& group, const std::string& action, bool toggle)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!windows.active() || !LLFloaterReg::canShowInstance("group_profile", LLSD(group)))
        return;
    GroupWindow* open = findGroup(group);
    if (toggle && open && windows.activeWindow() == open && !open->mMinimised)
    {
        if (open->closeRequested())
            windows.close(open);
        return;
    }
    SSNewUIWindow* w = windows.open(kKind, group.asString(), open == nullptr);
    if (GroupWindow* g = dynamic_cast<GroupWindow*>(w))
        g->action(action);
}
} // namespace

bool ssNewUIShowGroup(const LLUUID& group, const std::string& action, bool toggle)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!ssroute::opensNative(kKind, windows.routeState()))
        return false; // the classic group floater, as before (or inside the bypass: "Open classic group")
    if (group.isNull() || action == "create")
        return false; // creating a group stays classic
    if (action == "close")
    {
        ssNewUICloseGroup(group);
        return true;
    }
    if (action == "refresh" || action == "refresh_notices")
    {
        ssNewUIGroupAction(group, action); // (classic refreshes a shown floater only: nothing opens)
        return true;
    }
    if (!LLFloaterReg::canShowInstance("group_profile", LLSD(group)))
        return true; // refused as the classic one would be (RLVa): nothing opens
    // Opened at the next idle, never here: a group is asked for from inside RmlUi clicks (a profile's group row), and
    // opening a window there changes documents while the click's data-event expression still runs (ssNewUIShowProfile).
    doOnIdleOneTime([group, action, toggle]() { showGroupNow(group, action, toggle); });
    return true;
}

bool ssNewUIGroupAction(const LLUUID& group, const std::string& action)
{
    if (!SSNewUIWindows::instance().active())
        return false;
    GroupWindow* g = findGroup(group);
    if (g)
        g->action(action);
    return g != nullptr;
}

void ssNewUICloseGroup(const LLUUID& group)
{
    if (!SSNewUIWindows::instance().active())
        return;
    if (GroupWindow* g = findGroup(group))
        SSNewUIWindows::instance().close(g);
}

void ssNewUIGroupNoticesReply(LLMessageSystem* msg)
{
    if (!msg || !SSNewUIWindows::instance().active())
        return;
    LLUUID group;
    msg->getUUID("AgentData", "GroupID", group);
    if (GroupWindow* g = findGroup(group))
        g->takeNotices(msg);
}

bool ssNewUIGroupNotice(const LLUUID& group, const std::string& subject, const std::string& message, const std::string& itemName,
                        LLOfferInfo* offer)
{
    if (!SSNewUIWindows::instance().active())
        return false;
    GroupWindow* g = findGroup(group);
    return g && g->takeNotice(subject, message, itemName, offer);
}

void ssNewUIOpenClassicGroup(SSNewUIWindow* w)
{
    GroupWindow* g = dynamic_cast<GroupWindow*>(w);
    if (!g)
        return;
    const LLUUID group = g->group();
    SSNewUIWindows::instance().close(g);
    SSNewUIClassicWindow classic;
    LLFloaterGroupProfile::showInstance(LLSD().with("group_id", group), true);
}

void ssNewUIRegisterGroup(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind    = kKind;
    k.title   = "Group";
    k.place   = { 16.f, 40.f, kPanelW, kPanelH }; // top left, under the bar (board 25)
    k.minW    = 400.f;
    k.minH    = 360.f;
    k.multi   = true;  // one per group
    k.restore = false; // not reopened at login (as the classic group floater)
    k.make    = [](const std::string& arg) -> std::unique_ptr<SSNewUIWindow>
    {
        LLUUID group;
        if (arg.empty() || !group.set(arg, false) || group.isNull())
            return nullptr;
        return std::make_unique<GroupWindow>(group);
    };
    windows.registerKind(k);
}
