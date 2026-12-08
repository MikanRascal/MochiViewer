# #1733 — source READY for owner integration; runtime promotion unmeasured

User-assigned configuration: gpt-6.1-sol/high; runtime identity independently hidden. No subagents. Source frozen at owned `net/1733` commit `1df5dbb4ddb696c12c379d6d49b7906926bc396d`. Delivery production is byte-for-byte identical to owned indra/ content. This is source readiness for integration, not runtime/performance readiness or permission to promote an experimental build. No owner-action blocker, no dependency wait on #1734.

## Exact standalone picks and dependencies

Base: exact parent `net/integrate2` checkpoint `bd38ee578f1c7731090de51282e2ff393ba513b4`. It includes released #1732 one-multi/poll/wakeup/bounded-shutdown and Carver core bounds, plus31d compile fixes. Do not reapply old eventpoll/purehooks or replace the base with an earlier eventpoll source.

Pick these three OWN commits in order, skipping patch equivalents:

1. `1e04a06df4e5370343f824c446997606661d091b` — production-only A–D build selector, explicit app/policy roles, checked eligible H2TLS setup and observed counters. Direct parent bd38; NO historical preparation prerequisite.
2. `87bb79bff8d9dbd29a8fd4a0112e0ad33c71a311` — production-only texture native/semantic budget split and allocation-free required completion/body commit with retained wake obligation.
3. `e5531652534d9ff1287794e422eae1f0aa65f315` — source fixture compatibility and actual texture fixture. Its new worker-only driver does not import a historical topology prototype or native model wrapper.

These are the clean standalone alternative to regular owned commits22d45ded27a31d444280d9138b87299a82b5cf25 and1df5dbb4ddb696c12c379d6d49b7906926bc396d. Do NOT pick both alternatives. The regular branch also contains six historical preparation/report commits; NONE is needed by this delivery list. Parent can compile default A immediately after pick1. The indra/ diff between regular head and pick2 is empty. Full indra/ git-object listing SHA256: `bc9a5cd859b9d9f1ed8e8f5b86800f87614d9be55846e84fde843236afec6cc5`. Fixture delivery contains only the exact compatibility/new actual-fixture paths listed below.

## A–D behavior and labels

Build-only CMake cache variable `SL_HTTP_ASSET_TRIAL=A|B|C|D`; A is the default. The corresponding compile definition is PUBLIC on llcorehttp so its consumers use the same variant. Invalid variants fail configuration. No runtime/persistent setting and no automatic opt-in when HTTP2 happens to be available.

| Build | Minute-summary label | TEXTURE / MESH2 admission | Eligible protocol |
| --- | --- | --- | --- |
| A | A_H1_BASELINE | existing resolved defaults/saved values | H1 |
| B | B_H2_TEXTURE_MESH2_MAX2_EACH | min(existing,2) EACH | H2TLS, H1 fallback |
| C | C_H2_TEXTURE_MESH2_MAX4_EACH | min(existing,4) EACH | H2TLS, H1 fallback |
| D | D_H2_TEXTURE_MESH2_BASELINE | existing resolved defaults/saved values | H2TLS, H1 fallback |

The20/20 shorthand means TEXTURE/MESH2 default20 each. It never means legacy MESH1(default32,max128,saved MeshMaxConcurrentRequests). AP_LARGE_MESH retains default2 or lower; AP_TEXTURE_AUX retains baseline-derived4 or lower and H1. No saved/default value is overwritten to20. Overlay follows baseline resolution/AUX derivation. Legacy mesh, AUX, CAPS, inventory/AIS, longpoll, uploads and other classes keep their existing policy limits. Asset eligibility is explicit Texture/Mesh2/LargeMesh role AND body GET, excluding HEAD/writes/aux. Runtime curl feature bits must include both H2 and SSL; unsupported builds use baseline H1/limits with enabled=false. Both protocol option sites return their original numeric CURL error before admission. Existing send-evidence, uncertainty, privacy, timeouts/keepalive/NOSIGNAL and request ownership code remains in place.

Exactly ONE #1732 multi/cache/thread drives all handles, DNS/TLS/session/connection reuse and redirect endpoints. No second pool/waitfds API, unbounded host map, hard-coded CDN host, new CURLSH or external viewer implementation. Shared native capacity stays sum(max(class admission,active)) with host cap0. It is never narrowed globally to2/4. B/C mean per-class admitted GETs, not2/4 total, not physical connections, and not a test of40 streams over4 physical connections. Lower H1 fallback throughput and shared-cache cross-role reuse are measurement risks. Per-easy requested versions do not establish negotiated protocol or cache reuse isolation; control-class observations remain visible and must pass the owner's comparison gate.

## Actual counters and observation limits

Every per-minute summary prints compiled variant, runtime H2-enabled state, no physical asset connection cap, per-class policy admission and actual inFlight. Existing native CURLINFO_NUM_CONNECTS cumulative totals are reused once per native attempt before cleanup; failed/negative queries get a separate unknown counter. HTTP_VERSION is queried before cleanup: H2-version native finalizations, successful final-hop H2 completions, H1 successes, native errors and unknown version0/query failure are separate. These are transfer/final-hop observations, not every redirect's stream or exact open-wire concurrency.

After actual native progress, only native-active handles are sampled. A fixed16384-slot generation-tagged table deduplicates last native CONN_ID for the bounded32x256-operation domain; it retains no connection history. Header/runtime guards require CONN_ID API>=8.2; unsupported/failing/-1 ID is unknown, never a fabricated0. H2 sample counts are active handles whose LAST native version is H2, plus a precisely labeled LIFETIME sampled peak. Distinct last IDs are not every idle/live pool connection. Native-done handles awaiting drain and redirect metadata can make these samples differ from wire concurrency; no upper/lower bound is claimed. Capacity overflow is explicit. No URL/host labels, raw headers or global verbose tracing.

## One retry owner per failure class / completion ownership

Texture and AUX body GET semantic HTTP404/429/499..599 finalize from the core to one texture-worker authority. HTTP404 only permits one changed valid region ID/capability reroute (including valid agent fallback); absent/same/invalid regions cannot form a loop. Semantic429/499..599 share one logical texture budget: normal5, bake10. Existing response native-retry counts reduce that same remaining budget; immutable per-operation options cap future core retries to min(existing option limit,remaining). No multiplicative fresh core budget per semantic restart. All security/privacy/priority/timeout/body/address options are preserved when making the reduced-retry options. Preparation OOM is before submission: two250ms retry-later opportunities, third failure logs a bounded metric/drop and finishes only re-derivable work at INIT, preserving later refetchability. No write path is issued by this code.

Core native failures keep the existing method/send-evidence guard, including its decisions to finalize. HEAD, mesh/control classes and writes retain that authority; no uncertain write becomes a worker retry. Class busy pacing and the semantic delay are absolute deadlines, so admission waits for the later deadline; delays and resend budgets are not nested. Backoff normal1–5s, bake10–3600s; finite Retry-After is bounded0.5s..the same ceiling. Native failures/HE_BAD_ALLOC do not authorize worker semantic reissue. Separate corrupt-cache refetch is once even after a valid404 reroute; decode-OOM governor/backoff is untouched. A/B/C/D compare the same separately recorded retry-owner change.

onCompleted first verifies active handle identity and owns the HttpResponse by real refcount. Required status/body/range/result, queue removal and semaphore release commit without heap allocation; body owns its own reference before response retirement. Stale/duplicate callbacks cannot repeat body addRef, accounting or budget. The result is consumed synchronously rather than leaving a response to be reissued. Optional diagnostic allocation failures occur only after required state is committed. Existing bake debug failure setting is preserved as optional preparation, not added as a setting. Wake OOM retains one fixed worker wake obligation and a scalar aggregate count; pump scans existing worker roots only when debt exists, and deleteOK handles removed-map workers under Mw. Retry invokes only wakeWork, never onCompleted or HTTP. The existing scheduler's closed-queue behavior/park/deletion machinery remains a qualified boundary, not a new global OOM guarantee. Producer notifier allocation failure resets coalescing state and propagates to the core's committed wake-only recovery.

## Source scope and Carver seam

No _httpservice.cpp or second-multi source change. Policy changes are only role validation/access, accurate admission comment and the texture semantic guard in stageAfterCompletion. Preserve Carver ready/retry count+byte bounds, priority/fairness and HWM callers; there is no edit to updateHttpLimits. Worker changes are exact completion/payload/WAIT_HTTP/404/corrupt retry fields/options/wake recovery and notifier coalescing; no cache byte-accounting or ready-queue redesign. Parent should combine these narrow policy/worker hunks with upcoming #1734 caller work, retaining both. No public send-evidence API or write guard was weakened.

Production paths:

- `indra/llcommon/llnetworkmetrics.h`
- `indra/llcorehttp/CMakeLists.txt`
- `indra/llcorehttp/_httplibcurl.cpp`
- `indra/llcorehttp/_httplibcurl.h`
- `indra/llcorehttp/_httpoprequest.cpp`
- `indra/llcorehttp/_httppolicy.cpp`
- `indra/llcorehttp/_httppolicy.h`
- `indra/llcorehttp/httpassetobservations.h`
- `indra/llcorehttp/httpassettrial.h`
- `indra/llcorehttp/httppolicyrole.h`
- `indra/llcorehttp/httpstats.cpp`
- `indra/llcorehttp/httptextureretry.h`
- `indra/newview/llappcorehttp.cpp`
- `indra/newview/lltexturefetch.cpp`

## Targeted evidence / remaining owner gates

Fourteen focused checks PASS, exit0, on frozen implementation before the final immutable-option preservation addition: http-texture-retry, http-write-retry, http-service-allocation, http-event-loop, http-asset-prep, network-metrics, http-appcore, http-connect-timeout, http-allocation, http-worker-entry, http-policy-core, http-policy-queue, http-retry-order, http-completion-service. Final option-only change then passed the actual http-texture-retry check including explicit security/privacy/body/deadline preservation. No broad rerun was needed after that isolated change.

The actual worker fixture compiles working-tree completion, payload commit, options preparation, wake retry, semantic wait and404/503/corrupt branches with actual HttpStatus, HttpResponse, HttpOptions and atomic RefCounted code. Viewer locks, queued scheduling, date parser and payload storage are explicit doubles; there is no native viewer process/global OOM proof. Required callback/body commit is tested with heap globally denied, diagnostic failure, repeated wake failures and duplicate/stale callbacks. Normal/bake retry exhaustion, Retry-After clamp, native budget charging, every make_shared allocation position available to the implementation,250ms option preparation bound, immutable template/security settings, null/invalid/same-region loops, valid agent fallback and independent cache refetch are checked. Actual policy fixture adds texture/AUX/mesh/control/HEAD/native classification to20379 existing status/policy/evidence cases. Terminal capacity there is still a scoped host stub; actual service transaction/refusal/cancel/shutdown behavior has its separate fixture.

Actual completeRequest counter fixture checks known H2/H1 and failed-query unknown native results before retirement, genuine0 connects versus unknown, and positive NUM_CONNECTS cumulative accounting. Actual sampleConnections runs with heap denied, shared connection-ID dedup across classes, H2 gauges/lifetime peaks and unknown version. Existing fixed-table tests cover wrap, reset, capacity exhaustion. Completion service covers319 mixed replies, OOM/cutoff renotify and uncertain status without replay. No blanket outer catch was introduced around transport/service ownership.

Packaged SSE AND AVX2 native A/B/C/D probes PASS, exit0. Manifest-verified curl/header8.22.0 HTTP2+SSL, nghttp2=1.66.0, OpenSSL3.5.9. They use actual native initialization/options/getinfo, the actual production protocol helper for every role/bodyGET classification, injected numeric-option failures and missing-H2 fallback. NO URL/add_handle/perform/transfer. Before-transfer native connects0, HTTP_VERSION0 unknown and CONN_ID-1 establish API facts only. These native probes remain owned preparation artifacts; parent need not import them to use the production-only delivery. No native process/viewer/ALPN/CDN performance proof.

All check groups serial, verified absolute nice19, CPU47, Python -I -u -X cpu_count=1, bounded240s group/60s compile/20s executable, owned disk TMPDIR agents/.net-1733-check-tmp. No large RAM/tmp artifacts, no blanket stopping foreign processes. Final logs: production-final-targets.log, production-options-final.log, production-final-native-sse.log, production-final-native-avx2.log. No interrupted tests. Intermediate fixture include/version-helper and missing Boost-wrapper boundaries, GCC16/O1 allocator-override diagnostics and duplicate classifier name compile failures were corrected and rerun; logs retain those failures. The standalone worker uses O0 and suppresses only existing HttpOptions initialization-order warning plus unused boundary parameters; no production warning was hidden by changing unrelated code.

Primary explicitly owns ONE final combined full source and real configured llcorehttp/llmessage A/B/C/D gate on net/integrate2. Earlier parent actual-library pass belongs to the pretrial base; current delivery's gate is pending, not falsely claimed. No redundant whole-source on prep/intermediate/doc snapshots. No whole changed-tree source result claimed here. Source-ready integration status is not externally BLOCKED on those owner integration checks.

Owner measurement OWED: exact variant/config flags and effective saved class limits; cold and steady asset loads; actual negotiated versions/new connections/last-ID observations/H2 finalizations and unknown counters; throughput; queue/completion p50/p95/max; idle CPU/wakes; longpoll/CAPS/AIS/control latency and crossings; dynamic redirects/CDN endpoints, reuse and H1 fallback. Use identical retry-owner code and simulator/session/network conditions for A/B/C/D. No invented throughput improvement. Keep default A; do not promote B/C/D without measured wins and no control regression.

No viewer binary/objects/build/run, GPU/AMD host, production/CDN traffic/live write paths, other/.claude/rt-plan-3 tree edits, push/tag/Forgejo writes. Original private audit never opened/reproduced; sanitized supplied sections1–5 only. Shared own report is the only file written outside owned tree.

## Exact clean delivery paths (source and fixtures)

- `indra/llcommon/llnetworkmetrics.h`
- `indra/llcorehttp/CMakeLists.txt`
- `indra/llcorehttp/_httplibcurl.cpp`
- `indra/llcorehttp/_httplibcurl.h`
- `indra/llcorehttp/_httpoprequest.cpp`
- `indra/llcorehttp/_httppolicy.cpp`
- `indra/llcorehttp/_httppolicy.h`
- `indra/llcorehttp/httpassetobservations.h`
- `indra/llcorehttp/httpassettrial.h`
- `indra/llcorehttp/httppolicyrole.h`
- `indra/llcorehttp/httpstats.cpp`
- `indra/llcorehttp/httptextureretry.h`
- `indra/newview/llappcorehttp.cpp`
- `indra/newview/lltexturefetch.cpp`
- `scripts/check/checks/http_event_loop.py`
- `scripts/check/checks/http_service_allocation.py`
- `scripts/check/checks/http_texture_retry.py`
- `scripts/check/http_appcore_fixture.cpp.in`
- `scripts/check/http_connect_fixture.cpp.in`
- `scripts/check/http_event_loop.cpp.in`
- `scripts/check/http_write_retry_fixture.cpp.in`
- `scripts/check/http_write_retry_fixture.py`
- `scripts/check/net1733_texture_fixture.py`
- `scripts/check/net1733_worker_fixture.cpp.in`
- `scripts/check/network_http_fixture.cpp.in`
- `scripts/check/test_http_service_allocation.cpp.in`
