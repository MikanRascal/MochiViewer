/** @file slposeconsent.h
 * Consent v3 wire helpers. No viewer state; also used by CPU fixtures.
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
#ifndef SL_POSE_CONSENT_H
#define SL_POSE_CONSENT_H
#include <string>
#include <openssl/sha.h>

namespace SLPoseConsent
{
constexpr float REQUEST_EXPIRY = 120.f;
constexpr float GRANT_EXPIRY = 90.f;
inline bool nonceValid(const std::string& nonce)
{
    return nonce.size() == 16 && nonce.find_first_not_of("0123456789abcdef") == std::string::npos;
}

inline std::string nonceHex(const unsigned char* bytes)
{
    const char hex[] = "0123456789abcdef";
    std::string result;
    for (unsigned i = 0; i < 8; ++i)
    {
        result += hex[bytes[i] >> 4];
        result += hex[bytes[i] & 15];
    }
    return result;
}

// Canonical wire input: ASCII domain, lowercase canonical 36-byte UUID, lowercase
// 16-hex nonce. Fixed lengths and delimiters make this unambiguous. The UUID comes
// only from simulator-verified sender/OwnerID, never from the request payload.
inline std::string requestTag(const std::string& poser, const std::string& nonce)
{
    if (poser.size() != 36 || !nonceValid(nonce)) return {};
    const std::string input = "Slipstream pose consent v3|" + poser + "|" + nonce;
    unsigned char digest[SHA256_DIGEST_LENGTH];
    if (!SHA256(reinterpret_cast<const unsigned char*>(input.data()), input.size(), digest)) return {};
    return nonceHex(digest); // first 8 digest bytes: 64-bit tag, not a secret MAC
}

// All platforms already link OpenSSL; the production caller passes RAND_bytes.
template<typename RandomBytes>
std::string newNonce(RandomBytes randomBytes)
{
    unsigned char bytes[8];
    return randomBytes(bytes, 8) == 1 ? nonceHex(bytes) : std::string();
}

template<typename Iterator, typename Predicate>
Iterator uniqueMatch(Iterator begin, Iterator end, Predicate matchesRequest)
{
    Iterator found = end;
    for (auto it = begin; it != end; ++it)
    {
        if (!matchesRequest(*it)) continue;
        if (found != end) return end; // Ambiguous: no grant and no mutation.
        found = it;
    }
    return found;
}

inline bool grantExpired(bool localTarget, float elapsed)
{
    return !localTarget && elapsed > GRANT_EXPIRY;
}

struct Answer
{
    std::string verb;
    std::string tag;
    bool legacy = false;
};

inline bool parseAnswer(const std::string& text, Answer& answer)
{
    const auto space = text.find(' ');
    if (space == std::string::npos) return false;
    Answer parsed;
    parsed.verb = text.substr(0, space);
    parsed.tag = text.substr(space + 1);
    parsed.legacy = parsed.verb.empty() || parsed.verb.back() != '3';
    if (!parsed.legacy) parsed.verb.pop_back();
    if (parsed.verb != "Accept" && parsed.verb != "Deny" && parsed.verb != "Stop") return false;
    if (parsed.legacy)
    {
        if (parsed.tag.size() != 8 || parsed.tag.find_first_not_of("0123456789abcdef") != std::string::npos) return false;
    }
    else if (!nonceValid(parsed.tag)) return false;
    answer = parsed;
    return true;
}

inline bool matches(const Answer& answer, const std::string& poser, const std::string& tag)
{
    // A v3 request never accepts a legacy answer, even when its sender's short tag matches.
    return answer.legacy ? tag.empty() && answer.tag == poser.substr(0, 8)
                         : !tag.empty() && answer.tag == tag;
}
}
#endif
