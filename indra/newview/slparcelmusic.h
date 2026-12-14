/**
 * @file slparcelmusic.h
 * @brief #1761 / #1655: parcel music across region and parcel crossings.
 *
 * Adjacent regions and parcels often share one music stream. Crossing into a parcel whose music
 * URL is the stream already playing (or about to play) keeps it untouched: no fade out and back
 * in, no new "play this?" prompt, whatever the autoplay mode. A stop (no music, an invalid URL)
 * that arrives just after the agent's region changed waits a short grace: the next parcel's
 * properties may continue the same stream.
 *
 * Pure rules (std only) so scripts/check/test_parcel_music.cpp compiles them without the viewer.
 */

#ifndef SL_PARCELMUSIC_H
#define SL_PARCELMUSIC_H

#include <string>

namespace SLParcelMusic
{
    // LLParcel keeps the music URL as typed; the media panel and the status bar start the stream
    // with that raw text, the parcel manager with it trimmed. Compare trimmed.
    inline std::string trimmed(const std::string& url)
    {
        static const char* const ws = " \t\r\n";
        const size_t first = url.find_first_not_of(ws);
        if (first == std::string::npos)
        {
            return std::string();
        }
        const size_t last = url.find_last_not_of(ws);
        return url.substr(first, last - first + 1);
    }

    // A stream plays or is about to: LLViewerAudio has a target (next_uri; empty after an explicit
    // stop and during a fade-out to silence) and the engine plays something or a fade runs toward it.
    inline bool streamLive(const std::string& next_uri, const std::string& playing_url, bool fading)
    {
        return !trimmed(next_uri).empty() && (!playing_url.empty() || fading);
    }

    // The parcel's music is the live stream's target: leave it untouched. The engine URL alone does
    // not count: during a fade-out to silence it still names the old stream.
    inline bool keepStream(const std::string& parcel_url, const std::string& next_uri,
                           const std::string& playing_url, bool fading)
    {
        const std::string want = trimmed(parcel_url);
        return !want.empty() && streamLive(next_uri, playing_url, fading) && trimmed(next_uri) == want;
    }

    // How long a stop waits after the agent's region changed.
    constexpr double kHandoffGraceSecs = 4.0;

    // Defer a stop: a stream is live and the agent's region changed less than the grace ago
    // (secs_since_region_change < 0: no region change seen).
    inline bool deferStop(bool stream_live, double secs_since_region_change)
    {
        return stream_live && secs_since_region_change >= 0.0
            && secs_since_region_change < kHandoffGraceSecs;
    }

    // A deferred stop fires only if nothing was decided since: the stream's target is still the one
    // it was meant to stop (a user stop, a new start or a kept stream cancels it first).
    inline bool deferredStopFires(const std::string& target_at_defer, const std::string& next_uri_now)
    {
        const std::string target = trimmed(target_at_defer);
        return !target.empty() && target == trimmed(next_uri_now);
    }
}

#endif // SL_PARCELMUSIC_H
