"""One-multi production worker/queue/transport with inert curl and clock boundaries."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from checks.http_service_allocation import fixture_source
from checks.http_allocation import fragment
NAME = 'http-event-loop'
STAGE = 'source'
DESCRIPTION = 'actual single-multi service: deadline selection, retained handoffs, wake and bounded shutdown ownership'
GUARDS = 'Lost wake, per-class blocking poll, busy long-poll spin, cleanup while producers borrow multi, accepted write loss.'


def source(root):
    core = root / 'indra/llcorehttp'
    tests = (root / 'scripts/check/http_event_loop.cpp.in').read_text()
    result = '#define LIBCURL_VERSION_NUM 0x080200\n' + fixture_source(root, tests_override=tests)
    result = result.replace('#include <algorithm>', '#include <algorithm>\n#include <cmath>\n#include <thread>')
    result = result.replace('void HttpService::threadRun(LLCoreInt::HttpThread*) {} // no real thread runs',
                            fragment(core/'_httpservice.cpp','void HttpService::threadRun('))
    result = result.replace('void HttpLibcurl::policyUpdated(unsigned) {}',
                            fragment(core/'_httplibcurl.cpp','void HttpLibcurl::policyUpdated('))
    result = result.replace('@EVENT_EXTRA@','')
    extra = '\n'.join(fragment(core/path,signature) for path, signature in (
        ('_httppolicy.cpp','HttpTime HttpPolicy::nextStartDelay() const'),
        ('_httppolicy.cpp','HttpRequest::policy_t HttpPolicy::createPolicyClass()'),
        ('_httpservice.cpp','HttpRequest::policy_t HttpService::createPolicyClass()'),
        ('_httppolicy.cpp','HttpPolicyClass & HttpPolicy::getClassOptions('),
        ('_httplibcurl.cpp','HttpService::ELoopSpeed HttpLibcurl::processTransport()'),
        ('_httplibcurl.cpp','HttpTime HttpLibcurl::pendingDelay() const'),
        ('_httplibcurl.cpp','long HttpLibcurl::nativeTimeout() const'),
        ('_httplibcurl.cpp','CURLMcode HttpLibcurl::wait('),
        ('_httplibcurl.cpp','bool HttpLibcurl::connectionObservation('),
        ('_httplibcurl.cpp','void HttpLibcurl::sampleConnections() noexcept')))
    extra += '\nnamespace LLHttp {\n' + fragment(core/'httpcommon.cpp','void cleanup()') + '\n}\n'
    result = result.replace('// Setup and policy completion/retry decisions',extra+'\n// Setup and policy completion/retry decisions')
    result = result.replace('void HttpLibcurl::sampleConnections() noexcept {} // observation boundary; actual body in event-loop fixture', '')
    result = result.replace('    bool timedJoin(unsigned) { return true; }\n    bool joinable() { return false; }',
        '    bool timedJoin(unsigned) { return !fixture::joinBlocked; }\n    bool joinable() { return fixture::joinBlocked; }')
    result = result.replace('inline bool failThread = false,', 'inline bool joinBlocked = false;\ninline bool failThread = false,')
    result = result.replace('struct CURLM { unsigned attached = 0; };',
        '''struct CURLM { unsigned attached = 0; };
namespace fixture {
inline std::function<void(unsigned)> onPoll;
inline unsigned polls=0, performs=0, nativeWakes=0, infos=0, globalCleanups=0;
inline long sampleProtocol=2;
inline long timeoutMs=-1, lastDelay=-1, totalCap=0, hostCap=-1;
inline bool pollError=false, wakeError=false, observationKnown=false;
}
void curl_global_cleanup() { ++fixture::globalCleanups; }
struct LLThread { static void registerThreadID() {} };
struct LLContinueError {};
namespace boost { namespace this_thread { struct disable_interruption { disable_interruption() {} }; } }
#define LL_PROFILER_SET_THREAD_NAME(name)
#define LOG_UNHANDLED_EXCEPTION(message) ((void)0)
#define CRASH_ON_UNHANDLED_EXCEPTION(message) std::abort()
''')
    result = result.replace('constexpr CURLMcode CURLM_OK = 0, CURLM_OUT_OF_MEMORY = 3;',
        '''constexpr CURLMcode CURLM_OK = 0, CURLM_BAD_HANDLE = 1, CURLM_OUT_OF_MEMORY = 3;
constexpr int CURLMSG_DONE=1, CURLMOPT_PIPELINING=1, CURLPIPE_NOTHING=0;
constexpr int CURLMOPT_MAX_HOST_CONNECTIONS=2, CURLMOPT_MAX_TOTAL_CONNECTIONS=3, CURLMOPT_MAXCONNECTS=4;
constexpr int CURLPIPE_MULTIPLEX=2;
namespace LLCore { namespace AssetTrial { inline bool enabled() { return false; } } }
struct CURLMsg { int msg=0; CURL* easy_handle=nullptr; struct { CURLcode result=0; } data; };
CURLMcode curl_multi_perform(CURLM*,int* running) { ++fixture::performs; *running=1; return CURLM_OK; }
CURLMsg* curl_multi_info_read(CURLM*,int* remaining) { ++fixture::infos; *remaining=0; return nullptr; }
CURLMcode curl_multi_timeout(CURLM*,long* value) { *value=fixture::timeoutMs; return CURLM_OK; }
CURLMcode curl_multi_poll(CURLM*,void*,unsigned,int milliseconds,int* descriptors)
{
    ++fixture::polls; fixture::lastDelay=milliseconds; *descriptors=0;
    fixtureClock += static_cast<unsigned>(milliseconds)*1000;
    if (fixture::onPoll) fixture::onPoll(milliseconds);
    return fixture::pollError ? CURLM_BAD_HANDLE : CURLM_OK;
}
void check_curl_multi_setopt(CURLM*,int option,long value)
{
    if (option==CURLMOPT_MAX_HOST_CONNECTIONS) fixture::hostCap=value;
    if (option==CURLMOPT_MAX_TOTAL_CONNECTIONS) fixture::totalCap=value;
}
''')
    result = result.replace('CURLMcode curl_multi_wakeup(CURLM*) { return CURLM_OK; }',
        'CURLMcode curl_multi_wakeup(CURLM*) { ++fixture::nativeWakes; return fixture::wakeError ? CURLM_BAD_HANDLE : CURLM_OK; }')
    result = result.replace('    if constexpr (std::is_same_v<Value, void*>)',
        """    if (info==CURLINFO_HTTP_VERSION || info==CURLINFO_CONN_ID)
    {
        if (!fixture::observationKnown) return 1;
        if constexpr (std::is_arithmetic_v<Value>) *value=info==CURLINFO_HTTP_VERSION ? fixture::sampleProtocol : 17;
        return CURLE_OK;
    }
    if constexpr (std::is_same_v<Value, void*>)""")
    result = result.replace('    void recordHTTPRequest() {}', '    static void dumpNetworkMetrics(uint64_t) {}\n    void recordHTTPRequest() {}')
    return result


def run(ctx, result):
    compiler = os.environ.get('CXX') or shutil.which('c++')
    if not compiler:
        result.fail('C++ compiler required'); return
    with tempfile.TemporaryDirectory(prefix='http-event-loop-') as temporary:
        cpp = Path(temporary)/'event.cpp'; binary = Path(temporary)/'event'
        cpp.write_text(source(Path(ctx.root)))
        try:
            compiled = subprocess.run([compiler,'-std=c++17','-O0','-Wall','-Wextra','-Werror',
                '-Wno-unused-parameter','-Wno-sign-compare','-Wno-type-limits','-pthread','-I'+ctx.path('indra/llcommon'),str(cpp),'-o',str(binary)],
                capture_output=True,text=True,timeout=60)
            if compiled.returncode:
                result.fail(compiled.stdout+compiled.stderr); return
            ran = subprocess.run([str(binary)],capture_output=True,text=True,timeout=20)
            if ran.returncode:
                result.fail(ran.stdout+ran.stderr); return
        except subprocess.TimeoutExpired:
            result.fail('bounded production event-loop fixture timeout'); return
    result.summary = 'actual one-multi worker/transport/queue and policy deadlines; wake/detach race, full refusal, recovery and join quarantine pass'
