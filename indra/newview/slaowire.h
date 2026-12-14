/** @file slaowire.h
 * Client AO protocol v2: percent-encoded UTF-8 names, legacy literal set commands.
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
#ifndef SL_AO_WIRE_H
#define SL_AO_WIRE_H
#include <string>
namespace SLAOWire
{
constexpr int VERSION = 2;
constexpr int ERROR_CHANNEL = 1397510209;
inline int hexValue(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}
inline std::string encodeName(const std::string& text)
{
    const char hex[] = "0123456789ABCDEF";
    std::string encoded;
    for (unsigned char c : text)
    {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
            encoded += static_cast<char>(c);
        else
        {
            encoded += '%';
            encoded += hex[c >> 4];
            encoded += hex[c & 15];
        }
    }
    return encoded;
}
inline bool decodeName(const std::string& encoded, std::string& text)
{
    std::string decoded;
    for (size_t i = 0; i < encoded.size(); ++i)
    {
        if (encoded[i] != '%') { decoded += encoded[i]; continue; }
        if (i + 2 >= encoded.size()) return false;
        const int high = hexValue(encoded[i + 1]), low = hexValue(encoded[i + 2]);
        if (high < 0 || low < 0) return false;
        decoded += static_cast<char>((high << 4) | low);
        i += 2;
    }
    text = decoded;
    return true;
}
inline bool validChannel(int channel)
{
    return channel > 0 && channel != 2147483647;
}
}
#endif
