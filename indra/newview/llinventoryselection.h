// UUID-based visible-row selection. Independent of the row pool, inventory model and UI toolkit.
#pragma once

#include <algorithm>
#include <set>
#include <vector>

template<class Id>
class LLInventorySelection
{
public:
    using Set = std::set<Id>;
    const Set& ids() const { return mIds; }
    const Id& anchor() const { return mAnchor; }
    const Id& focus() const { return mFocus; }
    bool contains(const Id& id) const { return mIds.count(id) != 0; }

    int focusIndex(const std::vector<Id>& order) const { return index(order, mFocus); }

    void select(const std::vector<Id>& order, int at, bool control = false, bool shift = false)
    {
        if (at < 0 || at >= int(order.size())) return;
        const Id id = order[size_t(at)];
        if (shift)
        {
            int start = index(order, mAnchor);
            if (start < 0) { start = at; mAnchor = id; }
            if (!control) mIds.clear();
            const auto bounds = std::minmax(start, at);
            for (int i = bounds.first; i <= bounds.second; ++i) mIds.insert(order[size_t(i)]);
        }
        else
        {
            if (!control) mIds.clear();
            if (control && contains(id)) mIds.erase(id);
            else mIds.insert(id);
            mAnchor = id;
        }
        mFocus = id;
    }

    // Ctrl+navigation moves focus without changing the set or the range anchor.
    void navigate(const std::vector<Id>& order, int at, bool control, bool shift)
    {
        if (at < 0 || at >= int(order.size())) return;
        if (control && !shift) mFocus = order[size_t(at)];
        else select(order, at, control, shift);
    }

    void selectAll(const std::vector<Id>& order)
    {
        mIds = Set(order.begin(), order.end());
        if (order.empty()) { mAnchor = Id(); mFocus = Id(); return; }
        if (index(order, mAnchor) < 0) mAnchor = order.front();
        if (index(order, mFocus) < 0) mFocus = mAnchor;
    }

    // A rebuild can reorder rows or remove them. Never transfer selection to another index.
    void reconcile(const std::vector<Id>& order)
    {
        const Set visible(order.begin(), order.end());
        for (auto it = mIds.begin(); it != mIds.end(); )
            if (!visible.count(*it)) it = mIds.erase(it); else ++it;
        if (!visible.count(mAnchor)) mAnchor = Id();
        if (!visible.count(mFocus))
        {
            mFocus = Id();
            for (const Id& id : order) if (contains(id)) { mFocus = id; break; }
        }
        if (mAnchor == Id() && mFocus != Id()) mAnchor = mFocus;
    }

    static int index(const std::vector<Id>& order, const Id& id)
    {
        const auto found = std::find(order.begin(), order.end(), id);
        return found == order.end() ? -1 : int(found - order.begin());
    }

private:
    Set mIds;
    Id mAnchor{}, mFocus{};
};
