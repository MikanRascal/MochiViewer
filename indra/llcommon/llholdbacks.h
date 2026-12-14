/**
 * @file llholdbacks.h
 * @brief The one registry of memory hold-backs (features running reduced to save memory).
 *
 * Owners (the VRAM ladder, GI, the visibility queue, the memory governor's responses) call
 * set() when a hold-back starts or changes and clear() when it ends -- on transitions only,
 * never per frame. The Settings window reads visible() at its own refresh; with nothing held,
 * active() is one relaxed atomic load. Thread-safe (owners may run off the main thread).
 * The model and its display rule: llholdbackmodel.h.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * $/LicenseInfo$
 */
#pragma once

#include "llholdbackmodel.h"
#include "llpreprocessor.h"

namespace LLHoldBacks
{
using Entry = llholdback::Entry;
using Reason = llholdback::Reason;

LL_COMMON_API void set(const Entry& entry);
LL_COMMON_API void clear(const std::string& id);
LL_COMMON_API void clearPrefix(const std::string& prefix);
// Anything to show (held, or still lingering after a restore)? One atomic load.
LL_COMMON_API bool active();
// The entries to show now, held first. Drops expired ones.
LL_COMMON_API std::vector<Entry> visible();
// Bumped on every visible change (a cheap "did anything change" for the UI).
LL_COMMON_API uint64_t generation();
// The clock the registry uses (seconds; LLTimer::getTotalSeconds).
LL_COMMON_API double now();
} // namespace LLHoldBacks
