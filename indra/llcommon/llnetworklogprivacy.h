/** Bounded network-text scrubber for bug-report log streams (#1738).
 * SPDX-License-Identifier: LGPL-2.1-only
 */
#ifndef LL_LLNETWORKLOGPRIVACY_H
#define LL_LLNETWORKLOGPRIVACY_H

#include "llsafeurldisplay.h"

namespace LLSafeLog
{
inline constexpr std::size_t NETWORK_LINE_LIMIT = 8192;

class NetworkLogLine
{
public:
    std::string_view view() const noexcept
    {
        return mOmitted ? std::string_view("[network log line omitted]") : std::string_view(mText.data(), mSize);
    }
private:
    friend class NetworkLogScrubber;
    void append(std::string_view text) noexcept
    {
        if (mOmitted) return;
        if (text.size() > mText.size() - mSize)
        {
            mOmitted = true;
            return;
        }
        for (char c : text) mText[mSize++] = c;
    }
    std::array<char, NETWORK_LINE_LIMIT> mText{};
    std::size_t mSize = 0;
    bool mOmitted = false;
};

class NetworkLogScrubber
{
public:
    // Caller identifies real logger headers, not HTTP headers. Continuations of
    // a trace or secret header stay private until the next logger entry. No
    // secret, header value or URL is retained between calls.
    NetworkLogLine filter(std::string_view line, bool newEntry) noexcept
    {
        NetworkLogLine out;
        if (newEntry) mPrivateContinuation = false;
        if (mPrivateContinuation)
        {
            out.append("[http continuation redacted]");
            return out;
        }
        if (line.size() > NETWORK_LINE_LIMIT)
        {
            out.mOmitted = true;
            mPrivateContinuation = true;
            return out;
        }
        const auto trace = line.find("TRACE, LibcurlDebug,");
        if (trace != std::string_view::npos)
        {
            out.append(line.substr(0, trace));
            out.append("TRACE, LibcurlDebug, [payload redacted]");
            mPrivateContinuation = true;
            return out;
        }
        if (secretHeader(line))
        {
            out.append("[http header redacted]");
            mPrivateContinuation = true;
            return out;
        }
        // Replace whole URL tokens, never just matching path/query fragments.
        // This also catches arbitrary cap paths and non-HTTP schemes, which
        // host() conservatively rejects. One scan; fixed input/output bounds.
        for (std::size_t pos = 0; pos < line.size(); )
        {
            if (delimiter(line[pos]))
            {
                out.append(line.substr(pos++, 1));
                continue;
            }
            const auto begin = pos;
            while (pos < line.size() && !delimiter(line[pos])) ++pos;
            const auto token = line.substr(begin, pos - begin);
            if (token.find("://") != std::string_view::npos) out.append(host(token).view());
            else if (token.find("/cap/") != std::string_view::npos) out.append("[cap-path redacted]");
            else out.append(token);
        }
        return out;
    }
private:
    static bool delimiter(char c) noexcept
    {
        // Keep quotes in the token: a quote is legal inside some URL paths and
        // must not split off an unredacted bearer suffix. Quoted URLs can lose
        // their surrounding punctuation rather than risk exposing the value.
        return static_cast<unsigned char>(c) <= 32 || c == '<' || c == '>';
    }
    static bool secretHeader(std::string_view line) noexcept
    {
        for (std::size_t pos = 0; pos < line.size(); ++pos)
        {
            if (pos && (detail::alpha(line[pos - 1]) || detail::digit(line[pos - 1]) || line[pos - 1] == '-')) continue;
            for (auto key : {"authorization", "proxy-authorization", "proxyauth", "cookie", "set-cookie", "location"})
            {
                const std::string_view name(key);
                if (!detail::equalASCII(line.substr(pos, name.size()), name)) continue;
                auto end = pos + name.size();
                while (end < line.size() && (line[end] == ' ' || line[end] == '\t')) ++end;
                if (end < line.size() && line[end] == ':') return true;
            }
        }
        return false;
    }
    bool mPrivateContinuation = false;
};
} // namespace LLSafeLog
#endif
