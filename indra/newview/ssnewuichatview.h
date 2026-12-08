// #703 The Conversations window's data model ("chat", SSNewUIWindowDocs::kChatRml): what the document binds and the one
// event it sends (window framework stage 2b, design 5.3). RmlUi only, no viewer code: the controller (ssnewuichat.cpp)
// fills it from the viewer, the lab (rmluilab_newui.cpp) from a sample, through the same bind(), so the document and
// both stay in step. The frame's variables (title, status, the menu, a question) are the framework's; the rules are
// ssnewuichatpanel.h.
//
// A line of the log carries what only the viewer knows about it (its notification, its sender's id, where it was
// said): the view takes that as a template argument, `Extra`, a base of each line. The lab gives none.
#pragma once

#include "ssnewuichatpanel.h"
#include "ssnewuichatrequestmodel.h"
#include "ssnewuihistoryscroll.h"
#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <string>
#include <vector>

namespace sschat
{
// A conversation in the rail (boards 7a / 7b).
struct Tab
{
    std::string name;
    int         unread   = 0;
    bool        closable = false;
    std::string avatar = "none", pictureSource; // (pictureSource: the controller's, not bound)
    bool pictureReady = false, online = false, offline = false, friendFlag = false;
    bool nearby = false, group = false, typing = false;
    std::string initials, initial, disc = "none", count, tip; // the stand-in, the mark, the tooltip's caption
    std::string person; // a friend's conversation: whose card a rest on the row opens (decision 21; "" none)
    bool operator==(const Tab&) const = default;
};
// A row of Contacts (board 7c): a section header, a friend, a group, "Show N more", "Search all residents…"
// (kind: sschat::RowKind).
struct KRow
{
    int kind = 0;
    std::string label, count, initial, disc = "none", avatar = "none";
    bool open = true, pictureReady = false, offline = false, groups = false, sel = false;
    // decision 21 (board 21): a friend's id (whose card a rest or a click opens) and what they let you do,
    // in words ("" where they do not): the pin, the pencil
    std::string person, mapTip, editTip;
    bool operator==(const KRow&) const = default;
};
// A completion row (the field's list): an emoji's glyph, drawn in the emoji font, then its ":code:"; a name has no glyph.
struct SuggestRow
{
    std::string glyph, text;
};
// The chat line's text again, word by word, under the field (transparent): a misspelled word is underlined.
struct SpellSeg
{
    std::string text;
    bool        bad = false;
    bool operator==(const SpellSeg&) const = default;
};
struct EmojiCell
{
    std::string glyph, name;
    bool operator==(const EmojiCell&) const = default;
};
// #1704 A box of the log's selection behind a line's characters (dp from the line's top left).
struct SelBox
{
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    bool  operator==(const SelBox& o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
};
// A match of the find bar behind a line's characters (dp from the line's top left); `cur` the current one.
struct FindBox
{
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    bool  cur = false;
    bool  operator==(const FindBox& o) const { return x == o.x && y == o.y && w == o.w && h == o.h && cur == o.cur; }
};

struct NoExtra
{
};
// A line of the log as the document shows it; `Extra` is what the viewer knows besides.
template <class Extra = NoExtra> struct LineT : Extra
{
    std::string from, text, time, rich, displaySender; // (displaySender binds as "sender")
    std::string color  = "#ffffffff";
    std::string avatar = "none";
    bool        pictureReady = false, avatarUser = false, object = false;
    std::string cardTitle, cardText, cardImage = "none", cardAvatarUrl;
    bool        cardPresent = false, cardPicture = false, cardIsImage = false;
    std::string senderUrl;
    std::string requestId, requestStatus;
    bool        requestPresent = false;
    std::vector<ssnewui::ChatRequestButton> requestButtons;
    bool        friendFlag = false, offline = false;
    bool        groupHead = true;
    bool        sys = false, hist = false, emote = false, self = false;
    bool        sel = false;      // in the log's selection (dragged over)
    std::vector<SelBox>  selr;    // what of it is selected (#1704)
    std::vector<FindBox> findr;   // the find bar's matches in it
};

template <class Extra = NoExtra> struct ViewT
{
    // the rail and the log
    std::vector<Tab>          tabs;
    int                       current = 0;
    bool                      single = false, grouped = false;
    std::string               peer;
    std::vector<LineT<Extra>> msgs;
    sswin::HistoryThumb       thumb; // binds thumbTop, thumbH
    bool                      older = false, stamps = true;
    std::string               olderText, newerText, emptyText, typing;
    int                       chatFont = 1; // ChatFontSize: 0 small, 1 medium, 2 big
    // the line
    std::string             line, hint;
    std::vector<SuggestRow> suggestRows;
    int                     suggestAt = 0;
    std::vector<SpellSeg>   spell;
    // the column and Contacts (boards 7a-7c)
    bool              colWide = false, contactsOn = false;
    float             colW    = kColumnCollapsedDp;
    std::string       contactQuery;
    std::vector<KRow> krows;
    // a rest's card on a row
    bool        tipOn = false, tipFriend = false;
    float       tipX = 0.f, tipY = 0.f;
    std::string tipName, tipCap;
    // the emoji picker
    bool                   emojiOpen = false;
    std::string            emojiQuery;
    std::vector<EmojiCell> emojis;
    // the find bar (Ctrl+F): its query, "n of N", and "Search older messages" while the disk has more
    bool        findOn = false, findOlderOn = false, findLoading = false;
    std::string findQuery, findLabel, findOlderText;
};
using View = ViewT<>;

// The document's one event: chev('name', ...). Its names: pick(tab), closeTab(tab), scroll(wheel), historyPage(),
// toNewest(), complete(row), lineMenu(), messageMenu(line), chatLink(), cardOpen(line), cardPointer(), requestReply(id, name),
// railMenu(tab), outside(), pickerWheel(), openContacts(), contactSection(row), contactMore(), contactOpen(row),
// contactMessage(row), contactMenu(row), groupsMenu(), searchResident(), emojiToggle(), emojiPick(cell), findStep(forward),
// closeFind(), findOlder().
template <class Extra> bool bind(Rml::DataModelConstructor& m, ViewT<Extra>& v, const ssparts::Dispatch& dispatch)
{
    using Line = LineT<Extra>;
    if (auto t = m.template RegisterStruct<Tab>())
    {
        t.RegisterMember("name", &Tab::name);
        t.RegisterMember("person", &Tab::person);
        t.RegisterMember("unread", &Tab::unread);
        t.RegisterMember("closable", &Tab::closable);
        t.RegisterMember("avatar", &Tab::avatar);
        t.RegisterMember("pictureReady", &Tab::pictureReady);
        t.RegisterMember("online", &Tab::online);
        t.RegisterMember("offline", &Tab::offline);
        t.RegisterMember("friendFlag", &Tab::friendFlag);
        t.RegisterMember("nearby", &Tab::nearby);
        t.RegisterMember("group", &Tab::group);
        t.RegisterMember("typing", &Tab::typing);
        t.RegisterMember("initials", &Tab::initials);
        t.RegisterMember("initial", &Tab::initial);
        t.RegisterMember("disc", &Tab::disc);
        t.RegisterMember("count", &Tab::count);
    }
    m.template RegisterArray<std::vector<Tab>>();
    if (auto k = m.template RegisterStruct<KRow>())
    {
        k.RegisterMember("kind", &KRow::kind);
        k.RegisterMember("label", &KRow::label);
        k.RegisterMember("count", &KRow::count);
        k.RegisterMember("initial", &KRow::initial);
        k.RegisterMember("disc", &KRow::disc);
        k.RegisterMember("avatar", &KRow::avatar);
        k.RegisterMember("open", &KRow::open);
        k.RegisterMember("pictureReady", &KRow::pictureReady);
        k.RegisterMember("offline", &KRow::offline);
        k.RegisterMember("groups", &KRow::groups);
        k.RegisterMember("sel", &KRow::sel);
        k.RegisterMember("person", &KRow::person);
        k.RegisterMember("mapTip", &KRow::mapTip);
        k.RegisterMember("editTip", &KRow::editTip);
    }
    m.template RegisterArray<std::vector<KRow>>();
    if (auto r = m.template RegisterStruct<SuggestRow>())
    {
        r.RegisterMember("glyph", &SuggestRow::glyph);
        r.RegisterMember("text", &SuggestRow::text);
    }
    m.template RegisterArray<std::vector<SuggestRow>>();
    if (auto r = m.template RegisterStruct<SpellSeg>())
    {
        r.RegisterMember("text", &SpellSeg::text);
        r.RegisterMember("bad", &SpellSeg::bad);
    }
    m.template RegisterArray<std::vector<SpellSeg>>();
    if (auto e = m.template RegisterStruct<EmojiCell>())
    {
        e.RegisterMember("glyph", &EmojiCell::glyph);
        e.RegisterMember("name", &EmojiCell::name);
    }
    m.template RegisterArray<std::vector<EmojiCell>>();
    if (auto button = m.template RegisterStruct<ssnewui::ChatRequestButton>())
    {
        button.RegisterMember("name", &ssnewui::ChatRequestButton::name);
        button.RegisterMember("label", &ssnewui::ChatRequestButton::label);
        button.RegisterMember("disabled", &ssnewui::ChatRequestButton::disabled);
    }
    m.template RegisterArray<std::vector<ssnewui::ChatRequestButton>>();
    if (auto b = m.template RegisterStruct<SelBox>())
    {
        b.RegisterMember("x", &SelBox::x);
        b.RegisterMember("y", &SelBox::y);
        b.RegisterMember("w", &SelBox::w);
        b.RegisterMember("h", &SelBox::h);
    }
    m.template RegisterArray<std::vector<SelBox>>();
    if (auto b = m.template RegisterStruct<FindBox>())
    {
        b.RegisterMember("x", &FindBox::x);
        b.RegisterMember("y", &FindBox::y);
        b.RegisterMember("w", &FindBox::w);
        b.RegisterMember("h", &FindBox::h);
        b.RegisterMember("cur", &FindBox::cur);
    }
    m.template RegisterArray<std::vector<FindBox>>();
    if (auto l = m.template RegisterStruct<Line>())
    {
        l.RegisterMember("senderUrl", &Line::senderUrl);
        l.RegisterMember("requestId", &Line::requestId);
        l.RegisterMember("requestPresent", &Line::requestPresent);
        l.RegisterMember("requestStatus", &Line::requestStatus);
        l.RegisterMember("requestButtons", &Line::requestButtons);
        l.RegisterMember("cardTitle", &Line::cardTitle);
        l.RegisterMember("cardAvatarUrl", &Line::cardAvatarUrl);
        l.RegisterMember("cardText", &Line::cardText);
        l.RegisterMember("cardImage", &Line::cardImage);
        l.RegisterMember("cardPresent", &Line::cardPresent);
        l.RegisterMember("cardPicture", &Line::cardPicture);
        l.RegisterMember("cardIsImage", &Line::cardIsImage);
        l.RegisterMember("from", &Line::from);
        l.RegisterMember("text", &Line::text);
        l.RegisterMember("rich", &Line::rich);
        l.RegisterMember("sender", &Line::displaySender);
        l.RegisterMember("color", &Line::color);
        l.RegisterMember("friendFlag", &Line::friendFlag);
        l.RegisterMember("offline", &Line::offline);
        l.RegisterMember("avatar", &Line::avatar);
        l.RegisterMember("pictureReady", &Line::pictureReady);
        l.RegisterMember("avatarUser", &Line::avatarUser);
        l.RegisterMember("object", &Line::object);
        l.RegisterMember("groupHead", &Line::groupHead);
        l.RegisterMember("time", &Line::time);
        l.RegisterMember("sys", &Line::sys);
        l.RegisterMember("hist", &Line::hist);
        l.RegisterMember("emote", &Line::emote);
        l.RegisterMember("self", &Line::self);
        l.RegisterMember("sel", &Line::sel);
        l.RegisterMember("selr", &Line::selr);
        l.RegisterMember("findr", &Line::findr);
    }
    m.template RegisterArray<std::vector<Line>>();
    m.template RegisterArray<std::vector<std::string>>();
    bool ok = true;
    ok &= bool(m.Bind("tabs", &v.tabs));
    ok &= bool(m.Bind("current", &v.current));
    ok &= bool(m.Bind("single", &v.single));
    ok &= bool(m.Bind("grouped", &v.grouped));
    ok &= bool(m.Bind("peer", &v.peer));
    ok &= bool(m.Bind("msgs", &v.msgs));
    ok &= bool(m.Bind("thumbTop", &v.thumb.top));
    ok &= bool(m.Bind("thumbH", &v.thumb.height));
    ok &= bool(m.Bind("older", &v.older));
    ok &= bool(m.Bind("olderText", &v.olderText));
    ok &= bool(m.Bind("newerText", &v.newerText));
    ok &= bool(m.Bind("emptyText", &v.emptyText));
    ok &= bool(m.Bind("stamps", &v.stamps));
    ok &= bool(m.Bind("typing", &v.typing));
    ok &= bool(m.Bind("chatFont", &v.chatFont));
    ok &= bool(m.Bind("line", &v.line));
    ok &= bool(m.Bind("hint", &v.hint));
    ok &= bool(m.Bind("suggestRows", &v.suggestRows));
    ok &= bool(m.Bind("suggestAt", &v.suggestAt));
    ok &= bool(m.Bind("spell", &v.spell));
    ok &= bool(m.Bind("colWide", &v.colWide));
    ok &= bool(m.Bind("colW", &v.colW));
    ok &= bool(m.Bind("contactsOn", &v.contactsOn));
    ok &= bool(m.Bind("contactQuery", &v.contactQuery));
    ok &= bool(m.Bind("krows", &v.krows));
    ok &= bool(m.Bind("tipOn", &v.tipOn));
    ok &= bool(m.Bind("tipX", &v.tipX));
    ok &= bool(m.Bind("tipY", &v.tipY));
    ok &= bool(m.Bind("tipName", &v.tipName));
    ok &= bool(m.Bind("tipCap", &v.tipCap));
    ok &= bool(m.Bind("tipFriend", &v.tipFriend));
    ok &= bool(m.Bind("emojiOpen", &v.emojiOpen));
    ok &= bool(m.Bind("emojiQuery", &v.emojiQuery));
    ok &= bool(m.Bind("emojis", &v.emojis));
    ok &= bool(m.Bind("findOn", &v.findOn));
    ok &= bool(m.Bind("findQuery", &v.findQuery));
    ok &= bool(m.Bind("findLabel", &v.findLabel));
    ok &= bool(m.Bind("findOlderOn", &v.findOlderOn));
    ok &= bool(m.Bind("findLoading", &v.findLoading));
    ok &= bool(m.Bind("findOlderText", &v.findOlderText));
    ok &= ssparts::bindEvent(m, "chev", dispatch);
    return ok;
}
} // namespace sschat
