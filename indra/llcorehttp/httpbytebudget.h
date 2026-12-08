/** Bounded retained HTTP storage. Counts requested allocation capacity, not RSS. */
#ifndef LL_HTTPBYTEBUDGET_H
#define LL_HTTPBYTEBUDGET_H

#include <array>
#include <atomic>
#include <cstddef>
#include <limits>
#include <memory>
#include <new>

namespace LLCore
{
class HttpBudgetExhausted final : public std::bad_alloc {};

class HttpByteCredit
{
public:
    enum class Lane : unsigned { Data, Control, Shutdown };
    static constexpr size_t DATA_BYTES = 512 * 1024 * 1024;
    static constexpr size_t CONTROL_BYTES = 1024 * 1024;
    static constexpr size_t SHUTDOWN_BYTES = 16 * 1024;
    explicit HttpByteCredit(Lane lane = Lane::Data) noexcept : mLane(lane) {}
    HttpByteCredit(const HttpByteCredit&) = delete;
    HttpByteCredit& operator=(const HttpByteCredit&) = delete;
    ~HttpByteCredit() { shrink(mBytes); }
    void setLane(Lane lane) noexcept { if (!mBytes) mLane = lane; }
    size_t bytes() const noexcept { return mBytes; }
    static size_t capacity(Lane lane) noexcept
    {
        return lane == Lane::Data ? DATA_BYTES : lane == Lane::Control ? CONTROL_BYTES : SHUTDOWN_BYTES;
    }
    static size_t used(Lane lane = Lane::Data) noexcept
    { return sBytes[static_cast<unsigned>(lane)].load(std::memory_order_relaxed); }
    bool grow(size_t amount) noexcept
    {
        auto& counter = sBytes[static_cast<unsigned>(mLane)];
        const size_t limit = capacity(mLane);
        size_t usedBytes = counter.load(std::memory_order_relaxed);
        while (usedBytes <= limit && amount <= limit - usedBytes)
        {
            if (counter.compare_exchange_weak(usedBytes, usedBytes + amount, std::memory_order_relaxed))
            {
                mBytes += amount;
                return true;
            }
        }
        return false;
    }
    void shrink(size_t amount) noexcept
    {
        if (!amount) return;
        mBytes -= amount;
        sBytes[static_cast<unsigned>(mLane)].fetch_sub(amount, std::memory_order_relaxed);
    }
    bool resize(size_t amount) noexcept
    {
        if (amount >= mBytes) return grow(amount - mBytes);
        shrink(mBytes - amount);
        return true;
    }
    class Growth
    {
    public:
        Growth(HttpByteCredit& credit, size_t amount) : mCredit(credit), mAmount(amount)
        { if (!credit.grow(amount)) throw HttpBudgetExhausted(); }
        Growth(const Growth&) = delete;
        Growth& operator=(const Growth&) = delete;
        ~Growth() { if (mAmount) mCredit.shrink(mAmount); }
        void commit() noexcept { mAmount = 0; }
    private:
        HttpByteCredit& mCredit;
        size_t mAmount;
    };
private:
    inline static std::array<std::atomic<size_t>, 3> sBytes{};
    Lane mLane;
    size_t mBytes = 0;
};

// The allocator sees the vector's exact requested capacity, including both old
// and replacement storage during reallocation. Enabling a previously source-
// owned container charges its existing capacity once before network admission.
template<class T> class HttpBudgetAllocator
{
    template<class> friend class HttpBudgetAllocator;
public:
    using value_type = T;
    HttpBudgetAllocator() noexcept = default;
    HttpBudgetAllocator(HttpByteCredit* credit, const std::atomic<bool>* enabled) noexcept
        : mCredit(credit), mEnabled(enabled) {}
    template<class U> HttpBudgetAllocator(const HttpBudgetAllocator<U>& other) noexcept
        : mCredit(other.mCredit), mEnabled(other.mEnabled) {}
    T* allocate(size_t count)
    {
        if (count > (std::numeric_limits<size_t>::max)() / sizeof(T)) throw std::bad_array_new_length();
        const size_t bytes = count * sizeof(T);
        const bool charged = mEnabled && mEnabled->load(std::memory_order_relaxed);
        if (charged && !mCredit->grow(bytes)) throw HttpBudgetExhausted();
        try { return std::allocator<T>{}.allocate(count); }
        catch (...) { if (charged) mCredit->shrink(bytes); throw; }
    }
    void deallocate(T* allocation, size_t count) noexcept
    {
        std::allocator<T>{}.deallocate(allocation, count);
        if (mEnabled && mEnabled->load(std::memory_order_relaxed)) mCredit->shrink(count * sizeof(T));
    }
    template<class U> bool operator==(const HttpBudgetAllocator<U>& other) const noexcept
    { return mCredit == other.mCredit && mEnabled == other.mEnabled; }
    template<class U> bool operator!=(const HttpBudgetAllocator<U>& other) const noexcept
    { return !(*this == other); }
private:
    HttpByteCredit* mCredit = nullptr;
    const std::atomic<bool>* mEnabled = nullptr;
};
}
#endif
