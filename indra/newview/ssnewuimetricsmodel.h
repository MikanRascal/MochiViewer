// Numeric history and chart reduction shared by native Settings and serial CPU fixtures.
#pragma once
#include "ssnewuiprefsmodel.h"
#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <sstream>
#include <iomanip>
#include <map>
namespace ssmetrics
{
enum class Validity { Valid, Pending, Missing, Stale, Partial, Unavailable };
inline const char* validityName(Validity state)
{
    switch (state) {
    case Validity::Valid: return "Valid"; case Validity::Pending: return "Pending";
    case Validity::Missing: return "Missing"; case Validity::Stale: return "Stale";
    case Validity::Partial: return "Partial"; default: return "Unavailable";
    }
}
struct Sample { double at = 0, value = 0; Validity validity = Validity::Missing; uint64_t sequence = 0; };
inline bool displayable(Validity state) { return state == Validity::Valid || state == Validity::Partial; }
struct Demand
{
    static constexpr size_t kLimit = 96;
    std::map<std::string, double> clients;
    bool renew(const std::string& signal, double now)
    {
        if (clients.size() >= kLimit && !clients.count(signal)) return false;
        clients[signal] = now; return true;
    }
    bool alive(const std::string& signal, double now) const
    {
        const auto found = clients.find(signal); return found != clients.end() && now - found->second <= 3.;
    }
};
struct Series
{
    static constexpr size_t kCapacity = 32768;
    std::deque<Sample> samples;
    void append(Sample sample)
    {
        if (!std::isfinite(sample.at)) return;
        if (!std::isfinite(sample.value)) sample.validity = Validity::Missing;
        if (!samples.empty() && sample.at < samples.back().at) samples.clear(); // producer generation/clock reset
        if (!samples.empty() && sample.at == samples.back().at) return; // never duplicate a held gauge/frame
        samples.push_back(sample);
        while (samples.size() > kCapacity || (!samples.empty() && sample.at - samples.front().at > 300.)) samples.pop_front();
    }
};
struct Bucket { double at = 0, low = 0, high = 0, last = 0; bool valid = false; };
// A gap occupies its own bucket and splits an interval: absent data never becomes a zero.
inline std::vector<Bucket> reduce(const std::deque<Sample>& input, double begin, double end, size_t pixels)
{
    std::vector<Bucket> bins(pixels);
    if (!pixels || end <= begin) return bins;
    for (const auto& p : input)
    {
        if (p.at < begin || p.at > end) continue;
        const size_t i = std::min(pixels - 1, size_t((p.at - begin) / (end - begin) * pixels));
        auto& b = bins[i];
        if (p.validity != Validity::Valid && p.validity != Validity::Partial) continue;
        if (!b.valid) { b.low = b.high = p.value; b.valid = true; }
        else { b.low = std::min(b.low, p.value); b.high = std::max(b.high, p.value); }
        b.at = p.at; b.last = p.value;
    }
    return bins;
}
inline double quantile(std::vector<double> values, double probability)
{
    if (values.empty()) return std::numeric_limits<double>::quiet_NaN();
    std::sort(values.begin(), values.end());
    return values[size_t(std::ceil(std::clamp(probability, 0., 1.) * (values.size() - 1)))];
}
inline std::string number(double value, int precision = 2)
{
    if (!std::isfinite(value)) return "—";
    std::ostringstream out; out << std::fixed << std::setprecision(precision) << value; return out.str();
}
struct Definition { std::string id, label, page, unit, description, source; };
struct Reading { Sample sample; double sourceAge = -1; std::string note; };
// Left edge of a chart window: the first retained sample until `seconds` are retained (the
// chart fills left to right), then end - seconds (it scrolls).
inline double plotBegin(const Series& series, double end, int seconds)
{
    for (const auto& p : series.samples)
        if (p.at <= end && displayable(p.validity))
            return std::clamp(p.at, end - seconds, end);
    return end - seconds;
}
inline std::string plot(const Series& series, double end, int seconds, const std::string& unit, int cursor = -1)
{
    const double begin = plotBegin(series, end, seconds);
    const auto bins = reduce(series.samples, begin, begin + seconds, 160);
    double ceiling = 0;
    for (const auto& b : bins) if (b.valid) ceiling = std::max(ceiling, b.high);
    ceiling = ceiling > 0 ? ceiling * 1.12 : 1;
    std::string result = "<div class=\"metric-axis caption\">" + number(ceiling) + " " + ssprefs::escape(unit) + "</div>";
    result += "<div id=\"metricPlot\" tabindex=\"0\" class=\"metric-plot\" data-event-mousemove=\"metricHover()\">";
    for (int i = 1; i < 4; ++i) result += "<div class=\"metric-grid\" style=\"top:" + std::to_string(i * 25) + "%;\"></div>";
    for (size_t i = 0; i < bins.size(); ++i)
    {
        const auto& b = bins[i]; if (!b.valid) continue;
        const double top = std::clamp(100. - b.high / ceiling * 100., 0., 100.);
        const double bottom = std::clamp(100. - b.low / ceiling * 100., 0., 100.);
        result += "<div class=\"metric-extent\" style=\"left:" + number(i * 100. / bins.size(), 3) + "%;top:" + number(top,3) + "%;height:" + number(std::max(.5,bottom-top),3) + "%;\"></div>";
        result += "<div class=\"metric-dot\" style=\"left:" + number(i * 100. / bins.size(),3) + "%;top:" + number(100.-b.last/ceiling*100.,3) + "%;\"></div>";
    }
    if (cursor >= 0) result += "<div class=\"metric-cursor\" style=\"left:" + number(std::clamp(cursor,0,159)*100./160.,3) + "%;\"></div>";
    const bool full = end - begin >= seconds - 1e-6;
    result += "</div><div class=\"metric-time caption\"><span>−" + std::to_string(int(std::lround(end - begin))) + " s</span><span>0 "
        + ssprefs::escape(unit) + " · gaps are missing data</span><span>" + (full ? "Now" : "Now at " + number((end - begin) * 100. / seconds, 0) + "% · filling") + "</span></div>";
    return result;
}
inline const char* kPages[] = {"Overview", "Frame pacing", "GPU passes", "CPU", "Memory & VRAM", "Network", "Streaming / loading", "Simulator", "Graphics quick settings", "Auto tuning", "Nearby avatars", "Avatar complexity", "HUDs", "Capture", "Lag diagnostics"};
inline std::string tracePage(const std::string& group, const std::string& stat)
{
    if (group.find("/ sim") != std::string::npos) return "Simulator";
    if (group.find("network") != std::string::npos) return "Network";
    if (group.find("texture") != std::string::npos || group.find("Streaming") != std::string::npos) return "Streaming / loading";
    if (stat.find("mem") != std::string::npos || stat.find("Mem") != std::string::npos) return "Memory & VRAM";
    if (group.find("basic") != std::string::npos) return "Frame pacing";
    return "CPU";
}
} // namespace ssmetrics
