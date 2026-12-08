#!/usr/bin/env python3
"""Actual texture completion/retry methods, response/options and refcount CPU fixture."""
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

def extract(source, signature):
    start = source.index(signature)
    opening = source.index("{", start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def main():
    root = Path(__file__).resolve().parents[2]
    check = root / "scripts/check"
    compiler = os.environ.get("CXX") or shutil.which("c++")
    if not compiler: raise SystemExit("C++ compiler required")
    worker = (root / "indra/newview/lltexturefetch.cpp").read_text()
    retry = (root / "indra/newview/llhttpretrypolicy.cpp").read_text()
    common_h = (root / "indra/llcorehttp/httpcommon.h").read_text()
    def without_includes(path):
        return re.sub(r"^#include[^\n]*\n", "", path.read_text(), flags=re.MULTILINE)
    core = root / "indra/llcorehttp"
    bodies = {
        "HTTP_ERROR": extract(common_h, "enum HttpError") + ";",
        "HTTP_STATUS": extract(common_h, "struct HttpStatus") + ";",
        "REFCOUNT": without_includes(core / "_refcounted.h").split("/**\n * boost::intrusive_ptr", 1)[0] + "}\n#endif\n",
        "RESPONSE_HEADER": without_includes(core / "httpresponse.h"),
        "RESPONSE_SOURCE": without_includes(core / "httpresponse.cpp"),
        "RETRY_PARSER": extract(retry, "bool LLAdaptiveRetryPolicy::getSecondsUntilRetryAfter("),
        "WORKER_COMPLETION": extract(worker, "void LLTextureFetchWorker::onCompleted("),
        "PAYLOAD_COMMIT": extract(worker, "S32 LLTextureFetchWorker::callbackHttpGet("),
        "WAKE_RETRY": extract(worker, "void LLTextureFetchWorker::retryHttpWake("),
        "OPTIONS_PREPARE": extract(worker, "bool LLTextureFetchWorker::prepareHttpOptions("),
        "WAIT_RETRY": extract(worker, "if (mLoaded && mHttpSemanticRetry)"),
        "MISSING_BRANCH": extract(worker, "if (http_not_found == mGetStatus)"),
        "BUSY_BRANCH": extract(worker, "else if (http_service_unavail == mGetStatus)").removeprefix("else "),
        "CORRUPT_BRANCH": extract(worker, "else if (mDecodedDiscard < 0)").removeprefix("else "),
    }
    template = (check / "net1733_worker_fixture.cpp.in").read_text()
    for key, body in bodies.items():
        marker = "// ACTUAL_" + key
        if template.count(marker) != 1: raise SystemExit("Missing/duplicate extraction marker: " + key)
        template = template.replace(marker, body)
    print("Actual worker/response/retry extraction SHA256:", hashlib.sha256("\n".join(bodies.values()).encode()).hexdigest(), flush=True)
    with tempfile.TemporaryDirectory(prefix="net1733-texture-") as directory:
        temp = Path(directory)
        cpp = temp / "worker.cpp"; binary = temp / "worker"
        cpp.write_text(template)
        (temp / "lldefs.h").write_text("// inert platform definitions for HttpOptions.cpp\n")
        subprocess.run([compiler, "-std=c++17", "-O0", "-Wall", "-Wextra", "-Werror", "-Wno-reorder", "-Wno-unused-parameter", "-pedantic",
                        "-I" + str(temp), "-I" + str(root / "indra/llcorehttp"), "-I" + str(root / "indra/llcommon"),
                        str(cpp), "-o", str(binary)], check=True, timeout=60)
        subprocess.run([str(binary)], check=True, timeout=20)
if __name__ == "__main__": main()
