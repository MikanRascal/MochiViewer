/**
 * @file llholdbackmodel.h
 * @brief Memory hold-backs: what the viewer is running reduced right now to save memory.
 *
 * Plain C++ (no viewer types), so the CPU checks and the offscreen render fixture use the
 * same code as the viewer. LLHoldBacks (llholdbacks.h) is the process-wide instance.
 *
 * A HOLD-BACK is a soft, temporary effective cap (memory rule, 2026-10-05): a feature is held
 * off or reduced below the user's setting because video memory (VRAM), system memory (RAM)
 * or an allocation ran short. The saved setting is never touched; the owner restores the
 * feature with its own hysteresis. The owner reports state CHANGES only (set on entering or
 * changing, clear on leaving); the Settings window reads the snapshot at its normal refresh.
 *
 * Display rule (no flicker): an entry stays visible for at least kMinShowSecs after it first
 * appeared and kLingerSecs after it was cleared; set again while still visible it carries on
 * with its original start time, so a hold-back that toggles reads as one steady note.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * $/LicenseInfo$
 */
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace llholdback
{
enum class Reason : uint8_t
{
    Vram,        // video memory budget
    Ram,         // system memory
    Allocation,  // an allocation was refused (device or host)
};

struct Entry
{
    std::string id;                    // stable key: "gi", "vram.probes", ...
    std::string feature;               // what the user knows it as: "Global illumination"
    std::vector<std::string> settings; // setting keys whose rows carry the note
    std::string effective;             // what runs now: "held off", "1/2 resolution", "256 m"
    std::string restore;               // when it comes back: "retrying every 30 s", ...
    Reason reason = Reason::Vram;
    bool off = false;                  // held off entirely (else running reduced)
    // Filled by the model:
    double since = 0.0;                // first set (seconds, the model's clock)
    double releasedAt = -1.0;          // cleared at (< 0: still held)
    bool released() const { return releasedAt >= 0.0; }
};

class Model
{
public:
    static constexpr double kMinShowSecs = 5.0;
    static constexpr double kLingerSecs = 3.0;

    // Enter or change a hold-back. Returns true when anything visible changed.
    bool set(const Entry& in, double now)
    {
        for (auto& e : mEntries)
            if (e.id == in.id)
            {
                const bool same = !e.released() && e.feature == in.feature && e.settings == in.settings &&
                                  e.effective == in.effective && e.restore == in.restore && e.reason == in.reason &&
                                  e.off == in.off;
                if (same)
                    return false;
                // Still visible: keep the original start (one steady note). Released and past its
                // display time (not pruned yet: nobody looked): a new hold-back.
                const double since = e.released() && now >= visibleUntil(e) ? now : e.since;
                e = in;
                e.since = since;
                e.releasedAt = -1.0;
                ++mGeneration;
                return true;
            }
        Entry e = in;
        e.since = now;
        e.releasedAt = -1.0;
        mEntries.push_back(std::move(e));
        ++mGeneration;
        return true;
    }
    // Leave a hold-back (the feature is restored). The note lingers (see the class comment).
    bool clear(const std::string& id, double now)
    {
        for (auto& e : mEntries)
            if (e.id == id && !e.released())
            {
                e.releasedAt = now;
                ++mGeneration;
                return true;
            }
        return false;
    }
    // Clear every entry whose id starts with prefix (an owner that publishes a set at once).
    bool clearPrefix(const std::string& prefix, double now)
    {
        bool any = false;
        for (auto& e : mEntries)
            if (!e.released() && e.id.compare(0, prefix.size(), prefix) == 0)
            {
                e.releasedAt = now;
                any = true;
            }
        if (any)
            ++mGeneration;
        return any;
    }
    static double visibleUntil(const Entry& e)
    {
        return e.released() ? std::max(e.since + kMinShowSecs, e.releasedAt + kLingerSecs) : 1.0e300;
    }
    // Drop entries past their display time. Returns true when one was dropped.
    bool prune(double now)
    {
        const size_t before = mEntries.size();
        mEntries.erase(std::remove_if(mEntries.begin(), mEntries.end(),
                                      [now](const Entry& e) { return now >= visibleUntil(e); }),
                       mEntries.end());
        if (mEntries.size() != before)
            ++mGeneration;
        return mEntries.size() != before;
    }
    // What to show: held entries first (oldest first), then the ones restoring.
    std::vector<Entry> visible(double now) const
    {
        std::vector<Entry> out;
        for (const auto& e : mEntries)
            if (now < visibleUntil(e))
            {
                out.push_back(e);
                // Released inside its minimum display time: it still reads as held, so a quick
                // clear and re-set never flips the note to "restoring" and back.
                if (e.released() && now < e.since + kMinShowSecs)
                    out.back().releasedAt = -1.0;
            }
        std::stable_sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) {
            if (a.released() != b.released())
                return !a.released();
            return a.since < b.since;
        });
        return out;
    }
    bool empty() const { return mEntries.empty(); }
    size_t size() const { return mEntries.size(); }
    uint64_t generation() const { return mGeneration; }

private:
    std::vector<Entry> mEntries;
    uint64_t mGeneration = 0;
};

} // namespace llholdback
