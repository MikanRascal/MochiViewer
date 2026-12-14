"""Compile the actual bounded URL display helper; no viewer or network required."""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "safe-url-display"
STAGE = "source"
DESCRIPTION = "capability URL log display: bounded host-only parsing (production CPU fixtures)"
GUARDS = "#1738: bearer path/query/userinfo/fragment leaks, malformed URL fallback and allocation on log display"


def _target(ctx, rel, patch):
    with open(ctx.path(rel), encoding="utf-8") as stream:
        code = stream.read()
    if '#include "llsafeurldisplay.h"' in code:
        return code, "applied"
    # Before the reserved file window opens, test the exact proposed production
    # function from its unified patch in memory. Never edit another owner's file.
    with open(ctx.path(patch), encoding="utf-8") as stream:
        diff = stream.read().splitlines(True)
    source = code.splitlines(True)
    out, cursor, index = [], 0, 2
    while index < len(diff):
        match = re.match(r"@@ -(\d+)(?:,\d+)? \+\d+(?:,\d+)? @@", diff[index])
        if not match:
            raise ValueError("invalid integration patch hunk")
        start = int(match[1]) - 1
        out.extend(source[cursor:start])
        cursor, index = start, index + 1
        while index < len(diff) and not diff[index].startswith("@@"):
            line = diff[index]
            if line[0] in " -":
                if cursor >= len(source) or source[cursor] != line[1:]:
                    raise ValueError("integration patch needs refresh against reserved dependency: " + rel)
                cursor += 1
            if line[0] in " +":
                out.append(line[1:])
            index += 1
    out.extend(source[cursor:])
    return "".join(out), "pending patch"


def _function(code, signature):
    begin = code.index(signature)
    def end_body(opening):
        depth, end = 1, opening + 1
        while depth:
            depth += (code[end] == "{") - (code[end] == "}")
            end += 1
        return end
    end = end_body(code.index("{", begin))
    # A production function-try-block includes its catch handlers. Do not turn
    # extraction into a rewritten body or silently omit the allocation barrier.
    while True:
        handler = re.match(r"\s*catch\s*\(", code[end:])
        if handler is None:
            break
        end = end_body(code.index("{", end + handler.end()))
    return code[begin:end]


def _sink_source(ctx):
    core, core_state = _target(ctx, "indra/llcorehttp/_httpoprequest.cpp", "agents/codex_net_1738_core_logs.patch")
    coro, coro_state = _target(ctx, "indra/llmessage/llcorehttputil.cpp", "agents/codex_net_1738_coroutine_logs.patch")
    logging = re.sub(r"^\s*//[^\n]*", "", coro, flags=re.M)
    for statement in re.findall(r"\bLL_(?:INFOS|WARNS|DEBUGS|ERRS)\b[\s\S]*?LL_ENDL;", logging):
        if (re.search(r"<<\s*(?:url\b|response->getRequestURL\(|thebody\b|message\b|value\b(?!\.size\())", statement)
                or "getMessage()" in statement or ".toString()" in statement
                or 'httpStatus["error_body"]' in statement):
            raise ValueError("coroutine utility logging bypasses host/body/status privacy")
    with open(ctx.path("scripts/check/network_log_sinks_fixture.cpp.in"), encoding="utf-8") as stream:
        fixture = stream.read()
    for marker, code, signature in (
        ("TRACE_CALLBACK", core, "int HttpOpRequest::debugCallback("),
        ("LOG_MESSAGE_SUCCESS", coro, "void logMessageSuccess("),
        ("LOG_MESSAGE_FAIL", coro, "void logMessageFail("),
    ):
        fixture = fixture.replace("/* PRODUCTION_" + marker + " */", _function(code, signature))
    return fixture, "core %s, coroutine %s" % (core_state, coro_state)


def _viewer_wiring(ctx, result):
    with open(ctx.path("indra/newview/llviewerregion.cpp"), encoding="utf-8") as stream:
        region = stream.read()
    if '#include "llsafeurldisplay.h"' not in region:
        # Helper/core commit is independently useful before the viewer commit.
        return "viewer pending"
    region = re.sub(r"^\s*//[^\n]*", "", region, flags=re.M)
    for statement in re.findall(r"\bLL_(?:INFOS|WARNS|DEBUGS|ERRS)\b[\s\S]*?LL_ENDL;", region):
        if re.search(r"<<\s*(?:url\b|iter->second\b)", statement):
            result.fail("viewer region logging bypasses the bounded host display")
    with open(ctx.path("indra/newview/llfloaterreportbug.cpp"), encoding="utf-8") as stream:
        report = stream.read()
    if '#include "llnetworklogprivacy.h"' not in report:
        result.fail("bug-report path does not use the tested network scrubber")
    if re.search(r"scrub_line\([^\n]*, names\)", report):
        result.fail("bug-report stream drops network continuation state")
    if report.count("LLSafeLog::NetworkLogScrubber network;") != 4:
        result.fail("review new/removed bug-report streams for independent scrubber state")
    if "line.size() <= LLSafeLog::NETWORK_LINE_LIMIT" not in report:
        result.fail("bound input before bug-report regex/header processing")
    for retired in ("SCRUB_CAP", "SCRUB_URL_PATH", "SCRUB_USERINFO", "SCRUB_QUERY"):
        if retired in report:
            result.fail("network URL regex layering returned: " + retired)
    return "viewer wiring checked"


def run(ctx, result):
    viewer_state = _viewer_wiring(ctx, result)
    cxx = os.environ.get("CXX") or shutil.which("c++")
    if not cxx:
        result.fail("C++ compiler required for production URL display fixtures")
        return
    with tempfile.TemporaryDirectory(prefix="net-1738-fixtures-") as tmp:
        exe = os.path.join(tmp, "safe_url_display")
        try:
            compiled = subprocess.run(
                [cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-pedantic",
                 "-I" + ctx.path("indra/llcommon"), ctx.path("scripts/check/test_safe_url_display.cpp"),
                 "-o", exe], capture_output=True, text=True, timeout=60)
            if compiled.returncode:
                result.fail("compile failed:\n" + compiled.stdout + compiled.stderr)
                return
            tested = subprocess.run([exe], capture_output=True, text=True, timeout=15)
            if tested.returncode:
                result.fail("URL display fixtures failed:\n" + tested.stdout + tested.stderr)
                return
            result.summary = tested.stdout.strip()
            fixture, state = _sink_source(ctx)
            source = os.path.join(tmp, "logging_sinks.cpp")
            with open(source, "w", encoding="utf-8") as stream:
                stream.write(fixture)
            compiled = subprocess.run(
                [cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-pedantic",
                 "-I" + ctx.path("indra/llcommon"), source, "-o", exe],
                capture_output=True, text=True, timeout=60)
            if compiled.returncode:
                result.fail("production logging sink compile failed:\n" + compiled.stdout + compiled.stderr)
                return
            tested = subprocess.run([exe], capture_output=True, text=True, timeout=15)
            if tested.returncode:
                result.fail("production logging sink fixtures failed:\n" + tested.stdout + tested.stderr)
                return
            result.summary += "; " + tested.stdout.strip() + "; " + state + "; " + viewer_state
        except subprocess.TimeoutExpired:
            result.fail("bounded URL fixture compile/run timed out")
        except (ValueError, FileNotFoundError) as exc:
            result.fail(str(exc))
