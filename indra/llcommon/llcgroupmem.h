/**
 * @file llcgroupmem.h
 * @brief Linux cgroup memory limits for LLMemoryGovernor (#1631 follow-up): what the
 *        control group we run in lets us use, which MemAvailable and the system PSI
 *        cannot see (systemd user scopes with MemoryHigh / MemoryMax, containers,
 *        systemd-oomd).
 *
 * Header-only and standard-library-only on purpose: scripts/check/checks/memory_cgroup.py
 * compiles scripts/check/test_memory_cgroup.cpp against this file with fixture trees. The
 * file roots are parameters; the production defaults are /proc and /run. Nothing here
 * throws or logs; a missing / garbage file simply contributes nothing.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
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

#ifndef LL_LLCGROUPMEM_H
#define LL_LLCGROUPMEM_H

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <vector>

// HOW IT WORKS
//  - Resolve (once, again when reading fails): /proc/self/cgroup names our group ("0::/path"
//    for v2, "N:memory:/path" for v1); /proc/self/mountinfo says where the cgroup2 (or v1
//    memory) filesystem is mounted -- the mount is never assumed to be /sys/fs/cgroup. If
//    the path is not below the mount (a container that sees only its own subtree through a
//    shared namespace), leading components are dropped until a directory exists.
//  - Every sample walks leaf -> root. At each level: v2 memory.max / memory.high (a number,
//    or "max" = no limit) and, when either is set, memory.current less the inactive file
//    cache (reclaimed before anything is throttled or killed, as `docker stats` does). v1:
//    memory.limit_in_bytes / memory.usage_in_bytes (>= 2^60 = no limit).
//  - Headroom of a level = limit - used. The effective one is the MINIMUM over the limited
//    levels, separately for max (hard OOM kill) and high (throttling starts).
//  - Pressure: our own memory.pressure (the signal systemd-oomd acts on) when readable.
namespace LLCgroupMem
{
constexpr uint64_t kNone = ~0ull;           // no limit / unknown
constexpr uint64_t kV1Unlimited = 1ull << 60;   // v1 reports PAGE_COUNTER_MAX (~2^63) for "no limit"

struct Roots
{
    std::string proc = "/proc";
    std::string run  = "/run";
};

struct Level
{
    std::string rel;                // path below the mount ("" = the root)
    uint64_t max = kNone;           // hard limit, kNone = none
    uint64_t high = kNone;          // v2 memory.high, kNone = none
    uint64_t used = kNone;          // current usage less inactive file cache; kNone if unreadable
};

struct Sample
{
    bool have = false;              // a cgroup with at least one limit or usage file was read
    int version = 0;                // 2 / 1 / 0
    std::string path;               // our cgroup, as /proc/self/cgroup names it
    std::string mount;              // the mount used
    std::string dir;                // resolved directory of our own cgroup
    std::vector<Level> levels;      // leaf first; only levels that have a max or high set
    uint64_t max_avail = kNone;     // min over levels with a max: max - used (0 when over)
    uint64_t high_avail = kNone;    // min over levels with a high: high - used
    uint64_t max_limit = kNone;     // the max of the level that gave max_avail
    uint64_t high_limit = kNone;    // the high of the level that gave high_avail
    uint64_t used = kNone;          // usage of the binding level (max one, else high one)
    uint64_t eff_limit = kNone;     // smallest max / high anywhere (sizes the reserve and caches)
    bool psi_have = false;          // our own memory.pressure was read
    float psi_some10 = 0.f;
    float psi_full10 = 0.f;
    bool oomd = false;              // systemd-oomd is running
    bool oomd_slice = false;        // we are under user.slice, which oomd distros manage by default
};

inline bool readFile(const std::string& path, std::string& out, size_t cap = 16384)
{
    out.clear();
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return false;
    char buf[4096];
    size_t n;
    while (out.size() < cap && (n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    const bool ok = !ferror(f);
    fclose(f);
    return ok;
}

inline bool exists(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

inline bool isDir(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

// "max" -> kNone (valid); digits -> value (valid); anything else -> invalid.
inline bool parseLimit(const std::string& text, uint64_t& out)
{
    size_t b = 0, e = text.size();
    while (b < e && (text[b] == ' ' || text[b] == '\t' || text[b] == '\n')) ++b;
    while (e > b && (text[e - 1] == ' ' || text[e - 1] == '\t' || text[e - 1] == '\n' || text[e - 1] == '\r')) --e;
    const std::string t = text.substr(b, e - b);
    if (t == "max") { out = kNone; return true; }
    if (t.empty() || t[0] < '0' || t[0] > '9') return false;
    errno = 0;
    char* end = nullptr;
    const unsigned long long v = strtoull(t.c_str(), &end, 10);
    if (errno || !end || *end != '\0') return false;
    out = (uint64_t)v;
    return true;
}

// A value in a "key value" stat file (memory.stat); false when absent / garbage.
inline bool statValue(const std::string& text, const char* key, uint64_t& out)
{
    const size_t klen = strlen(key);
    size_t pos = 0;
    while (pos < text.size())
    {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        if (eol - pos > klen && text.compare(pos, klen, key) == 0 && text[pos + klen] == ' ')
        {
            errno = 0;
            char* end = nullptr;
            const unsigned long long v = strtoull(text.c_str() + pos + klen + 1, &end, 10);
            if (errno || end == text.c_str() + pos + klen + 1) return false;
            out = (uint64_t)v;
            return true;
        }
        pos = eol + 1;
    }
    return false;
}

// memory.pressure / /proc/pressure/memory:
//   some avg10=0.00 avg60=0.00 avg300=0.00 total=0
//   full avg10=0.00 avg60=0.00 avg300=0.00 total=0
inline bool parsePsi(const std::string& text, float& some10, float& full10)
{
    bool have = false;
    size_t pos = 0;
    while (pos < text.size())
    {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        const std::string line = text.substr(pos, eol - pos);
        float v = 0.f;
        if (line.compare(0, 5, "some ") == 0 && sscanf(line.c_str() + 5, "avg10=%f", &v) == 1) { some10 = v; have = true; }
        else if (line.compare(0, 5, "full ") == 0 && sscanf(line.c_str() + 5, "avg10=%f", &v) == 1) { full10 = v; have = true; }
        pos = eol + 1;
    }
    return have;
}

inline bool readPsi(const std::string& path, float& some10, float& full10)
{
    std::string t;
    return readFile(path, t, 2048) && parsePsi(t, some10, full10);
}

// mountinfo escapes space, tab, newline and backslash as \040 \011 \012 \134.
inline std::string unescapeMount(const std::string& s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '\\' && i + 3 < s.size() && s[i + 1] >= '0' && s[i + 1] <= '7'
            && s[i + 2] >= '0' && s[i + 2] <= '7' && s[i + 3] >= '0' && s[i + 3] <= '7')
        {
            o += (char)(((s[i + 1] - '0') << 6) | ((s[i + 2] - '0') << 3) | (s[i + 3] - '0'));
            i += 3;
        }
        else o += s[i];
    }
    return o;
}

// Mount points from mountinfo text: the first cgroup2 mount and the first cgroup (v1) mount
// whose super options include "memory".
//   36 35 0:30 / /sys/fs/cgroup rw,nosuid - cgroup2 cgroup2 rw,nsdelegate
inline void parseMountinfo(const std::string& text, std::string& v2mount, std::string& v1mount)
{
    v2mount.clear();
    v1mount.clear();
    size_t pos = 0;
    while (pos < text.size())
    {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        const std::string line = text.substr(pos, eol - pos);
        pos = eol + 1;
        const size_t sep = line.find(" - ");
        if (sep == std::string::npos) continue;
        // pre-separator fields: id parent major:minor root mountpoint options [optional...]
        std::vector<std::string> pre;
        size_t p = 0;
        while (p < sep)
        {
            size_t sp = line.find(' ', p);
            if (sp == std::string::npos || sp > sep) sp = sep;
            pre.push_back(line.substr(p, sp - p));
            p = sp + 1;
        }
        if (pre.size() < 5) continue;
        const std::string mp = unescapeMount(pre[4]);
        // post-separator: fstype source superoptions
        std::vector<std::string> post;
        p = sep + 3;
        while (p <= line.size())
        {
            size_t sp = line.find(' ', p);
            if (sp == std::string::npos) sp = line.size();
            post.push_back(line.substr(p, sp - p));
            p = sp + 1;
        }
        if (post.empty()) continue;
        if (post[0] == "cgroup2" && v2mount.empty()) v2mount = mp;
        else if (post[0] == "cgroup" && v1mount.empty() && post.size() >= 3)
        {
            const std::string& opts = post[2];
            size_t q = 0;
            while (q <= opts.size())
            {
                size_t c = opts.find(',', q);
                if (c == std::string::npos) c = opts.size();
                if (opts.compare(q, c - q, "memory") == 0 && c - q == 6) { v1mount = mp; break; }
                q = c + 1;
            }
        }
    }
}

// /proc/self/cgroup: "0::/path" (v2) and "N:ctrl1,ctrl2:/path" (v1).
inline void parseSelfCgroup(const std::string& text, std::string& v2path, std::string& v1path)
{
    v2path.clear();
    v1path.clear();
    size_t pos = 0;
    while (pos < text.size())
    {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        const std::string line = text.substr(pos, eol - pos);
        pos = eol + 1;
        const size_t c1 = line.find(':');
        if (c1 == std::string::npos) continue;
        const size_t c2 = line.find(':', c1 + 1);
        if (c2 == std::string::npos) continue;
        const std::string ctrls = line.substr(c1 + 1, c2 - c1 - 1);
        const std::string path = line.substr(c2 + 1);
        if (path.empty() || path[0] != '/') continue;
        if (ctrls.empty())
        {
            if (line.compare(0, c1, "0") == 0 && v2path.empty()) v2path = path;
            continue;
        }
        size_t q = 0;
        while (q <= ctrls.size())
        {
            size_t c = ctrls.find(',', q);
            if (c == std::string::npos) c = ctrls.size();
            if (c - q == 6 && ctrls.compare(q, 6, "memory") == 0 && v1path.empty()) v1path = path;
            q = c + 1;
        }
    }
}

// "/a/b/c" -> "/a/b"; "/a" -> ""; "" -> "".
inline std::string parentOf(const std::string& rel)
{
    const size_t s = rel.rfind('/');
    return s == std::string::npos ? std::string() : rel.substr(0, s);
}

// Normalise to "" or "/a/b" (no trailing slash, "/" -> "").
inline std::string cleanRel(const std::string& p)
{
    std::string o = p;
    while (!o.empty() && o.back() == '/') o.pop_back();
    return o;
}

inline std::string humanBytes(uint64_t b)
{
    if (b == kNone) return "none";
    char buf[48];
    if (b >= (1ull << 30)) snprintf(buf, sizeof(buf), "%.2fG", (double)b / (double)(1ull << 30));
    else snprintf(buf, sizeof(buf), "%lluM", (unsigned long long)(b >> 20));
    return buf;
}

// Caches the resolved paths; NOT thread-safe (the governor wraps it in a mutex).
class Reader
{
public:
    explicit Reader(const Roots& roots = Roots()) : mRoots(roots) {}

    // Fills s. s.have is false (and the rest default) when no cgroup memory data is readable.
    void sample(Sample& s)
    {
        s = Sample();
        if (!mResolved)
        {
            if (mRetryIn > 0) --mRetryIn;
            else resolve();
        }
        if (mResolved)
        {
            walk(s);
            if (!s.have && !mLeafOk)
            {
                // Reading failed (group moved / removed, mounts changed): resolve again.
                mResolved = false;
                resolve();
                if (mResolved) walk(s);
            }
        }
        if (!mResolved) mRetryIn = 40;     // ~10 s at the governor's sample rate
        pressureAndOomd(s);
    }

    // Test hook: drop the cache so the next sample resolves again.
    void invalidate() { mResolved = false; mRetryIn = 0; }
    int resolveCount() const { return mResolveCount; }

private:
    Roots mRoots;
    bool mResolved = false;
    int mVersion = 0;
    std::string mMount;     // mount point used
    std::string mRel;       // our cgroup below the mount
    std::string mV2Mount, mV1Mount, mPath;
    bool mLeafOk = false;
    int mRetryIn = 0;
    int mResolveCount = 0;

    void resolve()
    {
        ++mResolveCount;
        mResolved = false;
        std::string cg, mi;
        if (!readFile(mRoots.proc + "/self/cgroup", cg, 8192)) return;
        readFile(mRoots.proc + "/self/mountinfo", mi, 262144);
        std::string v2path, v1path;
        parseSelfCgroup(cg, v2path, v1path);
        parseMountinfo(mi, mV2Mount, mV1Mount);
        // v2 first; the hybrid layout's cgroup2 mount has no memory controller, which
        // walk() notices (no memory file anywhere) and then tries v1.
        if (!v2path.empty() && !mV2Mount.empty() && setPath(2, mV2Mount, v2path)) { mResolved = true; return; }
        if (!v1path.empty() && !mV1Mount.empty() && setPath(1, mV1Mount, v1path)) { mResolved = true; return; }
    }

    bool setPath(int version, const std::string& mount, const std::string& path)
    {
        std::string rel = cleanRel(path);
        // A container sharing the host's cgroup namespace sees only its own subtree at the
        // mount: drop leading components until a directory exists.
        for (;;)
        {
            if (isDir(mount + rel)) break;
            if (rel.empty()) return false;
            const size_t s = rel.find('/', 1);
            rel = s == std::string::npos ? std::string() : rel.substr(s);
        }
        mVersion = version;
        mMount = mount;
        mRel = rel;
        mPath = path;
        return true;
    }

    static bool readNumber(const std::string& file, uint64_t& out, bool& present)
    {
        std::string t;
        present = readFile(file, t, 256);
        return present && parseLimit(t, out);
    }

    // Usage less the inactive file cache (kNone when memory.current is unreadable).
    uint64_t usedOf(const std::string& dir, int version) const
    {
        uint64_t cur = kNone;
        bool present = false;
        if (!readNumber(dir + (version == 2 ? "/memory.current" : "/memory.usage_in_bytes"), cur, present)
            || cur == kNone) return kNone;
        std::string st;
        uint64_t inactive = 0;
        if (readFile(dir + "/memory.stat", st))
        {
            if (!statValue(st, version == 2 ? "inactive_file" : "total_inactive_file", inactive)) inactive = 0;
        }
        return cur > inactive ? cur - inactive : 0;
    }

    void walk(Sample& s)
    {
        mLeafOk = isDir(mMount + mRel);
        s.version = mVersion;
        s.path = mPath;
        s.mount = mMount;
        s.dir = mMount + mRel;
        bool any_file = false;
        std::string rel = mRel;
        for (int guard = 0; guard < 64; ++guard)
        {
            const std::string dir = mMount + rel;
            Level lv;
            lv.rel = rel;
            bool present = false;
            uint64_t v = kNone;
            if (mVersion == 2)
            {
                if (readNumber(dir + "/memory.max", v, present)) lv.max = v;
                any_file = any_file || present;
                if (readNumber(dir + "/memory.high", v, present)) lv.high = v;
                any_file = any_file || present;
            }
            else
            {
                if (readNumber(dir + "/memory.limit_in_bytes", v, present) && v < kV1Unlimited) lv.max = v;
                any_file = any_file || present;
            }
            if (lv.max != kNone || lv.high != kNone)
            {
                lv.used = usedOf(dir, mVersion);
                any_file = true;
                s.levels.push_back(lv);
                const uint64_t lim = lv.max < lv.high ? lv.max : lv.high;
                if (lim < s.eff_limit) s.eff_limit = lim;
            }
            if (rel.empty()) break;
            rel = parentOf(rel);
        }
        s.have = any_file;
        for (const Level& lv : s.levels)
        {
            if (lv.used == kNone) continue;       // cannot tell: contributes nothing
            if (lv.max != kNone)
            {
                const uint64_t h = lv.max > lv.used ? lv.max - lv.used : 0;
                if (h < s.max_avail) { s.max_avail = h; s.max_limit = lv.max; s.used = lv.used; }
            }
            if (lv.high != kNone)
            {
                const uint64_t h = lv.high > lv.used ? lv.high - lv.used : 0;
                if (h < s.high_avail)
                {
                    s.high_avail = h; s.high_limit = lv.high;
                    if (s.max_avail == kNone) s.used = lv.used;
                }
            }
        }
        if (mVersion == 2 && !any_file && !mV1Mount.empty())
        {
            // Hybrid layout: the cgroup2 mount carries no memory controller. Try v1.
            std::string cg;
            std::string v2p, v1p;
            if (readFile(mRoots.proc + "/self/cgroup", cg, 8192))
            {
                parseSelfCgroup(cg, v2p, v1p);
                if (!v1p.empty() && setPath(1, mV1Mount, v1p)) { s = Sample(); walk(s); return; }
            }
        }
    }

    void pressureAndOomd(Sample& s)
    {
        if (mResolved && mVersion == 2)
        {
            s.psi_have = readPsi(mMount + mRel + "/memory.pressure", s.psi_some10, s.psi_full10);
        }
        // systemd-oomd listens on this varlink socket; its unit's cgroup is the fallback.
        s.oomd = exists(mRoots.run + "/systemd/io.systemd.ManagedOOM")
              || (mResolved && !mV2Mount.empty() && isDir(mV2Mount + "/system.slice/systemd-oomd.service"));
        s.oomd_slice = s.path.compare(0, 11, "/user.slice") == 0;
    }
};

// One line for the log / bug report: stable parts only (no usage), so a change means the
// configuration changed.
inline std::string describe(const Sample& s, bool psi_cgroup_used)
{
    std::string o;
    if (!s.have && s.version == 0) o = "no cgroup memory files";
    else
    {
        o = std::string("cgroup v") + std::to_string(s.version) + " " + (s.path.empty() ? "?" : s.path);
        if (s.levels.empty()) o += " limits: none";
        else
        {
            o += " limits:";
            for (const Level& lv : s.levels)
            {
                o += " [" + (lv.rel.empty() ? std::string("/") : lv.rel.substr(lv.rel.rfind('/') + 1));
                if (lv.max != kNone) o += " max=" + humanBytes(lv.max);
                if (lv.high != kNone) o += " high=" + humanBytes(lv.high);
                o += "]";
            }
        }
    }
    o += std::string(" | psi ") + (psi_cgroup_used ? "cgroup" : "system");
    o += std::string(" | systemd-oomd ") + (s.oomd ? "active" : "not running");
    if (s.oomd && s.oomd_slice) o += " (user.slice: managed by default on oomd distros)";
    return o;
}
} // namespace LLCgroupMem

#endif // LL_LLCGROUPMEM_H
