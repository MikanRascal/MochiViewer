# #1737 ready for primary integration

Status: READY FOR INTEGRATION; no further production edits. Core/request/transport/service files remain frozen. Old full source: 194 PASS / 1 WARN / 1 FAIL. New metrics compatibility plus allocation/service/worker focused checks: all four PASS, exit 0. Final combined full source remains pending on primary net/integrate; no passing full-suite claim is made.

Assigned configuration from user: gpt-6.1-sol/high; runtime identifier independently hidden. No subagents/Luna/Terra descendants. Owned branch net/1737, tree /home/bryan/Documents/git/slipstream/agents/worktrees/net-1737; authorized shared report /home/bryan/Documents/git/slipstream/agents/codex_net_1737_report.md. Read cached #1737 and #1724 with empty comments (1724.json supplied; epic1724.json absent), owned coding rules and applicable AGENTS search. Used only sanitized audit sections 1–5. Private original never opened or reproduced.

Exact tested production/source head: `22a43a96d804c2f5f7c1c06b9265c10ef0475a28`. Source/check git-object fingerprint: `515ea9644650103523c013f47d278f9b61630e5172f87cc834891c7f92570942` (`git ls-tree -r HEAD -- indra scripts/check | sha256sum`). Source was unchanged throughout the completed full run. That remains the old full-run fingerprint. New focused-test head is `6c6dffaea085ac805eaf716cab889016b7b638b8`; only two metrics fixture files changed, copied byte-for-byte from 868cfe9f1f. No later #1729 production or write-caller fixture was imported. Final report-only SHA is relayed separately.

## Own-only ordered picks

Apply once on primary's new base `30d04ee9b5ba3175c7da9feb0424e6eccd5f93b9` and required #1728 core. Skip already-applied/patch-equivalent commits.

1. `0d4c3b6ca07280681a6ceb7d6cf303cc93cde51d` — audit prerequisite.
2. `333e70ee4af75f39383b7fb28ca97eed121746c2` — report prerequisite.
3. `623f1d42cfb207df56c2b69d8134360eec184e63` — allocation-free status factory.
4. `2da33c4c13585194b16e6ab4bd08a1aafd3205ae` — service/reply ownership and callback barriers.
5. `7fe496341d0f97982f33f36e2544b552fdc884df` — committed prepare-error wake correction.
6. `22a43a96d804c2f5f7c1c06b9265c10ef0475a28` — allocation-free private worker entry.
7. `6c6dffaea085ac805eaf716cab889016b7b638b8` — metrics-only compatibility copied exactly from 868cfe9f1f; skip if primary already has the identical files.

Report-only history `4674f360207c7633a7aa8c46c30759cbdefb811a` is superseded by this final handoff; it is not a production prerequisite.

The initial short dependency list omitted the audit/report prerequisites; the order above corrects that omission. Candidate 2da33 modifies the baseline audit script and report, so omitting those prerequisites creates modify/delete conflicts and omits the negative-control C++ file. Do not substitute cherry-picked `947e8f7bde` for the canonical #1728 dependency; it is patch-equivalent to Fermat's core, not an additional #1737 change.

## Dependencies and integration gates

- #1725 instrumentation is already in primary's base: completed `5a96a57c633b9a47b37d0a6d3283a58918d6daf0`, frozen API/core baseline `191fe4b6e47a9bcd6d5f255646e6ad6dd4444bef`. Retain its a84fbb1445/9d99789514/8bf2e04dee follow-ups. Do not reapply the instrumentation-only imports from this branch or replace the newer event poll with old source.
- Required #1728 core: `2f15566677c96eaafc138a78cac4706c22bebc13` (typed priority, sticky local HE_QUEUE_FULL, guarded default policy construction). Required caller side for fail-closed startup is Fermat's checked AppCore/AppViewer series, including `d9db746575d82c21d203d13dbb91561fc6a51907` and allocation-free cleanup adaptation `5d15b4299de54767faee09d08e0bc62b1662778d`, or their final superseding #1728 delivery.
- REQUIRED event-handler side: `0fba0a89b4c13d2a290c2fc84ec6b78db028fa3a` plus all later lifetime/ACK-classification and consumer corrections in the superseding #1726 client through READY `64ffea560cb531c44a40a882f10b21bed085ed3a`. Primary's base already contains #1726; do not duplicate pure poll hooks or roll it back. Own service code does not independently establish event-handler replay, ACK, or XML-consumer safety. Primary reports event-side 191 complete checks: 190 PASS, one baseline warning; runtime/XML-main risks remain documented.
- Preserve Gauss's #1729 request-result/evidence hook before every retireCurl/freeHandle path in rewritten completeRequest, including callback-allocation failure. Our persistent pending reference already owns the operation there. Preserve his request evidence fields, prerequisite callback and method-aware/caller retry changes; preserve Franklin's privacy formatting/metadata in all callback merges. #1730's numeric prepare failures retain their original error and complete once before network send.
- Retain primary's combined fixture compatibility `868cfe9f1f0e457a3511da7a1eb6846ca3642e87` and privacy extraction compatibility `14d32c4071cd5a6461179af07300bc644479d2fc`. At explicit owner request, own `6c6dffaea085ac805eaf716cab889016b7b638b8` copies only 868's exact `scripts/check/checks/network_metrics.py` and `scripts/check/network_http_fixture.cpp.in`. The full production HttpStatus/terse formatter and retained-service doubles compile here, and all original/current metric assertions PASS, including blocked pending handoff wakes. Unused later evidence fields are doubles only. No write-caller fixture or #1729 production was imported. Primary may skip this patch if its exact metrics files already match 868. Final combined full source remains pending; no frozen production is reopened.
- No #1735/#1736 trial, viewer/AMD host work, production write traffic, push/tag or Forgejo writes are part of this delivery.

## Resulting behavior

Ingress uses a persistent current-operation owner and fetchOp; untouched suffix stays queued. Transport acquires a persistent popped-ready owner before any allocating setup, allocates active ownership before curl attachment, and retains finalization/wake states. Partial curl setup/add/completion/cancel cleanup is one-shot. Typed prepare failure preserves its numeric status and existing uncertainty, delivers to the original caller once, and sends no network request. The 7fe496 correction stops policy draining when such a terminal is committed but notification still needs retry, without replacing the status or re-entering preparation.

Reply state None/Pending/Committed separates execution from terminal publication. Commit is idempotent and marked under reply lock before notifier. Embedded links and at most 4096 pre-admission terminal reservations remove terminal enqueue allocation; input also caps at 4096 with typed HE_QUEUE_FULL. Handles are created before acceptance. Notification failure retains wake debt and retries only wake. User handlers execute outside the reply lock. Close releases detached lists iteratively outside it.

Consumer assembly retains the current operation across allocation failure. update(0) drains at most 256 and rearms for retained/queued work after releasing fetch/handler locks even if no further producer arrives. Response release is guarded; callback-start is marked only after preparation/cached handle lookup and immediately before onCompleted. A started callback is not replayed; #1727 owns retained adapter-result delivery. Scope includes all existing coroutine completion consumers through that owner's integration.

Before-send write failure produces explicit status/backpressure; after possible send it produces a sticky uncertain outcome without allocation-recovery replay. Only re-derivable GET allocation recovery retries, within three allocation attempts and the existing HTTP retry limit/counters. Accepted write ownership/completion is retained. Header scratch replacement allocates before deleting the old buffer. Body/read/seek/header/OpenSSL/debug boundaries catch bad_alloc within C callbacks; diagnostic failure does not replay or abort an otherwise valid HTTP operation. BufferArray reports allocation failure through fixed counters rather than allocating stack/memory diagnostics. New emergency logging records bounded reason counters; formatting is deferred/caught and contains no URL/header/PII.

External HttpRequest createService/startThread signatures remain HttpStatus and now return real failure. Internal service construction is RAII before publication, at most three local startup attempts, initialized-prefix curl cleanup, and launch rollback. A default-class failure never publishes a usable service. Private worker run holds its reference with a stack guard instead of allocating a Boost exit registration before entering the service boundary.

## Validation receipts

- New compatibility focused run on `6c6dffaea085ac805eaf716cab889016b7b638b8`: `python3 -I -u -X cpu_count=1 scripts/check/run.py --only network-metrics --only http-allocation --only http-service-allocation --only http-worker-entry`, absolute nice19, taskset CPU47, 300-second outer timeout, owned disk TMPDIR. **4 PASS, exit 0**. Metrics files exactly match 868cfe9f1f; production diff against 22a43 is empty. Log: `agents/.net-1737-check-tmp/metrics-compat-focused.log`. This resolves the old metrics failure in focused validation; it does not revise the old full-run receipt or assert a new full pass.

- GCC focused command: `nice -n 19 timeout --signal=TERM --kill-after=5s 120s python3 -I -u -X cpu_count=1 scripts/check/run.py --only http-service-allocation --only http-allocation --only http-status-allocation --only http-policy-core --only http-policy-queue`: all five PASS. Actual worker-entry/refcount fixture separately PASS. Primary independently reports the combined five PASS, then worker-entry/service/allocation three PASS after both production follow-ups.
- All four own allocation/worker checks also PASS under /usr/bin/clang++, absolute nice19, one CPU, owned disk TMPDIR. No Windows or native viewer build is claimed.
- Complete frozen-tree source command: `python3 -I -u -X cpu_count=1 scripts/check/run.py --stage source`, under 1800-second outer timeout, absolute nice19 and one CPU (47). It completed, exit **1**: **196 checks = 194 PASS / 1 WARN / 1 FAIL**. Warning: framegen-local-id, no local application ID. Sole failure: legacy network-metrics C++ double lacks HE_QUEUE_FULL at extracted ClassState. The actual allocation/worker/policy checks all PASS. Log: `/home/bryan/Documents/git/slipstream/agents/worktrees/net-1737/agents/.net-1737-check-tmp/source-final.log`. No partial or failed run is labeled a full pass.
- Earlier unchanged-base duplicate source run was deliberately stopped on parent instruction after PID/cwd/process-group verification, exit 143, not PASS. Parent original baseline 189 checks PASS and final instrumentation baseline 190 checks with one warning are reference receipts, not substitutes for the modified run. Development fixture compilation/intentional cancel failures were fixed before the passing focused receipts; they are not hidden full-suite passes.

Fixtures compile actual production status/operation/queue/service/policy/curl/refcount methods with explicit dependency boundaries. Covered: startup allocation-index rollback and leak conservation; every ingress batch position and suffix; bounded exhaustion; postcommit exceptions; actual policy pop ownership; partial curl add; numeric prepare error through response OOM; derived notifier release at each preparation allocation; committed/wake phase rejection; 4096 policy rejection plus response OOM and newly freed capacity; no send/duplicate callback; 319 mixed original/cancel replies with FIFO, first-assembly OOM and cutoff rearm without future producer; actual BufferArray append and C callback allocation barriers; scratch old-owner preservation; heap-disabled shutdown; allocation-free worker entry and release on return/unwind/creator destruction. The manual audit fixture remains anchored to original 52eed source as negative controls.

## Risks, limits and owner tests owed

Curl/network I/O, native thread launch/scheduling, response payload, request setup and some application boundaries are controlled doubles in these fixtures. The private entry/refcount body is actual source, not a native worker-process/global OOM proof. Parent policy-core's terminal stub remains labeled; actual service fixture supplies the ownership proof. This is source/CPU validation, not observed simulator safety or performance.

Remaining integration responsibility: final source pass on primary's correctly combined base with compatibility commits, later reservation/bounds changes preserving these transactions, and combined #1727/#1726 cancellation/lifetime/ACK behavior. Owner measurements still owed: live/isolated-server latency and p50/p95, queue waits, idle CPU/wakes, memory pressure, large inventory/crossing/background cases, realistic XML parse/main service pressure and Windows/native compilation/lifecycle evidence. No real-OOM viewer, production mutation, viewer objects/build/run, GPU/AMD-box run or measured speedup is claimed.

## Exact own changed paths

```text
agents/codex_net_1737_report.md
indra/llcorehttp/_httplibcurl.cpp
indra/llcorehttp/_httplibcurl.h
indra/llcorehttp/_httpoperation.cpp
indra/llcorehttp/_httpoperation.h
indra/llcorehttp/_httpoprequest.cpp
indra/llcorehttp/_httpoprequest.h
indra/llcorehttp/_httpreplyqueue.cpp
indra/llcorehttp/_httpreplyqueue.h
indra/llcorehttp/_httprequestqueue.cpp
indra/llcorehttp/_httpservice.cpp
indra/llcorehttp/_httpservice.h
indra/llcorehttp/_thread.h
indra/llcorehttp/bufferarray.cpp
indra/llcorehttp/httpcommon.cpp
indra/llcorehttp/httpcommon.h
indra/llcorehttp/httprequest.cpp
indra/llcorehttp/httprequest.h
scripts/check/checks/http_allocation.py
scripts/check/checks/http_service_allocation.py
scripts/check/checks/http_status_allocation.py
scripts/check/checks/http_worker_entry.py
scripts/check/checks/network_metrics.py
scripts/check/network_http_fixture.cpp.in
scripts/check/test_http_allocation.cpp
scripts/check/test_http_allocation_audit.cpp
scripts/check/test_http_allocation_audit.py
scripts/check/test_http_service_allocation.cpp.in
scripts/check/test_http_status_allocation.cpp
scripts/check/test_http_worker_entry.cpp
```
