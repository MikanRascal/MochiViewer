# RLV/AO/attachment typed admission handoff

Assignment: Sol/high unchanged; no model switch or subagents. Component ready for
parent review and integration, not an epic completion claim.

Source/check commit: **0c2955141432d85712973a1768c6e0399d7f396b**.
Base: **ce839b121e5049ac37fd35df668a771f80faacb8**.
Branch: `net/1734-rlv-ao`.
Owned tree: `/home/bryan/Documents/git/slipstream/agents/worktrees/net-1734-rlv-ao`.
No primary WIP or earlier fixture-development production snapshots were copied.

## Frozen upload fixture picks first

- Core GLTF/preview: `a5deb4babf39cb516f5b3f3ef584c5e9be5178db`.
- Sound cursor/image OOM follow-up: `3eb8a70113f81be64236a8238a2fc0a444d0bb9a`.
- Assumptions and snapshot hashes remain in shared
  `agents/codex_upload_ui_admission_report.md`. Those fixtures are frozen;
  no additional sound production source or fixtures were changed for this task.

## Changed paths

- `indra/newview/rlvinventory.cpp`
- `indra/newview/slaosets.cpp`
- `indra/newview/llviewerattachmenu.cpp`
- `scripts/check/checks/rlv_ao_write_admission.py`
- `scripts/check/rlv_ao_write_admission_fixture.cpp.in`

This report is a separate documentation commit at
`agents/codex_net_1734_rlv_ao_report.md`; the same report is copied to the shared
agents directory. No shared helper/header or other owner's production file changed.
The canonical source check registers through existing module discovery:
`NAME=rlv-ao-write-admission`, `STAGE=source`; no existing canonical check was edited.

## Resulting source behavior

RLV rename-on-wear prepares copied item/category drafts. Only Accepted publishes
the local rename and label change; Busy or AllocationDeferred leaves the live
name intact. A known existing tag folder is reused after an item-move refusal.
Folder path steps are provisionally spliced into local ownership and restored on
refusal without allocating. Accepted synchronous folder callbacks may delete the
offer; the submitting code does not subsequently touch that offer.

RLV final move/name uses one existing typed `update_inventory_category` call with
`parent_id` and `name`, replacing optimistic local move plus recursive rename.
Its final callback consumes ownership once and checks the current model's actual
parent/name before reporting the offered folder. Non-null error metadata and
duplicate category callback IDs cannot fabricate a success or call a deleted
offer again. Rename-on-wear's item move also uses typed item metadata admission.

AO root and copies-folder admission refusal settles coalesced callbacks with null
and releases only the local unsubmitted reservation. Accepted null completion
keeps an unknown-outcome fence until a folder is actually found in the model;
it does not authorize another create. Callbacks use a singleton generation,
detach waiters before calling them, and recheck generation before touching a
replacement singleton. One waiter may destroy the source safely. A terminal
callback's bad_alloc is logged without relabeling accepted work as unsubmitted
or replaying that callback.

AO pending links retain target IDs on folder/link refusal. Group admission is
atomic through the existing `link_inventory_array` helper. Accepted groups are
fenced until every held target is visible as a link in the destination model;
positive callbacks alone do not clear or replay them. Missing target inventory
retains the entire unsubmitted draft and reports Unavailable. Oversized new
selections do not overwrite an older pending draft. AO removal preserves the
row/options on refusal; rename and real-item moves now use typed metadata calls.

The private pending vector uses non-null target UUIDs, a null front marker for
an admitted link group, and a null back marker for an outstanding/uncertain
folder create. The two phases never intentionally coexist. No second queue,
timer retry, or new setting was added. Unknown outcomes can require inventory
refresh/reconciliation; the code favors retaining a fence over guessing that a
write failed.

Attachment library copies stop the current batch at the first explicit refusal.
Only the real Accepted copy callback can rez an attachment. There is no automatic
whole-batch retry and no retained attachment batch queue. A later explicit UI
action is a new request; this change does not deduplicate independent UI actions.

## Bounds and API assumptions

- Root aggregation: at most 64 waiters.
- Copies aggregation: at most 64 folder keys and 64 waiters per key; an empty
  key represents a bounded unknown-outcome fence.
- Link drafts: at most 64 keys and 4096 target UUIDs per key, plus one phase
  marker; reserved capacity is 4097 UUID slots. Payload storage is therefore
  bounded by `64 * 4097 * sizeof(LLUUID)`, plus bounded container overhead.
- New animation selections reject more than 4096 inputs before constructing
  or publishing provisional rows. Temporary UUID selections are also bounded.
- Opaque caller-owned std::function capture graphs are not introspected or
  measured here. These are count/UUID-payload bounds, not a blanket transitive
  callback-memory or process-RSS bound. Existing shared service byte accounting
  remains the lower admission boundary.
- Refused helpers retain no operation/callback and invoke no completion.
  Accepted transfers submission ownership; it does not prove server success.
  Real create/link work is deferred by the published queue. The fixture also
  exercises synchronous Accepted callbacks as a stronger lifetime boundary.
- Category metadata callbacks can contain multiple IDs, including failure
  metadata. RLV's new once/model gate explicitly handles that boundary.
- Metadata `parent_id` uses the existing public AIS update path. Source review
  confirms existing request-body reconciliation supports UPDATECATEGORY and
  UPDATEITEM parent changes; no new wire format was introduced. These scoped
  moves now explicitly refuse if AIS is unavailable instead of treating a void
  UDP enqueue as accepted. Grid compatibility remains an owner validation item.
- Existing observer ownership keeps RLV offers alive until their callback;
  this does not establish global deduplication between separate observers or
  independent user actions.

## Exact validation

Final source snapshot for the source/check commit passed:

```text
python3 -I -u -X cpu_count=1 scripts/check/run.py \
  --only rlv-ao-write-admission --only ao-wire --only win-macros
3 PASS, 0 WARN, 0 FAIL
```

Runs set absolute process niceness to 19 with `os.setpriority` and affinity to
CPU47 before spawning children. TMPDIR was the owned disk cache:
`/home/bryan/.cache/slipstream-build-tmp/net-1734-rlv-ao`.
The runner is serial; standalone compiles have 60-second limits and executions
15-second limits. No viewer object, viewer build/run, GPU, network, live inventory
write, push, tag, or remote ticket action was used.

The new check compiles 15 selected production method bodies, the actual
`LLBoostFuncInventoryCallback` class, the actual LLAdmission header, and real
Boost bind/function/algorithm headers. The reduced host's inventory model,
admission service, attachment effects and UI are inert. Fake UUID/LLSD/model
types do not establish production translation-unit or ABI correctness.

Fixture coverage includes refusal-retained names/drafts/options/path steps,
pre-entry category allocation failure, callbacks deleting the source,
synchronous terminal bad_alloc without a second result, root/copies unknown
fences, waiter/group/UUID caps, atomic oversized-selection refusal, model-proof
link retirement, retained missing-item suffix, no admitted-link replay, stale
singleton generation callbacks, metadata-error/duplicate callback IDs, and
attachment Accepted-prefix/Busy-suffix behavior.

The final generated fixture also passed ASan+UBSan with exit0 and no diagnostics.
Three temporary negative controls, outside the tree, each compiled and failed
at the intended runtime assertion with exit -6: publish a refused rename;
disable the admitted-link fence; fabricate successful RLV move completion.
No mutant production source was written or committed.

Boost is the existing cached real header set at
`/home/bryan/.cache/slipstream-build-tmp/net-1731/boost/include`, selectable through
the existing runner `--opt boost_include=DIR`. Missing headers fail the check;
the fixture does not substitute a mock Boost implementation or download one.

Logs: `targeted-final.log`, `sanitizers.log`, `negative-controls.log` and
`source-manifest.json` in the owned cache above. git diff --check passed.
Development history included compile-only fixture setup failures (initially
missing system Boost headers and reduced-host declarations) before using the
cached real headers; targeted runs then passed as the source cases were added.
No full source suite was started, interrupted, or represented as passing for
this component; no final targeted run was interrupted. Earlier snapshots passed
ASan/UBSan and negative controls too; the final logs were regenerated after the
last source/fixture change.

## Parent validation and measurements owed

Parent review and the combined source/library gate remain owed, including any
effects of ongoing primary helper/UI changes. A full viewer compile was not
authorized or performed. Owner grid checks should cover AIS item/category moves
and permissions on Agni/OpenSim, RLV offered-folder completion ordering, AO
partial/error responses and inventory-refresh recovery, unavailable-capability
refusal, disconnect/relogin generations, and attachment partial batches.

The checks prove selected source controller behavior against their stated
boundary contract; they do not prove the production service, wire delivery,
full UI lifetimes, third-party callback capture sizes, or durable outcomes.
No latency, throughput, CPU improvement, server-hold-time, RSS, allocation-count,
or in-world baseline measurement was made or claimed. All such measurements
remain owner owed. This component does not retire the still-used legacy
machinery or mark networking epic #1724 complete.
