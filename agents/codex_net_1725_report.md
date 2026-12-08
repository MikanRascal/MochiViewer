# #1725 — instrumentation READY

The complete instrumentation-only source tree at **8bf2e04deeca502bee953644a3e350921dfa16b8** passed the full source stage: **190 checks, exit 0**, with one existing warning: `framegen-local-id: not run (no local application ID)`. The final commit following that SHA changes this report only. Runtime baselines are **owed and unmeasured**. No viewer build/run, GPU/AMD-host action, live production write path, push/tag or Forgejo write was performed.

Configured tool, as supplied by user/parent: **gpt-6.1-sol/high**; runtime model identifier is hidden and not independently attested. No subagents were used. Owned branch/tree: `net/1725`, `/home/bryan/Documents/git/slipstream/agents/worktrees/net-1725`, from `52eedc198de732e8ca5c2dc67399689ac5b24d32`. Read cached `1725.json` and `1724.json` (both comments arrays empty), sanitized audit sections 1–5 and owned `doc/CODING_RULES.md`. No applicable AGENTS.md was found. The private original audit was not read.

## Commits and ownership

- `c6e9e696aed3e88d35511c08eba79222c826f3cd`: metrics API/core and owner UDP hooks; initial production CPU fixture passed before publication.
- `191fe4b6e47a9bcd6d5f255646e6ad6dd4444bef`: committed early API/ownership contract. Parent authorized downstream rebasing on this frozen base before READY.
- `a84fbb1445e45edf9df3adf4951694393832d882`: explicit 200 ms gate counters, cross-TU identity and production HTTP extraction fixtures.
- `9d99789514321748e7f6bd7681ec998e3d3e81cc`: Russell's pure event-poll instrumentation, cherry-picked from `49ab726301dfd066ca4e820d4a59315fb49a3c79` under the parent's instruction to integrate it once available. His later behavior rewrite is excluded.
- `8bf2e04deeca502bee953644a3e350921dfa16b8`: registers the pure poll fixture in the source metrics check; exact final source revision tested.

Parent granted #1725's HTTP policy/service and owner UDP seams through the instrumentation commit. Russell owns event-poll behavior; Dewey owns llcorehttputil and the paced hook; Fermat follows in the sequential core lane; Franklin owns safe-log work. Parent subsequently released the UDP seams to Euler for #1735 trial preparation. No further UDP edits were made after that release. Shared `agents/codex_net_1725_report.md` is the sole repository-content write outside the owned tree; other/.claude/rt-plan-3 trees were never written.

## Frozen contract

Header: `indra/llcommon/llnetworkmetrics.h`, namespace `LLNetworkMetrics`. No AP_* dependency; numeric policy IDs `[0,32)` include a future AP_CAPS without schema changes.

- `nowUsec() noexcept`: steady clock. All other timing inputs are explicit uint64_t microseconds for fake clocks.
- Caller-owned bounded `Poll`; `pollStart(Poll&, uint64_t) noexcept`, `pollEnd(Poll&, PollEnd, uint64_t) noexcept`, `pollCancel(PollCancel) noexcept`.
- `PollEnd { Timeout, Http502, Http504, Empty200, Events200, Other }`; `PollCancel { Explicit, Http404, LibraryError, Exhausted, Shutdown }`. The header also has terminal `Count` sentinels for fixed storage.
- `queueStart(classId, enqueueUsec, nowUsec, retryAttempt=false)`, `inflight(classId,count)`, `retry(classId,methodId,statusType,statusCode)`, `finalRetry(methodId,statusType,statusCode,retryCount)`, `serviceWake()` are allocation-free/noexcept observations. Method IDs follow existing HttpOpRequest::EMethod, with an unknown bucket. HTTP status type and curl/core code pairs remain distinct.
- Owner-only bounded circuit publication uses numeric slots/incarnations, never endpoints, packet IDs, URLs or dynamic labels. The C++17 inline registry is shared across translation units in the static viewer link; fixture checks both identity and production owner observations across TUs. No separate DLL/plugin ABI is promised.

Russell's hooks use one Poll on the coroutine stack, start immediately before postAndSuspend, and classify/end immediately after return before the messaging-unavailable exit. Only HTTP 200 with an actual empty events array is Empty200. Existing request options, retry loops, waits, termination and ack-after-handler rules are preserved. Cancellation fields are reason observations, not deduplicated unique coroutine deaths: terminal error and later explicit teardown can both be recorded; do not sum these as unique cancellations.

## What the numbers mean

Initial wait is **policy admission to first stageFromReady**, excluding producer request-queue residence and transport preparation. Retry wait has its own histogram and includes intentional backoff. In-flight is sampled from transport active-handle counts after processing. Retry entries are counted per class and by method/status; final retried requests and their total retries are counted by method/final status after content-range validation or cancellation. Map AP_LONG_POLL to its actual policy ID when interpreting its generic retry_entries field.

Histograms use 64 fixed buckets. Quantiles are bucket upper bounds; max_observed_us is an exact observed value. Concurrent exchanges have an **approximate interval cut**, so max need not belong to precisely the count window. No global hot-path lock is introduced. The initial policy gate has independent `queue_le_200ms` / `queue_gt_200ms` counts (denominator = their sum), allowing p95 <=200 ms to be assessed as `over <= floor(total/20)`. Equality at exactly 200000 us prevents those counters alone proving a strict **<200 ms** gate. Mixed AP_DEFAULT samples cannot establish caps-only latency.

The base has an HTTP summary at cleanup, not an existing per-minute network summary. The added numeric NetworkMetrics summary lives alongside it in HTTPStats and runs on the next existing HTTP worker turn after 60 seconds. A fully dormant service is not woken solely to log. `http_service_turns_per_s` counts resumes after request wait/sleep, including the first turn: a wakeup proxy, not OS scheduler measurements. No new setting, network queue, request history or retry policy is added.

Poll gaps are coroutine completion-to-next-start, including event processing/admission and caller backoff; coroutine-visible statuses follow any internal HTTP retries. Method/status retry-entry rows expose retry causes separately. Do not infer hidden per-class status distributions from global method rows when several classes are active.

UDP counters observe successful commitAttempt resends and matching ACKs within inclusive 0.5 times the selected resend interval. **Spurious is a heuristic**, not proof. Shadow ACK SRTT/RTTVAR use integer RFC coefficients and Karn exclusion, including conservative exclusion after failed resend attempts. They are new instrumentation estimates, not the active legacy ping estimator/timer. The parent identified that commitAttempt's supplied cadence timestamp can be retained across WouldBlock: these clocks can predate actual successful socket transmission. Euler owns separate actual-success timestamp work; this baseline must not be described as true wire RTT measurement. Successful means the existing owner's `sent` flag semantics. No scheduling/deadline value is changed by instrumentation.

Fixed latest-per-slot UDP values are lifetime counters for that incarnation and may remain after close until slot reuse. Global minute resend/heuristic totals include replaced circuits. Per-circuit histories of closed/replaced slots are not retained. The fixed registry is under 512 KiB (fixture assertion). Additional circuit/Tx bytes are included in existing estimateBytes accounting. Logging failures drop only re-derivable telemetry, count summary_failures, and try a new emission next minute; partially emitted observations can be absent from that window. Existing production fatal allocation handlers are outside this instrumentation ticket.

Risk: fixed clock/atomic overhead, periodic numeric log work, approximate cross-thread windows, and increased fixed owner-state allocation charge. Existing unbounded work queues and blind retry behavior belong to later epic tickets; instrumentation introduces neither and executes no live write path. Viewer/platform build integration and runtime cost remain unvalidated here under the source-only restriction.

## Validation and exact history

1. Initial `nice -n 19 timeout 120s python3 -I scripts/check/run.py --only network-metrics`: PASS before core publication. Because the launch shell inherited niceness -4, the relative nice adjustment yielded 15; this was discovered and corrected. Later validation explicitly set actual niceness 19.
2. `renice 19 -p $$` then `timeout 180s python3 -I scripts/check/run.py --only network-metrics`: PASS with expanded production header/owner-state/cross-TU/HTTP fixtures.
3. `renice 19 -p $$` then `timeout 90s python3 -I scripts/check/eventpoll_1726_instrumentation.py`: PASS after pure-hook integration.
4. First full source run: deliberately terminated by the agent, exit **143**, after the fixture runner changed during execution and its imported module became stale. It is not a pass. No foreign process was stopped.
5. Final full source command: `renice 19 -p $$` then `timeout 1800s python3 -I -u scripts/check/run.py --stage source`, on tested SHA above: **190 checks passed, exit 0**. Only warning: `framegen-local-id: not run (no local application ID)`, matching the parent's independent base result. No second baseline tree was checked.

Final log: `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1725-source-final.log`. Interrupted log: same directory, `net-1725-source.log`. Final check modules executed sequentially; existing helper pools were constrained by pinning all owned threads/descendants to one CPU at niceness 19 (CPU 0, later quieter CPU 23). The parent's later resource instruction allowed preserving this running check. This actual command did **not** use `-X cpu_count=1` or change existing helpers' default scratch paths; do not claim otherwise. Future runs should use `python3 -I -u -X cpu_count=1 ...` with an owned disk-cache TMPDIR. No additional test/build run remains pending.

The source-stage network-metrics check directly compiles the production metrics header and full owner circuit-state source, with an explicit peer TU. It covers quantile ranks/reset/zero/64-bit extrema, concurrent count conservation, generic/invalid class IDs, separate HTTP/curl/core status keys, final-retry/cancel accounting, fake poll and summary clocks including rollback/extremes, 190000/200000/200001 us thresholds, exact unchanged strict resend deadlines, inclusive 0.5-RTO heuristic edges, stale/duplicate ACKs, Karn exclusion and allocation-free recording/owner transitions. HTTP fixture bodies are extracted verbatim from production policy state/enqueue/retry/staging, final reply/cancel, service loop and summary; only queues/transport/logging boundaries are fake. It checks refusal accounting, two-turn service sleep/shutdown, final status after range validation and counted logging-allocation failure. The registered pure poll fixture extracts the production classifier, checks all quiet status distinctions and malformed responses, hook placement, fake-clock gaps and explicit cancel. No fixture sends a request or touches a socket. `git diff --check` passed for the full series.

## Changed paths

- `agents/codex_net_1725_report.md`, imported `agents/codex_net_1726_report.md`.
- `indra/llcommon/llnetworkmetrics.h`.
- `indra/llcorehttp/_httpoprequest.cpp`, `_httpoprequest.h`, `_httppolicy.cpp`, `_httpservice.cpp`, `httpstats.cpp`, `httpstats.h`.
- `indra/llmessage/lltransportcircuitstate.cpp`, `lltransportcircuitstate.h`, `lltransportreceivepump.h`.
- Imported pure hooks: `indra/newview/lleventpoll.cpp`.
- `scripts/check/checks/network_metrics.py`, `scripts/check/network_http_fixture.cpp.in`, `scripts/check/network_metrics_fixture.cpp`, `scripts/check/network_metrics_peer.cpp`, imported `scripts/check/eventpoll_1726_instrumentation.py` and `.cpp.in`.

## Owner baseline debt — all unmeasured

Use an owner-built viewer containing this instrumentation-only series and unchanged networking options. Record executable SHA, hardware/OS, inventory item count, interval start/end times, draw distance, foreground/background FPS, policy-ID mapping and link conditions. Keep raw logs private; export numeric NetworkMetrics lines only. Preserve the owner's 20/20 HTTP/1.1 asset settings. No production inventory mutation test is authorized here.

1. **Large inventory:** start capture before login using an existing large inventory; perform no writes. Wait for inventory to settle and collect at least five complete 60-second summaries. Mark login/settled times. Capture all class wait distributions, threshold denominators, in-flight, retry entries, method/final-status and poll fields. Do not infer caps-only wait from mixed default-class samples.
2. **10+ crossings:** set draw distance 400 m; sail the same route across at least 10 region boundaries. Record each crossing time/success and continue two summaries beyond the last. Capture the same counters and UDP per-slot estimates/global heuristic fraction; keep route/account details private.
3. **Idle 10 minutes:** after settling in one region, remain foreground and motionless for exactly ten complete minute intervals. Collect quiet end-status mix, poll gaps, AP_LONG_POLL retry entries, cancellation observations, service turns/sec and UDP estimates. Determine whether quiet-poll gap theory is supported rather than assuming it.
4. **1 FPS:** set existing BackgroundFPSLimit=1 and BackgroundPauseRendering=false, restore prior values afterward. Unfocus for ten complete minute intervals in the same region and verify actual FPS near 1. Compare gaps and wake proxy with foreground idle, plus continued event/ACK delivery. Owner may use an existing test-account event if desired; this agent sends no messages or writes.
5. **OS cost:** owner obtains HttpService TID and captures a bounded 60-second profiler sample in idle and 1-FPS phases, e.g. `perf stat -t <tid> -e task-clock,context-switches -- sleep 60`. Compare with service turns/sec. No perf/strace measurement was run here.
6. **UDP loss/jitter:** only in an isolated owner test environment, compare clean link to controlled 5% loss / 100 ms jitter and restore original link controls. Report successful resend/heuristic counts and shadow SRTT/RTTVAR with the cadence-timestamp caveat above. No impairment was applied here. This instrumentation has no recovery-latency p95 histogram and cannot establish a 3xRTT recovery gate.
