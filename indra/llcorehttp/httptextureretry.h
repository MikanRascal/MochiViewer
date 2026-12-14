/** Bounded retry accounting for one logical, re-derivable texture fetch. */
#ifndef LL_HTTPTEXTURERETRY_H
#define LL_HTTPTEXTURERETRY_H
#include <algorithm>
#include <cmath>
namespace LLCore { namespace AssetTrial {
inline bool textureSemanticHttp(unsigned type) noexcept
{ return type == 404 || type == 429 || (type >= 499 && type <= 599); }
class TextureRetry
{
public:
    explicit TextureRetry(bool bake) noexcept
        : mRemaining(bake ? 10U : 5U), mFirst(bake ? 10.0 : 1.0), mMaximum(bake ? 3600.0 : 5.0) {}
    unsigned remaining() const noexcept { return mRemaining; }
    void nativeRetries(unsigned spent) noexcept { mRemaining -= (std::min)(mRemaining, spent); }
    bool failure(unsigned http, double now, double retryAfter = -1) noexcept
    {
        if (!textureSemanticHttp(http) || http == 404 || !mRemaining) return false;
        const double backoff = (std::min)(mMaximum, std::ldexp(mFirst, int(mSemanticAttempts)));
        const double delay = std::isfinite(retryAfter) && retryAfter >= 0
            ? (std::max)(0.5, (std::min)(retryAfter, mMaximum)) : backoff;
        --mRemaining; ++mSemanticAttempts; mDue = now + delay;
        return true;
    }
    double delay(double now) const noexcept { return (std::max)(0.0, mDue - now); }
    // A different, valid region may repair a stale asset capability once. This
    // cannot replenish either retry budget or the separate corrupt-cache retry.
    bool reroute() noexcept { if (mRerouted) return false; mRerouted = true; return true; }
private:
    unsigned mRemaining, mSemanticAttempts = 0;
    double mFirst, mMaximum, mDue = 0;
    bool mRerouted = false;
};
}}
#endif
