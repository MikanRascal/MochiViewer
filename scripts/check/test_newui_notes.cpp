// #703 Tests for the new interface's notes (indra/newview/ssnewuinoticequeue.h): where a notification
// goes (note, card, request, stream, classic), at most two notes, 6 s with the last 0.4 s fading,
// ordering, held in camera mode, and the opacity text.
#include "ssnewuinoticequeue.h"

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>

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
bool near(float a, float b) { return std::fabs(a - b) < 0.001f; }
} // namespace

int main()
{
    using namespace ssnote;

    // ---- routing ----
    expect(routeOf("notifytip", "SnapshotSaved", false) == Route::Note, "route: a tip is a note");
    expect(routeOf("notify", "ObjectReturned", false) == Route::Note, "route: a notice without buttons is a note");
    expect(routeOf("notify", "ObjectReturned", true) == Route::Card, "route: a notice with buttons is a card");
    expect(routeOf("groupnotify", "GroupNotice", true) == Route::Card, "route: a group notice is a card");
    // requests (decision 4): the types and names of notifications.xml (the newui-notes check holds the
    // names to that file)
    expect(routeOf("offer", "UserGiveItem", true) == Route::Request, "route: an inventory offer is a request");
    expect(routeOf("offer", "JoinGroup", true) == Route::Request, "route: a group invitation is a request");
    expect(routeOf("offer", "TeleportOffered", true) == Route::Request, "route: a teleport offer is a request");
    expect(routeOf("offer", "TeleportRequest", true) == Route::Request, "route: a teleport request is a request");
    expect(routeOf("offer", "OfferFriendship", true) == Route::Request, "route: a friendship offer is a request");
    expect(routeOf("offer", "SomethingNew", false) == Route::Request, "route: any offer is a request, never a note");
    expect(routeOf("offer", "TeleportOffered_MaturityExceeded", true) == Route::Request, "route: a teleport offer (maturity) is a request");
    expect(routeOf("offer", "RLVaListRequested", true, true) == Route::Request, "route: a person's restriction query is a request");
    for (const char* name : { "OfferFriendshipNoMessage", "OfferCallingCard", "VoiceInviteP2P", "VoiceInviteGroup", "VoiceInviteAdHoc",
                              "InviteAdHoc", "SLPoseStudioRequestFrom" })
        expect(routeOf("notify", name, true) == Route::Request, name);
    // a request from no particular person, an object or its script (the owner's ruling): a card with its
    // answers, never a line in the chat (in-game: "would like to: Animate your avatar" filled Nearby chat)
    for (const char* name : { "ScriptQuestion", "ScriptQuestionCaution", "ScriptQuestionExperience", "LoadWebPage" })
        expect(routeOf("notify", name, true) == Route::Card, name);
    expect(routeOf("offer", "ObjectGiveItem", true) == Route::Card, "route: an object's inventory offer is a card");
    expect(routeOf("offer", "OwnObjectGiveItem", true) == Route::Card, "route: your own object's inventory offer is a card");
    expect(routeOf("offer", "ObjectGiveItem", true, true) == Route::Classic, "route: a card shows no ignore switch: classic");
    expect(routeOf("notify", "ScriptQuestion", true, true) == Route::Classic, "route: a question with its own switch stays classic");
    expect(routeOf("notify", "ScriptDialog", true) == Route::Classic && routeOf("notify", "ScriptDialogGroup", true) == Route::Classic,
           "route: script dialogs keep their own path (the card column's classic dialog)");
    expect(routeOf("notify", "EventNotification", true) == Route::Card, "route: an event reminder is a card");
    expect(routeOf("notify", "UpdateAvailable", true) == Route::Card, "route: a notice with buttons from the viewer is a card");
    expect(routeOf("notifytip", "FriendOnlineOffline", false) == Route::Stream, "route: who is online is the stream");
    expect(routeOf("notify", "FriendOnlineOffline", false) == Route::Stream, "route: never a note, by name");
    expect(routeOf("alertmodal", "AboutX", true) == Route::Classic, "route: a modal alert stays classic");
    expect(routeOf("alert", "X", true) == Route::Classic, "route: an alert stays classic");
    expect(routeOf("notifytip", "X", true) == Route::Classic, "route: a tip with buttons is not a note");
    expect(routeOf("hint", "X", false) == Route::Classic && routeOf("", "", false) == Route::Classic, "route: hints, garbage: classic");
    expect(routeOf("notifytoast", "X", false) == Route::Classic, "route: an unknown type stays classic");

    // ---- a note's life ----
    Notes n;
    expect(n.add("a", 10.0), "add: first");
    expect(!n.add("a", 11.0), "add: the same id shows once");
    expect(!n.add("", 11.0), "add: no id: no note");
    expect(n.notes().size() == 1 && n.notes()[0].since == 10.0, "add: kept at its own time");
    expect(near(Notes::alpha(n.notes()[0], 10.0), 1.f), "alpha: full when it arrives");
    expect(near(Notes::alpha(n.notes()[0], 15.5), 1.f), "alpha: full until the last 0.4 s");
    expect(near(Notes::alpha(n.notes()[0], 15.8), 0.5f), "alpha: half through the fade");
    expect(near(Notes::alpha(n.notes()[0], 16.0), 0.f) && near(Notes::alpha(n.notes()[0], 20.0), 0.f), "alpha: gone at 6 s");
    expect(!n.tick(15.99), "tick: still there at 5.99 s");
    expect(n.fading(15.9) && !n.fading(12.0), "fading: only in the last 0.4 s");
    expect(n.tick(16.0) && n.notes().empty(), "tick: leaves at 6 s");
    expect(!n.tick(17.0), "tick: nothing to do");

    // ---- at most two, oldest first, a third pushes the oldest out ----
    Notes m;
    m.add("a", 1.0);
    m.add("b", 2.0);
    expect(m.notes().size() == 2 && m.notes()[0].id == "a" && m.notes()[1].id == "b", "order: oldest first, newest below");
    expect(m.add("c", 3.0) && m.notes().size() == 2 && m.notes()[0].id == "b" && m.notes()[1].id == "c", "max: a third pushes the oldest out");
    m.add("d", 3.5);
    expect(m.notes().size() == 2 && m.notes()[0].id == "c" && m.notes()[1].id == "d", "max: never more than two");
    expect(m.tick(9.2) && m.notes().size() == 1 && m.notes()[0].id == "d", "tick: each by its own time");
    expect(m.remove("d") && m.notes().empty() && !m.remove("d"), "remove: a note gone with its notification");

    // ---- held: camera mode ----
    Notes h;
    h.add("a", 1.0);
    h.setHeld(true);
    expect(h.held() && h.notes().empty(), "held: showing notes dropped");
    expect(!h.add("b", 2.0) && h.notes().empty(), "held: none shows");
    h.setHeld(false);
    expect(h.add("b", 3.0), "held: shows again after");

    // ---- a clock gone backwards or garbage keeps the note and its opacity a number ----
    Notes g;
    g.add("a", 100.0);
    expect(!g.tick(50.0) && near(Notes::alpha(g.notes()[0], 50.0), 1.f), "clock: backwards keeps it, full");
    const std::uint64_t nanBits = 0x7FF8000000000000ull; // by bits: the Windows build is /fp:fast
    double              nan;
    std::memcpy(&nan, &nanBits, sizeof nan);
    expect(near(Notes::alpha(g.notes()[0], nan), 1.f) && !g.tick(nan), "clock: NaN is full and takes nothing");

    // ---- the opacity text: never nan, clamped ----
    expect(alphaText(1.f) == "1.00" && alphaText(0.f) == "0.00", "text: the ends");
    expect(alphaText(0.4f) == "0.40" && alphaText(0.05f) == "0.05" && alphaText(0.999f) == "1.00", "text: hundredths");
    const std::uint32_t fnanBits = 0x7FC00000u, finfBits = 0x7F800000u;
    float               fnan, finf;
    std::memcpy(&fnan, &fnanBits, sizeof fnan);
    std::memcpy(&finf, &finfBits, sizeof finf);
    expect(alphaText(fnan) == "0.00", "text: NaN is 0.00, not nan");
    expect(alphaText(-3.f) == "0.00" && alphaText(7.f) == "1.00", "text: clamped");
    expect(alphaText(finf) == "0.00", "text: inf is no opacity");

    // ---- a notification's text as a line ----
    expect(plain("  Snapshot\n saved <nolink>to</nolink>   disk ") == "Snapshot saved to disk", "plain: tags gone, spaces folded");
    expect(plain("<icon>Inv_Object</icon> - A box was returned") == "A box was returned", "plain: the icon and its dash gone");
    expect(plain("<icon>broken") == "<icon>broken" && plain("") == "" && plain(" \n ") == "", "plain: an open tag and nothing are left alone");

    if (gFailures)
        return 1;
    std::printf("all newui notes tests pass\n");
    return 0;
}
