/** Relative wait arithmetic; never compare policy and metrics absolute epochs. */
#ifndef LL_HTTPWAIT_H
#define LL_HTTPWAIT_H
#include <cstdint>
namespace LLCore
{
constexpr uint64_t HTTP_NO_DEADLINE = UINT64_MAX;
inline uint64_t httpDelayUntil(uint64_t now, uint64_t due) noexcept
{ return due > now ? due-now : 0; }
inline unsigned httpPollMilliseconds(uint64_t delay) noexcept
{
    // One-second health bound also bounds recovery if a native wake fails.
    if (delay > 1000000) delay = 1000000;
    return static_cast<unsigned>(delay/1000 + (delay%1000 != 0));
}
}
#endif
