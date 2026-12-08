# #1734 experience cache handoff

Owner-configured model: gpt-6.1-sol/high. No Luna/Terra, child tasks, viewer build/run, GPU/AMD host, production traffic, network manipulation, push/tag, or Forgejo writes. #1735 remains untouched.

Source implementation is ready for primary integration review, not a claim that the combined epic or its final gates are complete. Owned tree: `/home/bryan/Documents/git/slipstream/agents/worktrees/net-1734-expcache`; branch: `net/1734-expcache`.

## Exact commits and scope

Base: `31d11428a27fe234b6f8dbb977848e7e8632383b`. Applied the requested frozen prerequisites in this order, preserving the base's compile fixes:

| Requested pick | Local prerequisite SHA |
| --- | --- |
| 15552bae3bc730325a227e9c33086652a902b205 | 02260d81c864d5fad0593c23c1c81ea3992b753c |
| c95f68f5cb1b95dcbb43c90e489b56c6e576368f | 9d8149fabe4785be38b8b2223ef84ab34e65a4b8 |
| 5f9a76a7773dbaa22e5a522d5907320686e11073 | d522afd429186896684cc487243b9dfc6ae385cb |
| e8c9259d9cdf513b6eef3eb45fa8e2bfe5208438 | f666facc029299a32d8d2dd2d45ba2b75d327809 |
| 53b3b79707 | 92f198400039cea3ff5fe3b9152bacbbb65ba892 |
| 3e1d83b306 | afde0e09f7dfb36d506a587c0b1761587ce7f048 |
| 0e78b9f707 | ff47dcf01afa822e64f0871e569bbe3522b30234 |

Ordered own source picks, after equivalent prerequisites already present in primary:

1. `de39bb3d013062dae6f2e8746cf95c4644e04489`: typed callback getter, bounded listener demand, canonical fixture/check.
2. `c8820432c6b045e2d2728d9736913803a6a1ef4f`: bounded cache/request/pending state and retained write operations; expanded canonical production fixture. This is the exact tested source SHA.
3. The report-only commit containing this document. Its exact SHA is the branch head relayed separately; no source changes follow the tested SHA.

Own changed paths relative to prerequisite `ff47dcf01afa822e64f0871e569bbe3522b30234`:

- `indra/llmessage/llexperiencecache.cpp`
- `indra/llmessage/llexperiencecache.h`
- `scripts/check/checks/experience_cache_admission.py`
- `scripts/check/experience_cache_admission_fixture.cpp.in`
- `agents/codex_net_1734_expcache_report.md`

No other production scope was edited. Cached ticket #1734/comments, owned coding rules, and only the supplied sanitized audit sections 1–5 informed the changes. Private audit content was neither accessed nor reproduced.

## Public contracts sent directly to Dewey

```cpp
LLAdmission get(const LLUUID&, const ExperienceGetFn_t&);
LLAdmission get(const LLUUID&, const ExperienceGetFn_t&, size_t retainedCallbackBytes);
LLAdmission setRegionExperiences(const CapabilityQuery_t&, const LLSD&, const ExperienceGetFn_t&);
LLAdmission setExperiencePermission(const LLUUID&, const std::string&, const ExperienceGetFn_t&);
LLAdmission forgetExperiencePermission(const LLUUID&, const ExperienceGetFn_t&);
LLAdmission updateExperience(const LLSD&, const ExperienceGetFn_t&);
```

A cache hit can invoke synchronously. Refusal preserves the source/callback and does not invoke it. Accepted callback misses coalesce in the bounded model and refill the fetch lane as capacity returns. A user callback already invoked cannot become an admission refusal. Callback copies and destructors can reenter; final installation/delivery and quota release respect this.

Write capability URLs are resolved before admission; missing capability is an explicit refusal. Body measurement and pool count/byte reservation precede owning callback/body capture. Update-only field removal occurs on the accepted operation's private body. No local cache success/model mutation occurs on write admission. Accepted terminal success/error retains the response body fields plus HTTP_RESULTS; failure is never a fabricated success or a destructor callback. HTTP options disable internal retries. Only positively typed `not_submitted=true` with no possible-send marker and a local queue/allocation status permits re-admission: the same accepted operation stays in its active quota, waits 250ms, and makes at most three total attempts. Persistent pressure finishes explicitly with the failure envelope. Remote/ambiguous results and exceptions never trigger a write replay.

Read errors carry HTTP_RESULTS and do not manufacture missing experiences or remove good cached rows. Only an explicit server error-id can create MISSING. Group success keeps its prior array shape; associated success returns an experience row; other successful operations retain their previous body fields and HTTP_RESULTS metadata. Associated lookup continuation backpressure produces a read failure without falsely asserting that its metadata request was never submitted.

Dewey peer: `01a21f81-e2ea-7940-a1b4-c9203cc64ea1`. He confirmed the getter import (`de39...` locally `d2cc568b18`) and freezes the four write signatures. Companion UI commits reported by Dewey, not applied or modified here: `adb16dafbde9d2b5da6d559b4bde2e792609786b`, `28d9373ef2497d91fc0376eb3356e791d085dc02`, `570f55daf3a28293e388eb5b3170a89c19a3e615`. His read-error commit prevents envelopes from overwriting profile state, emptying lists, or creating a false Forget event. Additional test-only companion `6e93556150f0849411af173bf07afa1fd1ad7543` verifies successful HTTP_RESULTS metadata does not leak into permission events or break save/region callbacks. He also confirmed `c8820432c6...` imported cleanly (local `d23f6ab817`) and his UI/cache/macro checks passed 3/3 with configured Boost. These are peer-reported results, not this worker's real-library validation. Primary must retain those companion fixes.

## Bounds and retained ownership

- Fetch source: 512 IDs, 128-byte charge each (64KiB); at most 80 IDs in one URL batch per 500ms idle tick, URL at most 8192 bytes. No deferred callback is copied before pool reservation. Refusal rolls back pending markers and keeps source IDs; version checks preserve reentrant newer refreshes.
- Pending/cooldown metadata: 512 entries at 128 bytes (64KiB); inactive entries expire at their retry time, active entries after 300 seconds. Generation cookies reject obsolete responses. Omitted rows and local pressure remain read model demand with a bounded cadence.
- Callbacks: 512 keys, 16 fixed slots/key, 1024 callbacks total, 8MiB total charged retained bytes including fixed entry metadata and 4096 bytes/slot plus explicitly declared owning payload. There is no growing signal/listener overflow container. Detached delivery retains credits until captured owners have been released.
- Cache: 2048 entries, 16MiB charged aggregate, 256KiB payload per row, plus 256-byte node charge for both cache/charge indexes. Updates/erasures maintain both indexes transactionally. Oversized/OOM rows are not retained, but an actual received response can still complete already accepted readers. Only rederivable cache rows are evicted, with aggregate logging. Refresh demand uses one flag/row and one scalar scan cursor; at most 64 rows are inspected per idle tick.
- Disk import: reject unseekable/oversized input above 64MiB before parsing; inspect at most 2048 rows and use the same cache budget. This bounds input separately from retained cache storage; it is not a claim that parser peak memory equals 16MiB. Parser diagnostics are disabled for cached payloads. Export uses the bounded cache only.
- ExpCache operations use the frozen pool's count and 32MiB retained-byte quota (queued and active). Public operation charge is measured LLSD payload + twice the bounded URL + 16KiB resources/fallback-envelope/bounded-callback metadata; pool adds its own capture/name charge. Existing pool count is 2048 configured slots with its one-slot ring reservation. Associated read continuation transfers its charged operation record into the bounded callback model.
- Idle startup uses the nonfatal coroutine launch API: up to three launch attempts spaced at least 250ms; unavailable draining refuses new callback ownership. Cache/read maintenance exceptions defer to a later tick. No settings were added.

Default callback metadata assumes bounded handles, not opaque payload captures of arbitrary size. The byte-declaring getter exists for owning read continuations. The current write caller census uses bounded UUID/weak/model handles; arbitrary future callback captures would violate this public contract and must be explicitly accounted by their owner.

## Caller census and remaining integration risk

Production scope stops at cache cpp/h. These observations were relayed to Dewey and primary; they are not fixed by pretending a caller accepted work:

- `indra/newview/llviewermessage.cpp`: callback getter captures owning `args`/`payload` LLSD. Primary/caller owner must replace those captures with bounded handles or pass a conservative combined retained-byte charge to the new getter overload, and handle refused admission visibly without advancing local state. Its permission-write Block callback captures a bounded UUID.
- `indra/llui/llurlentry.cpp`: callback getter captures raw `this`; admission/error handling and callback lifetime require its caller owner's review.
- `indra/newview/llpreviewscript.cpp`: callback getter captures raw `this`; caller lifetime/admission review remains outside this scope.
- `indra/newview/rlvhandler.cpp`: getter captures an owning object-name string; bound/charge that capture and handle refused demand in its owning model.
- Profile/list/log/picker callback getters also need status/error/lifetime handling. Dewey covers his assigned experience UI subset; primary must census the rest and ensure successful metadata keys are not mistaken for experience IDs when iterating results.

Cache eviction and one-batch-per-tick scheduling intentionally trade retained memory for possible refetch/latency. No live cache-hit, throughput, or network improvement is claimed. Default callback charge is a contract, not introspection into an arbitrary Boost functor. Real-library compile, aggregate settings/pool policy integration, queued-close/cancel lifecycle, and full source checks belong to primary and are still owed here. These are not blocked on permission for this worker's released cache seam.

## Exact validation and history

All fixture commands used owned disk TMPDIR `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-expcache-tmp`; the launcher set absolute process niceness 19. The check subprocess was bounded by `timeout 180`, ran serially as `python3 -I -u -X cpu_count=1 scripts/check/run.py`, and used existing Boost headers via `--opt boost_include=/home/bryan/.cache/slipstream-build-tmp/net-1731/boost/include`. No downloads, viewer objects, or real network execution.

- Early getter check + win-macros: 2 PASS, exit 0, log `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-expcache-get-final.log`.
- Expanded source + pool + macros at the targeted checkpoint: 3 PASS, exit 0, no warnings, log `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-expcache-targeted-2.log`.
- Final tested source (`c8820432c6...`): `--only experience-cache-admission --only win-macros`; 2 PASS, exit 0, no warnings, log `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-expcache-targeted-final.log`. Final additions cover all public read methods, bounded search insertion, associated continuation backpressure, disk bounds and opaque callback-copy reentry. The pool source was unchanged after its separate passing fixture.
- `git diff --check`: PASS before source commit.

The canonical check extracts production class/methods, all public factories, LLAdmission, payload charging and the borrowed factory contract. The fixture uses real Boost callbacks; clock, LLSD COW behavior, HTTP, singleton startup and pool boundary are inert dependencies. It never executes a production transport or viewer. Coverage includes all four write APIs, count/byte refusal, source/callback survival, all 70 injected public-update allocation positions, batch setup failures, cached synchronous throws, callbacks that reenter on copy/delivery, stale generations, source refill, success/error body shape, frozen URLs, zero HTTP retries, bounded positive-local retry cadence, ambiguous failure once, shutdown-before-entry cancellation, cache/pending count+bytes, transactional cache allocations, oversized import/row rejection, and three bounded idle launch attempts. The separate pool fixture exercises actual reservation/queued-active ownership; this fixture does not claim to replace primary's real-library test.

Development history is not hidden: the first getter compile lacked default Boost headers; then the fixture needed an explicit size_t-to-unsigned test cast. Both were corrected before the early getter PASS. The first expanded test failed because an isolated test singleton destructor set the static shutdown flag before the next test; fixture isolation was corrected, then expanded check PASS (`expanded-2.log`). Adding logical oversized-stream coverage exposed a fake stream cursor that did not implement tellg correctly (`targeted-1.log`); its seek/tell boundary was corrected, then 3 PASS. No production failure was masked by a skipped assertion. No timeouts, interrupted/killed checks, foreign process stops, or restart were used. No full source suite was run in this preparation tree, as explicitly assigned to primary; no baseline rerun is claimed.

Owner measurements owed: actual cold/warm-cache latency, cache churn/evictions, HTTP lane pressure/cadence and accepted-write error/cancel behavior under real application shutdown, after primary integration authorization. There is no fabricated live-network win or measurement result in this report.

## Primary integration followup: fixture dependency compatibility

Primary's real GCC16/Werror llmessage build exposed that the newer `daeee1a83c73b3f26620991df28c32f6d294d386` retained-capacity utility had replaced the old optional-limit recursive helper with a one-argument wrapper. Original `0e78b9f707` already supplied the optional limit; no missing old prerequisite was needed. Primary owns the narrow native-query wrapper compatibility fix `65b14772df`: pass the optional per-cache limit to the actual LLSD retainedBytes query and preserve the global overflow sentinel. This worker did not revert or edit that production utility.

The primary focused log `/home/bryan/.cache/slipstream-build-tmp/net-integrate2-experience-purge-focused.log` failed the cache check because default compiler includes lacked `boost/function.hpp`; its other three checks passed. The test-only followup containing this addendum discovers existing configured `build-*/packages/include` Boost headers in the current or shared main checkout, preserves explicit `boost_include` override precedence, and uses real Boost without downloading dependencies or substituting callback semantics. It also exposes the retainedBytes interface on the inert LLSD boundary and makes byte-pressure inputs compatible with both size and capacity charging. Actual private LLSD capacities remain primary's real-library fixture responsibility.

Validation, both serial/nice19/owned disk TMPDIR and no full suite:

- `python3 -I -u -X cpu_count=1 scripts/check/run.py --only experience-cache-admission`, with no Boost option: PASS, exit0, no warnings. Log `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-expcache-boost-discovery.log`.
- Same canonical production cache fixture, replacing only its extracted utility text with the authoritative helper read from git `65b14772df:indra/llmessage/lladmissionutil.h`: PASS, exit0, no warnings. Log `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-expcache-retained-util-compat.log`. This tests API compatibility using inert LLSD/transport; it does not claim to compile real LLSD or copy primary WIP into production.
- `git diff --check`: PASS. No production cache changes, no interrupted checks.
