# Networking #1726 source handoff

Status: READY for parent source integration; runtime measurements and combined
review remain owed. Assigned gpt-6.1-sol/high (Russell); runtime designation is
supplied by the assignment, not independently attested. No subagents/descendants.
Owned branch/tree: `net/1726`, `agents/worktrees/net-1726`.
Source and fixtures tested at `e1551375fda8fb9e0f0af906c01dff7c34dc9ac3`.
Original base: `52eedc198de732e8ca5c2dc67399689ac5b24d32`.
Authorized dependency: `191fe4b6e47a9bcd6d5f255646e6ad6dd4444bef`.

Read cached 1726/1724/1725/1737 JSON including empty comments, sanitized audit
sections 1–5, owned doc/CODING_RULES.md and #1725 contract. No applicable
AGENTS.md found. Epic cache is 1724.json, not epic1724.json. Original private
audit never opened/reproduced. No other worktree/common/core source edited.

## Commits and parent integration

- Pure baseline hooks: `49ab726301dfd066ca4e820d4a59315fb49a3c79` (original
  pre-rebase equivalent `ab085e393356348949a954fafa012927a2ce3d71`). Options,
  retries, ack and stop behavior unchanged in that commit.
- Client replacement: `bb91e4f78be23e6b472753b8689e367503fa9929`.
- Separate #1737 handler allocation fix: `0fba0a89b4c13d2a290c2fc84ec6b78db028fa3a`.
- Baseline-safe numeric classifier/fixture follow-up:
  `0adb4edfe3e2e583c3fc8be219184d6956917b50`; zero status-constructor calls in
  40,000 observations. Useful independently of the new client.
- Terminal allocation review: `4bb553168948e9a751e4c4146330da6f784514eb`.
- Watchdog delay ceiling: `b42bff8a9f71d5fdcd11bc5996508971a4bab31f`.
- Bounded retirement: `c6da7298a1a6c663a61e3c2c5461333cd84f25d5`.
- Quiet/watchdog vs allocation-delay ordering:
  `cda8be771842f1c4db146b579c7055d00552cac3`.
- Ambiguous HTTP admission fencing:
  `e1551375fda8fb9e0f0af906c01dff7c34dc9ac3`.

Parent cleared #1725 READY at `5a96a57c633b9a47b37d0a6d3283a58918d6daf0`
(190 source checks, one baseline warning). During combination retain
`a84fbb1445e45edf9df3adf4951694393832d882` and
`8bf2e04deeca502bee953644a3e350921dfa16b8`; do NOT duplicate the pure hooks
already equivalent to `9d99789514321748e7f6bd7681ec998e3d3e81cc`. This branch
keeps the earlier authorized dependency; parent tests the combined branches.
No tryLaunch dependency: event polling no longer launches a coroutine. No
Franklin/common coroutine files were changed.

## Final behavior

The LL coroutine/retry/disconnect path is replaced by a dedicated main-serviced
client. Explicit options: retries 0, Retry-After false, redirects false,
connect 10 s, total 60 s. Total is PROVISIONAL and protocol-compatible;
simulator hold has NOT been measured. 502/504/curl timeouts are quiet. Held quiet
polls repoll in the same service turn; immediate replies must cross a 50 ms
steady-clock cycle boundary (maximum 20 POSTs/sec/poll). Fresh quiet responses
clear watchdog recovery; allocation-deferred raw responses honor retry delay.
Real errors recover with equal-jitter exponential delays of 0.5–8 s, saturating
state, one payload-free numeric outage log, and no forced disconnect.

One logical POST reply identity and at most one separate cancellation identity,
plus opaque handles when available, per client.
Cancel acknowledgement cannot free the POST slot. A successor waits for both
completions, in either order. Watchdog requests cancellation after total+5 s;
its completion never stacks a second recovery window. The fixed 1024-slot
registry retains retiring clients until both replies drain, even when messaging
is unavailable; no event handlers run during disconnected retirement. Explicit
stop/new seed, 404 and shutdown fence that endpoint before cancellation. Weak
instance identity, original tokens and login generation reject stale work.

A batch retains its sender and cursor; at most one event per poll is pending in
the existing 1024-item main lane. Admission never means handler completion,
including inactive transport generation 0. Ack advances only after every main
handler succeeds; already acknowledged batch IDs are suppressed. Reservation
refusal occurs before handler effects (source-audited LLMessageHandlerBridge).
A pending batch prevents POST/replay of its accepted prefix. Ambiguous handler
failure never replays or acknowledges; it reports explicit backpressure.

#1737: message-name extraction, sender/body envelope and response creation retry
only before entering dispatch, after 0.5 then 1 s, three attempts total. Budget
exhaustion sheds local references, leaves the server batch unacked and reports
backpressure. Failure after dispatch entry may have partial effects: no retry,
no ack, explicit backpressure until endpoint replacement/shutdown. Raw parse
allocation failure retries at bounded intervals, then sheds only a wholly
undispatched response for safe rederivation from the unacked server queue.

One retained raw response and one batch per poll. Parser limit: 8 MiB/depth 64;
more than 4096 events or malformed individual events backpressure without ack.
These bounds govern client retention/parsing, not llcorehttp's incoming body
allocation before callback. Frozen #1725 metrics remain active; main reply
timestamps precede parse/handler work, and gaps include delivery/recovery waits.
New logs contain no endpoints, URLs, names, IDs, headers or event payloads.

Submission can throw after enqueue in the older core. A logical reply identity
is recorded before each submission; uncertain acceptance keeps its slot and
reports backpressure, never resubmission. A correlated callback resolves accepted
work even if no opaque handle returned. Only local preparation or explicit
invalid-handle/non-admission failure retries. If an ambiguous call was never
admitted, no callback can resolve it: bounded explicit backpressure is deliberate.
Retain parent #1737 transaction contract (current core commit
`2da33c4c13585194b16e6ab4bd08a1aafd3205ae`) for typed NotStarted returns and
OOM liveness. No core edit was made here.

## Changed paths (excluding inherited #1725 dependency)

- indra/newview/lleventpoll.cpp
- indra/newview/lleventpoll.h
- scripts/check/checks/event_poll.py
- scripts/check/eventpoll_1726_fixture.cpp
- scripts/check/eventpoll_1726_fixture.py
- scripts/check/eventpoll_1726_client.cpp.in
- scripts/check/eventpoll_1726_instrumentation.cpp.in
- scripts/check/eventpoll_1726_instrumentation.py
- agents/codex_net_1726_report.md

## Validation

PASS complete source suite on `e1551375fda8fb9e0f0af906c01dff7c34dc9ac3`:
191 checks total, 190 PASS / 1 WARN / 0 FAIL, exit 0. The sole warning is
`framegen-local-id: not run (no local application ID)`, the known baseline warning.
The final run made no production or fixture edits during execution.

Actual priority 19; one CPU (25); `-I -u -X cpu_count=1`; owned disk TMPDIR.
Exact source-stage invocation after setting shell niceness 19:

```sh
renice -n 19 -p $$ >/dev/null
export TMPDIR=/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1726-tmp
export PYTHON_CPU_COUNT=1
timeout --signal=TERM --kill-after=10s 1800s taskset -c 25 nice -n 19 python3 -I -u -X cpu_count=1 scripts/check/run.py --stage source
```

Final log: `/home/bryan/.cache/slipstream-build-tmp/net-epic/1726-source-final.log`.
Targeted `--only event-poll` passed after each substantive fixture expansion and
again after the admission correction. Source suite runs it and network-metrics
serially; no parallel test compilation or foreign process changes.

The source check compiles actual production scheduling state and the entire
production client against CPU-only transport/parser/handler stand-ins. It covers
immediate 502/504/timeout/200-empty bursts, explicit options, bounded real-error
recovery, both ack modes, sender/FIFO admission, batch dedup, stale tokens and
generations, both watchdog and retirement completion orders, disconnected
retirement, eight-second ceiling, quiet/watchdog races, four preparation fault
sites, retry spacing/exhaustion, ambiguous handler failure, raw parse OOM budget,
excessive bytes/events; API exceptions before/after admission; explicit NotStarted
recovery; accepted-but-throwing POST delivery/ack exactly once; unknown accepted
retirement; and both uncertain-cancel arrival orders. Separate extraction compiles
the actual classifier
against the real #1725 metrics header and fake-clock counters. These are source
fixtures, not a viewer compile or simulator integration result.

Incomplete full-suite history (none counted as a pass): initial 300-second
preparation run exit 124; four intentional exits 143 to fix allocating status
comparisons, watchdog double backoff, retirement ownership and quiet/watchdog
ordering. Interrupted logs are retained in the same cache directory as the
final log. Initial nice -n 19 inherited a negative priority; later/final runs
explicitly set actual niceness 19. Only owned process groups were stopped;
no foreign process was altered. Development fixtures were expanded before the
completed full run. No duplicate primary-base run was started after resource
coordination.

A complete earlier run on `cda8be771842f1c4db146b579c7055d00552cac3` passed
191 checks, exit 0, one baseline warning. Its log is 1726-source-cda8-pass.log.
The final run above additionally validates the subsequent admission correction.

## Risks, owner tests and measurements owed

Parsing is now at the main service point: input/depth are bounded but an
individual parse/handler can exceed the soft service time budget. Measure large
batches, idle and 1 FPS background. Ambiguous effects deliberately keep server
backpressure until endpoint replacement; no unsafe replay recovery is claimed.
Registry-full admission is explicit backpressure and launches no request.

This branch's shared core can allocate while assembling a popped terminal reply
before our callback. Parent-coordinated #1737 consumer/terminal-ownership work
must cover that boundary; this handler/client contribution is not an end-to-end
HTTP OOM proof. Parent must review and source-test combined ownership changes.

Owner measurements remain owed: actual server hold/end statuses; gap p50/p95/max;
absence of long-poll hidden retry entries; outage logs; cancel/new-seed/crossing
races; allocator pressure; large batches and 1 FPS behavior. Use synthetic or
isolated fixtures for write-related failure effects; no production write-path
test is claimed or requested. No runtime/performance baseline was measured.

Owned temporary fixture/compiler artifacts were cleaned; validation logs retained.
No viewer build or viewer C++ objects, GPU/AMD-host/viewer run, production
traffic/write,
push/tag or Forgejo mutation performed. Shared report mirrors this committed
owned report; final relay identifies its commit separately from tested code.
