"""Bounded networking metrics and real owner resend/ACK hooks, CPU only."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

NAME = "network-metrics"
STAGE = "source"
DESCRIPTION = "bounded networking telemetry: fake clocks, status keys, quantiles, owner ACK/resend hooks"
GUARDS = "Telemetry changes retry behavior, grows history, confuses HTTP/curl statuses, or measures an ACK twice."


def extract(source, signature):
    start = source.index(signature)
    opening = source.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def run(ctx, result):
    compiler = os.environ.get("CXX") or shutil.which("c++")
    if not compiler:
        result.fail("C++ compiler required for production CPU metrics fixture")
        return
    with tempfile.TemporaryDirectory(prefix="network-metrics-") as temporary:
        binary = str(Path(temporary) / "metrics")
        command = [compiler, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-pedantic", "-pthread",
                   "-I" + ctx.path("indra/llcommon"), "-I" + ctx.path("indra/llmessage"),
                   ctx.path("scripts/check/network_metrics_fixture.cpp"),
                   ctx.path("scripts/check/network_metrics_peer.cpp"),
                   ctx.path("indra/llmessage/lltransportcircuitstate.cpp"), "-o", binary]
        try:
            compiled = subprocess.run(command, capture_output=True, text=True, timeout=60)
            if compiled.returncode:
                result.fail(compiled.stdout + compiled.stderr)
                return
            executed = subprocess.run([binary], capture_output=True, text=True, timeout=30)
            if executed.returncode:
                result.fail(executed.stdout + executed.stderr)
                return
            template = Path(ctx.path("scripts/check/network_http_fixture.cpp.in")).read_text()
            policy = Path(ctx.path("indra/llcorehttp/_httppolicy.cpp")).read_text()
            operation = Path(ctx.path("indra/llcorehttp/_httpoprequest.cpp")).read_text()
            service = Path(ctx.path("indra/llcorehttp/_httpservice.cpp")).read_text()
            summary = Path(ctx.path("indra/llcorehttp/httpstats.cpp")).read_text()
            replacements = {
                "HTTP_ERROR_ENUM": extract(Path(ctx.path("indra/llcorehttp/httpcommon.h")).read_text(), "enum HttpError") + ";",
                "HTTP_STATUS": extract(Path(ctx.path("indra/llcorehttp/httpcommon.h")).read_text(), "struct HttpStatus") + ";\n" +
                    extract(Path(ctx.path("indra/llcorehttp/httpcommon.cpp")).read_text(), "std::string HttpStatus::toTerseString() const"),
                "CLASS_STATE": extract(policy, "struct HttpPolicy::ClassState") + ";",
                "ADD_OP": extract(policy, "void HttpPolicy::addOp("),
                "RETRY_OP": extract(policy, "bool HttpPolicy::retryOp("),
                "PROCESS_READY": extract(policy, "HttpService::ELoopSpeed HttpPolicy::processReadyQueue("),
                "FINAL_REPLY": extract(operation, "void HttpOpRequest::stageFromActive("),
                "CANCEL": extract(operation, "HttpStatus HttpOpRequest::cancel("),
                "SERVICE_LOOP": extract(service, "void HttpService::threadRun("),
                "SUMMARY": extract(summary, "void LLCore::HTTPStats::dumpNetworkMetrics("),
            }
            for marker, implementation in replacements.items():
                template = template.replace("// ACTUAL_" + marker, implementation)
            http_source = str(Path(temporary) / "http.cpp")
            Path(http_source).write_text(template)
            http_binary = str(Path(temporary) / "http")
            compiled = subprocess.run([compiler, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
                                       "-Wno-unused-parameter", "-Wno-sign-compare", "-pedantic",
                                       "-I" + ctx.path("indra/llcommon"), "-I" + ctx.path("indra/llcorehttp"), http_source, "-o", http_binary],
                                      capture_output=True, text=True, timeout=60)
            if compiled.returncode:
                result.fail(compiled.stdout + compiled.stderr)
                return
            executed = subprocess.run([http_binary], capture_output=True, text=True, timeout=30)
            if executed.returncode:
                result.fail(executed.stdout + executed.stderr)
                return
            poll = subprocess.run([sys.executable, "-I", ctx.path("scripts/check/eventpoll_1726_instrumentation.py")],
                                  capture_output=True, text=True, timeout=90)
            if poll.returncode:
                result.fail(poll.stdout + poll.stderr)
                return
        except subprocess.TimeoutExpired:
            result.fail("production metrics fixture exceeded its serial CPU time bound")
            return
    result.summary = "production header, cross-TU registry, owner state and extracted HTTP/poll hooks pass CPU fixtures"
