"""Actual service/policy/curl ownership transactions with inert I/O boundaries."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from checks.http_allocation import fragment, header, production_parts

NAME = "http-service-allocation"
STAGE = "source"
DESCRIPTION = "HTTP service startup, real policy pop retention, partial curl add and uncertain write finalization"
GUARDS = "Half-popped queues, partially published startup, leaked attached handles, replay of uncertain writes."


def fixture_source(root, tests_override=None):
    """Assemble the real core fixture for standalone or combined consumers."""
    core = root / "indra/llcorehttp"
    parts = production_parts(core)
    extra = (root / "scripts/check/test_http_service_allocation.cpp.in").read_text()
    substitutions = {
        "SERVICE_HEADER": header(core / "_httpservice.h").replace("protected:", "public:"),
        "READY_HEADER": header(core / "_httpreadyqueue.h"),
        "RETRY_HEADER": header(core / "_httpretryqueue.h"),
        "POLICY_HEADER": header(core / "_httppolicy.h").replace("protected:", "public:"),
        "TRANSPORT_HEADER": header(core / "httpassetobservations.h") + header(core / "_httplibcurl.h").replace("protected:", "public:"),
        "FLUSH_FAILURES": fragment(core / "_httpservice.cpp", "void flushAllocationFailures()"),
        "ASSIGN_STATUS": fragment(core / "_httplibcurl.cpp", "void assignPreservingSendEvidence("),
        "CALLBACK_FAILURE": fragment(core / "_httpoprequest.cpp", "void recordCallbackAllocationFailure("),
        "CAPACITY_FAILURE": fragment(core / "_httpoprequest.cpp", "void recordCallbackCapacityFailure("),
        "BODY_CAP": fragment(core / "_httpoprequest.cpp", "size_t reply_body_cap("),
        "BUFFER_APPEND": fragment(core / "bufferarray.cpp", "size_t BufferArray::append("),
    }
    policy_source = (core / "_httppolicy.cpp").read_text()
    start = policy_source.index("struct HttpPolicy::ClassState")
    opening = policy_source.index("{", start)
    depth, end = 1, opening + 1
    while depth:
        depth += (policy_source[end] == "{") - (policy_source[end] == "}")
        end += 1
    substitutions["POLICY_CLASS"] = policy_source[start:end] + ";"
    request_source = (core / "_httpoprequest.cpp").read_text()
    request_header = (core / "_httpoprequest.h").read_text()
    substitutions["REQUEST_EVIDENCE"] = request_header[
        request_header.index("    bool                mPreRequestArmed"):
        request_header.index("    CURL *              mCurlHandle;")]
    start = request_source.index("    if (wanted_hdr_size >= op->mCurlTempLen)")
    end = request_source.index("    memcpy(op->mCurlTemp", start)
    substitutions["HEADER_SCRATCH"] = request_source[start:end]
    methods = {
        "POLICY_METHODS": ("_httppolicy.cpp", (
            "HttpPolicy::HttpPolicy(", "HttpPolicy::~HttpPolicy(", "void HttpPolicy::start()",
            "void HttpPolicy::shutdown()", "void HttpPolicy::addOp(",
            "bool HttpPolicy::cancel(",
            "HttpService::ELoopSpeed HttpPolicy::processReadyQueue()", "int HttpPolicy::getReadyCount(")),
        "SERVICE_METHODS": ("_httpservice.cpp", (
            "HttpService::HttpService()", "HttpService::~HttpService()", "HttpStatus HttpService::init(",
            "bool HttpService::term()", "HttpStatus HttpService::startThread()", "void HttpService::shutdown()",
            "void HttpService::stopRequested()",
            "std::shared_ptr<HttpOperation> HttpService::takeStopOperation()",
            "void HttpService::returnStopOperation(",
            "bool HttpService::cancel(", "bool HttpService::processControlQueue()",
            "void HttpService::noteAllocationFailure(", "HttpService::ELoopSpeed HttpService::processRequestQueue(")),
        "TRANSPORT_METHODS": ("_httplibcurl.cpp", (
            "HttpLibcurl::HttpLibcurl(", "HttpLibcurl::~HttpLibcurl()", "void HttpLibcurl::start(",
            "void HttpLibcurl::shutdown()", "void HttpLibcurl::addOp(", "void HttpLibcurl::preparePending()",
            "void HttpLibcurl::retireCurl(", "void HttpLibcurl::preparationFailed()",
            "void HttpLibcurl::finishPending()", "bool HttpLibcurl::resumePending()",
            "bool HttpLibcurl::retryDerivedAllocation(", "void HttpLibcurl::countRetry(",
            "void HttpLibcurl::cancelRequest(", "bool HttpLibcurl::completeRequest(",
            "bool HttpLibcurl::cancel(",
            "int HttpLibcurl::getActiveCount()", "int HttpLibcurl::getActiveCountInClass(",
            "HttpLibcurl::HandleCache::HandleCache()", "HttpLibcurl::HandleCache::~HandleCache()",
            "CURL * HttpLibcurl::HandleCache::getHandle()", "void HttpLibcurl::HandleCache::freeHandle(")),
        "REQUEST_STAGE_METHODS": ("_httpoprequest.cpp", (
            "void HttpOpRequest::stageFromRequest(", "void HttpOpRequest::stageFromReady(", "HttpStatus HttpOpRequest::cancel()",
            "void HttpOpRequest::visitNotifier(", "void HttpOpRequest::recordRequestResult(")),
        "REQUEST_STARTUP_METHODS": ("httprequest.cpp", (
            "HttpStatus HttpRequest::createService()", "HttpStatus HttpRequest::destroyService()", "HttpStatus HttpRequest::startThread()",
            "HttpHandle HttpRequest::requestStopThread(")),
        "CALLBACKS": ("_httpoprequest.cpp", (
            "size_t HttpOpRequest::writeCallback(", "size_t HttpOpRequest::readCallback(",
            "int HttpOpRequest::seekCallback(", "size_t HttpOpRequest::headerCallback(",
            "CURLcode HttpOpRequest::curlSslCtxCallback(", "int HttpOpRequest::sslCertVerifyCallback(",
            "int HttpOpRequest::debugCallback(")),
    }
    for name, (path, signatures) in methods.items():
        substitutions[name] = "\n".join(fragment(core / path, signature) for signature in signatures)
    for name, body in substitutions.items():
        extra = extra.replace("@" + name + "@", body)
    class_part, extra = extra.split("// EXTRA\n", 1)
    extra_part, tests = extra.split("// TESTS\n", 1)
    parts.update(SERVICE_CLASS=class_part, SERVICE_EXTRA=extra_part,
                 SERVICE_TESTS=tests if tests_override is None else tests_override)
    template = "#define HTTP_ALLOCATION_SERVICE_FIXTURE\n" + (root / "scripts/check/test_http_allocation.cpp").read_text()
    for name, body in parts.items():
        template = template.replace("// INSERT_" + name + "\n", body + "\n")
    return template


def run(ctx, result):
    compiler = os.environ.get("CXX") or shutil.which("c++")
    if not compiler:
        result.fail("C++ compiler required for actual HTTP service fixtures")
        return
    template = fixture_source(Path(ctx.root))
    scratch = Path(os.environ.get("TMPDIR", ctx.path("agents/.net-1737-fixture-tmp")))
    scratch.mkdir(parents=True, exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(prefix="http-service-allocation-", dir=scratch) as temporary:
            source = Path(temporary) / "service.cpp"
            binary = Path(temporary) / "service"
            source.write_text(template)
            compiled = subprocess.run(
                [compiler, "-std=c++17", "-O0", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
                 "-Wno-sign-compare", "-pthread", "-I" + ctx.path("indra/llcommon"), str(source), "-o", str(binary)],
                capture_output=True, text=True, timeout=60)
            if compiled.returncode:
                result.fail(compiled.stdout + compiled.stderr)
                return
            tested = subprocess.run([str(binary)], capture_output=True, text=True, timeout=20)
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr)
                return
    except subprocess.TimeoutExpired:
        result.fail("service fixture exceeded bounded serial CPU time")
        return
    result.summary = "actual startup/policy/service/curl methods: allocation-index rollback, retained pop, partial add, no uncertain-write replay"
