// #703 The routing table: which classic windows open as the new interface's native panels (task 18).
//
// Decision 12 / rule 11.4: in the new interface a rebuilt panel is used once it does the classic
// window's main job; anything not rebuilt opens its classic window, and there is no per-window switch
// back. People, Profile, Inventory, Chat (Conversations), Appearance (its outfit list and outfit editor, decision
// 22; its wearable editor stays classic), the item previews (animation, sound, gesture; board r6), the chat image preview and Group (boards 25 / 25b) are routed to their native panels by default
// (Inventory since its panel renames, cuts / copies / pastes, multi-selects with ranges, takes drops,
// searches and runs the classic item menus; Received Items and the classic Filters dialog are still
// classic's, through the panel's "Open classic Inventory" row; Chat with the new interface itself since
// the design owner's decision of 2026-11-27, before that on the maintainer's development flag,
// UINewWindowsDev, which no panel uses now).
// With the new interface off, or abandoned (the RmlUi host failed), every window is classic as before.
// The panel's "Open classic X" row (task 16) opens the classic floater once (the bypass). At login the
// classic saved visibility does not reopen a routed panel: the native windows' restore owns it.
//
// This is the one place a classic floater name maps to a native kind. Every way of opening goes
// through it: LLFloaterReg's open requests (toolbar commands, menus, keys, the command surface,
// SLURLs, other code calling showInstance / toggleInstance), LLFloaterSidePanelContainer::showPanel,
// and the pins' native window (commandKind). RLVa: a routed window the classic one could not show
// opens nothing (decide). Standard headers only (tested by scripts/check/test_newui_route.cpp).
#pragma once

#include <string>

namespace ssroute
{
// How a native panel is turned on in the new interface.
enum class Gate
{
    Always,  // always
    DevFlag, // the maintainer's development flag decides (UINewWindowsDev, read at start)
    Never    // not (yet)
};

struct Panel
{
    const char* kind;    // the registered native kind (ssnewuiwindowkinds.h)
    Gate        open;    // the native panel can open (where the new interface opens it directly)
    Gate        route;   // every classic way in opens it (it does the classic window's whole job, rule 11.4)
    const char* classic; // the classic floater it stands for (the "Open classic" row's)
    const char* command; // the toolbar command (commands.xml) whose button opens it ("" none)
};
constexpr Panel kPanels[] = {
    // Inventory: every classic way in opens the native panel (Ctrl+I, the menus, its button, SLURLs).
    { "inventory", Gate::Always, Gate::Always, "inventory", "inventory" },
    { "people", Gate::Always, Gate::Always, "people", "people" },
    { "chat", Gate::Always, Gate::Always, "im_container", "chat" },
    // Profile (board 9b): one native panel per person, routed like People. Its toolbar command keeps its
    // classic command (it asks for your own profile, which comes here through the floater's row).
    { "profile", Gate::Always, Gate::Always, "profile", "" },
    // Appearance (decision 22): the outfit chooser takes the classic Appearance floater's outfit list and its
    // Wearing tab, Edit outfit its outfit editor; the floater's wearable editor (shape, skin ...) stays classic
    // (appearanceTarget below). The Appearance pin opens the chooser.
    { "outfits", Gate::Always, Gate::Always, "appearance", "appearance" },
    { "outfit_editor", Gate::Always, Gate::Always, "appearance", "" },
    // The item previews (board r6): one window per item, every classic way in (the inventory's open and its Play
    // rows, an object's contents, a received item opened on arrival) opens the native one; its "Open classic"
    // row opens the classic preview once (the bypass).
    { "animation", Gate::Always, Gate::Always, "preview_anim", "" },
    { "sound", Gate::Always, Gate::Always, "preview_sound", "" },
    { "gesture", Gate::Always, Gate::Always, "preview_gesture", "" },
    // The chat image preview (an image from a chat link): one window per link, every classic way in (a chat card,
    // the inline preview's Open preview) opens the native one; its "Open classic image preview" row the classic
    // window once (the bypass).
    { "image", Gate::Always, Gate::Always, "chat_image_preview", "" },
    // Group (boards 25 / 25b): one window per group, every classic way in (LLGroupActions::show, a group SLURL, search,
    // a profile's group) opens the native one; its "Open classic group" row and its Roles / Land / Experiences tabs open
    // the classic group floater once (the bypass). Creating a group stays classic (ssnewuiwindow.cpp).
    { "group", Gate::Always, Gate::Always, "group_profile", "" },
};

// The classic floaters a native kind stands for, and what it shows inside ("" its main view).
struct Row
{
    const char* floater;
    const char* kind;
    const char* arg;
};
constexpr Row kRoutes[] = {
    { "inventory", "inventory", "" },
    { "people", "people", "" },
    { "im_container", "chat", "" },
    { "impanel", "chat", "" },
    { "nearby_chat", "chat", "nearby" },
    // both classic profiles (the skin's LegacyProfile picks which one classic code asks for); the person is
    // the request's key (ssnewuiwindow.cpp)
    { "profile", "profile", "" },
    { "legacy_profile", "profile", "" },
    { "imcontacts", "chat", "contacts" }, // the classic Contacts window: the chat's Contacts view
    // the classic Appearance floater: which native panel (or the classic wearable editor) by the request's
    // "type", appearanceTarget below
    { "appearance", "outfits", "" },
    // the item previews: the item is the request's key (ssnewuiwindow.cpp, ssNewUIShowPreview)
    { "preview_anim", "animation", "" },
    { "preview_sound", "sound", "" },
    { "preview_gesture", "gesture", "" },
    { "chat_image_preview", "image", "" }, // the link is the request's key (ssnewuiwindow.cpp, ssNewUIShowImagePreview)
    { "group_profile", "group", "" },      // the group is the request's group_id (ssnewuiwindow.cpp, ssNewUIShowGroup)
};

// The classic Appearance floater (floater_my_appearance) is three windows in one: the outfit list with its
// Wearing tab, the outfit editor and the wearable editor (shape, skin ...). A request says which by its "type"
// (LLSidepanelAppearance::onOpen): none or "my_outfits" the outfit chooser (none: its last view), "now_wearing" its
// Wearing view, "edit_outfit" Edit outfit; any other (edit_shape, edit_physics) the classic wearable editor. While
// the classic floater is busy (it shows, or the camera is customising the avatar) every request is its own: classic
// code switches it to its outfit editor to save the wearable being edited.
struct AppearanceTarget
{
    const char* kind = ""; // "" for the classic floater
    const char* arg  = ""; // the view to show ("" its last)
};
inline AppearanceTarget appearanceTarget(const std::string& type, bool classicBusy)
{
    if (classicBusy)
        return {};
    if (type.empty())
        return { "outfits", "" };
    if (type == "my_outfits")
        return { "outfits", "outfits" };
    if (type == "now_wearing")
        return { "outfits", "wearing" };
    if (type == "edit_outfit")
        return { "outfit_editor", "" };
    return {};
}

struct State
{
    bool newUi     = false; // the new interface runs (its native windows framework)
    bool abandoned = false; // the RmlUi host failed for the process (SSNewUI::abandoned)
    bool devFlag   = false; // UINewWindowsDev as read when the new interface started
    bool bypass    = false; // the panel's "Open classic X" row is opening the classic floater
    bool loginRestore = false; // LLFloaterReg::showInitialVisibleInstances (the classic saved visibility)
};

namespace detail
{
inline bool gateOn(Gate g, const State& s) { return g == Gate::Always || (g == Gate::DevFlag && s.devFlag); }
inline const Panel* panel(const std::string& kind)
{
    for (const Panel& p : kPanels)
        if (kind == p.kind)
            return &p;
    return nullptr;
}
} // namespace detail

// Whether the native panel `kind` can open now (where the new interface opens it directly).
inline bool nativeOn(const std::string& kind, const State& s)
{
    const Panel* p = detail::panel(kind);
    return p && s.newUi && !s.abandoned && detail::gateOn(p->open, s);
}

// Whether every classic way into `kind`'s classic window opens the native panel now.
inline bool routes(const std::string& kind, const State& s)
{
    const Panel* p = detail::panel(kind);
    return p && nativeOn(kind, s) && detail::gateOn(p->route, s);
}

// Login: the new interface is this session's (`chosen`: UIRenderer 2) but its windows have not started yet (they
// start in world; offline IMs come in before). A request for `kind` meanwhile waits for its native panel, as it
// would go there once started, rather than opening the classic window.
inline bool coming(const std::string& kind, const State& s, bool chosen)
{
    if (!chosen || s.newUi || s.abandoned)
        return false;
    State started = s;
    started.newUi = true;
    return routes(kind, started);
}

// Whether `kind`'s native panel takes a request now: routed, and not inside the classic row's bypass (a classic
// path that needs the classic window: a pick's edit link, the classifieds).
inline bool opensNative(const std::string& kind, const State& s) { return !s.bypass && routes(kind, s); }

struct Route
{
    const char* kind = ""; // "" for the classic floater
    const char* arg  = "";
    bool native() const { return *kind != '\0'; }
};

// Where an open request for the classic floater `floater` goes.
inline Route route(const std::string& floater, const State& s)
{
    if (s.bypass)
        return {};
    for (const Row& r : kRoutes)
        if (floater == r.floater)
            return routes(r.kind, s) ? Route{ r.kind, r.arg } : Route{};
    return {};
}

enum class Open
{
    Classic, // not ours: the classic code opens (or refuses) it as always
    Native,  // the native panel opens
    Blocked, // routed, but the classic floater could not show (RLVa): nothing opens
    Skip     // routed, asked by the classic login visibility: nothing opens (the native restore owns login)
};

// `allowed`: the classic floater could show (LLFloaterReg::canShowInstance and, for a side panel
// container, LLFloaterSidePanelContainer::canShowPanel).
inline Open decide(const std::string& floater, const State& s, bool allowed)
{
    if (!route(floater, s).native())
        return Open::Classic;
    if (s.loginRestore)
        return Open::Skip;
    return allowed ? Open::Native : Open::Blocked;
}

// The native kind a toolbar command's button opens ("" for none, or while that kind is not routed: the
// button runs its classic command, which opens the classic window).
inline const char* commandKind(const std::string& command, const State& s)
{
    for (const Panel& p : kPanels)
        if (*p.command && command == p.command)
            return routes(p.kind, s) ? p.kind : "";
    return "";
}

// The classic floater a native kind stands for ("" for none).
inline const char* classicFloater(const std::string& kind)
{
    for (const Panel& p : kPanels)
        if (kind == p.kind)
            return p.classic;
    return "";
}

// LLFloaterSidePanelContainer::showPanel(floater, panel): only the floater's own main content is the
// native panel's (People's list); another panel in it (group info, group creation) opens classic.
inline bool panelRoutes(const std::string& floater, const std::string& panel)
{
    if (panel == "main_panel")
        return true;
    // (Appearance: its outfit list, which classic code shows after an outfit is saved, show_created_outfit_ui)
    if (floater == "appearance" && panel == "panel_outfits_inventory")
        return true;
    return floater == "people" && panel == "panel_people";
}
// Group info and group creation: the native People has neither, so while People is routed they open in
// the group floaters (as ShowGroupFloaters does), never in a classic People beside the native one.
inline bool groupFloaters(bool showGroupFloatersSetting, const State& s)
{
    return showGroupFloatersSetting || routes("people", s);
}

// A People view toggled from the menu (Ctrl+Shift+A ...): open, in front and on that view, it closes;
// anything else shows that view.
enum class Toggle
{
    Close,
    Show
};
inline Toggle toggleView(bool open, bool front, bool showing)
{
    return open && front && showing ? Toggle::Close : Toggle::Show;
}
} // namespace ssroute
