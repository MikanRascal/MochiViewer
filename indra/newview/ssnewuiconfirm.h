// #703 The new interface's modal surface: every modal question of the viewer while the new interface runs.
// Decision 2 keeps a confirmation a centred dialog (rule 2.9): this one is drawn as the kit's card, above
// every window and card, over a catcher that holds the pointer and the keys until it is answered, as a
// classic modal dialog does (SSNewUIConfirmDocs::kConfirmRml, model "confirm").
//
// It shows:
// - the classic modal alerts (template type alertmodal, LLAlertHandler "AlertModal"): title (the
//   notification's label, where it has one), the substituted message, its form's text or password field,
//   "Don't show again" where the template allows it, and its buttons; a link's "open it in your web
//   browser?" (WebLaunchExternalTarget*) adds the address with Copy. It answers them through the
//   notification itself (LLNotification::respond), so callers are unchanged;
// - the non-modal alerts (type alert, LLAlertHandler "Alerts") on the same card without the catcher: the
//   world keeps the pointer and the keys; a modal question goes before them;
// - the classic modal dialogs' own cards (Save outfit as, Save camera preset, Set key binding): a Card
//   built by the dialog, answered through the dialog's callback.
//
// One card at a time, first in first out (modal questions before non-modal alerts). The buttons are planned by
// ssdialog::plan (ssnewuidialogrules.h): Enter is the default button (after the classic half second) unless it
// destroys (delete, reset, put back, discard: drawn plain in the bad colour, Enter then does nothing); Esc the safe
// answer: the button named Cancel... or Close..., else No, else the only one, else the first other answer that
// destroys nothing; the action laid out last. While the field types, the editing keys are the
// field's. Before login, while the new interface is not running or is held (camera mode, Video Studio),
// the classic dialogs show (and never capture the mouse: LLModalDialog::setCaptureGuard).
#pragma once

#include "llnotificationptr.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Rml { class Context; class ElementDocument; }

class SSNewUIConfirm
{
public:
    using DocumentLoader = std::function<Rml::ElementDocument*(const char* rml, const char* name)>;

    // What a dialog's card shows and does (a classic modal dialog's new-interface version).
    struct Card
    {
        struct Button
        {
            std::string label;
            bool        primary   = false; // the default (Enter), filled with the accent
            bool        cancel    = false; // Esc
            bool        needsText = false; // off while the field is empty (spaces only)
            bool        destructive = false; // never the default: Enter does nothing; drawn plain in the bad colour
        };
        struct Answer
        {
            int         button  = -1;
            std::string text;          // the field
            int         segment = 0;   // the segmented choice
            int         choice  = -1;  // the list's row
            bool        toggle  = false;
        };
        std::string              title, message;
        // a text field: shown on every segment (fieldOn -1) or on one
        bool                     hasField = false, asciiOnly = false;
        int                      maxChars = 254, fieldOn = -1;
        std::string              text, placeholder;
        // a segmented choice (Save new / Replace existing)
        std::vector<std::string> segments;
        int                      segment = 0;
        // a list to pick one row from (a muted caption over it), shown on every segment (choiceOn -1) or on one
        std::vector<std::string> choices;
        std::string              choiceLabel;
        int                      choice = 0, choiceOn = -1;
        // a toggle under them
        bool                     hasToggle = false, toggle = false;
        std::string              toggleLabel;
        std::function<void(bool)> onToggle;
        std::vector<Button>      buttons;
        // The keys are the dialog's (it records them, LLSetKeyBindDialog): the card takes none.
        bool                     passKeys = false;
        // A button: true when done (the card goes); false keeps it: it asks again after the questions it
        // raised (an alert saying why), with what was typed and picked.
        std::function<bool(const Answer&)> onAnswer;
        // The card goes unanswered (the new interface stopped, the dialog closed): the dialog's own cancel.
        std::function<void()>    onDismiss;
        // Each frame while it shows: false when the dialog went (the card goes, without onDismiss).
        std::function<bool(Card&)> live;
        // A press on the catcher, outside the card (button 0 left, 1 right, 2 middle; down or up).
        std::function<void(int button, bool down, MASK mask)> onPointer;
    };
    using CardPtr = std::shared_ptr<Card>;

    static SSNewUIConfirm& instance();
    bool start(Rml::Context* context, const DocumentLoader& load);
    void stop();
    bool active() const;
    bool reload(const DocumentLoader& load);
    bool ownsDocument(const Rml::ElementDocument* doc) const;
    // Each frame (ssnewui.cpp). True when the document changed.
    bool sync();

    // True while it can show a card now (running, its document loaded, in world, not held).
    bool canShow() const;
    // A classic alert it shows (modal: the alertmodal channel's): true when taken (no classic toast).
    bool take(const LLNotificationPtr& notification, bool modal);
    // Whether it has this notification (queued or showing).
    bool has(const LLNotificationPtr& notification) const;
    // The notification changed (LLAlertHandler::onChange): its card again.
    void refresh(const LLNotificationPtr& notification);
    // A dialog's card: true when queued (else the classic dialog shows).
    bool show(const CardPtr& card);
    // The dialog closed itself: its card goes (onDismiss is not called).
    void withdraw(const Card* card);
    // A classic alert handed back unanswered when the surface stops (the classic toast then shows).
    using ClassicShow = std::function<void(const LLNotificationPtr&)>;
    void setClassicShow(bool modal, ClassicShow show);

    // True while a card shows; isBlocking: a modal one (its catcher holds the pointer and the keys).
    bool isOpen() const;
    bool isBlocking() const;
    // Its keys while a modal card shows: Enter the default button (never a destructive one), Esc the safe answer, the editing keys
    // the field's (false: they go on to the field), every other key held. True when taken.
    bool handleKey(KEY key, MASK mask);
    // A press on the catcher (outside the card): the dialog's onPointer.
    void pointer(int button, bool down, MASK mask);
};
