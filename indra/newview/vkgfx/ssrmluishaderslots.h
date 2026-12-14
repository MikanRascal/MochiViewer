// #703 The RmlUi backend's shader slots (ssrmluivk.cpp: gradients and llimage(... solid) icons).
// One slot per distinct shader: every solid icon compiles the same bytes (the colour through the
// image's alpha) and one person's disc is the same gradient in the column and in Contacts, so equal
// data shares its slot and counts its users; the slot retires only with its last user. With a slot
// per icon a session ran out and every later gradient was refused (the Contacts discs never drew).
// std-only, tested by scripts/check/test_newui_shaderslots.cpp.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace ssshaderslots
{
template <class Data, size_t N>
class Slots
{
    static_assert(std::is_trivially_copyable<Data>::value, "slots compare and copy shader data as bytes");

public:
    static constexpr size_t npos = static_cast<size_t>(-1);

    // The slot for `data`: one in use with the same bytes (one more user, *shared true), else the
    // first slot with no users that `busy(i)` (the backend still holds slot i, e.g. a retiring shader
    // the GPU may read) does not hold. npos: every slot taken.
    template <class Busy>
    size_t acquire(const Data& data, Busy&& busy, bool* shared = nullptr)
    {
        for (size_t i = 0; i < N; ++i)
            if (mUsers[i] && mUsers[i] < UINT32_MAX && std::memcmp(&mData[i], &data, sizeof(Data)) == 0)
            {
                ++mUsers[i];
                if (shared)
                    *shared = true;
                return i;
            }
        for (size_t i = 0; i < N; ++i)
            if (!mUsers[i] && !busy(i))
            {
                std::memcpy(&mData[i], &data, sizeof(Data));
                mUsers[i] = 1;
                if (shared)
                    *shared = false;
                return i;
            }
        return npos;
    }
    // One user less. True when that was the last: the slot retires.
    bool release(size_t i)
    {
        if (i >= N || !mUsers[i])
            return false;
        return --mUsers[i] == 0;
    }
    void     clear() { mUsers.fill(0); }
    uint32_t users(size_t i) const { return i < N ? mUsers[i] : 0; }

private:
    std::array<Data, N>     mData{};
    std::array<uint32_t, N> mUsers{};
};
} // namespace ssshaderslots
