# Inventory private helper actions — Sol/high

Assignment unchanged. No subagents or model switch. The source component is
finished and frozen; parent reports both source picks integrated at `9a56`.
This is not networking epic completion or a combined viewer acceptance claim.

## Ordered picks and ownership

1. **b718d09448978ef06280797d75c89a6273e523db** — bounded helper source intents,
   typed consumer seams, creation/menu/Lua ownership, canonical native fixture.
2. **f66e4bb11d57ab1fcca8c64cd5df40fa41856fdf** — mandatory follow-up: wearable
   callback graph forwarding, verified calling-card quota fences, session fences,
   real queue Job/declaration extraction and expanded fixture cases.

Do not integrate the first pick alone. No further local production follow-up is
pending. This report is committed separately after the tested source head.

Owned tree:
`/home/bryan/Documents/git/slipstream/agents/worktrees/net-1734-inventory-actions`.
Branch: `net/1734-inventory-actions`.
Initially created at **27255c2176cb4a1f2d38cedf0f79c0f96d9fe735**, then rebased
before publication onto primary **5fabadc034bd9c47bf04497e8ca76dd4312d6faa** to
consume the published typed wearable declaration. No primary WIP was copied.

That dependency base contains the parent import `691ae1d68b` of Dewey's typed
creation work `c7abd20f7905b89455b2528e37182a0ad5c77a42`. Parent must also retain
Dewey's mandatory wearable follow-up
`5b3d475861fc99b594188f43c897de8bf4c3f4c3` or its parent equivalent. It is not an
additional commit from this component and must not be duplicated if integrated.

Only these source/check paths changed in the two own source commits:

- `indra/newview/llviewerinventory.cpp`, assigned private helper/UI hunks only.
- `indra/newview/llviewerinventory.h`, narrow consumer declaration seams only.
- `scripts/check/checks/inventory_action_admission.py`.
- `scripts/check/inventory_action_admission_fixture.cpp.in`.

The report path is `agents/codex_net_1734_inventory_actions_report.md`, also
published in the shared root agents directory. No backend/public producer,
purge source, read/fetch, BGP/model-intent field, other owner's tree, or existing
canonical check was edited. Carver confirmed the header and dead-class seams
were disjoint; his purge producer and dead-class removal remain intact.

## Source behavior

Default permissions are prepared on an item copy. Live item permissions change
only after updateServer returns Accepted. Refusal reports local backpressure and
leaves the original item unchanged; it does not manufacture a completion.

The old remove/link loops now reserve their entire bounded UUID intent before
the first write through the existing LLUploadQueue. The root owns its cursor,
callback graph lease and real-child receipt bookkeeping. Each visit submits at
most four children. A refused child retains the exact cursor; an Accepted child
advances once. The existing queue supplies bounded wake scheduling and its
allocation-deferral pause. No new timer, overflow queue, setting, or automatic
retry of a server/outcome-unknown write was added.

Real child callbacks are once-gated and may run synchronously, reenter, throw
bad_alloc, cancel the unsubmitted suffix, or invalidate a UI source. Callback
allocation failure is logged without replaying a write or callback. The root
holds its original callback graph and quota until real child receipts drain.
Unexpected exceptions from a submitted producer escape to the queue's uncertain
pause; they are not relabeled as proved local non-submission.

Folder-link removal and regeneration build bounded snapshots before admission,
preserving the original EXCLUDE_TRASH and keep-outfit-links rules. Missing item
state refuses/preserves the current child instead of silently skipping a suffix.
Regeneration updates a copied item and only publishes its asset/mask changes
after Accepted. Its existing bool now describes admission of the whole intent,
not a promise of server success. The existing caveat that the simulator may not
permit the requested asset change remains; no fallback path was deleted.

Calling-card creation uses a bounded source with the same avatar, parent and
callback. Name lookup is a cache read whose misses retain the source; it does
not enqueue an unbounded name-callback registry. A real callback drains the
calling-card root only when its non-null ID resolves to an actual model item
whose creator matches the requested avatar and whose getType() is CALLINGCARD.
Null, missing-row, wrong-creator and wrong-type receipts retain the root's
outstanding credit/bytes as an unknown fence. The actual receipt is forwarded
once so the friend-card owner can independently validate its provisional marker.
Unknown originals are never automatically recreated. Conservative root credits
can outlive later model reconciliation until teardown; this intentionally
exhausts bounded capacity instead of permitting unbounded unresolved markers.

New inventory-item creation reserves its root before the original create. Menu
autorename/selection state changes only from a real positive creation callback,
using weak panel handles. Local refusal leaves callback/UI sources intact;
synchronous completion may delete the panel without a later raw dereference.
Custom default-script copying is preserved and uses the same bounded source.
Settings creation preserves its existing domain adapter and forwards graph
bytes; wearable creation consumes Dewey's typed tryCreateWearable directly.

The Lua template follow-up was explicitly added to the assigned scope. A new
script's creation root pre-reserves a 64 KiB template source lease. Once the real
item ID is known, deterministic template preparation and the typed upload
enqueue retain that ID and the same info/URL across proved local refusal. The
create cursor is already consumed; retries cannot create another script.
Accepted upload transfers its exact info to the upload queue and permanently
finishes this phase. Payload preparation OOM retains the confirmed item ID for
later bounded preparation. Original Lua simulator-feature/capability gates are
preserved. The public compatibility callback for an already-created item queues
an existing-ID template action; root refusal gives explicit backpressure and
leaves that existing model item intact, without creating a replacement.

Source roots and Lua state capture account/session identity. A different login
refuses further old-source writes; late callbacks cannot start a Lua follow-up
or call a new-session UI source. This is a session fence, not a claim to have
measured all capability lifetimes or proved arbitrary viewer UI lifetimes.

## Bounds and consumer API seams

The source plan admits at most 4096 IDs and at most 24 MiB of declared retained
storage. Charges include actual UUID vector capacity, metadata string capacities,
the source object, fixed callback metadata, 4096 bytes per child receipt, any
64 KiB Lua lease, and the caller-declared foreign callback graph bytes. The
existing upload queue additionally bounds root count and aggregate bytes
(56 parent roots/32 MiB parent bytes; 64 total roots/64 MiB total bytes on this
dependency). It retains and pauses refused sources; this component adds no
independent unbounded collection. Snapshot traversal is iterative, with a
65536-node scan bound, cycle refusal, and the same 4096-target admission bound.

Public consumer seams, coordinated directly with Carver/Dewey/Gauss:

```cpp
LLAdmission try_create_inventory_callingcard(
    const LLUUID&, const LLUUID& parent = LLUUID::null,
    const LLPointer<LLInventoryCallback>& cb = {}, size_t retainedCallbackBytes = 0);
LLAdmission try_remove_inventory_items(
    LLInventoryObject::object_list_t&, const LLPointer<LLInventoryCallback>&,
    size_t retainedCallbackBytes = 0);
```

Existing void adapters remain checked domain adapters. The object-list removal
adapter also accepts the optional byte declaration. The UUID menu overload now
borrows its `const std::function<void(const LLUUID&)>&` and accepts optional
trailing graph bytes; all censused consumers were direct calls. A source graph
is copied only after validating its declared budget. Zero means fixed-ID or
nonowning captures, not a measured allowance for arbitrary owning payloads.
UI-handle/callback wrapper metadata is charged separately. Foreign graph sizes
remain a caller-declared contract, not introspection of std::function or an RSS
claim. Empty/no-op intents do not fabricate operation callbacks.

The friend-card owner is consuming the typed calling-card result so a refused
root can roll back its provisional sent marker without a synthetic callback;
no friend-card source was edited here. The appearance owner has the typed
whole-removal result and byte lease seam. Current gallery handle-only callbacks
remain valid direct calls. All header source picks and final semantics were sent
directly to primary and the affected owners, before this report was formatted.

## Exact verification

Final tested source head: **f66e4bb11d57ab1fcca8c64cd5df40fa41856fdf**.

```text
python3 -I -u -X cpu_count=1 scripts/check/run.py \
  --only inventory-action-admission --only inventory-create-admission \
  --only inventory-category-admission --only inventory-purge-producer \
  --only win-macros
5 PASS, 0 WARN, 0 FAIL
```

Every final compile/execution was serial, absolute nice19, CPU47, and owned disk
TMPDIR `/home/bryan/.cache/slipstream-build-tmp/net-1734-inventory-actions`.
Standalone compiles have 60-second limits and executions 15-second limits.
The existing create fixture compiles both legacy UDP and AIS routes; the existing
category and purge fixtures cover their actual unchanged producer bodies.
Fourteen selected frozen producer entry bodies also compared byte-identical
against the dependency base in a read-only scope check. This is not a full
translation-unit or all-overloads compile claim.

The new canonical check compiles selected production helper bodies, both complete
private controller blocks, the actual LLAdmission header, actual Boost callback
class, real queue Job declaration, actual changed consumer prototypes and typed
wearable declaration. The model, service admission, resource-upload info,
name cache, UI handles, timers/queue driver and wire effects are inert reduced
host boundaries. Real Boost function headers come from the existing cached
`net-1731/boost/include` directory (override `--opt boost_include=DIR`); missing
headers fail instead of substituting a mock Boost implementation.

Coverage includes root refusal before any original write; per-child Busy and
template preparation allocation-status retention; sync/duplicate callback ownership; retained graph
lifetime and byte-charge deltas; four-child quantum; explicit suffix cancellation;
snapshot and selection caps/cycles/Trash filtering; accepted-only permissions and
regeneration mutation; name-cache wait; all four unknown calling-card quota
fences; panel deletion during completion; default-script copy; settings/wearable
refusal without autorename; foreign callback-copy bad_alloc; Lua same-ID/info
retry, deterministic preparation OOM, no create replay while awaiting receipt,
feature gates, and session changes/late receipts without follow-up writes.

Final generated native fixture also passed ASan+UBSan, exit0 with no diagnostics.
Five temporary negative controls each compiled and failed at the intended runtime
assertion with exit -6: publish refused permissions; skip a refused child cursor;
discard refused Lua info; release an invalid calling-card credit; omit foreign
callback graph bytes from the root charge. Only owned cache copies were mutated.

Receipt files in that cache: `targeted-final.log`, `targeted-checkpoint.log`,
`sanitizers.log`, `negative-controls.log`, `source-manifest.json`. The manifest
records the exact four source/check hashes, generated fixture hash, tested SHA,
absolute priority and CPU affinity. git diff --check passed.

Development history: reduced-host setup needed an intrusive upcast assignment
and a warning cleanup; the selected-function extractor needed to skip default
argument braces; an expanded unknown-card test initially reset its fixture
before delivering that test's callback. These development failures were fixed
before the exact-head receipt. No final targeted run was interrupted.
No full source suite, viewer/library build, GPU/viewer run, server write, remote
ticket update, push or tag was performed by this component.

## Parent integration and limits

Parent reports source integration at `9a56` and is handling strict shared body
scanner compatibility: this check's selected_function passes an empty marker
after the parameter list. Parent supplied explicit first-brace handling and a
regression test for its newer scanner; that shared-helper change is parent-owned
and was not duplicated here. The local receipt above uses the shared helper
from the stated dependency base. Parent's combined/native/full gate and rerun
with its newer scanner remain the integration authority.

Owner validation remains owed for live/default-script creation, calling-card
model receipts and bounded unknown-credit exhaustion, normal and interrupted
batch completion, session teardown, Lua simulator/capability variation, callback
payload declarations at migrated consumers, and parent wearable follow-ups.
No latency, CPU gain, server hold time, allocation count, process RSS, grid
success rate or in-world baseline measurement was made or claimed. A native
selected-body proof is not a full viewer compile or proof of every foreign
callback/UI lifetime. Private audit section 6 was not opened or reproduced.
