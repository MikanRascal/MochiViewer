// Fake-only host fixtures exercise the production logging parser (#1738).
#include "llsafeurldisplay.h"
#include "llnetworklogprivacy.h"

#include <cstdio>
#include <cstdlib>
#include <new>
#include <sstream>
#include <string>

namespace
{
bool denyAllocation = false;
unsigned failures = 0;
unsigned cases = 0;
void check(std::string_view input, std::string_view expected)
{
    ++cases;
    denyAllocation = true;
    const auto display = LLSafeLog::host(input);
    const bool okay = display.view() == expected && display.view().size() <= LLSafeLog::URL_DISPLAY_LIMIT;
    denyAllocation = false;
    if (!okay)
    {
        // Deliberately never print input, even on failure.
        std::fprintf(stderr, "host fixture %u failed\n", cases);
        ++failures;
    }
}

void checkLine(LLSafeLog::NetworkLogScrubber& scrubber, std::string_view input,
               bool newEntry, std::string_view expected)
{
    ++cases;
    denyAllocation = true;
    const auto out = scrubber.filter(input, newEntry);
    const bool okay = out.view() == expected && out.view().size() <= LLSafeLog::NETWORK_LINE_LIMIT;
    denyAllocation = false;
    if (!okay)
    {
        std::fprintf(stderr, "network line fixture %u failed\n", cases);
        ++failures;
    }
}

void traceFixtures()
{
    LLSafeLog::NetworkLogScrubber scrubber;
    static_assert(noexcept(scrubber.filter({}, false)));
    constexpr std::string_view continuation = "[http continuation redacted]";
    for (std::string_view tag : {"HEADERIN", "HEADEROUT", "TEXT", "DATAIN", "DATAOUT"})
    {
        const std::string prefix = "2026-01-01T00:00:00Z INFO #CoreHttp# _httpoprequest.cpp(1) callback : ";
        const std::string input = prefix + "TRACE, LibcurlDebug, Handle: 1, Type: " + std::string(tag) +
            ", Data: GET /cap/FAKE_REQUEST HTTP/1.1  Authorization: Bearer FAKE_AUTH "
            "Proxy-Authorization: Basic FAKE_PROXY Cookie: FAKE_COOKIE Set-Cookie: FAKE_SET_COOKIE "
            "Location: https://caps.example.invalid/FAKE_LOCATION?x=FAKE_QUERY#FAKE_FRAGMENT";
        checkLine(scrubber, input, true, prefix + "TRACE, LibcurlDebug, [payload redacted]");
        checkLine(scrubber, "Location: /arbitrary/FAKE_LOCATION?x=FAKE_QUERY#FAKE_FRAGMENT", false, continuation);
        checkLine(scrubber, "  FAKE_FOLDED_AUTH", false, continuation);
        checkLine(scrubber, "FAKE_CONTINUATION_WITH_NO_HEADER", false, continuation);
        checkLine(scrubber, "benign next logger entry", true, "benign next logger entry");
        checkLine(scrubber, "hardware continuation", false, "hardware continuation");
    }
    // Relative Location and folded credentials need stream state even outside
    // a trace entry. Include mixed case and the actual flattened header format.
    for (std::string_view header : {"Authorization: Bearer FAKE_AUTH", "aUtHoRiZaTiOn : FAKE_AUTH",
         "Proxy-Authorization: FAKE_PROXY", "ProxyAuth: FAKE_PROXY", "Cookie: FAKE_COOKIE",
         "Set-Cookie: FAKE_SET_COOKIE", "Location: /arbitrary/FAKE_LOCATION?x=FAKE_QUERY",
         "GET /arbitrary/FAKE_PATH HTTP/1.1  Host: example.invalid  Cookie: FAKE_COOKIE"})
    {
        checkLine(scrubber, header, true, "[http header redacted]");
        checkLine(scrubber, "    FAKE_FOLDED_AUTH", false, continuation);
    }
    checkLine(scrubber, "start of excerpt:  FAKE_UNKNOWN_FRAGMENT", true, "start of excerpt:  FAKE_UNKNOWN_FRAGMENT");
    checkLine(scrubber, "host https://caps.example.invalid/FAKE_PATH?x=FAKE_QUERY#FAKE_FRAGMENT end", true,
              "host caps.example.invalid end");
    checkLine(scrubber, "https://FAKE_USER:FAKE_PASSWORD@caps.example.invalid/FAKE_PATH", true, "[redacted-url]");
    checkLine(scrubber, "https://caps.invalid/FAKE_%GG", true, "[redacted-url]");
    checkLine(scrubber, "ftp://caps.invalid/FAKE_PATH", true, "[redacted-url]");
    checkLine(scrubber, "'https://caps.invalid/FAKE_PATH'", true, "[redacted-url]");
    checkLine(scrubber, "https://caps.invalid/FAKE_PATH'FAKE_SUFFIX", true, "caps.invalid");
    checkLine(scrubber, "cap=/cap/FAKE_NON_UUID_PATH?x=FAKE_QUERY", true, "[cap-path redacted]");
    checkLine(scrubber, "https://caps.invalid/FAKE_PATH https://other.invalid/FAKE_PATH", true,
              "caps.invalid other.invalid");
    checkLine(scrubber, std::string(LLSafeLog::NETWORK_LINE_LIMIT, 'a'), true,
              std::string(LLSafeLog::NETWORK_LINE_LIMIT, 'a'));
    checkLine(scrubber, std::string(LLSafeLog::NETWORK_LINE_LIMIT + 1, 'a'), true, "[network log line omitted]");
    checkLine(scrubber, "FAKE_OVERSIZE_CONTINUATION", false, continuation);
    std::string expansion;
    for (unsigned i = 0; i < 1000; ++i) expansion += "/cap/x ";
    checkLine(scrubber, expansion, true, "[network log line omitted]");
    checkLine(scrubber, "benign after oversized line", true, "benign after oversized line");
}
}

void* operator new(std::size_t bytes)
{
    if (denyAllocation) throw std::bad_alloc();
    if (void* p = std::malloc(bytes ? bytes : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

int main()
{
    static_assert(noexcept(LLSafeLog::host(std::string_view{})));
    static_assert(noexcept(LLSafeLog::capabilityName(std::string_view{})));
    constexpr std::string_view redacted = "[redacted-url]";
    check("https://caps.example.invalid/cap/FAKE_PATH?token=FAKE_QUERY#FAKE_FRAGMENT", "caps.example.invalid");
    check("HTTP://CAPS.EXAMPLE.INVALID:8080/FAKE_PATH", "caps.example.invalid:8080");
    check("https://caps.example.invalid", "caps.example.invalid");
    check("https://caps.example.invalid/?arbitrary=FAKE_QUERY", "caps.example.invalid");
    check("https://caps.example.invalid/#FAKE_FRAGMENT", "caps.example.invalid");
    check("https://caps.example.invalid/%2f%3f%23%40", "caps.example.invalid");
    check("https://127.0.0.1:65535/FAKE_PATH", "127.0.0.1:65535");
    check("https://[2001:DB8::1]:443/FAKE_PATH", "[2001:db8::1]:443");
    check("https://[::]/FAKE_PATH", "[::]");
    check("https://[1:2:3:4:5:6:7:8]/FAKE_PATH", "[1:2:3:4:5:6:7:8]");
    check("https://[1:2:3:4:5:6:7::]/FAKE_PATH", "[1:2:3:4:5:6:7::]");
    check("https://xn--fake-9xa.invalid./FAKE_PATH", "xn--fake-9xa.invalid.");
    for (std::string_view input : {
        "", "FAKE_PATH", "/cap/FAKE_PATH", "//caps.example.invalid/FAKE_PATH",
        "ftp://caps.example.invalid/FAKE_PATH", "https:/caps.example.invalid/FAKE_PATH",
        "https:///FAKE_PATH", "https://?FAKE_QUERY", "https://#FAKE_FRAGMENT",
        "https://FAKE_USER:FAKE_PASSWORD@caps.example.invalid/FAKE_PATH",
        "https://caps.example.invalid@FAKE_USER/FAKE_PATH",
        "https://caps.example.invalid%40FAKE_USER/FAKE_PATH",
        "https://caps.example.invalid\\@FAKE_USER/FAKE_PATH",
        "https://caps.example.invalid/FAKE_PATH\r\nAuthorization: FAKE_AUTH",
        "https://caps.example.invalid/FAKE PATH", "https://caps.example.invalid/FAKE_\x80",
        "https://caps.example.invalid/FAKE_%", "https://caps.example.invalid/FAKE_%0",
        "https://caps.example.invalid/FAKE_%GG", "https://-caps.invalid/FAKE_PATH",
        "https://caps-.invalid/FAKE_PATH", "https://caps..invalid/FAKE_PATH",
        "https://caps_invalid/FAKE_PATH", "https://caps.invalid../FAKE_PATH",
        "https://127.1/FAKE_PATH", "https://256.0.0.1/FAKE_PATH", "https://01.0.0.1/FAKE_PATH",
        "https://caps.invalid:/FAKE_PATH", "https://caps.invalid:0/FAKE_PATH",
        "https://caps.invalid:65536/FAKE_PATH", "https://caps.invalid:123456/FAKE_PATH",
        "https://caps.invalid:port/FAKE_PATH", "https://caps.invalid:80:90/FAKE_PATH",
        "https://[2001:::1]/FAKE_PATH", "https://[1::2::3]/FAKE_PATH",
        "https://[1:2:3:4:5:6:7]/FAKE_PATH", "https://[1:2:3:4:5:6:7:8::]/FAKE_PATH",
        "https://[1:2:3:4:5:6:7:8:9]/FAKE_PATH", "https://[::1]FAKE_SUFFIX/FAKE_PATH",
        "https://[::ffff:127.0.0.1]/FAKE_PATH", "https://[fe80::1%25eth0]/FAKE_PATH",
        "https://[::1/FAKE_PATH", "https://[]/FAKE_PATH", "https://::1/FAKE_PATH",
        "https://caps.invalid/<FAKE_PATH>", "https://caps.invalid/\"FAKE_PATH\"",
        "https://caps.invalid/FAKE_PATH#FAKE_FRAGMENT#FAKE_SUFFIX", "https://caps.invalid/[FAKE_PATH]"
    }) check(input, redacted);

    const std::string label63(63, 'a');
    const std::string host253 = label63 + "." + label63 + "." + label63 + "." + std::string(61, 'b');
    check("https://" + host253 + ":65535/FAKE_PATH", host253 + ":65535");
    check("https://" + host253 + "b/FAKE_PATH", redacted);
    check("https://" + label63 + "a.invalid/FAKE_PATH", redacted);
    const std::string prefix = "https://caps.example.invalid/";
    const std::string limitURL = prefix + std::string(LLSafeLog::URL_INPUT_LIMIT - prefix.size(), 'x');
    check(limitURL, "caps.example.invalid");
    check(limitURL + "x", redacted);
    std::string withNull = prefix + "FAKE_PATH";
    withNull.push_back('\0');
    withNull += "FAKE_SECRET";
    check(withNull, redacted);

    // Mutate every byte value at every component boundary. Output must be either
    // the vetted authority or a fixed marker; never a slice of the secret tail.
    for (unsigned byte = 0; byte < 256; ++byte)
    {
        const std::string input = prefix + "FAKE_PATH" + char(byte) + "?x=FAKE_QUERY#FAKE_FRAGMENT";
        denyAllocation = true;
        const auto display = LLSafeLog::host(input);
        const bool okay = display.view() == redacted || display.view() == "caps.example.invalid";
        denyAllocation = false;
        ++cases;
        if (!okay) ++failures;
    }
    // Value survives source destruction; no string_view into the request remains.
    auto saved = LLSafeLog::host(prefix);
    {
        const std::string temporary = "https://other.example.invalid/FAKE_PATH";
        saved = LLSafeLog::host(temporary);
    }
    std::ostringstream stream;
    stream << saved;
    if (stream.str() != "other.example.invalid") ++failures;
    for (std::string_view name : {"Seed", "SimulatorFeatures", "EventQueueGet", "Cap2-safe_name"})
    {
        denyAllocation = true;
        if (LLSafeLog::capabilityName(name) != name) ++failures;
        denyAllocation = false;
        ++cases;
    }
    const std::string longName(65, 'a');
    for (std::string_view name : {std::string_view{}, std::string_view("FAKE CAP"),
         std::string_view("https://caps.invalid/FAKE_PATH"), std::string_view("FAKE\nSECRET"),
         std::string_view(longName)})
    {
        denyAllocation = true;
        if (LLSafeLog::capabilityName(name) != "[redacted-cap-name]") ++failures;
        denyAllocation = false;
        ++cases;
    }
    traceFixtures();
    std::printf("%u fake URL/trace fixtures; %u failures; helper allocation denied\n", cases, failures);
    return failures ? 1 : 0;
}
