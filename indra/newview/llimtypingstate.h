// Incoming IM typing belongs to the session, not to any particular chat window.
// The timeout matches the classic IM indicator; no timers, requests or allocation.
#pragma once
namespace sschat
{
struct RemoteTyping
{
    double until = 0;
    void update(bool typing, double now) { until = typing ? now + 9.0 : 0; }
    void clear() { until = 0; }
    bool active(double now) const { return now >= 0 && now < until; }
};
}
