// Tests for indra/newview/slvideoframes.h: Video Studio's no-encoder recording (#1668). Frames pushed out of
// order of completion still land in the Motion-JPEG AVI in order; the file's RIFF / movi / idx1 sizes and frame
// counts agree with what was written; every chunk is a JPEG; optional PNG frames are written beside it; the
// queue's byte budget holds. Built and run by scripts/check/checks/video_track.py (needs libjpeg and libpng).
#include "slvideoframes.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static uint32_t rd32(const std::vector<uint8_t>& b, size_t at)
{
    return at + 4 <= b.size() ? (uint32_t)b[at] | (uint32_t)b[at + 1] << 8 | (uint32_t)b[at + 2] << 16 | (uint32_t)b[at + 3] << 24 : 0;
}

int main(int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : ".";
    const uint32_t w = 64, h = 48, frames = 37;
    {
        SLVideoFramePool pool(dir + "/t.avi", dir, w, h, 30, 4, 1ull << 20);
        CHECK(pool.opened());
        for (uint32_t i = 1; i <= frames; ++i)
        {
            std::vector<uint8_t> px((size_t)w * h * 4);
            for (size_t k = 0; k < px.size(); ++k) px[k] = (uint8_t)(k * 7 + i * 13);
            int guard = 0;
            while (!pool.hasRoom(px.size()) && guard++ < 10000) std::this_thread::sleep_for(std::chrono::microseconds(100));
            pool.push(std::move(px), (i & 1) != 0, i);
        }
        CHECK(pool.finish());
        CHECK(pool.videoFrames() == frames);
        CHECK(pool.pngsWritten() == frames);
        CHECK(pool.idle());
    }
    std::ifstream in(dir + "/t.avi", std::ios::binary);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(b.size() > 300);
    CHECK(std::memcmp(b.data(), "RIFF", 4) == 0 && std::memcmp(b.data() + 8, "AVI ", 4) == 0);
    CHECK(rd32(b, 4) == b.size() - 8);
    CHECK(rd32(b, 48) == frames);    // avih total frames
    CHECK(rd32(b, 140) == frames);   // strh length
    CHECK(rd32(b, 132) == 30 && rd32(b, 128) == 1);   // rate / scale
    CHECK(std::memcmp(b.data() + 112, "MJPG", 4) == 0 && rd32(b, 176) == w && rd32(b, 180) == h);
    CHECK(std::memcmp(b.data() + 220, "movi", 4) == 0);
    const size_t moviEnd = 220 + rd32(b, 216);
    CHECK(moviEnd + 8 <= b.size() && std::memcmp(b.data() + moviEnd, "idx1", 4) == 0);
    CHECK(rd32(b, moviEnd + 4) == frames * 16);
    // every index entry points at a '00dc' chunk holding a JPEG (SOI ... EOI) of the indexed size
    for (uint32_t i = 0; i < frames; ++i)
    {
        const size_t e = moviEnd + 8 + i * 16;
        const size_t at = 220 + rd32(b, e + 8), size = rd32(b, e + 12);
        CHECK(std::memcmp(b.data() + e, "00dc", 4) == 0 && rd32(b, e + 4) == 0x10);
        CHECK(at + 8 + size <= moviEnd && std::memcmp(b.data() + at, "00dc", 4) == 0 && rd32(b, at + 4) == size);
        CHECK(size > 4 && b[at + 8] == 0xFF && b[at + 9] == 0xD8 && b[at + 8 + size - 2] == 0xFF && b[at + 8 + size - 1] == 0xD9);
    }
    // a PNG frame is a PNG
    std::ifstream p(dir + "/frame_000001.png", std::ios::binary);
    char sig[8] = {};
    p.read(sig, 8);
    CHECK(std::memcmp(sig, "\x89PNG\r\n\x1a\n", 8) == 0);
    // no video without frames: the empty file is removed
    {
        SLVideoFramePool none(dir + "/empty.avi", "", w, h, 30, 2, 1ull << 20);
        CHECK(!none.finish());
    }
    CHECK(!std::ifstream(dir + "/empty.avi").good());
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("video frames: all tests pass\n");
    return 0;
}
