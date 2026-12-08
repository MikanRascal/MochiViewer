// #703 The Group window's data model (boards 25 and 25b; data model "group", SSNewUIGroupDocs::kGroupRml): what the
// document binds, and the one event it sends (grev). RmlUi only, no viewer code: the controller (ssnewuigroup.cpp) fills
// it from the viewer, the lab (rmluilab_newui.cpp) from a sample, through the same bind(), so the document and both stay
// in step. The frame's variables (title, status, the menu, a question) are the framework's.
#pragma once

#include "ssnewuipartsbind.h"
#include "ssnewuiwinparts.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <string>
#include <vector>

namespace ssgroupv
{
struct ActRow
{
    std::string label;
    bool        on = true, accent = false;
    bool operator==(const ActRow& o) const { return label == o.label && on == o.on && accent == o.accent; }
};
struct TabRow
{
    std::string label, count; // count: "1,284", "2 new", or empty
    bool operator==(const TabRow& o) const { return label == o.label && count == o.count; }
};
// "You in this group": one row per ssgroup::SettingKind (kind is its int), its words and what it shows.
struct SetRow
{
    std::string label, value; // value: the title's words, the snooze's "30 min"
    int         kind = 0;
    bool        on = false;
    std::string swatch = "none"; // the name tag colour (a background colour), "none" unset
    bool operator==(const SetRow& o) const { return label == o.label && value == o.value && kind == o.kind && on == o.on && swatch == o.swatch; }
};
struct Fact
{
    std::string label, value;
    bool operator==(const Fact& o) const { return label == o.label && value == o.value; }
};
struct FilterChip
{
    std::string label;
    bool        on = false;
    bool operator==(const FilterChip& o) const { return label == o.label && on == o.on; }
};
// A member row slot (a fixed pool; `used` marks the shown ones, `top` in dp from the list's top).
struct MemRow
{
    std::string name, sub, when, initials, id, pic = "none";
    bool        picOn = false, online = false, used = false, selected = false;
    float       top = 0.f;
    bool operator==(const MemRow& o) const
    {
        return name == o.name && sub == o.sub && when == o.when && initials == o.initials && id == o.id && pic == o.pic && picOn == o.picOn &&
               online == o.online && used == o.used && selected == o.selected && top == o.top;
    }
};
struct NoticeRow
{
    std::string subject, from, when, id, attachment, body; // body: shown while the notice is open
    bool        open = false, loading = false, attachOn = true;
    bool operator==(const NoticeRow& o) const
    {
        return subject == o.subject && from == o.from && when == o.when && id == o.id && attachment == o.attachment && body == o.body &&
               open == o.open && loading == o.loading && attachOn == o.attachOn;
    }
};

struct View
{
    bool loading = true;
    // the top
    std::string name, initials, pic = "none", founder, founderId, count;
    bool        picOn = false;
    std::vector<std::string> chips;
    std::vector<ActRow>      face;
    int                      menuKind = 0; // the window's menu opened for: 1 more, 2 the title, 3 the snooze, 4 a member, 5 a notice
    // someone not in the group: the join strip
    bool        joinShown = false, joinOn = false;
    std::string joinText, joinLabel;
    // You in this group
    std::vector<SetRow> settings;
    // the tabs
    std::vector<TabRow> tabs;
    int                 tab = 0;
    // About
    std::string       charter, charterEmpty = "No charter.";
    std::vector<Fact> facts;
    // Members
    std::string             mSearch, mEmpty;
    std::vector<FilterChip> mFilters;
    std::vector<MemRow>     members;
    SSNewUIScroll           mScroll;
    bool                    canInvite = false, mLoading = false;
    // Notices
    std::string            nSearch, nEmpty;
    std::vector<NoticeRow> notices;
    bool                   canSend = false, nLoading = false, composing = false, sendOn = false;
    std::string            cSubject, cBody, cAttach, cHint = "Drop an inventory item here to attach it";
};

// The document's one event: grev('name', ...) with the mouse event; a row's index first.
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    if (auto r = m.RegisterStruct<ActRow>())
    {
        r.RegisterMember("label", &ActRow::label);
        r.RegisterMember("on", &ActRow::on);
        r.RegisterMember("accent", &ActRow::accent);
    }
    if (auto r = m.RegisterStruct<TabRow>())
    {
        r.RegisterMember("label", &TabRow::label);
        r.RegisterMember("count", &TabRow::count);
    }
    if (auto r = m.RegisterStruct<SetRow>())
    {
        r.RegisterMember("label", &SetRow::label);
        r.RegisterMember("value", &SetRow::value);
        r.RegisterMember("kind", &SetRow::kind);
        r.RegisterMember("on", &SetRow::on);
        r.RegisterMember("swatch", &SetRow::swatch);
    }
    if (auto r = m.RegisterStruct<Fact>())
    {
        r.RegisterMember("label", &Fact::label);
        r.RegisterMember("value", &Fact::value);
    }
    if (auto r = m.RegisterStruct<FilterChip>())
    {
        r.RegisterMember("label", &FilterChip::label);
        r.RegisterMember("on", &FilterChip::on);
    }
    if (auto r = m.RegisterStruct<MemRow>())
    {
        r.RegisterMember("name", &MemRow::name);
        r.RegisterMember("sub", &MemRow::sub);
        r.RegisterMember("when", &MemRow::when);
        r.RegisterMember("initials", &MemRow::initials);
        r.RegisterMember("id", &MemRow::id);
        r.RegisterMember("pic", &MemRow::pic);
        r.RegisterMember("picOn", &MemRow::picOn);
        r.RegisterMember("online", &MemRow::online);
        r.RegisterMember("used", &MemRow::used);
        r.RegisterMember("selected", &MemRow::selected);
        r.RegisterMember("top", &MemRow::top);
    }
    if (auto r = m.RegisterStruct<NoticeRow>())
    {
        r.RegisterMember("subject", &NoticeRow::subject);
        r.RegisterMember("from", &NoticeRow::from);
        r.RegisterMember("when", &NoticeRow::when);
        r.RegisterMember("id", &NoticeRow::id);
        r.RegisterMember("attachment", &NoticeRow::attachment);
        r.RegisterMember("body", &NoticeRow::body);
        r.RegisterMember("open", &NoticeRow::open);
        r.RegisterMember("loading", &NoticeRow::loading);
        r.RegisterMember("attachOn", &NoticeRow::attachOn);
    }
    m.RegisterArray<std::vector<ActRow>>();
    m.RegisterArray<std::vector<TabRow>>();
    m.RegisterArray<std::vector<SetRow>>();
    m.RegisterArray<std::vector<Fact>>();
    m.RegisterArray<std::vector<FilterChip>>();
    m.RegisterArray<std::vector<MemRow>>();
    m.RegisterArray<std::vector<NoticeRow>>();
    m.RegisterArray<std::vector<std::string>>();
    bool ok = true;
    ok &= bool(m.Bind("loading", &v.loading));
    ok &= bool(m.Bind("name", &v.name));
    ok &= bool(m.Bind("initials", &v.initials));
    ok &= bool(m.Bind("pic", &v.pic));
    ok &= bool(m.Bind("picOn", &v.picOn));
    ok &= bool(m.Bind("founder", &v.founder));
    ok &= bool(m.Bind("founderId", &v.founderId));
    ok &= bool(m.Bind("count", &v.count));
    ok &= bool(m.Bind("chips", &v.chips));
    ok &= bool(m.Bind("face", &v.face));
    ok &= bool(m.Bind("menuKind", &v.menuKind));
    ok &= bool(m.Bind("joinShown", &v.joinShown));
    ok &= bool(m.Bind("joinOn", &v.joinOn));
    ok &= bool(m.Bind("joinText", &v.joinText));
    ok &= bool(m.Bind("joinLabel", &v.joinLabel));
    ok &= bool(m.Bind("settings", &v.settings));
    ok &= bool(m.Bind("tabs", &v.tabs));
    ok &= bool(m.Bind("tab", &v.tab));
    ok &= bool(m.Bind("charter", &v.charter));
    ok &= bool(m.Bind("charterEmpty", &v.charterEmpty));
    ok &= bool(m.Bind("facts", &v.facts));
    ok &= bool(m.Bind("mSearch", &v.mSearch));
    ok &= bool(m.Bind("mEmpty", &v.mEmpty));
    ok &= bool(m.Bind("mFilters", &v.mFilters));
    ok &= bool(m.Bind("members", &v.members));
    ok &= bool(m.Bind("mCount", &v.mScroll.count));
    ok &= bool(m.Bind("mThumbTop", &v.mScroll.thumbTop));
    ok &= bool(m.Bind("mThumbH", &v.mScroll.thumbH));
    ok &= bool(m.Bind("canInvite", &v.canInvite));
    ok &= bool(m.Bind("mLoading", &v.mLoading));
    ok &= bool(m.Bind("nSearch", &v.nSearch));
    ok &= bool(m.Bind("nEmpty", &v.nEmpty));
    ok &= bool(m.Bind("notices", &v.notices));
    ok &= bool(m.Bind("canSend", &v.canSend));
    ok &= bool(m.Bind("nLoading", &v.nLoading));
    ok &= bool(m.Bind("composing", &v.composing));
    ok &= bool(m.Bind("sendOn", &v.sendOn));
    ok &= bool(m.Bind("cSubject", &v.cSubject));
    ok &= bool(m.Bind("cBody", &v.cBody));
    ok &= bool(m.Bind("cAttach", &v.cAttach));
    ok &= bool(m.Bind("cHint", &v.cHint));
    ok &= ssparts::bindEvent(m, "grev", dispatch);
    return ok;
}
} // namespace ssgroupv
