// #703 The native windows the framework knows (ssnewuiwindow.h): each window's file registers its
// kind. Doc: doc/newui-windows.md (parity per window).
#pragma once

#include "indra_constants.h" // EMouseClickType
#include "ssnewuiwindowroute.h"
#include "lluuid.h"

#include <string>

class SSNewUIWindow;
class SSNewUIWindows;
// The routing table's state now (ssnewuiwindowroute.h; classic code asks it: the group floaters).
ssroute::State ssNewUIRouteState();
bool ssNewUIShowConversation(const LLUUID& session);
// Enter in play (the start_chat key): with the native Chat panel showing, its line in the conversation it
// shows; closed, the stream's own line over the world (SSNewUIStream::openLine, sschatfeed::enterGoes), or the
// panel on Nearby chat with its line where the stream cannot. `typing`: a letter typed in the world
// (LetterKeysFocusChatBar), the line takes the keyboard at once so the letter lands in it. False when the
// native chat is off (the classic bar).
bool ssNewUIStartChat(bool typing = false);
// #703 Stream: a Chat panel shows Nearby chat now (open, not folded or behind a tab, not on Contacts): the
// stream is empty meanwhile (rule 8.6).
bool ssNewUIChatShowsNearby();
// Ctrl+F with the pointer over a Chat panel and nothing else taking it: that panel's find bar opens (true).
bool ssNewUIChatFindUnderPointer();
// A Chat panel shows `session`'s conversation now (as above): its messages need no line in the stream.
bool ssNewUIChatShows(const LLUUID& session);
// #1711 A message whose kind's new message action is Open Conversations (notify_of_message; null: nearby):
// with no Chat panel showing, one opens on its conversation without taking the keyboard or activation
// from what had them; one showing stays as it is (its counts say it). False while the native chat is off.
bool ssNewUIOpenForMessage(const LLUUID& session);
// #703 Login: the new interface is this session's but its windows have not started (ssroute::coming): offline
// IMs come in before. Their conversations are still the Chat panel's: nothing classic opens for them, and
// ssNewUIOpenForMessage meanwhile keeps the newest for when the windows run.
bool ssNewUIChatComing();
// The windows run and the ones open last time are back (ssnewuiwindow.cpp): the Chat panel opens on the
// conversation kept at login, if any, as ssNewUIOpenForMessage would have.
void ssNewUIChatStarted();
// The status area's chat chip: unread conversations, waiting requests, the newest unread one (read only).
void ssNewUIChatWaiting(int& conversations, int& requests, LLUUID& newest);

// ---- Inventory (ssnewuiinventory.cpp) ----
// "Show in inventory" / "Show in main inventory" / "Find original": while the native Inventory is routed,
// it opens (or comes up) on All with no search, `item`'s folders open, `item` selected and scrolled to.
// False while it is not routed: the classic code shows it in the classic Inventory.
bool ssNewUIShowInInventory(const LLUUID& item);

// ---- Profile (board 9b, ssnewuiprofile.cpp) ----
// `who`'s native profile, one per person (open: raised; `view` a tab or "pick:<id>", ssprofile::reveal);
// `toggle`: open and in front, it closes (asking first with unsaved changes). True when the native profile
// took the request (shown, or refused as the classic one would be: nothing opens); false while Profile is
// not routed (the new interface off or abandoned): the classic profile opens.
bool ssNewUIShowProfile(const LLUUID& who, const std::string& view = std::string(), bool toggle = false);
// A native profile of `who` is open (RLVa counts an open profile: LLAvatarActions::profileVisible).
bool ssNewUIProfileOpen(const LLUUID& who);
// Closes `who`'s native profile (LLAvatarActions::hideProfile), unsaved changes dropped as classic's hide.
void ssNewUICloseProfile(const LLUUID& who);
// The person a Profile panel shows (null for another kind).
class SSNewUIWindow;
LLUUID ssNewUIProfileWho(const SSNewUIWindow* w);
// `who`'s classic profile, once (the panel's "Open classic profile"): classifieds and the web feed live there.
void ssNewUIOpenClassicProfile(const LLUUID& who);
// While one lives, the classic profile floaters open classic (the routing table's bypass): classic code that
// needs the classic floater itself (a pick or a classified created or edited there).
struct SSNewUIClassicProfile
{
    SSNewUIClassicProfile();
    ~SSNewUIClassicProfile();
    SSNewUIClassicProfile(const SSNewUIClassicProfile&) = delete;
    SSNewUIClassicProfile& operator=(const SSNewUIClassicProfile&) = delete;
    bool was;
};

// ---- Appearance (decision 22, ssnewuioutfits.cpp) ----
// While one lives, every classic floater opens classic (the routing table's bypass): classic code that needs the
// classic floater itself, e.g. the Appearance floater as the wearable editor (LLSidepanelAppearance::editWearable).
struct SSNewUIClassicWindow
{
    SSNewUIClassicWindow();
    ~SSNewUIClassicWindow();
    SSNewUIClassicWindow(const SSNewUIClassicWindow&) = delete;
    SSNewUIClassicWindow& operator=(const SSNewUIClassicWindow&) = delete;
    bool was;
};
// The classic Appearance floater is busy: it shows (a wearable is being edited in it, or it was opened from a
// panel's classic row), or the camera customises the avatar. Its requests then stay classic (ssroute::appearanceTarget).
bool ssNewUIClassicAppearanceBusy();
// ---- the item previews (board r6, ssnewuipreviews.cpp) ----
// The classic preview floater `floater` ("preview_anim") of `item` (`object`: an item in that object's
// contents; null: yours) opens as its native window, one per item (open: raised). `action` "play:Inworld" /
// "play:Locally" plays the animation at once, as the inventory's Play rows ask the classic preview to. Opened at
// the next idle, never inside a click. True when the native preview took the request (shown, or refused as the
// classic floater would be); false while it is not routed (the new interface off, or the classic row's bypass):
// the classic preview opens.
bool ssNewUIShowPreview(const std::string& floater, const LLUUID& item, const LLUUID& object = LLUUID(),
                        const std::string& action = std::string(), bool toggle = false);
// LLPreview::hide: closes `item`'s native preview (`noSaving`: without asking about unsaved changes).
void ssNewUIHidePreview(const LLUUID& item, bool noSaving = false);
// The where menu's classic row for a preview: the classic preview of the same item opens once, in its place.
void ssNewUIOpenClassicPreview(SSNewUIWindow* w);
bool ssNewUIIsPreviewKind(const std::string& kind);
// A mouse side button (#1189) while a gesture window's shortcut waits for keys: it binds itself there (your own
// gestures only), as LLPreviewGesture::pickSideButton does for the classic key list. True when a window took it.
bool ssNewUIGesturePickSideButton(EMouseClickType button, MASK mask, bool down);
// ---- the chat image preview (ssnewuiimagepreview.cpp) ----
// The image from a chat link `url` in its native window, one per link (open: raised; `toggle`: open and in front, it
// closes), opened at the next idle, never inside the click. True when the native window took the request (shown, or
// refused as the classic window would be: nothing opens); false while it is not routed (the new interface off or
// abandoned, or the classic row's bypass): the classic window opens.
bool ssNewUIShowImagePreview(const std::string& url, bool toggle = false);
void ssNewUIShowTexturePreview(const LLUUID& textureId, const std::string& title = std::string());
bool ssNewUIIsImagePreview(const SSNewUIWindow* w);
// Its where menu's classic row: the classic window for the same link opens once, in its place.
void ssNewUIOpenClassicImagePreview(SSNewUIWindow* w);

// ---- Group (boards 25 / 25b, ssnewuigroup.cpp) ----
// `group`'s native window, one per group (open: raised; `action` the classic floater's: "show_notices" opens it on
// Notices, "refresh" / "refresh_notices" ask an open one again and open nothing, "close" closes it). Opened at the
// next idle, never inside a click. True when the native window took the request (shown, or refused as the classic
// floater would be: nothing opens); false while Group is not routed (the new interface off, or the classic row's
// bypass) or for creating a group ("create", a null group): the classic floater opens.
bool ssNewUIShowGroup(const LLUUID& group, const std::string& action = std::string(), bool toggle = false);
// LLGroupActions::refresh / refresh_notices ("refresh", "refresh_notices", "show_notices"): an open native window of
// `group` takes it (true); none open: false.
bool ssNewUIGroupAction(const LLUUID& group, const std::string& action);
// LLGroupActions::closeGroup: `group`'s native window closes.
void ssNewUICloseGroup(const LLUUID& group);
// The where menu's classic row: the classic group floater of the same group opens once, in its place.
void ssNewUIOpenClassicGroup(SSNewUIWindow* w);
// The notices list's reply (LLPanelGroupNotices::processGroupNoticesListReply): an open native window of its group
// lists it too (the classic floater's panel still gets it).
class LLMessageSystem;
void ssNewUIGroupNoticesReply(LLMessageSystem* msg);
// A requested notice (LLPanelGroup::showNotice): the native window of `group` that opened it takes it, and owns
// `offer` (true); else false and classic shows it.
class LLOfferInfo;
bool ssNewUIGroupNotice(const LLUUID& group, const std::string& subject, const std::string& message, const std::string& itemName,
                        LLOfferInfo* offer);

void ssNewUIRegisterChat(SSNewUIWindows& windows);      // ssnewuichat.cpp: "chat" (conversations)
void ssNewUIRegisterPeople(SSNewUIWindows& windows);    // ssnewuipeople.cpp: "people"
void ssNewUIRegisterInventory(SSNewUIWindows& windows); // ssnewuiinventory.cpp: "inventory" (several)
void ssNewUIRegisterProfile(SSNewUIWindows& windows);   // ssnewuiprofile.cpp: "profile" (one per person)
void ssNewUIRegisterOutfits(SSNewUIWindows& windows);   // ssnewuioutfits.cpp: "outfits" and "outfit_editor"
void ssNewUIRegisterPreviews(SSNewUIWindows& windows);  // ssnewuipreviews.cpp: the item previews (one per item)
void ssNewUIRegisterImagePreview(SSNewUIWindows& windows); // ssnewuiimagepreview.cpp: "image" (one per link)
void ssNewUIRegisterGroup(SSNewUIWindows& windows);        // ssnewuigroup.cpp: "group" (one per group)

void ssNewUIRegisterPreferences(SSNewUIWindows& windows); // ssnewuiprefs.cpp: "preferences"

void ssNewUIRegisterMetricMonitors(SSNewUIWindows& windows);

// `chat`: the native chat is on (the maintainer's UINewWindowsDev, ssnewuiwindowroute.h); off, its kind,
// command and conversation hook are not registered and the classic conversations stay as they were.
inline void ssNewUIRegisterWindows(SSNewUIWindows& windows, bool chat)
{
    if (chat)
        ssNewUIRegisterChat(windows);
    ssNewUIRegisterPeople(windows);
    ssNewUIRegisterInventory(windows);
    ssNewUIRegisterPreferences(windows);
    ssNewUIRegisterMetricMonitors(windows);
    ssNewUIRegisterProfile(windows);
    ssNewUIRegisterOutfits(windows);
    ssNewUIRegisterPreviews(windows);
    ssNewUIRegisterImagePreview(windows);
    ssNewUIRegisterGroup(windows);
}
