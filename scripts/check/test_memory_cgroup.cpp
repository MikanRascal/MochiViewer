// Fixture tests for indra/llcommon/llcgroupmem.h (cgroup memory limits for LLMemoryGovernor)
// and the governor's state math (extracted from llmemorygovernor.cpp by the check; the
// state-edge section is compiled in only when STATE_MATH is defined).
#include "llcgroupmem.h"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

namespace fs = std::filesystem;
using namespace LLCgroupMem;

static int sFailed = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); ++sFailed; } } while (0)

static const uint64_t MiB = 1024ull * 1024ull;

static fs::path sRoot;

static void put(const fs::path& p, const std::string& text)
{
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}
static std::string num(uint64_t mib) { return std::to_string(mib * MiB) + "\n"; }

// A fresh tree: <root>/proc, <root>/run, <root>/cg (cgroup2 mount), <root>/v1mem (v1 memory mount).
static fs::path fresh(const char* name)
{
    fs::path r = sRoot / name;
    fs::remove_all(r);
    fs::create_directories(r / "proc/self");
    fs::create_directories(r / "run");
    return r;
}
static Roots rootsOf(const fs::path& r) { return Roots{ (r / "proc").string(), (r / "run").string() }; }

static void v2mountinfo(const fs::path& r, const std::string& mountpoint)
{
    put(r / "proc/self/mountinfo",
        "22 1 0:21 / /proc rw,nosuid - proc proc rw\n"
        "35 22 0:30 / " + mountpoint + " rw,nosuid,nodev,noexec,relatime shared:4 - cgroup2 cgroup2 rw,nsdelegate\n");
}

static const char* kScope = "/user.slice/user-1000.slice/user@1000.service/app.slice/app-x.scope";

static void nestedV2(const fs::path& r)
{
    const fs::path cg = r / "cg";
    v2mountinfo(r, cg.string());
    put(r / "proc/self/cgroup", std::string("0::") + kScope + "\n");
    const fs::path leaf = cg / (kScope + 1);
    // leaf: no max, high 3072M, current 2048M of which 512M inactive file cache -> used 1536M
    put(leaf / "memory.max", "max\n");
    put(leaf / "memory.high", num(3072));
    put(leaf / "memory.current", num(2048));
    put(leaf / "memory.stat", "anon 1000\ninactive_file " + std::to_string(512 * MiB) + "\nactive_file 5\n");
    put(leaf / "memory.pressure", "some avg10=12.50 avg60=3.00 avg300=1.00 total=99\nfull avg10=2.25 avg60=0.00 avg300=0.00 total=5\n");
    // app.slice: unlimited
    put(cg / "user.slice/user-1000.slice/user@1000.service/app.slice/memory.max", "max\n");
    put(cg / "user.slice/user-1000.slice/user@1000.service/app.slice/memory.high", "max\n");
    // user@1000.service: max 2560M, current 2304M -> headroom 256M
    const fs::path svc = cg / "user.slice/user-1000.slice/user@1000.service";
    put(svc / "memory.max", num(2560));
    put(svc / "memory.high", "max\n");
    put(svc / "memory.current", num(2304));
    // user-1000.slice: unlimited, user.slice: controller files absent (root-ish)
    put(cg / "user.slice/user-1000.slice/memory.max", "max\n");
    put(cg / "user.slice/user-1000.slice/memory.high", "max\n");
    fs::create_directories(cg / "user.slice");
}

static void testNested()
{
    fs::path r = fresh("nested");
    nestedV2(r);
    Reader rd(rootsOf(r));
    Sample s;
    rd.sample(s);
    CHECK(s.have && s.version == 2);
    CHECK(s.path == kScope);
    CHECK(s.levels.size() == 2);                       // the leaf (high) and user@1000.service (max)
    CHECK(s.max_avail == 256 * MiB);                   // min over ancestors, "max" levels ignored
    CHECK(s.max_limit == 2560 * MiB);
    CHECK(s.used == 2304 * MiB);                       // the binding level's usage
    CHECK(s.high_avail == 1536 * MiB);                 // 3072 - (2048 - 512 inactive file)
    CHECK(s.high_limit == 3072 * MiB);
    CHECK(s.eff_limit == 2560 * MiB);
    CHECK(s.psi_have && s.psi_some10 > 12.4f && s.psi_some10 < 12.6f && s.psi_full10 > 2.2f && s.psi_full10 < 2.3f);
    CHECK(!s.oomd && s.oomd_slice);
    const std::string d = describe(s, s.psi_have);
    CHECK(d.find("max=2.50G") != std::string::npos && d.find("high=3.00G") != std::string::npos);
    CHECK(d.find("psi cgroup") != std::string::npos && d.find("systemd-oomd not running") != std::string::npos);
    // Usage moves, limits do not: the stable description is unchanged.
    put(r / "cg/user.slice/user-1000.slice/user@1000.service/memory.current", num(1000));
    Sample s2;
    rd.sample(s2);
    CHECK(s2.max_avail == 1560 * MiB);
    CHECK(describe(s2, s2.psi_have) == d);
    CHECK(rd.resolveCount() == 1);                     // cached, not re-resolved
    // oomd running
    put(r / "run/systemd/io.systemd.ManagedOOM", "");
    rd.sample(s2);
    CHECK(s2.oomd);
    CHECK(describe(s2, true).find("active") != std::string::npos);
}

static void testUnlimitedAndOver()
{
    fs::path r = fresh("unlimited");
    fs::path cg = r / "cg";
    v2mountinfo(r, cg.string());
    put(r / "proc/self/cgroup", "0::/a/b\n");
    put(cg / "a/b/memory.max", "max\n");
    put(cg / "a/b/memory.high", "max\n");
    put(cg / "a/b/memory.current", num(100));
    put(cg / "a/memory.max", "max\n");
    Reader rd(rootsOf(r));
    Sample s;
    rd.sample(s);
    CHECK(s.have && s.levels.empty() && s.max_avail == kNone && s.high_avail == kNone && s.eff_limit == kNone);
    CHECK(!s.psi_have);                                // no memory.pressure: system PSI is used
    CHECK(describe(s, false).find("limits: none") != std::string::npos);
    CHECK(describe(s, false).find("psi system") != std::string::npos);

    // current above max: headroom 0, never underflows
    put(cg / "a/b/memory.max", num(64));
    rd.sample(s);
    CHECK(s.max_avail == 0 && s.max_limit == 64 * MiB && s.used == 100 * MiB);
    // inactive_file larger than current is clamped
    put(cg / "a/b/memory.stat", "inactive_file " + std::to_string(500 * MiB) + "\n");
    rd.sample(s);
    CHECK(s.used == 0 && s.max_avail == 64 * MiB);
}

static void testGarbage()
{
    {   // memory files that are garbage: no throw, no limit
        fs::path r = fresh("garbage");
        fs::path cg = r / "cg";
        v2mountinfo(r, cg.string());
        put(r / "proc/self/cgroup", "0::/g\n");
        put(cg / "g/memory.max", "banana\n");
        put(cg / "g/memory.high", "12abc\n");
        put(cg / "g/memory.current", "\n");
        put(cg / "g/memory.pressure", "garbage\nsome avg10=zzz\n");
        Reader rd(rootsOf(r));
        Sample s;
        rd.sample(s);
        CHECK(s.max_avail == kNone && s.high_avail == kNone && s.levels.empty() && !s.psi_have);
    }
    {   // limit set but usage unreadable: contributes nothing (cannot compute headroom)
        fs::path r = fresh("nocur");
        fs::path cg = r / "cg";
        v2mountinfo(r, cg.string());
        put(r / "proc/self/cgroup", "0::/g\n");
        put(cg / "g/memory.max", num(100));
        put(cg / "g/memory.current", "xyz\n");
        Reader rd(rootsOf(r));
        Sample s;
        rd.sample(s);
        CHECK(s.max_avail == kNone && s.levels.size() == 1);
    }
    {   // nothing at all: proc missing, empty files
        fs::path r = fresh("empty");
        fs::remove_all(r / "proc");
        Reader rd(rootsOf(r));
        Sample s;
        rd.sample(s);
        CHECK(!s.have && s.version == 0 && s.max_avail == kNone && !s.psi_have);
        CHECK(describe(s, false).find("no cgroup memory files") != std::string::npos);
        put(r / "proc/self/cgroup", "");
        put(r / "proc/self/mountinfo", "\x01\xff garbage - - -\n\n   \n");
        for (int i = 0; i < 100; ++i) rd.sample(s);    // retries are rate limited, never throw
        CHECK(!s.have);
        put(r / "proc/self/cgroup", "0::\n:::\nnot a line\n9:memory:\n");
        rd.invalidate();
        rd.sample(s);
        CHECK(!s.have);
    }
    {   // a cgroup2 path the mount does not contain at all, mount root has nothing
        fs::path r = fresh("nomount");
        v2mountinfo(r, (r / "cg").string());
        put(r / "proc/self/cgroup", "0::/x/y/z\n");
        fs::create_directories(r / "cg");
        Reader rd(rootsOf(r));
        Sample s;
        rd.sample(s);
        CHECK(!s.have && s.max_avail == kNone);
    }
}

static void testContainerSubtree()
{
    // The host path /docker/abc is not visible: the mount IS the container's group.
    fs::path r = fresh("container");
    fs::path cg = r / "cg";
    v2mountinfo(r, cg.string());
    put(r / "proc/self/cgroup", "0::/docker/abc123\n");
    put(cg / "memory.max", num(2048));
    put(cg / "memory.high", "max\n");
    put(cg / "memory.current", num(1024));
    Reader rd(rootsOf(r));
    Sample s;
    rd.sample(s);
    CHECK(s.have && s.max_avail == 1024 * MiB && s.max_limit == 2048 * MiB);
    CHECK(s.path == "/docker/abc123");

    // container with a "0::/" view (cgroup namespace): same
    put(r / "proc/self/cgroup", "0::/\n");
    rd.invalidate();
    rd.sample(s);
    CHECK(s.max_avail == 1024 * MiB);
}

static void testMountinfoParsing()
{
    std::string v2, v1;
    parseMountinfo(
        "1 0 8:1 / / rw - ext4 /dev/sda1 rw\n"
        "40 35 0:33 / /mnt/my\\040cg rw,nosuid shared:5 master:2 - cgroup2 cgroup2 rw\n"
        "41 35 0:34 / /sys/fs/cgroup/memory rw - cgroup cgroup rw,memory\n",
        v2, v1);
    CHECK(v2 == "/mnt/my cg");
    CHECK(v1 == "/sys/fs/cgroup/memory");
    parseMountinfo("41 35 0:34 / /x rw - cgroup cgroup rw,cpu,cpuacct\n", v2, v1);
    CHECK(v2.empty() && v1.empty());
    parseMountinfo("", v2, v1);
    CHECK(v2.empty() && v1.empty());

    std::string p2, p1;
    parseSelfCgroup("12:cpu,cpuacct:/sys\n4:memory:/lim/child\n0::/uni/path\n", p2, p1);
    CHECK(p2 == "/uni/path" && p1 == "/lim/child");
    parseSelfCgroup("4:cpu,memory,pids:/m\n", p2, p1);
    CHECK(p2.empty() && p1 == "/m");

    uint64_t v = 7;
    CHECK(parseLimit("max\n", v) && v == kNone);
    CHECK(parseLimit(" 4096 \n", v) && v == 4096);
    CHECK(!parseLimit("", v) && !parseLimit("-1", v) && !parseLimit("12x", v) && !parseLimit("99999999999999999999999", v));
    float a = 0, b = 0;
    CHECK(parsePsi("some avg10=1.50 avg60=0 avg300=0 total=1\nfull avg10=0.50 avg60=0 avg300=0 total=1\n", a, b) && a > 1.4f && b > 0.4f);
    CHECK(!parsePsi("", a, b));
    CHECK(!parsePsi("some total=3\n", a, b));
}

static void testV1()
{
    fs::path r = fresh("v1");
    fs::path m = r / "v1mem";
    put(r / "proc/self/mountinfo", "41 35 0:34 / " + m.string() + " rw - cgroup cgroup rw,memory\n");
    put(r / "proc/self/cgroup", "12:cpu:/c\n4:memory:/lim/child\n");
    // child: unlimited sentinel; parent: 2048M limit, 1536M used less 256M inactive
    put(m / "lim/child/memory.limit_in_bytes", "9223372036854771712\n");
    put(m / "lim/child/memory.usage_in_bytes", num(100));
    put(m / "lim/memory.limit_in_bytes", num(2048));
    put(m / "lim/memory.usage_in_bytes", num(1536));
    put(m / "lim/memory.stat", "cache 1\ntotal_inactive_file " + std::to_string(256 * MiB) + "\n");
    put(m / "memory.limit_in_bytes", "9223372036854771712\n");
    Reader rd(rootsOf(r));
    Sample s;
    rd.sample(s);
    CHECK(s.have && s.version == 1);
    CHECK(s.levels.size() == 1 && s.max_limit == 2048 * MiB);
    CHECK(s.max_avail == 768 * MiB);                   // 2048 - (1536 - 256)
    CHECK(s.high_avail == kNone);
    CHECK(!s.psi_have);                                // v1 has no memory.pressure

    // Hybrid layout: a cgroup2 mount without a memory controller AND the v1 memory mount.
    fs::path h = fresh("hybrid");
    fs::path uni = h / "unified", mem = h / "mem";
    put(h / "proc/self/mountinfo",
        "35 22 0:30 / " + uni.string() + " rw - cgroup2 cgroup2 rw\n"
        "41 35 0:34 / " + mem.string() + " rw - cgroup cgroup rw,memory\n");
    put(h / "proc/self/cgroup", "4:memory:/svc\n0::/svc\n");
    fs::create_directories(uni / "svc");
    put(mem / "svc/memory.limit_in_bytes", num(512));
    put(mem / "svc/memory.usage_in_bytes", num(500));
    Reader rh(rootsOf(h));
    rh.sample(s);
    CHECK(s.version == 1 && s.max_avail == 12 * MiB);
}

static void testReresolve()
{
    fs::path r = fresh("reresolve");
    fs::path cg = r / "cg";
    v2mountinfo(r, cg.string());
    put(r / "proc/self/cgroup", "0::/one\n");
    put(cg / "one/memory.max", num(100));
    put(cg / "one/memory.current", num(40));
    Reader rd(rootsOf(r));
    Sample s;
    rd.sample(s);
    CHECK(s.max_avail == 60 * MiB && rd.resolveCount() == 1);
    // The group was moved: the old directory is gone, /proc/self/cgroup names the new one.
    fs::remove_all(cg / "one");
    put(r / "proc/self/cgroup", "0::/two\n");
    put(cg / "two/memory.max", num(200));
    put(cg / "two/memory.current", num(50));
    rd.sample(s);
    CHECK(rd.resolveCount() == 2);
    CHECK(s.max_avail == 150 * MiB && s.path == "/two");
}

#ifdef STATE_MATH
static void testStates()
{
    using S = LLMemoryGovernor;
    const U64 limit = 4096 * MiB;
    // A 4 GB scope on a bigger machine: reserve is an eighth of the limit, not 1.5 GB.
    const U64 reserve = computeReserve(limit, 0, true);
    CHECK(reserve == 512 * MiB);
    CHECK(computeReserve(32768 * MiB, 0, false) == (U64)32768 * MiB * 12 / 100);   // 12% of RAM
    CHECK(computeReserve(1024 * MiB, 0, true) == 256 * MiB);                  // floor
    CHECK(computeReserve(262144 * MiB, 0, true) == (std::max)((U64)1536 * MiB, (U64)262144 * MiB * 12 / 100));  // large limit: normal
    CHECK(computeReserve(limit, 800, true) == 800 * MiB);                     // explicit setting wins

    S::SystemMemory sm;
    sm.total = 65536 * MiB;
    // max edges: the available figure (already min'ed with the max headroom) vs the reserve
    sm.avail = 1000 * MiB;
    CHECK(rawState(sm, reserve) == S::COMFORTABLE);
    sm.avail = 767 * MiB;                                                      // < 1.5 x reserve
    CHECK(rawState(sm, reserve) == S::TIGHT);
    sm.avail = 255 * MiB;                                                      // < reserve / 2
    CHECK(rawState(sm, reserve) == S::CRITICAL);
    // high edge: throttling starts at memory.high, TIGHT from `reserve` before it
    sm.avail = 3000 * MiB;
    sm.cg_high_avail = 600 * MiB;
    CHECK(rawState(sm, reserve) == S::COMFORTABLE);
    sm.cg_high_avail = 511 * MiB;
    CHECK(rawState(sm, reserve) == S::TIGHT);
    sm.cg_high_avail = 0;                                                      // over memory.high
    CHECK(rawState(sm, reserve) == S::TIGHT);                                  // max is what makes CRITICAL
    sm.avail = 100 * MiB;
    CHECK(rawState(sm, reserve) == S::CRITICAL);
    // cgroup PSI feeds the same thresholds
    sm.avail = 3000 * MiB;
    sm.cg_high_avail = ~0ull;
    sm.have_psi = true; sm.psi_some10 = 6.f;
    CHECK(rawState(sm, reserve) == S::TIGHT);
    sm.psi_full10 = 6.f;
    CHECK(rawState(sm, reserve) == S::CRITICAL);
    // no cgroup limits at all: the pre-cgroup behaviour
    S::SystemMemory plain;
    plain.total = 32768 * MiB; plain.avail = 20000 * MiB;
    CHECK(rawState(plain, computeReserve(plain.total, 0, false)) == S::COMFORTABLE);
}
#endif

int main()
{
    sRoot = fs::temp_directory_path() / ("memcg_test_" + std::to_string((unsigned long long)::getpid()));
    fs::remove_all(sRoot);
    fs::create_directories(sRoot);
    testNested();
    testUnlimitedAndOver();
    testGarbage();
    testContainerSubtree();
    testMountinfoParsing();
    testV1();
    testReresolve();
#ifdef STATE_MATH
    testStates();
#endif
    fs::remove_all(sRoot);
    if (sFailed) { std::fprintf(stderr, "%d check(s) failed\n", sFailed); return 1; }
    std::puts("memory cgroup fixtures ok");
    return 0;
}
