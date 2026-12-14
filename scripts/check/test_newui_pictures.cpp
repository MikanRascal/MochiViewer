// #703 Tests for the pictures waiting to reach the GPU (indra/newview/ssrmluiwaiting.h, used by
// ssrmluiatlas.cpp). The Vulkan UI texture cache moves an upload on only while the image is bound
// (prepare, record, publish) and retires prepared work not bound in the last frame at its 1 Hz
// sweep: the Chat panel's Contacts asked for its pictures once a second, so every upload was retired
// between two asks and no friend's picture ever arrived. The atlas now keeps each waiting picture
// bound every frame until it is ready.
//   - ask() adds a picture or refreshes it (the latest ask, the largest area);
//   - forget() drops it (it reached the GPU and the atlas has it);
//   - sweep() visits every picture asked for in the last `keep` seconds and lets the rest go;
//   - the list is bounded: when full, the least recently asked picture makes room.
#include "ssrmluiwaiting.h"

#include <cstdio>
#include <string>
#include <vector>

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

struct Picture
{
    int id = 0;
};
using Waiting = sswaiting::Waiting<int, Picture>;

std::vector<int> visited(Waiting& w, double now, double keep, std::vector<float>* areas = nullptr)
{
    std::vector<int> out;
    w.sweep(now, keep,
            [&](Picture& p, float area)
            {
                out.push_back(p.id);
                if (areas)
                    areas->push_back(area);
            });
    return out;
}
bool has(const std::vector<int>& v, int id)
{
    for (int x : v)
        if (x == id)
            return true;
    return false;
}
} // namespace

int main()
{
    {
        Waiting w(8);
        expect(w.ask(1, { 1 }, 400.f, 10.0), "a picture is asked for");
        expect(w.ask(1, { 1 }, 1296.f, 10.5), "the same picture asked again");
        expect(w.size() == 1, "one entry per picture");
        std::vector<float> areas;
        const auto v = visited(w, 11.0, 3.0, &areas);
        expect(v.size() == 1 && v[0] == 1, "a picture asked for is visited (bound) at the next frame");
        expect(areas.size() == 1 && areas[0] == 1296.f, "with the largest area asked");
    }
    {
        // A once-a-second ask (Contacts) keeps it waiting and bound every frame in between.
        Waiting w(8);
        bool    every = true;
        for (int frame = 0; frame < 300; ++frame)
        {
            const double now = 100.0 + frame / 60.0;
            if (frame % 60 == 0)
                w.ask(7, { 7 }, 400.f, now);
            every = every && has(visited(w, now, 3.0), 7);
        }
        expect(every, "a picture asked once a second is bound at every frame");
    }
    {
        Waiting w(8);
        w.ask(1, { 1 }, 400.f, 0.0);
        w.ask(2, { 2 }, 400.f, 2.5);
        const auto v = visited(w, 3.5, 3.0);
        expect(!has(v, 1) && has(v, 2), "nobody asked for 3 s: let go; asked 1 s ago: kept");
        expect(w.size() == 1, "the one let go is gone");
        expect(visited(w, 10.0, 3.0).empty() && w.size() == 0, "all let go once nobody asks");
    }
    {
        Waiting w(8);
        w.ask(1, { 1 }, 400.f, 0.0);
        w.ask(2, { 2 }, 400.f, 0.0);
        w.forget(1);
        w.forget(42); // never asked: nothing happens
        const auto v = visited(w, 0.1, 3.0);
        expect(!has(v, 1) && has(v, 2) && w.size() == 1, "forget() drops a picture that reached the GPU");
    }
    {
        Waiting w(3);
        w.ask(1, { 1 }, 400.f, 1.0);
        w.ask(2, { 2 }, 400.f, 2.0);
        w.ask(3, { 3 }, 400.f, 3.0);
        w.ask(1, { 1 }, 400.f, 4.0); // asked again: now the most recent
        expect(w.ask(4, { 4 }, 400.f, 5.0), "a picture asked for when the list is full");
        const auto v = visited(w, 5.0, 10.0);
        expect(w.size() == 3, "the list stays bounded");
        expect(!has(v, 2) && has(v, 1) && has(v, 3) && has(v, 4), "the least recently asked picture made room");
    }
    {
        Waiting w(0);
        expect(!w.ask(1, { 1 }, 400.f, 0.0) && w.size() == 0, "a list with no room takes nothing");
    }
    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("waiting picture tests pass\n");
    return 0;
}
