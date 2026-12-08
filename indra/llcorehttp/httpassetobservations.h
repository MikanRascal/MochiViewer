/** Bounded last-native-info snapshots; not exact open-wire streams. */
#ifndef LL_HTTPASSETOBSERVATIONS_H
#define LL_HTTPASSETOBSERVATIONS_H
#include <array>
#include <cstdint>
namespace LLCore { namespace AssetTrial {
struct ActiveSamples
{
    // At most 32 classes * 256 native operations. This is bounded snapshot
    // storage only, not retained connection history. 50% hash load at that bound.
    static constexpr unsigned Capacity = 16384;
    struct Slot { int64_t id = 0; uint32_t generation = 0; };
    std::array<Slot, Capacity> ids{};
    std::array<uint64_t, 32> h2{}, peak{}, unknownProtocolSamples{}, unknownIdSamples{};
    uint32_t generation = 0;
    unsigned connections = 0, capacityUnknown = 0;
    void begin() noexcept
    {
        if (++generation == 0) { for (auto& slot : ids) slot.generation = 0; generation = 1; }
        h2.fill(0); connections = capacityUnknown = 0;
    }
    void observe(unsigned classId, bool nativeActive, bool protocolOk, bool h2Protocol,
                 bool idOk, int64_t connectionId) noexcept
    {
        if (!nativeActive || classId >= h2.size()) return; // never count a policy-queued operation
        if (!generation) { ++capacityUnknown; return; }
        if (!protocolOk) ++unknownProtocolSamples[classId];
        else if (h2Protocol) ++h2[classId];
        if (!idOk || connectionId < 0) { ++unknownIdSamples[classId]; return; }
        const uint64_t mixed = uint64_t(connectionId) * 11400714819323198485ULL;
        const unsigned start = unsigned((mixed >> 32) & (Capacity - 1));
        for (unsigned offset = 0; offset < Capacity; ++offset)
        {
            auto& slot = ids[(start + offset) & (Capacity - 1)];
            if (slot.generation != generation)
            { slot = {connectionId, generation}; ++connections; return; }
            if (slot.id == connectionId) return;
        }
        ++capacityUnknown; // explicit incomplete sample, never a fabricated zero
    }
    void finish() noexcept
    { for (unsigned i = 0; i < h2.size(); ++i) if (h2[i] > peak[i]) peak[i] = h2[i]; }
};
}}
#endif
