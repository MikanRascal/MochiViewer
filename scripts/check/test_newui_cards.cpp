// #703 Tests for the new interface's cards and the bell (indra/newview/ssnewuinoticequeue.h, the
// column's gaps and the right pin bar in indra/newview/ssnewuicolumn.h): board 2, decision 4, rules
// 9.3, 9.5, 9.7, 9.8. At most three cards show, oldest first, and nothing shown moves for a newcomer;
// the rest wait in the list; the same sender and kind fold in place (group notices never); the bell
// counts every card, shown or listed or held, never a script dialog or a note; an answered card stays
// gone; actions in order of likelihood with Block, Mute and Report behind the more button; a closed
// item's gap closes after a pause and never while the pointer is over the column.
#include "ssnewuicolumn.h"
#include "ssnewuinoticequeue.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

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
bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }
std::vector<std::string> keysOf(const ssnote::Cards& c, const std::vector<int>& at)
{
    std::vector<std::string> out;
    for (int i : at)
        out.push_back(c.cards()[size_t(i)].key);
    return out;
}
} // namespace

int main()
{
    using namespace ssnote;
    using V = std::vector<std::string>;

    // ---- at most three show, oldest first; the rest wait in the list ----
    Cards c;
    expect(c.add("a", "g1", "GroupNotice", true), "add: a group notice");
    expect(c.add("b", "", "SLUploadDone", false), "add: a notice with no sender");
    expect(c.add("c", "g2", "GroupNotice", true), "add: another group");
    expect(keysOf(c, c.shown()) == V({ "a", "b", "c" }) && c.listed().empty() && c.more() == 0, "shown: three, in arrival order");
    expect(c.add("d", "g3", "GroupNotice", true) && c.add("e", "g4", "GroupNotice", true), "add: two more");
    expect(keysOf(c, c.shown()) == V({ "a", "b", "c" }), "shown: a newcomer never moves what shows (9.8)");
    expect(keysOf(c, c.listed()) == V({ "d", "e" }) && c.more() == 2, "listed: the rest, oldest first: 2 more waiting");
    expect(c.waiting() == 5, "bell: every card waiting, shown and listed (board 2: 5)");
    expect(!c.add("a", "g1", "GroupNotice", true), "add: the same notification once");

    // ---- one closes: the oldest waiting one comes in below ----
    expect(c.remove("b"), "remove: a shown card");
    expect(keysOf(c, c.shown()) == V({ "a", "c", "d" }) && keysOf(c, c.listed()) == V({ "e" }), "remove: the oldest listed one shows next");
    expect(c.waiting() == 4 && c.more() == 1, "remove: the counts follow");
    expect(!c.remove("zz"), "remove: unknown id");

    // ---- folding: same sender and kind, in place; group notices never ----
    Cards f;
    f.add("o1", "obj", "EventNotification", false);
    f.add("x", "", "SLUploadDone", false);
    expect(!f.add("o2", "obj", "EventNotification", false), "fold: same sender and kind is no new card");
    expect(f.cards().size() == 2 && f.cards()[0].count() == 2 && f.cards()[0].key == "o1", "fold: one card with a count, in its place");
    expect(f.find("o2") == 0 && f.find("o1") == 0 && f.find("x") == 1, "fold: both on it");
    expect(f.add("o3", "obj", "OtherKind", false), "fold: another kind is another card");
    expect(f.add("n2", "grp", "GroupNotice", true) && f.add("n3", "grp", "GroupNotice", true), "fold: group notices never fold (each its own card)");
    expect(f.waiting() == 5, "bell: a folded card counts once");
    expect(f.remove("o1") && f.cards()[0].count() == 1 && f.cards()[0].key == "o1", "fold: off the card, the card keeps its key");
    expect(f.remove("o2") && f.find("o2") < 0 && f.cards()[0].key == "x", "fold: the last one gone, the card goes");
    expect(foldSender("groupnotify", "g") == "" && foldSender("notify", "p") == "p", "foldSender: group notices never fold");

    // ---- answered on its card: never taken back (a handler that re-posts it) ----
    Cards a;
    a.add("t", "p", "K", false);
    expect(a.answer("t") && a.cards().empty() && a.wasAnswered("t"), "answer: off and remembered");
    expect(!a.add("t", "p", "K", false), "answer: a re-posted notification is not a live card again");
    expect(!a.answer("nope"), "answer: not on a card");
    for (int i = 0; i < int(kAnsweredKept) + 10; ++i)
    {
        a.add("z" + std::to_string(i), "", "K", false);
        a.answer("z" + std::to_string(i));
    }
    expect(a.answeredKept() == kAnsweredKept, "answer: memory bounded");

    // ---- camera mode holds them (rule 9.5): none shows, the count does ----
    Cards h;
    h.add("1", "", "A", false);
    h.setHeld(true);
    expect(h.shown().empty() && h.listed().empty() && h.more() == 0, "held: nothing shows");
    expect(h.add("2", "", "B", false) && h.waiting() == 2, "held: cards still arrive and count");
    h.setHeld(false);
    expect(keysOf(h, h.shown()) == V({ "1", "2" }), "held: they show after leaving");

    // ---- actions: likeliest first, harmful behind more, disabled answered ----
    std::vector<Button> b = { { "Cancel", "Cancel" }, { "Details", "Details", true }, { "Mute", "Mute" } };
    Actions o = orderActions(b);
    expect(o.face == std::vector<int>({ 1, 0 }) && o.more == std::vector<int>({ 2 }), "actions: the default first, Mute behind more");
    std::vector<Button> g = { { "Dismiss", "Dismiss" }, { "Open", "Open" }, { "BlockExperience", "Block" }, { "ReportAbuse", "Report" } };
    o = orderActions(g);
    expect(o.face == std::vector<int>({ 1, 0 }) && o.more == std::vector<int>({ 2, 3 }), "actions: Open first; Block and Report behind more");
    expect(orderActions({}).face.empty(), "actions: none");
    // (named: GCC's -Wdangling-pointer misreads temporaries bound to a const reference here)
    const std::vector<Button> noButtons, oneDisabled = { { "a", "A", false, false } },
                              mixed = { { "a", "A", false, false }, { "b", "B" } };
    expect(!answered(noButtons) && answered(oneDisabled) && !answered(mixed), "answered: every button disabled");
    expect(afterName("Ann Pone has given you", "Ann Pone") == "has given you", "afterName: the name once");
    expect(afterName("Ann Ponering", "Ann Pone") == "Ann Ponering" && afterName("x", "") == "x", "afterName: only a whole name");

    // ---- fix round 1: the form's default is the accent, first; at most two of the form's buttons on the
    // face; Dismiss whenever no button dismisses; the rest behind the more button ----
    {
        std::vector<Button> media = { { "Play", "Play" }, { "DontPlay", "Don't play", true } };
        expect(orderActions(media).face.front() == 1, "default: the form's default is first, the accent, over a likelier word");
        std::vector<Button> yn = { { "Yes", "Yes" }, { "No", "No", true } };
        expect(orderActions(yn).face.front() == 1, "default: No as the form's default stays the accent");

        CardActions retry = cardActions({ { "Retry", "Retry" } });
        expect(retry.face == std::vector<int>({ 0 }) && retry.dismiss && retry.more.empty(), "dismiss: Retry alone gets a Dismiss");
        CardActions cancel = cardActions({ { "Cancel", "Cancel" } });
        expect(cancel.face == std::vector<int>({ 0 }) && cancel.dismiss, "dismiss: a lone Cancel cancels an operation; Dismiss beside it");
        CardActions show = cardActions({ { "Show", "Show" } });
        expect(show.dismiss, "dismiss: Show alone gets a Dismiss");
        CardActions notes = cardActions({ { "ReleaseNotes", "Release notes" } });
        expect(notes.dismiss, "dismiss: Release notes alone gets a Dismiss");
        CardActions ask = cardActions({ { "Yes", "Yes" }, { "No", "No" } });
        expect(ask.face == std::vector<int>({ 0, 1 }) && !ask.dismiss, "dismiss: a No dismisses already");
        CardActions later = cardActions({ { "Details", "Details" }, { "Cancel", "Cancel" } });
        expect(later.face == std::vector<int>({ 0, 1 }) && !later.dismiss, "dismiss: Cancel beside another answer dismisses");
        CardActions ao = cardActions({ { "Defer", "Later" }, { "TurnOff", "Turn it off" }, { "Keep", "Keep" }, { "Import", "Import" } });
        expect(ao.face == std::vector<int>({ 2, 0 }) && !ao.dismiss, "overflow: the likeliest and the one that dismisses on the face");
        expect(ao.more == std::vector<int>({ 1, 3 }), "overflow: the rest behind the more button, in the form's order");
        // the real one (notifications.xml SLAOScriptedAODetected): "Defer" pauses the person's AO, an
        // action, not a way to let the notice go
        CardActions real = cardActions({ { "Defer", "Pause mine while it's worn" }, { "TurnOff", "Turn mine off" }, { "Keep", "Keep both" },
                                         { "Import", "Import its animations" } });
        expect(real.face == std::vector<int>({ 2, 0 }) && real.dismiss && real.more == std::vector<int>({ 1, 3 }),
               "overflow: SLAOScriptedAODetected: Keep both, Pause mine, Dismiss; Turn mine off and Import behind more");
        // fix round 2, the real forms (notifications.xml): GotoURL [Later, Go Now...] without a default:
        // Go Now... filled first, Later beside it, both on the face
        CardActions go = cardActions({ { "Later", "Later" }, { "GoNow...", "Go Now..." } });
        expect(go.face == std::vector<int>({ 1, 0 }) && !go.dismiss && go.more.empty(), "GotoURL: Go Now... first, Later beside it");
        // a form whose default is the way out keeps it first, and the second slot still fills
        CardActions defLater = cardActions({ { "Later", "Later", true }, { "GoNow...", "Go Now..." }, { "X", "X" } });
        expect(defLater.face == std::vector<int>({ 0, 1 }) && !defLater.dismiss && defLater.more == std::vector<int>({ 2 }),
               "default Later: first, the next answer beside it");
        // UpdateAvailable [Release notes, Download, Skip this version]: skipping persists a choice, it is no
        // way out; Download on the face, a plain Dismiss, Skip behind more
        CardActions upd = cardActions({ { "ReleaseNotes", "Release notes" }, { "Download", "Download" }, { "Skip", "Skip this version" } });
        expect(upd.face == std::vector<int>({ 1, 0 }) && upd.dismiss && upd.more == std::vector<int>({ 2 }),
               "UpdateAvailable: Download first, Release notes, Dismiss; Skip this version behind more");
        // UpdateStaged [OK, Don't install this version]: OK first, a plain Dismiss
        CardActions staged = cardActions({ { "OK", "OK" }, { "DontInstall", "Don't install this version" } });
        expect(staged.face == std::vector<int>({ 0, 1 }) && staged.dismiss, "UpdateStaged: OK, Don't install, and a plain Dismiss");
        expect(!dismisses({ "Ignore", "Ignore" }, 2) && !dismisses({ "Skip", "Skip" }, 2) && !dismisses({ "Discard", "Discard" }, 2),
               "let go: choices that persist or act are no way out");
        CardActions four = cardActions({ { "A", "A" }, { "B", "B" }, { "C", "C" }, { "D", "D" } });
        expect(four.face.size() == 2 && four.dismiss && four.more.size() == 2, "overflow: two on the face, Dismiss, two behind more");
        CardActions harm = cardActions({ { "OK", "OK" }, { "Mute", "Mute" } });
        expect(harm.face == std::vector<int>({ 0 }) && !harm.dismiss && harm.more == std::vector<int>({ 1 }), "harm: Mute behind more; a lone OK dismisses");
        const CardActions okc = cardActions({ { "OK", "OK" }, { "Cancel", "Cancel" } });
        expect(okc.face.size() == 2 && !okc.dismiss, "OK and Cancel: Cancel dismisses");
        CardActions off = cardActions({ { "OK", "OK", false, false }, { "Later", "Later" } });
        expect(off.face == std::vector<int>({ 1 }) && !off.dismiss, "disabled: not offered");
        const std::vector<Button> nothing;
        const CardActions         bare = cardActions(nothing);
        expect(bare.dismiss && bare.face.empty(), "none: just Dismiss");
    }
    expect(routeOf("notify", "ParcelPlayingMedia", true, true) == Route::Classic, "ignore: a form with its own switch stays classic");
    expect(routeOf("notify", "X", true, false) == Route::Card, "ignore: without it, a card");

    // ---- the bell: cards only ----
    expect(bellCount(c) == c.waiting(), "bell: the cards waiting");
    Cards none;
    expect(bellCount(none) == 0, "bell: nothing waiting: no bell");

    // ---- the column: a closed item's gap, the pause, the pointer ----
    using namespace sscol;
    Column col;
    expect(col.add("d1", Kind::Dialog, 180.f) && col.add("c1", Kind::Card, 90.f) && col.add("c2", Kind::Card, 90.f), "column: arrival order");
    expect(!col.add("c1", Kind::Card, 90.f), "column: once");
    expect(col.items().size() == 3 && col.items()[0].key == "d1", "column: the dialog that came first stays on top");
    expect(col.close("c1", 10.0) && col.items()[1].gap, "close: a gap where it was");
    expect(near(col.gapHeight(col.items()[1]), 90.f + kGap), "close: the gap holds its height and its spacing");
    expect(!col.tick(10.0 + kPause - 0.05, false), "pause: nothing moves before it");
    expect(near(col.gapHeight(col.items()[1]), 90.f + kGap), "pause: still whole");
    expect(!col.tick(10.0 + kPause + 1.0, true), "pointer over the column: nothing moves (9.8)");
    expect(near(col.gapHeight(col.items()[1]), 90.f + kGap), "pointer over: still whole");
    const double left = 10.0 + kPause + 1.2; // the pointer leaves
    expect(!col.tick(left, false), "the pointer just left: the pause starts again");
    expect(!col.tick(left + kPause * 0.9, false), "the pointer left: a pause before anything moves");
    expect(col.tick(left + kPause + kSlide * 0.5, false), "after the pause: it closes");
    const float mid = col.gapHeight(col.items()[1]);
    expect(mid < 90.f + kGap && mid > 0.f, "slide: on its way");
    expect(!col.tick(left + kPause + kSlide * 0.6, true), "slide: the pointer comes back, it stops");
    expect(near(col.gapHeight(col.items()[1]), mid), "slide: held where it was");
    const double back = left + kPause + kSlide * 0.6;
    expect(!col.tick(back + kPause * 0.5, false), "slide: after the pointer leaves, the pause again");
    col.tick(back + kPause + kSlide * 0.6, false);
    col.tick(back + kPause + kSlide * 2.0, false);
    expect(col.items().size() == 2 && col.items()[1].key == "c2", "slide: done, the gap is gone and the next one is up");
    expect(!col.close("nope", 1.0) && !col.close("c1", 1.0), "close: unknown or gone");
    expect(col.setHeight("c2", 120.f) && near(col.items()[1].h, 120.f), "height: measured");
    expect(!col.setHeight("c2", std::numeric_limits<float>::quiet_NaN()) && near(col.items()[1].h, 120.f), "height: garbage keeps the last");
    expect(!col.tick(std::numeric_limits<double>::quiet_NaN(), false) && !col.tick(-1.0, false), "tick: a clock gone wrong moves nothing");
    expect(col.live("d1") && !col.live("c1"), "live: shown items");
    col.close("d1", 50.0);
    expect(col.gapAt(0) && !col.live("d1"), "close: a dialog's slot becomes a gap too");

    // ---- a right pin bar: the column keeps clear of it ----
    expect(near(rightInset(0.f), kRight), "right: no bar there: 24 dp");
    expect(near(rightInset(48.f), 56.f), "right: a bar 48 dp deep: the column 8 dp clear of it");
    expect(near(rightInset(4.f), kRight), "right: a thin edge tab is inside the 24 dp already");
    expect(near(rightInset(std::numeric_limits<float>::infinity()), kRight), "right: garbage is no bar");

    // ---- a note never runs under the column: centred while it fits, else left of it ----
    {
        NoteSpan a = noteSpan(1280.f, kRight);
        expect(near(a.left, a.right) && near(a.left, kRight + kWidth + kNoteGap), "note: centred, as far from both edges as the column's far side");
        expect(1280.f - a.left - a.right >= kNoteMin, "note: room at 1280 dp");
        NoteSpan b = noteSpan(900.f, kRight);
        expect(near(b.left, kNoteGap) && near(b.right, kRight + kWidth + kNoteGap), "note: narrow, left of the column");
        NoteSpan c = noteSpan(std::numeric_limits<float>::quiet_NaN(), kRight);
        expect(c.left >= 0.f && c.right >= 0.f && c.left < 1e6f && c.right < 1e6f, "note: garbage stays finite");
    }

    // ---- script dialogs as cards (task 14b): the form, the grid, the answers ----
    {
        // the form as process_script_dialog builds it: the notification's own Block (-2) and Ignore (-1),
        // then the script's buttons, named and labelled by their text, indexed from 0
        const auto el = [](const char* name, int index) { return FormElement{ "button", name, name, index }; };
        const std::vector<FormElement> lantern = { el("Client_Side_Mute", -2), el("Client_Side_Ignore", -1), el("Violet", 0), el("White", 1),
                                                   el("Surprise me", 2), el("Amber", 3), el("Rose", 4), el("Teal", 5) };
        const DialogForm f = dialogForm(lantern);
        expect(!f.textBox && f.buttons == std::vector<int>({ 2, 3, 4, 5, 6, 7 }), "dialog: the script's buttons in its order");
        expect(f.ignore == "Client_Side_Ignore" && f.mute == "Client_Side_Mute", "dialog: the form's own Ignore and Block");
        // llDialog lays its buttons out from the bottom left: the first three on the bottom row
        const auto g6 = dialogGrid(6);
        expect(g6.size() == 2 && g6[0] == std::array<int, 3>{ 3, 4, 5 } && g6[1] == std::array<int, 3>{ 0, 1, 2 },
               "grid: 3 per row, the first three at the bottom (board 2: Amber Rose Teal over Violet White Surprise me)");
        const auto g4 = dialogGrid(4);
        expect(g4.size() == 2 && g4[0] == std::array<int, 3>{ 3, -1, -1 } && g4[1] == std::array<int, 3>{ 0, 1, 2 },
               "grid: a short top row from the left, empty cells keep the columns");
        const auto g12 = dialogGrid(12);
        expect(g12.size() == 4 && g12[0] == std::array<int, 3>{ 9, 10, 11 } && g12[3] == std::array<int, 3>{ 0, 1, 2 }, "grid: twelve, four rows");
        expect(dialogGrid(0).empty(), "grid: none");
        expect(dialogGrid(40).size() == 4, "grid: never more than llDialog's twelve");
        const auto g1 = dialogGrid(1);
        expect(g1.size() == 1 && g1[0] == std::array<int, 3>{ 0, -1, -1 }, "grid: one");

        // a button: its name true, exactly as the classic panel answers (LLToastNotifyPanel::onClickButton)
        Reply r = buttonReply(lantern, f, 1); // White
        expect(r.key == "White" && !r.hasText, "answer: the button's name");
        expect(buttonReply(lantern, f, 6).key.empty() && buttonReply(lantern, f, -1).key.empty(), "answer: no such button, nothing");
        // close: the form's Ignore (index -1: nothing goes to the object)
        r = closeReply(f);
        expect(r.key == "Client_Side_Ignore" && !r.hasText, "close: Ignore");
        // mute: the form's Block (-2: the object muted, as the classic Block)
        r = muteReply(f);
        expect(r.key == "Client_Side_Mute", "more: Mute this object is the form's Block");

        // llTextBox: the magic button, a field and Submit
        const std::vector<FormElement> box = { el("Client_Side_Mute", -2), el("Client_Side_Ignore", -1), el(kTextBoxToken, 0) };
        const DialogForm               b   = dialogForm(box);
        expect(b.textBox && b.buttons.empty(), "text box: a field, no buttons");
        r = textReply("hello there");
        expect(r.key == kTextBoxToken && r.hasText && r.text == "hello there", "text box: what was typed");
        r = textReply("");
        expect(r.key == kTextBoxToken && !r.hasText, "text box: empty is sent as true (not an ignore)");
        r = closeReply(b);
        expect(r.key.empty(), "text box: close answers with the template, as its classic Ignore");
        expect(textReply(std::string(400, 'x')).text.size() == kTextBoxMax, "text box: at most 250 characters");
        // (a cut never splits a UTF-8 character)
        std::string accents;
        for (int i = 0; i < 200; ++i)
            accents += "\xc3\xa9"; // e acute, 2 bytes
        const std::string cut = textReply(accents).text;
        expect(cut.size() <= kTextBoxMax && (cut.size() % 2) == 0, "text box: cut on a character");

        // a form without the notification's own buttons (none to find): nothing
        const DialogForm bare = dialogForm({ el("Yes", 0), el("No", 1) });
        expect(bare.buttons.size() == 2 && bare.ignore.empty() && bare.mute.empty() && closeReply(bare).key.empty() && muteReply(bare).key.empty(),
               "dialog: a form without Ignore / Block");
        // a non-button element is no button
        const DialogForm odd = dialogForm({ FormElement{ "text", "x", "x", 0 }, el("OK", 0) });
        expect(odd.buttons == std::vector<int>({ 1 }), "dialog: only buttons");
    }
    // ---- a dialog's message as the card shows it: lines kept, blank lines kept (a no-break space holds
    // their height), the trailing white space gone ----
    expect(dialogText("Where to?\n\nPage 1\r\nTip  ") == "Where to?\n\xc2\xa0\nPage 1\nTip", "message: blank lines hold, CR LF is a line, no tail");
    expect(dialogText("  indented\n\n\nend\n\n") == "  indented\n\xc2\xa0\n\xc2\xa0\nend", "message: leading spaces kept, runs of blank lines kept");
    expect(dialogText("").empty() && dialogText(" \n \n").empty(), "message: nothing but white space is none");

    // ---- a dialog card dragged by its grip ----
    {
        DialogDrag d;
        d.press(100.f, 50.f, 900.f, 40.f); // pointer, card's top left (dp)
        expect(!d.move(101.f, 51.f) && !d.dragging, "drag: a click stays a click under 3 dp");
        expect(d.move(90.f, 80.f) && d.dragging, "drag: past 3 dp it moves");
        DialogDrag::Pos p = d.at(1280.f, 720.f, kWidth, 150.f);
        expect(near(p.x, 890.f) && near(p.y, 70.f), "drag: the card follows the pointer from where it was taken");
        d.move(2000.f, -400.f);
        p = d.at(1280.f, 720.f, kWidth, 150.f);
        expect(near(p.x, 1280.f - kWidth) && near(p.y, 0.f), "drag: kept on the screen");
        d.move(std::numeric_limits<float>::quiet_NaN(), 80.f);
        p = d.at(1280.f, 720.f, kWidth, 150.f);
        expect(near(p.x, 1280.f - kWidth) && near(p.y, 0.f), "drag: a garbage pointer moves nothing");
        d.move(-1000.f, 2000.f);
        p = d.at(1280.f, 720.f, kWidth, 150.f);
        expect(near(p.x, 0.f) && near(p.y, 720.f - kDragKeep), "drag: its header stays reachable at the bottom");
    }
    // ---- the column: a dialog from the same object takes the gap the last one left ----
    {
        Column c2;
        c2.add("s1", Kind::Dialog, 120.f);
        c2.add("c1", Kind::Card, 90.f);
        c2.close("s1", 5.0);
        expect(c2.refill("s1", "s2", 130.f) && c2.items()[0].key == "s2" && !c2.items()[0].gap && near(c2.items()[0].h, 130.f),
               "refill: the next dialog stands where the last one did (nothing below moves)");
        expect(!c2.refill("s2", "s3", 100.f), "refill: only a gap");
        expect(!c2.refill("c9", "s3", 100.f), "refill: only a known one");
        c2.close("s2", 6.0);
        c2.tick(6.0, false);
        c2.tick(6.0 + kPause + kSlide * 0.3, false); // sliding up already
        expect(!c2.refill("s2", "s3", 100.f), "refill: not once it slides (that would move what is below)");
        expect(!c2.refill("c1", "c1", 100.f) && c2.live("c1"), "refill: never over a live one");
    }

    // ---- fix round 1: the text box's cap while typing, a dialog card's height, the room, the queue ----
    {
        expect(capText("hello") == "hello", "cap: short text as typed");
        expect(capText(std::string(300, 'x')).size() == kTextBoxMax, "cap: 250 bytes");
        std::string accents;
        for (int i = 0; i < 200; ++i)
            accents += "\xc3\xa9";
        expect(capText(accents).size() == kTextBoxMax, "cap: 125 two-byte characters fill it exactly");
        expect(capText("aa\xe2\x82\xac", 4) == "aa", "cap: a character that does not fit whole goes");
        expect(capText("a\nb") == "a\nb", "cap: a text box keeps its lines");

        DialogShape lantern; // board 2: an owner, one line, six buttons (laid out 134 dp)
        lantern.owner   = true;
        lantern.message = "Pick a colour for your lantern tonight.";
        lantern.buttons = 6;
        const float h6  = dialogHeight(lantern);
        expect(h6 >= 130.f && h6 <= 142.f, "height: board 2's dialog about as laid out");
        DialogShape twelve = lantern;
        twelve.buttons     = 12;
        expect(near(dialogHeight(twelve) - h6, 2.f * (22.f + 4.f)), "height: two more rows of buttons");
        DialogShape lng = lantern;
        lng.message     = std::string(5000, 'x');
        expect(dialogHeight(lng) - h6 <= 180.f - 18.f + 0.01f, "height: a long message scrolls at 180 dp");
        DialogShape lines = lantern;
        lines.message     = "a\nb\nc";
        expect(near(dialogHeight(lines) - h6, 2.f * 18.f), "height: each line of the message");
        DialogShape box;
        box.box = true;
        box.message = "Name?";
        expect(dialogHeight(box) > dialogHeight(DialogShape{}) + 64.f, "height: a text box's field and Submit");
    }
    {
        using sscol::Column;
        Column c;
        expect(near(c.extent(), 0.f), "extent: an empty column");
        c.add("a", Kind::Dialog, 134.f);
        c.add("b", Kind::Card, 90.f);
        expect(near(c.extent(), 134.f + 90.f + 2.f * kGap), "extent: its items and their spacing");
        c.close("a", 1.0);
        expect(near(c.extent(), 134.f + 90.f + 2.f * kGap), "extent: a gap holds its place");
        expect(fits(40.f, 300.f, 720.f), "room: a dialog that fits");
        expect(!fits(40.f + c.extent(), 500.f, 720.f), "room: one that would push the list off the window");
        expect(fits(720.f - kEdge - kListRow - kGap - 100.f, 100.f, 720.f), "room: exactly to the list row");
        expect(!fits(0.f, std::numeric_limits<float>::quiet_NaN(), 720.f), "room: garbage never fits");
    }
    {
        const std::vector<Pending> w = { { "s1", "A", 100.f }, { "s2", "B", 100.f }, { "s3", "A", 100.f } };
        expect(nextDialog(w, {}, false, 500.f) == 0, "queue: the oldest first");
        expect(nextDialog(w, { "A" }, true, 500.f) == 1, "queue: one card per object; another object's goes");
        expect(nextDialog(w, { "A" }, false, 500.f) == 0, "queue: without the limit, the oldest");
        expect(nextDialog(w, {}, false, 50.f) == -1, "queue: the oldest does not fit; nothing passes it");
        expect(nextDialog(w, { "A", "B" }, true, 500.f) == -1, "queue: every object shows one");
        expect(nextDialog({}, {}, false, 500.f) == -1, "queue: none waiting");
    }

    // ---- fix round 2: a dialog too tall for any column does not block the queue; one sent back to the
    // list once measured; the floats' stacking stays under the menu ----
    {
        const std::vector<Pending> w = { { "s0", "C", 800.f }, { "s1", "A", 100.f } };
        expect(nextDialog(w, {}, false, 500.f, 600.f) == 1, "queue: one too tall for an empty column waits in the list, the next goes");
        expect(nextDialog(w, {}, false, 50.f, 600.f) == -1, "queue: the next that does not fit still waits");
        Column c;
        c.add("a", Kind::Card, 90.f);
        c.add("s1", Kind::Dialog, 100.f);
        expect(c.withdraw("s1") && c.items().size() == 1 && !c.live("s1"), "withdraw: back to the list, no gap (it never really showed)");
        expect(!c.withdraw("s1") && !c.withdraw("nope"), "withdraw: only a live one");
        c.close("a", 1.0);
        expect(!c.withdraw("a"), "withdraw: never a gap");

        std::vector<unsigned> z = { 7, 900, 12 };
        unsigned              serial = 900;
        restack(z, serial, kFloatZMax);
        expect(z == std::vector<unsigned>({ 1, 3, 2 }) && serial == 3, "stack: renumbered in order once it reaches the cap");
        std::vector<unsigned> low = { 2, 1 };
        unsigned              s2  = 2;
        restack(low, s2, kFloatZMax);
        expect(low == std::vector<unsigned>({ 2, 1 }) && s2 == 2, "stack: under the cap nothing changes");
        expect(kFloatZMax < kMenuZ, "stack: every float under the more menu and its scrim");
    }

    // ---- final review B-I2 / B-I3: cards adopted from the classic channel's stored toasts ----
    {
        expect(adoptable(Route::Card, true, false, false, false), "adopt: an active, unanswered card-route toast becomes a card");
        expect(!adoptable(Route::Note, true, false, false, false), "adopt: a stored note is stale, never shown late");
        expect(!adoptable(Route::Request, true, false, false, false) && !adoptable(Route::Classic, true, false, false, false),
               "adopt: requests and classic ones stay classic");
        expect(!adoptable(Route::Card, false, false, false, false), "adopt: an answered, cancelled or expired one is not");
        expect(!adoptable(Route::Card, true, true, false, false), "adopt: a form whose buttons are all disabled is answered");
        expect(!adoptable(Route::Card, true, false, true, false), "adopt: one on a card already is not added twice");
        expect(!adoptable(Route::Card, true, false, false, true), "adopt: one answered on its card never comes back");

        SweepGate g;
        expect(!g.due(false), "sweep: not ready (before login, Do Not Disturb, the startup toast): nothing");
        expect(g.due(true), "sweep: ready (a start in world, login complete, Do Not Disturb off): once");
        expect(!g.due(true), "sweep: ready still: not again (arrivals come through take)");
        expect(!g.due(false) && g.due(true), "sweep: Do Not Disturb on, then off again: once more");
        SweepGate fresh;
        expect(fresh.due(true), "sweep: a fresh start (the host retried, UIRenderer back on) in world: at once");
    }

    // ---- in-game round 2: the login backlog waits in the list; the person's own close leaves no gap ----
    {
        Cards c;
        for (int i = 0; i < 76; ++i)
            c.add("b" + std::to_string(i), "", "groupnotify", true, /*backlog*/ true);
        expect(c.shown().empty() && c.more() == 76 && bellCount(c) == 76,
               "backlog: notices adopted at login go straight to the list; the bell counts them all");
        c.add("live1", "", "groupnotify", true);
        expect(keysOf(c, c.shown()) == std::vector<std::string>({ "live1" }) && c.more() == 76 && bellCount(c) == 77,
               "backlog: a card that arrives live shows on the face, the backlog still listed");
        c.add("live2", "", "groupnotify", true);
        c.add("live3", "", "groupnotify", true);
        c.add("live4", "", "groupnotify", true);
        expect(keysOf(c, c.shown()) == std::vector<std::string>({ "live1", "live2", "live3" }) && c.more() == 77,
               "backlog: three live cards show, the fourth waits with the backlog");
        c.answer("live2");
        expect(keysOf(c, c.shown()) == std::vector<std::string>({ "live1", "live3", "live4" }),
               "backlog: a live card answered: the next live one comes in, never a backlog one");
        Cards f;
        f.add("old", "ann", "OfferX", false, true);
        f.add("new", "ann", "OfferX");
        expect(keysOf(f, f.shown()) == std::vector<std::string>({ "old" }) && f.more() == 0,
               "backlog: a live arrival folded into a listed backlog card brings it to the face");

        // Dismiss all: only what a plain Dismiss lets go, never an answer to a question
        expect(sweepable(true, {}), "dismiss all: a group notice (as the well's close)");
        expect(sweepable(false, {}), "dismiss all: a card with no buttons");
        expect(sweepable(false, { { "OK", "OK" } }), "dismiss all: a lone OK (an acknowledgement)");
        expect(!sweepable(false, { { "Download", "Download" }, { "Later", "Later" } }), "dismiss all: a card with a real answer stays");
        expect(!sweepable(false, { { "Skip", "Skip this version" } }), "dismiss all: a choice that persists stays");
        expect(sweepable(false, { { "OK", "OK" }, { "Mute", "Mute" } }), "dismiss all: Mute behind the more button is no question asked");
        Button off{ "Accept", "Accept" };
        off.enabled = false;
        expect(sweepable(false, { off, { "Decline", "Decline" } }), "dismiss all: disabled buttons are not answers");

        sscol::Column col;
        col.add("a", sscol::Kind::Card, 90.f);
        col.add("b", sscol::Kind::Card, 90.f);
        col.add("c", sscol::Kind::Card, 90.f);
        col.tick(1.0, true);
        expect(col.close("b", 2.0, /*own*/ true) && col.items().size() == 2 && !col.gapAt(1) && col.items()[1].key == "c",
               "own close: the person's dismiss closes the gap at once, the card below moves up");
        expect(near(col.extent(), 2.f * (90.f + sscol::kGap)), "own close: nothing held, the pointer still over the column");
        col.tick(2.1, true);
        col.add("d", sscol::Kind::Card, 90.f);
        expect(col.items()[2].key == "d", "own close: the next waiting card fills the column");
        expect(col.close("a", 3.0) && col.gapAt(0) && !col.tick(10.0, true) && col.gapAt(0),
               "not own: a card that went by itself keeps its gap while the pointer is over the column");
    }

    // ---- final review B-M7: a double click on a card's button answers one notification ----
    {
        DoubleGuard g;
        expect(g.allow("c1", 10.0), "double: a single click acts");
        g.acted("c1", 10.0);
        expect(!g.allow("c1", 10.3), "double: a press on the same card within the double-click time is the double click's second");
        expect(g.allow("c1", 10.6), "double: the next deliberate click acts");
        expect(g.allow("c2", 10.3), "double: another card's click acts");
        expect(g.allow("c1", 9.0), "double: a clock gone backwards never blocks a click");
        g.acted("c1", std::numeric_limits<double>::quiet_NaN());
        expect(g.allow("c1", 30.0) && g.allow("c1", std::numeric_limits<double>::quiet_NaN()), "double: a garbage clock never blocks a click");
    }

    // ---- final review B-M6 / B-M4: the column keeps clear of the bottom bar; the notes of the place list ----
    {
        using namespace sscol;
        expect(near(room(40.f, 720.f, 40.f), room(40.f, 720.f) - 40.f), "bottom: the bottom bar's strip comes off the column's room");
        expect(fits(40.f, 300.f, 720.f, 40.f) && !fits(40.f, 720.f - 40.f - kEdge - kListRow - kGap - 40.f + 1.f, 720.f, 40.f),
               "bottom: a dialog fits above the bottom bar's strip, the list row with it");
        expect(near(room(40.f, 720.f, std::numeric_limits<float>::quiet_NaN()), room(40.f, 720.f)), "bottom: a garbage inset is none");
        expect(near(maxHeight(720.f, 40.f, 0.f), 720.f - 40.f - kEdge) && near(maxHeight(720.f, 40.f, 44.f), 720.f - 40.f - kEdge - 44.f) &&
                   maxHeight(100.f, 80.f, 44.f) >= 0.f,
               "bottom: the column clips above the bottom bar's strip, never negative");

        Box list;
        list.x = 8.f, list.y = 40.f, list.w = 320.f, list.h = 300.f;
        expect(near(clearOf(0.f, list, 40.f), 328.f), "place list: open under the left pill, the notes start past it");
        expect(near(clearOf(400.f, list, 40.f), 400.f), "place list: a left dock reaching further still wins");
        Box below = list;
        below.y   = 400.f;
        expect(near(clearOf(0.f, below, 40.f), 0.f), "place list: one well under the notes (the bar at the bottom) leaves them");
        Box none;
        expect(near(clearOf(12.f, none, 40.f), 12.f), "place list: none open, nothing changes");
        Box bad = list;
        bad.w   = std::numeric_limits<float>::quiet_NaN();
        expect(near(clearOf(0.f, bad, 40.f), 0.f), "place list: garbage leaves the notes where they were");
    }

    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("newui cards: all pass\n");
    return 0;
}
