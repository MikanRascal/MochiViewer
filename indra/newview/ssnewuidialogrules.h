// #703 The new interface's dialog rules (the dialog audit, owner decisions 2026-11-30): which answer a question's
// buttons give to Enter and to Esc, which answers destroy, and the order the buttons are laid out in. The shared
// confirm card (ssnewuiconfirm.cpp) and the login card's certificate step (ssnewuilogin.h) decide through it, and the
// coming window framework inherits it. Standard headers only (tested by scripts/check/test_newui_dialog.cpp).
//
// - A destructive answer (delete, discard, reset, remove, clear, put back, undo) is never the default: it is drawn
//   plain in the bad colour, nothing is filled, and Enter does nothing.
// - Esc is the safe answer: Cancel / Close, else No, else the only button, else the first other answer that destroys
//   nothing, else the action itself when it destroys nothing. Never a destructive one.
// - Order: a dialog puts the other answers first (in the form's order), then the safe one (Esc), then the action last,
//   at the right. A notification (a card in the column, a request in a conversation) puts its likeliest answer first,
//   filled, at the left (the notification convention).
#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace ssdialog
{
enum class Kind
{
    Dialog,      // a modal question (the confirm card and its dialog cards, the login card's steps): primary last
    Notification // a notice card or a chat request: primary first
};

struct Button
{
    std::string name, label;   // the form's name (OK_okcancelbuttons) and what it shows
    bool        isDefault   = false; // the form's default / the card's primary: the question's action
    bool        cancel      = false; // the dialog says it is its cancel
    bool        destructive = false;
};

struct Plan
{
    std::vector<int> order;        // the buttons as laid out, indexes into the form
    int              action = -1;  // the question's action (the default the form names), laid out last
    int              enter  = -1;  // Enter, and the filled one: the action unless it destroys; -1: Enter does nothing
    int              esc    = -1;  // Esc: the safe answer; -1 only when every answer destroys
};

inline std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

// A label that names a destroying answer: it starts with one of these words ("Delete", "Delete folder", "Remove
// item(s) and delete", "Put back", "Clear parcel weather", "Reset", "Discard", "Undo").
inline bool destructiveLabel(const std::string& label)
{
    std::string l = lower(label);
    while (!l.empty() && l.front() == ' ')
        l.erase(l.begin());
    for (const char* w : { "delete", "discard", "reset", "remove", "clear", "purge", "empty", "put back", "undo", "uninstall" })
    {
        const std::string word(w);
        if (l.compare(0, word.size(), word) == 0 && (l.size() == word.size() || !std::isalpha((unsigned char)l[word.size()])))
            return true;
    }
    return false;
}

// The questions whose action destroys though its button says OK or Yes (notifications.xml): their default answer is
// destructive.
inline bool destructiveQuestion(const std::string& notification)
{
    static const char* const kNames[] = {
        "DeleteItems", "DeleteFilteredItems", "DeleteOutfits", "DeleteOutfitsWithName", "DeleteClassified", "DeleteMedia",
        "DeleteNotecard", "ProfileDeleteClassified", "ProfileDeletePick", "ConfirmItemDeleteHasLinks",
        "ConfirmDeleteProtectedCategory", "PurgeSelectedItems", "ConfirmEmptyTrash", "ConfirmEmptyLostAndFound",
        "ConfirmObjectDeleteLock", "ConfirmObjectDeleteNoCopy", "ConfirmObjectDeleteNoOwn", "ConfirmObjectDeleteLockNoCopy",
        "ConfirmObjectDeleteLockNoOwn", "ConfirmObjectDeleteNoCopyNoOwn", "ConfirmObjectDeleteLockNoCopyNoOwn",
        "PathfindingDeleteMultipleItems", "PreferenceChatDeleteTranscripts", "PreferenceChatClearLog", "RemoveFromFriends",
        "RemoveMultipleFromFriends", "RemoveContactSet", "ConfirmRemoveSkin", "ConfirmClearAllToybox",
        "ConfirmClearTeleportHistory", "SettingsConfirmReset", "PersonalSettingsConfirmReset", "GodDeleteAllObjectsByUser",
        "GodDeleteAllScriptedObjectsByUser", "GodDeleteAllScriptedPublicObjectsByUser" };
    for (const char* n : kNames)
        if (notification == n)
            return true;
    return false;
}

// Whether a notification's button destroys: by its label, or as the action of a question listed above.
inline bool destructive(const std::string& notification, const Button& b)
{
    return destructiveLabel(b.label) || (b.isDefault && destructiveQuestion(notification));
}

inline bool cancelName(const std::string& name)
{
    const std::string n = lower(name);
    return n.rfind("cancel", 0) == 0 || n.rfind("close", 0) == 0;
}
inline bool noName(const std::string& name)
{
    const std::string n = lower(name);
    return n == "no" || n.rfind("no_", 0) == 0; // (Yes / No without a Cancel: DeleteItems)
}

// The plan of a question's buttons. `firstIsDefault`: with no default named, the first button is (the classic alert's
// rule); a dialog's card names its own.
inline Plan plan(const std::vector<Button>& buttons, bool firstIsDefault)
{
    Plan      p;
    const int n = int(buttons.size());
    for (int i = 0; i < n && p.action < 0; ++i)
        if (buttons[size_t(i)].isDefault)
            p.action = i;
    if (p.action < 0 && firstIsDefault && n > 0)
        p.action = 0;
    p.enter = p.action >= 0 && !buttons[size_t(p.action)].destructive ? p.action : -1;

    const auto safe = [&](int i) { return !buttons[size_t(i)].destructive; };
    for (int i = 0; i < n && p.esc < 0; ++i)
        if (safe(i) && (buttons[size_t(i)].cancel || cancelName(buttons[size_t(i)].name)))
            p.esc = i;
    for (int i = 0; i < n && p.esc < 0; ++i)
        if (safe(i) && noName(buttons[size_t(i)].name))
            p.esc = i;
    if (p.esc < 0 && n == 1 && safe(0))
        p.esc = 0;
    for (int i = 0; i < n && p.esc < 0; ++i)
        if (safe(i) && i != p.action)
            p.esc = i;
    if (p.esc < 0 && p.action >= 0 && safe(p.action))
        p.esc = p.action;

    for (int i = 0; i < n; ++i)
        if (i != p.esc && i != p.action)
            p.order.push_back(i);
    if (p.esc >= 0 && p.esc != p.action)
        p.order.push_back(p.esc);
    if (p.action >= 0)
        p.order.push_back(p.action);
    return p;
}

// The layout of `count` answers whose filled one is `primary` (-1: none), as indexes in the given order: a dialog's
// primary last (the rest keep their order), a notification's first.
inline std::vector<int> layout(Kind kind, int count, int primary)
{
    std::vector<int> out;
    if (kind == Kind::Notification && primary >= 0 && primary < count)
        out.push_back(primary);
    for (int i = 0; i < count; ++i)
        if (i != primary)
            out.push_back(i);
    if (kind == Kind::Dialog && primary >= 0 && primary < count)
        out.push_back(primary);
    return out;
}
} // namespace ssdialog
