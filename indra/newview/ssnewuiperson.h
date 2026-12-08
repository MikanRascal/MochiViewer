// #703 The person card and the person menu behind a name (task 20; board 8, decision 7, rules 7.9 and
// 8.4). What they offer and where they go is ssnewuipersoncard.h (ssperson, host-tested); this
// controller asks the viewer about the person and draws them (SSNewUIPersonDocs::kPersonRml, model
// "person").
//
// Where a name opens them: People's rows (a click: the card beside the panel; a right-click: the menu
// at the pointer) and a notification card's sender (the card beside the card). Any element of the new
// interface carrying a "person-id" attribute opens the menu on a right-click (ssnewui.cpp), so a name
// elsewhere needs only that attribute and a click calling openCard.
//
// The person: their profile picture (ssnewui::avatarPictureSource, the shared bounded request path;
// their initials meanwhile), display name, user name, how far they are when nearby, and, for a friend,
// whether they are online and the three permissions. The actions run through the viewer's own
// functions (LLAvatarActions, SLAvatarActions) in run(), which People's window uses too. RLVa's
// @shownames, where classic checks it (a nearby list, a notification): the anonym, no picture, no user
// name, and only what the classic nearby list's menu offers under it (Offer and Request teleport, Look
// at, Block, Report), the teleport sent with the name hidden; run() refuses the rest.
//
// One card or menu at a time. It never takes the keyboard (the document shows without focus; a press
// on it leaves a typing field focused, ssnewui.cpp); Esc or a press anywhere else closes it.
#pragma once

#include "stdtypes.h"
#include "ssnewuipersoncard.h" // ssperson::List
#include "llkeyboard.h"

#include <functional>
#include <string>

namespace Rml
{
class Context;
class Element;
class ElementDocument;
class Event;
}
class LLUUID;

class SSNewUIPerson
{
public:
    using DocumentLoader = std::function<Rml::ElementDocument*(const char* rml, const char* name)>;

    static SSNewUIPerson& instance();
    bool start(Rml::Context* context, const DocumentLoader& load);
    void stop();
    bool active() const;
    bool reload(const DocumentLoader& load);
    bool ownsDocument(const Rml::ElementDocument* doc) const;
    // Each frame (ssnewui.cpp). True when the document changed.
    bool sync();

    // A click on `who`'s name: the card. `beside` (People's panel, a notification card): beside that
    // element, its top `topOffsetDp` under the element's (board 9: 32; a notification card: 0); else under
    // (or above) the element (a name in a line). It follows that element and closes when it goes.
    // `list`: the kind of list it was clicked in, for RLVa's @shownames as classic checks it there
    // (ssperson::List). False when it cannot open (camera mode, Video Studio, before login, not running,
    // nothing to offer): the caller falls back to its classic way.
    bool openCard(const LLUUID& who, Rml::Element* anchor, bool beside, float topOffsetDp = 32.f,
                  ssperson::List list = ssperson::List::Chat);
    // A right-click on `who`'s name or line: the menu at the pointer (`xDp`, `yDp` from the window's top
    // left); `line` the line's text when it opened on a line (Copy this line). False as openCard.
    bool openMenu(const LLUUID& who, float xDp, float yDp, ssperson::List list = ssperson::List::Chat,
                  const std::string& line = std::string());
    // The same from a mouse event of the context.
    bool openMenu(const LLUUID& who, const Rml::Event& ev, ssperson::List list = ssperson::List::Chat,
                  const std::string& line = std::string());
    // The open card or a menu covers part of `e` (ssnewui.cpp: the classic map under it hides).
    bool overlaps(const Rml::Element* e) const;
    bool isOpen() const;
    void close();
    // The card is open beside `anchor` (it opened by that element, e.g. a notification card's sender).
    bool cardFrom(const Rml::Element* anchor) const;
    // The card opened beside `from` follows `to` from now on (RmlUi keeps a data-for's elements by index:
    // the notification card it belongs to stands in another element now). False when it is not open there.
    bool reanchor(const Rml::Element* from, Rml::Element* to);
    // Esc while it is open: the submenu, then the card's menu, then the card or menu closed. True when
    // handled.
    bool handleKey(KEY key, MASK mask);

    // The person actions by id ("im", "profile", "offer_tp", "pay", "friend", "request_tp", "map",
    // "call", "share", "invite", "zoom", "history", "copy_full", "copy_slurl", "unfriend", "block",
    // "unblock", "report" and People's nearby ones), through LLAvatarActions / SLAvatarActions. Under
    // RLVa's @shownames only what classic offers in that kind of list runs (allowed(); a teleport offer or
    // request from a chat name goes out with the name hidden); the rest is refused, and every row that
    // offers an action greys by the same rule. Block and Unblock do what they say (never a toggle on a
    // changed state); after Block, a note with Undo. True when `action` is one of them.
    static bool run(const std::string& action, const LLUUID& who, ssperson::List list = ssperson::List::Chat);
    // Whether `action` runs for `who` in that kind of list now (RLVa): the rows that offer it grey by it.
    static bool allowed(const std::string& action, const LLUUID& who, ssperson::List list);
    // `who`'s RLVa @shownames anonym, one per person on every surface (final review B-M2): from the name
    // cache's display name (RlvStrings::getAnonym), never from a name a message or a payload carries;
    // "Loading..." until the name is known (it is asked for).
    static std::string anonym(const LLUUID& who);

    // The person menu's rows for a menu that shows them as its own (decision 14: the world menu's person
    // menu, ssnewuiworldmenu.cpp): the facts ssperson::menu / moreMenu take (`hasHistory`: checked once by
    // the caller, it reads the disk), a row's words, and the name the card shows (the anonym under RLVa's
    // @shownames).
    static ssperson::Facts facts(const LLUUID& who, ssperson::List list, bool hasHistory);
    static std::string label(ssperson::Act a);
    static std::string shownName(const LLUUID& who);
    // What `who`, a friend, allows you, in words (the card's line; Permissions › ends with it). "" when not a friend.
    static std::string allows(const LLUUID& who);
    // Switches what you let `who`, a friend, do: 0 see you online, 1 find you on the map, 2 edit your objects
    // (asks first, as classic). The card's switches, Permissions › and the profile's switches. False when
    // not a friend or that question is still open.
    static bool togglePermission(const LLUUID& who, int right);
};
