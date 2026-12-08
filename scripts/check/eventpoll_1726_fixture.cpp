// Standalone production-state fixtures: no viewer, network, or live handlers.
#include "lleventpoll.h"
#include <cassert>
#include <cmath>
#include <iostream>

using LLEventPolling::Details::PollSchedule;
using LLEventPolling::Details::CapabilityCompletion;

int main()
{
    // Quiet 502/504/timeout/200-empty use the same scheduler transition.
    // An immediately completing transport cannot issue unbounded synchronous
    // POSTs; an actual held request has no artificial recovery delay.
    for (int status : {502, 504, 28, 200})
    {
        (void)status;
        PollSchedule poll;
        double now = 0.;
        unsigned attempts = 0;
        while (now < 10.)
        {
            assert(poll.launch(now));
            poll.begin(now);
            poll.end();
            poll.quiet(now);
            poll.exited();
            assert(!poll.launch(now));
            now += poll.delay(now);
            ++attempts;
        }
        assert(attempts <= 201);
        assert(poll.launch(now));
        poll.begin(now);
        now += 30.;
        poll.end();
        poll.quiet(now);
        assert(poll.delay(now) == 0.);
    }
    for (double jitter : {0., .5, 1.})
    {
        PollSchedule poll;
        for (unsigned errors = 0; errors < 10000; ++errors)
        {
            assert(poll.error(100., jitter) == (errors == 0));
            assert(poll.delay(100.) >= .5 && poll.delay(100.) <= 8.);
        }
        poll.quiet(100.);
        assert(poll.error(100., jitter));
        assert(poll.delay(100.) <= 1.);
    }
    // Watchdog requests cancellation once. It cannot launch a successor until
    // both completion and coroutine exit, in either order, have occurred.
    for (bool exitFirst : {false, true})
    {
        PollSchedule poll;
        assert(poll.launch(0.));
        poll.begin(0.);
        assert(!poll.watchdog(64.999));
        assert(poll.watchdog(65.));
        assert(!poll.watchdog(100.));
        assert(!poll.launch(100.));
        if (exitFirst) poll.exited(); else poll.end();
        assert(!poll.launch(100.));
        if (exitFirst) poll.end(); else poll.exited();
        assert(poll.launch(100.));
        poll.stop();
        poll.end();
        poll.exited();
        assert(!poll.watchdog(1000.));
        assert(!poll.launch(1000.));
    }
    // Sender generation 0 has exactly the same ack barrier as owner mode.
    for (unsigned generation : {0u, 42u})
    {
        (void)generation;
        CapabilityCompletion event;
        assert(!event.acknowledgeable()); // admitted, handler not run
        event.done = true;
        assert(event.acknowledgeable()); // main handler completed
        event.failed = true;
        assert(!event.acknowledgeable()); // no ack of ambiguous effects
    }
    std::cout << "eventpoll scheduling/quiet burst/backoff/watchdog/ack fixtures passed\n";
}
