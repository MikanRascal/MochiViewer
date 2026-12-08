// HttpStatus and projection bodies are inserted verbatim. LLSD/headers are
// inert value boundaries; no viewer, transport, request or live write is linked.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>
#include <sstream>
#include "llsafeurldisplay.h"
#define LL_WARNS(...) std::ostringstream()
#define LL_ENDL '\n'

static bool denyAllocation = false;
static unsigned rejectedAllocations = 0;
[[gnu::noinline]] void* operator new(std::size_t size)
{
    if (denyAllocation) { ++rejectedAllocations; throw std::bad_alloc(); }
    if (void* memory = std::malloc(size ? size : 1)) return memory;
    throw std::bad_alloc();
}
[[gnu::noinline]] void operator delete(void* memory) noexcept { std::free(memory); }
[[gnu::noinline]] void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }
using U32 = std::uint32_t;
#define llassert(value) assert(value)

struct LLSD
{
    using Boolean = bool;
    using Integer = int;
    using String = std::string;
    enum class Kind { Undefined, BooleanValue, IntegerValue, StringValue, MapValue };
    Kind kind = Kind::Undefined;
    bool boolean = false;
    int integer = 0;
    std::string text;
    std::map<std::string, LLSD> fields;
    static LLSD emptyMap() { LLSD value; value.kind = Kind::MapValue; return value; }
    LLSD& operator[](const std::string& key) { kind = Kind::MapValue; return fields[key]; }
    const LLSD& operator[](const std::string& key) const
    {
        static const LLSD missing;
        const auto found = fields.find(key);
        return found == fields.end() ? missing : found->second;
    }
    LLSD& operator=(bool value) { kind = Kind::BooleanValue; boolean = value; return *this; }
    LLSD& operator=(int value) { kind = Kind::IntegerValue; integer = value; return *this; }
    LLSD& operator=(const std::string& value) { kind = Kind::StringValue; text = value; return *this; }
    int asInteger() const { return integer; }
    bool asBoolean() const { return boolean; }
    bool isBoolean() const { return kind == Kind::BooleanValue; }
};

namespace LLCore
{
// INSERT_HTTP_STATUS
struct HttpHeaders : std::vector<std::pair<std::string, std::string>>
{
    using ptr_t = std::shared_ptr<HttpHeaders>;
};
struct HttpRequest
{
    using ptr_t = std::shared_ptr<HttpRequest>;
    HttpStatus status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_QUEUE_FULL);
    HttpStatus getStatus() const { return status; }
};
}

struct HttpCoroutineAdapter
{
// INSERT_CONSTANT_DECLARATIONS
    static LLCore::HttpStatus getStatusFromLLSD(const LLSD&);
    static LLSD buildCompletionBusyResult(const std::string&);
    static LLSD buildImmediateErrorResult(const LLCore::HttpRequest::ptr_t&, const std::string&);
};
struct HttpCoroHandler
{
    static void writeStatusCodes(LLCore::HttpStatus, const std::string&, LLSD&);
    static void buildStatusEntry(LLCore::HttpStatus, const std::string&, const LLCore::HttpHeaders::ptr_t&, LLSD&);
};
// INSERT_PROJECTION

static void checkRoundtrip(LLCore::HttpStatus status, bool uncertain)
{
    using Adapter = HttpCoroutineAdapter;
    auto headers = std::make_shared<LLCore::HttpHeaders>();
    headers->emplace_back("fixture-value", "retained");
    headers->emplace_back("fixture-empty", "");
    LLSD result = LLSD::emptyMap();
    result["fixture-content"] = std::string("kept");
    result[Adapter::HTTP_RESULTS][Adapter::HTTP_RESULTS_NOT_SUBMITTED] = true;
    HttpCoroHandler::buildStatusEntry(status, "fixture", headers, result);
    const LLSD& encoded = result[Adapter::HTTP_RESULTS];
    assert(encoded[Adapter::HTTP_RESULTS_MAY_HAVE_BEEN_SENT].isBoolean());
    assert(encoded[Adapter::HTTP_RESULTS_MAY_HAVE_BEEN_SENT].asBoolean() == uncertain);
    assert(encoded[Adapter::HTTP_RESULTS_NOT_SUBMITTED].isBoolean());
    assert(!encoded[Adapter::HTTP_RESULTS_NOT_SUBMITTED].asBoolean());
    assert(encoded[Adapter::HTTP_RESULTS_TYPE].asInteger() == status.getType());
    assert(encoded[Adapter::HTTP_RESULTS_STATUS].asInteger() == status.getStatus());
    assert(encoded[Adapter::HTTP_RESULTS_SUCCESS].asBoolean() == static_cast<bool>(status));
    assert(encoded[Adapter::HTTP_RESULTS_MESSAGE].text == status.getMessage());
    assert(encoded[Adapter::HTTP_RESULTS_URL].text == "fixture");
    assert(encoded[Adapter::HTTP_RESULTS_HEADERS]["fixture-value"].text == "retained");
    assert(encoded[Adapter::HTTP_RESULTS_HEADERS]["fixture-empty"].asBoolean());
    assert(result["fixture-content"].text == "kept");

    const auto rejectedBefore = rejectedAllocations;
    denyAllocation = true;
    auto decoded = Adapter::getStatusFromLLSD(encoded);
    auto copied = decoded;
    auto assigned = LLCore::HttpStatus::fromCodeNoAlloc(LLCore::HttpStatus::LLCORE, LLCore::HE_SUCCESS);
    assigned = copied;
    auto cloned = LLCore::HttpStatus::fromCodeNoAlloc(LLCore::HttpStatus::LLCORE, LLCore::HE_SUCCESS);
    cloned.clone(assigned);
    assert(decoded == status && copied == status && assigned == status && cloned == status);
    assert(decoded.mayHaveBeenSent() == uncertain && copied.mayHaveBeenSent() == uncertain);
    assert(assigned.mayHaveBeenSent() == uncertain && cloned.mayHaveBeenSent() == uncertain);
    assert(rejectedAllocations == rejectedBefore);
    denyAllocation = false;

    LLSD again;
    HttpCoroHandler::writeStatusCodes(decoded, "fixture", again);
    assert(again[Adapter::HTTP_RESULTS_MAY_HAVE_BEEN_SENT].asBoolean() == uncertain);
}

int main()
{
    using namespace LLCore;
    using Adapter = HttpCoroutineAdapter;
    assert(Adapter::HTTP_RESULTS_MAY_HAVE_BEEN_SENT == "may_have_been_sent");

    // Numeric first-use reconstruction and copies must use the actual emergency
    // factory. The allocating constructor is a scoped heap-denial control.
    denyAllocation = true;
    bool controlThrew = false;
    try { HttpStatus allocating(HttpStatus::LLCORE, HE_BAD_ALLOC); }
    catch (const std::bad_alloc&) { controlThrew = true; }
    assert(controlThrew && rejectedAllocations == 1);
    auto status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC);
    status.markMayHaveBeenSent();
    auto copy = status;
    assert(copy.mayHaveBeenSent() && rejectedAllocations == 1);
    denyAllocation = false;
    checkRoundtrip(copy, true);

    auto ordinary = HttpStatus(503, "fixture failure");
    ordinary.markMayHaveBeenSent();
    checkRoundtrip(ordinary, true);
    auto curl = HttpStatus::fromCodeNoAlloc(HttpStatus::EXT_CURL_EASY, 28);
    curl.markMayHaveBeenSent();
    checkRoundtrip(curl, true);
    checkRoundtrip(HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, HE_BAD_ALLOC), false);
    checkRoundtrip(HttpStatus::fromCodeNoAlloc(200, HE_SUCCESS), false);

    // Positive local proof belongs only to the helpers reached before admission.
    // A server 503 or a false uncertainty bit must never permit write replay.
    const auto busy = Adapter::buildCompletionBusyResult("fixture");
    assert(busy[Adapter::HTTP_RESULTS][Adapter::HTTP_RESULTS_NOT_SUBMITTED].asBoolean());
    auto request = std::make_shared<HttpRequest>();
    for (auto code : {HE_QUEUE_FULL, HE_BAD_ALLOC, HE_SHUTTING_DOWN, HE_INVALID_ARG})
    {
        request->status = HttpStatus::fromCodeNoAlloc(HttpStatus::LLCORE, code);
        const auto immediate = Adapter::buildImmediateErrorResult(request, "fixture");
        assert(immediate[Adapter::HTTP_RESULTS][Adapter::HTTP_RESULTS_NOT_SUBMITTED].asBoolean());
        assert(Adapter::getStatusFromLLSD(immediate[Adapter::HTTP_RESULTS]) == request->status);
    }

    // Legacy missing and explicit false preserve codes/failure. They carry no
    // proof of an unsent request and must not be converted into success/retry.
    LLSD legacy;
    HttpCoroHandler::writeStatusCodes(status, "fixture", legacy);
    legacy.fields.erase(Adapter::HTTP_RESULTS_MAY_HAVE_BEEN_SENT);
    denyAllocation = true;
    auto missing = Adapter::getStatusFromLLSD(legacy);
    assert(!missing.mayHaveBeenSent() && missing == status && !missing);
    denyAllocation = false;
    legacy[Adapter::HTTP_RESULTS_MAY_HAVE_BEEN_SENT] = false;
    denyAllocation = true;
    auto unmarked = Adapter::getStatusFromLLSD(legacy);
    assert(!unmarked.mayHaveBeenSent() && unmarked == status && !unmarked);
    assert(rejectedAllocations == 1);
    denyAllocation = false;
    std::puts("PASS actual status projection: true/false/missing, numeric/ordinary/curl, headers/codes, heap-denied decode/copy");
}
