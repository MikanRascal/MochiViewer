// #703 The status area's chat chip (board 2, decision 1, rule 4.7): a speech bubble and the number of
// conversations that wrote to you and are unread plus the requests that wait, there only while that
// number is above 0, beside the bell. Pure logic (tested by scripts/check/test_newui_chatchip.cpp); the
// counts come from the chat through ssNewUIChatWaiting (ssnewuichat.cpp). Standard C++ only.
#pragma once

#include <string>

namespace sschip
{
constexpr int kCap = 99; // the chat's own tabs stop at 99; the chip reads 99+

struct Waiting
{
    int conversations = 0; // unread conversations (not messages)
    int requests      = 0; // requests waiting in the conversations
};

inline int nonNegative(int v) { return v > 0 ? v : 0; }

// What waits: garbage (negative) is nothing; a huge sum saturates instead of wrapping.
inline int total(const Waiting& w)
{
    const long long sum = (long long)nonNegative(w.conversations) + (long long)nonNegative(w.requests);
    return sum > 1000000 ? 1000000 : int(sum);
}

inline bool shown(const Waiting& w) { return total(w) > 0; }

// The chip's number: "" while nothing waits (no chip), "99+" beyond the cap.
inline std::string label(const Waiting& w)
{
    const int n = total(w);
    if (n <= 0)
        return std::string();
    return n > kCap ? std::to_string(kCap) + "+" : std::to_string(n);
}

// "1 conversation and 5 requests", for the tip and the chip's name.
inline std::string waiting(const Waiting& w)
{
    const int c = nonNegative(w.conversations), r = nonNegative(w.requests);
    const std::string cs = std::to_string(c) + (c == 1 ? " conversation" : " conversations");
    const std::string rs = std::to_string(r) + (r == 1 ? " request" : " requests");
    if (c > 0 && r > 0)
        return cs + " and " + rs;
    return c > 0 ? cs : r > 0 ? rs : std::string();
}
} // namespace sschip
