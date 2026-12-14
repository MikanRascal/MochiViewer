"""Public HTTP ingress allocation transactions, without transport or a viewer."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from checks.http_allocation import production_parts, header, fragment
from checks.inventory_resync_admission import body

NAME = "http-facade-admission"
STAGE = "source"
DESCRIPTION = "HTTP public methods: allocator faults, explicit Busy/Closed, original body/callback ownership and one completion"
GUARDS = "A constructor/setup fault escapes, leaks a body owner, consumes a callback or reports an accepted operation as unsent."


def fixture(root):
    root = Path(root)
    core = root / "indra/llcorehttp"
    parts = production_parts(core)
    hosts = (root / "scripts/check/http_facade_admission_fixture.cpp.in").read_text()
    types, hosts = hosts.split("// CLASSES\n", 1)
    classes, extra = hosts.split("// EXTRA\n", 1)
    extra, tests = extra.split("// TESTS\n", 1)
    parts["STATUS"] += "\n" + types.replace("@BUFFER_HEADER@", header(core / "bufferarray.h")).replace(
        "@HEADERS_HEADER@", header(core / "httpheaders.h"))
    parts["OP_HEADER"] += "\n" + header(core / "_httpopsetget.h")
    parts["SERVICE_CLASS"] = classes
    request = (core / "httprequest.cpp").read_text()
    methods, declarations = [], []
    for found in re.finditer(r"^HttpHandle HttpRequest::(\w+)\(", request, re.M):
        if found[1] == "requestStopThread":
            continue  # actual preallocated stop has the separate service fixture
        # Resolve repeated overload markers from the exact current suffix.
        head = body(request[found.start():], found[0])
        start = found.start()
        method = request[start:start + len(head)]
        tail = request[start + len(head):]
        while tail.lstrip().startswith("catch ("):
            opening = tail.index("catch (")
            catch = body(tail, "catch (")
            method += tail[:opening] + catch
            tail = tail[opening + len(catch):]
        methods.append(method)
        signature = head[:head.index("{")].replace("HttpHandle HttpRequest::", "HttpHandle ").strip()
        signature = re.sub(r"\s*try$", "", signature)
        declarations.append(signature + ";")
    methods.append(fragment(core / "httprequest.cpp", "HttpStatus HttpRequest::getStatus() const"))
    for path, signatures in (
        ("_httpoprequest.cpp", ("HttpStatus HttpOpRequest::setupGet(", "HttpStatus HttpOpRequest::setupGetByteRange(",
          "HttpStatus HttpOpRequest::setupPost(", "HttpStatus HttpOpRequest::setupPut(", "HttpStatus HttpOpRequest::setupDelete(",
          "HttpStatus HttpOpRequest::setupPatch(", "HttpStatus HttpOpRequest::setupCopy(", "HttpStatus HttpOpRequest::setupMove(",
          "void HttpOpRequest::setupCommon(", "size_t HttpOpRequest::retainedBytes() const", "HttpStatus HttpOpRequest::reservePayloadBytes()")),
    ):
        for signature in signatures:
            method = fragment(core / path, signature)
            methods.append(method)
            signature = method[:method.index("{")].replace("HttpOpRequest::", "").strip()
            if "retainedBytes" in signature:
                signature += " override"
            extra = extra.replace("@REQUEST_DECLARATIONS@", "@REQUEST_DECLARATIONS@\n" + signature + ";")
    extra = extra.replace("@REQUEST_DECLARATIONS@", "")
    source = (core / "_httpservice.cpp").read_text()
    start = source.index("const HttpService::OptionDescriptor HttpService::sOptionDesc[]")
    end = source.index("};", start) + 2
    parts["SERVICE_EXTRA"] = extra.replace("@BUFFER_SOURCE@", header(core / "bufferarray.cpp")).replace(
        "@HEADERS_SOURCE@", header(core / "httpheaders.cpp")).replace("@OPTION_SOURCE@", header(core / "_httpopsetget.cpp"))
    parts["SERVICE_EXTRA"] += "\nnamespace LLCore {\n" + source[start:end] + "\n" + "\n".join(methods) + "\n}\n"
    parts["SERVICE_TESTS"] = tests
    template = "#define HTTP_ALLOCATION_SERVICE_FIXTURE\n" + (root / "scripts/check/test_http_allocation.cpp").read_text()
    template = template.replace("enum EPolicyOption { PO_TRACE, PO_LAST };", fragment(core / "httprequest.h", "enum EPolicyOption") + ";")
    decls = "\n".join(declarations).replace("HttpOptions::ptr_t", "std::shared_ptr<HttpOptions>").replace(
        "HttpHeaders::ptr_t", "std::shared_ptr<HttpHeaders>").replace("HttpHandler::ptr_t", "std::shared_ptr<HttpHandler>")
    decls += "\nHttpStatus getStatus() const;\n" + fragment(core / "httprequest.h", "HttpHandle rejectRequest(")
    template = template.replace("class HttpHandler;", "class HttpHandler;\nclass HttpOptions;\nclass HttpHeaders;\nclass BufferArray;")
    template = template.replace("HttpStatus update(long usecs);", "HttpStatus update(long usecs);\n" + decls)
    template = template.replace("void addRef() { ++references; }", "void addRef() { ++references; }\n    unsigned getRefCount() const { return references; }")
    for marker, text in parts.items():
        template = template.replace("// INSERT_" + marker + "\n", text + "\n")
    return template


def run(ctx, result):
    compiler = os.environ.get("CXX") or shutil.which("c++")
    if not compiler:
        result.fail("C++ compiler required for actual public ingress fixture")
        return
    scratch = os.environ.get("TMPDIR") or os.path.expanduser("~/.cache/slipstream-build-tmp/net-1734-checks")
    os.makedirs(scratch, exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(prefix="net-1734-facade-", dir=scratch) as directory:
            cpp, binary = Path(directory) / "facade.cpp", Path(directory) / "facade"
            cpp.write_text(fixture(ctx.root))
            built = subprocess.run([compiler, "-std=c++17", "-O0", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
                                    "-Wno-sign-compare", "-I" + ctx.path("indra/llcorehttp"), str(cpp), "-o", str(binary)],
                                   capture_output=True, text=True, timeout=60)
            if built.returncode:
                result.fail(built.stdout + built.stderr)
                return
            tested = subprocess.run([str(binary)], capture_output=True, text=True, timeout=20)
            if tested.returncode:
                result.fail(tested.stdout + tested.stderr + "exit=" + str(tested.returncode))
                return
    except subprocess.TimeoutExpired:
        result.fail("public ingress fixture exceeded bounded serial execution")
        return
    result.summary = "actual 13 public methods/setup/options/queues: allocation-index sweep, original body+handler retained, Busy/Closed and one accepted completion"
