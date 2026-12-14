/** Local operation admission. Refusal never means a server request failed. */
#ifndef LL_LLADMISSION_H
#define LL_LLADMISSION_H

#include "lluuid.h"

class [[nodiscard]] LLAdmission
{
public:
    enum class Code
    {
        Accepted,
        Busy,
        AllocationDeferred,
        Closed,
        TooLarge,
        Unavailable,
        Unsupported
    };

    static LLAdmission admitted(const LLUUID& id = LLUUID::null)
    {
        return LLAdmission(Code::Accepted, id);
    }
    static LLAdmission refused(Code code) { return LLAdmission(code, LLUUID::null); }
    bool accepted() const noexcept { return mCode == Code::Accepted; }
    bool retryLater() const noexcept
    {
        return mCode == Code::Busy || mCode == Code::AllocationDeferred;
    }
    Code code() const noexcept { return mCode; }
    const LLUUID& id() const noexcept { return mId; }

private:
    LLAdmission(Code code, const LLUUID& id) : mCode(code), mId(id) {}
    Code mCode;
    LLUUID mId;
};

#endif
