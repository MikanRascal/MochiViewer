// Serial, dependency-free CPU checks of production history, charts and routing.
#include "ssnewuimetricsview.h"
#include "ssnewuisettingsroutes.h"
#include <cassert>
#include <iostream>
#include <set>
using namespace ssmetrics;
int main()
{
    Series ring;
    ring.append({1, 9, Validity::Valid, 5}); ring.append({1, 999, Validity::Valid, 5});
    assert(ring.samples.size() == 1 && ring.samples.back().value == 9);
    ring.append({2, 0, Validity::Missing, 6}); ring.append({3, 0, Validity::Valid, 7});
    auto bins = reduce(ring.samples, 1, 4, 3);
    assert(bins[0].valid && bins[0].high == 9 && !bins[1].valid && bins[2].valid && bins[2].last == 0);
    ring.append({4, std::numeric_limits<double>::infinity(), Validity::Valid, 8});
    assert(ring.samples.back().validity == Validity::Missing);
    ring.append({.5, 3, Validity::Valid, 1}); assert(ring.samples.size() == 1); // generation reset
    for (int i = 0; i < 10000; ++i) ring.append({double(i), double(i%41), Validity::Valid, uint64_t(i)});
    assert(ring.samples.size() <= Series::kCapacity && ring.samples.back().at - ring.samples.front().at <= 300);
    Series spike;
    for (int i = 0; i < 1000; ++i) spike.append({i*.01, i == 255 ? 999. : i == 250 ? 0. : 3., Validity::Valid, uint64_t(i)});
    bins = reduce(spike.samples, 0, 10, 10);
    assert(bins[2].low == 0 && bins[2].high == 999); // narrow hitch survives downsampling
    assert(quantile({1,2,3,4,100}, .95) == 100 && std::isnan(quantile({}, .99)));
    const auto frozen = spike;
    spike.append({10, 888, Validity::Valid, 1001}); assert(frozen.samples.back().at != spike.samples.back().at);
    const auto markup = plot(frozen, 10, 60, "ms", 80);
    assert(markup.find("metric-cursor") != std::string::npos && markup.find("nan") == std::string::npos);
    assert(plot(Series{}, 10, 10, "ms").find("metric-dot") == std::string::npos); // no invented warmup trace
    Demand demand;
    assert(demand.renew("vram", 0) && demand.renew("vram", 2.5)); // monitor independently renews after Settings closes
    assert(demand.alive("vram", 5) && !demand.alive("vram", 6));
    for (size_t i = 0; i < Demand::kLimit - 1; ++i) assert(demand.renew(std::to_string(i), 0));
    assert(!demand.renew("overflow", 0) && demand.renew("vram", 7));
    std::set<std::string> ids;
    for (const auto& d : kGpuDefinitions) { assert(*d.name && *d.definition && *d.role); ids.insert(d.id); }
    assert(ids.size() == 535);   // (#1713 A7: + c_ / g_gi_layer_trace, _cam, _cammat, _setup; + c_miss_sky)
    std::set<std::string> traceIds; bool meanFrame = false, medianFrame = false;
    for (const auto& trace : kTraceDefinitions)
    {
        assert(traceIds.insert(std::string(trace.owner) + ":" + trace.name).second);
        if (std::string(trace.name) == "frame_mean") meanFrame = std::string(trace.mode) == "mean" && trace.periods == 20;
        if (std::string(trace.name) == "frame_median") medianFrame = std::string(trace.mode) == "median" && trace.periods == 20;
    }
    assert(meanFrame && medianFrame); // one producer can have distinct aggregation views

    auto tree = gpuTree([](const std::string&) { return Reading{}; }, "", "c_alpha");
    assert(tree.find("Graphics Missing") != std::string::npos && tree.find("Async Missing") != std::string::npos);
    assert(tree.find("0.00 ms") == std::string::npos && tree.find("no group sums") != std::string::npos);
    auto full = gpuTree([](const std::string&) { return Reading{}; }, "", "_");
    size_t count = 0, at = 0;
    while ((at = full.find("class=\"gpu-row\"", at)) != std::string::npos) { ++count; ++at; }
    assert(count <= 64); // DOM bounded even when hundreds of IDs match
    for (const char* legacy : {"preferences","settings","prefs_graphics_advanced","prefs_view_advanced","prefs_proxy","performance","stats","scene_load_stats","lagmeter","sl_about","settings_debug","report_bug","sl_telemetry"}) assert(ssprefs::settingsDestination(legacy));
    assert(!ssprefs::settingsDestination("about_land")); // unrelated world editor stays separate
    ssprefs::State list; list.available=list.enabled=true; list.choices.push_back({"example",true,true,192}); list.choiceFirst=192; list.choiceCount=500;
    ssprefs::Placement placement={"fixture","list","scroll_list","List","","action","Debug settings","Internal settings","settings_debug","","","","list",false,0};
    auto row=ssprefs::row(0,placement,list,false);
    assert(row.find("value=\"192\"") != std::string::npos && row.find("listPage(0, 1)") != std::string::npos);
    std::cout << "Metrics CPU: bounded histories/demand, gaps/zero/partial, extrema, frozen display, 524 GPU IDs, paged original tokens and 13 routes PASS\n";
}
