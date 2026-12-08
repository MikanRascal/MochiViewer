# Networking epic #1724 — READY for owner build

Delivery branch: `net/integrate2`, owned worktree
`agents/worktrees/net-integrate2`, based on main-all `31d11428a2`.
Claude's GCC fixes `d8c5236de1` and `5b98545de1` remain ancestors.
Implementation and the required combined gates are complete. Tested source commit
`dd884a4d7034fc63a0006cbd076e2f31ca2a79e1`; subsequent commits are report-only.
Full source stage: **313 checks, 311 PASS, 2 WARN, 0 FAIL, exit 0**.
Warnings: unconfigured local NVIDIA application ID and stale XUI lookup-name index.
Real final `llcommon llcorehttp llmessage llui llinventory` gate: **exit 0**.
See `agents/net_integrate2_validation.json` for source-tree identities and log hashes.

## Verified gates

- Full combined source stage passed on the exact tested source, without skipping
  shader-equivalence or networking checks.
- Configured GCC 16.2.1 real `-Werror` library builds: `llcorehttp` separately
  for A, B, C and D. These are compile results, not network measurements.
- Restored A, then built `llcommon llcorehttp llmessage llui llinventory`.
  The final generic-HTTP follow-up also rebuilt these targets successfully;
  `llcorehttputil.cpp`, its message callers and `llurlentry.cpp` were compiled.
- Linked-real-LLSD capacity fixture passed, including COW/backing capacity,
  atomic refusal, spare storage and graph limits.
- Real loopback delaying-proxy test passed against built libraries: successful
  POST once; timed-out POST once, uncertain with zero retries despite retry
  options; no late replay; cancellation/shutdown bounded by the fixture.
  No production endpoint or inventory write was used.
- All 57 users of the stricter selected-function extractor passed. New generic
  HTTP, Marketplace and inventory-action production-body fixtures also pass.
  Selected-body fixtures explicitly model transport/viewer boundaries; they are
  not full viewer translation-unit builds.
- Per-class lifetime-credit negative control fails when the old uncapped
  reservation implementation is substituted, as expected.

Logs are under `/home/bryan/.cache/slipstream-build-tmp/`:
`net-integrate2-libraries-trial-{A,B,C,D}.log`,
`net-integrate2-libraries-restored-A.log`,
`net-integrate2-libraries-generic.log`,
`net-integrate2-native-llsd-restored-A.log`,
`net-integrate2-native-proxy.log`,
`net-integrate2-extractor-consumers.log`,
`net-integrate2-generic-market.log` and
`net-integrate2-inventory-actions.log`.

The old fixture extractor could select a commented signature or a forward
 declaration followed by another function. The corrected extractor found an
actual commented-out attachment-admission signature; it is repaired. The real
registered attachment confirmation handler is selected uniquely. A subsequent
empty-marker compatibility fix is covered independently. Prior looser fixture
results do not establish full-TU correctness.

## #1732: event-driven service

One CURL multi retains existing per-class policy scheduling and shared
connection/TLS reuse. Native poll/wakeup plus request/timer deadlines replaces
2 ms sleep-polling. Explicit shutdown wake and bounded join protect native roots
and curl-global lifetime if a worker cannot be joined. The 20 ms long-poll-only
interim is retained in history, followed by the full event-driven core.

## #1734: bounded admission and callers

Data operation lifetime credits: 512 per policy class and 4096 globally, held
through reply/consumer ownership; cancel/stop reserves are separate. These are
queue ownership caps, not curl connection caps. Numeric class refusals appear
in minute logs. Buffer growth, body graphs and known owning callback capacities
are charged; an opaque callback metadata allowance does not measure arbitrary
capture graphs.

Fetch queues retain re-requestable model markers. Write sources reserve bounded
ownership before mutations, retain their unsent cursor and confirmed prefix on
local refusal, and never interpret admission as server completion. Unknown
accepted outcomes are held rather than blindly replayed. Drafts and source files
survive refused saves. Source-specific limits and receipt contracts are documented
in the individual #1734 reports and regression fixtures.

Inventory consolidation conservatively leaves source folders in Trash after
unacknowledged legacy UDP child moves; it does not issue an unsafe HTTP delete.
Object-content upload likewise does not delete the source object merely because
item creation was admitted. These conservative holds are intentional safety
limitations, not confirmed server completion.

Appearance continuations, Marketplace normalization/validator and final UI callers
are integrated. The final census has only two ignored selected-name matches, both
the verified void `LLPanelLogin::updateServer` UI method; no AST/global-callgraph
proof is claimed. The census caught a real late wearable update before local
publication, fixed as `5b5ded54f2`; its prepared asset/payload survives refusal
without duplicating the accepted prefix. The final source stage covers that fix.
An earlier source run was deliberately interrupted when that gap was discovered;
its log is retained as `net-integrate2-source-pre-final-late-arrival.log` and is not
a passing receipt.

## #1733: labelled asset trials, default unchanged

Build cache `SL_HTTP_ASSET_TRIAL=A|B|C|D`; no new runtime setting:

| Variant | Texture/Mesh2 class admission | Protocol |
|---|---|---|
| A (default) | Existing resolved limits, default 20/20 | HTTP/1.1 |
| B | At most 2 each, preserving lower saved limits | H2/TLS where supported |
| C | At most 4 each, preserving lower saved limits | H2/TLS where supported |
| D | Existing resolved limits, default 20/20 | H2/TLS where supported |

B/C are per-class request limits, not physical connection counts. Legacy Mesh1,
large mesh, auxiliary fetches, caps, event poll and AIS retain their own policies.
There is no global 2/4 host or total curl cap constraining control traffic.
Unsupported H2/TLS falls back to baseline protocol/limits.

The minute summary prints its trial label, actual per-class in-flight values,
native new-connection totals and unknown counts, negotiated final-hop protocol
counts, and sampled last native connection IDs/H2 handle peaks. Samples are not
claimed to be exact live wire streams or all idle pooled connections. No target
number is reported as an observed number.

Texture retries have two authorities: native transport/pre-request evidence in
core; semantic/reroute/corrupt-source decisions in the texture source, with one
remaining logical budget rather than multiplied fresh retry budgets. Writes keep
the conservative method/send-evidence rules.

**Runtime measurement gate still owed:** same-scene A/B/C/D cold and warm loads,
actual connections/streams with observation limits, queue/completion latency,
throughput, wake/CPU cost and unchanged control/crossing behavior. No H2 variant
is promoted by these compile/loopback results. A remains configured/default. B/C/D have not had a live CDN run.

## Other tickets and limits

#1725–#1731 and #1737–#1738 were integrated by the preceding main-all delivery;
this branch adds remaining #1734 caller coverage and a bounded generic-callback
source relevant to #1737. #1735 remains blocked by its measurement gate; #1736
remains a separate unpromoted trial; #1739 retirement remains gated on live
consumers. No new evidence unblocks those three.

No full viewer or Windows build, viewer run, GPU/box test, production traffic,
push/tag or Forgejo write. No foreign worktree edits. Private audit section 6
has not been reproduced. Owner full-viewer/runtime validation remains required.

## Owner acceptance checklist

1. Full viewer build/link (not performed here), then cold/warm baseline-A asset
   loads, crossings, event-poll reconnect and low-frame-rate operation. Check
   queue/completion latency, refusal/recovery counters and idle service wake rate.
2. For inventory/write workflows, use the authorized alt-account/local delaying
   proxy setup: create/copy/link/rename, outfit save/wear, settings/material/asset
   saves, Marketplace repairs, cancellation and shutdown. Confirm original drafts
   and files survive refusal; accepted-unknown prefixes must not be resent.
3. Compare labelled A/B/C/D builds with identical effective limits/session
   conditions. Record actual native connection/protocol/stream observations,
   unknowns, throughput and control latency. Keep A until promotion is earned.
4. Conservative holds can occupy bounded slots until model reconciliation or
   shutdown. Legacy UDP moves are not proof that a server folder is empty; verify
   contents before manually removing retained Trash/source folders.

No #1735/#1736 trial was merged, and no #1739 retirement was attempted.
