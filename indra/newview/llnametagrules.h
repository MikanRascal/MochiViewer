// #703 Name tags and speech bubbles (decision 20, option B; boards 20 and 20b): the rules the tag over
// an avatar's head follows in both interfaces. Standard C++ only (scripts/check/test_newui_nametags.cpp
// tests it on the host); LLVOAvatar builds the tag's lines and LLHUDNameTag draws them.
//
// The tag is a slate a step lighter than the panels' ink (#1a212e, the owner's follow-up of
// 2026-11-29: the ink read too dark) at the name tag opacity (80 % by default) with a solid 1 dp
// edge (#323b4e), radius 6. The name's text colour on it over a white sky is 7.0:1. The name is semibold in the text colour, the status, group title and user name
// smaller in the muted colour. Chat (the bubble) goes under the name lines, after a 1 dp line, the
// typing dots under everything, and the tag grows upward: its bottom edge stays where it is.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace sltag
{
// ---- sizes, in dp (the tag's pixel vectors follow the UI scale) ----
constexpr float kPadXDp = 8.f;          // inside the edge, left and right
constexpr float kPadYDp = 4.f;          // inside the edge, top and bottom
constexpr float kLineGapDp = 1.f;       // between two lines
constexpr float kRuleGapDp = 4.f;       // above and below the line between the name and the chat
constexpr float kIconGapDp = 4.f;       // between a friend's name and the friend icon
constexpr float kIconDp = 11.f;         // the friend icon's height, about the name's capitals
constexpr float kBubbleWidthDp = 240.f; // a chat line wraps at this width
constexpr float kDefaultOpacity = 0.80f;

// ---- the bubble ----
constexpr int kBubbleMaxLines = 10; // all the chat lines a tag shows (as classic's bubble)
constexpr int kNewestLines = 8;     // the newest message shows whole up to this, then ends in an ellipsis
constexpr int kLinesPerMessage = 2; // an older message wraps once, then ends in an ellipsis
constexpr double kLineLifeS = 15.0; // a message stays this long...
constexpr double kLineFadeS = 1.0;  // ...then fades out over this

// A message's opacity at `ageS` seconds: whole for 15 s, then fading out over one second.
inline float lineAlpha(double ageS)
{
    if (!(ageS < kLineLifeS)) // NaN-safe: garbage ages fade out
    {
        const double a = 1.0 - (ageS - kLineLifeS) / kLineFadeS;
        return (a > 0.0 && a <= 1.0) ? (float)a : 0.f;
    }
    return 1.f;
}

// Still on the tag (it leaves once it has faded out).
inline bool lineAlive(double ageS)
{
    return ageS >= 0.0 ? ageS < kLineLifeS + kLineFadeS : true; // a clock step back keeps it
}

// One message as the bubble shows it.
struct Shown
{
    int  message = 0;      // index into the messages given, oldest first
    int  lines = 1;        // wrapped lines shown
    bool ellipsis = false; // its last shown line ends in "..." (it had more)
    bool newest = false;   // the newest message: the text colour, the others muted
};

// The messages the bubble shows, oldest first, from each live message's wrapped line count (oldest
// first). The newest is kept first and shows whole (up to eight lines: a long message is read, not cut
// after a line); each older one takes at most two lines, and all together at most ten, so older messages
// drop out (or lose their second line) as new ones come.
inline std::vector<Shown> planBubble(const std::vector<int>& wrapped, int maxLines = kBubbleMaxLines,
                                     int perMessage = kLinesPerMessage, int newestLines = kNewestLines)
{
    std::vector<Shown> out;
    int budget = std::max(0, maxLines);
    const int n = (int)wrapped.size();
    for (int i = n - 1; i >= 0 && budget > 0; --i)
    {
        const int want = std::max(1, wrapped[(size_t)i]);
        const int cap = i == n - 1 ? std::max(1, newestLines) : std::max(1, perMessage);
        const int lines = std::min(want, std::min(cap, budget));
        Shown s;
        s.message = i;
        s.lines = lines;
        s.ellipsis = want > lines;
        s.newest = i == n - 1;
        out.push_back(s);
        budget -= lines;
    }
    std::reverse(out.begin(), out.end());
    return out;
}

// A chat line's colour. Chat and contact set colours still win (a per-person chat colour): its
// newest line in that colour, older ones halfway to the muted colour.
enum class ChatTone
{
    Text,          // the newest line, no per-person colour
    Muted,         // an older line, no per-person colour
    Person,        // the newest line in the per-person colour
    PersonOlder    // an older line: the per-person colour halfway to muted
};

inline ChatTone chatTone(bool newest, bool perPersonColour)
{
    if (perPersonColour)
        return newest ? ChatTone::Person : ChatTone::PersonOlder;
    return newest ? ChatTone::Text : ChatTone::Muted;
}

// ---- the name's colour, and the friend icon ----
// What is known about the person. `anonymised`: RLVa hides their name (the tag shows an anonym).
struct Person
{
    bool anonymised = false;
    bool self = false;
    bool isFriend = false;
    bool showFriends = true;   // NameTagShowFriends
    bool friendIconOn = false; // SLFriendIcon: Mark friends with an icon (off: the friend colour alone)
    bool blocked = false;
    bool linden = false;
    bool contactSetColour = false; // a contact set colour that shows on tags
    bool groupColour = false;      // a colour for their active group
};

enum class NameColour
{
    Text,       // the kit's text colour
    Self,       // NameTagSelf
    Friend,     // the logo's blue
    Blocked,    // NameTagMuted
    Linden,     // NameTagLinden
    ContactSet, // the contact set's colour
    Group       // the group's colour
};

// Precedence: RLVa's anonym is plain (no colour may tell who it is); a per-person colour (group,
// then contact set) wins over everything else; then you, a friend, someone blocked, a Linden.
inline NameColour nameColour(const Person& p)
{
    if (p.anonymised)
        return NameColour::Text;
    if (p.groupColour)
        return NameColour::Group;
    if (p.contactSetColour)
        return NameColour::ContactSet;
    if (p.self)
        return NameColour::Self;
    if (p.isFriend && p.showFriends)
        return NameColour::Friend;
    if (p.blocked)
        return NameColour::Blocked;
    if (p.linden)
        return NameColour::Linden;
    return NameColour::Text;
}

// The friend icon after the name: friends are the friend colour alone by default (the owner,
// 2026-11-29); the icon follows every friend's name only while Mark friends with an icon
// (SLFriendIcon) and Show friends are on, never an anonym's. It keeps the friend blue even when a
// per-person colour paints the name (one sign, one meaning).
inline bool friendIcon(const Person& p)
{
    return p.friendIconOn && !p.anonymised && !p.self && p.isFriend && p.showFriends;
}

// ---- typing ----
// Typing is three small dots on a line of their own at the bottom of the tag (the owner's
// follow-up, 2026-11-29: under the name, and under any chat, never over the name), one lit at a
// time, three steps a second.
constexpr int kTypingDots = 3;
inline int typingDotLit(double seconds)
{
    if (!(seconds >= 0.0) || seconds > 1e9)
        return 0;
    return (int)std::fmod(std::floor(seconds * 3.0), (double)kTypingDots);
}

// Whether someone is typing: your own avatar from your own typing in nearby chat (`agentTyping`),
// anyone else from what the region says (`avatarTyping`).
inline bool typingOf(bool self, bool agentTyping, bool avatarTyping)
{
    return self ? agentTyping : avatarTyping;
}

// The dots show while chat bubbles are on (they replace the bubble's old "..." line) or while
// typing is asked for in the tag, on anyone's tag, yours too.
inline bool typingShown(bool typing, bool bubbles, bool typingInTag)
{
    return typing && (bubbles || typingInTag);
}

// The tag's parts, top to bottom. The name lines (status, group title, name, user name) first;
// the chat under them after a 1 dp line (no line without a name over it); the typing dots last.
// The tag's bottom edge stays put, so each part grows it upward.
enum class Part
{
    Names,
    Rule,
    Chat,
    Typing
};

inline std::vector<Part> tagParts(bool names, bool chat, bool typing)
{
    std::vector<Part> parts;
    if (names)
        parts.push_back(Part::Names);
    if (chat)
    {
        if (names)
            parts.push_back(Part::Rule);
        parts.push_back(Part::Chat);
    }
    if (typing)
        parts.push_back(Part::Typing);
    return parts;
}
} // namespace sltag
