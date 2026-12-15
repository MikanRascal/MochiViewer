/**
 * @file mochi_diff.cpp
 * @brief Fast binary delta generator emitting MZDIFF1 patches (bsdiff-style ctrl/diff/extra
 *        streams with zlib compression) for Mochi Viewer releases.
 *
 * Build:
 *   Linux:   g++ -O2 -std=c++17 scripts/updater/mochi_diff.cpp -lz -o mochi_diff
 *   Windows: clang-cl /O2 /std:c++17 /EHsc scripts/updater/mochi_diff.cpp zlib.lib /Fe:mochi_diff.exe
 *
 * Usage:
 *   mochi_diff <old_file> <new_file> <out_patch> [--level N]
 */

#include <zlib.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace
{
    constexpr char MZDIFF_MAGIC[8] = { 'M', 'Z', 'D', 'I', 'F', 'F', '1', '\0' };
    constexpr size_t ANCHOR_LEN = 16;
    constexpr size_t INDEX_STEP = 8;

    void append_u64le(std::vector<uint8_t>& out, uint64_t v)
    {
        for (int i = 0; i < 8; ++i) out.push_back((uint8_t)((v >> (8 * i)) & 0xffu));
    }

    void append_i64le(std::vector<uint8_t>& out, int64_t s)
    {
        uint64_t u = 0;
        std::memcpy(&u, &s, sizeof(u));
        append_u64le(out, u);
    }

    uint64_t hash16(const uint8_t* p)
    {
        uint64_t a = 0, b = 0;
        std::memcpy(&a, p, 8);
        std::memcpy(&b, p + 8, 8);
        uint64_t h = a * 0x9e3779b185ebca87ull ^ (b + 0xc2b2ae3d27d4eb4full);
        h ^= h >> 33;
        h *= 0xff51afd7ed558ccdull;
        h ^= h >> 33;
        return h;
    }

    bool read_all(const std::string& path, std::vector<uint8_t>& out)
    {
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        if (!in) return false;
        const std::streamoff sz = in.tellg();
        if (sz < 0) return false;
        out.resize((size_t)sz);
        in.seekg(0, std::ios::beg);
        if (sz > 0 && !in.read(reinterpret_cast<char*>(out.data()), sz)) return false;
        return true;
    }

    bool zlib_compress(const std::vector<uint8_t>& in, std::vector<uint8_t>& out, int level)
    {
        z_stream zs{};
        if (deflateInit(&zs, level) != Z_OK) return false;
        struct Guard { z_stream* z; ~Guard() { deflateEnd(z); } } g{ &zs };

        out.clear();
        uint8_t buf[64 * 1024];
        size_t pos = 0;
        int rc = Z_OK;
        while (rc != Z_STREAM_END)
        {
            if (zs.avail_in == 0 && pos < in.size())
            {
                const uInt chunk = (uInt)std::min<size_t>(in.size() - pos, 1u << 20);
                zs.next_in = const_cast<Bytef*>(in.data() + pos);
                zs.avail_in = chunk;
                pos += chunk;
            }
            zs.next_out = buf;
            zs.avail_out = sizeof(buf);
            const int flush = (pos == in.size() && zs.avail_in == 0) ? Z_FINISH : Z_NO_FLUSH;
            rc = deflate(&zs, flush);
            if (rc != Z_OK && rc != Z_STREAM_END && rc != Z_BUF_ERROR) return false;
            const size_t produced = sizeof(buf) - zs.avail_out;
            if (produced > 0) out.insert(out.end(), buf, buf + produced);
        }
        return true;
    }

    // Open-addressed anchor index with 2-way associative slots per bucket so common patterns
    // (like repeated function prologues) still retain distinct occurrences.
    struct AnchorIndex
    {
        static constexpr uint32_t EMPTY = 0xffffffffu;
        size_t mask = 0;
        std::vector<uint32_t> slot0;
        std::vector<uint32_t> slot1;

        void build(const std::vector<uint8_t>& old_data)
        {
            if (old_data.size() < ANCHOR_LEN) return;
            const size_t num_anchors = (old_data.size() - ANCHOR_LEN) / INDEX_STEP + 1;
            size_t cap = 1024;
            while (cap < num_anchors * 2 && cap < (1u << 25)) cap <<= 1;
            mask = cap - 1;
            slot0.assign(cap, EMPTY);
            slot1.assign(cap, EMPTY);

            for (size_t pos = 0; pos + ANCHOR_LEN <= old_data.size(); pos += INDEX_STEP)
            {
                const size_t idx = (size_t)(hash16(old_data.data() + pos) & mask);
                if (slot0[idx] == EMPTY)
                {
                    slot0[idx] = (uint32_t)pos;
                }
                else
                {
                    slot1[idx] = slot0[idx];
                    slot0[idx] = (uint32_t)pos;
                }
            }
        }
    };

    // Extends a candidate match forward while the net match score stays positive, allowing
    // short runs of differing bytes (such as relocated x64 CALL/JMP offsets) to stay in the
    // diff stream instead of splitting into tiny fragments.
    size_t extend_forward(const std::vector<uint8_t>& old_d, size_t old_off,
                          const std::vector<uint8_t>& new_d, size_t new_off,
                          size_t& exact_matches_out)
    {
        const size_t max_len = std::min(old_d.size() - old_off, new_d.size() - new_off);
        int64_t score = 0;
        int64_t best_score = 0;
        size_t best_len = 0;
        size_t matches = 0;
        size_t best_matches = 0;

        for (size_t i = 0; i < max_len; ++i)
        {
            if (old_d[old_off + i] == new_d[new_off + i])
            {
                ++score;
                ++matches;
            }
            else
            {
                score -= 2;
            }
            if (score >= best_score)
            {
                best_score = score;
                best_len = i + 1;
                best_matches = matches;
            }
            else if (best_score - score > 64)
            {
                break;
            }
        }
        exact_matches_out = best_matches;
        return best_len;
    }

    size_t extend_backward(const std::vector<uint8_t>& old_d, size_t old_off,
                           const std::vector<uint8_t>& new_d, size_t new_off,
                           size_t new_limit)
    {
        const size_t max_back = std::min(old_off, new_off - new_limit);
        int64_t score = 0;
        int64_t best_score = 0;
        size_t best_back = 0;
        for (size_t i = 1; i <= max_back; ++i)
        {
            if (old_d[old_off - i] == new_d[new_off - i])
                ++score;
            else
                score -= 2;
            if (score >= best_score)
            {
                best_score = score;
                best_back = i;
            }
            else if (best_score - score > 48)
            {
                break;
            }
        }
        return best_back;
    }

    struct Match
    {
        size_t new_start = 0;
        size_t old_start = 0;
        size_t len       = 0;
    };
}

int main(int argc, char** argv)
{
    if (argc < 4)
    {
        std::cerr << "usage: mochi_diff <old_file> <new_file> <out_patch> [--level N]\n";
        return 2;
    }
    const std::string old_path = argv[1];
    const std::string new_path = argv[2];
    const std::string out_path = argv[3];
    int level = 6;
    for (int i = 4; i < argc; ++i)
    {
        if (std::string(argv[i]) == "--level" && i + 1 < argc)
        {
            level = std::atoi(argv[++i]);
            if (level < 1) level = 1;
            if (level > 9) level = 9;
        }
    }

    std::vector<uint8_t> old_d, new_d;
    if (!read_all(old_path, old_d))
    {
        std::cerr << "mochi_diff: cannot read " << old_path << "\n";
        return 1;
    }
    if (!read_all(new_path, new_d))
    {
        std::cerr << "mochi_diff: cannot read " << new_path << "\n";
        return 1;
    }
    if (old_d.size() >= (1ull << 32) || new_d.size() >= (1ull << 31))
    {
        std::cerr << "mochi_diff: file exceeds supported size\n";
        return 1;
    }

    AnchorIndex index;
    index.build(old_d);

    std::vector<Match> matches;
    size_t scan = 0;
    size_t last_new_end = 0;
    size_t last_old_end = 0;

    while (scan + ANCHOR_LEN <= new_d.size() && !index.slot0.empty())
    {
        // Prefer continuing near last_old_end (same code section / small offset shift) first.
        uint32_t candidates[3];
        int ncand = 0;
        if (last_old_end + (scan - last_new_end) + ANCHOR_LEN <= old_d.size())
        {
            const size_t predicted = last_old_end + (scan - last_new_end);
            if (std::memcmp(old_d.data() + predicted, new_d.data() + scan, ANCHOR_LEN) == 0)
            {
                candidates[ncand++] = (uint32_t)predicted;
            }
        }
        const size_t bucket = (size_t)(hash16(new_d.data() + scan) & index.mask);
        if (index.slot0[bucket] != AnchorIndex::EMPTY) candidates[ncand++] = index.slot0[bucket];
        if (index.slot1[bucket] != AnchorIndex::EMPTY) candidates[ncand++] = index.slot1[bucket];

        size_t best_old = 0;
        size_t best_len = 0;
        size_t best_exact = 0;

        for (int c = 0; c < ncand; ++c)
        {
            const size_t cand = candidates[c];
            if (cand + ANCHOR_LEN > old_d.size()) continue;
            if (std::memcmp(old_d.data() + cand, new_d.data() + scan, ANCHOR_LEN) != 0) continue;
            size_t exact = 0;
            const size_t len = extend_forward(old_d, cand, new_d, scan, exact);
            if (exact > best_exact)
            {
                best_exact = exact;
                best_len = len;
                best_old = cand;
            }
        }

        if (best_exact >= 24)
        {
            const size_t back = extend_backward(old_d, best_old, new_d, scan, last_new_end);
            Match m;
            m.new_start = scan - back;
            m.old_start = best_old - back;
            m.len       = best_len + back;
            matches.push_back(m);
            scan = m.new_start + m.len;
            last_new_end = scan;
            last_old_end = m.old_start + m.len;
        }
        else
        {
            ++scan;
        }
    }

    // Serialize into MZDIFF1 ctrl / diff / extra streams.
    std::vector<uint8_t> ctrl_raw, diff_raw, extra_raw;
    ctrl_raw.reserve((matches.size() + 1) * 24);

    size_t cur_new = 0;
    int64_t cur_old = 0;

    for (const Match& m : matches)
    {
        // Literal gap before this match (extra stream), if any.
        if (m.new_start > cur_new)
        {
            const size_t gap = m.new_start - cur_new;
            const int64_t seek = (int64_t)m.old_start - cur_old;
            append_u64le(ctrl_raw, 0);
            append_u64le(ctrl_raw, gap);
            append_i64le(ctrl_raw, seek);
            extra_raw.insert(extra_raw.end(), new_d.begin() + cur_new, new_d.begin() + m.new_start);
            cur_new = m.new_start;
            cur_old = (int64_t)m.old_start;
        }
        else if ((int64_t)m.old_start != cur_old)
        {
            const int64_t seek = (int64_t)m.old_start - cur_old;
            append_u64le(ctrl_raw, 0);
            append_u64le(ctrl_raw, 0);
            append_i64le(ctrl_raw, seek);
            cur_old = (int64_t)m.old_start;
        }

        // Add block for this match (diff stream).
        append_u64le(ctrl_raw, m.len);
        append_u64le(ctrl_raw, 0);
        append_i64le(ctrl_raw, 0);
        const size_t base = diff_raw.size();
        diff_raw.resize(base + m.len);
        for (size_t i = 0; i < m.len; ++i)
        {
            diff_raw[base + i] = (uint8_t)(new_d[m.new_start + i] - old_d[m.old_start + i]);
        }
        cur_new += m.len;
        cur_old += (int64_t)m.len;
    }

    if (cur_new < new_d.size())
    {
        const size_t tail = new_d.size() - cur_new;
        append_u64le(ctrl_raw, 0);
        append_u64le(ctrl_raw, tail);
        append_i64le(ctrl_raw, 0);
        extra_raw.insert(extra_raw.end(), new_d.begin() + cur_new, new_d.end());
    }

    std::vector<uint8_t> ctrl_z, diff_z, extra_z;
    if (!zlib_compress(ctrl_raw, ctrl_z, level)
        || !zlib_compress(diff_raw, diff_z, level)
        || !zlib_compress(extra_raw, extra_z, level))
    {
        std::cerr << "mochi_diff: zlib compression failed\n";
        return 1;
    }

    std::vector<uint8_t> hdr;
    hdr.reserve(40);
    hdr.insert(hdr.end(), MZDIFF_MAGIC, MZDIFF_MAGIC + 8);
    append_u64le(hdr, new_d.size());
    append_u64le(hdr, ctrl_z.size());
    append_u64le(hdr, diff_z.size());
    append_u64le(hdr, extra_z.size());

    std::ofstream out(out_path, std::ios::binary | std::ios::trunc);
    if (!out)
    {
        std::cerr << "mochi_diff: cannot write " << out_path << "\n";
        return 1;
    }
    out.write(reinterpret_cast<const char*>(hdr.data()), (std::streamsize)hdr.size());
    if (!ctrl_z.empty())  out.write(reinterpret_cast<const char*>(ctrl_z.data()),  (std::streamsize)ctrl_z.size());
    if (!diff_z.empty())  out.write(reinterpret_cast<const char*>(diff_z.data()),  (std::streamsize)diff_z.size());
    if (!extra_z.empty()) out.write(reinterpret_cast<const char*>(extra_z.data()), (std::streamsize)extra_z.size());
    if (!out.flush())
    {
        std::cerr << "mochi_diff: write failed\n";
        return 1;
    }

    const uint64_t total = hdr.size() + ctrl_z.size() + diff_z.size() + extra_z.size();
    std::cout << "mochi_diff: " << old_d.size() << " -> " << new_d.size()
              << " bytes, patch " << total << " bytes ("
              << (new_d.empty() ? 0.0 : (100.0 * (double)total / (double)new_d.size()))
              << "%), matches=" << matches.size()
              << " [ctrl=" << ctrl_z.size() << " diff=" << diff_z.size() << " extra=" << extra_z.size() << "]\n";
    return 0;
}
