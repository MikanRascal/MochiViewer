#pragma once
#include "ssnewuimetricsmodel.h"
#include "ssnewuimetricscatalog.h"
#include "ssnewuiprefsview.h"
#include <set>
namespace ssmetrics {
inline std::string toolbar(int selectedRange, bool paused, bool compact = false)
{
    std::string out = "<div class=\"metric-toolbar\">";
    for (int range : {10, 60, 300}) out += ssprefs::button(std::to_string(range) + " s", "metricRange(" + std::to_string(range) + ")", true, range == selectedRange ? "on" : "");
    out += ssprefs::button(paused ? "Resume" : "Pause display", "metricPause()");
    if (!compact) out += ssprefs::button("Pop out chart", "metricPop(false)");
    out += "</div>";
    return out;
}
inline std::string picker(const std::vector<const Definition*>& choices, size_t first, const std::string& selected)
{
    using ssprefs::escape; using ssprefs::button;
    std::string out = "<div class=\"metric-toolbar\"><select class=\"field pref-choice\" data-event-change=\"metricSelect(ev.value)\">";
    if (choices.empty()) out += "<option>No signals match</option>";
    for (size_t i = first; i < std::min(first + 64, choices.size()); ++i)
    {
        const auto& d = *choices[i];
        out += "<option value=\"" + escape(d.id) + "\"" + (selected == d.id ? " selected=\"selected\"" : "") + ">" + escape(d.label + " · " + d.unit + " · " + d.id) + "</option>";
    }
    return out + "</select>" + button("Earlier signals", "metricChoices(-1)", first > 0) + button("More signals", "metricChoices(1)", first + 64 < choices.size()) + "</div>";
}
inline std::string card(const Definition* definition, const std::string& id, const Reading& reading,
                        const Series& history, double end, int range, int cursor)
{
    using ssprefs::escape;
    std::string out = "<h2 class=\"pref-group\">" + escape(definition ? definition->label : id) + "</h2><div class=\"metric-reading\">" + (displayable(reading.sample.validity) ? number(reading.sample.value) : "—") + " <span class=\"caption\">" + escape(definition ? definition->unit : "") + " · " + validityName(reading.sample.validity) + "</span></div>";
    if (id == "frame")
    {
        std::vector<double> frames;
        for (const auto& sample : history.samples) if (sample.at >= end - range && sample.at <= end && sample.validity == Validity::Valid) frames.push_back(sample.value);
        out += "<div class=\"metric-toolbar caption\"><span>Retained wall frames: " + std::to_string(frames.size()) + " · p50 " + number(quantile(frames,.50)) + " ms · p95 " + number(quantile(frames,.95)) + " ms · p99 " + number(quantile(frames,.99)) + " ms</span></div>";
    }
    out += plot(history, end, range, definition ? definition->unit : "", cursor);
    if (cursor >= 0)
    {
        const double at = plotBegin(history, end, range) + (cursor + .5) * range / 160.; const Sample* closest = nullptr;
        for (const auto& sample : history.samples) if (sample.at >= end - range && sample.at <= end && (!closest || std::abs(sample.at - at) < std::abs(closest->at - at))) closest = &sample;
        if (closest && std::abs(closest->at - at) > std::max(.3, double(range) / 160.)) closest = nullptr;
        out += "<div class=\"caption\">Crosshair · " + (closest ? number(closest->at - end, 2) + " s · " + validityName(closest->validity) + " · " + (displayable(closest->validity) ? number(closest->value) : "—") : "No sample") + " · Left/Right/Home/End</div>";
    }
    out += "<div class=\"metric-definition\"><div>" + escape(definition ? definition->description : "No numeric producer") + "</div><div class=\"caption\">Source: " + escape(definition ? definition->source : "unavailable") + " · " + escape(reading.note) + "</div><div class=\"caption\">";
    if (reading.sourceAge >= 0) out += "Source age " + number(reading.sourceAge) + " s · "; else out += "Source age unavailable · ";
    out += "Retained " + number(history.samples.empty() ? 0 : std::max(0., history.samples.back().at - history.samples.front().at), 1) + " s · " + std::to_string(history.samples.size()) + " observations · min/max preserved · no percentiles of EMAs</div></div>";
    return out;
}
template<class Read>
std::string gpuTree(Read read, const std::string& expanded, const std::string& query, size_t first = 0)
{
    using ssprefs::escape; using ssprefs::button;
    std::string out = "<h2 class=\"pref-group\">GPU passes tree</h2><div class=\"metric-toolbar\">" + button("Pop out tree", "metricPop(true)") + "<span class=\"caption\">524 source IDs · taxonomy, not measured nesting. Graphics and async overlap; no group sums or self time.</span></div>";
    std::set<std::string> groups;
    for (const auto& gpu : kGpuDefinitions) groups.insert(gpu.group);
    size_t position = 0;
    for (const auto& group : groups)
    {
        bool heading = false;
        for (size_t i = 0; i < std::size(kGpuDefinitions); ++i)
        {
            const auto& gpu = kGpuDefinitions[i]; if (group != gpu.group) continue;
            if (!query.empty() && ssprefs::fold(std::string(gpu.id) + " " + gpu.name + " " + gpu.group).find(ssprefs::fold(query)) == std::string::npos) continue;
            if (!heading) { out += "<div class=\"gpu-group\">" + button(std::string(expanded == group ? "− " : "+ ") + group, "gpuGroup(" + std::to_string(i) + ")") + "</div>"; heading = true; }
            if (expanded != group && query.empty()) continue;
            if (position++ < first || position > first + 64) continue;
            out += "<div class=\"gpu-row\"><div class=\"gpu-name\">" + escape(gpu.name) + "<div class=\"caption\">" + escape(std::string(gpu.id) + " · " + gpu.role) + "</div></div>";
            for (bool async : {false, true})
            {
                const auto value = read(std::string(async ? "gpu:a:" : "gpu:g:") + gpu.id);
                const std::string label = std::string(async ? "Async " : "Graphics ") + (displayable(value.sample.validity) ? number(value.sample.value) + " ms EMA · " + validityName(value.sample.validity) : validityName(value.sample.validity));
                out += button(label, "gpuSignal(" + std::to_string(i) + ", " + (async ? "true" : "false") + ")");
            }
            out += "</div>";
        }
    }
    out += "<div class=\"metric-toolbar\">" + button("Earlier passes", "gpuPage(-1)", first > 0) + button("More passes", "gpuPage(1)", first + 64 < position) + "<span class=\"caption\">" + std::to_string(position) + " matching passes · at most 64 rows per page</span></div>";
    return out;
}
}
