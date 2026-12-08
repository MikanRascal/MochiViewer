// #703 Pictures asked for that are not on the GPU yet (ssrmluiatlas.cpp, viewerImageSource).
// The Vulkan UI texture cache moves an upload on only while the image is bound (prepare, record,
// publish) and retires prepared work not bound in the last frame at its 1 Hz sweep
// (llrendervkbackend.cpp). A panel asking once a second (the Chat panel's Contacts) had every
// upload retired between two asks: no picture ever arrived. The atlas keeps each waiting picture
// here and binds it every frame (sweep) until it reaches the GPU (forget); one nobody asked for
// in `keep` seconds is let go, and the list is bounded (the least recently asked makes room).
// std-only, tested by scripts/check/test_newui_pictures.cpp.
#pragma once

#include <cstddef>
#include <new>
#include <utility>
#include <vector>

namespace sswaiting
{
template <class Key, class Value>
class Waiting
{
public:
    explicit Waiting(size_t room) : mRoom(room) {}

    // Asked for now: added, or its latest ask and largest area kept. False: no room (or no memory).
    bool ask(const Key& key, Value value, float area, double now)
    {
        for (auto& item : mItems)
            if (item.key == key)
            {
                item.asked = now;
                if (area > item.area)
                    item.area = area;
                return true;
            }
        if (!mRoom)
            return false;
        try
        {
            if (mItems.size() < mRoom)
            {
                mItems.push_back({ key, std::move(value), area, now });
                return true;
            }
        }
        catch (const std::bad_alloc&)
        {
            return false;
        }
        size_t oldest = 0;
        for (size_t i = 1; i < mItems.size(); ++i)
            if (mItems[i].asked < mItems[oldest].asked)
                oldest = i;
        mItems[oldest] = { key, std::move(value), area, now };
        return true;
    }
    // It reached the GPU: no longer waiting.
    void forget(const Key& key)
    {
        for (size_t i = 0; i < mItems.size(); ++i)
            if (mItems[i].key == key)
            {
                mItems[i] = std::move(mItems.back());
                mItems.pop_back();
                return;
            }
    }
    // Every frame: let go of what nobody asked for in `keep` seconds, visit (bind) the rest.
    template <class Visit>
    void sweep(double now, double keep, Visit&& visit)
    {
        for (size_t i = 0; i < mItems.size();)
        {
            if (!(now - mItems[i].asked <= keep))
            {
                mItems[i] = std::move(mItems.back());
                mItems.pop_back();
                continue;
            }
            visit(mItems[i].value, mItems[i].area);
            ++i;
        }
    }
    size_t size() const { return mItems.size(); }
    // Each waiting picture (for the log): its value and when it was last asked for.
    template <class Visit>
    void each(Visit&& visit) const
    {
        for (const auto& item : mItems)
            visit(item.value, item.asked);
    }
    void   clear() { mItems.clear(); }

private:
    struct Item
    {
        Key    key;
        Value  value;
        float  area  = 0.f;
        double asked = 0.0;
    };
    size_t            mRoom = 0;
    std::vector<Item> mItems;
};
} // namespace sswaiting
