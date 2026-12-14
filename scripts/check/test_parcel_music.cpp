// Parcel music across crossings (#1761 / #1655; slparcelmusic.h) standalone fixture: when the new
// parcel's music is the stream already playing it is kept (in every autoplay mode: the keep runs
// before the mode branches, which the check's wiring guards), a stop just after a region change
// waits out the handoff grace, and a deferred stop fires only if nothing decided since.
// No viewer libraries.
#include "slparcelmusic.h"

#include <cstdio>
#include <string>

namespace
{
int g_fail = 0;
void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_fail;
}
const std::string A = "http://stream.example:8000/live";
const std::string B = "https://other.example/radio";
const std::string none;
} // namespace

int main()
{
    using namespace SLParcelMusic;

    // ---- 1. keep: the parcel's music is the live stream's target ----
    check(keepStream(A, A, A, false), "same URL, stream playing: keep");
    check(keepStream(A, A, A, true), "same URL, fading in: keep");
    check(keepStream("  " + A + "\t", A, A, false), "parcel URL with whitespace: keep");
    check(keepStream(A, " " + A + " ", " " + A + " ", false),
          "stream started with the raw (untrimmed) URL by the panel / status bar: keep");
    check(keepStream(A, A, B, true), "switch to the same URL in progress (next = A, B fading out): keep, let it finish");
    check(keepStream(A, A, A, false), "paused stream (engine URL set): keep, stays paused");

    // ---- 2. no keep: a different URL, no music, or no live stream ----
    check(!keepStream(B, A, A, false), "different URL: no keep (switch or ask)");
    check(!keepStream(none, A, A, false), "parcel without music: no keep");
    check(!keepStream("   ", A, A, false), "whitespace-only parcel URL: no keep");
    check(!keepStream(A, none, none, false), "user stopped the stream (no target, nothing plays): no keep, no restart");
    check(!keepStream(A, none, A, true), "fade-out to silence (engine still names A): no keep");
    check(!keepStream(A, A, none, false), "target set but nothing plays and no fade (after a teleport): no keep");
    check(!keepStream(A, B, B, false), "another stream plays: no keep");

    // ---- 3. streamLive ----
    check(streamLive(A, A, false), "playing: live");
    check(streamLive(A, none, true), "fading in from silence: live");
    check(!streamLive(none, A, true), "fading out to silence: not live");
    check(!streamLive(none, none, false), "stopped: not live");

    // ---- 4. deferStop: only a live stream, only within the grace after a region change ----
    check(deferStop(true, 0.0), "stop right at the region change: deferred");
    check(deferStop(true, kHandoffGraceSecs - 0.01), "stop just inside the grace: deferred");
    check(!deferStop(true, kHandoffGraceSecs), "stop at the end of the grace: at once");
    check(!deferStop(true, 30.0), "stop long after the region change (a real exit inside a region): at once");
    check(!deferStop(true, -1.0), "no region change seen: at once");
    check(!deferStop(false, 0.5), "nothing live: nothing to hold");
    check(kHandoffGraceSecs >= 2.0 && kHandoffGraceSecs <= 6.0, "the grace is a few seconds");

    // ---- 5. deferredStopFires: nothing decided since ----
    check(deferredStopFires(A, A), "target unchanged: the stop fires (no music after the handoff)");
    check(deferredStopFires(A, " " + A), "target unchanged up to whitespace: fires");
    check(!deferredStopFires(A, B), "switched to another stream meanwhile: does not fire");
    check(!deferredStopFires(A, none), "stopped meanwhile (user or teleport): does not fire");
    check(!deferredStopFires(none, none), "nothing was playing: does not fire");

    // ---- 6. trimmed ----
    check(trimmed(" \t" + A + "\r\n") == A, "trimmed strips both ends");
    check(trimmed(" \t ").empty(), "trimmed of whitespace only is empty");

    if (g_fail)
    {
        std::printf("%d failure(s)\n", g_fail);
        return 1;
    }
    std::printf("all parcel music fixtures pass\n");
    return 0;
}
