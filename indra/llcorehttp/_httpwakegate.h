/** Queue-owned wake lifetime. The worker alone mutates/polls/cleans native state. */
#ifndef LL_HTTPWAKEGATE_H
#define LL_HTTPWAKEGATE_H
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace LLCore
{
class HttpWakeGate
{
public:
    using Signal = bool (*)(void*) noexcept;
    bool attach(void* context, Signal signal)
    {
        std::lock_guard<std::mutex> lock(mMutex);
        if (mContext || !context || !signal) return false;
        mContext = context; mSignal = signal;
        return true;
    }
    void detach()
    {
        std::lock_guard<std::mutex> lock(mMutex);
        // Any prior signal completed before this lock. No later signal may
        // borrow the detached target; cleanup takes place AFTER unlocking.
        mContext = nullptr; mSignal = nullptr;
    }
    void signal() noexcept
    {
        try
        {
            std::lock_guard<std::mutex> lock(mMutex);
            ++mGeneration;
            if (mContext && !mSignal(mContext)) ++mFailures;
            mCondition.notify_all();
        }
        catch (...) {} // native notification never takes operation ownership
    }
    uint64_t generation()
    { std::lock_guard<std::mutex> lock(mMutex); return mGeneration; }
    uint64_t takeFailures()
    { std::lock_guard<std::mutex> lock(mMutex); const auto n=mFailures; mFailures=0; return n; }
    void wait(unsigned milliseconds, uint64_t observed)
    {
        std::unique_lock<std::mutex> lock(mMutex);
        mCondition.wait_for(lock, std::chrono::milliseconds(milliseconds),
                            [&]{ return mGeneration != observed; });
    }
private:
    std::mutex mMutex;
    std::condition_variable mCondition;
    void* mContext = nullptr;
    Signal mSignal = nullptr;
    uint64_t mGeneration = 0, mFailures = 0;
};
}
#endif
