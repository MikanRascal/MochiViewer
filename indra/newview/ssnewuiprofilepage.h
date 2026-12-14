// #703 The Profile panel's rules (board 9b, decision 7, rules 4.10, 6.3, 7.9 and 8.4): what the page shows
// and offers, what a change is and what Save sends, when closing asks first. Std-only, host-tested
// (scripts/check/test_newui_profile.cpp, check newui-profile); drawn by ssnewuiprofile.cpp
// (SSNewUIProfileDocs::kProfileRml).
//
// One person has one page. The top is the person card grown up: the round picture (88 dp) with the
// presence dot, the name (a friend's in the friend colour, the friend icon too while SLFriendIcon is on), the user name followed by Copy (UUID, User
// name, Name, SLurl, Web profile link, each row showing what it copies), the birth date and age, the
// partner. Under it the card's actions in the card's order, Message filled, Profile dropped (this is it),
// Show on map only for a friend who lets you find them; the more button holds Add friend, Open classic
// profile (Classifieds and the web feed live only there, rule 1.3), then the last group: Remove friend,
// Block, Report (rule 8.4). Tabs: About, Picks, Groups, First life, Notes, and on a friend's page Permissions (the
// friendship switches); no counts (rule 6.3).
//
// Your own page is the same page and looks editable: Change picture and Preview as others for actions,
// every field visible with its name above it. A changed field shows in the footer ("Changed: About you")
// with Discard and Save; closing with unsaved changes asks the classic question first. Preview as others
// shows the page read-only, as others see it, under a bar with Back to editing.
#pragma once

#include "ssnewuiparts.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace ssprofile
{
// ---- sizes (dp): board 9b ----
constexpr float kPanelW    = 468.f; // the panel's default size
constexpr float kPanelH    = 540.f;
constexpr float kPictureDp = 88.f;  // the round picture
constexpr float kNameDp    = 20.f;  // the name's font size
constexpr float kOwnPictureDp = 48.f; // your own page's picture (the board's inset)

// ---- tabs ----
enum class Tab
{
    About,
    Picks,
    Groups,
    FirstLife,
    Notes,
    Permissions // a friend's page only: the friendship switches (the owner, 2026-11-30), last so the others keep their places
};
constexpr int kTabs = 6;

inline const char* tabLabel(Tab t)
{
    switch (t)
    {
        case Tab::About: return "About";
        case Tab::Picks: return "Picks";
        case Tab::Groups: return "Groups";
        case Tab::FirstLife: return "First life";
        case Tab::Notes: return "Notes";
        case Tab::Permissions: return "Permissions";
    }
    return "About";
}

// A saved or passed number: anything else is About.
inline Tab clampTab(int v) { return v >= 0 && v < kTabs ? Tab(v) : Tab::About; }

// Whether a page shows tab `t`: Permissions only on a friend's page (not your own).
inline bool tabShown(Tab t, bool self, bool friendship)
{
    return t != Tab::Permissions || (friendship && !self);
}

// The tabs a page has (yours too: notes on yourself are allowed, as classic), in order: a friend's adds Permissions last.
inline std::vector<Tab> tabs(bool self, bool friendship)
{
    std::vector<Tab> out = { Tab::About, Tab::Picks, Tab::Groups, Tab::FirstLife, Tab::Notes };
    if (tabShown(Tab::Permissions, self, friendship))
        out.push_back(Tab::Permissions);
    return out;
}

// What an open request names inside the page: a tab ("picks", "notes", ...) or a pick ("pick:<id>").
struct Reveal
{
    bool        tabSet = false;
    Tab         tab    = Tab::About;
    std::string pick; // a pick to open inside Picks
};
inline Reveal reveal(const std::string& arg)
{
    Reveal r;
    static const struct
    {
        const char* word;
        Tab         tab;
    } kWords[] = { { "about", Tab::About },          { "picks", Tab::Picks },          { "groups", Tab::Groups },
                   { "first_life", Tab::FirstLife }, { "firstlife", Tab::FirstLife }, { "notes", Tab::Notes },
                   { "permissions", Tab::Permissions } };
    for (const auto& w : kWords)
        if (arg == w.word)
        {
            r.tabSet = true;
            r.tab    = w.tab;
            return r;
        }
    if (arg.rfind("pick:", 0) == 0)
    {
        r.tabSet = true;
        r.tab    = Tab::Picks;
        r.pick   = arg.substr(5);
    }
    return r;
}

// ---- text helpers ----
namespace detail
{
constexpr const char* kEllipsis = "\xE2\x80\xA6";
inline bool cont(unsigned char c) { return (c & 0xC0) == 0x80; }
inline size_t letters(const std::string& s)
{
    size_t n = 0;
    for (unsigned char c : s)
        if (!cont(c))
            ++n;
    return n;
}
// The byte where letter `n` starts (s.size() when past the end).
inline size_t letterAt(const std::string& s, size_t n)
{
    size_t seen = 0;
    for (size_t i = 0; i < s.size(); ++i)
        if (!cont((unsigned char)s[i]))
        {
            if (seen == n)
                return i;
            ++seen;
        }
    return s.size();
}
inline std::string trim(const std::string& s)
{
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos)
        return std::string();
    const size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}
} // namespace detail

// `s` in at most `chars` letters, the last one an ellipsis when it is cut (never inside a UTF-8 letter).
inline std::string clipEnd(const std::string& s, size_t chars)
{
    if (chars == 0 || detail::letters(s) <= chars)
        return s;
    return s.substr(0, detail::letterAt(s, chars - 1)) + detail::kEllipsis;
}

// ---- the Copy menu ----
inline std::string slurl(const std::string& id) { return "secondlife:///app/agent/" + id + "/about"; }
// "8b2e…d317": the first and last four.
inline std::string shortId(const std::string& id)
{
    if (id.size() <= 9)
        return id;
    return id.substr(0, 4) + detail::kEllipsis + id.substr(id.size() - 4);
}
// A link as the row shows it: without its scheme.
inline std::string webShown(const std::string& url)
{
    const size_t at = url.find("://");
    return at == std::string::npos ? url : url.substr(at + 3);
}
constexpr size_t kCopyShownLetters = 32; // a row's value at most this long (muted, at its right)

struct CopyRow
{
    const char* label = "";
    std::string shows;  // muted at the row's right
    std::string copies; // what goes on the clipboard
    bool        on = true; // greyed while it is not known (never copies an empty value)
};
// `hidden`: RLVa's @shownames hides who they are: the rows that tell it (User name, Name, SLurl, the web
// link) are greyed and show nothing of them (classic's legacy profile menu greys Copy Name and Copy SLurl).
inline std::vector<CopyRow> copyRows(const std::string& id, const std::string& user, const std::string& name, const std::string& web,
                                     bool hidden = false)
{
    std::vector<CopyRow> rows;
    rows.push_back({ "UUID", shortId(id), id, !id.empty() });
    rows.push_back({ "User name", clipEnd(user, kCopyShownLetters), user, !user.empty() });
    rows.push_back({ "Name", clipEnd(name, kCopyShownLetters), name, !name.empty() });
    rows.push_back({ "SLurl", std::string("secondlife:///") + detail::kEllipsis + "/about", id.empty() ? std::string() : slurl(id), !id.empty() });
    rows.push_back({ "Web profile link", clipEnd(webShown(web), kCopyShownLetters), web, !web.empty() });
    if (hidden)
        for (size_t i = 1; i < rows.size(); ++i)
        {
            rows[i].on = false;
            rows[i].copies.clear();
            if (i != 3)
                rows[i].shows.clear();
        }
    return rows;
}

// ---- born and age ----
struct Date
{
    int y = 0, m = 0, d = 0;
};
namespace detail
{
inline bool leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
inline int daysIn(int y, int m)
{
    static const int kDays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return m == 2 && leap(y) ? 29 : kDays[(m - 1 + 12) % 12];
}
inline bool before(const Date& a, const Date& b)
{
    return a.y != b.y ? a.y < b.y : a.m != b.m ? a.m < b.m : a.d < b.d;
}
inline std::string count(int n, const char* one, const char* many) { return std::to_string(n) + " " + (n == 1 ? one : many); }
} // namespace detail
inline bool validDate(const Date& t)
{
    return t.y >= 1900 && t.y <= 9999 && t.m >= 1 && t.m <= 12 && t.d >= 1 && t.d <= detail::daysIn(t.y, t.m);
}
inline std::string bornText(const Date& born, bool hideYear)
{
    static const char* const kMonths[12] = { "January", "February", "March",     "April",   "May",      "June",
                                             "July",    "August",   "September", "October", "November", "December" };
    if (!validDate(born))
        return std::string();
    std::string s = std::to_string(born.d) + " " + kMonths[born.m - 1];
    if (!hideYear)
        s += " " + std::to_string(born.y);
    return s;
}
// The age as classic counts it (LLDateUtil::ageFromDate): years, else months, else days.
inline std::string ageText(const Date& born, const Date& now)
{
    if (!validDate(born) || !validDate(now) || detail::before(now, born))
        return std::string();
    int y = now.y, m = now.m;
    int days = now.d - born.d;
    if (days < 0)
    {
        if (--m == 0)
        {
            --y;
            m = 12;
        }
        days += detail::daysIn(y, m);
    }
    int months = m - born.m;
    if (months < 0)
    {
        --y;
        months += 12;
    }
    const int years = y - born.y;
    if (years > 0)
        return detail::count(years, "year", "years");
    if (months > 0)
        return detail::count(months, "month", "months");
    if (days > 0)
        return detail::count(days, "day", "days");
    return "Today";
}
// "Born 14 March 2009 · 17 years"; their age hidden (hide_age, not yours): "Born 14 March" (classic's short
// form); nothing for a garbage or future date.
inline std::string bornLine(const Date& born, const Date& now, bool hideAge)
{
    const std::string age = ageText(born, now);
    if (!validDate(born) || (age.empty() && validDate(now)))
        return std::string();
    if (hideAge)
        return "Born " + bornText(born, true);
    return "Born " + bornText(born, false) + (age.empty() ? std::string() : " \xC2\xB7 " + age);
}

// ---- interests: the classic want-to and skills checks (their bit order) plus their free text ----
constexpr int         kWantCount  = 8;
constexpr int         kSkillCount = 6;
constexpr const char* kWantLabels[kWantCount]  = { "Build", "Explore", "Meet", "Be Hired", "Group", "Buy", "Sell", "Hire" };
constexpr const char* kSkillLabels[kSkillCount] = { "Textures", "Architecture", "Modeling", "Event Planning", "Scripting", "Custom Characters" };
inline std::vector<std::string> interestChips(uint32_t want, const std::string& wantText, uint32_t skills, const std::string& skillsText)
{
    std::vector<std::string> out;
    for (int i = 0; i < kWantCount; ++i)
        if (want & (1u << i))
            out.push_back(kWantLabels[i]);
    if (!detail::trim(wantText).empty())
        out.push_back(detail::trim(wantText));
    for (int i = 0; i < kSkillCount; ++i)
        if (skills & (1u << i))
            out.push_back(kSkillLabels[i]);
    if (!detail::trim(skillsText).empty())
        out.push_back(detail::trim(skillsText));
    return out;
}

// ---- groups on About: the first two, then the rest one click away ----
constexpr int kAboutGroups = 2;
// Your own page's groups come from your own list (the profile reply leaves them out): every one on your page, those
// others cannot see marked (groupHidden); previewed as others, only the ones listed in your profile. Someone else's
// page shows every group the reply gave.
inline std::vector<size_t> groupsShown(const std::vector<bool>& listed, bool self, bool preview)
{
    std::vector<size_t> out;
    for (size_t i = 0; i < listed.size(); ++i)
        if (!(self && preview) || listed[i])
            out.push_back(i);
    return out;
}
inline bool groupHidden(bool listed, bool self, bool preview) { return self && !preview && !listed; }
// Your own page marks your active group (the previewed page does not: others cannot see which it is).
inline bool groupActive(bool active, bool self, bool preview) { return active && self && !preview; }

// A group row's menu (right-click; the owner, 2026-12-02). Your own page: Open, Chat, Activate / Deactivate, then the
// profile listing (Show in profile / Hide from profile), then Leave group... (red, it asks first). Previewed as others:
// Open only. Someone else's page: Open, Chat for a group you are in, Join... for one you are not.
enum class GroupAct
{
    Open,
    Chat,
    Activate,
    Deactivate,
    ShowInProfile,
    HideFromProfile,
    Join,
    Leave
};
struct GroupFacts
{
    bool self = false, preview = false, member = false, active = false, listed = true;
    bool canChangeActive = true; // (RLVa @setgroup holds the active group: classic greys switching and leaving it)
};
struct GroupItem
{
    GroupAct act;
    bool     on = true, groupStart = false, bad = false;
};
inline std::vector<GroupItem> groupMenu(const GroupFacts& g)
{
    std::vector<GroupItem> out = { { GroupAct::Open } };
    if (g.self && g.preview)
        return out;
    if (g.member)
        out.push_back({ GroupAct::Chat });
    if (!g.self)
    {
        if (!g.member)
            out.push_back({ GroupAct::Join, true, true });
        return out;
    }
    out.push_back({ g.active ? GroupAct::Deactivate : GroupAct::Activate, g.canChangeActive });
    out.push_back({ g.listed ? GroupAct::HideFromProfile : GroupAct::ShowInProfile, true, true });
    out.push_back({ GroupAct::Leave, g.canChangeActive || !g.active, true, true });
    return out;
}
inline const char* groupActLabel(GroupAct a)
{
    switch (a)
    {
        case GroupAct::Open:            return "Open";
        case GroupAct::Chat:            return "Chat";
        case GroupAct::Activate:        return "Activate";
        case GroupAct::Deactivate:      return "Deactivate";
        case GroupAct::ShowInProfile:   return "Show in profile";
        case GroupAct::HideFromProfile: return "Hide from profile";
        case GroupAct::Join:            return "Join...";
        case GroupAct::Leave:           return "Leave group...";
    }
    return "";
}
inline std::string showAllGroups(size_t n)
{
    return n > size_t(kAboutGroups) ? "Show all " + std::to_string(n) + " groups" : std::string();
}

// ---- the page ----
enum class Page
{
    Read,   // theirs
    Edit,   // yours
    Preview // yours as others see it
};
inline Page page(bool self, bool preview) { return !self ? Page::Read : preview ? Page::Preview : Page::Edit; }
inline bool editable(Page p) { return p == Page::Edit; }
// The preview shows the actions as others see them, and they do nothing.
inline bool actsOn(Page p) { return p != Page::Preview; }
// Preview as others (`fromEdit`: from your page) or Back to editing: whether the page shows the preview next.
inline bool previewToggle(bool self, bool previewNow) { return self && !previewNow; }

// ---- actions ----
enum class Act
{
    Message,
    OfferTeleport,
    Pay,
    ShowOnMap,
    ChangePicture,
    Preview,
    AddFriend,
    Classic, // Open classic profile (Classifieds and the web feed live there)
    RemoveFriend,
    Block,
    Unblock,
    Report
};
inline const char* actLabel(Act a)
{
    switch (a)
    {
        case Act::Message: return "Message";
        case Act::OfferTeleport: return "Offer teleport";
        case Act::Pay: return "Pay";
        case Act::ShowOnMap: return "Show on map";
        case Act::ChangePicture: return "Change picture";
        case Act::Preview: return "Preview as others";
        case Act::AddFriend: return "Add friend";
        case Act::Classic: return "Open classic profile";
        case Act::RemoveFriend: return "Remove friend";
        case Act::Block: return "Block";
        case Act::Unblock: return "Unblock";
        case Act::Report: return "Report";
    }
    return "";
}
// The person action's id for SSNewUIPerson::run ("" for the panel's own).
inline const char* actionId(Act a)
{
    switch (a)
    {
        case Act::Message: return "im";
        case Act::OfferTeleport: return "offer_tp";
        case Act::Pay: return "pay";
        case Act::ShowOnMap: return "map";
        case Act::AddFriend: return "friend";
        case Act::RemoveFriend: return "unfriend";
        case Act::Block: return "block";
        case Act::Unblock: return "unblock";
        case Act::Report: return "report";
        default: return "";
    }
}
// Rule 6.5: destroys (the bad colour).
inline bool destroys(Act a) { return a == Act::RemoveFriend || a == Act::Block; }

struct Facts
{
    bool self = false, preview = false;
    bool friendOf = false, blocked = false;
    bool findsThem = false; // a friend who lets you find them on the map (and is online), as classic offers it
    // possible now (greyed when not): RLVa and the person's state, as the person card asks
    bool canMessage = false, canOfferTeleport = false, canPay = false, canMap = false, canBlock = false, canFriend = false;
};
struct Item
{
    Act  act;
    bool on = true, accent = false, groupStart = false, bad = false;
};
namespace detail
{
inline Item item(Act a, bool on = true) { return Item{ a, on, false, false, destroys(a) }; }
} // namespace detail

// A friend's three permissions (the card's Friendship switches) on their page: a friend whose name shows
// (RLVa: friendship needs the name), not your own page (the maintainer, 2026-11-29: the easiest spot).
inline bool friendship(const Facts& f) { return f.friendOf && f.canFriend && !f.self && !f.preview; }

inline std::vector<Item> face(const Facts& f)
{
    std::vector<Item> v;
    if (f.self && !f.preview)
        return { detail::item(Act::ChangePicture), detail::item(Act::Preview) };
    if (f.self) // exactly what others see (inert: actsOn)
    {
        v = { detail::item(Act::Message), detail::item(Act::OfferTeleport), detail::item(Act::Pay) };
        v.front().accent = true;
        return v;
    }
    v = { detail::item(Act::Message, f.canMessage), detail::item(Act::OfferTeleport, f.canOfferTeleport), detail::item(Act::Pay, f.canPay) };
    if (f.friendOf && f.findsThem)
        v.push_back(detail::item(Act::ShowOnMap, f.canMap));
    v.front().accent = true;
    return v;
}

inline std::vector<Item> more(const Facts& f)
{
    std::vector<Item> v;
    if (f.self)
    {
        if (!f.preview)
            v.push_back(detail::item(Act::Classic));
        return v;
    }
    if (!f.friendOf)
        v.push_back(detail::item(Act::AddFriend, f.canFriend));
    v.push_back(detail::item(Act::Classic));
    const size_t first = v.size();
    if (f.friendOf)
        v.push_back(detail::item(Act::RemoveFriend, f.canFriend));
    v.push_back(f.blocked ? detail::item(Act::Unblock) : detail::item(Act::Block, f.canBlock));
    v.push_back(detail::item(Act::Report));
    v[first].groupStart = true;
    return v;
}

// ---- your page's fields ----
enum class Field
{
    About,
    FirstLife,
    Interests,
    Languages,
    ShowInSearch,
    HideAge
};
inline const char* fieldLabel(Field f)
{
    switch (f)
    {
        case Field::About: return "About you";
        case Field::FirstLife: return "First life";
        case Field::Interests: return "Interests";
        case Field::Languages: return "Languages";
        case Field::ShowInSearch: return "Show me in search";
        case Field::HideAge: return "Hide my age";
    }
    return "";
}
struct Values
{
    std::string about, firstLife, wantText, skillsText, languages;
    uint32_t    wantMask = 0, skillsMask = 0;
    bool        showInSearch = false, hideAge = false;
};
inline std::vector<Field> changed(const Values& saved, const Values& now)
{
    std::vector<Field> c;
    if (saved.about != now.about)
        c.push_back(Field::About);
    if (saved.firstLife != now.firstLife)
        c.push_back(Field::FirstLife);
    if (saved.wantMask != now.wantMask || saved.skillsMask != now.skillsMask || saved.wantText != now.wantText ||
        saved.skillsText != now.skillsText)
        c.push_back(Field::Interests);
    if (saved.languages != now.languages)
        c.push_back(Field::Languages);
    if (saved.showInSearch != now.showInSearch)
        c.push_back(Field::ShowInSearch);
    if (saved.hideAge != now.hideAge)
        c.push_back(Field::HideAge);
    return c;
}
// A reply from the server while you edit (`now`, edited from `oldSaved`): each field you have not changed
// takes the reply's value; each you changed stays yours (and shows as changed against the reply).
inline Values adopt(const Values& now, const Values& oldSaved, const Values& newSaved)
{
    Values r = now;
    if (now.about == oldSaved.about)
        r.about = newSaved.about;
    if (now.firstLife == oldSaved.firstLife)
        r.firstLife = newSaved.firstLife;
    if (now.wantMask == oldSaved.wantMask && now.skillsMask == oldSaved.skillsMask && now.wantText == oldSaved.wantText &&
        now.skillsText == oldSaved.skillsText)
    {
        r.wantMask   = newSaved.wantMask;
        r.skillsMask = newSaved.skillsMask;
        r.wantText   = newSaved.wantText;
        r.skillsText = newSaved.skillsText;
    }
    if (now.languages == oldSaved.languages)
        r.languages = newSaved.languages;
    if (now.showInSearch == oldSaved.showInSearch)
        r.showInSearch = newSaved.showInSearch;
    if (now.hideAge == oldSaved.hideAge)
        r.hideAge = newSaved.hideAge;
    return r;
}
// A reply for your page while some saves are still on their way (`inFlight`): those fields keep what was
// saved (`saved`), the reply having been asked for before the save landed.
inline Values incoming(const Values& reply, const Values& saved, const std::vector<Field>& inFlight)
{
    Values r = reply;
    for (Field f : inFlight)
        switch (f)
        {
            case Field::About: r.about = saved.about; break;
            case Field::FirstLife: r.firstLife = saved.firstLife; break;
            case Field::Interests:
                r.wantMask   = saved.wantMask;
                r.skillsMask = saved.skillsMask;
                r.wantText   = saved.wantText;
                r.skillsText = saved.skillsText;
                break;
            case Field::Languages: r.languages = saved.languages; break;
            case Field::ShowInSearch: r.showInSearch = saved.showInSearch; break;
            case Field::HideAge: r.hideAge = saved.hideAge; break;
        }
    return r;
}
inline std::string footerText(const std::vector<Field>& c)
{
    if (c.empty())
        return std::string();
    std::string s = "Changed: ";
    for (size_t i = 0; i < c.size(); ++i)
        s += (i ? ", " : "") + std::string(fieldLabel(c[i]));
    return s;
}
inline bool footerShown(const std::vector<Field>& c, Page p) { return !c.empty() && p == Page::Edit; }
// What Save sends through the AgentProfile capability, one field a request as classic sends them.
inline std::vector<std::string> capFields(const std::vector<Field>& c)
{
    std::vector<std::string> out;
    for (Field f : c)
        switch (f)
        {
            case Field::About: out.push_back("sl_about_text"); break;
            case Field::FirstLife: out.push_back("fl_about_text"); break;
            case Field::ShowInSearch: out.push_back("allow_publish"); break;
            case Field::HideAge: out.push_back("hide_age"); break;
            default: break;
        }
    return out;
}
// Interests and Languages go in the classic interests update (one message for both).
inline bool interestsUpdate(const std::vector<Field>& c)
{
    return std::find(c.begin(), c.end(), Field::Interests) != c.end() || std::find(c.begin(), c.end(), Field::Languages) != c.end();
}

// ---- closing ----
enum class CloseStep
{
    Close,
    Ask // the window asks first (ssnewui::unsavedQuestion: Don't Save, Cancel, Save)
};
inline CloseStep onClose(bool dirty) { return dirty ? CloseStep::Ask : CloseStep::Close; }
enum class Answer
{
    Save,
    Discard,
    Cancel
};
inline Answer answerOf(int option) { return option == 0 ? Answer::Save : option == 1 ? Answer::Discard : Answer::Cancel; }
struct AfterAnswer
{
    bool save = false, close = false;
};
inline AfterAnswer after(Answer a)
{
    AfterAnswer r;
    r.save  = a == Answer::Save;
    r.close = a != Answer::Cancel;
    return r;
}

namespace detail
{
// By its bits: -ffast-math and MSVC /fp:fast may fold std::isfinite to true.
inline bool finite(double v)
{
    uint64_t b = 0;
    std::memcpy(&b, &v, sizeof b);
    return ((b >> 52) & 0x7FF) != 0x7FF;
}
} // namespace detail
// ---- Hide my age (classic: yours, the server supports it, the account over a year old; the birth date known) ----
inline bool hideAgeOffered(bool self, bool supported, bool loaded, double ageSeconds)
{
    return self && supported && loaded && detail::finite(ageSeconds) && ageSeconds > 365.0 * 24 * 60 * 60;
}

// ---- notes: private, saved as you type (a moment after the last key; at once on close) ----
struct NotesSaver
{
    static constexpr double kDelay = 1.0; // seconds after the last key
    double at      = 0.0;
    bool   pending = false;
    bool   loaded  = false; // the notes came from the server: before, typing saves nothing (it would overwrite them)
    void typed(double now)
    {
        if (!loaded)
            return;
        at      = now;
        pending = true;
    }
    // A save that could not be sent (no capability): tried again a moment from `now`.
    void retry(double now) { typed(now); }
    // Each frame: true once when the pending notes are due (a clock that went back saves at once).
    bool fire(double now)
    {
        if (!pending || !detail::finite(now))
            return false;
        if (detail::finite(at) && now >= at && now - at < kDelay)
            return false;
        pending = false;
        return true;
    }
    // Closing: true when notes were pending (save them now).
    bool flush()
    {
        const bool was = pending;
        pending = false;
        return was;
    }
};
// Discard while editing asks in the window first (owner decision 3, decision 26): Discard, the answer that destroys and
// never the default, then Keep editing, filled and last, Enter's and Esc's. `answered` gets true to discard.
inline ssparts::Question discardQuestion(const std::string& title, const std::string& discard, const std::string& keep,
                                         std::function<void(bool discard)> answered)
{
    ssparts::Question q;
    q.title   = title;
    q.buttons = { { "discard", discard, false, false, true }, { "keep", keep, true, true, false } };
    q.answer  = [answered](int i) { if (answered) answered(i == 0); };
    return q;
}
} // namespace ssprofile
