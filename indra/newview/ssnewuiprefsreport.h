// Report a problem: the screenshot attachment preview of the native Settings page (ssnewuiprefs.cpp)
// and the decision when the page polls for it (ssnewuiprefsadapter.cpp, SSNewUIPrefsSession::screenshot).
// std-only: shared with the inert lab fixtures (scripts/ui/settings_logs_fixtures.py) and the
// newui-prefs-report check (scripts/check/test_newui_prefs_report.cpp).
#pragma once
#include "ssnewuiprefsmodel.h"
#include <string>
namespace ssprefs
{
// What the preview shows. The page re-renders when this changes (and only then).
struct ReportShot
{
    bool attach = false;    // "Attach a screenshot" is on, in world
    bool waiting = false;   // being taken, or taken and its picture not on the GPU yet
    std::string source;     // the resident picture's RmlUi source; empty until then
    std::string problem;    // no picture will show, and why (given up / capture failed)
    bool operator==(const ReportShot& o) const
    {
        return attach == o.attach && waiting == o.waiting && source == o.source && problem == o.problem;
    }
    bool operator!=(const ReportShot& o) const { return !(*this == o); }
};

// The tabs whose sends carry the screenshot (the report, and a follow-up to one).
inline bool showsReportShot(const Filter& filter)
{
    return filter.area == "Report a problem" && (filter.tab == "Report a problem" || filter.tab == "My reports and follow-up");
}

// One shot's way to the preview, polled by the page (4 Hz while those tabs are shown) so a picture
// that reaches the GPU after the page was built still appears: the atlas binds a waiting picture only
// while it is asked for (ssrmluiwaiting.h, 3 s), and releases a shown one not asked for in 30 s.
struct ReportShotTracker
{
    static constexpr double kGiveUp = 10.0;   // seconds from the capture to a resident picture
    enum class Outcome { Pending, Shown, GaveUp, None };
    unsigned generation = 0;   // the floater's shot generation this outcome is for
    bool known = false;
    double since = 0.0;        // when this generation was first seen, then when its current wait began
    bool waiting = false;      // a texture is there, not on the GPU yet (the give-up clock runs)
    Outcome outcome = Outcome::Pending;

    // A new shot (Retake, the interface box, a new capture after the attach box): its own clock.
    // True when the generation changed.
    bool observe(unsigned shotGeneration, double now)
    {
        if (known && shotGeneration == generation) return false;
        known = true; generation = shotGeneration; since = now; waiting = false; outcome = Outcome::Pending;
        return true;
    }
    // Ask the atlas for the picture this poll? Not once given up (that stops its every-frame bind).
    bool ask(bool hasTexture) const { return hasTexture && outcome != Outcome::GaveUp; }
    // The poll's result. Returns the outcome reached on THIS poll (Pending when nothing new: the caller
    // logs only transitions, once per shot).
    Outcome settle(bool attach, bool capturing, bool hasTexture, bool resident, double now)
    {
        if (outcome == Outcome::GaveUp || outcome == Outcome::None) return Outcome::Pending;
        if (resident)
        {
            waiting = false;
            if (outcome == Outcome::Shown) return Outcome::Pending;
            outcome = Outcome::Shown; return outcome;
        }
        if (!attach || capturing) { waiting = false; if (outcome != Outcome::Shown) outcome = Outcome::Pending; return Outcome::Pending; }
        if (!hasTexture) { waiting = false; outcome = Outcome::None; return outcome; }   // the capture failed (or not in world)
        // Each wait has its own clock: a shown picture released (not asked for while another tab was
        // shown) or refused by the interface for a moment waits again, from now -- not from the shot.
        if (!waiting) { waiting = true; since = now; }
        if (outcome == Outcome::Shown) outcome = Outcome::Pending;
        if (now - since >= kGiveUp) { waiting = false; outcome = Outcome::GaveUp; return outcome; }
        return Outcome::Pending;
    }
};

// The preview card. Shown only where a send carries the screenshot, and only while it is attached
// (otherwise the attach row's note says "No screenshot will be sent."). A fixed 320 x 180 dp frame,
// so the rows below do not move when the picture arrives.
// The frame's content: the picture, or what it is waiting for / why there is none. The page also sets
// it in place (#reportShotFrame) when the rows are not rebuilt because a report field is being typed in.
inline std::string screenshotFrame(const ReportShot& shot)
{
    if (!shot.source.empty())
        return "<img class=\"report-shot-image\" src=\"" + escape(shot.source) + "\"/>";
    return "<div class=\"caption report-shot-state\">" +
           escape(!shot.problem.empty() ? shot.problem : shot.waiting ? "Taking the screenshot…" : "No screenshot yet") + "</div>";
}
inline std::string screenshotPreview(const Filter& filter, const ReportShot& shot)
{
    if (!showsReportShot(filter) || !shot.attach) return "";
    // The tab's card style (.scard, its title in .shead), over the tab's cards.
    return "<div class=\"scard report-shot\" id=\"reportShot\"><div class=\"shead\">Screenshot attachment</div>"
           "<div class=\"report-shot-frame\" id=\"reportShotFrame\">" + screenshotFrame(shot) + "</div></div>";
}
} // namespace ssprefs
