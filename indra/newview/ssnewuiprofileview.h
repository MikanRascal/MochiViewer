// #703 The Profile panel's data model (board 9b; data model "profile", SSNewUIProfileDocs::kProfileRml): what
// the document binds, and the one event the document sends. RmlUi only, no viewer code: the controller
// (ssnewuiprofile.cpp) fills it from the viewer, the lab (rmluilab_newui.cpp) from a sample, through the
// same bind(), so the document and both stay in step.
#pragma once

#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Variant.h>

#include <functional>
#include <string>
#include <vector>

namespace ssprofile
{
struct ActRow
{
    std::string label;
    bool        on = true, accent = false;
    bool operator==(const ActRow& o) const { return label == o.label && on == o.on && accent == o.accent; }
};
// #1704 A box of the selection behind a text's characters (dp from its frame's top left).
struct SelBox
{
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    bool  operator==(const SelBox& o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
};
struct Chip
{
    std::string label;
    bool        on = false;
    bool operator==(const Chip& o) const { return label == o.label && on == o.on; }
};
struct GroupRow
{
    std::string name, id, initials, pic = "none";
    bool        picOn = false;
    bool        hidden = false; // your own page: a group others cannot see (not listed in your profile)
    bool        active = false; // your own page: your active group (ssprofile::groupActive)
    bool operator==(const GroupRow& o) const
    {
        return name == o.name && id == o.id && initials == o.initials && pic == o.pic && picOn == o.picOn && hidden == o.hidden &&
               active == o.active;
    }
};
struct PickTile
{
    std::string name, where, id, pic = "none";
    bool        picOn = false;
    bool operator==(const PickTile& o) const { return name == o.name && where == o.where && id == o.id && pic == o.pic && picOn == o.picOn; }
};

// A friend's permission switch (the card's): its words and whether it is granted.
struct PermRow
{
    std::string label;
    bool        on = false;
    bool operator==(const PermRow& o) const { return label == o.label && on == o.on; }
};

struct View
{
    // the page: 0 theirs (read), 1 yours (edit), 2 yours as others see it (preview)
    int  page = 0;
    bool loading = true;
    // the top
    std::string name, user, initials, pic = "none", born, partner, partnerId, friendTip = "Friend";
    std::string partnerUrl; // the partner's agent link while their card may show (its hover card)
    bool        picOn = false, friendMark = false, partnerFriend = false;
    int         dot = 0; // 0 none, 1 online, 2 offline
    std::vector<ActRow> face;
    bool        hasMore = true;
    // a friend's Friendship switches and what they let you (ssprofile::friendship)
    bool                 perms = false;
    std::vector<PermRow> permRows;
    std::string          allow, friendship = "Friendship";
    // the popover
    int                 menuKind = 0; // the window's menu (showMenu) opened for: 1 Copy, 2 more, 3 picture, 4 the text's, 6 a group's
    std::vector<SelBox> selBoxes; // the selection in the shown text (#1704)
    // the tabs
    std::vector<std::string> tabs;
    int                      tab = 0;
    // About
    std::string           bio, languages, showAll, bioEmpty;
    std::vector<Chip>     chips;
    std::vector<GroupRow> aboutGroups, groups;
    // Picks (a pick open inside the panel, with a back control)
    std::vector<PickTile> picks;
    bool                  pickOn = false, pickPicOn = false, pickCanTp = false;
    std::string           pickName, pickWhere, pickText, pickPic = "none";
    // First life
    std::string flText, flPic = "none";
    bool        flPicOn = false;
    // Notes (theirs about them: private, saved as you type)
    std::string notes;
    // your page's fields (two-way)
    std::string       eAbout, eFirstLife, eLanguages, eWantText, eSkillsText;
    std::vector<Chip> wantChips, skillChips;
    bool              showInSearch = false, hideAge = false, hideAgeOffered = false, interestsOn = false;
    // the footer
    bool        footOn = false;
    std::string footText;
};

// The document's one event: pev('name', ...) with the mouse event (its button, where it was); a row's index first.
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    if (auto p = m.RegisterStruct<PermRow>())
    {
        p.RegisterMember("label", &PermRow::label);
        p.RegisterMember("on", &PermRow::on);
    }
    m.RegisterArray<std::vector<PermRow>>();
    if (auto r = m.RegisterStruct<ActRow>())
    {
        r.RegisterMember("label", &ActRow::label);
        r.RegisterMember("on", &ActRow::on);
        r.RegisterMember("accent", &ActRow::accent);
    }
    if (auto r = m.RegisterStruct<SelBox>())
    {
        r.RegisterMember("x", &SelBox::x);
        r.RegisterMember("y", &SelBox::y);
        r.RegisterMember("w", &SelBox::w);
        r.RegisterMember("h", &SelBox::h);
    }
    if (auto r = m.RegisterStruct<Chip>())
    {
        r.RegisterMember("label", &Chip::label);
        r.RegisterMember("on", &Chip::on);
    }
    if (auto r = m.RegisterStruct<GroupRow>())
    {
        r.RegisterMember("name", &GroupRow::name);
        r.RegisterMember("id", &GroupRow::id);
        r.RegisterMember("initials", &GroupRow::initials);
        r.RegisterMember("pic", &GroupRow::pic);
        r.RegisterMember("picOn", &GroupRow::picOn);
        r.RegisterMember("hidden", &GroupRow::hidden);
        r.RegisterMember("active", &GroupRow::active);
    }
    if (auto r = m.RegisterStruct<PickTile>())
    {
        r.RegisterMember("name", &PickTile::name);
        r.RegisterMember("where", &PickTile::where);
        r.RegisterMember("id", &PickTile::id);
        r.RegisterMember("pic", &PickTile::pic);
        r.RegisterMember("picOn", &PickTile::picOn);
    }
    m.RegisterArray<std::vector<ActRow>>();
    m.RegisterArray<std::vector<SelBox>>();
    m.RegisterArray<std::vector<Chip>>();
    m.RegisterArray<std::vector<GroupRow>>();
    m.RegisterArray<std::vector<PickTile>>();
    m.RegisterArray<std::vector<std::string>>();
    bool ok = true;
    ok &= bool(m.Bind("page", &v.page));
    ok &= bool(m.Bind("loading", &v.loading));
    ok &= bool(m.Bind("name", &v.name));
    ok &= bool(m.Bind("user", &v.user));
    ok &= bool(m.Bind("initials", &v.initials));
    ok &= bool(m.Bind("pic", &v.pic));
    ok &= bool(m.Bind("picOn", &v.picOn));
    ok &= bool(m.Bind("born", &v.born));
    ok &= bool(m.Bind("partner", &v.partner));
    ok &= bool(m.Bind("partnerId", &v.partnerId));
    ok &= bool(m.Bind("partnerFriend", &v.partnerFriend));
    ok &= bool(m.Bind("partnerUrl", &v.partnerUrl));
    ok &= bool(m.Bind("friendTip", &v.friendTip));
    ok &= bool(m.Bind("friendMark", &v.friendMark));
    ok &= bool(m.Bind("dot", &v.dot));
    ok &= bool(m.Bind("face", &v.face));
    ok &= bool(m.Bind("perms", &v.perms));
    ok &= bool(m.Bind("permRows", &v.permRows));
    ok &= bool(m.Bind("allow", &v.allow));
    ok &= bool(m.Bind("friendship", &v.friendship));
    ok &= bool(m.Bind("hasMore", &v.hasMore));
    ok &= bool(m.Bind("menuKind", &v.menuKind));
    ok &= bool(m.Bind("selBoxes", &v.selBoxes));
    ok &= bool(m.Bind("tabs", &v.tabs));
    ok &= bool(m.Bind("tab", &v.tab));
    ok &= bool(m.Bind("bio", &v.bio));
    ok &= bool(m.Bind("bioEmpty", &v.bioEmpty));
    ok &= bool(m.Bind("languages", &v.languages));
    ok &= bool(m.Bind("showAll", &v.showAll));
    ok &= bool(m.Bind("chips", &v.chips));
    ok &= bool(m.Bind("aboutGroups", &v.aboutGroups));
    ok &= bool(m.Bind("groups", &v.groups));
    ok &= bool(m.Bind("picks", &v.picks));
    ok &= bool(m.Bind("pickOn", &v.pickOn));
    ok &= bool(m.Bind("pickPicOn", &v.pickPicOn));
    ok &= bool(m.Bind("pickCanTp", &v.pickCanTp));
    ok &= bool(m.Bind("pickName", &v.pickName));
    ok &= bool(m.Bind("pickWhere", &v.pickWhere));
    ok &= bool(m.Bind("pickText", &v.pickText));
    ok &= bool(m.Bind("pickPic", &v.pickPic));
    ok &= bool(m.Bind("flText", &v.flText));
    ok &= bool(m.Bind("flPic", &v.flPic));
    ok &= bool(m.Bind("flPicOn", &v.flPicOn));
    ok &= bool(m.Bind("notes", &v.notes));
    ok &= bool(m.Bind("eAbout", &v.eAbout));
    ok &= bool(m.Bind("eFirstLife", &v.eFirstLife));
    ok &= bool(m.Bind("eLanguages", &v.eLanguages));
    ok &= bool(m.Bind("eWantText", &v.eWantText));
    ok &= bool(m.Bind("eSkillsText", &v.eSkillsText));
    ok &= bool(m.Bind("wantChips", &v.wantChips));
    ok &= bool(m.Bind("skillChips", &v.skillChips));
    ok &= bool(m.Bind("showInSearch", &v.showInSearch));
    ok &= bool(m.Bind("hideAge", &v.hideAge));
    ok &= bool(m.Bind("hideAgeOffered", &v.hideAgeOffered));
    ok &= bool(m.Bind("interestsOn", &v.interestsOn));
    ok &= bool(m.Bind("footOn", &v.footOn));
    ok &= bool(m.Bind("footText", &v.footText));
    ok &= ssparts::bindEvent(m, "pev", dispatch);

    return ok;
}
} // namespace ssprofile
