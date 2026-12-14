// #703 The Group window's rules (boards 25 and 25b, decision 7): what the window shows and offers for a group. Std-only,
// host-tested (scripts/check/test_newui_group.cpp, check newui-group); drawn by ssnewuigroup.cpp.
//
// A group opens like a profile (board 9b's anatomy): the insignia (a rounded square, never a person's round picture), the
// name, the founder and the member count; one row of chips says how you relate to it and what kind it is (Member with
// your title, the content rating, how joining works). A member gets Chat (filled), Call and Notices, the rarer actions in
// the more menu (Leave group last, red, asked first), "You in this group" (your title and switches, applied as you
// change them) and the tabs. Someone not in the group sees one strip that says so and holds Join with its cost, and About.
// Members is one searchable list (online first) with filters as chips; a member's eject / ban / role rows follow the
// classic members tab exactly (llpanelgrouproles.cpp). Notices read newest first.
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ssgroup
{
inline constexpr const char* kMiddleDot = "\xC2\xB7";

// The classic powers the rules read (roles_constants.h; the controller static_asserts they match).
inline constexpr uint64_t kInvite         = 1ull << 1;
inline constexpr uint64_t kEject          = 1ull << 2;
inline constexpr uint64_t kAssignLimited  = 1ull << 7;
inline constexpr uint64_t kAssignMember   = 1ull << 8;
inline constexpr uint64_t kRemoveMember   = 1ull << 9;
inline constexpr uint64_t kNoticesSend    = 1ull << 42;
inline constexpr uint64_t kNoticesReceive = 1ull << 43;
inline constexpr uint64_t kBan            = 1ull << 51;

// What the window knows about the group and you.
struct Facts
{
    bool     member = false, active = false, listed = true, acceptNotices = false, receiveChat = true;
    bool     snoozeOnClose = false;
    int      snoozeMinutes = 0;
    bool     openEnrollment = false, maturePublish = false;
    int      fee = 0;
    uint64_t powers = 0;
    bool     canChangeActive = true; // RLVa @setgroup holds the active group
    bool     canIM = true;           // RLVa @startim
    bool     canJoin = true;         // RLVa (classic join's check)
};

inline std::string fmtInt(long long v)
{
    char b[32];
    std::snprintf(b, sizeof(b), "%lld", v);
    return b;
}

// ---- the chips ----
inline std::vector<std::string> chips(const Facts& f, const std::string& title)
{
    std::vector<std::string> out;
    if (f.member)
        out.push_back(title.empty() ? std::string("Member") : "Member " + std::string(kMiddleDot) + " " + title);
    out.push_back(f.maturePublish ? "Moderate content" : "General content");
    if (!f.openEnrollment)
        out.push_back("Invitation only");
    else
        out.push_back(f.fee > 0 ? "Costs L$" + fmtInt(f.fee) + " to join" : std::string("Anyone can join"));
    return out;
}

// ---- actions ----
enum class Act
{
    Chat,
    Call,
    Notices,
    CopyKey,
    CopyLink,
    Activate,
    Deactivate,
    Invite,
    Snooze,
    OpenClassic,
    Leave
};
struct Item
{
    Act  act;
    bool on = true, groupStart = false, bad = false, accent = false;
};
inline const char* actLabel(Act a)
{
    switch (a)
    {
        case Act::Chat:        return "Chat";
        case Act::Call:        return "Call";
        case Act::Notices:     return "Notices";
        case Act::CopyKey:     return "Copy group key";
        case Act::CopyLink:    return "Copy link (SLURL)";
        case Act::Activate:    return "Activate";
        case Act::Deactivate:  return "Deactivate";
        case Act::Invite:      return "Invite someone...";
        case Act::Snooze:      return "Snooze chat...";
        case Act::OpenClassic: return "Open classic group";
        case Act::Leave:       return "Leave group...";
    }
    return "";
}
// The row under the chips: a member's Chat (filled), Call, Notices; nothing for someone not in it (the join strip).
inline std::vector<Item> face(const Facts& f)
{
    if (!f.member)
        return {};
    Item chat{ Act::Chat };
    chat.accent = true;
    chat.on     = f.canIM;
    Item call{ Act::Call };
    call.on = f.canIM;
    return { chat, call, Item{ Act::Notices } };
}
// The more menu: copies first, then what you do with your membership, the classic window, Leave last (red).
inline std::vector<Item> more(const Facts& f)
{
    std::vector<Item> out = { Item{ Act::CopyKey }, Item{ Act::CopyLink } };
    if (f.member)
    {
        Item act{ f.active ? Act::Deactivate : Act::Activate };
        act.on         = f.canChangeActive;
        act.groupStart = true;
        out.push_back(act);
        if (f.powers & kInvite)
            out.push_back(Item{ Act::Invite });
        out.push_back(Item{ Act::Snooze });
    }
    Item classic{ Act::OpenClassic };
    classic.groupStart = true;
    out.push_back(classic);
    if (f.member)
    {
        Item leave{ Act::Leave };
        leave.groupStart = true;
        leave.bad        = true;
        leave.on         = f.canChangeActive || !f.active;
        out.push_back(leave);
    }
    return out;
}

// ---- joining ----
inline bool joinOffered(const Facts& f) { return !f.member && f.openEnrollment && f.canJoin; }
// The strip's words: fee < 0 when joining is by invitation.
inline std::string joinText(int fee)
{
    if (fee < 0)
        return "You're not a member. Joining is by invitation.";
    return fee > 0 ? "You're not a member. Joining costs L$" + fmtInt(fee) + "." : std::string("You're not a member. Joining is free.");
}
inline std::string joinLabel(int fee) { return fee > 0 ? "Join for L$" + fmtInt(fee) : std::string("Join"); }

// ---- tabs ----
enum class Tab
{
    About,
    Members,
    Roles,
    Notices,
    Land,
    Experiences
};
inline constexpr int kTabs = 6;
inline const char* tabLabel(Tab t)
{
    switch (t)
    {
        case Tab::About:       return "About";
        case Tab::Members:     return "Members";
        case Tab::Roles:       return "Roles";
        case Tab::Notices:     return "Notices";
        case Tab::Land:        return "Land";
        case Tab::Experiences: return "Experiences";
    }
    return "";
}
inline Tab clampTab(int i) { return i >= 0 && i < kTabs ? Tab(i) : Tab::About; }
// A member gets the six; someone not in the group About only (classic hides the rest, the server refuses them).
inline std::vector<Tab> tabs(bool member)
{
    if (!member)
        return { Tab::About };
    return { Tab::About, Tab::Members, Tab::Roles, Tab::Notices, Tab::Land, Tab::Experiences };
}
// First round: these open the classic group window on that tab.
inline bool tabIsClassic(Tab t) { return t == Tab::Roles || t == Tab::Land || t == Tab::Experiences; }

// ---- members ----
struct Member
{
    std::string name, title, status; // status: the classic online word, or the last login as YYYY/MM/DD, or "unknown"
    bool        owner = false;
};
enum class MemberFilter
{
    All,
    Online,
    Owners
};
inline std::string lower(std::string s)
{
    for (char& c : s)
        c = char(std::tolower((unsigned char)c));
    return s;
}
inline bool isDate(const std::string& s)
{
    return s.size() == 10 && s[4] == '/' && s[7] == '/' && std::isdigit((unsigned char)s[0]) && std::isdigit((unsigned char)s[9]);
}
// Online first (by name), then the last login, newest first, then the rest (by name); a filter and a search (the name or
// the title, any case).
inline std::vector<size_t> memberOrder(const std::vector<Member>& m, MemberFilter f, const std::string& search, const std::string& onlineWord)
{
    const std::string q = lower(search);
    std::vector<size_t> out;
    for (size_t i = 0; i < m.size(); ++i)
    {
        const bool online = m[i].status == onlineWord;
        if (f == MemberFilter::Online && !online)
            continue;
        if (f == MemberFilter::Owners && !m[i].owner)
            continue;
        if (!q.empty() && lower(m[i].name).find(q) == std::string::npos && lower(m[i].title).find(q) == std::string::npos)
            continue;
        out.push_back(i);
    }
    const auto rank = [&](size_t i) { return m[i].status == onlineWord ? 0 : isDate(m[i].status) ? 1 : 2; };
    std::stable_sort(out.begin(), out.end(), [&](size_t a, size_t b)
    {
        const int ra = rank(a), rb = rank(b);
        if (ra != rb)
            return ra < rb;
        if (ra == 1 && m[a].status != m[b].status)
            return m[a].status > m[b].status;
        return lower(m[a].name) < lower(m[b].name);
    });
    return out;
}
inline std::string filterLabel(MemberFilter f, size_t n)
{
    switch (f)
    {
        case MemberFilter::All:    return "All";
        case MemberFilter::Online: return "Online " + fmtInt((long long)n);
        case MemberFilter::Owners: return "Owners " + fmtInt((long long)n);
    }
    return "";
}
// Under the name: Owner, then the title.
inline std::string memberSub(const Member& m)
{
    if (m.owner)
        return m.title.empty() ? std::string("Owner") : "Owner " + std::string(kMiddleDot) + " " + m.title;
    return m.title.empty() ? std::string("Member") : m.title;
}
struct Day
{
    int y, m, d;
};
inline long daysFromCivil(int y, int m, int d)
{
    y -= m <= 2;
    const long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = unsigned(y - era * 400);
    const unsigned doy = (153 * unsigned(m + (m > 2 ? -3 : 9)) + 2) / 5 + unsigned(d) - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + long(doe) - 719468;
}
// The right column: Online, Today, Yesterday, "3 days ago" within a week, else the date (the year when not this one).
inline std::string memberWhen(const std::string& status, const std::string& onlineWord, const Day& today)
{
    if (status == onlineWord)
        return onlineWord;
    if (!isDate(status))
        return std::string();
    const int y = std::atoi(status.substr(0, 4).c_str()), mo = std::atoi(status.substr(5, 2).c_str()), d = std::atoi(status.substr(8, 2).c_str());
    if (mo < 1 || mo > 12)
        return std::string();
    const long ago = daysFromCivil(today.y, today.m, today.d) - daysFromCivil(y, mo, d);
    if (ago <= 0)
        return "Today";
    if (ago == 1)
        return "Yesterday";
    if (ago < 7)
        return fmtInt(ago) + " days ago";
    static const char* months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    std::string out = std::string(months[mo - 1]) + " " + fmtInt(d);
    if (y != today.y)
        out += ", " + fmtInt(y);
    return out;
}

// A member's menu: the classic members tab's rules (llpanelgrouproles.cpp): eject and ban never yourself and never an
// owner; eject with remove-from-role and eject, or as an owner; ban with remove-from-role and ban access; roles with
// any assign or remove power (the classic Roles tab does the assigning).
enum class MAct
{
    Profile,
    Message,
    AssignRole,
    Eject,
    Ban
};
struct MItem
{
    MAct act;
    bool on = true, groupStart = false, bad = false, accent = false;
};
inline const char* actLabel(MAct a)
{
    switch (a)
    {
        case MAct::Profile:    return "Profile";
        case MAct::Message:    return "Message";
        case MAct::AssignRole: return "Assign role...";
        case MAct::Eject:      return "Eject...";
        case MAct::Ban:        return "Ban...";
    }
    return "";
}
inline std::vector<MItem> memberMenu(bool self, bool targetOwner, bool agentOwner, uint64_t powers)
{
    std::vector<MItem> out = { MItem{ MAct::Profile } };
    if (!self)
        out.push_back(MItem{ MAct::Message });
    bool first = true;
    const auto add = [&](MAct a, bool bad)
    {
        MItem i{ a };
        i.groupStart = first;
        i.bad        = bad;
        first        = false;
        out.push_back(i);
    };
    if (powers & (kAssignMember | kAssignLimited | kRemoveMember))
        add(MAct::AssignRole, false);
    const bool removes = (powers & kRemoveMember) != 0;
    if (!self && !targetOwner && (agentOwner || (removes && (powers & kEject))))
        add(MAct::Eject, true);
    if (!self && !targetOwner && removes && (powers & kBan))
        add(MAct::Ban, true);
    return out;
}

// Eject / Ban asked in the window (classic: EjectGroupMemberWarning / BanGroupMemberWarning): the question, what it
// means, and the destroying answer's word (red, never the default; Cancel is).
struct RemoveWords
{
    std::string title, message, button;
};
inline RemoveWords removeWords(MAct a, const std::string& who, const std::string& group)
{
    const std::string name = who.empty() ? std::string("this member") : who;
    if (a == MAct::Ban)
        return { "Ban " + name + " from " + group + "?", "They leave the group at once and cannot join it again until the ban is lifted.", "Ban" };
    return { "Eject " + name + " from " + group + "?", "They leave the group at once. They can join again if it is open to anyone.", "Eject" };
}

// ---- notices ----
struct Notice
{
    std::string id, subject, from;
    uint32_t    time = 0;
    bool        attachment = false;
};
inline std::vector<size_t> noticeOrder(const std::vector<Notice>& n, const std::string& search)
{
    const std::string q = lower(search);
    std::vector<size_t> out;
    for (size_t i = 0; i < n.size(); ++i)
        if (q.empty() || lower(n[i].subject).find(q) != std::string::npos || lower(n[i].from).find(q) != std::string::npos)
            out.push_back(i);
    std::stable_sort(out.begin(), out.end(), [&](size_t a, size_t b) { return n[a].time > n[b].time; });
    return out;
}
inline bool canRead(uint64_t powers) { return (powers & kNoticesReceive) != 0; }
inline bool canSend(uint64_t powers) { return (powers & kNoticesSend) != 0; }
inline bool sendable(const std::string& subject) { return subject.find_first_not_of(" \t\r\n") != std::string::npos; }
// "today, 6:12 PM", "yesterday", else the date (the controller formats the time and the date).
inline std::string noticeWhen(int daysAgo, const std::string& time, const std::string& date)
{
    if (daysAgo <= 0)
        return "today, " + time;
    if (daysAgo == 1)
        return "yesterday";
    return date;
}

// ---- You in this group: classic's own settings, in its order, applied as they change ----
enum class SettingKind
{
    Title,
    ReceiveNotices,
    ReceiveChat,
    Snooze,
    ShowInProfile,
    TagColour
};
struct Setting
{
    SettingKind kind;
    bool        on = false;
    int         minutes = 0; // Snooze: 0 uses the default snooze time
};
inline const char* settingLabel(SettingKind k)
{
    switch (k)
    {
        case SettingKind::Title:          return "Title";
        case SettingKind::ReceiveNotices: return "Receive notices";
        case SettingKind::ReceiveChat:    return "Receive group chat";
        case SettingKind::Snooze:         return "Snooze chat when closed";
        case SettingKind::ShowInProfile:  return "Show in my profile";
        case SettingKind::TagColour:      return "Name tag colour";
    }
    return "";
}
inline std::vector<Setting> settings(const Facts& f, bool colours)
{
    if (!f.member)
        return {};
    std::vector<Setting> out = { { SettingKind::Title, true },
                                 { SettingKind::ReceiveNotices, f.acceptNotices },
                                 { SettingKind::ReceiveChat, f.receiveChat },
                                 { SettingKind::Snooze, f.snoozeOnClose, f.snoozeMinutes },
                                 { SettingKind::ShowInProfile, f.listed } };
    if (colours)
        out.push_back({ SettingKind::TagColour, true });
    return out;
}

// About's facts under the charter: how joining works, the content rating, and (to a member) whether the group
// shows in search (the classic General tab's "Show in search", the group's mShowInList).
struct FactRow
{
    std::string label, value;
};
inline std::vector<FactRow> aboutFacts(const Facts& f, bool inSearch)
{
    std::vector<FactRow> out;
    out.push_back({ "Joining", !f.openEnrollment ? std::string("By invitation")
                                                 : f.fee > 0 ? "Anyone can join, L$" + fmtInt(f.fee) : std::string("Anyone can join, free") });
    out.push_back({ "Content", f.maturePublish ? "Moderate" : "General" });
    if (f.member)
        out.push_back({ "In search", inSearch ? "Shown" : "Hidden" });
    return out;
}

// The snooze (classic: minutes, unset = the GroupSnoozeTime setting's): its words, and the choices its menu offers
// (0: the default).
inline std::string durationText(int minutes)
{
    if (minutes < 60)
        return std::to_string(minutes) + " min";
    const int h = minutes / 60, m = minutes % 60;
    std::string s = m ? std::to_string(h) + " h" : std::to_string(h) + (h == 1 ? " hour" : " hours");
    if (m)
        s += " " + std::to_string(m) + " min";
    return s;
}
inline std::string snoozeValue(int minutes, int defaultMinutes) { return durationText(minutes > 0 ? minutes : defaultMinutes); }
inline constexpr int kSnoozeChoices[] = { 0, 15, 30, 60, 120, 240 };
inline std::string snoozeChoiceLabel(int minutes, int defaultMinutes)
{
    return minutes > 0 ? durationText(minutes) : "Default (" + durationText(defaultMinutes) + ")";
}
} // namespace ssgroup
