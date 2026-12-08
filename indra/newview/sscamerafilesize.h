/**
 * @file sscamerafilesize.h
 * @brief Camera mode (#703, decision 9.1): a shot's size on disk, as the note, the review card and a
 *        thumbnail say it, and the "Warn above" limit. std-only so the host-compiled test can run it.
 *
 * Units: MB with one decimal, KB under 1 MB; 1 MB is 1,024 x 1,024 bytes, as a file manager counts.
 * The number is rounded up, so 4.01 MB reads "4.1 MB" and a shown size never hides an overshoot.
 * The limit steps through Off, 1, 2, 4, 8, 10, 16 and 25 MB, forward and back.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#ifndef SL_CAMERAFILESIZE_H
#define SL_CAMERAFILESIZE_H

#include <cstdint>
#include <initializer_list>
#include <string>

namespace sscamsize
{
constexpr std::uint64_t kKB = 1024, kMB = 1024 * 1024;

// The "Warn above" steps, in MB; 0 is Off.
constexpr unsigned kLimitSteps[] = { 0, 1, 2, 4, 8, 10, 16, 25 };
constexpr int      kLimitStepCount = (int)(sizeof(kLimitSteps) / sizeof(kLimitSteps[0]));

// The number of a size, no unit: "2.8" (megabytes, @a mb true) or "512" (kilobytes). Empty for no size (0).
inline std::string number(std::uint64_t bytes, bool& mb)
{
    mb = false;
    if (bytes == 0)
        return std::string();
    const std::uint64_t kb = (bytes + kKB - 1) / kKB;
    if (kb < 1024)
        return std::to_string(kb);
    mb = true;
    const std::uint64_t tenths = (bytes * 10 + kMB - 1) / kMB; // rounded up
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10);
}

// The index of @a limit_mb among the steps; an unknown value (a garbled setting) is Off.
inline int stepIndex(unsigned limit_mb)
{
    for (int i = 0; i < kLimitStepCount; ++i)
        if (kLimitSteps[i] == limit_mb)
            return i;
    return 0;
}

// One step forward (+1) or back (-1), wrapping; the value to store.
inline unsigned stepLimit(unsigned limit_mb, int dir)
{
    const int n = kLimitStepCount;
    return kLimitSteps[((stepIndex(limit_mb) + (dir < 0 ? -1 : 1)) % n + n) % n];
}

// True when a file of @a bytes is over the limit (Off, 0, is never over); a size of exactly the limit is not.
inline bool isOver(std::uint64_t bytes, unsigned limit_mb)
{
    return limit_mb != 0 && bytes > (std::uint64_t)limit_mb * kMB;
}

// Parts joined with " · ", the empty ones left out.
inline std::string join(std::initializer_list<std::string> parts)
{
    std::string out;
    for (const std::string& p : parts)
    {
        if (p.empty())
            continue;
        if (!out.empty())
            out += " \xC2\xB7 ";
        out += p;
    }
    return out;
}

// "1920 x 1080" with the multiplication sign (U+00D7) and spaces around it.
inline std::string pixels(int w, int h)
{
    return std::to_string(w) + " \xC3\x97 " + std::to_string(h);
}
} // namespace sscamsize

#endif // SL_CAMERAFILESIZE_H
