"""Compile actual request evidence, status, policy completion and retry scheduling.

Only curl's scalar boundary, logs, clock, transport and terminal delivery host are
inert. No requests execute. The retained Pending contract remains #1737-owned.
"""
from pathlib import Path
import runpy


def fixture(root):
    root = Path(root)
    def read(path):
        return (root / path).read_text()
    body = runpy.run_path(str(root / "scripts/check/checks/http_policy_core.py"))["body"]
    fragment = runpy.run_path(str(root / "scripts/check/checks/http_allocation.py"))["fragment"]
    source = read("scripts/check/http_policy_core_fixture.cpp.in")
    source = source[:source.index("int main()")]
    source = source.replace("#include <algorithm>", '#include <curl/curl.h>\n#include \"httpassettrial.h\"\n#include \"httptextureretry.h\"\n#include "httpbytebudget.h"\n#include <cstdio>\n#include <cstring>\n#include <type_traits>\n#include <algorithm>')
    preamble = read("scripts/check/http_write_retry_fixture.cpp.in")
    before, tests = preamble.split("// FIXTURE_TESTS\n")
    source = source.replace('namespace LLCore\n{\nstruct HttpStatus', before + '\nnamespace LLCore\n{\nstruct HttpStatus', 1)
    common = read("indra/llcorehttp/httpcommon.h")
    status = common[common.index("struct HttpStatus\n{"):common.index("}; // end struct HttpStatus") + 2]
    source = source.replace("@ERRORS@", "")
    source = source.replace(body(source, "struct HttpStatus") + ";",
                            body(common, "enum HttpError") + ";\n" + status)
    source = source.replace("struct BufferArray { void addRef() {} };", """struct BufferArray {
        std::string payload;
        void addRef() {}
        size_t size() const { return payload.size(); }
        size_t read(size_t offset, char* bytes, size_t length) const {
            std::memcpy(bytes, payload.data() + offset, length); return length;
        }
    };""")
    op = body(source, "struct HttpOpRequest")
    op = op.replace(body(op, "void stageFromActive(HttpService*)"),
                    "void stageFromActive(HttpService*);")
    header = read("indra/llcorehttp/_httpoprequest.h")
    enum = body(header, "enum EMethod") + ";"
    evidence = header[header.index("    bool                mPreRequestArmed"):
                      header.index("    CURL *              mCurlHandle;")]
    additions = enum + evidence + """
    EMethod mReqMethod = HOR_GET;
    CURL* mCurlHandle = nullptr;
    bool mCurlActive = false, mCallbackAllocationFailed = false;
    size_t mCurlBodyPos = 0;
    int mReplyRetryAfter = 0;
    size_t mReplyLength = 0, mCurlTempLen = 0;
    BufferArray* mReplyBody = nullptr;
    curl_slist* mCurlHeaders = nullptr;
    char* mCurlTemp = nullptr;
    HttpByteCredit mScratchBytes;
    HttpStatus delivered = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);
    void configurePreRequest(CURL*) noexcept;
    void recordRequestResult(CURL*, CURLcode) noexcept;
    bool mayRetryRequest() const noexcept;
    static int preRequestCallback(void*, char*, char*, int, int) noexcept;
    static size_t readCallback(void*, size_t, size_t, void*);
    static int seekCallback(void*, curl_off_t, int);
    template<typename T> static std::shared_ptr<T> fromHandle(void* value) {
        return std::static_pointer_cast<T>(static_cast<HttpOpRequest*>(value)->shared_from_this());
    }
    void configureOptionsFixture();
    HttpStatus configureInitialFixture();
    void addAsReply()
    {
        pending = true;
        if (failCompletion) throw std::bad_alloc();
        if (!completions) { ++completions; delivered = mStatus; }
        pending = false;
    }
"""
    source = source.replace(body(source, "struct HttpOpRequest"), op[:-1] + additions + "}")
    source = source.replace("struct HttpOpRequest\n{", "struct HttpOpRequest : std::enable_shared_from_this<HttpOpRequest>\n{")
    source = source.replace("bool cancel(HttpHandle);", """bool cancel(HttpHandle);
    bool retryOp(const HttpOpRequest::ptr_t&);
    bool stageAfterCompletion(const HttpOpRequest::ptr_t&);
    HttpPolicyRole classRole(HttpRequest::policy_t) const noexcept;""")
    source = source.replace("unsigned count = 0;", "unsigned count = 0; static void countRetry(int) {}")
    policy = read("indra/llcorehttp/_httppolicy.cpp")
    request = read("indra/llcorehttp/_httpoprequest.cpp")
    implementation = read("indra/llcorehttp/httpcommon.cpp")
    methods = "\n".join(body(policy, marker) for marker in (
        "HttpPolicy::HttpPolicy(", "HttpPolicy::~HttpPolicy(",
        "HttpRequest::policy_t HttpPolicy::createPolicyClass(", "void HttpPolicy::shutdown(",
        "void HttpPolicy::addOp(", "HttpService::ELoopSpeed HttpPolicy::processReadyQueue(",
        "bool HttpPolicy::cancel(", "HttpPolicyRole HttpPolicy::classRole(", "bool HttpPolicy::retryOp(", "bool HttpPolicy::stageAfterCompletion("))
    methods += "\n" + "\n".join(fragment(root / "indra/llcorehttp/_httpoprequest.cpp", marker) for marker in (
        "void HttpOpRequest::configurePreRequest(", "int HttpOpRequest::preRequestCallback(",
        "void HttpOpRequest::recordRequestResult(", "bool HttpOpRequest::mayRetryRequest(",
        "void HttpOpRequest::stageFromActive(", "size_t HttpOpRequest::readCallback(",
        "int HttpOpRequest::seekCallback("))
    prepare = body(request, "HttpStatus HttpOpRequest::prepareRequest(")
    prefix_start = prepare.index("configurePreRequest(mCurlHandle);")
    prefix_end = prepare.index("check_curl_easy_setopt(mCurlHandle, CURLOPT_NOPROGRESS", prefix_start)
    methods += "\nHttpStatus HttpOpRequest::configureInitialFixture() {\n" + prepare[prefix_start:prefix_end]
    methods += "\nreturn HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_SUCCESS);\n}\n"
    options_end = 'check_curl_easy_setopt(mCurlHandle, CURLOPT_NOBODY, nobody);'
    options = prepare[prepare.index("long follow_redirect(1L);"):
                      prepare.index(options_end) + len(options_end)]
    switch_start = prepare.index("switch (mReqMethod)")
    switch = body(prepare[switch_start:], "switch (mReqMethod)")
    methods += "\nvoid HttpOpRequest::configureOptionsFixture() {\n" + options
    methods += "\n(void)dnsCacheTimeout; (void)lastModified;\n" + switch + "\n}\n"
    helpers = """
    std::atomic<uint64_t> sClassBackoffs[HTTP_POLICY_CLASS_LIMIT];
    std::atomic<uint64_t> sClassPausedUntil[HTTP_POLICY_CLASS_LIMIT];
    struct HTTPStats {
        static HTTPStats& instance() { static HTTPStats stats; return stats; }
        void recordResultCode(unsigned) {}
        void recordDataUp(size_t) {}
    };
    std::string HttpStatus::toString() const { return "S"; }
    std::string HttpStatus::toTerseString() const { return "S"; }
    void recordCallbackAllocationFailure(void* value) noexcept {
        auto* op = static_cast<HttpOpRequest*>(value);
        op->mCallbackAllocationFailed = true;
        op->mStatus = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
        op->mStatus.markMayHaveBeenSent();
    }
"""
    helpers += body(implementation, "bool HttpStatus::isRetryable() const") + "\n"
    helpers += body(policy, "bool is_busy_status(") + "\n"
    source = source.replace("@CLASS@", body(policy, "struct HttpPolicy::ClassState") + ";\n" + helpers)
    source = source.replace("@METHODS@", methods)
    source = source.replace("@SETUP@", body(request, "void HttpOpRequest::setupCommon("))
    source = source.replace("#define LL_WARNS(...) std::cerr", "#define LL_WARNS(...) LogSink{}")
    transport_source = read("indra/llcorehttp/_httplibcurl.cpp")
    transport = body(transport_source, "bool HttpLibcurl::completeRequest(")
    hook = "op->recordRequestResult(handle, status);"
    if hook in transport:
        first = transport.index(hook)
        recycled = transport.index("retireCurl(op);")
        if first >= recycled:
            raise ValueError("transport result hook runs after handle recycling")
        result = hook
    else:
        # Allows fixture development during the parent's serial #1737 window.
        # The source check below still FAILS until the actual hook is committed.
        result = hook
    cleanup = body(transport_source, "void HttpLibcurl::retireCurl(")
    cleanup = cleanup.replace("void HttpLibcurl::retireCurl(const opReqPtr_t& op)",
                              "void CleanupHost::retireCurl(const HttpOpRequest::ptr_t& op)")
    return source + "\n" + tests.replace("// PRODUCTION_TRANSPORT_RESULT", result).replace(
        "// PRODUCTION_CURL_RETIRE", cleanup)
