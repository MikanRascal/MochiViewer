"""Production coroutine request drain coupled to real retained HTTP service replies."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from checks.http_allocation import fragment
from checks.http_completion_lane import block
from checks.http_service_allocation import fixture_source

NAME = "http-completion-service"
STAGE = "source"
DESCRIPTION = "actual completion lane + service: retained OOM, 256-cutoff rearm, uncertain status"
GUARDS = "A coalesced coroutine lane strands retained or >256 core replies without another producer (#1727/#1737)."


def run(ctx, result):
    compiler = os.environ.get("CXX") or shutil.which("c++")
    if not compiler:
        result.fail("C++ compiler required for combined completion/service proof")
        return
    root = Path(ctx.root)
    source = (root / "indra/llmessage/llcorehttputil.cpp").read_text()
    # LLSD/headers are payload boundaries, not replacement queues or drains.
    payload = (root / "scripts/check/test_http_status_projection.cpp").read_text()
    llsd = block(payload, "struct LLSD\n{")
    unit = fixture_source(root, tests_override="// INSERT_COMBINED\n")
    unit = "#include <chrono>\n#include <thread>\n" + unit
    unit = unit.replace("class LLSD {};", llsd)
    unit = unit.replace("    using policy_t = unsigned;", "    using ptr_t = std::shared_ptr<HttpRequest>;\n    void setReplyNotifier(std::function<void()>);\n    using policy_t = unsigned;")
    unit = unit.replace("    void clear() { values.clear(); }", "    using iterator = decltype(values)::iterator;\n    iterator begin() { return values.begin(); }\n    iterator end() { return values.end(); }\n    void clear() { values.clear(); }")
    # Visibility only: let the observing consumer assert the production queue
    # mutex is released before a handler runs. No queue implementation changes.
    unit = unit.replace("    LLCoreInt::HttpMutex                mQueueMutex;", "public:\n    LLCoreInt::HttpMutex                mQueueMutex;")
    lane = source.split("// BEGIN HTTP COMPLETION LANE", 1)[1].split("// END HTTP COMPLETION LANE", 1)[0]
    lane = lane[lane.index("class HttpCompletionLane;"):]
    lane += "\nstruct HttpCoroutineCompletion;\n" + block(source, "struct HttpRequestCompletion :")
    constants = list(re.finditer(r'const std::string HttpCoroutineAdapter::(HTTP_RESULTS(?:_[A-Z_]+)?)\("[^"]*"\);', source))
    projection = "struct HttpCoroutineAdapter {\n" + "\n".join("static const std::string " + item.group(1) + ";" for item in constants)
    projection += "\nstatic LLCore::HttpStatus getStatusFromLLSD(const LLSD&);\n};\n"
    projection += "struct HttpCoroHandler { static void writeStatusCodes(LLCore::HttpStatus,const std::string&,LLSD&); static void buildStatusEntry(LLCore::HttpStatus,const std::string&,const LLCore::HttpHeaders::ptr_t&,LLSD&); };\n"
    projection += "\n".join(item.group() for item in constants)
    for start in ("void HttpCoroHandler::writeStatusCodes(", "void HttpCoroHandler::buildStatusEntry(LLCore::HttpStatus status,", "LLCore::HttpStatus HttpCoroutineAdapter::getStatusFromLLSD("):
        projection += "\n" + block(source, start)
    projection += "\nnamespace LLCore {\n" + fragment(root / "indra/llcorehttp/httprequest.cpp", "void HttpRequest::setReplyNotifier(") + "\n}\n"
    start = source.index("                request->setReplyNotifier([weak]() noexcept")
    end = source.index("                });", start) + len("                });")
    notifier = source[start:end]
    test = (root / "scripts/check/test_http_completion_service.cpp.in").read_text()
    test = test.replace("// INSERT_LANE", lane).replace("// INSERT_PROJECTION", projection).replace("// INSERT_NOTIFIER", notifier)
    unit = unit.replace("// INSERT_COMBINED\n", test)
    with tempfile.TemporaryDirectory(prefix="net-1727-service-") as tmp:
        path = Path(tmp, "combined.cpp")
        path.write_text(unit)
        executable = str(Path(tmp, "combined"))
        for command in ([compiler, "-std=c++17", "-O0", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter", "-Wno-sign-compare", "-pthread", "-I" + ctx.path("indra/llcommon"), str(path), "-o", executable], [executable]):
            try:
                tested = subprocess.run(["nice", "-n", "19"] + command, capture_output=True, text=True, timeout=90)
            except subprocess.TimeoutExpired:
                result.fail("bounded serial combined completion/service proof timed out")
                return
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr)
                return
    result.summary = "real service/queue/update/request-work/lane: 319 mixed replies, OOM/cutoff rearm, true uncertain roundtrip and no replay"
