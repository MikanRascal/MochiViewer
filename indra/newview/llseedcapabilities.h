// Bounded main-thread seed admission/retry state (#1731). No URL or allocation.
#ifndef LL_LLSEEDCAPABILITIES_H
#define LL_LLSEEDCAPABILITIES_H
#include <array>
#include <cstdint>
#include <limits>
#include <string_view>

namespace LLSeedCapabilities
{
inline constexpr unsigned MAX_ATTEMPTS = 30;
inline constexpr unsigned MAX_START_FAILURES = 3;
inline constexpr std::uint64_t BUDGET_USEC = 60'000'000;
inline constexpr unsigned ATTEMPT_TIMEOUT_SEC = 15;
inline constexpr unsigned MAX_CAPS = 128;
inline constexpr unsigned MAX_URL_BYTES = 4096;
inline constexpr unsigned MAX_WORKERS = 256;

class WorkerTable
{
public:
    bool acquire(std::uint64_t serial) noexcept
    {
        if (!serial) return false;
        for (auto entry : mSlots) if (entry == serial) return false;
        for (auto& entry : mSlots) if (!entry) { entry = serial; return true; }
        return false;
    }
    void release(std::uint64_t serial) noexcept
    {
        for (auto& entry : mSlots) if (entry == serial) { entry = 0; return; }
    }
private:
    std::array<std::uint64_t, MAX_WORKERS> mSlots{};
};

// Every non-agent region consumer must be represented here. The source audit
// and fixture keep the indirect object/media/voice/terrain/pathfinding users.
inline constexpr std::string_view CHILD_CAPS[] = {
    "AgentState", "AvatarRenderInfo", "EventQueueGet", "GetDisplayNames",
    "GetMetadata", "GetObjectCost", "GetObjectPhysicsData", "InterestList",
    "ModifyRegion", "NavMeshGenerationStatus", "ObjectMedia", "ObjectMediaNavigate",
    "ParcelPropertiesUpdate", "ProvisionVoiceAccountRequest", "RemoteParcelRequest",
    "RenderMaterials", "RequestTaskInventory", "RetrieveNavMeshSrc",
    "SimulatorFeatures", "UntrustedSimulatorMessage", "UpdateScriptTask",
    "ViewerAsset", "VoiceSignalingRequest"
};
inline constexpr std::string_view CHILD_CRITICAL[] = {
    "EventQueueGet", "SimulatorFeatures", "UntrustedSimulatorMessage"
};
enum class Shape { None, Child, Full };
enum class Result { Success, Retry, SubsetUnsupported, Fatal };
enum class Completion { Stale, RetryLater, Upgrade, Publish, Stopped };
template<class HasValidURL>
Result validateGrant(Shape shape, bool mapOkay, unsigned count, HasValidURL hasURL)
{
    if (!mapOkay || !count || count > MAX_CAPS)
        return shape == Shape::Child ? Result::SubsetUnsupported : Result::Retry;
    if (shape == Shape::Child)
    {
        for (auto name : CHILD_CRITICAL) if (!hasURL(name)) return Result::SubsetUnsupported;
    }
    // Optional capabilities vary across grids. An explicit full request may
    // omit unsupported features, but cannot be ready without event delivery.
    else if (!hasURL("EventQueueGet")) return Result::Retry;
    return Result::Success;
}
struct Ticket
{
    std::uint64_t generation = 0;
    unsigned sequence = 0;
    Shape shape = Shape::None;
    bool critical = false;
    unsigned timeoutSec = 0;
    explicit operator bool() const noexcept { return shape != Shape::None; }
};
inline std::uint64_t after(std::uint64_t now, std::uint64_t delay) noexcept
{
    constexpr auto limit = (std::numeric_limits<std::uint64_t>::max)();
    return delay > limit - now ? limit : now + delay;
}
inline std::uint64_t retryDelay(unsigned failures) noexcept
{
    const auto exponent = failures > 4 ? 3 : failures ? failures - 1 : 0;
    return 250'000ULL << exponent;
}

class Client
{
public:
    void newSeed(std::uint64_t generation, std::uint64_t now, bool agent) noexcept
    {
        mGeneration = generation;
        mLive = generation != 0;
        mWantedFull = agent;
        mPromoted = agent;
        mGranted = Shape::None;
        mPending = mLive;
        mStopped = false;
        mAttempts = mStartFailures = 0;
        mStartedAt = mNextDue = now;
        mDeadline = after(now, BUDGET_USEC);
        // Retain the previous worker/flight until cancellation retires it.
        // New generation cannot submit concurrently with an old one.
    }
    void promote(std::uint64_t now) noexcept
    {
        if (mGranted == Shape::Full || mPromoted) return;
        mPromoted = mWantedFull = true;
        if (!mLive) return;
        mPending = true;
        mStopped = false;
        mAttempts = mStartFailures = 0;
        mStartedAt = mNextDue = now;
        mDeadline = after(now, BUDGET_USEC);
    }
    bool acquireWorker(std::uint64_t serial, std::uint64_t now) noexcept
    {
        if (mWorker || !due(now) || !serial) return false;
        mWorker = serial;
        return true;
    }
    void releaseWorker(std::uint64_t serial) noexcept
    {
        if (mWorker == serial)
        {
            mWorker = 0;
            mInFlight = false;
        }
    }
    bool ownsWorker(std::uint64_t serial) const noexcept { return mWorker == serial && serial != 0; }
    void defer(std::uint64_t now) noexcept { mNextDue = after(now, 250'000); }
    void startFailed(std::uint64_t serial, std::uint64_t now, bool allocation) noexcept
    {
        if (!ownsWorker(serial)) return;
        mWorker = 0;
        if (!allocation || ++mStartFailures >= MAX_START_FAILURES) stop();
        else mNextDue = after(now, 250'000);
    }
    Ticket begin(std::uint64_t now, bool agent) noexcept
    {
        if (agent) promote(now);
        if (!due(now) || mInFlight) return {};
        ++mAttempts;
        mActive = {mGeneration, ++mSequence, mWantedFull ? Shape::Full : Shape::Child, agent,
            static_cast<unsigned>((mDeadline - now + 999'999) / 1'000'000)};
        if (mActive.timeoutSec > ATTEMPT_TIMEOUT_SEC) mActive.timeoutSec = ATTEMPT_TIMEOUT_SEC;
        mInFlight = true;
        return mActive;
    }
    bool current(const Ticket& ticket) const noexcept
    {
        return mLive && mInFlight && ticket.generation == mGeneration &&
            ticket.generation == mActive.generation && ticket.sequence == mActive.sequence;
    }
    bool upgradePending(const Ticket& ticket) const noexcept
    {
        return current(ticket) && ticket.shape == Shape::Child && mWantedFull;
    }
    Completion finish(const Ticket& ticket, Result result, std::uint64_t now) noexcept
    {
        if (!mInFlight || ticket.generation != mActive.generation || ticket.sequence != mActive.sequence)
            return Completion::Stale;
        mInFlight = false;
        if (!mLive || ticket.generation != mGeneration) return Completion::Stale;
        if (expired(now)) { stop(); return Completion::Stopped; }
        if (result == Result::Fatal) { stop(); return Completion::Stopped; }
        if (ticket.shape == Shape::Child && mWantedFull)
        {
            mNextDue = now;
            return Completion::Upgrade;
        }
        if (result == Result::Success)
        {
            mGranted = ticket.shape;
            mPending = false;
            return Completion::Publish;
        }
        if (mAttempts >= MAX_ATTEMPTS)
        {
            stop();
            return Completion::Stopped;
        }
        if (ticket.shape == Shape::Child && result == Result::SubsetUnsupported) mWantedFull = true;
        mNextDue = after(now, retryDelay(mAttempts));
        return Completion::RetryLater;
    }
    bool due(std::uint64_t now) noexcept
    {
        if (!pending()) return false;
        if (mInFlight)
        {
            if (expired(now)) stop();
            return false;
        }
        if (expired(now) || mAttempts >= MAX_ATTEMPTS) { stop(); return false; }
        return now >= mNextDue;
    }
    bool expired(std::uint64_t now) const noexcept { return now < mStartedAt || now >= mDeadline; }
    void stop() noexcept { mStopped = true; mPending = false; }
    void retire() noexcept { mLive = false; stop(); }
    bool pending() const noexcept { return mLive && mPending && !mStopped; }
    bool live() const noexcept { return mLive; }
    bool stopped() const noexcept { return mStopped; }
    bool full() const noexcept { return mGranted == Shape::Full; }
    bool wantedFull() const noexcept { return mWantedFull; }
    bool inFlight() const noexcept { return mInFlight; }
    unsigned attempts() const noexcept { return mAttempts; }
    std::uint64_t nextDue() const noexcept { return mNextDue; }
    std::uint64_t generation() const noexcept { return mGeneration; }
private:
    std::uint64_t mGeneration = 0, mWorker = 0, mStartedAt = 0, mDeadline = 0, mNextDue = 0;
    unsigned mAttempts = 0, mSequence = 0, mStartFailures = 0;
    bool mLive = false, mWantedFull = false, mPromoted = false, mPending = false, mStopped = false, mInFlight = false;
    Shape mGranted = Shape::None;
    Ticket mActive;
};
} // namespace LLSeedCapabilities
#endif
