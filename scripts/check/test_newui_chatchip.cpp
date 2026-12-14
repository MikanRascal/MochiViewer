// #703 Tests for indra/newview/ssnewuichatchip.h: the status area's chat chip (board 2, decision 1): the
// number of conversations that wrote to you and are unread, plus the requests that wait; it shows only
// while that is above 0 (4.7: a speech bubble with its count); capped at 99+ like the chat's tabs; a
// garbage count is nothing; its tip names both parts. Built by scripts/check/checks/newui_chatchip.py,
// with and without -ffast-math.
#include "ssnewuichatchip.h"

#include <climits>
#include <cstdio>
#include <string>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

int main()
{
    using namespace sschip;
    // board 2: one conversation and five requests read 6
    CHECK(total({ 1, 5 }) == 6);
    CHECK(total({ 0, 0 }) == 0);
    CHECK(total({ 2, 0 }) == 2);
    CHECK(total({ 0, 3 }) == 3);
    // garbage never counts: negatives are nothing, a huge sum does not wrap
    CHECK(total({ -4, 5 }) == 5);
    CHECK(total({ -4, -5 }) == 0);
    CHECK(total({ INT_MAX, INT_MAX }) >= 1000);
    CHECK(total({ INT_MAX, INT_MAX }) > 0);
    // shown only while something waits
    CHECK(!shown({ 0, 0 }));
    CHECK(shown({ 1, 0 }));
    CHECK(shown({ 0, 1 }));
    CHECK(!shown({ -1, -1 }));
    // the label: the number, 99+ beyond
    CHECK(label({ 1, 5 }) == "6");
    CHECK(label({ 0, 0 }).empty());
    CHECK(label({ -3, 0 }).empty());
    CHECK(label({ 99, 0 }) == "99");
    CHECK(label({ 60, 40 }) == "99+");
    CHECK(label({ INT_MAX, INT_MAX }) == "99+");
    CHECK(label({ 0, 100 }) == "99+");
    // the tip says what waits, singular and plural
    CHECK(waiting({ 1, 5 }) == "1 conversation and 5 requests");
    CHECK(waiting({ 2, 1 }) == "2 conversations and 1 request");
    CHECK(waiting({ 0, 3 }) == "3 requests");
    CHECK(waiting({ 1, 0 }) == "1 conversation");
    CHECK(waiting({ 0, 0 }).empty());
    CHECK(waiting({ -1, 2 }) == "2 requests");
    // no "nan" anywhere
    CHECK(label({ 3, 4 }).find("nan") == std::string::npos);
    if (failures)
        return 1;
    std::printf("ok\n");
    return 0;
}
