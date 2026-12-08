/**
 * @file llsafeurldisplay.h
 * @brief Bounded, allocation-free host display for untrusted HTTP URLs.
 *
 * SPDX-License-Identifier: LGPL-2.1-only
 */
#ifndef LL_LLSAFEURLDISPLAY_H
#define LL_LLSAFEURLDISPLAY_H

#include <array>
#include <cstddef>
#include <ostream>
#include <string_view>

namespace LLSafeLog
{
// This is a conservative logging parser, never a request URL validator. Reject
// unfamiliar forms rather than falling back to printing any of the input.
inline constexpr std::size_t URL_INPUT_LIMIT = 4096;
inline constexpr std::size_t URL_DISPLAY_LIMIT = 272;

class URLDisplay
{
public:
    URLDisplay() noexcept = default;
    explicit URLDisplay(std::string_view url) noexcept;
    std::string_view view() const noexcept
    {
        return mSize ? std::string_view(mHost.data(), mSize) : std::string_view("[redacted-url]");
    }
private:
    std::array<char, URL_DISPLAY_LIMIT> mHost{};
    std::size_t mSize = 0;
};

namespace detail
{
inline bool alpha(char c) noexcept
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}
inline bool digit(char c) noexcept { return c >= '0' && c <= '9'; }
inline bool hex(char c) noexcept
{
    return digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
inline char lower(char c) noexcept { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }
inline bool equalASCII(std::string_view text, std::string_view expected) noexcept
{
    if (text.size() != expected.size()) return false;
    for (std::size_t i = 0; i < text.size(); ++i)
        if (lower(text[i]) != expected[i]) return false;
    return true;
}
inline bool ipv4(std::string_view host) noexcept
{
    unsigned parts = 0;
    while (!host.empty())
    {
        const auto dot = host.find('.');
        const auto part = host.substr(0, dot);
        if (part.empty() || part.size() > 3 || (part.size() > 1 && part[0] == '0')) return false;
        unsigned value = 0;
        for (char c : part)
        {
            if (!digit(c)) return false;
            value = value * 10 + unsigned(c - '0');
        }
        if (value > 255 || ++parts > 4) return false;
        if (dot == std::string_view::npos) break;
        host.remove_prefix(dot + 1);
        if (host.empty()) return false;
    }
    return parts == 4;
}
inline bool dns(std::string_view host) noexcept
{
    if (host.empty() || host.size() > 253) return false;
    // Literal IPv4 must be canonical. Do not accept curl's octal/short forms.
    bool numeric = true;
    for (char c : host) if (!digit(c) && c != '.') numeric = false;
    if (numeric) return ipv4(host);
    if (host.back() == '.') host.remove_suffix(1);
    while (!host.empty())
    {
        const auto dot = host.find('.');
        const auto label = host.substr(0, dot);
        if (label.empty() || label.size() > 63 || label.front() == '-' || label.back() == '-') return false;
        for (char c : label) if (!alpha(c) && !digit(c) && c != '-') return false;
        if (dot == std::string_view::npos) return true;
        host.remove_prefix(dot + 1);
    }
    return false;
}
inline bool ipv6(std::string_view host) noexcept
{
    // No zone IDs, IPvFuture or embedded IPv4: those get the redaction marker.
    unsigned groups = 0;
    bool compressed = false;
    if (host.substr(0, 2) == "::")
    {
        compressed = true;
        host.remove_prefix(2);
        if (host.empty()) return true;
    }
    while (!host.empty())
    {
        const auto colon = host.find(':');
        const auto group = host.substr(0, colon);
        if (group.empty() || group.size() > 4 || ++groups > 8) return false;
        for (char c : group) if (!hex(c)) return false;
        if (colon == std::string_view::npos) break;
        host.remove_prefix(colon + 1);
        if (host.empty()) return false;
        if (host.front() == ':')
        {
            if (compressed) return false;
            compressed = true;
            host.remove_prefix(1);
            if (host.empty()) break;
        }
    }
    return compressed ? groups < 8 : groups == 8;
}
inline bool port(std::string_view text) noexcept
{
    if (text.empty() || text.size() > 5) return false;
    unsigned value = 0;
    for (char c : text)
    {
        if (!digit(c)) return false;
        value = value * 10 + unsigned(c - '0');
    }
    return value > 0 && value <= 65535;
}
} // namespace detail

inline URLDisplay::URLDisplay(std::string_view url) noexcept
{
    if (url.empty() || url.size() > URL_INPUT_LIMIT) return;
    const auto scheme = url.find("://");
    if (scheme == std::string_view::npos ||
        (!detail::equalASCII(url.substr(0, scheme), "http") &&
         !detail::equalASCII(url.substr(0, scheme), "https"))) return;

    // Reject controls, non-ASCII, backslashes and malformed escapes anywhere,
    // including discarded components. Bound both scanning and output storage.
    for (std::size_t i = scheme + 3; i < url.size(); ++i)
    {
        const char c = url[i];
        if (!detail::alpha(c) && !detail::digit(c) &&
            std::string_view("-._~:/?#[]@!$&'()*+,;=%").find(c) == std::string_view::npos) return;
        if (c == '%')
        {
            if (i + 2 >= url.size() || !detail::hex(url[i + 1]) || !detail::hex(url[i + 2])) return;
            i += 2;
        }
    }
    const auto rest = url.substr(scheme + 3);
    const auto authority = rest.substr(0, rest.find_first_of("/?#"));
    if (authority.empty() || authority.size() > URL_DISPLAY_LIMIT) return;
    bool fragment = false;
    for (char c : rest.substr(authority.size()))
    {
        if (c == '[' || c == ']') return;
        if (c == '#')
        {
            if (fragment) return;
            fragment = true;
        }
    }
    // Userinfo and escaped/ambiguous hostnames are deliberately unsupported.
    if (authority.find_first_of("@%") != std::string_view::npos) return;
    std::size_t hostEnd = 0;
    if (authority.front() == '[')
    {
        const auto close = authority.find(']');
        if (close == std::string_view::npos || !detail::ipv6(authority.substr(1, close - 1))) return;
        hostEnd = close + 1;
    }
    else
    {
        hostEnd = authority.find(':');
        if (hostEnd == std::string_view::npos) hostEnd = authority.size();
        if (!detail::dns(authority.substr(0, hostEnd))) return;
    }
    if (hostEnd < authority.size() &&
        (authority[hostEnd] != ':' || !detail::port(authority.substr(hostEnd + 1)))) return;
    for (char c : authority) mHost[mSize++] = detail::lower(c);
}

inline URLDisplay host(std::string_view url) noexcept { return URLDisplay(url); }
inline std::ostream& operator<<(std::ostream& stream, const URLDisplay& display)
{
    return stream << display.view();
}

// Capability map keys come from the simulator too. Bound them and reject URL,
// whitespace or control syntax before including a cap name beside the host.
inline std::string_view capabilityName(std::string_view name) noexcept
{
    if (name.empty() || name.size() > 64 || !detail::alpha(name.front())) return "[redacted-cap-name]";
    for (char c : name)
        if (!detail::alpha(c) && !detail::digit(c) && c != '-' && c != '_') return "[redacted-cap-name]";
    return name;
}
} // namespace LLSafeLog
#endif
