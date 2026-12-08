"""#1731: exact nonfatal startup primitive, real Boost fibers and allocation faults."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

NAME = "coroutine-admission"
STAGE = "source"
DESCRIPTION = "nonfatal coroutine admission: exact production primitive, pre-entry allocation faults and real yield"
GUARDS = "#1731: fatal seed startup allocation, dangling launch captures and replay after body entry"


def _function(code, signature):
    begin = code.index(signature)
    return code[begin:code.index("\n}\n", begin) + 3]


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++")
    if not cxx:
        result.fail("C++ compiler required")
        return
    boost = Path(ctx.options.get("seed_boost_root", os.path.expanduser(
        "~/.cache/slipstream-build-tmp/net-1731/boost")))
    if not (boost / "include/boost/fiber/fiber.hpp").exists():
        # A source-only checkout may not have third-party installables yet.
        # Never turn this into a fictitious PASS of the fault/yield fixture.
        result.warn("real Boost fixture not run: provide --opt seed_boost_root=DIR (headers + lib/sse/release)")
        result.summary = "fixture unavailable; allocation/yield validation owed"
        return
    code = Path(ctx.path("indra/llcommon/llcoros.cpp")).read_text(encoding="utf-8")
    header = Path(ctx.path("indra/llcommon/llcoros.h")).read_text(encoding="utf-8")
    fixture = Path(ctx.path("scripts/check/coroutine_admission_fixture.cpp.in")).read_text(encoding="utf-8")
    api = header[header.index("    enum class LaunchStatus"):header.index("\n    /**", header.index("    enum class LaunchStatus"))]
    data = header[header.index("    struct CoroData: public"):header.index("    // Identify the current coroutine's CoroData.")]
    snippets = {
        "LAUNCH_API": api,
        "CORODATA": data,
        "CORODATA_CTOR": code[code.index("LLCoros::CoroData::CoroData(const std::string& name)"):code.index("LLCoros::CoroData::CoroData(int n)")],
        "DISTINCT_NAME": _function(code, "std::string LLCoros::generateDistinctName("),
        "TRY_LAUNCH": _function(code, "LLCoros::LaunchResult LLCoros::tryLaunchImpl("),
        "BODY_WRAPPER": _function(code, "void LLCoros::runCallable("),
    }
    for marker, snippet in snippets.items():
        if marker == "TRY_LAUNCH":
            snippet = snippet.replace("boost::fibers::protected_fixedsize_stack(mStackSize)", "FaultStack(mStackSize)")
        fixture = fixture.replace("/* PRODUCTION_" + marker + " */", snippet)
    with tempfile.TemporaryDirectory(prefix="seed-coroutine-") as tmp:
        source, exe = Path(tmp) / "fixture.cpp", Path(tmp) / "fixture"
        source.write_text(fixture, encoding="utf-8")
        try:
            compiled = subprocess.run(
                [cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-pthread",
                 "-I" + str(boost / "include"), str(source),
                 str(boost / "lib/sse/release/libboost_fiber.a"), str(boost / "lib/sse/release/libboost_context.a"),
                 "-o", str(exe)], capture_output=True, text=True, timeout=60)
            if compiled.returncode:
                result.fail("startup fixture compile failed:\n" + compiled.stdout + compiled.stderr)
                return
            ran = subprocess.run([str(exe)], capture_output=True, text=True, timeout=15)
            if ran.returncode:
                result.fail("startup fixture failed:\n" + ran.stdout + ran.stderr)
                return
            result.summary = ran.stdout.strip()
        except subprocess.TimeoutExpired:
            result.fail("bounded coroutine admission fixture timed out")
