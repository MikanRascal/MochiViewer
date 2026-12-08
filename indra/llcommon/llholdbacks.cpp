/**
 * @file llholdbacks.cpp
 * @brief The memory hold-back registry (see llholdbacks.h).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * $/LicenseInfo$
 */
#include "linden_common.h"

#include "llholdbacks.h"
#include "lltimer.h"

#include <atomic>
#include <mutex>

namespace
{
struct Registry
{
    std::mutex lock;
    llholdback::Model model;
    std::atomic<bool> active { false };
    std::atomic<uint64_t> generation { 0 };
    void publish()
    {
        active.store(!model.empty(), std::memory_order_relaxed);
        generation.store(model.generation(), std::memory_order_relaxed);
    }
};
Registry& registry()
{
    static Registry r;   // function-local: constructed on first use, from any thread
    return r;
}
} // namespace

namespace LLHoldBacks
{
double now() { return LLTimer::getTotalSeconds().value(); }

void set(const Entry& entry)
{
    auto& r = registry();
    std::lock_guard<std::mutex> guard(r.lock);
    if (r.model.set(entry, now()))
        LL_INFOS("HoldBack") << "held: " << entry.feature << " -> " << entry.effective << " ("
                             << (entry.reason == Reason::Ram ? "RAM" : entry.reason == Reason::Allocation ? "allocation" : "VRAM")
                             << "; " << entry.restore << ")" << LL_ENDL;
    r.publish();
}

void clear(const std::string& id)
{
    auto& r = registry();
    if (!r.active.load(std::memory_order_relaxed))
        return;
    std::lock_guard<std::mutex> guard(r.lock);
    if (r.model.clear(id, now()))
        LL_INFOS("HoldBack") << "restored: " << id << LL_ENDL;
    r.publish();
}

void clearPrefix(const std::string& prefix)
{
    auto& r = registry();
    if (!r.active.load(std::memory_order_relaxed))
        return;
    std::lock_guard<std::mutex> guard(r.lock);
    r.model.clearPrefix(prefix, now());
    r.publish();
}

bool active() { return registry().active.load(std::memory_order_relaxed); }

std::vector<Entry> visible()
{
    auto& r = registry();
    if (!r.active.load(std::memory_order_relaxed))
        return {};
    std::lock_guard<std::mutex> guard(r.lock);
    const double t = now();
    r.model.prune(t);
    r.publish();
    return r.model.visible(t);
}

uint64_t generation() { return registry().generation.load(std::memory_order_relaxed); }
} // namespace LLHoldBacks
