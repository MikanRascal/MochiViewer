// #703 Tests for the Profile panel's pure rules (indra/newview/ssnewuiprofilepage.h; board 9b, decision 7):
// the tabs and the words that open one, the Copy menu's rows (what each copies and shows, the SLurl and web
// profile link), the birth date and age line, the interests chips, which actions show (yours and theirs),
// the page (read / edit / preview), the changed fields and the footer, what Save sends, the unsaved-close
// decision and the notes saved as you type (checked by bits: never "nan").
#include "ssnewuiprofilepage.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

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
using namespace ssprofile;
std::string acts(const std::vector<Item>& v)
{
    std::string s;
    for (const Item& i : v)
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
Facts stranger()
{
    Facts f;
    f.canMessage = f.canOfferTeleport = f.canPay = f.canMap = f.canBlock = f.canFriend = true;
    return f;
}
} // namespace

int main()
{
    // ---- tabs: board 9b's five, in order, no counts (rule 6.3); a friend's page adds Permissions, last (the owner,
    // 2026-11-30: the friendship switches in a tab of their own, so the other tabs keep their places) ----
    expect(kTabs == 6, "five tabs and a friend's Permissions");
    expect(std::strcmp(tabLabel(Tab::About), "About") == 0 && std::strcmp(tabLabel(Tab::Picks), "Picks") == 0 &&
               std::strcmp(tabLabel(Tab::Groups), "Groups") == 0 && std::strcmp(tabLabel(Tab::FirstLife), "First life") == 0 &&
               std::strcmp(tabLabel(Tab::Notes), "Notes") == 0 && std::strcmp(tabLabel(Tab::Permissions), "Permissions") == 0,
           "tab labels are the board's words, no counts");
    expect(clampTab(-1) == Tab::About && clampTab(6) == Tab::About && clampTab(99999) == Tab::About && clampTab(3) == Tab::FirstLife &&
               clampTab(5) == Tab::Permissions,
           "a garbage tab is About");
    expect(tabs(false, false).size() == 5 && tabs(true, false).size() == 5, "yours has the same five tabs");
    expect(tabs(false, true).size() == 6 && tabs(false, true).back() == Tab::Permissions && tabs(false, true)[4] == Tab::Notes,
           "a friend's page: Permissions after Notes, the others in their places");
    expect(tabs(true, true).size() == 5, "your own page has no Permissions");
    expect(tabShown(Tab::Permissions, false, true) && !tabShown(Tab::Permissions, false, false) && !tabShown(Tab::Permissions, true, true) &&
               tabShown(Tab::Notes, false, false),
           "Permissions shows only on a friend's page (a saved or asked-for Permissions elsewhere is About)");
    {
        Reveal r = reveal("picks");
        expect(r.tabSet && r.tab == Tab::Picks && r.pick.empty(), "'picks' opens Picks");
        r = reveal("pick:0a1b2c3d-0000-4000-8000-000000000001");
        expect(r.tabSet && r.tab == Tab::Picks && r.pick == "0a1b2c3d-0000-4000-8000-000000000001", "'pick:<id>' opens that pick");
        r = reveal("pick:");
        expect(r.tabSet && r.tab == Tab::Picks && r.pick.empty(), "'pick:' with nothing opens Picks");
        expect(reveal("notes").tab == Tab::Notes && reveal("first_life").tab == Tab::FirstLife &&
                   reveal("firstlife").tab == Tab::FirstLife && reveal("groups").tab == Tab::Groups && reveal("about").tab == Tab::About &&
                   reveal("permissions").tab == Tab::Permissions,
               "every tab's word");
        expect(!reveal("").tabSet && !reveal("0a1b2c3d-0000-4000-8000-000000000001").tabSet && !reveal("garbage").tabSet,
               "an id or garbage changes no tab");
    }

    // ---- a friend's three permissions on their profile (the maintainer, 2026-11-29: the easiest spot) ----
    {
        Facts f;
        f.friendOf  = true;
        f.canFriend = true;
        expect(friendship(f), "a friend: the Friendship switches");
        Facts stranger = f;
        stranger.friendOf = false;
        expect(!friendship(stranger), "a stranger: none");
        Facts you = f;
        you.self = true;
        expect(!friendship(you), "yourself: none");
        Facts preview = you;
        preview.preview = true;
        expect(!friendship(preview), "your page as others see it: none");
        Facts hidden = f;
        hidden.canFriend = false;
        expect(!friendship(hidden), "a name RLVa hides (friendship needs the name): none");
    }

    // ---- the Copy menu: UUID, User name, Name, SLurl, Web profile link, each showing what it copies ----
    {
        const std::string id = "8b2e41aa-1234-4c5d-9e0f-00000000d317";
        expect(slurl(id) == "secondlife:///app/agent/8b2e41aa-1234-4c5d-9e0f-00000000d317/about", "the SLurl is the agent's about link");
        expect(shortId(id) == "8b2e\xE2\x80\xA6" "d317", "the UUID shows as its first and last four");
        expect(shortId("abc") == "abc", "a short id shows whole");
        const std::vector<CopyRow> rows =
            copyRows(id, "wren.halloway", "Wren Halloway", "https://my.secondlife.com/wren.halloway");
        expect(rows.size() == 5, "five rows");
        expect(rows[0].label == std::string("UUID") && rows[0].copies == id && rows[0].shows == shortId(id), "UUID row");
        expect(rows[1].label == std::string("User name") && rows[1].copies == "wren.halloway" && rows[1].shows == "wren.halloway",
               "User name row");
        expect(rows[2].label == std::string("Name") && rows[2].copies == "Wren Halloway" && rows[2].shows == "Wren Halloway", "Name row");
        expect(rows[3].label == std::string("SLurl") && rows[3].copies == slurl(id) && rows[3].shows == "secondlife:///\xE2\x80\xA6/about",
               "SLurl row shows the link shortened");
        expect(rows[4].label == std::string("Web profile link") && rows[4].copies == "https://my.secondlife.com/wren.halloway" &&
                   rows[4].shows == "my.secondlife.com/wren.halloway",
               "Web profile link row shows the link without its scheme");
        for (const CopyRow& r : rows)
            expect(r.on, "known values copy");
        const std::vector<CopyRow> loading = copyRows(id, "", "", "");
        expect(loading[0].on && !loading[1].on && !loading[2].on && loading[3].on && !loading[4].on,
               "a value not known yet is greyed, never copied empty");
        const std::string longName(80, 'x');
        expect(clipEnd(longName, 24).size() < longName.size() && clipEnd(longName, 24).find("\xE2\x80\xA6") != std::string::npos,
               "a long value is truncated with an ellipsis");
        expect(clipEnd("\xC3\xA9\xC3\xA9\xC3\xA9", 2) == "\xC3\xA9\xE2\x80\xA6", "truncation never cuts a UTF-8 letter");
        expect(clipEnd("short", 24) == "short", "a short value shows whole");
        expect(webShown("http://example.com/a") == "example.com/a" && webShown("nothing") == "nothing", "scheme dropped");
    }

    // ---- born and age ----
    {
        const Date born{ 2009, 3, 14 }, now{ 2026, 11, 24 };
        expect(bornText(born, false) == "14 March 2009" && bornText(born, true) == "14 March", "the birth date, the year hidden with the age");
        expect(ageText(born, now) == "17 years", "age in years");
        expect(ageText(Date{ 2025, 11, 25 }, now) == "11 months", "under a year: months");
        expect(ageText(Date{ 2025, 11, 24 }, now) == "1 year", "one year");
        expect(ageText(Date{ 2026, 11, 3 }, now) == "21 days" && ageText(Date{ 2026, 11, 23 }, now) == "1 day", "under a month: days");
        expect(ageText(Date{ 2026, 10, 31 }, Date{ 2026, 11, 1 }) == "1 day", "across a month's end");
        expect(ageText(now, now) == "Today", "born today");
        expect(bornLine(born, now, false) == "Born 14 March 2009 \xC2\xB7 17 years", "the board's line");
        expect(bornLine(born, now, true) == "Born 14 March", "age hidden: the day and month only (classic's short form)");
        expect(bornLine(Date{ 0, 0, 0 }, now, false).empty() && bornLine(Date{ 2009, 13, 1 }, now, false).empty() &&
                   bornLine(Date{ 2009, 2, 31 }, now, false).empty() && bornLine(Date{ 2030, 1, 1 }, now, false).empty(),
               "a garbage or future date shows nothing");
    }

    // ---- interests: chips from the checks plus the free text ----
    {
        const std::vector<std::string> c = interestChips(0x1 | 0x2, " Photography ", 0x8, "");
        expect(c.size() == 4 && c[0] == "Build" && c[1] == "Explore" && c[2] == "Photography" && c[3] == "Event Planning",
               "want-to checks, their text, skills, their text");
        expect(interestChips(0, "", 0, "").empty(), "nothing: no chips");
        expect(interestChips(0xFFFFFFFF, "", 0xFFFFFFFF, "").size() == 14, "unknown bits are ignored");
        expect(interestChips(0, "a, b", 0, "   ").size() == 1, "free text is one chip; blank is none");
    }

    // ---- groups on About ----
    expect(kAboutGroups == 2 && showAllGroups(4) == "Show all 4 groups" && showAllGroups(2).empty() && showAllGroups(0).empty(),
           "the first two groups, then Show all N");
    // your own page (the owner, 2026-12-01: none of your groups showed): the profile reply leaves your groups out, so they
    // come from your own list; every one on your page, those others cannot see marked; Preview as others shows theirs only
    {
        const std::vector<bool> listed = { true, false, true };
        expect((groupsShown(listed, false, false) == std::vector<size_t>{ 0, 1, 2 }), "someone else's page: every group the reply gave");
        expect((groupsShown(listed, true, false) == std::vector<size_t>{ 0, 1, 2 }), "your page: every group you are in");
        expect((groupsShown(listed, true, true) == std::vector<size_t>{ 0, 2 }), "previewed as others: only the groups listed in your profile");
        expect(groupHidden(false, true, false) && !groupHidden(true, true, false) && !groupHidden(false, true, true) && !groupHidden(false, false, false),
               "only your own page marks a group others cannot see");
    }

    // ---- a group row's menu (right-click; the owner, 2026-12-02) ----
    {
        const auto labels = [](const std::vector<GroupItem>& items)
        {
            std::string out;
            for (const GroupItem& i : items)
                out += std::string(i.groupStart ? "| " : "") + groupActLabel(i.act) + (i.on ? "" : "(off)") + (i.bad ? "!" : "") + ", ";
            return out;
        };
        GroupFacts g;
        g.self = true; g.member = true; g.listed = true;
        expect(labels(groupMenu(g)) == "Open, Chat, Activate, | Hide from profile, | Leave group...!, ",
               "your own page: open, chat, activate, the profile listing, leave (red, last)");
        g.active = true; g.listed = false;
        expect(labels(groupMenu(g)) == "Open, Chat, Deactivate, | Show in profile, | Leave group...!, ",
               "the active group deactivates; a hidden one shows");
        g.canChangeActive = false;
        expect(labels(groupMenu(g)) == "Open, Chat, Deactivate(off), | Show in profile, | Leave group...(off)!, ",
               "RLVa holding the active group: no switching, no leaving it");
        g.active = false;
        expect(labels(groupMenu(g)) == "Open, Chat, Activate(off), | Show in profile, | Leave group...!, ",
               "RLVa: another group can be left, not activated");
        g.preview = true;
        expect(labels(groupMenu(g)) == "Open, ", "previewed as others: only Open");
        GroupFacts o;
        expect(labels(groupMenu(o)) == "Open, | Join..., ", "someone else's group you are not in: Open, Join");
        o.member = true;
        expect(labels(groupMenu(o)) == "Open, Chat, ", "someone else's group you are in: Open, Chat");
        expect(groupActive(true, true, false) && !groupActive(true, true, true) && !groupActive(false, true, false) &&
                   !groupActive(true, false, false),
               "your own page marks the active group (not in the preview)");
    }

    // ---- actions: theirs ----
    {
        Facts f = stranger();
        expect(acts(face(f)) == "Message*, Offer teleport, Pay, ", "the card's order less Profile, Message filled");
        f.friendOf = true;
        expect(acts(face(f)) == "Message*, Offer teleport, Pay, ", "a friend who does not let you find them: no Show on map");
        f.findsThem = true;
        expect(acts(face(f)) == "Message*, Offer teleport, Pay, Show on map, ", "a friend who lets you find them: Show on map joins");
        f.canMap = false;
        expect(acts(face(f)) == "Message*, Offer teleport, Pay, Show on map~, ", "RLVa @showworldmap greys it");
        f = stranger();
        f.canMessage = false;
        f.canPay     = false;
        expect(acts(face(f)) == "Message*~, Offer teleport, Pay~, ", "greyed, never gone (the face keeps its shape)");
        f = stranger();
        expect(acts(more(f)) == "Add friend, Open classic profile, | Block!, Report, ", "a stranger's more: friendship, classic, then harm");
        f.friendOf = true;
        expect(acts(more(f)) == "Open classic profile, | Remove friend!, Block!, Report, ", "a friend's more");
        f.blocked = true;
        expect(acts(more(f)) == "Open classic profile, | Remove friend!, Unblock, Report, ", "blocked: Unblock in the text colour");
        f = stranger();
        f.canFriend = false;
        f.canBlock  = false;
        expect(acts(more(f)) == "Add friend~, Open classic profile, | Block~!, Report, ", "refused: greyed");
    }
    // ---- actions: yours ----
    {
        Facts f = stranger();
        f.self = true;
        expect(acts(face(f)) == "Change picture, Preview as others, ", "yours: Change picture, Preview as others");
        expect(acts(more(f)) == "Open classic profile, ", "yours: only the classic profile");
        f.preview = true;
        const std::vector<Item> p = face(f);
        expect(acts(p) == "Message*, Offer teleport, Pay, ", "preview: exactly what others see (inert by the page, not greyed)");
        expect(!actsOn(Page::Preview) && actsOn(Page::Edit) && actsOn(Page::Read), "the preview's actions do nothing");
        expect(more(f).empty(), "preview: no more menu");
    }

    // ---- the page ----
    expect(page(false, false) == Page::Read && page(false, true) == Page::Read, "theirs is read-only");
    expect(page(true, false) == Page::Edit && page(true, true) == Page::Preview, "yours edits; preview reads");
    expect(editable(Page::Edit) && !editable(Page::Read) && !editable(Page::Preview), "only Edit edits");
    expect(previewToggle(true, false) && !previewToggle(true, true) && !previewToggle(false, false), "Preview and Back to editing (yours only)");

    // ---- changed fields, the footer, Save ----
    {
        Values saved;
        saved.about = "Sculptor of small things.";
        saved.showInSearch = true;
        Values now = saved;
        expect(changed(saved, now).empty() && footerText(changed(saved, now)).empty(), "nothing changed: no footer");
        expect(!footerShown(changed(saved, now), Page::Edit), "no footer without a change");
        now.about += " Ask me about the garden";
        std::vector<Field> c = changed(saved, now);
        expect(c.size() == 1 && c[0] == Field::About && footerText(c) == "Changed: About you", "the board's footer");
        expect(footerShown(c, Page::Edit) && !footerShown(c, Page::Preview) && !footerShown(c, Page::Read), "footer only while editing");
        now.languages   = "English, Dutch";
        now.showInSearch = false;
        now.wantMask    = 1;
        now.hideAge     = true;
        now.firstLife   = "x";
        c = changed(saved, now);
        expect(footerText(c) == "Changed: About you, First life, Interests, Languages, Show me in search, Hide my age", "every field in order");
        const std::vector<std::string> caps = capFields(c);
        expect(caps.size() == 4 && caps[0] == "sl_about_text" && caps[1] == "fl_about_text" && caps[2] == "allow_publish" && caps[3] == "hide_age",
               "Save sends what classic sends (AgentProfile fields)");
        expect(interestsUpdate(c), "interests and languages go in the classic interests update");
        Values back = saved;
        back.skillsText = "x";
        expect(changed(saved, back).size() == 1 && changed(saved, back)[0] == Field::Interests && interestsUpdate(changed(saved, back)),
               "skills text is Interests");
        expect(!interestsUpdate(changed(saved, saved)) && capFields(changed(saved, saved)).empty(), "nothing to send");
        Values edited = now;
        edited.about = saved.about + " ";
        expect(changed(saved, edited)[0] == Field::About, "a space is a change");
        expect(changed(now, now).empty(), "discard: the saved values again, nothing changed");
    }

    // ---- a reply arriving while you edit: the fields you changed stay yours, the rest follow the server ----
    {
        Values oldSaved, newSaved, now;
        oldSaved.about = "a";
        oldSaved.languages = "English";
        now = oldSaved;
        now.about = "a, edited";
        newSaved = oldSaved;
        newSaved.about = "b";
        newSaved.languages = "English, Dutch";
        newSaved.showInSearch = true;
        newSaved.wantMask = 3;
        const Values r = adopt(now, oldSaved, newSaved);
        expect(r.about == "a, edited", "your edit is kept");
        expect(r.languages == "English, Dutch" && r.showInSearch && r.wantMask == 3, "untouched fields take the reply");
        expect(changed(newSaved, adopt(oldSaved, oldSaved, newSaved)).empty(), "nothing edited: nothing changed after the reply");
    }

    // ---- closing ----
    expect(onClose(false) == CloseStep::Close && onClose(true) == CloseStep::Ask, "closing with unsaved changes asks first");
    expect(answerOf(0) == Answer::Save && answerOf(1) == Answer::Discard && answerOf(2) == Answer::Cancel && answerOf(-1) == Answer::Cancel &&
               answerOf(7) == Answer::Cancel,
           "the classic question's buttons (Save, Discard, Cancel)");
    expect(after(Answer::Save).save && after(Answer::Save).close, "Save: saved, closed");
    expect(!after(Answer::Discard).save && after(Answer::Discard).close, "Discard: closed unsaved");
    expect(!after(Answer::Cancel).save && !after(Answer::Cancel).close, "Cancel: stays open");

    // ---- notes, saved as you type ----
    {
        NotesSaver n;
        n.loaded = true; // (the notes came from the server)
        expect(!n.fire(0.0) && !n.flush(), "nothing typed: nothing saved");
        n.typed(10.0);
        expect(!n.fire(10.5), "not while still typing");
        n.typed(10.8);
        expect(!n.fire(11.5), "each key moves the save on");
        expect(n.fire(11.8 + 0.01), "saved a moment after the last key");
        expect(!n.fire(20.0), "once");
        n.typed(30.0);
        expect(n.flush() && !n.flush() && !n.fire(40.0), "closing saves what is pending, once");
        const double nan = std::numeric_limits<double>::quiet_NaN();
        n.typed(nan);
        expect(n.flush(), "a garbage clock still saves on close");
        n.typed(5.0);
        expect(!n.fire(nan), "a garbage clock never fires early");
        expect(n.fire(5.0 + NotesSaver::kDelay + 0.01), "and fires when the clock is good");
        n.typed(100.0);
        expect(n.fire(50.0), "a clock that went back saves at once rather than never");
    }

    // ---- review fixes ----
    {
        // 1: nothing typed before the notes loaded is saved (it would overwrite the notes on the server)
        NotesSaver n;
        n.typed(1.0);
        expect(!n.fire(5.0) && !n.flush(), "typing before the notes loaded saves nothing");
        n.loaded = true;
        n.typed(10.0);
        expect(n.fire(11.5), "once loaded, typing saves");
        // 4: a save that could not be sent (no capability, e.g. mid-teleport) is tried again
        n.retry(20.0);
        expect(!n.fire(20.5) && n.fire(21.5), "a save not sent is tried again a moment later");
        NotesSaver cold;
        cold.retry(1.0);
        expect(!cold.fire(5.0), "retry before the notes loaded does nothing");
    }
    {
        // 5: a reply asked for before a save's PUT landed must not put the old text back
        Values saved;
        saved.about = "new";
        saved.languages = "English";
        Values reply;
        reply.about = "old";
        reply.languages = "English, Dutch";
        const Values in = incoming(reply, saved, { Field::About });
        expect(in.about == "new" && in.languages == "English, Dutch", "a field whose save is in flight keeps what was saved");
        expect(incoming(reply, saved, {}).about == "old", "nothing in flight: the reply as it is");
        const Values all = incoming(reply, saved, { Field::About, Field::FirstLife, Field::Interests, Field::Languages,
                                                    Field::ShowInSearch, Field::HideAge });
        expect(changed(saved, all).empty(), "every field in flight: the reply changes nothing");
    }
    {
        // 6: Hide my age only once the birth date is known (classic: server support, over a year old)
        const double year = 365.0 * 24 * 60 * 60;
        expect(!hideAgeOffered(true, true, false, 2 * year), "not before the profile loaded");
        expect(hideAgeOffered(true, true, true, 2 * year), "yours, supported, over a year: offered");
        expect(!hideAgeOffered(false, true, true, 2 * year) && !hideAgeOffered(true, false, true, 2 * year) &&
                   !hideAgeOffered(true, true, true, 0.5 * year),
               "theirs, unsupported or under a year: not offered");
        expect(!hideAgeOffered(true, true, true, std::numeric_limits<double>::quiet_NaN()), "a garbage age: not offered");
    }
    {
        // 8: under RLVa's @shownames the rows that tell who it is are greyed (classic's legacy profile menu greys
        // Copy Name and Copy SLurl; the user name tells the same)
        const std::vector<CopyRow> rows = copyRows("8b2e41aa-1234-4c5d-9e0f-00000000d317", "wren.halloway", "Wren Halloway",
                                                   "https://my.secondlife.com/wren.halloway", true);
        expect(rows[0].on && !rows[1].on && !rows[2].on && !rows[3].on, "hidden: UUID only of the identity rows");
        expect(!rows[4].on, "hidden: the web link (it names them) greyed too");
        expect(rows[2].shows.empty() && rows[1].shows.empty(), "hidden: a greyed row shows nothing of them");
    }

    // ---- stage 2: Discard asks in the window (owner decision 3): Enter never discards, Esc keeps editing ----
    {
        int answered = -1;
        const ssparts::Question q = discardQuestion("Discard your changes?", "Discard", "Keep editing",
                                                    [&answered](bool d) { answered = d ? 1 : 0; });
        const ssdialog::Plan p = ssdialog::plan(q.buttons, false);
        int discardAt = -1, keepAt = -1;
        for (size_t i = 0; i < q.buttons.size(); ++i)
            (q.buttons[i].label == "Discard" ? discardAt : keepAt) = int(i);
        expect(q.title == "Discard your changes?" && q.buttons.size() == 2 && discardAt >= 0 && keepAt >= 0, "discard_question_buttons");
        expect(q.buttons[size_t(discardAt)].destructive && !q.buttons[size_t(keepAt)].destructive, "discard_question_destructive");
        expect(p.enter != discardAt, "discard_question_enter_keeps");
        expect(p.esc == keepAt, "discard_question_esc_keeps");
        expect(!p.order.empty() && p.order.back() == keepAt, "discard_question_order");
        q.answer(discardAt);
        expect(answered == 1, "discard_question_answer_discards");
        q.answer(keepAt);
        expect(answered == 0, "discard_question_answer_keeps");
    }

    // ---- sizes (dp) ----
    expect(kPanelW == 468.f && kPanelH == 540.f && kPictureDp == 88.f && kNameDp == 20.f, "board 9b's sizes");

    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("profile: all pass\n");
    return 0;
}
