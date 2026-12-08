// #703 Tests for the Group window's pure rules (indra/newview/ssnewuigrouprules.h; boards 25 and 25b): the chips under
// the name, the actions and the more menu (member, owner, RLVa, not a member), the tabs, the join strip's words, the
// members list (order, filters, search, the when column) and a member's menu (the classic members tab's rules), the
// notices list, and the "You in this group" rows.
#include "ssnewuigrouprules.h"

#include <cstdio>
#include <cstring>

namespace
{
int gFailures = 0;
void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++gFailures;
    }
}
using namespace ssgroup;
template <class I> std::string labels(const std::vector<I>& v)
{
    std::string s;
    for (const I& i : v)
    {
        if (i.groupStart)
            s += "| ";
        s += actLabel(i.act);
        if (i.accent)
            s += "*";
        if (!i.on)
            s += "~";
        if (i.bad)
            s += "!";
        s += ", ";
    }
    return s;
}
std::string joined(const std::vector<std::string>& v)
{
    std::string s;
    for (const std::string& x : v)
        s += x + "; ";
    return s;
}
Facts member()
{
    Facts f;
    f.member = true;
    f.listed = f.acceptNotices = f.receiveChat = true;
    f.openEnrollment = true;
    return f;
}
std::string order(const std::vector<size_t>& v)
{
    std::string s;
    for (size_t i : v)
        s += std::to_string(i);
    return s;
}
} // namespace

int main()
{
    // ---- the chips (board 25: how you relate to it, what kind it is, how joining works) ----
    {
        Facts f = member();
        expect(joined(chips(f, "Cuter Mare")) == "Member · Cuter Mare; General content; Anyone can join; ", "a member: title, rating, joining");
        expect(joined(chips(f, "")) == "Member; General content; Anyone can join; ", "no title: Member");
        f.maturePublish = true;
        f.fee = 50;
        expect(joined(chips(f, "")) == "Member; Moderate content; Costs L$50 to join; ", "moderate, a fee");
        f.openEnrollment = false;
        expect(joined(chips(f, "")) == "Member; Moderate content; Invitation only; ", "closed: invitation only");
        Facts n;
        n.openEnrollment = true;
        n.fee = 50;
        n.maturePublish = true;
        expect(joined(chips(n, "")) == "Moderate content; Costs L$50 to join; ", "not a member: no Member chip");
        expect(std::strcmp(kMiddleDot, "\xC2\xB7") == 0, "the chip's dot is U+00B7");
    }

    // ---- the actions and the more menu ----
    {
        Facts f = member();
        expect(labels(face(f)) == "Chat*, Call, Notices, ", "a member: Chat filled, Call, Notices");
        expect(labels(more(f)) == "Copy group key, Copy link (SLURL), | Activate, Snooze chat..., | Open classic group, | Leave group...!, ",
               "a member's more menu (no Invite without the power)");
        f.powers = kInvite;
        f.active = true;
        expect(labels(more(f)) == "Copy group key, Copy link (SLURL), | Deactivate, Invite someone..., Snooze chat..., | Open classic group, | Leave group...!, ",
               "the active group deactivates; Invite with the power");
        f.canChangeActive = false;
        expect(labels(more(f)) == "Copy group key, Copy link (SLURL), | Deactivate~, Invite someone..., Snooze chat..., | Open classic group, | Leave group...~!, ",
               "RLVa holding the active group: no switching, no leaving it");
        f.active = false;
        expect(labels(more(f)).find("| Activate~, ") != std::string::npos && labels(more(f)).find("Leave group...!, ") != std::string::npos,
               "RLVa: another group cannot be activated, can be left");
        f = member();
        f.canIM = false;
        expect(labels(face(f)) == "Chat*~, Call~, Notices, ", "RLVa @startim: Chat and Call greyed");
        Facts n;
        expect(face(n).empty(), "not a member: no action row (the join strip)");
        expect(labels(more(n)) == "Copy group key, Copy link (SLURL), | Open classic group, ", "not a member's more menu");
    }

    // ---- the join strip ----
    {
        Facts n;
        n.openEnrollment = true;
        expect(joinOffered(n) && joinText(0) == "You're not a member. Joining is free." && joinLabel(0) == "Join",
               "free: Join");
        expect(joinText(50) == "You're not a member. Joining costs L$50." && joinLabel(50) == "Join for L$50", "a fee says it");
        n.canJoin = false;
        expect(!joinOffered(n), "RLVa @setgroup... no joining: no Join");
        n.canJoin = true;
        n.openEnrollment = false;
        expect(!joinOffered(n) && joinText(-1) == "You're not a member. Joining is by invitation.", "closed: no Join, says so");
        expect(!joinOffered(member()), "a member: no strip");
    }

    // ---- the tabs ----
    {
        expect(tabs(true).size() == 6 && tabs(true)[0] == Tab::About && tabs(true)[1] == Tab::Members && tabs(true)[2] == Tab::Roles &&
                   tabs(true)[3] == Tab::Notices && tabs(true)[4] == Tab::Land && tabs(true)[5] == Tab::Experiences,
               "a member: the six, in the board's order");
        expect(tabs(false).size() == 1 && tabs(false)[0] == Tab::About, "not a member: About (classic hides the rest; the server refuses them)");
        expect(tabIsClassic(Tab::Roles) && tabIsClassic(Tab::Land) && tabIsClassic(Tab::Experiences) && !tabIsClassic(Tab::Members) &&
                   !tabIsClassic(Tab::Notices) && !tabIsClassic(Tab::About),
               "Roles, Land and Experiences open the classic group window on that tab (first round)");
        expect(std::strcmp(tabLabel(Tab::Experiences), "Experiences") == 0 && std::strcmp(tabLabel(Tab::Members), "Members") == 0, "tab words");
        expect(clampTab(-1) == Tab::About && clampTab(99) == Tab::About && clampTab(3) == Tab::Notices, "a tab index clamps");
    }

    // ---- members: order, filters, search, when ----
    {
        std::vector<Member> m = {
            { "Ada Brightwater", "Member", "2026/11/29", false },
            { "Sky Line", "Founder", "Online", true },
            { "Pixel Sprocket", "Member", "2026/10/14", false },
            { "Lumos Blackwood", "Weather Team", "Online", false },
            { "Moonbeam Dusk", "Cuter Mare", "2026/11/02", false },
            { "Nobody Known", "Member", "unknown", false },
        };
        expect(order(memberOrder(m, MemberFilter::All, "", "Online")) == "310425", "online first (by name), then last on, newest first; unknown last");
        expect(order(memberOrder(m, MemberFilter::Online, "", "Online")) == "31", "Online filter");
        expect(order(memberOrder(m, MemberFilter::Owners, "", "Online")) == "1", "Owners filter");
        expect(order(memberOrder(m, MemberFilter::All, "weather", "Online")) == "3", "search matches the title");
        expect(order(memberOrder(m, MemberFilter::All, "SKY", "Online")) == "1", "search ignores case");
        expect(filterLabel(MemberFilter::Online, 37) == "Online 37" && filterLabel(MemberFilter::All, 9) == "All" && filterLabel(MemberFilter::Owners, 3) == "Owners 3",
               "filter chips carry their count (All does not)");
        expect(memberSub(m[1]) == "Owner · Founder" && memberSub(m[0]) == "Member" && memberSub(Member{ "x", "", "Online", true }) == "Owner",
               "under the name: Owner, then the title");
        const Day today{ 2026, 12, 2 };
        expect(memberWhen("Online", "Online", today) == "Online", "online");
        expect(memberWhen("2026/12/02", "Online", today) == "Today" && memberWhen("2026/12/01", "Online", today) == "Yesterday",
               "today, yesterday");
        expect(memberWhen("2026/11/29", "Online", today) == "3 days ago", "within a week: days ago");
        expect(memberWhen("2026/11/02", "Online", today) == "Nov 2" && memberWhen("2025/10/14", "Online", today) == "Oct 14, 2025",
               "older: the date, the year when not this one");
        expect(memberWhen("unknown", "Online", today) == "" && memberWhen("", "Online", today) == "", "unknown: nothing");
    }

    // ---- a member's menu (llpanelgrouproles.cpp: eject/ban never yourself, never an owner; an owner ejects any non-owner) ----
    {
        expect(labels(memberMenu(false, false, false, 0)) == "Profile, Message, ", "no powers: Profile, Message");
        expect(labels(memberMenu(true, false, true, ~0ull)) == "Profile, | Assign role..., ", "yourself: no Message, no eject or ban");
        expect(labels(memberMenu(false, false, false, kEject | kRemoveMember | kBan | kAssignMember)) ==
                   "Profile, Message, | Assign role..., Eject...!, Ban...!, ",
               "the powers: assign, eject, ban");
        expect(labels(memberMenu(false, false, false, kEject)) == "Profile, Message, ", "eject needs remove-from-role too");
        expect(labels(memberMenu(false, false, false, kBan)) == "Profile, Message, ", "ban needs remove-from-role too");
        expect(labels(memberMenu(false, true, false, kEject | kRemoveMember | kBan)) == "Profile, Message, | Assign role..., ", "an owner cannot be ejected or banned");
        expect(labels(memberMenu(false, false, true, 0)) == "Profile, Message, | Eject...!, ", "an owner ejects a non-owner without the powers");
        expect(labels(memberMenu(false, true, true, ~0ull)) == "Profile, Message, | Assign role..., ", "not even an owner ejects an owner");
        expect(labels(memberMenu(false, false, false, kAssignLimited)) == "Profile, Message, | Assign role..., ", "the limited assign power");
        expect(labels(memberMenu(false, false, false, kRemoveMember)) == "Profile, Message, | Assign role..., ", "remove from role: the roles too");
    }

    // ---- eject / ban: asked in the window, the destroying answer named ----
    {
        const RemoveWords e = removeWords(MAct::Eject, "Ada Brightwater", "Cloudsdale");
        expect(e.title == "Eject Ada Brightwater from Cloudsdale?" && e.button == "Eject" && e.message.find("join again") != std::string::npos,
               "eject: who, from what, the answer says Eject");
        const RemoveWords b = removeWords(MAct::Ban, "", "Cloudsdale");
        expect(b.title == "Ban this member from Cloudsdale?" && b.button == "Ban" && b.message.find("ban is lifted") != std::string::npos,
               "ban: a name not known yet");
    }

    // ---- notices ----
    {
        std::vector<Notice> n = { { "a", "Welcome, new members", "Sky Line", 100, false },
                                  { "b", "Friday sky race!", "Sky Line", 300, true },
                                  { "c", "New weather schedule", "Lumos Blackwood", 200, false } };
        expect(order(noticeOrder(n, "")) == "120", "newest first");
        expect(order(noticeOrder(n, "LUMOS")) == "2" && order(noticeOrder(n, "race")) == "1", "search: subject or sender, any case");
        expect(canRead(kNoticesReceive) && !canRead(0) && canSend(kNoticesSend) && !canSend(kNoticesReceive), "the notice powers");
        expect(!sendable("") && !sendable("   ") && sendable(" Hi "), "a notice needs a subject");
        expect(noticeWhen(0, "6:12 PM", "Nov 20") == "today, 6:12 PM" && noticeWhen(1, "6:12 PM", "Nov 20") == "yesterday" &&
                   noticeWhen(5, "6:12 PM", "Nov 20") == "Nov 20",
               "when: today with the time, yesterday, else the date");
    }

    // ---- You in this group ----
    {
        Facts f = member();
        std::vector<Setting> s = settings(f, true);
        std::string k;
        for (const Setting& x : s)
            k += std::string(settingLabel(x.kind)) + (x.on ? "+" : "-") + ", ";
        expect(k == "Title+, Receive notices+, Receive group chat+, Snooze chat when closed-, Show in my profile+, Name tag colour+, ",
               "the rows, in classic's order, the switches as they stand");
        expect(settings(f, false).size() == 5, "no Name tag colour while group colours are off");
        expect(settings(Facts{}, true).empty(), "not a member: no rows");
        f.snoozeOnClose = true;
        f.snoozeMinutes = 30;
        expect(settings(f, true)[3].on && settings(f, true)[3].minutes == 30, "snooze on close and its minutes");
    }

    // ---- About's facts ----
    {
        auto text = [](const std::vector<FactRow>& v)
        {
            std::string s;
            for (const FactRow& r : v)
                s += r.label + ": " + r.value + "; ";
            return s;
        };
        Facts f = member();
        expect(text(aboutFacts(f, true)) == "Joining: Anyone can join, free; Content: General; In search: Shown; ", "a member's facts");
        f.fee = 50;
        f.maturePublish = true;
        expect(text(aboutFacts(f, false)) == "Joining: Anyone can join, L$50; Content: Moderate; In search: Hidden; ", "a fee, moderate, hidden");
        f.openEnrollment = false;
        expect(text(aboutFacts(f, true)).rfind("Joining: By invitation; ", 0) == 0, "closed: by invitation");
        Facts n;
        n.openEnrollment = true;
        expect(text(aboutFacts(n, true)) == "Joining: Anyone can join, free; Content: General; ", "not a member: no In search row");
    }

    // ---- the snooze's words and choices ----
    {
        expect(durationText(15) == "15 min" && durationText(60) == "1 hour" && durationText(240) == "4 hours" && durationText(90) == "1 h 30 min",
               "a duration in words");
        expect(snoozeValue(0, 15) == "15 min" && snoozeValue(-1, 15) == "15 min" && snoozeValue(120, 15) == "2 hours", "unset: the default's");
        expect(kSnoozeChoices[0] == 0 && kSnoozeChoices[1] == 15 && kSnoozeChoices[5] == 240, "the choices: the default, then 15 min .. 4 hours");
        expect(snoozeChoiceLabel(0, 15) == "Default (15 min)" && snoozeChoiceLabel(60, 15) == "1 hour", "a choice's words");
    }

    if (gFailures)
        return 1;
    std::printf("ok\n");
    return 0;
}
