# net/integrate — READY

Owned branch `net/integrate`, worktree `/home/bryan/Documents/git/slipstream/agents/worktrees/net-integrate`.
Exact base `30d04ee9b5ba3175c7da9feb0424e6eccd5f93b9`; existing #1725/#1726 preserved.

## Included and excluded

READY source tickets **#1727, #1728, #1729, #1730, #1731, #1737, #1738** in dependency order. #1734 contributes ONLY its validated bounded forced-folder-read component8c1c66504f; broader #1734 is not READY and is excluded. #1732/#1733/#1739 are not delivered by this branch. **#1735 and #1736 trials excluded.** Compatibility868cfe9f1f and14d32c4071 retained via cherry-pick trails; complete868 metrics files restored, including bounded-admission parent assertions. No source behavior silently dropped.

## Result and evidence

Final immutable production/test source `78d20e2e4e` (later report-only descendants allowed): full source stage **exit0, 214 results = 213 PASS / 1 WARN / 0 FAIL**. Warning only framegen-local-id: no locally configured NVIDIA application ID. Command `python3 -I -u -X cpu_count=1 scripts/check/run.py --stage source`, absolute nice19, timeout1800s, owned disk TMPDIR. No viewer builds, objects, GPU, testbox/server, pushes/tags, tracker writes or foreign-worktree writes.

- Log `/home/bryan/.cache/slipstream-build-tmp/net-integrate/source-release.log`
- Log SHA256 `2edfbfe567d8d385f795ab16967d934b05b73b3243648b82970244637ebd8c31`
- Input git-tree manifest SHA256 `869d47e7fea7a250890cf8ed0ee9f1697e9216f6ab2bddcba27d071e059ae9ef` (`git ls-tree -r HEAD -- indra scripts/check`), unchanged throughout final run.
- Production/test `git diff --check` passes.
- Actual combined focused checks also passed:16273 retry cases;994 AIS reconciliation cases; bounded forced-read queue/drain; actual completion service/lane ownership; owner-OFF/ON scheduler; seed443 state+18228 callback cases with ASan/UBSan; host-only privacy and known chat/history sink checks. Library/native/network boundaries remain qualified in ticket reports, not simulated production safety evidence.

## Integration resolutions

- Retained metadata-only curl logging AND function-try-block allocation guard.
- Retained Critical/AP_CAPS chat routing AND retries0/invitation-only re-ask.
- Adopted corrected admission launcher where absent; report conflicts used final ticket reports.
- Combined seed extraction with06b8 real per-method chat assertions; all7 role/chat calls retain priority and retries checks.
- Owner-OFF pacing followup0b89c26c services HTTP cooperatively; owner-ON UDP body unchanged. Neither path can run main-thread handlers while main is truly blocked.
- Known ChatHistory capability/payload log followup47627714 included; this is scoped known-sink coverage, not an all-viewer privacy proof.
- Final fixture compatibility2913980b includes the ACTUAL newly-called HTTP pacing helper before the actual transport caller, not a stub; old-branch absence remains supported. No assertions removed.

## Required owner gates / risks

Claude's actual viewer/platform build; login, shutdown/cancel, region crossings and1FPS pacing; p50/p95 completion/caps queue latency, inventory load and bounded pressure behavior; native allocator pressure/lifetimes; Agni and OpenSim short-child/full-agent capability compatibility; isolated delaying-proxy mutation/reconciliation tests only with owner-authorized test accounts. No production write replay, local inventory deletion, fabricated server version or uncertain-success claim introduced. Non-GET redirects/reconnect replay now fail closed and can expose errors previously hidden by retries; forced reads reconcile eventually, never prove a timed-out mutation did or did not commit. Accepted queue counts do not independently bound all response bytes; broader #1734 byte/caller bounds remain separate.

## Validation history (not substituted for final receipt)

- Initial9b522 attempt stopped143 to repair caps fixture semantics, NOT PASS.
- Combined1a9f915 run exit0:212PASS/1WARN, before final two production followups.
-0154d7af1d run exit1:212PASS/1WARN/1FAIL: seed fixture omitted the newly-called helper definition. Dedicated pacing test passed; production helper was present. Test-only2913980b fixed extraction, focused seed+pacing2PASS, then final full stage above passed.
- Earlier relative nice19 inherited shell nice-4, giving effective15 until corrected on only owned processes. Final delivery run used absolute19 from launch. No foreign process touched.

## Ordered integration commits before final report commit

```
fc481bb59e Bound HTTP ready admission and schedule named priorities fairly
f308a5ffa7 Document #1737 ownership audit and reproduce allocation handoff failures
8881a4f02a Record #1737 audit and coordinated recovery contract
77c2a5396f Provide allocation-free HTTP failure statuses and preserve uncertain outcomes
b2f9a3c631 Retain HTTP operations across allocation failure and commit replies without allocating
18384a86aa Keep committed prepare errors owned while reply notification retries
460051946d Hold the HTTP worker reference without allocating an exit callback
6851c7bc35 Separate caps and bulk inventory policy routing with checked startup
834c04c120 Route seed capability requests through critical caps policy
f7e59d2e7d Keep HTTP startup failure allocation-free and roll back settings callbacks
5e7925b1fe Replace coroutine HTTP frame pump with bounded notifier completion lane (#1727)
86f6552c14 Guard all coroutine HTTP admissions across owner destruction (#1727)
7eeecd4f93 Preserve uncertain HTTP write status across coroutine LLSD projection (#1729)
545a08771f Prove completion lane with actual retained HTTP service replies (#1727 #1737)
43601cc80b Add bounded URL privacy helpers and fake CPU fixtures for #1738
bab4f4d795 Redact curl trace payloads and capability hosts in core logs (#1738)
6a0b47c3bd Log capability hosts and scrub legacy HTTP trace continuations (#1738)
01de9c8afe Apply URL privacy to corrected coroutine HTTP logging paths (#1738)
59cf0dca66 Redact AIS payloads and seed caller log operands (#1738)
1497256f12 Log typed P2P start failure metadata without payloads or identities (#1738)
9067c088e8 Admit bounded two-folder resync with fair in-flight followups (#1734)
56e743024a fix(http): serve earliest retry timer and repair heap on cancellation (#1729)
53225e3789 WIP(http): checkpoint conservative write-retry evidence for serial core handoff (#1729)
2973b58c41 WIP(test): stage production write-retry fixtures and dependency report (#1729)
0c0cd4f491 fix(http): capture retry result evidence before curl retirement (#1729)
caf1802251 fix(http): stop write replay through redirects and reconnects (#1729)
7e1f7b33af fix(http): disable AIS mutation and chat-start replay at callers (#1729)
387e44122e Prepare #1730 timeout contract and production fake-curl fixtures
c9e72fcf3d Prepare timeout fixture to preserve serialized retry-evidence hooks
87aba65115 Cover independent sticky uncertainty states in timeout fixture
39561333d0 Verify timeout fixture against pending serialized retry API
4821461570 Separate HTTP connect deadline and require per-handle TCP keepalive setup
11f31145ce Reject writes when the curl pre-request replay guard cannot be armed
8263b86985 Update combined metrics and caller fixture boundaries without weakening contracts
ce1fcb945d Exercise invitation-only re-ask in combined caps routing fixture
b18a674cfa Extract complete privacy callback allocation barrier in logging fixtures
7140e7f707 Provide nonfatal coroutine admission before user-body entry (#1731)
d2064c6fb4 Preserve legacy coroutine diagnostics and body exception behavior (#1731)
949c2b9918 Replace nested seed retries with bounded role-aware single-flight client (#1731)
5c0f379a8f Fence retired seed grants and preserve in-flight full role upgrade (#1731)
390b91a8ed Drive seed clients from guarded foreground and paced transport safe points (#1731)
af835f8325 Keep full seed capability names unique without changing legacy grant set (#1731)
0a98f5f9c0 Retry derived feature allocation before publication without replaying observers (#1731)
a059b63743 test(http): pin original read retry statuses independently (#1729)
9b522e50ae Reconcile failed AIS mutations with bounded atomic folder read admission (#1729)
ef5b623ba2 Record dependency-ordered network integration and validation scope
e686172cd1 Retain bounded ready-admission assertions with metrics compatibility
1a9f915000 Preserve actual chat method semantics in role-aware caps routing fixture (#1731)
7242b7de33 Carry final per-ticket source integration reports and runtime qualifications
f174e65ad7 Service paced HTTP completions with transport owner disabled (#1727)
0154d7af1d Redact known chat history URL and message logging paths (#1738)
d25078025c Record initial combined pass and final paced/privacy source gate
78d20e2e4e Extract actual optional HTTP pacing helper in seed scheduler fixture (#1731)
```
