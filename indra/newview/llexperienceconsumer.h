/** Source-side experience read admission: weak UI ownership, no retry queue. */
#ifndef LL_LLEXPERIENCECONSUMER_H
#define LL_LLEXPERIENCECONSUMER_H

#include "llexperiencecache.h"
#include "llhandle.h"
#include "llnotificationsutil.h"
#include <new>

inline bool llExperienceReadFailed(const LLSD& data)
{
    return data.has(LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS)
        && !LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(
            data[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS]);
}

inline void llExperienceReadNotice() noexcept
{
    try
    {
        LLSD args;
        args["MESSAGE"] = "Experience details are busy or unavailable. Existing model data is unchanged; refresh or reopen to retry.";
        LLNotificationsUtil::add("SystemMessageTip", args);
    }
    catch (const std::bad_alloc&) {}
}

// The cache retains only a weak model/view handle and a member pointer. Opaque
// LLSD/string payload owners must instead use the explicit byte-charge API.
template<class T>
LLAdmission llRequestExperienceRefresh(const LLUUID& id, LLHandle<T> handle, void (T::*resume)())
{
    LLExperienceCache::ExperienceGetFn_t completion;
    try
    {
        completion = [handle, resume](const LLSD& data)
        {
            if (auto* owner = handle.get())
            {
                if (llExperienceReadFailed(data)) llExperienceReadNotice();
                else (owner->*resume)();
            }
        };
    }
    catch (const std::bad_alloc&)
    {
        llExperienceReadNotice();
        return LLAdmission::refused(LLAdmission::Code::AllocationDeferred);
    }
    // Cached invocation is outside the refusal catch: a callback which throws
    // already ran and must not be reported as local non-admission.
    const LLAdmission admission = LLExperienceCache::instance().get(id, completion);
    if (!admission.accepted()) llExperienceReadNotice();
    return admission;
}

#endif
