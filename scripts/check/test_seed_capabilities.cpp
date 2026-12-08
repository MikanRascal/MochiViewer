// Fake-clock/server callbacks drive the exact production seed state (#1731).
#include "llseedcapabilities.h"
#include <array>
#include <cstdio>
#include <limits>
#include <map>
#include <string>
#include <vector>
using namespace LLSeedCapabilities;
static unsigned failures = 0;
static unsigned checks = 0;
#define CHECK(value) do { ++checks; if (!(value)) { ++failures; std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#value); } } while (0)

struct FakeCapServer
{
    std::vector<Shape> posts;
    bool unsupported = false;
    bool missingCritical = false;
    std::map<std::string, std::string> reply(const Ticket& ticket)
    {
        posts.push_back(ticket.shape);
        std::map<std::string, std::string> result;
        if (unsupported && ticket.shape == Shape::Child) return result;
        for (auto key : CHILD_CAPS)
            if (!missingCritical || key != "UntrustedSimulatorMessage") result.emplace(key, "https://fake.invalid/cap/FAKE");
        if (ticket.shape == Shape::Full) result.emplace("InventoryAPIv3", "https://fake.invalid/cap/FAKE_FULL");
        return result;
    }
};
static Result validate(Shape shape, const std::map<std::string, std::string>& grant)
{
    return validateGrant(shape, true, grant.size(), [&](std::string_view key)
    {
        auto found = grant.find(std::string(key));
        return found != grant.end() && !found->second.empty() && found->second.size() <= MAX_URL_BYTES;
    });
}
int main()
{
    static_assert(sizeof(Client) <= 128);
    static_assert(noexcept(Client{}.newSeed(1, 0, false)));
    static_assert(noexcept(Client{}.begin(0, false)));
    Client client;
    client.newSeed(1, 0, false);
    CHECK(client.acquireWorker(100, 0));
    CHECK(!client.acquireWorker(101, 0));
    auto child = client.begin(0, false);
    CHECK(child && child.shape == Shape::Child && !child.critical && child.timeoutSec == 15);
    CHECK(!client.begin(1, false));
    FakeCapServer server;
    auto grant = server.reply(child);
    CHECK(validate(child.shape, grant) == Result::Success);
    CHECK(client.finish(child, Result::Success, 1) == Completion::Publish);
    client.releaseWorker(100);
    CHECK(!client.pending() && !client.full());
    CHECK(!client.begin(2, false));
    client.promote(10);
    CHECK(client.pending() && client.wantedFull());
    CHECK(client.acquireWorker(102, 10));
    auto full = client.begin(10, true);
    CHECK(full && full.shape == Shape::Full && full.critical);
    grant = server.reply(full);
    CHECK(validate(full.shape, grant) == Result::Success);
    CHECK(client.finish(full, Result::Success, 11) == Completion::Publish && client.full());
    client.releaseWorker(102);
    for (unsigned i = 0; i < 100; ++i) client.promote(20 + i);
    CHECK(!client.pending() && !client.acquireWorker(103, 200));
    CHECK(server.posts.size() == 2);

    // Child->agent while the short POST is in flight: no parallel full POST,
    // no short publication as full, exactly one full successor.
    client.newSeed(2, 1000, false);
    CHECK(client.acquireWorker(200, 1000));
    child = client.begin(1000, false);
    client.promote(1001);
    client.promote(1002);
    CHECK(client.upgradePending(child) && !client.begin(1002, true));
    CHECK(client.finish(child, Result::Success, 1003) == Completion::Upgrade);
    full = client.begin(1003, true);
    CHECK(full && full.shape == Shape::Full);
    CHECK(client.finish(child, Result::Success, 1004) == Completion::Stale);
    CHECK(client.current(full));
    CHECK(client.finish(full, Result::Success, 1005) == Completion::Publish);
    client.releaseWorker(200);

    for (bool missing : {false, true})
    {
        client.newSeed(missing ? 4 : 3, 0, false);
        CHECK(client.acquireWorker(300, 0));
        child = client.begin(0, false);
        server.unsupported = !missing; server.missingCritical = missing;
        grant = server.reply(child);
        CHECK(validate(child.shape, grant) == Result::SubsetUnsupported);
        CHECK(client.finish(child, Result::SubsetUnsupported, 1) == Completion::RetryLater);
        CHECK(!client.begin(250000, false));
        full = client.begin(250001, false);
        CHECK(full && full.shape == Shape::Full && !full.critical);
        grant = server.reply(full);
        CHECK(validate(full.shape, grant) == Result::Success);
        CHECK(client.finish(full, Result::Success, 250002) == Completion::Publish);
        client.releaseWorker(300);
    }
    CHECK(validateGrant(Shape::Child, false, 1, [](auto) { return true; }) == Result::SubsetUnsupported);
    CHECK(validateGrant(Shape::Full, false, 1, [](auto) { return true; }) == Result::Retry);
    CHECK(validateGrant(Shape::Full, true, MAX_CAPS + 1, [](auto) { return true; }) == Result::Retry);
    CHECK(validateGrant(Shape::Full, true, 1, [](auto) { return false; }) == Result::Retry);

    // A changed seed cannot reuse the old URL ticket or overlap its flight.
    client.newSeed(5, 0, false); CHECK(client.acquireWorker(400, 0));
    child = client.begin(0, false);
    client.newSeed(6, 1, true);
    CHECK(!client.current(child) && !client.acquireWorker(401, 1) && !client.begin(1, true));
    CHECK(client.finish(child, Result::Success, 2) == Completion::Stale);
    client.releaseWorker(400);
    CHECK(client.acquireWorker(401, 2));
    full = client.begin(2, true);
    client.releaseWorker(400); // stale scope must not cancel newer worker/flight
    CHECK(client.current(full) && client.ownsWorker(401));
    client.retire();
    CHECK(!client.current(full));
    CHECK(client.finish(full, Result::Success, 3) == Completion::Stale);
    client.releaseWorker(401);
    CHECK(!client.begin(4, true));

    client.newSeed(7, 0, true);
    for (unsigned attempt = 0; attempt < MAX_ATTEMPTS; ++attempt)
    {
        const auto now = client.nextDue();
        full = client.begin(now, true);
        CHECK(full && full.shape == Shape::Full);
        const auto completion = client.finish(full, Result::Retry, now);
        CHECK(completion == (attempt + 1 == MAX_ATTEMPTS ? Completion::Stopped : Completion::RetryLater));
    }
    CHECK(client.stopped() && !client.begin(59'000'000, true));
    client.newSeed(8, 0, true);
    full = client.begin(59'500'000, true);
    CHECK(full && full.timeoutSec == 1);
    CHECK(client.finish(full, Result::Success, BUDGET_USEC) == Completion::Stopped);
    client.newSeed(9, 100, false);
    CHECK(!client.begin(99, false) && client.stopped());
    client.newSeed(10, (std::numeric_limits<std::uint64_t>::max)(), true);
    CHECK(!client.begin((std::numeric_limits<std::uint64_t>::max)(), true));
    client.newSeed(11, 0, false);
    for (unsigned i = 0; i < MAX_START_FAILURES; ++i)
    {
        const auto now = client.nextDue();
        CHECK(client.acquireWorker(500 + i, now));
        client.startFailed(500 + i, now, true);
        CHECK(!client.acquireWorker(600, now));
    }
    CHECK(client.stopped());
    // Promotion does not turn uncertain post-entry failure into retryable work.
    client.newSeed(12, 0, false); child = client.begin(0, false); client.promote(1);
    CHECK(client.finish(child, Result::Fatal, 2) == Completion::Stopped);
    CHECK(!client.pending() && !client.begin(3, true));
    client.newSeed(13, 0, true);
    for (unsigned i = 0; i < MAX_ATTEMPTS; ++i)
    {
        const auto now = client.nextDue();
        full = client.begin(now, true);
        CHECK(full && !client.due(now + 1)); // idle servicing must allow the last in-flight reply
        CHECK(client.finish(full, i + 1 == MAX_ATTEMPTS ? Result::Success : Result::Retry, now + 2) ==
              (i + 1 == MAX_ATTEMPTS ? Completion::Publish : Completion::RetryLater));
    }
    CHECK(client.full() && !client.pending());
    WorkerTable table;
    CHECK(!table.acquire(0));
    for (unsigned i = 1; i <= MAX_WORKERS; ++i) CHECK(table.acquire(i));
    CHECK(!table.acquire(1) && !table.acquire(MAX_WORKERS + 1));
    table.release(MAX_WORKERS / 2); table.release(MAX_WORKERS + 1);
    CHECK(table.acquire(MAX_WORKERS + 1));
    CHECK(retryDelay(1) == 250000 && retryDelay(2) == 500000 && retryDelay(3) == 1000000 && retryDelay(30) == 2000000);
    std::printf("%u production seed state/server callback checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
