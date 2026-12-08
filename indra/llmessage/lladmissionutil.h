/** Conservative, allocation-free retained LLSD payload charge for admission. */
#ifndef LL_LLADMISSIONUTIL_H
#define LL_LLADMISSIONUTIL_H

#include "llsd.h"
#include <cstddef>

constexpr size_t LL_ADMISSION_BYTE_LIMIT = 32 * 1024 * 1024;

// Refuse excessive nesting or payload before capturing it in a queued closure.
// Source-owned/model data is not copied by this traversal. A count cap alone
// cannot bound the bodies pinned by otherwise equally sized closures.
inline size_t llAdmissionPayloadBytes(const LLSD& value,
    size_t limit = LL_ADMISSION_BYTE_LIMIT)
{
    size_t charge = 0;
    return value.retainedBytes(limit, charge) ? charge : LL_ADMISSION_BYTE_LIMIT + 1;
}

#endif
