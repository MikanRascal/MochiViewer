// #703 Tests for the RmlUi backend's shader slots (indra/newview/vkgfx/ssrmluishaderslots.h, used by
// ssrmluivk.cpp's CompileShader / ReleaseShader). In-game the Chat panel's Contacts discs were
// refused ("Could not generate decorator element data: div.pic < div#contactOption-N.krow" for every
// row) because each llimage(... solid) icon took a slot of its own, all with the same bytes, and a
// session filled them.
//   - identical shader data shares one slot, counted: a thousand solid icons take one slot;
//   - different data takes its own slot; the table refuses (npos) only when every slot is taken;
//   - a shared slot retires only with its last user; a retiring slot (the backend still holds it
//     until the GPU is done with it) is neither reused nor revived;
//   - clear() (the backend hides) drops every user.
#include "ssrmluishaderslots.h"

#include <cstdio>
#include <string>

namespace
{
int gFailures = 0;
void expect(bool ok, const std::string& what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what.c_str());
        ++gFailures;
    }
}

struct alignas(16) Data
{
    float    p[4]{};
    unsigned flags[4]{};
};
Data solid()
{
    Data d;
    d.flags[0] = 4;
    return d;
}
Data gradient(float hue)
{
    Data d;
    d.flags[0] = 1;
    d.p[0]     = hue;
    return d;
}

constexpr size_t kN = 8;
using Slots = ssshaderslots::Slots<Data, kN>;

// The backend's own record of a slot: held from compile until the GPU is done after the release.
struct Backend
{
    bool held[kN]{};
    auto busy()
    {
        return [this](size_t i) { return held[i]; };
    }
    size_t compile(Slots& s, const Data& d, bool* shared = nullptr)
    {
        const size_t slot = s.acquire(d, busy(), shared);
        if (slot != Slots::npos)
            held[slot] = true;
        return slot;
    }
};
} // namespace

int main()
{
    {
        Slots   s;
        Backend b;
        bool    shared = true;
        const size_t first = b.compile(s, solid(), &shared);
        expect(first == 0 && !shared, "the first solid icon takes slot 0, not shared");
        bool all = true;
        for (int i = 0; i < 1000; ++i)
            all = all && b.compile(s, solid(), &shared) == first && shared;
        expect(all, "a thousand more solid icons share that one slot");
        expect(s.users(first) == 1001, "the slot counts its 1001 users");
        size_t taken = 0;
        for (size_t i = 0; i < kN; ++i)
            taken += s.users(i) ? 1 : 0;
        expect(taken == 1, "one slot in use for all the solid icons");
    }
    {
        Slots   s;
        Backend b;
        const size_t a = b.compile(s, gradient(10.f)), c = b.compile(s, gradient(200.f));
        expect(a != c && a != Slots::npos && c != Slots::npos, "two different discs take two slots");
        bool shared = false;
        expect(b.compile(s, gradient(10.f), &shared) == a && shared, "the same disc again (one person, column and Contacts) shares");
    }
    {
        Slots   s;
        Backend b;
        size_t last = 0;
        for (size_t i = 0; i < kN; ++i)
            last = b.compile(s, gradient(float(i)));
        expect(last == kN - 1, "N different gradients fill the N slots");
        expect(b.compile(s, gradient(99.f)) == Slots::npos, "the next different one is refused");
        bool shared = false;
        expect(b.compile(s, gradient(3.f), &shared) == 3 && shared, "an existing one is still shared when the table is full");
    }
    {
        Slots   s;
        Backend b;
        const size_t slot = b.compile(s, solid());
        b.compile(s, solid());
        expect(!s.release(slot), "a shared slot keeps going after one of its two users releases it");
        expect(s.users(slot) == 1, "one user left");
        expect(s.release(slot), "the last user's release retires the slot");
        expect(!s.release(slot), "a release of a retired slot is ignored");
        expect(!s.release(kN + 5), "a release past the table is ignored");
        // The backend still holds the retiring slot (the GPU may read it this frame).
        bool shared = true;
        const size_t again = b.compile(s, solid(), &shared);
        expect(again != slot && !shared, "a retiring slot is neither revived nor reused");
        b.held[slot] = false; // the GPU is done: the backend frees it
        const size_t other = b.compile(s, gradient(1.f));
        expect(other == slot, "a freed slot is reused");
    }
    {
        Slots   s;
        Backend b;
        b.compile(s, solid());
        b.compile(s, gradient(5.f));
        s.clear();
        bool none = true;
        for (size_t i = 0; i < kN; ++i)
            none = none && s.users(i) == 0;
        expect(none, "clear() drops every user");
        expect(s.users(kN + 1) == 0, "users() past the table is 0");
    }
    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("shader slot tests pass\n");
    return 0;
}
