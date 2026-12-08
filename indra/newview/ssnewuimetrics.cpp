#include "llviewerprecompiledheaders.h"
#include "ssnewuimetrics.h"
#include "ssnewuimetricscatalog.h"
#include "llvkperfcapture.h"
#include "llvkautotune.h"
#include "llvkhitch.h"
#include "lltimer.h"
#include "llmemory.h"
#include "llmemorygovernor.h"
#include "lltexturefetch.h"
#include "llappviewer.h"
#include "lltracerecording.h"
#include "lltrace.h"
#include "llviewerstats.h"
#include "llcleanmeshasset.h"
#include "lltexturecache.h"
#include "lltexturedata.h"
#include "vkgfx/llvulkancontext.h"
#include <mutex>
#include <chrono>

// The legacy recorder exposes EMAs, not original pass/frame events. Keep that
// distinction explicit: observations have observation timestamps only. Never join
// delayed GPU EMAs to a wall frame, infer exclusive cost, or add overlapping rows.
struct SSNewUIMetricsAccess
{
    static ssprefs::GpuCostSnapshot costs()
    {
        auto& source = LLVKPerfCapture::instance(); ssprefs::GpuCostSnapshot result;
        if (source.rawCapturing() || !source.mAny.load(std::memory_order_relaxed)) return result;
        std::lock_guard<std::mutex> lock(source.mGpuMutex);
        result.running = source.mGpuLiveFrames > 0;
        const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        result.harvestAge = source.mGpuAt > 0 ? now-source.mGpuAt : -1;
        result.graphicsSpan = source.mGpuEma;
        if (source.mGpuSubFrames > 0)
            for (const auto& pass : source.mPasses) result.passes.push_back({pass.name,pass.async,pass.ema});
        return result;
    }
    static std::vector<sssettings::ActivePass> activePasses()
    {
        auto& source=LLVKPerfCapture::instance();std::vector<sssettings::ActivePass> out;
        if(source.rawCapturing() || !source.mAny.load(std::memory_order_relaxed))return out;
        const double now=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        std::lock_guard<std::mutex> lock(source.mGpuMutex);
        for(const auto& p:source.mPasses)if(p.lastObservedAt>0 && now-p.lastObservedAt<=.75 && p.ema>0)
            out.push_back({p.name,p.async,p.ema,now-p.lastObservedAt});
        return out;
    }
    static void appendWallFrames(ssmetrics::Series& history, double& lastAt, double now)
    {
        auto& source = LLVKPerfCapture::instance();
        if (source.rawCapturing()) return;
        const double clockNow = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        for (const auto& sample : source.mRecentRendered)   // real frame-to-frame intervals
            if (sample.first > lastAt)
            {
                history.append({now - (clockNow - sample.first), sample.second, ssmetrics::Validity::Valid, 0});
                lastAt = sample.first;
            }
    }
    static void snapshot(std::map<std::string, ssmetrics::Reading>& out, double now)
    {
        using namespace ssmetrics;
        auto& source = LLVKPerfCapture::instance();
        if (source.rawCapturing()) return; // raw capture intentionally bypasses legacy live work
        auto put = [&](const std::string& id, double value, double age, bool valid, const std::string& note)
        { out[id] = {{now, value, valid ? (age > 3. ? Validity::Stale : Validity::Valid) : Validity::Pending, 0}, age, note}; };
        const bool cpuValid = source.mEmaFrame > 0;
        const double clockNow = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        put("frame", source.mRecentRendered.empty() ? 0 : source.mRecentRendered.back().second,
            source.mRecentRendered.empty() ? 1.e9 : clockNow - source.mRecentRendered.back().first, !source.mRecentRendered.empty(),
            "Individual wall frames; recorder excludes invalid/over-5-second intervals. No GPU frame join. Percentiles use only retained original frames.");
        put("cpu", source.mEmaCpu, 0, cpuValid, "Main-thread busy EMA, named waits/present/cap sleep removed");
        put("wait", source.mEmaWait, 0, cpuValid, "GPU and pacing wait EMA; not CPU work");
        put("present", source.mEmaPresent, 0, cpuValid, "Present-call EMA; not GPU execution time");
        put("sleep", source.mEmaSleep, 0, cpuValid, "Frame-rate cap sleep EMA");
        for (int i = 0; i < source.kSlots && LLVKHitch::state().slots[i].name; ++i)
        {
            const auto& slot = LLVKHitch::state().slots[i];
            if (!slot.timed) continue;
            put(std::string("cpu:") + slot.name, source.mCpuEma[i], 0, cpuValid,
                "Inclusive busy EMA; first-observed parent, dynamic nesting may differ. Self time unavailable.");
        }
        std::lock_guard<std::mutex> lock(source.mGpuMutex);
        const double age = source.mGpuAt > 0 ? std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count() - source.mGpuAt : 1.e9;
        put("gpu", source.mGpuEma, age, source.mGpuLiveFrames > 0,
            "Graphics recording span EMA; delayed harvest. Recording frame ID unavailable in legacy live snapshot.");
        for (const auto& pass : source.mPasses)
        {
            put(std::string(pass.async ? "gpu:a:" : "gpu:g:") + pass.name, pass.ema, age, source.mGpuSubFrames > 0,
                "Observed EMA; runtime queue identity. Per-pass age/completeness and recording frame unavailable; held/absent passes may decay. No aligned totals.");
            auto& reading = out[std::string(pass.async ? "gpu:a:" : "gpu:g:") + pass.name];
            reading.sourceAge = -1;
            reading.note += " Latest graphics span harvest age " + number(age) + " s.";
            auto& sample = reading.sample;
            if (sample.validity == Validity::Valid) sample.validity = Validity::Partial;
        }
    }
};

SSNewUIMetrics& SSNewUIMetrics::instance() { static SSNewUIMetrics service; return service; }
SSNewUIMetrics::SSNewUIMetrics()
{
    using ssmetrics::Definition;
    mDefinitions = {
        {"frame", "Wall frame time", "Frame pacing", "ms", "Elapsed monotonic time between recorded frame boundaries, including waits and limiting. Original numeric samples, bounded by 32768 original frames and 300 seconds; the actual retained duration is shown.", "LLVKPerfCapture wall-frame recorder"},
        {"gpu", "Graphics GPU span · EMA", "GPU passes", "ms", "Graphics recording span. Async work overlaps; span and pass work are different measurements.", "LLVKPerfCapture"},
        {"cpu", "Main-thread work", "CPU", "ms", "Frame minus named waits, present and cap sleep. Observed EMA.", "LLVKPerfCapture"},
        {"wait", "GPU / pacing wait", "Frame pacing", "ms", "CPU time spent waiting for GPU or frame pacing.", "LLVKPerfCapture"},
        {"present", "Present call", "Frame pacing", "ms", "CPU duration of presentation call, not the display scanout time.", "LLVKPerfCapture"},
        {"sleep", "Frame limit sleep", "Frame pacing", "ms", "Sleep imposed by the configured FPS limit.", "LLVKPerfCapture"},
        {"rss", "Process resident memory", "Memory & VRAM", "GiB", "Process RSS, distinct from device memory and system physical usage.", "LLMemory cached RSS"},
        {"available", "System available memory", "Memory & VRAM", "GiB", "System memory available for allocation; not process RSS.", "LLMemoryGovernor cached sample"},
        {"vram", "Device allocation usage", "Memory & VRAM", "GiB", "Renderer device allocation usage against its device budget; not process RSS.", "LLVKAutoTune sample"},
        {"budget", "Device allocation budget", "Memory & VRAM", "GiB", "Current renderer device budget.", "LLVKAutoTune sample"},
        {"tex:queued", "Texture fetch queue", "Streaming / loading", "requests", "Requests waiting to be sent; queue depth, not transfer bandwidth.", "LLTextureFetch::FetchGateStats"},
        {"tex:age", "Texture queue age p95", "Streaming / loading", "s", "95th percentile of the CURRENT queued request ages; not frame or HTTP latency p95.", "LLTextureFetch::FetchGateStats"},
        {"tex:inflight", "Texture requests in flight", "Network", "requests", "CDN texture requests in flight; not all viewer HTTP requests.", "LLTextureFetch::FetchGateStats"},
        {"tex:decode", "Texture decode workers", "Streaming / loading", "workers", "Cached worker sweep count; no worker map scan.", "LLTextureFetch::WorkerStats"},
        {"tex:held", "Texture worker raw memory", "Memory & VRAM", "GiB", "Raw decoded bytes retained by texture workers, potentially shared. Do not add to RSS.", "LLTextureFetch::WorkerStats"},
    };
    for (const auto& trace : ssmetrics::kTraceDefinitions)
        mDefinitions.push_back({std::string("trace:") + trace.owner + ":" + trace.name, trace.label, ssmetrics::tracePage(trace.group, trace.stat), trace.unit,
                               "Original Statistics/scene-load LLTrace signal: " + std::string(trace.stat) + ". Counts use period rates and events use period means. Samples use explicit mean/median where requested, otherwise the latest value. Window: " + std::to_string(trace.periods) + " closed frame periods; chart points are observations of that producer, not a capture.", "LLTrace / " + std::string(trace.owner)});
    for (const auto& gpu : ssmetrics::kGpuDefinitions)
        for (const auto* queue : {"g:", "a:"})
            mDefinitions.push_back({std::string("gpu:") + queue + gpu.id, gpu.name, "GPU passes", "ms", std::string(gpu.definition) + " Role: " + gpu.role + ". Taxonomy: " + gpu.group + ". No additive group/self cost.", "Runtime GPU harvest / " + std::string(queue == std::string("g:") ? "graphics" : "async")});
}
ssprefs::GpuCostSnapshot SSNewUIMetrics::existingGpuCosts(bool enableExistingTimers)
{
    // While Live costs is on (on by default, Settings > Graphics only). Reuses existing collection/instrumentation; no query additions.
    if (enableExistingTimers) LLVKPerfCapture::instance().requestLive();
    return SSNewUIMetricsAccess::costs();
}
std::vector<sssettings::ActivePass> SSNewUIMetrics::activePasses(){return SSNewUIMetricsAccess::activePasses();}
void SSNewUIMetrics::requestFamilies(double now,const std::string& family)
{
    for(const auto& f:sssettings::families){if(!family.empty()&&family!=f.id)continue;mDemand.renew(f.first,now);if(*f.second)mDemand.renew(f.second,now);}
    poll(now);
}
const ssmetrics::Definition* SSNewUIMetrics::definition(const std::string& id) const
{
    for (const auto& d : mDefinitions) if (d.id == id) return &d;
    return nullptr;
}
const ssmetrics::Series& SSNewUIMetrics::history(const std::string& id) const
{
    static const ssmetrics::Series empty;
    const auto found = mHistory.find(id); return found == mHistory.end() ? empty : found->second;
}
ssmetrics::Reading SSNewUIMetrics::reading(const std::string& id) const
{
    const auto found = mReadings.find(id);
    return found == mReadings.end() ? ssmetrics::Reading{} : found->second;
}
void SSNewUIMetrics::request(const std::string& id, double now)
{
    // Only selected charts and monitors retain history; at most 96 series / 300 s.
    mDemand.renew(id, now);
    poll(now);
}
void SSNewUIMetrics::poll(double now)
{
    if (now < mNextPoll) return;
    mNextPoll = now + .1;
    auto& capture = LLVKPerfCapture::instance(); capture.requestLive();
    for (auto& pair : mReadings)
        if (pair.first == "frame" || pair.first == "cpu" || pair.first == "wait" || pair.first == "present" || pair.first == "sleep" || pair.first == "gpu" || pair.first.compare(0,4,"gpu:") == 0 || pair.first.compare(0,4,"cpu:") == 0)
            pair.second = {{now, 0, capture.rawCapturing() ? ssmetrics::Validity::Unavailable : ssmetrics::Validity::Pending, 0}, -1, "Legacy live snapshot unavailable during raw capture"};
    SSNewUIMetricsAccess::snapshot(mReadings, now);
    if (mDemand.alive("frame", now)) SSNewUIMetricsAccess::appendWallFrames(mHistory["frame"], mLastWallAt, now);
    // Dynamically registered CPU scopes are discoverable without parsing a text report.
    for (const auto& slot : LLVKHitch::state().slots)
    {
        if (!slot.name) break;
        const std::string id = std::string("cpu:") + slot.name;
        if (slot.timed && !definition(id)) mDefinitions.push_back({id, *LLVKPerfCapture::cpuSectionName(slot.name) ? LLVKPerfCapture::cpuSectionName(slot.name) : slot.name,
            "CPU", "ms", "Inclusive main-thread busy EMA; waits removed. First-observed nesting only; exclusive/self time unavailable.", slot.name});
    }
    if (now >= mNextSlow)
    {
        mNextSlow = now + 1.;
        auto put = [&](const char* id, double value, bool valid = true) { mReadings[id] = {{now, value, valid ? ssmetrics::Validity::Valid : ssmetrics::Validity::Unavailable, 0}, -1, "1 Hz observation; producer age unavailable"}; };
        constexpr double gib = 1024. * 1024. * 1024.;
        put("rss", LLMemory::getCurrentRSS() / gib, LLMemory::getCurrentRSS() > 0);
        const auto memory = LLMemoryGovernor::cachedSystemMemory(); put("available", memory.avail / gib, memory.total > 0);
        const auto& sample = LLVKAutoTune::instance().sample(); put("vram", sample.vramUsage / gib, sample.valid); put("budget", sample.vramBudget / gib, sample.valid && sample.vramBudget > 0);
        double workerRaw = 0;
        if (auto* fetch = LLAppViewer::getTextureFetch())
        {
            LLTextureFetch::FetchGateStats gates; fetch->getFetchGateStats(gates);
            put("tex:queued", gates.mQueued); put("tex:age", gates.mQueueAgeP95, gates.mQueued > 0); put("tex:inflight", gates.mInFlight);
            const auto& workers = fetch->getWorkerStats(); put("tex:decode", workers.mDecode); put("tex:held", workers.mRawBytes / gib);
            workerRaw = double(workers.mRawBytes);
        }
        // Memory breakdown: only while the Memory family is on screen. Every figure is a
        // value its owner already keeps (the renderer's cached VRAM accounting, the
        // governor's gauges, cache counters); nothing here walks a list or queries a device.
        if (mDemand.alive("vram", now))
        {
            const LLVKVramSummary v = LLVulkanContext::instance().vramSummary();
            mVram = {};
            mVram.valid = v.valid;
            mVram.usage = double(v.usage);
            mVram.budget = double(v.budget);
            mVram.tracked = double(v.tracked);
            mVram.swapchain = double(v.swapchain);
            mVram.overhead = double(v.overhead);
            mVram.card = ssholds::platformBudget();
            mVram.card.heap = double(v.heapSize);
            mVram.card.osBudget = double(v.osBudget);
            mVram.card.userCap = double(v.userCap);
            mVram.card.peers = v.peers;
            mVram.card.uma = v.uma;
            for (uint32_t c = 0; c < LLVKVramSummary::kCategories; ++c)
                if (v.categoryName[c])
                    mVram.categories.push_back({ v.categoryName[c], double(v.category[c]) });
            // What the two big screen-sized categories hold (GI / denoiser / reservoir / record
            // images by name): the allocation inventory, a few hundred rows, once a second.
            for (const char* category : { "targets", "denoise" })
                for (const auto& [name, bytes] : LLVulkanContext::instance().vramLargest(category, 6))
                    mVram.details.emplace_back(category, name, double(bytes));
            mRam = {};
            mRam.rss = double(LLMemory::getCurrentRSS());
            mRam.valid = mRam.rss > 0;
            mRam.textureCopies = double(std::max<S64>(LLTextureData::getVKCpuBytes(), 0));
            mRam.textureWorkers = workerRaw;
            mRam.meshStore = double(LLCleanMeshAsset::instance().residentGeometryBytes());
            mRam.hostVisible = double(v.hostVisible);
            mRam.cacheIndex = LLAppViewer::getTextureCache() ? double(LLAppViewer::getTextureCache()->getEntriesRAMBytes()) : 0.;
            mRam.inFlight = double(LLMemoryGovernor::getInFlightBytes());
            mRam.http = double(std::max<S64>(LLMemoryGovernor::getGaugeBytes(LLMemoryGovernor::SUB_HTTP), 0));
        }
    }
    auto& periods = LLTrace::get_frame_recording();
    auto& recording = periods.getLastRecording();
    for (const auto& demand : mDemand.clients)
    {
        if (demand.first.compare(0, 6, "trace:") != 0) continue;
        const ssmetrics::TraceDefinition* descriptor = nullptr;
        for (const auto& candidate : ssmetrics::kTraceDefinitions)
            if (demand.first == std::string("trace:") + candidate.owner + ":" + candidate.name) { descriptor = &candidate; break; }
        if (!descriptor) continue;
        const std::string raw = descriptor->stat;
        const bool median = std::string_view(descriptor->mode) == "median";
        const bool mean = std::string_view(descriptor->mode) == "mean";
        const size_t frames = size_t(std::max(1, descriptor->periods));
        double value = 0; bool valid = false; std::string unit;
        using namespace LLTrace;
        if (auto stat = StatType<CountAccumulator>::getInstance(raw))
        { valid = periods.getNumRecordedPeriods() > 0; value = median ? periods.getPeriodMedianPerSec(*stat, frames) : periods.getPeriodMeanPerSec(*stat, frames); unit = std::string(stat->getUnitLabel()) + "/s"; }
        else if (auto stat = StatType<SampleAccumulator>::getInstance(raw))
        { valid = mean || median ? periods.getSampleCount(*stat, frames) > 0 : recording.hasValue(*stat); value = median ? periods.getPeriodMedian(*stat, frames) : mean ? periods.getPeriodMean(*stat, frames) : recording.getLastValue(*stat); unit = stat->getUnitLabel(); }
        else if (auto stat = StatType<EventAccumulator>::getInstance(raw))
        { valid = periods.getSampleCount(*stat, frames) > 0; value = periods.getPeriodMean(*stat, frames); unit = stat->getUnitLabel(); }
        for (auto& d : mDefinitions) if (d.id == demand.first && d.unit.empty()) d.unit = unit;
        mReadings[demand.first] = {{now, value, valid ? ssmetrics::Validity::Valid : ssmetrics::Validity::Missing, 0}, -1,
            "LLTrace observation; source age unknown, simulator cadence differs; UDP rates exclude CDN HTTP"};
    }
    for(const auto& mapping:{std::pair<const char*,const char*>{"net:in","messagedatain"},{"net:out","messagedataout"}})
    {
        std::shared_ptr<LLTrace::StatType<LLTrace::CountAccumulator>> stat=LLTrace::StatType<LLTrace::CountAccumulator>::getInstance(mapping.second);
        const bool valid=stat&&periods.getNumRecordedPeriods()>0;
        mReadings[mapping.first]={{now,valid?periods.getPeriodMeanPerSec(*stat,20):0,valid?ssmetrics::Validity::Valid:ssmetrics::Validity::Missing,0},-1,"LLTrace UDP KB/s; excludes HTTP/CDN"};
    }
    if(std::shared_ptr<LLTrace::StatType<LLTrace::SampleAccumulator>> stat=LLTrace::StatType<LLTrace::SampleAccumulator>::getInstance("packetslostpercentstat"))
        mReadings["net:loss"]={{now,recording.hasValue(*stat)?recording.getLastValue(*stat):0,recording.hasValue(*stat)?ssmetrics::Validity::Valid:ssmetrics::Validity::Missing,0},-1,"LLTrace packet loss percent"};
    for (auto it = mDemand.clients.begin(); it != mDemand.clients.end(); )
    {
        if (now - it->second > 3.) { mHistory.erase(it->first); it = mDemand.clients.erase(it); continue; }
        auto reading = mReadings.find(it->first);
        const ssmetrics::Sample sample = reading == mReadings.end() ? ssmetrics::Sample{now, 0, ssmetrics::Validity::Pending, 0} : reading->second.sample;
        if (it->first != "frame") mHistory[it->first].append(sample);
        ++it;
    }
}
