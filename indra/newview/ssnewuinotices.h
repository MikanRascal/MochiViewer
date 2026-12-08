// #703 The new interface's notes top centre and cards top right, and the bell's list (decision 4, rules
// 9.1 to 9.8 and 2.6, board 2). What shows where is ssnewuinoticequeue.h (ssnote) and the column's
// order and gaps ssnewuicolumn.h (sscol), both host-tested; this controller feeds them from the classic
// notifications and draws them (the notices document, SSNewUIDocs::kNoticesRml, model "notices").
//
// Where they come from: the classic notification channel (llscreenchannel.cpp) asks take() before it
// shows a toast. A notification that is informational, has no buttons and is not a request is a note;
// one with buttons that is not a request (a group notice, an event reminder, an upload done) is a card
// (ssnote::routeOf). Its toast is kept but not shown, stored in the classic notification well when it
// can be, as a toast held back by Do Not Disturb is, so nothing is lost if the new interface stops.
// Everything the handlers do besides the toast (logging, sounds, RLVa) is untouched. Requests (offers,
// invitations, permission questions: the maintainer's Conversations), modal alerts, hints, script
// dialogs and who came online (a stream line) are never taken. Before login nothing is taken, and
// after the RmlUi host failed (SSNewUI::abandoned) the classic toasts show again. What the channel kept
// meanwhile (before login completed, under Do Not Disturb, while the new interface was stopped: a host
// retry, a GPU loss, UIRenderer off and on) becomes cards each time they become ready for it: the
// channel's kept toasts that are active, unanswered cards (final review B-I2, B-I3; notes are stale by
// then and stay in the well).
// A confirmation of the person's own action (a snapshot saved) calls note().
//
// A note is one line, top centre under the top bar (at the window's top when the bar is at the bottom
// edge), at most two, 6 s, never on the bell. It may carry one link to what it reports.
//
// Cards stand in the card column, top right under the bar (clear of a right pin bar), 340 dp wide,
// with the script dialogs, in the order they came (rule 9.8). A script dialog is a card of its own
// (board 2, rule 9.7; task 14b), built from its notification's form: a grip, the object's icon and name,
// its owner's line (RLVa's names), the script's message (a long one scrolls inside the card), its
// buttons three to a row as llDialog lays them out, or a text field and Submit for llTextBox; more
// holds Mute this object / Block owner / Report, the close button ignores it. It answers through the
// notification exactly as the classic panels do, once. Dragged by its grip it leaves the column (a gap
// stays) and stands where it was dropped; the same object's next dialog opens there, or in the gap
// its last one left while that holds. A dialog enters the column only while it fits with the list row
// on the window; the others wait in the list as dialog rows that open in place (with "unconstrained"
// dialog limits, one card per object: answer one, the next comes). The column's items clip at the
// window, never its list row. RmlUi keeps a data-for's elements by index, so rows keep their places
// while a dialog's text box has the keyboard, a click acts only on the card its press went down on,
// and ssnewui.cpp keeps the keyboard in a text box by its dialog (typingKey, dialogField). Only its text field takes the keyboard, and only when clicked
// (Enter submits, Esc gives the keyboard back: ssnewui.cpp). Should the cards stop, an unanswered
// dialog card becomes the classic floater (LLScriptFloaterManager::releaseCards). When the cards do
// not take one, the classic floater takes a place in the column through placeDialog and follows it. At most three cards show; the rest wait in the list that is the column's last row
// ("2 more waiting"), which the bell opens too; a listed card opens in place in the list. A card: the
// sender's name (a handle: a group's profile, a person's profile), what it is, a caption line, the
// notification's own buttons in order of likelihood (the first filled), Mute / Block / Report behind
// its more button. A click answers through the notification's own response, exactly as the classic
// toast's button; a group notice's Open shows the notice as the well opens it and Dismiss closes it as
// the well does. A card goes when its notification is answered, cancelled or expired anywhere (checked
// 4x a second). When an item closes its gap holds, then closes after a short pause, never while the
// pointer is over the column. A click answers the notification the card showed at the press (a folded
// card may show the next by then), once per double click; a sender's person card follows its card and
// closes when the card leaves the column. The column keeps clear of the bottom bar's strip; an arrival
// does not pull the notices over an open place list, Menu or person card, and the notes keep off the
// open place list (final review B-M3 to B-M7). Camera mode and Video Studio hold the cards: their count shows there
// (sscameraview.cpp), the cards after.
//
// Nothing takes the keyboard (rule 9.1): the document shows without focus, a press on a card or a note
// keeps the field being typed in (ssnewui.cpp keepsKeyboard); a dialog card's text field only when
// clicked.
#pragma once

#include "llnotificationptr.h"

#include <functional>
#include <string>

class LLFloater;
namespace Rml
{
class Context;
class Element;
class ElementDocument;
}
class LLUUID;

class SSNewUINotices
{
public:
    using DocumentLoader = std::function<Rml::ElementDocument*(const char* rml, const char* name)>;

    static SSNewUINotices& instance();
    bool start(Rml::Context* context, const DocumentLoader& load);
    void stop();
    bool active() const;
    bool reload(const DocumentLoader& load);
    bool ownsDocument(const Rml::ElementDocument* doc) const;

    // Each frame (ssnewui.cpp): `topDp` the notes' and the column's top edge from the window's top,
    // `rightDp` the column's inset from the window's right edge (sscol::rightInset), in dp; `density`
    // pixels per UI unit. True when the document changed.
    // `leftDp`: how far panels docked at the left edge reach in (task 17a): the notes start past them.
    bool sync(int topDp, float rightDp, float density, float leftDp = 0.f);

    // The classic notification channel, before it shows a toast for `notification`: true when the
    // new interface shows it as a note or a card, or holds it (camera mode): the toast is then kept,
    // not shown.
    static bool take(const LLNotificationPtr& notification);

    // A note for the person's own action: `text` its line, `link` the words of its one link (empty:
    // none) and `onLink` what the link does. No-op while the notes are not running. `key` names it (a
    // note with a key already showing is not shown twice).
    void note(const std::string& key, const std::string& text, const std::string& link = std::string(),
              const std::function<void()>& onLink = nullptr);

    // The bell's number (the status area, camera mode): every card waiting, shown, listed or held.
    // Never a note, a script dialog or a request.
    int bellCount();
    // The bell or "N more waiting" clicked: the list at the column's end opens or closes; with three
    // or fewer cards (no list) the cards come over the windows.
    void toggleList();
    bool listOpen() const;
    bool hasList() const; // cards wait in the list (more than three)
    // Camera mode or Video Studio starts: a card's more menu and the list close (rule 9.5; their scrim
    // would eat the first click after it).
    void closeMenus();

    // A script dialog (ssnewui.cpp's gSLScriptFloaterPlaceHook) takes its place at the column's end
    // (`rootW` x `rootH` the window in UI units): placed there, and it follows its place until it closes
    // or the person moves it. False when the column cannot hold it (not running, held, no room below):
    // the caller places it.
    bool placeDialog(LLFloater* floater, int rootW, int rootH);
    // Whether `floater` stands in the column (its place follows the column, not a window resize).
    bool holdsDialog(const LLFloater* floater) const;

    // A script dialog (llDialog, llTextBox: the ScriptDialog / ScriptDialogGroup notification
    // `notificationId`) as a native card (task 14b; llscriptfloater.cpp's gSLScriptDialogCardHook): at the
    // column's end in arrival order, where the same object's last dialog stood while its gap holds, or
    // where the person last put that object's dialog. False when the cards do not run (not started, the
    // RmlUi host failed, before login): the classic floater shows it.
    bool takeDialog(const LLUUID& notificationId);
    // An object's other request the script floater manager shows (its inventory offer, a page it would
    // open: ssnote::routeOf's kObjectRequest) as a card with its answers, gone once answered (the owner's
    // ruling: never a line in the chat). False when the cards do not run or it is not theirs: the classic
    // floater shows it. Should the cards stop, an unanswered one becomes that floater (releaseCards).
    bool takeRequest(const LLUUID& notificationId);
    // Whether `notification` is the cards' (it routes as a card) while they run: the Chat panel leaves it out.
    bool takesRequest(const LLNotificationPtr& notification) const;
    // A press on a dialog card's grip is held (ssnewui.cpp keeps the mouse for the drag).
    bool gripHeld() const;
    // Enter in a dialog card's text box (ssnewui.cpp): submits it. False when `field` is not one.
    bool submitField(const Rml::Element* field);
    // The grip's drag ends (the input view lost the mouse).
    void endDrag();
    // The dialog whose text box has the keyboard ("" none), and that text box now, found by the dialog
    // (RmlUi keeps a data-for's elements by index: ssnewui.cpp keeps the keyboard in the right box by
    // its key, through a press and after the rows change). clearTyping: its card went.
    const std::string& typingKey() const;
    Rml::Element*      dialogField(const std::string& key) const;
    void               clearTyping();
    // Camera mode's count (rule 9.5): the cards waiting and the script dialogs held, shown or waiting.
    int waitingCount();
};
