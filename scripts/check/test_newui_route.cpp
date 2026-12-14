// #703 Tests for the routing table (indra/newview/ssnewuiwindowroute.h): which classic window opens as
// a native panel, per state (the new interface on / off / abandoned, the maintainer's development flag,
// the classic row's one-shot bypass), RLVa's refusal, the toolbar commands and the side panels.
#include "ssnewuiwindowroute.h"

#include <cstdio>
#include <cstring>
#include <string>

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
bool is(const char* a, const char* b) { return a && b && std::strcmp(a, b) == 0; }
} // namespace

int main()
{
    using namespace ssroute;

    State off; // the classic interface
    State on;
    on.newUi = true;
    State dev = on;
    dev.devFlag = true;
    State abandoned = dev;
    abandoned.abandoned = true;
    State bypass = dev;
    bypass.bypass = true;

    // The classic interface: everything opens classic.
    for (const char* f : { "inventory", "people", "im_container", "nearby_chat", "impanel", "preferences" })
        expect(!route(f, off).native(), "new interface off: every window is classic");
    expect(!nativeOn("inventory", off) && !nativeOn("people", off) && !nativeOn("chat", off), "new interface off: no native kind");

    // The new interface with default settings (decision 12, the owner's ruling of task 18's review):
    // People, Inventory and chat native for every classic way in (rule 11.4: they do the classic window's
    // job; chat with the new interface since the design owner's decision of 2026-11-27); the rest classic.
    expect(is(route("people", on).kind, "people"), "default: People is native");
    expect(is(route("inventory", on).kind, "inventory"), "default: Inventory is native");
    expect(nativeOn("inventory", on) && nativeOn("people", on), "default: the native Inventory and People can open");
    expect(routes("people", on) && routes("inventory", on), "default: People and Inventory routed");
    expect(nativeOn("chat", on) && routes("chat", on), "default: chat native with the new interface");
    for (const char* f : { "im_container", "nearby_chat", "impanel" })
        expect(is(route(f, on).kind, "chat"), "default: conversations native");
    // The item previews (board r6): each classic preview opens its native window; off, abandoned or in the
    // bypass the classic one (the "Open classic" row).
    expect(is(route("preview_anim", on).kind, "animation") && routes("animation", on), "default: an animation opens natively");
    expect(!route("preview_anim", off).native() && !route("preview_anim", abandoned).native() && !route("preview_anim", bypass).native(),
           "an animation opens classic without the new interface, abandoned or through the classic row");
    expect(is(classicFloater("animation"), "preview_anim"), "the animation window stands for preview_anim");
    expect(is(route("preview_sound", on).kind, "sound") && is(classicFloater("sound"), "preview_sound"), "default: a sound opens natively");
    expect(!route("preview_sound", bypass).native(), "a sound opens classic through the classic row");
    expect(is(route("preview_gesture", on).kind, "gesture") && is(classicFloater("gesture"), "preview_gesture"), "default: a gesture opens natively");
    expect(decide("preview_anim", on, false) == Open::Blocked, "a refused preview opens nothing");
    for (const char* f : { "preview_texture", "preview_notecard", "preview_script" })
        expect(!route(f, on).native(), "default: the previews not rebuilt stay classic");
    for (const char* f : { "preferences", "fs_radar", "blocked", "world_map", "snapshot", "" })
        expect(!route(f, on).native(), "default: a window not rebuilt stays classic");

    // The development flag on: the native chat as before.
    expect(is(route("im_container", dev).kind, "chat"), "flag on: conversations native");
    expect(is(route("impanel", dev).kind, "chat"), "flag on: a torn-off conversation native");
    expect(is(route("nearby_chat", dev).kind, "chat") && is(route("nearby_chat", dev).arg, "nearby"), "flag on: nearby chat shows Nearby");
    // The classic Contacts window (the Contacts command, the menu): the native chat's Contacts view, so
    // a "Contacts" door never brings the classic Conversations up beside the native one (in-game).
    expect(is(route("imcontacts", dev).kind, "chat") && is(route("imcontacts", dev).arg, "contacts"), "flag on: Contacts in the native chat");
    expect(is(route("imcontacts", on).kind, "chat") && is(route("imcontacts", on).arg, "contacts"), "default: Contacts in the native chat");
    expect(is(route("people", dev).kind, "people"), "flag on: People native");
    expect(is(route("inventory", dev).kind, "inventory"), "flag on: Inventory native as without it (the flag is chat's alone)");

    // Abandoned (the RmlUi host failed): classic again, flag or not.
    for (const char* f : { "inventory", "people", "im_container", "nearby_chat" })
        expect(!route(f, abandoned).native(), "abandoned: every window classic");
    expect(!nativeOn("inventory", abandoned) && !nativeOn("chat", abandoned), "abandoned: no native kind");

    // "Open classic X" (task 16's one-shot bypass): the classic floater opens.
    for (const char* f : { "inventory", "people", "im_container" })
        expect(!route(f, bypass).native(), "bypass: the classic floater opens");
    expect(nativeOn("inventory", bypass), "bypass does not switch a kind off (only that one open)");

    // RLVa: a routed window the classic one could not show opens nothing; others are not ours to judge.
    expect(decide("people", on, true) == Open::Native, "allowed: the native panel");
    expect(decide("people", on, false) == Open::Blocked, "refused People: nothing opens");
    expect(decide("inventory", on, false) == Open::Blocked, "refused Inventory (@showinv): nothing opens");
    expect(decide("im_container", on, false) == Open::Blocked, "refused chat: nothing opens (as People)");
    expect(decide("world_map", on, false) == Open::Classic, "a window not rebuilt: classic decides");
    expect(decide("inventory", off, false) == Open::Classic, "classic interface: classic decides");
    expect(decide("people", bypass, true) == Open::Classic, "bypass: classic");

    // Login: the classic saved visibility (showInitialVisibleInstances) does not open a routed native
    // panel; the native windows' own restore owns login for routed kinds. Others restore classic.
    {
        State login = on;
        login.loginRestore = true;
        expect(decide("people", login, true) == Open::Skip, "login: a routed panel is the native restore's");
        expect(decide("inventory", login, true) == Open::Skip, "login: the routed Inventory is the native restore's");
        expect(decide("im_container", login, true) == Open::Skip, "login: the native chat's restore");
        State loginDev = dev;
        loginDev.loginRestore = true;
        expect(decide("im_container", loginDev, true) == Open::Skip, "login, flag on: the native chat's restore");
    }

    // The toolbar commands (pins, the tool grid): their native window, only while it is on.
    expect(is(commandKind("people", on), "people"), "commands: the People pin native");
    expect(is(commandKind("inventory", on), "inventory"), "commands: the Inventory pin opens the native Inventory");
    expect(is(commandKind("chat", on), "chat"), "commands: the chat pin native");
    expect(is(commandKind("chat", dev), "chat"), "commands: chat pin native with the flag on");
    expect(is(commandKind("snapshot", dev), "") && is(commandKind("", dev), ""), "commands: others none");
    expect(is(commandKind("people", off), "") && is(commandKind("people", abandoned), ""), "commands: none without the new interface");

    // The classic floater each kind stands for (and it routes back to that kind).
    expect(is(classicFloater("chat"), "im_container"), "chat's classic is Conversations");
    expect(is(classicFloater("people"), "people") && is(classicFloater("inventory"), "inventory"), "People / Inventory classic");
    expect(is(classicFloater("camera"), ""), "unknown kind: none");
    {
        State all = dev; // (a table whose rows all route: each kind's classic floater comes back to it)
        for (const Panel& p : kPanels)
            expect(classicFloater(p.kind) == p.classic, "each kind names its classic floater");
        expect(is(route("people", all).kind, "people") && is(route("im_container", all).kind, "chat"), "routed classic floaters come back to their kind");
    }

    // Group info / group creation: People's native panel has none, so while People is routed they open
    // in the group floaters (as ShowGroupFloaters), never in a classic People beside the native one.
    expect(groupFloaters(false, on), "People routed: group floaters");
    expect(groupFloaters(true, off) && !groupFloaters(false, off), "classic interface: the setting decides");
    expect(!groupFloaters(false, abandoned), "abandoned: the setting decides");

    // A People view toggled from the menu (Ctrl+Shift+A ...): open, in front and on that view closes;
    // anything else shows that view.
    expect(toggleView(true, true, true) == Toggle::Close, "toggle: open, front, that view: close");
    expect(toggleView(true, true, false) == Toggle::Show, "toggle: another view: switch to it");
    expect(toggleView(true, false, true) == Toggle::Show, "toggle: behind: bring it up");
    expect(toggleView(false, false, false) == Toggle::Show, "toggle: closed: open it");

    // Profile (board 9b): native by default like People, from both classic profile floaters (the skin's
    // LegacyProfile picks which one classic code asks for); "Open classic profile" opens classic once;
    // the toolbar's Profile command keeps its classic command (it asks for your own profile, which routes).
    expect(is(route("profile", on).kind, "profile") && is(route("legacy_profile", on).kind, "profile"), "default: Profile is native");
    expect(nativeOn("profile", on) && routes("profile", on), "default: Profile routed");
    expect(!route("profile", off).native() && !route("profile", abandoned).native() && !route("legacy_profile", bypass).native(),
           "Profile classic without the new interface, abandoned, or through the classic row");
    expect(decide("profile", on, false) == Open::Blocked, "a refused profile opens nothing");
    {
        State login = on;
        login.loginRestore = true;
        expect(decide("profile", login, true) == Open::Skip, "login: no classic profile comes back over the native one");
    }
    expect(is(commandKind("profile", on), "") && is(commandKind("", on), ""), "commands: the Profile pin runs its classic command");
    expect(is(classicFloater("profile"), "profile"), "Profile's classic is the profile floater");
    // The chat image preview (an image from a chat link): its own native window, one per link, from every classic
    // way in (a chat card, the inline preview's Open preview); off, abandoned or through its "Open classic image
    // preview" row the classic floater.
    expect(is(route("chat_image_preview", on).kind, "image") && routes("image", on), "default: a chat image opens natively");
    expect(!route("chat_image_preview", off).native() && !route("chat_image_preview", abandoned).native() &&
               !route("chat_image_preview", bypass).native(),
           "a chat image opens classic without the new interface, abandoned or through the classic row");
    expect(is(classicFloater("image"), "chat_image_preview"), "the image window stands for chat_image_preview");
    expect(decide("chat_image_preview", on, false) == Open::Blocked, "a refused image preview opens nothing");
    expect(is(commandKind("", on), ""), "the image window has no toolbar command");
    expect(!route("preview_texture", on).native(), "an inventory texture's preview stays classic");
    // A classic path that needs the classic profile (a pick's edit link, classifieds) runs inside the bypass:
    // the native profile does not take it.
    expect(opensNative("profile", on) && !opensNative("profile", bypass) && !opensNative("profile", off), "the bypass sends a profile classic");
    // Group (boards 25 / 25b): one native window per group, from the classic group floater (LLGroupActions::show,
    // SLURLs, search); "Open classic group" and the Roles / Land / Experiences tabs open classic once (the bypass).
    expect(is(route("group_profile", on).kind, "group") && routes("group", on) && nativeOn("group", on), "default: Group is native");
    expect(!route("group_profile", off).native() && !route("group_profile", abandoned).native() && !route("group_profile", bypass).native(),
           "Group: classic when off, abandoned, or from the classic row");
    expect(opensNative("group", on) && !opensNative("group", bypass), "the bypass sends a group classic");
    expect(decide("group_profile", on, false) == Open::Blocked, "a refused group opens nothing");
    expect(is(classicFloater("group"), "group_profile") && is(commandKind("groups", on), ""), "Group's classic is the group floater; no pin");

    // Appearance (decision 22): the classic floater routes to the outfit chooser; the request's "type" picks the
    // chooser's view, Edit outfit, or the classic wearable editor; while the classic floater is busy (it shows, or
    // the camera customises the avatar) every request stays classic.
    expect(is(route("appearance", on).kind, "outfits"), "default: Appearance is the outfit chooser");
    expect(!route("appearance", off).native() && !route("appearance", abandoned).native() && !route("appearance", bypass).native(),
           "Appearance classic without the new interface, abandoned, or through the classic row");
    expect(routes("outfits", on) && routes("outfit_editor", on) && !routes("outfit_editor", off), "the two outfit panels routed");
    expect(decide("appearance", on, false) == Open::Blocked, "a refused Appearance opens nothing");
    {
        State login = on;
        login.loginRestore = true;
        expect(decide("appearance", login, true) == Open::Skip, "login: the classic Appearance does not come back over the chooser");
    }
    expect(is(appearanceTarget("", false).kind, "outfits") && is(appearanceTarget("", false).arg, ""), "a plain open: the chooser, its last view");
    expect(is(appearanceTarget("my_outfits", false).kind, "outfits") && is(appearanceTarget("my_outfits", false).arg, "outfits"),
           "My outfits: the chooser on Outfits");
    expect(is(appearanceTarget("now_wearing", false).kind, "outfits") && is(appearanceTarget("now_wearing", false).arg, "wearing"),
           "Now wearing: the chooser on Wearing");
    expect(is(appearanceTarget("edit_outfit", false).kind, "outfit_editor"), "Edit outfit: the outfit editor");
    expect(is(appearanceTarget("edit_shape", false).kind, "") && is(appearanceTarget("edit_physics", false).kind, ""),
           "the wearable editor stays classic");
    expect(is(appearanceTarget("", true).kind, "") && is(appearanceTarget("edit_outfit", true).kind, "") &&
               is(appearanceTarget("my_outfits", true).kind, ""),
           "the classic floater busy: every request is its own");
    expect(is(commandKind("appearance", on), "outfits") && is(commandKind("appearance", off), ""), "commands: the Appearance pin opens the chooser");
    expect(is(classicFloater("outfits"), "appearance") && is(classicFloater("outfit_editor"), "appearance"), "both outfit panels' classic is Appearance");
    expect(panelRoutes("appearance", "panel_outfits_inventory") && !panelRoutes("appearance", "panel_outfit_edit"),
           "Appearance's outfit list routes (after a save); its other panels do not");

    // Side panels (LLFloaterSidePanelContainer::showPanel(floater, panel)): only the floater's own main
    // content is the native panel's; People's group info and group creation stay classic.
    expect(panelRoutes("people", "panel_people"), "People's own panel routes");
    expect(panelRoutes("people", "main_panel") && panelRoutes("inventory", "main_panel"), "the main panel routes");
    expect(!panelRoutes("people", "panel_group_info_sidetray"), "group info stays classic");
    expect(!panelRoutes("people", "panel_group_creation_sidetray"), "group creation stays classic");
    expect(!panelRoutes("inventory", "panel_people"), "another floater's panel does not route");

    // Login (in-game: offline IMs opened the classic conversations): the new interface is the session's
    // (UIRenderer 2) but its windows start in world, after the offline IMs came in. A routed kind is then
    // coming: its requests wait for the native panel instead of opening the classic floater.
    {
        State early = off; // (the windows not started yet)
        expect(coming("chat", early, true), "login: chat is coming while the chosen new interface has not started");
        expect(!coming("chat", early, false), "classic interface chosen: nothing is coming");
        expect(!coming("chat", on, true), "started: not coming (the routing itself decides)");
        State gone = early;
        gone.abandoned = true;
        expect(!coming("chat", gone, true), "abandoned: classic as before");
        expect(!coming("nosuch", early, true), "an unrouted kind is never coming");
    }

    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("route: all tests pass\n");
    return 0;
}
