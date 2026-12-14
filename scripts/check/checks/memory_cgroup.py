"""Memory governor cgroup awareness: parsers, headroom, state edges, robustness (Linux only)."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

NAME = "memory-cgroup"
STAGE = "source"
DESCRIPTION = "cgroup v2/v1 memory limits: min headroom over ancestors, high/max state edges, garbage-proof"
GUARDS = "Viewer OOM-killed (systemd-oomd / MemoryMax scope / container) with no crash report: the governor only saw system MemAvailable (#1631 follow-up)."


def block(source, start_text):
    """Text from start_text through its matching closing brace (and a trailing ; if any)."""
    start = source.index(start_text)
    opening = source.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    if source[end] == ';':
        end += 1
    return source[start:end]


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++")
    if not cxx:
        result.fail("C++ compiler required for the cgroup fixtures")
        return
    gov = Path(ctx.path("indra/llcommon/llmemorygovernor.cpp")).read_text()
    header = Path(ctx.path("indra/llcommon/llmemorygovernor.h")).read_text()
    # Production wiring that the fixtures cannot reach.
    for passed, reason in [
        ("(std::min)(out.avail, (U64)cg.max_avail)" in gov, "avail must be capped by the cgroup max headroom"),
        ("sampleCgroup(out);" in gov, "readSystemMemory must sample the cgroup"),
        ("computeBudget(next, etotal, (std::min)(s.avail, s.cg_high_avail), reserve)" in gov,
         "budget must see the memory.high headroom"),
        ("LLMemoryGovernor::getAvailBytes()" in Path(ctx.path("indra/llcommon/llsys.cpp")).read_text(),
         "LLMemoryInfo::getAvailableMemoryKB must use the governor's figure"),
        ("LLMemoryGovernor::cgroupSummary()" in Path(ctx.path("indra/newview/llfloaterreportbug.cpp")).read_text(),
         "Help > Report Bug must show the cgroup line"),
    ]:
        if not passed:
            result.fail(reason)
    state = ("#include <algorithm>\n#include <cstdint>\n"
             "using U64 = uint64_t; using U32 = uint32_t; using F32 = float;\n"
             "constexpr U64 MB = 1024ull * 1024ull;\n"
             "struct LLMemoryGovernor {\n  enum EState : U32 { COMFORTABLE = 0, TIGHT = 1, CRITICAL = 2 };\n  " +
             block(header, "struct SystemMemory") + "\n};\n"
             "namespace {\n" + block(gov, "U64 clampU64(") + "\n" + block(gov, "U64 computeReserve(") + "\n" +
             block(gov, "U32 rawState(") + "\n}\n#define STATE_MATH 1\n")
    test = ctx.path("scripts/check/test_memory_cgroup.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp, "test.cpp")
        src.write_text(state + '#include "' + test + '"\n')
        exe = str(Path(tmp, "test"))
        proc = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
                               "-I" + ctx.path("indra/llcommon"), str(src), "-o", exe],
                              capture_output=True, text=True)
        if proc.returncode:
            result.fail(proc.stdout + proc.stderr)
            return
        proc = subprocess.run([exe], cwd=tmp, capture_output=True, text=True)
        if proc.returncode:
            result.fail(proc.stdout + proc.stderr)
            return
    result.summary = "v2 nested min headroom, v1/hybrid, container subtree, re-resolve, garbage files, state edges"
