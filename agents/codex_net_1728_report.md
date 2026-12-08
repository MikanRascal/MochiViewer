# #1728 READY for integration

Assigned GPT-6.1-sol/high, no descendants. Owned net/1728 at `/home/bryan/Documents/git/slipstream/agents/worktrees/net-1728`.
Original base52eedc198de732e8ca5c2dc67399689ac5b24d32. Required source work and
validation are complete. Runtime measurements below remain owed; no live win claimed.

## Own-ticket commit picks

Apply these own authored commits in dependency-aware order, not the validation
merge a09d2edba4c7c7ed6ffbeaf48915e7805841d2fe or any whole branch:
- `2f15566677c96eaafc138a78cac4706c22bebc13`: bounded ready admission, typed priority/copy, fairness and core fixtures
- `d9db746575d82c21d203d13dbb91561fc6a51907`: AP_CAPS4/AP_INVENTORY6, explicit pool policy, startup gate, chat routing
- `ad5ed38491826b7239ba6196a85d2bcb48d07ab9`: narrow seed/recheck AP_CAPS+Critical only; no retry/list/recheck redesign
- `5d15b4299de54767faee09d08e0bc62b1662778d`: allocation-free startup failure and settings callback reserve/rollback

Semantic merge with Gauss's caller changes: keep retries0 and invitation-only
region re-ask **plus** Critical/AP_CAPS routing. Preserve original seed retry,
capability-list and recheck behavior for #1731. Other pools default to the old
policy. Dependency factory623 is needed by5d15. The common test-only picks and
actual service requirements below are part of complete validation.

## Behavior and exact own paths

AP_CAPS appended without renumbering, four slots. AP_INVENTORY default/max six.
Pool policy is an optional argument defaulting DEFAULT_POLICY_ID. AppViewer
supplies the real inventory policy into llmessage; AIS/ExpCache adapters carry
it, other pools retain defaults. ExpCache initialization timing/layering preserved;
AIS pending/onIdle liveness and coroutine counts unchanged by #1728.

Exactly named Normal/Critical options, default Normal, copied to request; no
numeric-priority reinterpretation. Two fixed FIFO rings share4096 entries/class,
about128KiB/class (4MiB at max32). Normal head has at most four critical ready
bypasses; at most four due retries before ready work yields a24-other-admission
bound for the head normal, excluding predecessors/in-flight time. Cancel preserves
survivor order/quota. Admission failure is sticky local HE_QUEUE_FULL and original
caller completion before send; actual service retains pending/committed outcomes.
It is an explicit caller error, not a claim that AIS/UI holds writes until admission;
#1734 owns remaining end-to-end pending-write/bounds workflow.

Class allocation uses RAII/three attempts/10ms gaps. Required class failure aborts
HTTP startup through typed error, no wrong-class substitution. AppViewer stops
before consumers. Thread start follows required preparation; partial cleanup safe.
Four fetch signals reserve before connect, failures disconnect/clear; error catch
uses noalloc status and best-effort logging.

Own production paths: indra/llcorehttp/_httpinternal.h, _httpoprequest.cpp,
_httpoprequest.h, _httppolicy.cpp, _httpreadyqueue.h, httpcommon.cpp,
httpcommon.h,httpoptions.h; indra/llmessage/llcoproceduremanager.cpp/.h,
llexperiencecache.cpp; indra/newview/llappcorehttp.cpp/.h,llappviewer.cpp,
llimview.cpp,llviewerregion.cpp. Own original fixtures:
scripts/check/checks/http_policy_queue.py,http_policy_core.py,http_pool_policy.py,
http_appcore.py,http_caps_routing.py; scripts/check/test_http_policy_queue.cpp,
http_policy_core_fixture.cpp.in,http_pool_policy_fixture.cpp.in,
http_appcore_fixture.cpp.in,http_caps_routing_fixture.cpp.in. Report:
agents/codex_net_1728_report.md (owned committed/shared). Common compatibility
paths: network_http_fixture.cpp.in,checks/network_metrics.py,
http_write_callers_fixture.cpp.in,checks/safe_url_display.py,
network_log_sinks_fixture.cpp.in. Other source changes are attributed dependencies.

## Risk and owner tests owed

Measure inventory load duration and seed/chat queue p95 target below200ms under
AIS load; no observed improvement claimed. Owner login/crossings/1FPS/background,
platform/native startup, real memory pressure and shutdown still owed. Caller
retry policy now comes from Gauss; #1728 itself added no network retries. Retry
heap earliest-first/cancel repair is Gauss's tested dependency, not #1728 work.
No production write-path tests here. Retain explicit error/backpressure semantics
when #1734 adds admission workflow. New-class memory and lower bulk concurrency
can alter startup/load performance; source fixtures do not measure it.

## Final validation coverage

READY for integration; both assigned source subtasks are delivered. The corrected
full source stage completed exit0: **204 checks =203 PASS /1 baseline WARN /0 FAIL**.
Warning: framegen-local-id skipped because no local NVIDIA application ID exists.

Exact frozen source:
- net/1728 source `4ee1a3cea0f40bc45f9961a31a290003d50d4702` (run HEAD
  `33c7b4167261f593214e6003cdcf5435c3093587`, report-only descendant).
- net/1730 source `c2311c4c29372ab4f209a4f965f5607e78cdd7b6` (equivalent HEAD
  `07c6eb737f48b66b432ca4ce64fb31c6d9d2129d`, report-only descendant).
- Their tracked indra/scripts paths/modes/blob IDs are identical, independently
  checked by git diff exit0 and equal git ls-tree manifests. Manifest SHA256:
  `a251c4c11f6657cb7e683b22f772ba1f7208da572f8c7bb91bcc55b2e1d45205`.

One complete corrected run on owned net-1728 covers that identical source; no
second full run was claimed on net-1730. Command: absolute nice19, CPU1,
disk-cache TMPDIR,1800s bound,
`python3 -I -u -X cpu_count=1 scripts/check/run.py --stage source`.
Log: `/home/bryan/.cache/slipstream-build-tmp/net-1728-checks/combined-source-final-v2.log`.
Log SHA256: `381840760cbc69f6ff027bac94f9c9b3c03cad0931192252c9fcf877c9b175a5`. No source changed during this run; final report-only
commits do not change the validated source manifest.

Actual source/CPU evidence includes request/options/cache setup,16273 retry
cases, AIS/chat caller contracts, retry timer/cancel order, ready FIFO/fairness/
capacity, allocation-free status, actual service/request/reply/derived-operation
allocation handoffs, actual worker run/refcount body, appcore startup gate and
connection rollback,20 AIS/five ExpCache adapter policy propagation, caps routing,
metrics,391 privacy helper/trace cases and30 logging-sink cases. Curl, response
payload and native launch are controlled boundaries. The policy-core fixture's
terminal host is still explicitly a stub; companion service/allocation fixtures
exercise actual ownership/terminal methods. Appcore's own service interfaces are
shims with actual service transactions separately tested. Worker run/refcount
is not a native Boost thread lifecycle or global real-OOM proof. No fixture opens
a network socket. Coroutine privacy validation is explicitly pending-patch mode,
not proof that the complete #1727/#1738 production changes are applied here.

Validation history retained honestly:
- Original #1728 first run:195 checks, exit0, one baseline warning; HTTP checks
  ran before later factory/startup updates, so its mixed timing is not final proof.
- First combined immutable candidate was withdrawn after an actual unarmed-write
  setup defect. Only verified owned group1264771 was stopped; exit143. Partial
  `combined-source-final.log` is NOT PASS. No foreign process stopped.
- Test-only f9ab105027582646c432f767f326fc5fb7239113 reproduces old actual-prefix
  failure: non-GET returned success when PREREQ registration failed. The corrected
  prefix passes16273 cases; new registration errors have exact code, no allocation,
  no simulated send; GET/HEAD unchanged. This justified one final full restart.
- Stale metrics/status/service doubles, chat priority coupling and privacy
  function-try-block extraction failed focused integration checks. Parent-granted
  test-only repairs preserved assertions and actual production extraction; they
  were not production metric/redaction defects. Final corrected suite is clean.

## Dependency and baseline rules

Primary integration baseline is `30d04ee9b5ba3175c7da9feb0424e6eccd5f93b9`, already
containing #1725/#1726. Preserve its replacement poll; **do not merge either
validation branch wholesale or reapply old pure poll hooks/source**. Our validation
branches are test assemblies, not a replacement baseline. No #1735/#1736 trial is
included. Later primary checks across the new poll/completion/privacy/client
combination are integration work, not an external blocker for these READY tickets.

Dependencies, not own-ticket picks: #1737 factory
623f1d42cfb207df56c2b69d8134360eec184e63; actual service
2da33c4c13585194b16e6ab4bd08a1aafd3205ae; committed-wake repair
7fe496341d0f97982f33f36e2544b552fdc884df; worker guard
22a43a96d804c2f5f7c1c06b9265c10ef0475a28. Retain their audit prerequisites as
already done by primary. Integrate Gauss's own ordered #1729 series (validated
reference0f145fe027423d128923fe93f97a3d53de341ba7); its result-evidence hook
669ada299159a71ca040faca59ceb83539c433da must run before first retireCurl.
0f145 alone is not the whole #1729 series. Retain final metrics instrumentation
and f28f73e922494593e6887c566e40266bc60dccff repair where not patch-equivalent.
No duplicate instrumentation hooks. Factory precedes noalloc startup/prepare
paths; actual service retention precedes claiming exactly-once no-send rejection.

Common test-only integration compatibility, apply if not already equivalent:
-868cfe9f1f0e457a3511da7a1eb6846ca3642e87: real status extraction, current
 service/evidence doubles, blocked-resume metric assertions, class-agnostic chat
 retry fixture with AIS Normal retained. Targets actual service+retry, not old loop.
-06b8ddb6a6ed33fcdae31ec3ba9b31a981b997f9: routing fixture uses true method
 categories and invitation-only re-ask; Critical is checked separately.
-14d32c4071cd5a6461179af07300bc644479d2fc: complete production debugCallback
 function-try-block extraction and logging/counter boundary double; redaction and
 allocation barrier retained, one extra failure case. No production privacy edits.

No viewer builds/objects/runs, GPU/AMD host access, production write/network
exercise, push/tag/Forgejo writes, other-worktree writes, other-viewer code or new
settings. Original private audit not read/reproduced; cached ticket+1724 JSON
comments were read (empty), sanitized sections1–5 and owned CODING_RULES read;
no applicable AGENTS found. Requested epic1724.json absent; parent confirmed1724.json.
