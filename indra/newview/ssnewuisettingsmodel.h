// Settings round 3: indexed selection and retained charts, shared with small CPU fixtures.
#pragma once
#include "ssnewuimetricscatalog.h"
#include "ssnewuimetricsmodel.h"
#include "ssnewuiprefsview.h"
#include "ssnewuiholds.h"
#include <algorithm>
#include <limits>
#include <set>
#include <string_view>
#include <tuple>
#include <unordered_map>
namespace sssettings
{
struct DebugKey
{
    std::string name, comment, scope, type, index;
    size_t token = 0;
    bool changed = false, hidden = false;
};
struct DebugIndex
{
    std::vector<DebugKey> keys;
    std::vector<size_t> matches;
    std::string query, scope = "all";
    bool nondefault = false;
    size_t pageSize = 24;
    size_t selected = 0, first = 0;
    static constexpr size_t visible = 24;
    void filter()
    {
        const size_t previous = matches.empty() ? size_t(-1) : matches[std::min(selected, matches.size() - 1)];
        matches.clear();
        const std::string needle = ssprefs::fold(query);
        for (size_t i = 0; i < keys.size(); ++i)
            if (!keys[i].hidden && (scope == "all" || scope == keys[i].scope) && (!nondefault || keys[i].changed)
                && (needle.empty() || keys[i].index.find(needle) != std::string::npos))
                matches.push_back(i);
        auto found = std::find(matches.begin(), matches.end(), previous);
        selected = found == matches.end() ? 0 : size_t(found - matches.begin());
        first = 0;
        reveal();
    }
    void reveal()
    {
        if (selected < first)
            first = selected;
        if (selected >= first + pageSize)
            first = selected - pageSize + 1;
    }
    void move(int delta)
    {
        if (matches.empty())
            return;
        selected = size_t(std::clamp(int(selected) + delta, 0, int(matches.size()) - 1));
        reveal();
    }
};
inline std::string aboutCard(
    const std::string& id, const std::string& title, const std::string& value, const std::string& commands = "")
{
    const auto text = ssprefs::escape(value);
    return "<div class=\"settings-card about-card\"><div class=\"settings-card-head\"><h2>" + ssprefs::escape(title)
        + "</h2>" + commands + "</div><div class=\"about-copy\"><div class=\"about-measure\" id=\"about-measure-"+id+"\" aria-hidden=\"true\">"
        + text + "\n</div><textarea id=\"" + id + "\" class=\"about-text\" readonly=\"readonly\" value=\"" + text
        + "\"></textarea></div></div>";
}
// ---- Performance graphs -------------------------------------------------------------
// One card per family, at most two labelled readings with their own colour. Values are
// stored in the family's base unit: ms, GiB ("GB", binary like the rest of the viewer)
// or KB/s (LLTrace kilobytes per second).
enum class Unit { Ms, Gib, KbPerSec };
struct Family
{
    const char *id, *title, *first, *second;
    const char *firstName, *secondName;     // header prefixes ("RAM", "Down"); empty: value only
    const char *firstLabel, *secondLabel;   // legend
    const char *secondClass;                // colour of the second reading ("wait", "vram", "up")
    Unit unit;
    double floor;                           // smallest axis ceiling (base unit)
    bool spikes;                            // per-frame samples: mark spike frames
};
inline constexpr Family families[] = {
    { "frame", "Frame time", "frame", "", "", "", "Frame time, 0.75 s average", "", "", Unit::Ms, 4, true },
    { "cpu", "CPU · main thread", "cpu", "wait", "Work", "Waits", "Main-thread work", "Waiting (GPU, pacing, fences)",
        "wait", Unit::Ms, 2, false },
    { "gpu", "GPU · graphics queue", "gpu", "", "Graphics", "", "Graphics queue span", "", "", Unit::Ms, 2, false },
    { "network", "Network · UDP", "net:in", "net:out", "Down", "Up", "Down", "Up", "up", Unit::KbPerSec, 8, false },
    { "memory", "Memory", "rss", "vram", "RAM", "VRAM", "RAM · process", "VRAM · device", "vram", Unit::Gib, 1, false } };

inline std::string trimmed(double value, int precision)
{
    std::string text = ssmetrics::number(value, precision);
    if (text.find('.') != std::string::npos)
    {
        while (!text.empty() && text.back() == '0')
            text.pop_back();
        if (!text.empty() && text.back() == '.')
            text.pop_back();
    }
    return text;
}
// A reading in its unit, scaled for people: "12.4 ms", "830 MB", "6.2 GB", "2.1 MB/s".
inline std::string format(Unit unit, double value, bool axis = false)
{
    if (!std::isfinite(value))
        return "—";
    const auto digits = [axis](double v, int normal) { return axis ? trimmed(v, normal) : ssmetrics::number(v, normal); };
    switch (unit)
    {
    case Unit::Ms:
        return digits(value, value < 1 ? 2 : 1) + " ms";
    case Unit::Gib:
        if (value < 1)
            return digits(value * 1024., 0) + " MB";
        return digits(value, value < 100 ? 1 : 0) + " GB";
    case Unit::KbPerSec:
    default:
        if (value >= 1000)
            return digits(value / 1000., 1) + " MB/s";
        return digits(value, value < 10 ? 1 : 0) + " KB/s";
    }
}
inline std::string bytesText(double bytes)
{
    return format(Unit::Gib, bytes / (1024. * 1024. * 1024.));
}

// Axis ceilings snap to these steps (times a power of ten): the axis label and the line's
// vertical scale only change when the data leaves the band, never every sample.
inline double niceCeiling(double value)
{
    if (!(value > 0) || !std::isfinite(value))
        return 1;
    const double decade = std::pow(10., std::floor(std::log10(value)));
    for (double step : { 1., 1.5, 2., 2.5, 3., 4., 5., 6., 8., 10. })
        if (value <= step * decade * (1 + 1e-9))
            return step * decade;
    return 10 * decade;
}
// Grows at once (to the next step that holds the plotted averages with 15% headroom);
// shrinks only after the averages have stayed under 70% of it for 5 s. Spike frames are
// not part of `top` (they are marked, clipped at the top), so one hitch never rescales.
struct Scale
{
    double ceiling = 0, lowSince = -1;
    void update(double top, double floor, double now)
    {
        const double wanted = niceCeiling(std::max(floor, top * 1.15));
        if (ceiling <= 0 || wanted > ceiling)
        {
            ceiling = wanted;
            lowSince = -1;
            return;
        }
        if (top * 1.15 >= ceiling * .7)
        {
            lowSince = -1;
            return;
        }
        if (lowSince < 0)
            lowSince = now;
        else if (now - lowSince >= 5)
        {
            ceiling = wanted;
            lowSince = -1;
        }
    }
};

// The time window: 60 s. While less than that is retained (just opened, just logged in)
// the first sample sits at the LEFT edge and the line grows rightward; "now" is at nowX.
// Once the window is full it scrolls with "now" at the right edge.
constexpr double graphSpan = 60;
struct Window
{
    double begin = 0, now = 0, span = graphSpan;
    double nowX = 1;   // 0..1, where "now" is across the plot
    double x(double at) const { return (at - begin) / span; }
    bool filling() const { return nowX < .999; }
};
// The oldest retained displayable sample (now when there is none).
inline double firstSampleAt(const ssmetrics::Series& series, double now)
{
    for (const auto& sample : series.samples)
        if (sample.at <= now && ssmetrics::displayable(sample.validity))
            return sample.at;
    return now;
}
inline Window window(double first, double now, double span = graphSpan)
{
    Window w;
    w.now = now;
    w.span = span;
    w.begin = std::clamp(first, now - span, now);
    w.nowX = std::clamp((now - w.begin) / span, 0., 1.);
    return w;
}
// Time-axis labels for that window: the left edge's age and where "Now" sits.
struct TimeAxis
{
    std::string left;
    double nowX = 1;
    bool showLeft = true;
};
inline TimeAxis timeAxis(const Window& w)
{
    TimeAxis axis;
    axis.nowX = w.nowX;
    axis.left = "−" + std::to_string(int(std::lround(w.now - w.begin))) + " s";
    axis.showLeft = w.nowX >= .25;   // never under the "Now" label
    return axis;
}

// Buckets on FIXED time boundaries (span / 80 = 0.75 s): a completed bucket's value never
// changes, so as time passes the line only slides left; only the newest bucket moves.
// The line is each bucket's mean; `peak` is its slowest original sample (spike marks).
constexpr size_t graphBuckets = 80;
constexpr size_t graphPoints = graphBuckets + 2;   // window + partial buckets at both edges
struct Point
{
    double x = 0, mean = 0, peak = 0, typical = 0;   // x: 0..1; typical: the 75th percentile
    size_t count = 0;
};
inline std::vector<Point> buckets(const ssmetrics::Series& series, const Window& w)
{
    std::vector<Point> out;
    const double width = w.span / graphBuckets;
    const double firstIndex = std::floor(w.begin / width), lastIndex = std::floor(w.now / width);
    const size_t count = size_t(std::max(0., std::min(lastIndex - firstIndex + 1, double(graphPoints))));
    out.resize(count);
    const double base = lastIndex - double(count) + 1;
    std::vector<double> sums(count, 0.);
    std::vector<double> newest(count, -1.);
    std::vector<std::vector<double>> values(count);
    for (auto it = series.samples.rbegin(); it != series.samples.rend(); ++it)
    {
        if (it->at > w.now)
            continue;
        if (it->at < base * width)   // whole buckets, so the left edge's one is stable too
            break;
        if (!ssmetrics::displayable(it->validity) || !std::isfinite(it->value))
            continue;
        const double index = std::floor(it->at / width) - base;
        if (index < 0 || index >= double(count))
            continue;
        auto& p = out[size_t(index)];
        sums[size_t(index)] += it->value;
        values[size_t(index)].push_back(it->value);
        p.peak = p.count ? std::max(p.peak, it->value) : it->value;
        newest[size_t(index)] = std::max(newest[size_t(index)], it->at);
        ++p.count;
    }
    for (size_t i = 0; i < count; ++i)
    {
        auto& p = out[i];
        if (p.count)
        {
            p.mean = sums[i] / double(p.count);
            auto& v = values[i];
            const size_t q = std::min(v.size() - 1, v.size() * 3 / 4);
            std::nth_element(v.begin(), v.begin() + q, v.end());
            p.typical = v[q];
        }
        // Completed buckets sit at their centre; the newest (partial) one at its latest sample.
        // The oldest bucket starts at the left edge (the first sample while filling).
        const double centre = (base + double(i) + .5) * width;
        double at = i + 1 == count ? std::min(centre, std::max(newest[i], (base + double(i)) * width)) : centre;
        if (i == 0 && count > 1)
            at = std::max(w.begin, (base + double(i)) * width);
        p.x = std::clamp(w.x(at), 0., w.nowX);
    }
    return out;
}
inline double plottedTop(const std::vector<Point>& points)
{
    double top = 0;
    for (const auto& p : points)
        if (p.count)
            top = std::max(top, p.mean);
    return top;
}
// Mean of the original samples in the last `seconds` (the header's steady reading).
inline double recentMean(const ssmetrics::Series& series, double now, double seconds = 1)
{
    double sum = 0;
    size_t n = 0;
    for (auto it = series.samples.rbegin(); it != series.samples.rend() && it->at >= now - seconds; ++it)
        if (it->at <= now && ssmetrics::displayable(it->validity) && std::isfinite(it->value))
        {
            sum += it->value;
            ++n;
        }
    return n ? sum / double(n) : std::numeric_limits<double>::quiet_NaN();
}

// A graph's line in dp (x across the plot, y down from its top) through the bucket means,
// for the <slgraph> element (ssnewuigraphelement.h) to draw as one mesh. A NaN x breaks the
// line where a bucket has no samples (absent data is never drawn as zero).
struct Vec
{
    double x = 0, y = 0;
    bool operator==(const Vec& o) const { return x == o.x && y == o.y; }
};
inline std::vector<Vec> polyline(const std::vector<Point>& points, double ceiling, float width, float height)
{
    std::vector<Vec> out;
    if (width <= 0 || height <= 0 || ceiling <= 0)
        return out;
    bool open = false;
    double lastX = -1;
    for (const auto& p : points)
    {
        if (!p.count)
        {
            if (open)
                out.push_back({ std::numeric_limits<double>::quiet_NaN(), 0 });
            open = false;
            continue;
        }
        const double x = p.x * width;
        if (open && x <= lastX)
            continue;   // (the left-edge bucket can share x 0 with its neighbour)
        out.push_back({ x, height - std::clamp(p.mean / ceiling, 0., 1.) * height });
        lastX = x;
        open = true;
    }
    return out;
}
// A spike: a bucket whose slowest frame is at least 1.5x the bucket's TYPICAL frame (its 75th
// percentile) and 4 ms over it. Not the mean and not the median: paced frame generation
// alternates short and long real intervals (e.g. 17 / 29 ms around a steady 23 ms), which put
// every bucket's slowest frame 1.5x over the mean and makes the median jump between the two
// modes; the upper quartile sits on the long mode, so only a frame well past it is a spike.
// Drawn from the average up to the slowest frame, clipped at the top of the axis.
inline bool spike(const Point& p)
{
    return p.count && p.peak >= p.typical * 1.5 && p.peak - p.typical >= 4.;
}
// Spike bars in dp: pairs {top, bottom} per spike, from the bucket mean up to its slowest
// frame, clipped at the top of the axis.
inline std::vector<Vec> spikeBars(const std::vector<Point>& points, double ceiling, float width, float height)
{
    std::vector<Vec> out;
    if (width <= 0 || height <= 0 || ceiling <= 0)
        return out;
    for (const auto& p : points)
    {
        if (!spike(p))
            continue;
        const double top = height - std::clamp(p.peak / ceiling, 0., 1.) * height;
        const double bottom = height - std::clamp(p.mean / ceiling, 0., 1.) * height;
        if (bottom - top < 1)
            continue;
        out.push_back({ p.x * width, top });
        out.push_back({ p.x * width, bottom });
    }
    return out;
}
// Header, legend and note text of a card. `read(id)` returns that signal's reading.
// first / second / extra are live values (<sllive>, no layout when they change); note is the
// card's static explanation (changes only with the state prefix).
struct FamilyText
{
    std::string first, second, extra, note;
};
// backgroundPaused: rendering is paused while another window has focus (BackgroundPauseRendering):
// the readings hold still, and every card says why.
inline constexpr const char* kBackgroundPausedState = "Paused (not focused) · ";
template <class Read>
FamilyText familyText(const Family& f, Read read, const ssmetrics::Series& firstHistory, double now,
                      bool backgroundPaused = false)
{
    FamilyText text;
    const auto value = [&](const char* id) -> double
    {
        const auto r = read(id);
        return ssmetrics::displayable(r.sample.validity) ? r.sample.value : std::numeric_limits<double>::quiet_NaN();
    };
    const auto named = [&](const char* name, double v)
    { return (*name ? std::string(name) + " " : std::string()) + format(f.unit, v); };
    const std::string id = f.id;
    const auto primary = read(f.first);
    std::string state;
    if (backgroundPaused)
        state = kBackgroundPausedState;
    else if (primary.sample.validity == ssmetrics::Validity::Stale)
        state = "Stale · ";
    else if (!ssmetrics::displayable(primary.sample.validity))
        state = "Waiting for data · ";
    if (id == "frame")
    {
        const double ms = recentMean(firstHistory, now);
        text.first = format(f.unit, ms);
        if (std::isfinite(ms) && ms > 0)
            text.first += " · " + ssmetrics::number(1000. / ms, 0) + " FPS";
        text.note = state + "Line: 0.75 s averages. Bars: spikes, frames 1.5× and 4 ms over the typical (75th percentile) frame.";
        return text;
    }
    text.first = named(f.firstName, value(f.first));
    if (*f.second)
        text.second = named(f.secondName, value(f.second));
    if (id == "cpu")
    {
        text.extra = "Present " + format(Unit::Ms, value("present")) + " · FPS cap " + format(Unit::Ms, value("sleep"));
        text.note = state + "Waits are not work. Frame ≈ work + waits + present + FPS cap.";
    }
    else if (id == "gpu")
        text.note = state + "Graphics queue only; async compute runs alongside it and is not included.";
    else if (id == "network")
    {
        const double loss = value("net:loss");
        text.extra = "Packet loss " + (std::isfinite(loss) ? ssmetrics::number(loss) + "%" : std::string("—"));
        text.note = state + "Simulator UDP only; HTTP and CDN downloads are not included.";
    }
    else if (id == "memory")
    {
        text.extra = "Budget: VRAM " + format(Unit::Gib, value("budget")) + " · system RAM free " + format(Unit::Gib, value("available"));
        text.note = state + "The budget line is the room available, not usage.";
    }
    return text;
}

inline std::string graphCard(const Family& f, bool monitor = false)
{
    const std::string id = f.id;
    std::string out = "<div class=\"settings-card family-card\" id=\"family-" + id + "\"><div class=\"settings-card-head\"><h2>"
        + f.title + "</h2>";
    if (!monitor)
        out += ssprefs::button("Pop out", "familyPop('" + id + "')");
    // Live values are <sllive> (own glyph mesh, fixed box): a new reading never re-lays out the page.
    out += "</div><div class=\"family-value\"><sllive id=\"reading-" + id + "\" class=\"value-first" + (*f.second ? " paired" : "")
        + "\"></sllive>";
    if (*f.second)
        out += "<span class=\"value-gap\">·</span><sllive id=\"reading-" + id + "-second\" class=\"value-second "
            + f.secondClass + "\"></sllive>";
    out += "</div><div class=\"caption family-legend\"><span id=\"key-" + id + "-0\" class=\"key\"></span><span>" + std::string(f.firstLabel)
        + "</span>";
    if (*f.second)
        out += "<span id=\"key-" + id + "-1\" class=\"key " + std::string(f.secondClass) + "\"></span><span>" + f.secondLabel + "</span>";
    if (f.spikes)
        out += "<span id=\"key-" + id + "-spike\" class=\"key spike-key\"></span><span>Spike</span>";
    out += "</div><div class=\"family-axis caption\"><span id=\"axis-" + id + "\">—</span></div><div class=\"family-plot\" id=\"plot-"
        + id + "\">";
    for (int i = 1; i < 4; ++i)
        out += "<div class=\"family-guide\" style=\"top:" + std::to_string(i * 25) + "%;\"></div>";
    out += "<slgraph id=\"graph-" + id + "\" class=\"family-graph\"></slgraph>";
    out += "</div><div class=\"family-time caption\"><sllive id=\"time-left-" + id + "\" class=\"time-left\"></sllive><span id=\"time-now-" + id
        + "\" class=\"family-now\">Now</span></div><sllive id=\"extra-" + id + "\" class=\"caption family-extra\"></sllive><div id=\"validity-" + id
        + "\" class=\"caption family-validity\">Waiting for data</div></div>";
    return out;
}

// ---- Memory breakdown ---------------------------------------------------------------
struct MemoryRow
{
    std::string label;
    double bytes = 0;
    int depth = 0;   // 1: a part of the row above it (never added to the totals)
};
struct MemoryList
{
    std::string heading, note;
    std::vector<MemoryRow> rows;   // descending, positive only
};
inline void finish(MemoryList& list)
{
    list.rows.erase(std::remove_if(list.rows.begin(), list.rows.end(), [](const MemoryRow& r) { return !(r.bytes >= 1048576.); }),
        list.rows.end());
    std::stable_sort(list.rows.begin(), list.rows.end(), [](const MemoryRow& a, const MemoryRow& b) { return a.bytes > b.bytes; });
}
// The renderer's VRAM categories (vkMemCatName short names) in plain words.
inline std::string vramCategoryLabel(const std::string& name)
{
    static const std::pair<const char*, const char*> names[] = { { "tex", "Textures" }, { "geom", "Mesh geometry" },
        { "scene", "Scene tables" }, { "cull", "Culling and draw lists" }, { "targets", "Render targets and history" },
        { "probes", "Reflection probes" }, { "shadow", "Shadow maps" }, { "mirror", "Mirrors" },
        { "rt-as", "Ray tracing structures" }, { "rt-aux", "Ray tracing buffers" }, { "rt-mask", "Ray-traced shadow mask" },
        { "staging", "Upload staging" }, { "readback", "GPU readback" }, { "part", "Particles" }, { "ui", "Interface" },
        { "upscale", "Upscaler" }, { "texenc", "Texture compression" }, { "rig", "Rigged avatars" },
        { "denoise", "Denoiser" } };
    for (const auto& n : names)
        if (name == n.first)
            return n.second;
    return name;
}
struct VramInput
{
    bool valid = false;
    double usage = 0, budget = 0, tracked = 0, swapchain = 0, overhead = 0;
    ssholds::Budget card;   // the grant against the card (hold-back list: why the budget is what it is)
    std::vector<std::pair<std::string, double>> categories;   // short name, device bytes
    // The largest named allocations inside a category: {category short name, object name, bytes}.
    std::vector<std::tuple<std::string, std::string, double>> details;
};
// Rows partition usage: categories + tracked remainder + swapchain + driver overhead.
inline MemoryList vramList(const VramInput& in)
{
    MemoryList list;
    if (!in.valid)
    {
        list.heading = "VRAM";
        list.note = "Waiting for the renderer's memory accounting.";
        return list;
    }
    list.heading = "VRAM " + bytesText(in.usage) + " used";
    if (in.budget > 0)
        list.heading += " · budget " + bytesText(in.budget);
    double categorised = 0;
    for (const auto& c : in.categories)
    {
        list.rows.push_back({ vramCategoryLabel(c.first), c.second });
        categorised += c.second;
    }
    list.rows.push_back({ "Swapchain", in.swapchain });
    list.rows.push_back({ "Driver and padding", in.overhead });
    list.rows.push_back({ "Pool space not yet used", in.tracked - categorised });
    list.note = "Device memory by owner; the top-level rows add up to the used total. Indented rows are the "
                "largest allocations inside the row above.";
    finish(list);
    // Parts under their parent, then the parent's remainder: the parent's total is unchanged.
    std::vector<MemoryRow> rows;
    for (const auto& row : list.rows)
    {
        rows.push_back(row);
        double parts = 0;
        size_t count = 0;
        for (const auto& [category, name, bytes] : in.details)
            if (vramCategoryLabel(category) == row.label && bytes >= 1048576.)
            {
                rows.push_back({ name, bytes, 1 });
                parts += bytes;
                ++count;
            }
        if (count && row.bytes - parts >= 1048576.)
            rows.push_back({ "Everything else here", row.bytes - parts, 1 });
    }
    list.rows = std::move(rows);
    return list;
}
struct RamInput
{
    bool valid = false;
    double rss = 0, textureCopies = 0, textureWorkers = 0, meshStore = 0, hostVisible = 0, cacheIndex = 0, inFlight = 0,
           http = 0;
};
inline MemoryList ramList(const RamInput& in)
{
    MemoryList list;
    list.heading = in.valid ? "RAM " + bytesText(in.rss) + " · process (RSS)" : "RAM";
    list.rows = { { "Decoded texture copies", in.textureCopies }, { "Texture fetch images", in.textureWorkers },
        { "Mesh geometry store", in.meshStore }, { "GPU-visible buffers in RAM", in.hostVisible },
        { "Texture cache index", in.cacheIndex }, { "Decodes and uploads in flight", in.inFlight },
        { "HTTP downloads in flight", in.http } };
    list.note = "Known parts of the process. Texture copies and fetch images can share memory, so they need not add up to RSS.";
    finish(list);
    return list;
}
constexpr size_t memoryRowSlots = 40;
inline std::string memoryCard()
{
    std::string out = "<div class=\"settings-card memory-breakdown\" id=\"memoryBreakdown\"><div class=\"settings-card-head\">"
                      "<h2>What uses memory</h2></div>" + ssholds::listShell() + "<div class=\"memory-columns\">";
    for (const char* side : { "vram", "ram" })
    {
        out += std::string("<div class=\"memory-column\"><sllive id=\"mem-") + side + "-heading\" class=\"memory-heading\"></sllive>";
        for (size_t i = 0; i < memoryRowSlots; ++i)
        {
            const std::string id = std::string(side) + "-" + std::to_string(i);
            out += "<div id=\"mem-row-" + id + "\" class=\"memory-row\" style=\"display:none;\"><sllive id=\"mem-name-" + id
                + "\" class=\"memory-name\"></sllive><span class=\"memory-track\"><span id=\"mem-bar-" + id + "\" class=\"memory-bar "
                + side + "\"></span></span><sllive id=\"mem-size-" + id + "\" class=\"memory-size\"></sllive></div>";
        }
        out += std::string("<div id=\"mem-") + side + "-note\" class=\"caption memory-note\"> </div></div>";
    }
    return out + "</div></div>";
}

// ---- Active GPU pass tree -----------------------------------------------------------
struct ActivePass
{
    std::string id;
    bool async = false;
    double ms = 0, age = -1;
};
struct TreeNode
{
    std::string id, label, parent, pass;
    bool async = false, leaf = false;
    double ms = 0;
    size_t depth = 0;
};
inline const ssmetrics::GpuDefinition* gpuDefinition(const std::string& id)
{
    // Built once: the tree runs 4x a second over ~150 passes against 524 catalog ids.
    static const std::unordered_map<std::string, const ssmetrics::GpuDefinition*> index = []
    {
        std::unordered_map<std::string, const ssmetrics::GpuDefinition*> out;
        for (const auto& d : ssmetrics::kGpuDefinitions)
            out.emplace(d.id, &d);
        return out;
    }();
    const auto found = index.find(id);
    return found == index.end() ? nullptr : found->second;
}
// A measured pass of its own: anything with time of its own. A mark labels the work since
// the previous mark, so pass pairs, forwarded labels and boundary marks that carry time are
// disjoint intervals (unknown ids too). Queue envelopes, queue work sums, derived sums and
// gap summaries CONTAIN or complement those passes; adding them would count that time
// twice, so they never enter the tree.
inline bool ownPass(const ssmetrics::GpuDefinition* d)
{
    if (!d)
        return true;
    const std::string_view role = d->role;
    return role.find("envelope") == std::string_view::npos && role.find("aggregate") == std::string_view::npos
        && role.find("derived sum") == std::string_view::npos && role.find("gap summary") == std::string_view::npos;
}
// The catalog's area for a pass, or for an id the catalog does not list yet, the area of
// the listed pass sharing its longest name prefix (g_defer_rtrefl_walk -> g_defer_rtrefl_*).
inline std::string passGroup(const std::string& id, const ssmetrics::GpuDefinition* d)
{
    if (d)
        return d->group;
    // Remembered per id (bounded: the capture keeps at most 512 pass names).
    static std::unordered_map<std::string, std::string> known;
    if (const auto found = known.find(id); found != known.end())
        return found->second;
    size_t best = 0;
    std::string& group = known[id];
    group = "Other";
    for (const auto& candidate : ssmetrics::kGpuDefinitions)
    {
        const std::string_view other = candidate.id;
        size_t n = 0;
        while (n < id.size() && n < other.size() && id[n] == other[n])
            ++n;
        if (n > best && n >= 6 && ownPass(&candidate))
        {
            best = n;
            group = candidate.group;
        }
    }
    return group;
}
inline bool activePass(const ActivePass& p)
{
    return p.age >= 0 && p.age <= .75 && std::isfinite(p.ms) && p.ms > 0;
}
// Graphics and async compute are separate roots (different queues, overlapping in time,
// never added). Under each, the catalog's area hierarchy; a group's time is the sum of the
// passes below it: graphics marks label disjoint intervals, async segments likewise.
inline std::vector<TreeNode> passTree(const std::vector<ActivePass>& passes, const std::set<std::string>& expanded)
{
    std::map<std::string, TreeNode> nodes;
    for (const auto& p : passes)
    {
        if (!activePass(p))
            continue;
        const auto* definition = gpuDefinition(p.id);
        if (!ownPass(definition))
            continue;
        std::string group = passGroup(p.id, definition);
        if (group.rfind("Frame / ", 0) == 0)
            group = group.substr(8);
        std::string path = std::string(p.async ? "Async compute queue" : "Graphics queue") + " / " + group;
        std::string parent;
        size_t depth = 0;
        std::istringstream parts(path);
        std::string part;
        while (std::getline(parts, part, '/'))
        {
            while (!part.empty() && part.front() == ' ')
                part.erase(part.begin());
            while (!part.empty() && part.back() == ' ')
                part.pop_back();
            const std::string id = parent.empty() ? part : parent + "/" + part;
            auto& n = nodes[id];
            n.id = id;
            n.label = part;
            n.parent = parent;
            n.async = p.async;
            n.depth = depth++;
            n.ms += p.ms;
            parent = id;
        }
        const std::string id = parent + "/pass:" + p.id;
        auto& leaf = nodes[id];
        leaf = { id, definition ? definition->name : p.id, parent, p.id, p.async, true, leaf.ms + p.ms, depth };
    }
    std::vector<TreeNode> result;
    std::map<std::string, std::vector<const TreeNode*>> byParent;   // one pass, not one scan per parent
    for (const auto& pair : nodes)
        byParent[pair.second.parent].push_back(&pair.second);
    const auto walk = [&](const auto& self, const std::string& parent) -> void
    {
        std::vector<TreeNode> children;
        if (const auto found = byParent.find(parent); found != byParent.end())
            for (const auto* child : found->second)
                children.push_back(*child);
        std::stable_sort(children.begin(), children.end(),
            [](const auto& a, const auto& b) { return a.ms == b.ms ? a.id < b.id : a.ms > b.ms; });
        for (const auto& n : children)
        {
            result.push_back(n);
            if (!n.leaf && expanded.count(n.id))
                self(self, n.id);
        }
    };
    walk(walk, "");
    return result;
}
inline constexpr const char* envelopesNote = "Not in the tree (they contain the passes above, so adding them would count time twice):";
// The active envelopes / sums kept out of the tree, for one live diagnostic line under it.
inline std::string excludedPasses(const std::vector<ActivePass>& passes)
{
    std::string out;
    for (const auto& p : passes)
    {
        if (!activePass(p))
            continue;
        const auto* definition = gpuDefinition(p.id);
        if (ownPass(definition))
            continue;
        out += (out.empty() ? "" : " · ") + std::string(definition->name) + " " + format(Unit::Ms, p.ms);
    }
    return out;   // the explanation is static markup (envelopesNote); only the values are live
}
} // namespace sssettings
