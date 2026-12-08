#include "llnetworkmetrics.h"
#include "lltransportcircuitstate.h"
#include <cstdio>
#include <cstdlib>
#include <new>
#include <thread>

#define CHECK(value) do { if (!(value)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #value); std::abort(); } } while (false)
static bool forbidAllocation = false;
void* operator new(std::size_t size)
{
    if (forbidAllocation) throw std::bad_alloc();
    if (void* value = std::malloc(size ? size : 1)) return value;
    throw std::bad_alloc();
}
void operator delete(void* value) noexcept { std::free(value); }
void operator delete(void* value, std::size_t) noexcept { std::free(value); }

extern "C" LLNetworkMetrics::Registry* networkMetricsPeerRegistry() noexcept;
using State = LLTransportCircuitState;
static const LLTransportEndpoint endpoint{0x0100007f, 1234};
static uint32_t prepare(State& state, uint64_t incarnation, uint64_t token, uint64_t now)
{
    CHECK(state.reserveReliableSlot(endpoint, incarnation, 7, token) == State::Status::Ok);
    CHECK(state.acceptReliableSlot(token) == State::Status::Ok);
    uint32_t packet = 0;
    CHECK(state.allocateReliablePacketId(token, packet) == State::Status::Ok);
    const uint8_t bytes[] = {0x40, 0, 0, 0, 1, 0, 42};
    CHECK(state.prepareReliable(token, packet, bytes, sizeof(bytes), {2, 1000, 1000, false, false}, now) == State::Status::Ok);
    return packet;
}
static void attempt(State& state, uint64_t now, State::ActionKind kind, bool sent = true)
{
    const auto action = state.advance(now, 0);
    CHECK(action.kind == kind);
    CHECK(state.commitAttempt(action.token, now, 1000, sent, sent ? 7 : 0) == State::Status::Ok);
}
int main()
{
    using namespace LLNetworkMetrics;
    static_assert(sizeof(Registry) < 512 * 1024, "fixed telemetry memory budget");
    CHECK(networkMetricsPeerRegistry() == &registry());
    Histogram histogram;
    for (unsigned i = 0; i != 100; ++i) histogram.record(i);
    auto distribution = histogram.take();
    CHECK(distribution.count == 100 && distribution.p50 == 63 && distribution.p95 == 127 && distribution.maximum == 99);
    CHECK(histogram.take().count == 0);
    for (uint64_t value : {uint64_t(0), uint64_t(1), uint64_t(2), uint64_t(3), uint64_t(4), uint64_t(1) << 63, UINT64_MAX})
    {
        histogram.record(value); distribution = histogram.take();
        CHECK(distribution.count == 1 && distribution.p50 >= value && distribution.p95 >= value && distribution.maximum == value);
    }
    queueStart(31, 0, 200); queueStart(31, 10, 20, true); inflight(31, 2);
    CHECK(registry().classes[31].queueWait.take().maximum == 200);
    CHECK(registry().classes[31].retryWait.take().maximum == 10);
    CHECK(registry().classes[31].inFlight.load() == 2);
    const auto invalid = registry().invalidInputs.load();
    queueStart(31, 200, 199); queueStart(32, 0, 1); inflight(SIZE_MAX, 1);
    CHECK(registry().invalidInputs.load() == invalid + 3);
    CHECK(registry().classes[31].queueWait.take().count == 0);
    retry(31, 1, 0, 28); retry(31, 1, 502, 0); finalRetry(1, 200, 0, 2);
    finalRetry(1, 200, 0, 0); finalRetry(4, 2, 4, 5); // includes canceled retried writes
    CHECK(methodStatus(1, 0, 28).entries.load() == 1);
    CHECK(methodStatus(1, 502, 0).entries.load() == 1);
    CHECK(methodStatus(1, 200, 0).finalRequests.load() == 1 && methodStatus(1, 200, 0).finalRetries.load() == 2);
    CHECK(methodStatus(4, 2, 4).finalRetries.load() == 5);
    CHECK(statusIndex(502, 0) != statusIndex(0, 28));
    queueStart(30, 0, 190000); queueStart(30, 0, 200000); queueStart(30, 0, 200001);
    queueStart(30, 0, 300000, true);
    CHECK(registry().classes[30].queueWithin200ms.load() == 2 && registry().classes[30].queueOver200ms.load() == 1);
    for (std::size_t i = 0; i != StatusLimit - 1; ++i)
    {
        int type, code; statusPair(i, type, code); CHECK(statusIndex(type, code) == i);
    }
    CHECK(statusIndex(-1, INT32_MIN) == StatusLimit - 1);
    Poll poll;
    pollStart(poll, 0); CHECK(registry().pollGap.take().count == 0);
    for (unsigned i = 0; i != static_cast<unsigned>(PollEnd::Count); ++i)
    {
        pollEnd(poll, static_cast<PollEnd>(i), 100 + i); pollStart(poll, 200 + i);
        CHECK(registry().pollEnds[i].load() == 1);
    }
    distribution = registry().pollGap.take(); CHECK(distribution.count == 6 && distribution.maximum == 100);
    pollEnd(poll, PollEnd::Timeout, 100); pollStart(poll, 99); CHECK(registry().pollGap.take().count == 0);
    pollEnd(poll, PollEnd::Timeout, 0); pollStart(poll, UINT64_MAX);
    CHECK(registry().pollGap.take().maximum == UINT64_MAX);
    for (unsigned i = 0; i != static_cast<unsigned>(PollCancel::Count); ++i)
    { pollCancel(static_cast<PollCancel>(i)); CHECK(registry().pollCancels[i].load() == 1); }
    SummaryClock clock; uint64_t elapsed;
    CHECK(!clock.due(0, elapsed) && !clock.due(59999999, elapsed));
    CHECK(clock.due(60000000, elapsed) && elapsed == 60000000);
    CHECK(clock.due(240000000, elapsed) && elapsed == 180000000);
    CHECK(!clock.due(240000000, elapsed));
    CHECK(!clock.due(1, elapsed) && !clock.due(60000000, elapsed));
    CHECK(clock.due(UINT64_MAX, elapsed) && elapsed == UINT64_MAX - 1);
    CHECK(!clock.due(0, elapsed));
    RttEstimate extreme; extreme.record(UINT64_MAX); extreme.record(UINT64_MAX); extreme.record(0);
    CHECK(extreme.samples == 3 && extreme.srttUsec <= UINT64_MAX && extreme.rttvarUsec <= UINT64_MAX);

    State state; uint64_t charged;
    CHECK(state.init({1, 1, 1, 1, 1, 1, 8388608}, charged));
    const auto enabled = state.enable(endpoint, 7, true, 0, {1000000, 60000000, 0.f, 0.5f});
    CHECK(enabled.status == State::Status::Ok);
    UdpSample sample;
    CHECK(udpRead(0, sample) && sample.incarnation == enabled.incarnation && sample.samples == 0);
    forbidAllocation = true;
    auto packet = prepare(state, enabled.incarnation, 1, 0);
    attempt(state, 0, State::ActionKind::InitialSend);
    CHECK(state.consumeAck(endpoint, enabled.incarnation, packet, 100) == State::Status::Ok);
    CHECK(udpRead(0, sample) && sample.samples == 1 && sample.srttUsec == 100 && sample.rttvarUsec == 50);
    State::Completion completion;
    CHECK(state.takeCompletion(completion) && completion.result == 0);
    packet = prepare(state, enabled.incarnation, 2, 1000);
    attempt(state, 1000, State::ActionKind::InitialSend);
    CHECK(state.consumeAck(endpoint, enabled.incarnation, packet, 1200) == State::Status::Ok);
    CHECK(udpRead(0, sample) && sample.samples == 2 && sample.srttUsec == 112 && sample.rttvarUsec == 62);
    CHECK(state.takeCompletion(completion));
    for (uint64_t offset : {499, 500, 501})
    {
        packet = prepare(state, enabled.incarnation, 10 + offset, 10000);
        attempt(state, 10000, State::ActionKind::InitialSend);
        CHECK(state.advance(11000, 0).kind == State::ActionKind::None); // strict old deadline unchanged
        attempt(state, 11001, State::ActionKind::Resend);
        CHECK(state.consumeAck(endpoint, enabled.incarnation + 1, packet, 11002) == State::Status::Stale);
        CHECK(state.consumeAck(endpoint, enabled.incarnation, packet, 11001 + offset) == State::Status::Ok);
        CHECK(state.consumeAck(endpoint, enabled.incarnation, packet, 11002 + offset) == State::Status::Absent);
        CHECK(state.takeCompletion(completion) && completion.result == 0);
    }
    CHECK(udpRead(0, sample) && sample.samples == 2 && sample.resends == 3 && sample.spuriousHeuristic == 2 && sample.rtoUsec == 1000);
    packet = prepare(state, enabled.incarnation, 999, 20000);
    attempt(state, 20000, State::ActionKind::InitialSend);
    attempt(state, 21001, State::ActionKind::Resend, false);
    CHECK(state.consumeAck(endpoint, enabled.incarnation, packet, 21002) == State::Status::Ok);
    CHECK(state.takeCompletion(completion));
    CHECK(udpRead(0, sample) && sample.samples == 2 && sample.resends == 3 && sample.spuriousHeuristic == 2);
    CHECK(registry().udpResends.load() == 3 && registry().udpSpuriousHeuristic.load() == 2);
    forbidAllocation = false;

    // Cross-thread producers preserve counts; no claim of an exact shared interval cut.
    Histogram concurrent;
    std::thread producer([&]() { for (unsigned i = 0; i != 10000; ++i) concurrent.record(i); });
    uint64_t count = 0;
    for (unsigned i = 0; i != 100; ++i) count += concurrent.take().count;
    producer.join(); count += concurrent.take().count;
    CHECK(count == 10000);
    std::puts("network metrics production header + owner hooks PASS");
}
