# #1730 READY for integration

Assigned GPT-6.1-sol/high, no descendants. Owned net/1730 at `/home/bryan/Documents/git/slipstream/agents/worktrees/net-1730`.
Original base52eedc198de732e8ca5c2dc67399689ac5b24d32. Production was untouched
until parent released Gauss's frozen0f145fe027423d128923fe93f97a3d53de341ba7.
Required source work/validation complete; live timing/platform measurements owed.

## Exact own-only delivery picks

The preparation commits create required new fixture files; include their series
with the implementation, or export their final fixture content as one equivalent
test addition. They do not replace baseline product source. Ordered own picks:
- `916bcf00c275546813f42b777f5b57f244497456`: creates the owned connect fixture/module (and preparation report)
- `abb667551d84e09f9e9f6764271407bc95f22d80`: fixture extraction of actual retry-evidence hooks
- `577dcef2f4648339f342302fe5ad824f4ea69533`: independent sticky uncertainty cases
- `9554fc08850d53c5a6c16f34a7a2553cd0a61ca3`: noexcept/source compatibility fixture correction
- `539d22fd1cd082b9025ddf5f429f7700bb5955e9`: four production paths plus full connect/keepalive matrix
- `c2311c4c29372ab4f209a4f965f5607e78cdd7b6`: fail-closed registration guard + imported f9 regression and fixture field

c231 already contains test-onlyf9ab105027582646c432f767f326fc5fb7239113; do not
apply its duplicate blindly. Common integration test picks/dependencies below
are separately attributed. Do not deliver the whole source-validation merge or
old eventpoll hooks. Preserve primary's30d04 baseline and newer poll/client work.

## Implementation and changed paths

HttpOptions connect default10 seconds; zero resets10; positive values clamp to
existing max3600 before unsigned-to-long conversion (Windows LLP64 included).
setTimeout remains total. Nonzero transfer timeout overrides total only: asset
120/600s, AIS180s, long-poll budgets and explicit zero total semantics preserved.

Every fresh, duplicated or reset easy handle gets checked TIMEOUT/CONNECTTIMEOUT
and TCP_KEEPALIVE1/KEEPIDLE30/KEEPINTVL15. First failure returns exact numeric curl
error before multi admission, allocation-free, retaining either prior uncertainty
marker. PREREQDATA/FUNCTION registration result is saved in existing mRequestResult;
DATA failure short-circuits; non-GET cannot perform if the guard is unarmed.
No new fields/APIs for that safety fix, no normal GET/HEAD change, no retry proof
from setup failure, no counters reset. No LOW_SPEED, settings or socket wrapper.

Own production paths: indra/llcorehttp/_httpinternal.h,_httpoprequest.cpp,
httpoptions.h,httpoptions.cpp. Own fixture paths:
scripts/check/checks/http_connect_timeout.py,http_connect_fixture.cpp.in;
imported test-only regression scripts/check/http_write_retry_fixture.py and
http_write_retry_fixture.cpp.in. Report: agents/codex_net_1730_report.md (owned
committed/shared). Startup/pool/caps integration is owned by #1728, not re-authored
here. Common fixture compatibility/dependency paths are attributed below.

## Fixtures, risk and measurement owed

Actual prepare/options/configure/callback/cache bodies, fake curl: GET/HEAD/all
writes, null options,32 class IDs, total0/5/30/65/120/180/600, transfer120/600,
connect0/1/7/10/60/3600/UINT_MAX, reuse/reset, long varargs, five failures x three
codes x four prior-marker states PASS. Imported actual-prefix regression fails
old source and passes fixed source (16273 retry cases total), no allocation/simulated
write on unarmed non-GET; GET unchanged. Separate actual service/allocation tests
cover typed prepare failure through response OOM and wake retry exactly once.
No socket is opened. Synthetic TLS-silent model bounds configured connect phase
at10s while total600s stays intact; this is not a network measurement.

SDK manifest curl8.22.0-r1 Linux/Windows; keepalive options available since7.25.
Primary references: [connect](https://curl.se/libcurl/c/CURLOPT_CONNECTTIMEOUT.html),
[keepalive](https://curl.se/libcurl/c/CURLOPT_TCP_KEEPALIVE.html),
[idle](https://curl.se/libcurl/c/CURLOPT_TCP_KEEPIDLE.html),
[interval](https://curl.se/libcurl/c/CURLOPT_TCP_KEEPINTVL.html). Curl's connect0
means300s; the API intentionally normalizes it to10. DNS/protocol/TLS negotiation
falls in the connect phase, and total may end earlier; resolver/backend specifics
and real kernel keepalive still require platform evidence.

Risk: genuinely slow connection establishment fails sooner. Owner tests owed:
#1703 reporter machine, actual TLS-silent latency, Windows/Linux keepalive and
pooled sockets, long assets/polls/AIS writes. No measured latency/throughput/power
improvement claimed; no production writes tested. Source READY does not establish
full native linkage or global OOM/simulator safety. Request setup is frozen for
subsequent serialized work; preserve both PREREQ guard and five checked options.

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
