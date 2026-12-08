// Tests for Report a problem's screenshot preview and its notes (indra/newview/ssnewuiprefsreport.h,
// ssnewuiprefsview.h), used by the native Settings page (ssnewuiprefs.cpp / ssnewuiprefsadapter.cpp).
// Owner report 2026-11-28: the capture ran, but no preview ever appeared. The page asked the atlas for
// the picture once, before it was on the GPU, and never again (its upload advances only while it is
// asked for). The page now polls; the tracker decides when to ask and logs once per shot.
//   - a shot being taken is pending; resident -> Shown (reported once); a new generation restarts;
//   - not resident 10 s after the shot -> GaveUp (reported once), and the atlas is no longer asked;
//   - no picture after the capture (failed) -> None, reported once;
//   - the preview card shows only on the tabs whose sends carry the screenshot, only when attached,
//     with a fixed frame: the picture, "Taking the screenshot…" or the reason there is none;
//   - an output text its window left empty is no line (the "Status text" placeholder).
#include "ssnewuiprefsreport.h"
#include "ssnewuiprefsview.h"

#include <cstdio>
#include <string>

namespace
{
int gFailures = 0;
void expect(bool ok, const std::string& what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what.c_str());
        ++gFailures;
    }
}
using Outcome = ssprefs::ReportShotTracker::Outcome;
bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }
} // namespace

int main()
{
    {
        // The page opens: the shot is wanted (capturing), then taken (generation 1), then resident.
        ssprefs::ReportShotTracker t;
        expect(t.observe(0, 0.0), "first poll observes the generation");
        expect(!t.ask(false), "no texture: nothing to ask for");
        expect(t.settle(true, true, false, false, 0.0) == Outcome::Pending, "capturing: pending");
        expect(t.observe(1, 0.5), "the capture: a new generation");
        expect(t.ask(true), "a texture not on the GPU yet is asked for");
        expect(t.settle(true, false, true, false, 0.5) == Outcome::Pending, "not resident yet: pending");
        expect(t.settle(true, false, true, false, 1.0) == Outcome::Pending, "still pending (polled again)");
        expect(t.settle(true, false, true, true, 1.25) == Outcome::Shown, "resident: shown");
        expect(t.settle(true, false, true, true, 1.5) == Outcome::Pending, "shown is reported once");
        expect(t.ask(true), "a shown picture is still asked for (its lease)");
        expect(!t.observe(1, 2.0), "same generation: not new");
        // Retake: queued to idle (capturing, old picture still shown), then a new generation.
        expect(t.settle(true, true, true, true, 3.0) == Outcome::Pending, "retake queued: the old picture stays");
        expect(t.observe(2, 3.1), "retake: a new generation");
        expect(t.outcome == Outcome::Pending && t.since == 3.1, "the new shot has its own clock");
        expect(t.settle(true, false, true, false, 3.2) == Outcome::Pending, "new picture pending");
        expect(t.settle(true, false, true, true, 3.6) == Outcome::Shown, "new picture shown (reported again)");
    }
    {
        // Never resident: given up after kGiveUp seconds, once; then no more asks.
        ssprefs::ReportShotTracker t;
        t.observe(4, 10.0);
        expect(t.settle(true, false, true, false, 10.0) == Outcome::Pending, "the wait starts");
        expect(t.settle(true, false, true, false, 10.0 + ssprefs::ReportShotTracker::kGiveUp - 0.1) == Outcome::Pending, "before the limit: pending");
        expect(t.settle(true, false, true, false, 10.0 + ssprefs::ReportShotTracker::kGiveUp) == Outcome::GaveUp, "at the limit: given up");
        expect(t.settle(true, false, true, false, 30.0) == Outcome::Pending, "given up is reported once");
        expect(!t.ask(true), "given up: the atlas is no longer asked");
        expect(t.observe(5, 31.0) && t.ask(true), "a new shot (Retake) asks again");
    }
    {
        // Shown, then released (another tab for a while) or refused for a moment: a new wait with its
        // own clock, never an instant give-up measured from the shot.
        ssprefs::ReportShotTracker t;
        t.observe(1, 0.0);
        t.settle(true, false, true, false, 0.0);
        expect(t.settle(true, false, true, true, 0.5) == Outcome::Shown, "shown");
        expect(t.settle(true, false, true, false, 40.0) == Outcome::Pending, "released 40 s later: waiting again, not given up");
        expect(t.ask(true), "and still asked for");
        expect(t.settle(true, false, true, false, 40.0 + ssprefs::ReportShotTracker::kGiveUp - 0.1) == Outcome::Pending, "its own clock");
        expect(t.settle(true, false, true, true, 41.0 + ssprefs::ReportShotTracker::kGiveUp - 0.5) == Outcome::Shown, "shown again");
        // Attach off (no texture asked), then on again much later: waits from then.
        expect(t.settle(false, false, false, false, 80.0) == Outcome::Pending, "detached");
        expect(t.settle(true, false, true, false, 120.0) == Outcome::Pending && t.ask(true), "attached again: waiting, not given up");
    }
    {
        // The capture failed: no texture, not capturing.
        ssprefs::ReportShotTracker t;
        t.observe(7, 0.0);
        expect(t.settle(true, false, false, false, 0.1) == Outcome::None, "no picture captured: none");
        expect(t.settle(true, false, false, false, 0.4) == Outcome::Pending, "none is reported once");
        // Not attached: nothing is decided or reported.
        ssprefs::ReportShotTracker u;
        u.observe(1, 0.0);
        expect(u.settle(false, false, false, false, 20.0) == Outcome::Pending && u.outcome == Outcome::Pending, "not attached: nothing reported");
    }
    {
        ssprefs::Filter report; report.area = "Report a problem"; report.tab = "Report a problem";
        ssprefs::Filter followup = report; followup.tab = "My reports and follow-up";
        ssprefs::Filter payload = report; payload.tab = "Payload preview";
        ssprefs::Filter usage = report; usage.tab = "Usage statistics";
        ssprefs::Filter graphics; graphics.area = "Graphics"; graphics.tab = "Report a problem";
        ssprefs::ReportShot shot; shot.attach = true; shot.source = "llext:viewer/7-abc/3";
        const std::string card = ssprefs::screenshotPreview(report, shot);
        expect(has(card, "class=\"scard report-shot\"") && has(card, "id=\"reportShotFrame\"") && has(card, "<img class=\"report-shot-image\" src=\"llext:viewer/7-abc/3\""), "a resident picture is shown in the frame");
        expect(!ssprefs::screenshotPreview(followup, shot).empty(), "the follow-up tab (its send carries the screenshot) shows it");
        expect(ssprefs::screenshotPreview(payload, shot).empty() && ssprefs::screenshotPreview(usage, shot).empty(), "tabs without a screenshot send do not");
        expect(ssprefs::screenshotPreview(graphics, shot).empty(), "other areas do not");
        ssprefs::ReportShot off = shot; off.attach = false;
        expect(ssprefs::screenshotPreview(report, off).empty(), "not attached: no card (the note says so)");
        ssprefs::ReportShot waiting; waiting.attach = true; waiting.waiting = true;
        const std::string w = ssprefs::screenshotPreview(report, waiting);
        expect(has(w, "id=\"reportShotFrame\"") && has(w, "Taking the screenshot") && !has(w, "<img"), "waiting: the frame says so, no image");
        ssprefs::ReportShot gaveUp; gaveUp.attach = true; gaveUp.problem = "The preview could not be shown <GPU>.";
        expect(has(ssprefs::screenshotFrame(gaveUp), "The preview could not be shown &lt;GPU&gt;."), "given up: the reason, escaped");
        expect(waiting != shot && shot == shot, "a change of what is shown is a change");
        ssprefs::ReportShot escaped; escaped.attach = true; escaped.source = "a\"b";
        expect(has(ssprefs::screenshotFrame(escaped), "src=\"a&quot;b\""), "the source is escaped");
    }
    {
        // Notes: an output text left empty by its window is no line; one never read keeps its label.
        ssprefs::Placement p{};
        p.file = "floater_report_bug.xml"; p.name = "status_text"; p.kind = "text"; p.label = "Status text";
        p.binding = ""; p.scope = "action"; p.area = "Report a problem"; p.tab = "Report a problem"; p.owner = "report_bug";
        p.ancestors = ""; p.tooltip = ""; p.restart = ""; p.group = "Report a problem"; p.feature = ""; p.actionOwner = "";
        ssprefs::State empty; empty.available = true; empty.visible = true; empty.value = "";
        expect(has(ssprefs::row(3, p, empty, false), "display: none;") && !has(ssprefs::row(3, p, empty, false), "Status text"), "an empty output text is hidden, not its label");
        ssprefs::State said = empty; said.value = "Sent. Thank you.";
        expect(has(ssprefs::row(3, p, said, false), "class=\"snote\">Sent. Thank you."), "a status text shows its text");
        ssprefs::State unread;
        expect(has(ssprefs::row(3, p, unread, false), "Status text"), "a text not read yet keeps its label");
    }
    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("report preview tests pass\n");
    return 0;
}
