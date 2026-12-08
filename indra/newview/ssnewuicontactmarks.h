// #703 Contacts and permissions (decision 21 A, board 21): what a friend lets you do, as marks at the right
// of their row in Contacts, and the person card on a rest of the pointer. Std-only, host-tested
// (scripts/check/test_newui_contactmarks.cpp, check newui-contactmarks); used by ssnewuichat.cpp.
//
//  - The marks: a pin (they let you find them on the map) then a pencil (they let you edit their objects),
//    13 dp line icons in the muted colour, packed at the row's right end (a missing one leaves no gap).
//    Seeing them online has no mark: the status dot says it. Friends only; nothing where RLVa hides the
//    name. Each names itself on pointing.
//  - The card on a rest: resting on a friend's row about half a second opens the person card beside the
//    list, level with the row; off the row and off the card it closes after a short grace; a click inside
//    the card keeps it (pinned: a click elsewhere or Esc closes it). A click on the row opens the
//    conversation (Contacts' first action). Never while a button is held or a drag runs; it never takes the
//    keyboard (the card's own document is never focused).
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace sscontact
{
enum class Mark
{
    Map, // they let you find them on the map (GRANT_MAP_LOCATION, granted from them)
    Edit // they let you edit their objects (GRANT_MODIFY_OBJECTS, granted from them)
};

// What a friend lets you do (LLRelationship::isRightGrantedFrom).
struct Grants
{
    bool map = false, edit = false;
};

// The marks of a row, left to right (packed at the right end: the last one at the edge).
inline std::vector<Mark> marks(bool isFriend, bool nameShown, const Grants& g)
{
    std::vector<Mark> out;
    if (!isFriend || !nameShown)
        return out;
    if (g.map)
        out.push_back(Mark::Map);
    if (g.edit)
        out.push_back(Mark::Edit);
    return out;
}

// What a mark says on pointing (rules 4.7, 6.1) and the set's icon for it.
inline const char* tip(Mark m) { return m == Mark::Map ? "Lets you find them on the map" : "Lets you edit their objects"; }
inline const char* icon(Mark m) { return m == Mark::Map ? "NewUI_Place_Icon" : "NewUI_EditObjects_Icon"; }

// The words of the row's two marks ("" where it has none): what the document binds.
struct MarkTips
{
    std::string map, edit;
};
inline MarkTips markTips(const std::vector<Mark>& ms)
{
    MarkTips t;
    for (Mark m : ms)
        (m == Mark::Map ? t.map : t.edit) = tip(m);
    return t;
}

// ---- the card on a rest of the pointer ----
namespace detail
{
// Finite by its bits: a NaN or infinity compares unreliably under /fp:fast.
inline bool finite(double d)
{
    std::uint64_t bits = 0;
    std::memcpy(&bits, &d, sizeof bits);
    return (bits & 0x7ff0000000000000ull) != 0x7ff0000000000000ull;
}
} // namespace detail

struct Rest
{
    static constexpr double kRest  = 0.5;  // s on a row before its card opens
    static constexpr double kGrace = 0.3;  // s off the row and the card before a rested card closes

    enum class Do
    {
        None,
        Open, // open `shown`'s card (beside its row; another rested card replaced)
        Close // close the card this opened (not pinned)
    };

    std::string row;            // the friend row under the pointer ("" none)
    double      since  = 0.0;   // when the pointer came onto it
    std::string shown;          // whose card this opened ("" none)
    bool        pinned = false; // a click kept it: its own rules close it, not the pointer
    double      leftAt = -1.0;  // when the pointer left the row and the card (-1: it has not)
    std::string quiet;          // a row whose card was closed under the pointer: not again until it leaves

    // Each frame: `hover` the friend row under the pointer ("" none), `overCard` the pointer is on the card,
    // `held` a button is down or a drag runs, `cardShown` the card this opened is still open.
    Do update(const std::string& hover, bool overCard, bool held, bool cardShown, double now)
    {
        if (!detail::finite(now))
            return Do::None;
        if (!shown.empty() && !cardShown) // closed by its own rules (a press elsewhere, Esc): not reopened at once
        {
            quiet  = row;
            shown.clear();
            pinned = false;
            leftAt = -1.0;
        }
        if (hover != row)
        {
            row   = hover;
            since = now;
            if (quiet != row)
                quiet.clear();
        }
        if (held)
        {
            since = now; // (a rest starts once the button is up)
            return Do::None;
        }
        const bool rested = !row.empty() && row != quiet && now - since >= kRest;
        if (shown.empty())
        {
            if (!rested)
                return Do::None;
            shown  = row;
            pinned = false;
            leftAt = -1.0;
            return Do::Open;
        }
        if (pinned)
            return Do::None;
        if (overCard || row == shown)
        {
            leftAt = -1.0;
            return Do::None;
        }
        if (rested) // resting on another friend's row: their card instead
        {
            shown  = row;
            leftAt = -1.0;
            return Do::Open;
        }
        if (leftAt < 0.0 || now < leftAt)
            leftAt = now;
        if (now - leftAt < kGrace)
            return Do::None;
        shown.clear();
        leftAt = -1.0;
        return Do::Close;
    }
    // A click inside `who`'s card (or Shift+Enter in the filter) kept it: pinned.
    void pin(const std::string& who)
    {
        shown  = who;
        pinned = true;
        leftAt = -1.0;
        quiet.clear();
    }
};
} // namespace sscontact
