// Tests for indra/newview/sscamerafilesize.h: the size after a shot (#703, decision 9.1).
// Built and run by scripts/check/checks/camera_filesize.py.
#include "sscamerafilesize.h"

#include <cstdio>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static std::string num(std::uint64_t b, bool* mbOut = nullptr)
{
    bool mb = false;
    std::string s = sscamsize::number(b, mb);
    if (mbOut) *mbOut = mb;
    return s;
}

int main()
{
    using namespace sscamsize;
    bool mb = false;
    // MB with one decimal, 1 MB = 1,048,576 bytes
    CHECK(num(2936012, &mb) == "2.8" && mb);          // 2.8 MB (2.80 exactly -> 2.8, no overshoot hidden)
    CHECK(num(kMB, &mb) == "1.0" && mb);
    CHECK(num(4 * kMB, &mb) == "4.0" && mb);
    // rounded up: 4.01 MB reads 4.1 MB
    CHECK(num(4 * kMB + 10486, &mb) == "4.1" && mb);
    CHECK(num(4 * kMB + 1, &mb) == "4.1" && mb);
    CHECK(num(10 * kMB, &mb) == "10.0" && mb);
    // KB under 1 MB
    CHECK(num(512 * 1024, &mb) == "512" && !mb);
    CHECK(num(1, &mb) == "1" && !mb);
    CHECK(num(1025, &mb) == "2" && !mb);
    // just under 1 MB rounds up into MB, never "1024 KB"
    CHECK(num(kMB - 1, &mb) == "1.0" && mb);
    CHECK(num(1023 * kKB, &mb) == "1023" && !mb);
    // no size: nothing
    CHECK(num(0).empty());
    // a very large file does not overflow
    CHECK(num(3ull * 1024 * kMB, &mb) == "3072.0" && mb);

    // the limit
    CHECK(!isOver(100 * kMB, 0));                      // off: never over
    CHECK(!isOver(4 * kMB, 4));                        // exactly the limit is not over
    CHECK(isOver(4 * kMB + 1, 4));
    CHECK(!isOver(3 * kMB, 4));
    CHECK(isOver(9 * kMB + 614400, 4));
    // steps: Off, 1, 2, 4, 8, 10, 16, 25, forward and back, wrapping
    CHECK(stepLimit(0, 1) == 1 && stepLimit(1, 1) == 2 && stepLimit(2, 1) == 4 && stepLimit(4, 1) == 8);
    CHECK(stepLimit(8, 1) == 10 && stepLimit(10, 1) == 16 && stepLimit(16, 1) == 25 && stepLimit(25, 1) == 0);
    CHECK(stepLimit(4, -1) == 2 && stepLimit(1, -1) == 0 && stepLimit(0, -1) == 25);
    // a garbled setting is Off, and stepping from it goes to the first step
    CHECK(stepIndex(7) == 0 && stepLimit(7, 1) == 1 && stepLimit(99999, -1) == 25);

    // the note's second line, the card's line
    CHECK(pixels(1920, 1080) == "1920 \xC3\x97 1080");
    CHECK(join({ pixels(1920, 1080), "2.8 MB" }) == "1920 \xC3\x97 1080 \xC2\xB7 2.8 MB");
    CHECK(join({ pixels(1920, 1080), "PNG", "2.8 MB" }) == "1920 \xC3\x97 1080 \xC2\xB7 PNG \xC2\xB7 2.8 MB");
    CHECK(join({ pixels(1920, 1080), "", "" }) == "1920 \xC3\x97 1080"); // no size known, no type: pixels only
    CHECK(join({ "", "" }).empty());

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
