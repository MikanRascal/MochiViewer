/** Bounded, allocation-free networking observations. Never used for policy decisions. */
#ifndef LL_LLNETWORKMETRICS_H
#define LL_LLNETWORKMETRICS_H

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>

namespace LLNetworkMetrics
{
constexpr std::size_t ClassLimit = 32, MethodLimit = 8, BucketCount = 64;
// HTTP 100..999, curl easy 0..127, multi 0..31, core 0..63, and unknown.
constexpr std::size_t StatusLimit = 900 + 128 + 32 + 64 + 1;
constexpr std::size_t CircuitLimit = 1024;
using Counter = std::atomic<uint64_t>;
constexpr auto Relaxed = std::memory_order_relaxed;

inline uint64_t nowUsec() noexcept
{
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

struct Distribution
{
    uint64_t count = 0, p50 = 0, p95 = 0, maximum = 0;
};

struct Histogram
{
    std::array<Counter, BucketCount> buckets{};
    Counter maximum{};
    void record(uint64_t usec) noexcept
    {
        // Bucket 0 covers 0..1 us; subsequent upper bounds are 3,7,...,UINT64_MAX.
        std::size_t index = 0;
        for (uint64_t value = usec; value > 1; value >>= 1) ++index;
        buckets[index].fetch_add(1, Relaxed);
        uint64_t prior = maximum.load(Relaxed);
        while (prior < usec && !maximum.compare_exchange_weak(prior, usec, Relaxed)) {}
    }
    Distribution take() noexcept
    {
        std::array<uint64_t, BucketCount> values{};
        Distribution result;
        for (std::size_t i = 0; i < BucketCount; ++i)
        {
            values[i] = buckets[i].exchange(0, Relaxed);
            result.count += values[i];
        }
        result.maximum = maximum.exchange(0, Relaxed);
        if (!result.count) return result;
        const uint64_t rank50 = result.count / 2 + result.count % 2;
        const uint64_t rank95 = result.count - result.count / 20;
        uint64_t cumulative = 0;
        bool found50 = false;
        for (std::size_t i = 0; i < BucketCount; ++i)
        {
            cumulative += values[i];
            const uint64_t bound = i == 63 ? UINT64_MAX : (uint64_t(1) << (i + 1)) - 1;
            if (!found50 && cumulative >= rank50) { result.p50 = bound; found50 = true; }
            if (cumulative >= rank95) { result.p95 = bound; break; }
        }
        return result;
    }
};

struct ClassMetrics
{
    Histogram queueWait, retryWait;
    Counter inFlight{}, retryEntries{}, seen{}, policyInFlightLimit{};
    Counter queueWithin200ms{}, queueOver200ms{};
    Counter admissionRefused{};
    Counter nativeConnectInfoUnknown{}, nativeProtocolUnknown{}, nativeTransferErrors{};
    Counter nativeH2VersionFinals{}, nativeH2SuccessfulFinalHops{}, nativeH1SuccessfulFinalHops{};
    Counter sampledH2VersionHandles{}, sampledH2VersionPeakLifetime{};
    Counter sampleProtocolUnknown{}, sampleConnectionIdUnknown{};
    Counter textureOptionAllocRetries{}, textureOptionAllocDrops{};
};
struct StatusCounters { Counter entries{}, finalRequests{}, finalRetries{}; };
enum class PollEnd : uint8_t { Timeout, Http502, Http504, Empty200, Events200, Other, Count };
enum class PollCancel : uint8_t { Explicit, Http404, LibraryError, Exhausted, Shutdown, Count };
struct Poll
{
    uint64_t endedUsec = 0;
    bool ended = false;
};
struct UdpSample
{
    uint64_t incarnation = 0, resends = 0, spuriousHeuristic = 0;
    uint64_t samples = 0, srttUsec = 0, rttvarUsec = 0, rtoUsec = 0;
};
struct UdpSlot
{
    Counter version{}, incarnation{}, resends{}, spuriousHeuristic{};
    Counter samples{}, srttUsec{}, rttvarUsec{}, rtoUsec{};
};
struct Registry
{
    Counter sampledLastConnectionIds{}, sampleConnectionCapacityUnknown{};
    std::array<ClassMetrics, ClassLimit> classes{};
    std::array<std::array<StatusCounters, StatusLimit>, MethodLimit> methods{};
    std::array<Counter, static_cast<std::size_t>(PollEnd::Count)> pollEnds{};
    std::array<Counter, static_cast<std::size_t>(PollCancel::Count)> pollCancels{};
    Histogram pollGap;
    Counter serviceWakes{}, servicePollCalls{}, servicePollReturns{}, servicePollErrors{}, servicePollNoDescriptors{}, serviceNativeWakeErrors{};
    Counter invalidInputs{}, summaryAllocationFailures{};
    Counter udpResends{}, udpSpuriousHeuristic{};
    std::array<UdpSlot, CircuitLimit> udp{};
};
inline Registry& registry() noexcept { static Registry value; return value; }

inline std::size_t statusIndex(int type, int code) noexcept
{
    if (type >= 100 && type <= 999) return static_cast<std::size_t>(type - 100);
    if (type == 0 && code >= 0 && code < 128) return 900 + code;
    if (type == 1 && code >= 0 && code < 32) return 1028 + code;
    if (type == 2 && code >= 0 && code < 64) return 1060 + code;
    return StatusLimit - 1;
}
inline void statusPair(std::size_t index, int& type, int& code) noexcept
{
    type = -1; code = -1;
    if (index < 900) { type = static_cast<int>(index) + 100; code = 0; }
    else if (index < 1028) { type = 0; code = static_cast<int>(index - 900); }
    else if (index < 1060) { type = 1; code = static_cast<int>(index - 1028); }
    else if (index < 1124) { type = 2; code = static_cast<int>(index - 1060); }
}
inline ClassMetrics* classMetrics(std::size_t classId) noexcept
{
    if (classId < ClassLimit) return &registry().classes[classId];
    registry().invalidInputs.fetch_add(1, Relaxed);
    return nullptr;
}
inline void queueStart(std::size_t classId, uint64_t enqueued, uint64_t now, bool retryAttempt = false) noexcept
{
    if (auto* value = classMetrics(classId))
    {
        value->seen.store(1, Relaxed);
        if (now < enqueued) { registry().invalidInputs.fetch_add(1, Relaxed); return; }
        const auto wait = now - enqueued;
        (retryAttempt ? value->retryWait : value->queueWait).record(wait);
        if (!retryAttempt)
            (wait <= 200000 ? value->queueWithin200ms : value->queueOver200ms).fetch_add(1, Relaxed);
    }
}
inline void inflight(std::size_t classId, uint64_t count) noexcept
{
    if (auto* value = classMetrics(classId))
    { value->seen.store(1, Relaxed); value->inFlight.store(count, Relaxed); }
}
inline StatusCounters& methodStatus(std::size_t method, int type, int code) noexcept
{
    if (method >= MethodLimit) method = MethodLimit - 1;
    return registry().methods[method][statusIndex(type, code)];
}
inline void retry(std::size_t classId, std::size_t method, int type, int code) noexcept
{
    if (auto* value = classMetrics(classId))
    { value->seen.store(1, Relaxed); value->retryEntries.fetch_add(1, Relaxed); }
    methodStatus(method, type, code).entries.fetch_add(1, Relaxed);
}
inline void finalRetry(std::size_t method, int type, int code, uint64_t retries) noexcept
{
    if (!retries) return;
    auto& value = methodStatus(method, type, code);
    value.finalRequests.fetch_add(1, Relaxed);
    value.finalRetries.fetch_add(retries, Relaxed);
}
inline void serviceWake() noexcept { registry().serviceWakes.fetch_add(1, Relaxed); }
inline void servicePollBegin() noexcept { registry().servicePollCalls.fetch_add(1,Relaxed); }
inline void servicePollEnd(bool error, bool noDescriptors) noexcept
{
    auto& value = registry(); value.servicePollReturns.fetch_add(1,Relaxed);
    if (error) value.servicePollErrors.fetch_add(1,Relaxed);
    if (noDescriptors) value.servicePollNoDescriptors.fetch_add(1,Relaxed);
}
inline void serviceWakeFailures(uint64_t count) noexcept { registry().serviceNativeWakeErrors.fetch_add(count,Relaxed); }

inline void pollStart(Poll& poll, uint64_t now) noexcept
{
    if (poll.ended)
    {
        if (now >= poll.endedUsec) registry().pollGap.record(now - poll.endedUsec);
        else registry().invalidInputs.fetch_add(1, Relaxed);
    }
    poll.ended = false;
}
inline void pollEnd(Poll& poll, PollEnd kind, uint64_t now) noexcept
{
    const auto index = static_cast<std::size_t>(kind);
    if (index < registry().pollEnds.size()) registry().pollEnds[index].fetch_add(1, Relaxed);
    else registry().invalidInputs.fetch_add(1, Relaxed);
    poll.endedUsec = now; poll.ended = true;
}
inline void pollCancel(PollCancel kind) noexcept
{
    const auto index = static_cast<std::size_t>(kind);
    if (index < registry().pollCancels.size()) registry().pollCancels[index].fetch_add(1, Relaxed);
    else registry().invalidInputs.fetch_add(1, Relaxed);
}

// Shadow RFC-coefficient estimator. Does not supply the active resend timer.
struct RttEstimate
{
    uint64_t samples = 0, srttUsec = 0, rttvarUsec = 0;
    void record(uint64_t sample) noexcept
    {
        if (!samples) { srttUsec = sample; rttvarUsec = sample / 2; }
        else
        {
            const auto error = sample > srttUsec ? sample - srttUsec : srttUsec - sample;
            const auto blend = [](uint64_t prior, uint64_t value, uint64_t weight) noexcept
            {
                return (weight - 1) * (prior / weight) + value / weight
                    + ((weight - 1) * (prior % weight) + value % weight) / weight;
            };
            rttvarUsec = blend(rttvarUsec, error, 4);
            srttUsec = blend(srttUsec, sample, 8);
        }
        ++samples;
    }
};
// One transport owner writes each slot. Readers make one bounded attempt; no spin.
inline void udpPublish(std::size_t index, const UdpSample& value) noexcept
{
    if (index >= CircuitLimit) { registry().invalidInputs.fetch_add(1, Relaxed); return; }
    auto& slot = registry().udp[index];
    slot.version.fetch_add(1, std::memory_order_seq_cst);
    slot.incarnation.store(value.incarnation, std::memory_order_seq_cst);
    slot.resends.store(value.resends, std::memory_order_seq_cst);
    slot.spuriousHeuristic.store(value.spuriousHeuristic, std::memory_order_seq_cst);
    slot.samples.store(value.samples, std::memory_order_seq_cst);
    slot.srttUsec.store(value.srttUsec, std::memory_order_seq_cst);
    slot.rttvarUsec.store(value.rttvarUsec, std::memory_order_seq_cst);
    slot.rtoUsec.store(value.rtoUsec, std::memory_order_seq_cst);
    slot.version.fetch_add(1, std::memory_order_seq_cst);
}
inline bool udpRead(std::size_t index, UdpSample& value) noexcept
{
    if (index >= CircuitLimit) return false;
    const auto& slot = registry().udp[index];
    const auto before = slot.version.load(std::memory_order_seq_cst);
    if (before & 1) return false;
    value = {slot.incarnation.load(std::memory_order_seq_cst), slot.resends.load(std::memory_order_seq_cst),
        slot.spuriousHeuristic.load(std::memory_order_seq_cst), slot.samples.load(std::memory_order_seq_cst),
        slot.srttUsec.load(std::memory_order_seq_cst), slot.rttvarUsec.load(std::memory_order_seq_cst),
        slot.rtoUsec.load(std::memory_order_seq_cst)};
    return before == slot.version.load(std::memory_order_seq_cst) && value.incarnation;
}

// Caller owns this clock. Missed intervals produce one summary, never catch-up bursts.
struct SummaryClock
{
    uint64_t previous = 0;
    bool initialized = false;
    bool due(uint64_t now, uint64_t& elapsed) noexcept
    {
        elapsed = 0;
        if (!initialized || now < previous) { initialized = true; previous = now; return false; }
        if (now - previous < 60000000) return false;
        elapsed = now - previous; previous = now; return true;
    }
};
}
#endif
