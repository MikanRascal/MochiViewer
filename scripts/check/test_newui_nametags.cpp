// #703 Tests for the name tag and speech bubble rules (indra/newview/llnametagrules.h; decision 20,
// boards 20 and 20b): the bubble's lines, their fade, their colours, the name's colour precedence,
// the friend icon and the typing dots.
#include "llnametagrules.h"

#include <cmath>
#include <cstdio>
#include <limits>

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
bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }
} // namespace

int main()
{
    using namespace sltag;

    // ---- the bubble: the newest whole (up to eight lines), older ones two lines, ten in all ----
    {
        auto p = planBubble({});
        expect(p.empty(), "plan: no messages, no lines");
    }
    {
        auto p = planBubble({ 1 });
        expect(p.size() == 1 && p[0].message == 0 && p[0].lines == 1 && !p[0].ellipsis && p[0].newest,
               "plan: one short message is one line, the newest");
    }
    {
        auto p = planBubble({ 5 });
        expect(p.size() == 1 && p[0].lines == 5 && !p[0].ellipsis, "plan: a long newest message shows whole");
    }
    {
        auto p = planBubble({ 12 });
        expect(p.size() == 1 && p[0].lines == 8 && p[0].ellipsis, "plan: a very long one stops at eight lines, with an ellipsis");
    }
    {
        // board 20b's friend: an old line, a long one, the newest
        auto p = planBubble({ 1, 3, 1 });
        expect(p.size() == 3, "plan: three messages all show");
        expect(p[0].message == 0 && p[1].message == 1 && p[2].message == 2, "plan: oldest first");
        expect(p[1].lines == 2 && p[1].ellipsis, "plan: an older long one wraps once and ends in an ellipsis");
        expect(!p[0].newest && !p[1].newest && p[2].newest, "plan: only the last is the newest");
    }
    {
        auto p = planBubble({ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 });
        expect(p.size() == 10 && p.front().message == 2 && p.back().message == 11, "plan: twelve one-liners keep the newest ten");
    }
    {
        // the oldest one gets the one line left, with an ellipsis
        auto p = planBubble({ 2, 1, 8 });
        expect(p.size() == 3 && p[0].lines == 1 && p[0].ellipsis, "plan: an old message squeezed to the last line ends in an ellipsis");
        int total = 0;
        for (const Shown& s : p)
            total += s.lines;
        expect(total == 10, "plan: never more than ten lines");
    }
    {
        auto p = planBubble({ 4, 4, 4, 4 });
        expect(p.size() == 4 && p[3].lines == 4 && !p[3].ellipsis && p[2].lines == 2 && p[2].ellipsis && p[0].lines == 2,
               "plan: the newest whole, the older ones two lines each");
    }
    {
        auto p = planBubble({ 0, -3 });
        expect(p.size() == 2 && p[0].lines == 1 && p[1].lines == 1, "plan: a garbage count is one line");
    }
    {
        auto p = planBubble({ 1, 1 }, 0);
        expect(p.empty(), "plan: no room, no lines");
    }

    // ---- each message fades after 15 s, over a second ----
    expect(near(lineAlpha(0.0), 1.f) && near(lineAlpha(14.99), 1.f), "fade: whole for 15 s");
    expect(near(lineAlpha(15.5), 0.5f), "fade: halfway at 15.5 s");
    expect(near(lineAlpha(16.0), 0.f) && near(lineAlpha(100.0), 0.f), "fade: gone at 16 s");
    expect(near(lineAlpha(std::numeric_limits<double>::quiet_NaN()), 0.f), "fade: a NaN age is gone, never NaN");
    expect(near(lineAlpha(-2.0), 1.f), "fade: a clock step back stays whole");
    expect(lineAlive(15.9) && !lineAlive(16.0), "alive: until it has faded out");
    expect(lineAlive(-1.0), "alive: a clock step back keeps it");

    // ---- chat colours: newest in the text colour, older muted; a per-person chat colour wins ----
    expect(chatTone(true, false) == ChatTone::Text, "tone: newest, text colour");
    expect(chatTone(false, false) == ChatTone::Muted, "tone: older, muted");
    expect(chatTone(true, true) == ChatTone::Person, "tone: a per-person chat colour wins on the newest");
    expect(chatTone(false, true) == ChatTone::PersonOlder, "tone: and dims on older lines");

    // ---- the name's colour ----
    Person stranger;
    expect(nameColour(stranger) == NameColour::Text && !friendIcon(stranger), "name: a stranger is the text colour, no icon");
    // Friends are marked by the friend colour alone by default (the owner, 2026-11-29); the icon
    // follows the name only while Mark friends with an icon (SLFriendIcon) is on.
    Person frPlain;
    frPlain.isFriend = true;
    expect(!Person().friendIconOn, "name: Mark friends with an icon is off by default");
    expect(nameColour(frPlain) == NameColour::Friend && !friendIcon(frPlain), "name: by default a friend is blue, with no icon");
    Person fr = frPlain;
    fr.friendIconOn = true;
    expect(nameColour(fr) == NameColour::Friend && friendIcon(fr), "name: with the icon setting on, a friend is blue, with the icon");
    Person frOff = fr;
    frOff.showFriends = false;
    expect(nameColour(frOff) == NameColour::Text && !friendIcon(frOff), "name: Show friends off, a friend looks like anyone");
    Person frSet = fr;
    frSet.contactSetColour = true;
    expect(nameColour(frSet) == NameColour::ContactSet, "name: a contact set colour wins over the friend blue");
    expect(friendIcon(frSet), "name: the friend icon stays with a contact set colour");
    Person frGroup = frSet;
    frGroup.groupColour = true;
    expect(nameColour(frGroup) == NameColour::Group, "name: a group colour wins over a contact set colour");
    Person anon = frGroup;
    anon.anonymised = true;
    expect(nameColour(anon) == NameColour::Text && !friendIcon(anon), "name: RLVa's anonym has no colour and no icon");
    Person me;
    me.self = true;
    me.isFriend = true;
    me.friendIconOn = true;
    expect(nameColour(me) == NameColour::Self && !friendIcon(me), "name: your own tag is NameTagSelf, no icon");
    Person blocked;
    blocked.blocked = true;
    expect(nameColour(blocked) == NameColour::Blocked, "name: someone blocked is NameTagMuted");
    Person blockedFriend = blocked;
    blockedFriend.isFriend = true;
    expect(nameColour(blockedFriend) == NameColour::Friend, "name: a friend you blocked stays a friend (as classic)");
    Person linden;
    linden.linden = true;
    expect(nameColour(linden) == NameColour::Linden, "name: a Linden is NameTagLinden");

    // ---- typing: three dots at the bottom of the tag, one lit, three steps a second ----
    expect(typingDotLit(0.0) == 0 && typingDotLit(0.34) == 1 && typingDotLit(0.67) == 2 && typingDotLit(1.0) == 0,
           "dots: one lit at a time, three steps a second");
    expect(typingDotLit(-1.0) == 0 && typingDotLit(std::numeric_limits<double>::quiet_NaN()) == 0, "dots: a garbage clock lights the first");
    expect(typingShown(true, true, false), "typing: shown with bubbles on");
    expect(typingShown(true, false, true), "typing: shown when asked for in the tag");
    expect(!typingShown(true, false, false), "typing: not shown with both off");
    expect(!typingShown(false, true, true), "typing: not while not typing");
    // the owner's follow-up: your own tag shows it too, from your own typing (the caller asks)
    expect(typingShown(typingOf(true, true, false), true, false), "typing: your own tag, while you type");
    expect(!typingShown(typingOf(true, false, true), true, true), "typing: your own tag follows your own typing, not an echo");
    expect(typingOf(false, false, true) && !typingOf(false, true, false), "typing: someone else's from what the region says");

    // ---- the tag's parts, top to bottom: the dots at the bottom, under any chat ----
    {
        auto p = tagParts(true, false, false);
        expect(p.size() == 1 && p[0] == Part::Names, "parts: a plain tag is its name lines");
    }
    {
        auto p = tagParts(true, true, false);
        expect(p.size() == 3 && p[0] == Part::Names && p[1] == Part::Rule && p[2] == Part::Chat,
               "parts: chat under the name, after the line");
    }
    {
        auto p = tagParts(true, false, true);
        expect(p.size() == 2 && p[0] == Part::Names && p[1] == Part::Typing, "parts: the dots under the name");
    }
    {
        auto p = tagParts(true, true, true);
        expect(p.size() == 4 && p[2] == Part::Chat && p[3] == Part::Typing, "parts: the dots under the chat, last");
    }
    {
        auto p = tagParts(false, true, true);
        expect(p.size() == 2 && p[0] == Part::Chat && p[1] == Part::Typing, "parts: no line without a name over it");
    }

    // ---- the kit's values ----
    expect(near(kDefaultOpacity, 0.80f), "kit: 80 % by default");
    expect(kBubbleMaxLines == 10 && kNewestLines == 8 && kLinesPerMessage == 2 && near((float)kBubbleWidthDp, 240.f),
           "kit: ten lines, the newest up to eight, an older one two, 240 dp");

    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("name tag rules: all passed\n");
    return 0;
}
