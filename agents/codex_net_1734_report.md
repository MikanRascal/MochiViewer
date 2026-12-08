# Assigned inventory-functions completion — source/focused freeze

Own branch `net/1734-functions` in the original owned net-1734 tree, based on immutable primary `ac6ef230eb4ee2009f379f25e204b0642b6e9bf7`. Previous own work remains on `net/1734` at `2d76d5072ab0f95e7ea9c30debf2d222c918b807` (production dc2ee467073ad308c221917aed63840c1688a3c2). This followup changes only the assigned rename_category, favorite_send, move_items_to_new_subfolder, validator family/supporting class and canonical fixture. Gauss copy helpers and Huygens MarketplaceSource are untouched.

Ordered picks: header seam `80019251688058369e3ab673d1cbb39650a5889a`, this actual implementation commit (exact SHA in handoff), then Huygens post-ACK normalization consumer `a042e000e4fca97336f53fb3d03b80b2b68c8745`. Parent already imported a5dc603ac150aa1059f8ca36a90ea608fb72cd68 +27b7aa145bdf4eed6007966bf8f4afb2e9cb1299. Required actual LLUploadQueue::Job typed mAfter/retainedBytes/source quotas and public typed inventory primitives are in this primary base. Header-only800 is NOT an implementation-ready claim by itself.

Behavior: existing bounded LLUploadQueue source roots own field-update body/callback, selected IDs/name and generated-folder receipts, or an entire bounded marketplace repair plan. No additional pending operation queue/history is created. Local Busy/AllocationDeferred preserves the same callback/cursor/generated IDs. Accepted child prefixes never rewind. Rename/favorite publish through existing AIS response/model paths; callback values are forwarded once unchanged. UPDATEITEM can return null on both success/failure, so only observed target model fields satisfy completion; ambiguous outcomes retain source without write replay. Rename keeps source-compatible old calls with optional trailing retainedCallbackBytes=0; zero is for fixed-ID/nonowning captures, all current owned-base callers pass no callback. Heavy callback graphs must declare their retained bytes.

Subfolder/repair move wire messages remain reliable legacy MoveInventoryItem/Folder; item restamp policy is preserved (subfolder false, marketplace item true). Fixed64 opaque-cookie slots, monotone saturating tokens and weak move ownership avoid raw Entry/stack cookies. Only a native ACK permits one optimistic cache parent publication. Nonpositive/throwing post-entry send, timeout, negative receipt or session change holds source and cannot authorize replay. Late positive folder IDs/ACK delivery remain recorded without automatic resumption. ACK is NOT semantic server success, empty-folder proof or deletion authority.

Validator public tryValidateMarketplaceListings signature is800 verbatim. Accepted means bounded source ownership, not completion. Direct typed category-create children and native moves make progress without third-level source jobs. Normal listing/version/stock wrapping, mixed stock grouping and stock-child reparenting remain supported. Before any repair write the full plan is bounded to4096 identities/tasks, depth64 and16MiB actual task/vector/string capacity plus declared callback graph/known weak-wrapper metadata. Root active identities use64 weak slots, refusing overlapping repairs before writes; they are not a second owner/overflow queue. Actual existing upload table quotas remain64 total/56 parents,64MiB total/32MiB parent; no new settings. Three local allocation refusals pause via the existing source policy.

Replaced the validator's unbounded mValidationQueue/recursive callback fanout with that source plan and retained child receipts. Final audit remains read-only with a4096 total object/depth budget. Both old local-empty cleanup removals are gone, and consistency refresh disables destructive vendor enforcement. Source folders remain intact; no child deletion substitutes for backpressure. Completion callback fires once after known create receipts/transport ACKs and model audit; failures/unknown never replay accepted work. Existing callback/GUI model lifetime assumptions remain those of the caller; opaque callbacks are borrowed until root acceptance and explicit graph-byte declarations apply.

Focused receipt: nice19, CPU30, serial/disk TMPDIR; `inventory-function-sources`, `inventory-folder-copy-admission`, `win-macros`:3 PASS, exit0. New canonical fixture imports the actual source namespaces, all4 wrappers, validator public class, actual LLUploadQueue Job, real callback base/function classes and read-only audit; model/source-table/transport/UI are inert boundaries, no live write path executed. Cases include100 pre-admission allocation positions, quota/byte/token bounds, same callback across local refusal, positive created-folder prefix across later Busy, synchronous/duplicate/null/late/timeout receipts, zero send after entry, stock wrapping and both stock/child ACKs, overlap refusal, once-only callbacks and ZERO validator category/child deletion. Initial fixture failures were an actually unused audit variable (removed), extraction matching a commented old rename signature (fixed), fixture misleading indentation (fixed), and a stock test omitting its child's required second ACK/faking a fixed depth (fixture corrected). Log `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-functions-targeted.log`.

No project/library/viewer builds, full-source repeat, live network writes, push/tag or other-tree modifications. Parent owns final combined full-source/native gate; Huygens owns the actual root-normalization compatibility join. Runtime vendor/favorite/subfolder behavior, opaque callback lifetimes, frame/allocator/traffic measurements remain owed. Unknown roots may consume bounded source capacity until review/session shutdown rather than risk duplicate writes. This is a concrete implementation component; whole #1734/epic completion still depends on primary combined gate.

## Earlier model/background component receipt

# Own source freeze receipt — pending combined integration, NOT whole-task READY

Exact latest own production SHA: `dc2ee467073ad308c221917aed63840c1688a3c2`. Local branch `net/1734`; source worktree clean at freeze. Parent pick components individually, never a range containing old WIP/superseded core:

1. Purge preflight producer `6b884edae04afa8437536fccc71187c82619b14e` (requires Russell09e2/b777; parent integrated).
2. Consolidated background/model-read recovery `b4509c643a205529438e9cfa49035f51c21c8900`, branch `net/1734-read-component` (parent integrated); NOT old044 or its c695 delta.
3. Model caller retention/conservative consolidation `dc2ee467073ad308c221917aed63840c1688a3c2` (after1+2).

Earlier uncertain coprocedure worker component `cf9ccbe2ab55d443db5ee24802ffc35cba3d715e` and graph-charge/public producer components retain their separate previously published prerequisites/receipts. Parent's HTTP lifetime HWM512/class supersedes own23b397168d; do not pick old1024/class code/logs. No current core/transport edits. Helpers own released families; Gauss unknown-item observer consumes new requestItemFetch API. No further owned implementation is being hidden as plan-only READY.

Latest component production paths: `indra/newview/llinventorymodel.cpp`, `.h`, and deletion of unused LLRemoveCategoryOnDestroy from `llviewerinventory.cpp`. BGF component additionally owns backgroundfetch.cpp/.h and model read fields in viewerinventory.h. Canonical checks and owned lexical census/report accompany these commits. Precise changed paths are in each commit.

Targeted receipts: three read checks PASS (`net-1734-read-recovery-targeted.log`); four model/category/create/purge checks PASS (`net-1734-model-targeted.log`), all nice19 CPU30 serial/disk TMPDIR. Those are source production-body fixtures with inert transport/model boundaries; no live write path executed. No full viewer compilation/runtime claimed. Historical222checks=221PASS+1baselineWARN at764f2a1 applies only that old snapshot; earlier interrupted143 is not coverage; parent189/190 baseline is not changed-tree coverage. Primary explicitly owns the sole final combined full-source and real native library gate; its final receipt is still owed for delivery. No viewer binary/object/GPU run or forbidden host access.

Material remaining risks/measurements: model read metadata32B/item48B/category scales with existing inventory; runtime traversal/callback/session behavior and retained allocator/frame/traffic measurements owed. Three OOM refusals pause source; writes remain held. Accepted uncertain writes cannot replay and may occupy existing bounded worker/source capacity until reconciliation/shutdown. Consolidation now leaves source folders in Trash rather than risking deletion ahead of UDP move receipts. Combined delegated nodiscard migrations/unknown-ID observer and final primary checks are outstanding; no complete epic/task label or relay READY emitted.

## Final own model source component — targeted PASS; combined joins pending

Follows completed independent BGF component `b4509c643a205529438e9cfa49035f51c21c8900` and purge producer `6b884edae04afa8437536fccc71187c82619b14e`. Own model.cpp/.h source changes plus deletion of an uninstantiated private destructor-write class from viewerinventory.cpp; exact component SHA is in handoff. No changes to released Russell private helpers, Dewey appearance/wearables, Gauss observer/bridge, or parent core HWM.

System-category creation keeps readiness and original root/type intent in58 fixed model slots. Busy/Unavailable/pre-send allocation refusal does not decrement readiness or falsely complete; idle services one slot per call. At3 allocation refusals it pauses, retaining the source until explicit ensure resumes or positive model category observation satisfies it. Accepted creation remains Live/Uncertain and is never reissued. Positive known category observation can reconcile readiness without asserting which uncertain mutation committed. Duplicate/old-root callbacks cannot decrement twice.

Confirmed Empty Folder uses58 fixed source slots, retaining the confirmed folder UUID across pre-send Busy/OOM; idle attempts only never-submitted Pending states. Accepted Live/Uncertain never auto-replays; callback destruction is inert. Unknown result remains held; a new explicit action is allowed after positive empty-model observation, and otherwise the UI reports pending/uncertainty. Fixed source storage<=116*24=2784 bytes (native assertions use actual folder enum58 and16-byte UUID); callback graphs capture only nonowning model/type and fixed IDs, with no payload/list spool. Raw model lifetime assumptions remain unchanged. Numeric rate-limited admission logs; no names/cap/error bodies.

Consolidation safety change: existing UDP move requests and local empty state do NOT prove server moves/emptiness. Removed its subsequent HTTP category delete entirely. Source folders remain in Trash and one notice asks the user to verify destination contents before deleting them. No child-item deletion was substituted. `rg` finds no active consolidateForType callers in this owned tree; this remains safe if invoked. Actual full consolidation-body fixture delivers NO move receipts, confirms optimistic local moves, original source still in Trash, one notice and ZERO HTTP category/purge requests. The uninstantiated LLRemoveCategoryOnDestroy class (only definition/ctor/dtor in source) was removed because it performed a mutation from destruction with ignored admission; no active runtime path/public API removed.

Targeted4 PASS nice19 CPU30 serial: inventory-model-admission (actual methods+production enum+actual callback class), inventory-category-admission (AIS+legacy), inventory-create-admission (legacy+AIS, now also nonpositive send result AFTER accepted offer stays Accepted/held, no replay), inventory-purge-producer. Log `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-model-targeted.log`. Initial expanded model fixture lacked its inert instance reference and had an unused alias/helper; corrected before PASS. No viewer build/full-source claim; parent combined gate required. Runtime UX/session/memory timing measurements remain owed.

Lexical nodiscard census refreshed for THIS OLD owned snapshot only: own model four formerly ignored calls are consumed/replaced; remaining viewerinventory ignored calls are the explicitly released Russell helpers, appearance/wearables belong Dewey. This is not a claim that stale delegated files compile or that combined viewer calls are all migrated; exact totals are in agents/net_1734/admission_call_census.json. No blanket void discards.

Whole1734 remains pending integration of delegated callers and parent final native/full-stage gate; completed own components are published independently.

## Background read recovery component — targeted PASS; broader task pending

Independent completed component branch `net/1734-read-component` consolidates the old `04431794c5` WIP and final read fixes relative to `58e1aabebfbfe232d6da768e951650d0e7df8bf3`. Pick that component commit, NOT the old WIP or the final delta alone. Requires existing typed AIS/core admission and forced-read8c/dda prerequisites already in the parent. Four production paths: backgroundfetch.cpp/.h, viewerinventory.h model read fields, inventorymodel.cpp idle driver/numeric HTTP refusal log. Existing public special-read and force-resync signatures remain stable.

Added `LLAdmission requestItemFetch(const LLUUID&, bool forced=false)`: known IDs Accepted into bounded source queue OR existing model dirty intent; unknown IDs only Accepted into the bounded original queue. Unknown queue-full/OOM returns Busy/AllocationDeferred with no hidden ID list; caller retains its original source/cursor. Gauss owns the observer unknown-ID consumer and is coordinating it directly. Legacy void schedule adapter checks/logs refusal; known-model callers rederive from model intent.

Bounds: folder/item queues2048 each, force markers2048, actual expected IDs2048, AIS gates128 each with40 fixed slots, legacy12 live requests with10 rows/batch, AIS subset40 selected rows and256 visits/2ms scan per call. A blocked older folder rotates within initial queue count; unrelated folders progress. Read source queue entries carry fixed UUID/metadata only, no request body/history overflow cache. Coalescer temporary parent table and sorted UUID list are bounded by original2048 item nodes; original nodes remain in that same queue until definite response coverage. Forced/new generations survive older responses; failures become single-read intent in place. Gate counts/IDs/fetching release exactly once; accepted abandonment rederives model intent and preserves existing read failure-wakeup semantics. Refusal invokes no callback. Shutdown/expired owner invokes none.

Model retention costs at most32 bytes/item and48 bytes/category (compile assertions), including constant-memory traversal cursors. These scale with existing model objects, not pending operation count; this is an explicit model memory cost, not a claim of a universal total inventory memory cap. Recovery walks at most256 steps/2ms per service call, restarts safely after structure changes, and does not retain a stack/history. Queue/driver/assembly/abandoned read allocation failures pause after3 attempts; explicit source action resumes. No inventory version/local delete/write replay introduced. Read diagnostics omit raw response/cap/name/error data and include fixed queue high-water counters.

Actual production header/helpers/PendingRead/coalescer/AIS subset dispatch/legacy batch assembly+submit/background exception wrapper native fixture PASS including80 allocation positions; queue-full known dirty recovery, unknown-ID refusal, owner epoch, wide recursion, coalescer inline/duplicate/abandonment/new-generation response, legacy local refusal and held older read, cap/batch/retry limits. Existing `inventory-read-ownership` and `inventory-resync-admission` PASS. All nice19 CPU30 serial, disk TMPDIR. Log `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-read-recovery-targeted.log`. Initial expanded fixture host used shared_ptr implicit conversion unlike actual LLPointer and then lacked callback bodies; corrected to actual `.get()` and imported actual callbacks before PASS. No viewer object/binary build or combined full-source claim. Parent final combined native/full gate remains required. Runtime traversal/allocator overhead, frame timing and traffic/reconciliation measurements remain owed. A post-failure snapshot is eventual reconciliation, never proof of uncertain server mutation commit.

Remaining own model four ignored callers and delegated observer/private-helper joins are pending. Parent owns per-class HTTP HWM512/class; no own core changes.

## Purge producer component — completed; broader task pending

Source component follows `cf9ccbe2ab55d443db5ee24802ffc35cba3d715e`; exact producer SHA is in the coordinator handoff. Pick independently, not the background-read WIP commit `04431794c5`.

Changed `indra/newview/llviewerinventory.cpp` original remove-category/purge-descendants helpers to reserve Russell's bounded fallback job/callback credit BEFORE either callback factory and original AIS mutation. Both original success and failure owners hold the same token. Local refusal releases it without callback/local clipboard advancement. Only definite too-many activates; uncertain errors do not replay. Closed/stale activation settles the existing null-id failure convention. No purge-controller files changed.

Required prerequisite: Russell `09e2d8cb74301d623e00fe84caf6c4cf86ff5391` reservation header/implementation (parent immutable equivalent `b777614da8`), after `0a806bb0752f7d8a749288e3b2bbe09a5160007e` + `08a6a06e1890e9a8b1301f68e9208236dc72bc40`. Own old purge header alone does not contain this new API; parent already integrated the prerequisites.

Targeted actual full producer-body fixture `inventory-purge-producer` PASS, nice19 CPU30 serial; inert reservation/model/transport boundaries. Covers preflight Busy/OOM/Closed/TooLarge, both callback-factory allocation faults, zero original submission/local commit on refusal, token lifetime across success/uncertain failure, definite-too-many transfer and Closed activation. Log `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-purge-producer.log`. Controller duplicate activation/shutdown proof remains Russell's actual controller fixture. Viewer compilation/runtime/memory latency measurements remain owed; this is a prerequisite component, not whole #1734 READY. Parent owns final combined native/full-source gate.

# Uncertain admitted coprocedure retention component

Changed private llcoproceduremanager.cpp worker/Quota/close status listener plus
canonical coprocedure-admission+pool-policy fixtures and real Boost wait fixture.
An exception from an admitted write/LocalControl procedure retains its original
closure/body/callback/byte-count credit in that existing bounded worker frame.
It NEVER reruns the procedure or creates an overflow list. Intrusive fiber
condition wait blocks until independent close/status shutdown notifies it; closed
workers start no later queued mutation. Reads release only rederivable work.
Exception diagnostics are numeric class/count/bytes, no raw what()/exception URL,
fixed3 rate slots<=one/class/5seconds. Status comparison avoids allocating a
string while closing under OOM. Pool constructor/policy parameters and public
admission API unchanged.

Actual worker/quota/source native fixture PASS nice19 CPU30: unknown write
attempted once under heap denial, full quota/callback capture retained while
paused, new admission Busy, independent close wakes it, two queued writes never
execute; rederivable read exception releases credit. Existing actual policy/
startup fixture PASS including100 fault positions. Real configured Boost fiber
wait+notify+join with heap disabled PASS via scripts/check/run_copro_wait_fixture.py
--build-dir agents/net_1734/build-libs; linked CMake-selected matching fiber/context
archives, not reduced scheduling ABI. Real llmessage incremental build exit0,
nice19/-j4. Logs net-1734-worker-hold-targeted.log, worker-real-wait.log and
worker-libs.log under owned net-epic cache. Initial host lacked mutex include and
then duplicate log macros; corrected before PASS. No full-source/viewer claim.

Material limit: an uncertain admitted write remains one occupied worker until
shutdown because repeating it would risk a duplicate mutation. Capacity decreases
and subsequent producers see explicit bounded backpressure; original operation
owners remain retained. Product runtime responsiveness/traffic measurements owed.

Parent now owns per-class lifetime/HWM core (512/class,32 fixed classes),
superseding own older23b397168d1024/class. Do NOT pick older class component or
duplicate its cpp log hook. Released _httpoperation.h pipeline and requestqueue
class-log/counter hunks; no further own core changes. Parent also assigned
appearance.cpp/.h+agentwearables.cpp/.h to Dewey01a21f81 after his container freeze;
NO WIP in those4files. Dewey+Gauss directly received typed batch source contract,
category8cb checkpoint, confirmed-libraryUUID/no recopy and actual attachment
admission dependency. I will not edit those files. Background/model/purge producer
work remains own and unfinished; whole1734 IN PROGRESS, not READY.

---

# Category callback graph declaration component

LLInventoryModel::createNewCategory gains optional trailing size_t
retainedCallbackBytes=0 AFTER thumbnail_id. Both supported AIS and legacy routes
charge the declared graph. AIS additionally charges the separately captured
folder name capacity+1; legacy charges actual URL capacity, body LLSD and graph.
Overflow guarded before addition/capture, TooLarge leaves original callback
untouched. No feature/protocol/public callback behavior change; existing calls
remain compatible through default0. Parent will declare GMDX slots-map strings/
UUID graph capacity. Gauss directly notified to declare bounded folder-copy
receipt ownership rather than assume callback metadata measures its graph.

Actual category producer/completion native fixture PASS nice19 CPU30: legacy and
AIS both retain original source callbacks on Busy/Closed/OOM; exact8192 extra-byte
propagation checked against each route's zero-extra baseline; SIZE_MAX refuses
TooLarge before capture; accepted response publication/retries0 and no uncertain
reissue checks retained. Log net-1734-category-graph.log. Parent owns final full
source/library gate; no viewer objects/run or whole1734 READY claim.

Only model public header/body and canonical category fixture accompany this
component; unrelated model idle recovery hook/background WIP explicitly excluded
from staged production hunks. Previous list correction exact
f8b6ae4083fef802e9143f782760a378f94ab62c. Existing callback create-byte seam exact
58e1aabebfbfe232d6da768e951650d0e7df8bf3. All remaining appearance/read work and
nine newly owned agentwearables callers still underway.

---

# Urgent verified-link container correction

The d9eb5f3b3a helper incorrectly indexed LLInventoryObject::const_object_list_t,
which production defines as std::list. Corrected to iterator+std::advance with
unchanged cursor API. Both canonical link and favorites fixtures now import the
EXACT const_object_list_t typedef from indra/llinventory/llinventory.h, rather
than substituting vector. Pointer/refcount boundaries stay inert; this is a real
container/source compatibility correction, not a viewer-compile claim. Targeted
link/favorites native PASS nice19 CPU30, log net-1734-list-correction.log.
This correction is independently pickable over d9eb; no background WIP header
or helper is part of it. Cursor advancement scans its accepted prefix each call;
existing source selection limits65536 IDs bound that cost, measurement under
large real selections remains owed. Production app/UI runtime not exercised.

Published callback-byte contract exact58e1aabebfbfe232d6da768e951650d0e7df8bf3;
creation seamecbf35bd6bb346a8b70d28315cc6010393bd7d05; per-class lifetime/HWM
23b397168d94649e18bd97140ac7998f44ac79ea. No whole1734 READY.

Lexical call census at this owned branch (NOT combined integration):187 ignored
selected changed-return calls,42 own,29 Gauss,4 known Fermat,2 Franklin,110
parent/other;18 consumed expressions still require semantic review. Artifact
agents/net_1734/admission_call_census.json; regeneration script alongside. These
counts include old delegated source versions and cannot substitute for primary
combined census or real viewer compilation. New parent assignment also grants
llagentwearables.cpp (9 allied calls); no other owner overlaps. Will consume at
source before local commit or retain an exact prefix, preserving raw lifetime
assumptions explicitly rather than pretending to extend them.

Background model-recovery WIP is now restored on own HEAD04431794c5 with pending
uncommitted helper/traversal work. It is incomplete/non-pickable; do not take its
range as source-ready. Actual coalescer/legacy recovery and appearance batch/slam/
move/create/purge producer work remain. Primary owns final combined full gate.

---

# Declared callback-graph bytes correction (supersedes metadata-only byte claim)

Public item/settings/wearable create APIs gain optional trailing
size_t retainedCallbackBytes=0. Zero is only fixed-ID/non-owning callback payload;
4096 metadata is NOT a universal measurement of opaque callback graphs. Known
owning source buffers/graph leases must declare retained capacities+terminator.
Wrappers forward the value unchanged; legacy16MiB callback credit includes it,
and AISAPI::CreateInventory gains the same optional trailing byte declaration
and charges it alongside real LLSD+URL capacities in its existing pool quota.
Subtraction guards reject oversized declarations before addition/capture. Existing
calls remain source-compatible through default0; heavy callers MUST be migrated
by their owners. Caller-provided declarations are a contract, not introspection
or proof of arbitrary callback heap/RSS. Model's separately captured category
name now adds capacity+1 to AIS callback charge without changing model signature.
Known own wear callbacks retain fixed IDs/booleans/tracking text; favorites folder
callback has no capture, source UUID vector is separately bounded. Other opaque
inner callbacks remain an explicit audit obligation, not silently sizeof-bounded.

Actual production-method fixtures PASS nice19 CPU30 with configured REAL Boost:
item/settings/wearable legacy+AIS both builds, declared8MiB live string graph
accepts once/second refuses Busy while original graph survives, SIZE_MAX AIS
refusal, exact extra-byte forwarding, default callers, all16 AIS public methods,
category AIS/legacy. Log net-1734-callback-bytes-targeted.log. Early fixture
prototype extraction shadowed its source offset, then missing new header default
and cstdint were corrected before PASS; no production/full-stage receipt claimed
for those failed fixture attempts. Primary final combined full source/libs gate
remains owed, no repeated whole stage run here.

Unfinished background recovery wiring is preserved in own branch
net/1734-read-recovery-wip atc4d1881643, NOT a component to pick/validate/READY.
Current net/1734 contains only completed component checkpoints plus this narrow
callback declaration fix. Must resume the preserved wiring and complete helpers,
coalescer/model recovery, appearance slam/move/copy/create callers and own upload
source. Whole #1734 IN PROGRESS, not READY.

---

# Item/settings/wearable public create seam

All three create_inventory_item/create_inventory_settings/create_inventory_wearable
now return LLAdmission, callback borrowed as const LLPointer<LLInventoryCallback>&.
Wrappers return the primitive result exactly; no inferred acceptance from void.
Compile-time USE_AIS_FOR_NC route returns actual AIS result. Legacy wire protocol,
field values, subtype/transaction/permissions and special-name localization remain.
Legacy callback owners have independent256 lifetime count/16MiB name-capacity+
metadata admission, held through unanswered callbacks until delivery/teardown.
Refusal/packet assembly allocation failure has no callback/model publication;
registry preparation rolls back. Entering reliable send is an uncertain boundary:
exception is reported as retained/accepted, never retryable non-admission or
replayed. Existing transport owns reliable-wire behavior; this does not claim a
new bound on its separate UDP retransmission storage. Pre-admission create ledger
wrapper removed. No unsupported replacement for a supported legacy route.

Changed llviewerinventory.cpp/.h + canonical inventory-create-admission fixture.
Actual3 producer methods PASS in BOTH legacy and USE_AIS_FOR_NC native builds,
nice19 CPU30:40 allocation positions/route, source callback unchanged on refusal,
wire/name mapping,256 lifetime cap+one-credit recovery, duplicate completion,
Closed/no-region, uncertain send single entry, exact typed wrapper statuses.
Copy/link fixtures also PASS. One legacy-host unused gAgentID warning corrected
before PASS. No viewer build/live write, primary final combined gate owed.

Fermat owns settings/environment source receipt: initial creation result must be
checked, confirmed created UUID retained through subsequent upload Busy, never
recreate accepted initial item. Other direct create sources (~33 lexical sites)
still require explicit consumption in their assigned caller/UI groups. Master
appearance/model/background and own upload callback are unfinished. Whole #1734
remains IN PROGRESS, not READY.

---

# Wear-category source admission component

Changed llappearancemgr.cpp/.h + canonical appearance-wear-admission fixture.
The existing manager holds one category UUID/copy/append intent and original
callback on Busy. Deferred tracking wrapper does not start/stop phases before
acceptance. Loading/phase decorations start only after AIS library-copy or
background outfit-read acceptance; UI allocation after acceptance cannot turn
that command into a retry. Three local allocation deferrals pause the same
source; an explicit same-source action resumes. Concurrent different source is
visibly Busy, preserving its UI selection. Legacy category-fetch path remains.
Callback construction and model-target revalidation precede admission; source
ownership clears only after acceptance. Cleanup releases unadmitted callbacks
without false tracking completion. No public appearance signature changed.

Actual-source producer/retention/callback fixture PASS with callable host AND
configured REAL Boost via --opt boost_include=agents/net_1734/build-libs/packages/include,
nice19 CPU30. Busy20 iterations same callback/no phases; copy accepted, null
uncertain result no reissue;3 OOM pause; phase OOM after acceptance no duplicate;
AIS outfit-read/legacy category-read completion; construction fault sweep.
First native compile lacked default-system Boost include; canonical host remains
standalone and explicit configured-Boost run passes. No viewer build/run claimed.

Remaining must-fix appearance paths include COF slam retention/destructor callback
arming, moveWearable pair pre-admission mutations, category-create callbacks and
legacy batch-copy cursor; background coalescer/model overflow recovery remains.
Whole #1734 IN PROGRESS, not READY. Primary owns final combined full source gate.

---

# Favorites consumer now migrated to verified-link cursor

Changed slwearablefavorites.cpp/.h plus canonical favorites admission fixture.
One source-owned current selection<=65536 UUIDs (1MiB stored IDs), cursor and mode
(Add/Remove); no overflow closures/history. One model snapshot removes already
satisfied Add intents, and each tick admits one<=100 link batch. Remove revalidates
link type/confinement, advances only accepted deletions, never changes model on
Busy. New concurrent action is explicitly Busy; selection remains at its UI.
Current source can resume allocation/Busy pauses without replaying accepted prefix.
Folder creation has fixed16 callback slots, one existing paced poll, bounded OOM
attempts and retained stage. Accepted create waits for its result, never reissues.
A null accepted-create result blocks automatic/retry-action create; only a
positively observed favorites folder can resume that uncertain source. This may
leave a source paused for the session if no positive folder appears; explicit UI
status is shown. No absence snapshot is treated as proof of non-commit.
Source cardinality and existing-folder snapshot limit65536 refuse visibly, not
silently drop. Opaque external callback capture graphs are not byte-measurable;
the actual sole ensureFolder caller captures no payload. Source IDs, batch vectors
and callback slots have explicit bounds. Model collection remains a transient
existing traversal, not a retained operation queue.

Native actual source controller fixture PASS nice19 CPU30:16 callback cap,
registration OOM, Busy and3-OOM hold, parent-before-folder, accepted create no
reissue across polls/uncertain result/retry action,50/50/20 link cursor with Busy
at50, Closed pause/resume, delete cursor with OOM at1 and no accepted-prefix
replay, oversized/registration refusal. Link/copy fixtures also PASS on this
snapshot. No viewer objects/build/run, no live mutations. Initial fixture compile
failed misleading-indentation warnings; fixed before PASS. Primary-owned final
combined full source/library gate remains owed, whole #1734 IN PROGRESS.

---

# Verified-link cursor API component (upstream migration required)

LLAdmission link_inventory_array_verified(category, const objects&, const
LLPointer<LLInventoryCallback>& callback, size_t& cursor) submits exactly one
configured batch<=100, advances only Accepted prefix. Busy/Closed/OOM preserve
cursor and source callback. Refused verifier destructor emits no callback/alert.
Accepted missing-link failures are delivered before best-effort diagnostics;
destructor cannot throw. Pre-admission create-ledger wrapper removed from actual
link producer. Invalid source entry is typed Unsupported, no callback.

Actual-source canonical inventory-link-admission native PASS: refusal ownership,
allocation sweep,120 objects across50/50/20 chunks, Busy at cursor50 preserves
accepted prefix, accepted missing49 links produce49 failure callbacks once, no
refusal alert. Source/transport boundary is inert. Category/copy checks already
passed. New public4th cursor arg must be consumed by Gauss inventoryfunctions
folder-copy state and own favorites source; those TWO callsites are not yet
migrated at this checkpoint, so no whole-tree compile/READY claim. This component
is intentionally published early for parallel caller migration. Whole #1734
still IN PROGRESS. No delegated file edited.

---

# Copy source admission contract component (caller migration still open)

copy_inventory_item now returns LLAdmission and borrows
const LLPointer<LLInventoryCallback>&. Source must retain original intent/cursor
on refusal. Count256 and16MiB retained name-capacity+fixed metadata quota spans
queued and registry-held callbacks, including timed-out callbacks after burst
reporting/teardown. Opaque callback graphs are shared source owners, not measured
heap/RSS. No pre-admission create ledger or callback wrapper. Registration,
source-index, queue and idle-allocation failures roll back without firing.
Assembly OOM retains all unsent work,3 paced attempts then explicit pause;
LLInventoryCopyPacer::resume resumes those same held jobs, never duplicates them.
Existing opt-in multiblock behavior preserved. Once reliable send is entered,
unknown outcome remains terminal-owned and is never replayed. Timeout uses
allocation-free map-node transfer; original callback/credit survives. Callback
manager detaches before dispatch, preventing reentrant/duplicate completion.
Aggregate status logs remove item/folder identifiers from modified pacer paths.

Changed llviewerinventory.cpp/.h + canonical inventory-copy-admission fixture.
Actual-source CPU native PASS (nice19 CPU30): allocation sweep, idle-registration
rollback,256 cap, byte refusal, assembly OOM retains original queue/callbacks,
three-attempt pause/resume, timeout retains quota, late/reentrant/duplicate reply,
shutdown ownership/recovery. Category admission fixture also PASS. Message/UI
boundaries are inert; no UDP/HTTP writes executed, no viewer compile claimed.
Remaining own copy caller create-new-script and external source callers still
must consume typed result. Gauss owns inventoryfunctions+bridge/observer migration.
Primary confirmed independent real llcommon+llcorehttp+llmessage build and real
LLSD native PASS at5ef0cb50e3, log net-integrate2-native-llsd.log.
Whole #1734 remains IN PROGRESS, not READY; master appearance/background/link/
upload caller work remains. Per-class independent component23b397168d already
built/tested and published; no queue/wake/service overlap.

---

# Independent per-policy lifetime count component

HttpOperation fixed32 class counters now reserve at initial admission and hold
through ingress/swapped/ready/retry/active/reply/consumer ownership. Each class
has1024 credits, independently of4096 global data credits. Invalid classes refuse;
duplicate/rejected enqueue rolls back; control64/shutdown1 stay independent.
High-water/refusal counters are fixed atomics, numeric class/status/used/limit
logs at most once/5seconds/class, logger exceptions swallowed after admission.
This bounds operation counts, NOT a separate per-class payload byte quota; body/
header retained storage still uses the existing global byte credit contract.

Changed _httpoperation.h/.cpp plus existing allocation/service native fixture
hosts. No queue/service/transport/wake changes. Real llcorehttp incremental build
exit0 nice19/-j4, log net-1734-class-libs.log. Native actual methods PASS:
http-allocation (class isolation/last-consumer recovery/global distributed cap),
http-service-allocation (startup/pop/uncertain write/control full-queue shutdown),
http-byte-admission and http-facade-admission. Final combined source stage is
primary-owned; no whole-task READY. Earlier two fixture compile failures were
missing inert boundary U64/class constant declarations, corrected before PASS.

---

# Legacy folder creation correction (supersedes c68 route removal)

Public LLAdmission/borrowed callback signature remains stable for Gauss.
CreateInventoryCategory capability behavior is restored using the existing AIS
bounded coprocedure pool, WorkClass::Write, retained LLSD+URL byte charge, factory
construction after reservation. Request/options are allocated in the factory
before acceptance; options explicitly retries0. No unbounded coroutine launch.
Legacy response publication/accounting and callback behavior are preserved,
including correcting a category already received by bulk update. Raw body/name/
UUID/capability logs removed. Only positive local-not-submitted Busy may retry in
the same retained worker/body/UUID; uncertain/server response never reissues.
Absent BOTH AIS and legacy capability returns Unavailable without callback.

Actual producer+legacy completion fixture PASS, nice19 CPU30: both routes
Busy/Closed/OOM preserve original callback/model,24 allocation positions/route,
legacy accepted response publication, local Busy twice then success, server503
uncertain single submission, malformed response single callback. This does not
claim a viewer compile or completion of other caller paths. Changed model pair
and canonical category fixture/check only. Known remaining OOM/accepted-worker
assembly handling and background/appearance/copy/per-class work remain open.
Model c68 is to be integrated ONLY together with this correction. Whole #1734
remains IN PROGRESS, no READY label.

---

# Current retained-byte component receipt

Actual LLSD query now implemented in llcommon/llsd.h/.cpp and used by
llmessage/lladmissionutil.h. Public query is noexcept, allocation-free, atomic
output on refusal, depth64/node65536 bounded; conservative actual capacities,
shared subtrees overcharged, URI refusal. Payload helper accepts one argument
and fixed32MiB limit, so failed measurement sentinel is always over budget.
Real llcommon archive built exit0 nice19/-j4; native fixture links that archive
and PASS: COW independence, spare string/binary/vector storage, map key storage,
10000 allocation-disabled exact-bound queries, too-small output unchanged,
depth/node/URI rejection. Command: nice19 CPU30 python3 -I
scripts/check/run_llsd_retained_fixture.py --build-dir agents/net_1734/build-libs.
AIS actual16 producer fixture also PASS after replacing only its inert LLSD
measurement boundary. First native run lacked APR runtime path; runner fixes it.
First binary-spare test used move assignment (releases storage), corrected to
const-reference copy assignment to exercise real retained spare capacity.

Model c68 API stable but NOT approved behavior: supported legacy category route
must be restored through bounded Write factory; followup in progress. Gauss
inventoryfunctions ownership released, no WIP. Whole #1734 IN PROGRESS, not READY.

---

# Current #1734 status: IN PROGRESS, not READY

Rebased owned branch onto `31d11428a27fe234b6f8dbb977848e7e8632383b`, preserving
all committed WIP in `net/1734-before-31d` and Claude compile fixes d8c5236de1 /
5b98545de1. Primary owns final combined source/library gate. No new full-stage
receipt is claimed here; historical receipts below apply only to their exact SHAs.

Model creation contract component: `LLAdmission createNewCategory(parent, type,
name, const inventory_func_type& callback, thumbnail)` borrows source ownership.
Busy/Closed/allocation refusal invoke no callback and commit no local category.
Accepted AIS completion preserves existing server-ID/accounting behavior. Legacy
unbounded direct-coroutine creation is explicitly Unsupported. Caller migrations
must consume this result; this component alone does not finish #1734.
Changed paths: llinventorymodel.cpp/.h and canonical inventory_category_admission
check/fixture. Native actual producer fixture PASS (nice19 CPU30): Busy, Closed,
allocation fault sweep, missing capability, unsupported type, preserved callback
lifetime, no pre-admission local update, accepted server-ID completion. LLSD/AIS/
model boundaries are inert fixture substitutes, not a viewer compile claim.

Real configured libraries: llcorehttp + llmessage build exit0, then llcommon
exit0, absolute nice19/-j4, Release, owned agents/net_1734/build-libs. Actual
LLSD private implementation compiled. Configure first failed without ADDRESS_SIZE,
then with system Python lacking llsd; corrected configure uses ADDRESS_SIZE=64 and
existing root .venv Python, optional Doxygen absent warning. Logs owned cache
net-1734-configure.log, net-1734-libs-build.log, net-1734-llcommon-build.log.
A linked real-LLSD semantic fixture and caller/per-class changes remain underway.

Released without uncommitted WIP: inventoryfunctions.cpp/.h to Gauss; mesh to
Fermat; assetstorage/upload/uploadqueue/bulkupload to Franklin; experiencecache
to Euler; chunkedpurge to Russell. Shared core remains frozen to Huygens. Own
remaining model/viewerinventory/appearance/background/LLSD and narrow operation
class credits. Measurement owed: sustained viewer/server traffic and memory
high-water under real load; no viewer/GPU run performed.

---

# #1734 current checkpoint and owner decision

Whole task remains IN PROGRESS, production not READY. Current production-code
checkpoint is `08a6a06e1890e9a8b1301f68e9208236dc72bc40` (net/1734); source/UI
migration and actual retained-byte admission still have the concrete gaps below.
For parent integration the separately frozen HTTP core remains
`e8c9259d9cdf513b6eef3eb45fa8e2bfe5208438`. Its body/header credits remain attached
to storage through response parsing and last ownership; no further HTTP core
file was changed during this caller batch. Independent corrected force component
followup `dda59169ce96d2f37639668b46af65024cd18137` is on8c1 and has no new header
or public AIS ABI prerequisite (details in preceding entry).

FULL SOURCE RECEIPT: exact `764f2a1fd9baa5f4fd92023061287d31b6768530`, immutable
owned child agents/net_1734/caller-check, exit0,222 checks =221 PASS +1 baseline
WARN framegen-local-id (no local application ID),0 FAIL. Command was nice19
python3 -I -u -X cpu_count=1 scripts/check/run.py --stage source, bounded by
1800s, pinned CPU30, owned disk TMPDIR. Child Python and shader compiler nice19
were verified. No full run was interrupted or foreign process stopped in this
batch. Log: /home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-caller-source-full.log.
This receipt covers764f ONLY, not the two later purge commits or all production
requirements. The final broader changed-tree full source stage remains owed.
Earlier exact core216/older205 receipts and historical interrupted143 remain
recorded below; baseline189 is never substituted for changed-tree validation.

Later production commits:
- `0a806bb0752f7d8a749288e3b2bbe09a5160007e`: llchunkedpurge.cpp plus canonical
  checks/chunked_purge_admission.py and chunked_purge_admission_fixture.cpp.in.
  Removes growing per-folder success/refusal/skip histories. Successful subtrees
  must disappear before replanning; global threshold decreases strictly below
  every splittable refusal, with one fixed original-root boundary. A one-folder
  refusal stops visibly because no smaller mutation exists; a changed pre-send
  confinement/copy/protection condition now stops visibly rather than adding a
  skip-history entry. No uncertain request is reissued.
- `08a6a06e1890e9a8b1301f68e9208236dc72bc40`: llaisapi.cpp refusal classifier,
  llchunkedpurge.cpp typed reply state/privacy, and the same two fixture paths.
  Reply bookkeeping retains a Boolean known-refusal classification instead of
  copying untrusted error text. ASCII case-insensitive classifier scans<=4096
  bytes without allocating; oversized text remains a generic failure, never
  permission for fallback/replay. Purge logs use counts/typed state, omitting
  folder names, inventory IDs and raw reasons; existing local UI fields remain.

New actual planner/submit/reply fixture PASS:100000 success completions while heap
allocation is disabled (old actual success-history insertion throws); strict
smaller-size refusal, model absence, Busy preserves source callback/root, three
allocation deferrals pause, duplicate reply preserves first result, uncertain
failure stops, pre-send copy/protection checks. Actual old refusal classifier
also fails heap denial; new classifier passes. Snapshot/model/HTTP are documented
inert boundaries, not live deletion. One transient fixture build lacked its
category alias; one later log edit exposed unused old_threshold under Werror;
both corrected before PASS. This is not proof that remaining purge job/terminal
callback storage is bounded: jobs, callback aggregation, transient snapshots and
pre-reservation before the original mutation still need implementation.

Concrete shared-seam decision requested under the user's rule "Stay within
filescope; request parent sharedseam before overlap": production llcommon/llsd.h
and llsd.cpp are untouched. The128-line unapplied proposal is
agents/net_1734/llsd_retained_capacity_proposal.patch; artifacts/caller census
committed in `aa95370369bfe091e31aca37809432fe70eae2ca` (blank patch-context
spacing then normalized without changing proposed code). API:
`bool LLSD::retainedBytes(size_t limit, size_t& charge) const noexcept`.
It queries private array capacity, string/binary/key capacity, conservative node/
sentinel metadata, depth64/nodes65536, no visited heap, output unchanged on
refusal; sharing overcharges, URI unsupported. Private implementation virtuals
change, public LLSD object layout does not. Standard-library node allowances and
full production LLSD/COW ABI integration need owner validation after assignment.

Proposal git apply --check PASS. Standalone check_llsd_capacity_proposal.py patches
ONLY temporary owned copies and compiles the proposed query/storage methods with
real STL storage and a reduced LLSD ownership/ABI host. PASS: current actual
size-based helper undercharges all four shrunken spare-capacity cases; proposal
refuses them with heap denied, preserves output on failure,10000 exact-bound
queries allocate nothing, depth/node caps. This is proposal coverage, not a
production LLSD test or an implemented quota. A detached serialized-body design
is an alternative within owned message/viewer files, but would require changing
all write factories, metadata retention and the raw-PATCH completion path; it is
a larger protocol/latency change than this narrow shared query. Parent should
assign the two query hunks or choose that alternative. No task READY label is
attached to either proposal.

Current caller census agents/net_1734/current_callers.json:300 lexical references
across68 files, including declarations/definitions/comments; not a compiler-
resolved graph or a completed migration. Two direct old coprocedure signatures
remain in llviewerassetstorage.cpp and llviewerassetupload.cpp, so no viewer
compile is claimed. Required remaining work: all upstream/UI write retention and
stable partial-batch cursors; those two producers and upload/mesh/experience
source bounds; accepted write allocation/terminal failure ownership; bounded
model-derived background recovery/coalescing; bounded purge jobs/callbacks and
original-operation reservation; complete caller fixtures; final full source.
No reliable full-ticket ETA while those contracts remain unresolved. All owned
source work remains authorized; only the additional shared LLSD seam needs an
owner decision. No throughput/latency/RSS/frame/GPU measurement is claimed, and
those owner measurements remain owed. No viewer build/objects/run, live HTTP/
write path, GPU/AMD host, push/tag, Forgejo or external-message action occurred.
Only sanitized audit input was used; private audit material was never staged.

# #1734 latest source checkpoint; incomplete caller migration

Review WIP exact SHA `764f2a1fd9baa5f4fd92023061287d31b6768530` on net/1734.
This is not a production integration release or net-1734 task readiness.
The two existing three-argument producer sites in llviewerassetstorage.cpp and
llviewerassetupload.cpp are still unmigrated, so this broad source checkpoint
is not claimed to compile a viewer. Other source/UI callers still ignore typed
admission. Frozen HTTP core e8c9259d9cdf513b6eef3eb45fa8e2bfe5208438 remains the
separate exact216-check validated handoff for #1732; unchanged by this checkpoint.

New independent partial prerequisite correction:
`dda59169ce96d2f37639668b46af65024cd18137`, directly on approved8c1, branch
net/1734-force-read-timer. TWO paths only: background-fetch.cpp and
scripts/check/force_resync_fixture.cpp.in. No new header/private AIS ABI needed.
A model fetching timer can expire while an older accepted read still exists.
Forced admission now checks actual expected-read ownership too; fresh followup
waits for actual completion while unrelated B proceeds. Oversized expected-read
storage rejects Busy before any scan, and an already queued forced intent holds
without scan if legacy expected storage exceeds2048. Existing NORMAL scheduling
and normal dispatch stay unchanged in this independent component. Native old8c1
FAILS timer-expiry assertion; corrected component PASS. Logs net-1734-force-timer-
before.log / after.log under the owned net-epic cache. No baseline full rerun for
this two-file component is claimed. The main broader dispatcher additionally
rotates blocked duplicate normal reads; that is separate unfinished broad scope.

New broad source behavior in764f: all16 public AIS commands classify GET/write
BEFORE pool capture; unknown remains write, generic coprocedure kind explicit.
Local HE_QUEUE_FULL/completion Busy waits in the existing bounded worker frame
only with Boolean positive not_submitted proof, retaining identical URL/TID/body
and source captures. Server503, missing/truthy-string/false proof, uncertainty,
response limits and allocation statuses do not authorize replay. Exit/disconnect
after yield returns the held local refusal before another invocation. The options
retry-zero block, privacy and Gauss reconciliation logic remain preserved.

Read ownership now has a last-callback Gate: source refusal or accepted callback
abandonment releases counts/expected slots/model flags without allocating, using
IDs instead of stale category pointers. Tracking retires BEFORE callbacks can
throw/reenter; duplicates and expired owners are no-ops. Bound40 tracked IDs per
read,128 live reads,2048 expected IDs. COF/link read APIs now return LLAdmission
and reserve their tracking before enqueue; their remaining upstream consumers
still need typed retention. A native fixture proves accepted abandonment fails
the previous actual PendingRead body, passes the corrected body. Generic callback
and accepted write allocation failure contracts remain incomplete, not solved by
this read-only cleanup. Pool capture metadata allowance increased4096 for the
bounded gate; LLSD capacity accounting still needs the notified shared seam.
Pool workers no longer allocate diagnostic strings before first wait/idle timeout.

Nine focused canonical source checks PASS, including all16 commands against real
Boost headers, quota/active/full/factory ownership, local admission wait, actual
read gate+COF/link APIs, force freshness/HOL, thumbnail source cursor,100-position
pool startup, all994 Gauss reconciliation cases and no-replay caller options.
Log net-1734-caller-checkpoint-focused.log. Latest pool diagnostic removal was
then checked with http-pool-policy and coprocedure-admission, both PASS. Fixtures
are registered under scripts/check, not only ignored owner helper scripts.
One initial fixture-port command failed Python discovery on an unmatched closing
parenthesis; corrected before these receipts. No full changed-caller-tree PASS
has been asserted. Exact764f source stage is being prepared in an immutable
owned validation child; any results will name that SHA and not imply readiness.

Remaining must-fixes: source/UI retention and stable multi-operation cursors at
all write callers; accepted write OOM/failure callbacks; two direct coprocedure
producer migrations; model-derived bounded fetch recovery/coalescing; bounded
mesh/upload/experience/purge queues and capture bytes; LLSD private retained
capacity query (seam notified, llcommon/llsd files untouched); remaining meaningful
caller fixtures and final whole-tree full source. No reliable whole-ticket ETA
until caller cursor and accepted-write retention contracts are resolved. No new
authorization is needed for owned files. No viewer/build/object/GPU/AMD run,
live HTTP/write path, publication or external message was performed.

Changed paths in764f checkpoint:
- `indra/llinventory/llinventory.cpp`
- `indra/llinventory/llinventory.h`
- `indra/llmessage/lladmissionutil.h`
- `indra/llmessage/llcoproceduremanager.cpp`
- `indra/llmessage/llcoproceduremanager.h`
- `indra/llmessage/llexperiencecache.cpp`
- `indra/llmessage/llexperiencecache.h`
- `indra/llmessage/tests/llcoproceduremanager_test.cpp`
- `indra/newview/llaisapi.cpp`
- `indra/newview/llaisapi.h`
- `indra/newview/llappearancemgr.cpp`
- `indra/newview/llappearancemgr.h`
- `indra/newview/llappviewer.cpp`
- `indra/newview/llchunkedpurge.cpp`
- `indra/newview/llchunkedpurge.h`
- `indra/newview/llfloaterinventorythumbnailshelper.cpp`
- `indra/newview/llfloaterinventorythumbnailshelper.h`
- `indra/newview/llinventoryfunctions.cpp`
- `indra/newview/llinventorymodelbackgroundfetch.cpp`
- `indra/newview/llinventorymodelbackgroundfetch.h`
- `indra/newview/llviewerinventory.cpp`
- `indra/newview/llviewerinventory.h`
- `scripts/check/ais_command_admission_fixture.cpp.in`
- `scripts/check/ais_local_admission_fixture.cpp.in`
- `scripts/check/ais_write_reconcile_fixture.cpp.in`
- `scripts/check/checks/_admission_fixture.py`
- `scripts/check/checks/ais_command_admission.py`
- `scripts/check/checks/ais_local_admission.py`
- `scripts/check/checks/ais_write_reconcile.py`
- `scripts/check/checks/coprocedure_admission.py`
- `scripts/check/checks/inventory_read_ownership.py`
- `scripts/check/checks/inventory_thumbnail_admission.py`
- `scripts/check/coprocedure_admission_fixture.cpp.in`
- `scripts/check/force_resync_fixture.cpp.in`
- `scripts/check/inventory_read_ownership_fixture.cpp.in`
- `scripts/check/inventory_thumbnail_admission_fixture.cpp.in`

# #1734 caller checkpoints; transport freeze unchanged

Whole #1734 remains IN PROGRESS. Transport-only freeze for #1732 stays
`e8c9259d9cdf513b6eef3eb45fa8e2bfe5208438`, validated by the exact-tree 216-check
receipt below. Caller checkpoints are review WIP, not an integration release.

`acd409c7b0971c3463a6754ae0c512ab508c6a83` changes only llcorehttputil.cpp/.h, the actual status-projection
fixture/check and new http_serialization_admission.py +
http_serialization_fixture.cpp.in. Three actual POST/PUT/PATCH LLSD bridges own
temporary buffers with intrusive-release RAII, charge body storage before
serialization and enable stream exceptions. Short write, malformed formatter,
physical allocation or byte-capacity failure refuses before HTTP enqueue and
preserves the original callback. A source fixture uses the actual stream,
body, facade and ingress code with an inert formatter. Actual parent78d helpers
FAIL the short-write assertion (truncated mutation admitted); fixed helpers PASS.

The explicit `HTTP_RESULTS_NOT_SUBMITTED` field is true only in the two local
pre-admission refusal result builders. Normal response projection overwrites it
false, even if supplied true by a server body. A false/missing uncertainty marker
never permits write replay. No AIS local-pressure retry loop has been installed
using this metadata yet. Four focused checks PASS: serialization, projection,
completion lane, actual completion-service integration. An initial command named
nonexistent http-coro-lanes and exited2 before running checks; corrected names ran.
No new full source run is claimed for this caller checkpoint.

`08286d187472f43087f792503bc1f18e8a9e76a6` checkpoints bounded borrowed-factory coprocedure admission and safe
pool startup; this changes the public enqueue signature and still requires the
remaining producer/caller migration before integration. Paths: llmessage/
llcoproceduremanager.cpp/.h, its existing test, checks/http_pool_policy.py and
http_pool_policy_fixture.cpp.in. Pool reservations include queued+active count
and declared capture bytes; factories copy callbacks only after reservation.
Workers now own shared state/channel rather than a partially constructed pool.
Actual nonfatal tryLaunch preserves frozen policy arguments. Partial launch or
map insertion failure closes workers; a bounded8-descriptor configuration array
stores no operations/callbacks. Startup retries are paced250ms, at most3 attempts,
with explicit refusal and source initialization resume. Worker setting cap64,
channel cap2048; defaults/policy signatures preserved. The actual constructor,
manager and worker-body fixture passes100 allocation positions, partial launches,
map-failure rollback, worker execution after owner destruction, settings cap and
retry exhaustion/recovery. Generic accepted-operation exception handling still
requires per-operation failure/callback contracts; no claim that this solves it.
The existing source pool/AIS handoff and thumbnail fixtures also PASS. AIS public
fixture was initially stale against parent privacy logs (missing LLSafeLog/LLSD
size in its host); host corrected without changing redaction and all16 commands
PASS against actual Boost bind/function headers.

Remaining must-fixes: accepted AIS local-pressure retention/failure ownership;
all upstream write/UI admission consumption and stable multi-operation cursors;
bounded/rederivable background reads; mesh/upload/experience/purge admission and
source retention; complete canonical caller fixtures; final changed-tree full
source stage. Remaining WIP is deliberately not a production release. LLSD
payload size-only accounting is insufficient for spare array capacity: proposed
shared seam `LLSD::retainedBytes(limit)` in llcommon/llsd.h/.cpp has been notified
to parent before any edit; those files remain untouched. Byte/RSS/latency limits
and measurement owed remain as in the core freeze report. No viewer build/run,
live write path, GPU/AMD host, external message or publication occurred.

# #1734 transport core freeze for #1732; whole ticket still in progress

Frozen exact SHA: `e8c9259d9cdf513b6eef3eb45fa8e2bfe5208438`, branch `net/1734-core-integrated`,
parent integration base `78d20e2e4e37a6e2f16ebc238bd0d5c8d17022ec`.
Own picks in order (no duplicate force-read import):
- `15552bae3bc730325a227e9c33086652a902b205` — lifetime count and control progress.
- `c95f68f5cb1b95dcbb43c90e489b56c6e576368f` — existing retry heap bound.
- `5f9a76a7773dbaa22e5a522d5907320686e11073` — bytes, façade and reserved stop.
- `e8c9259d9cdf513b6eef3eb45fa8e2bfe5208438` — preserve parent privacy test host.

Core source/API window can pass to Huygens #1732. No further core edits are
planned absent a demonstrated correctness issue; caller/utility work continues
separately. This is NOT net-1734 task readiness. Public AIS/coprocedure migrations
and UI retention remain unfinished WIP on net/1734 and are not in this freeze.

Completed full stage on the EXACT combined frozen tree: exit0, 216 checks =
215 PASS, 1 baseline WARN (`framegen-local-id`: no local application ID), 0 FAIL.
Command: `nice -n 19 timeout 1800 python3 -I -u -X cpu_count=1 scripts/check/run.py
--stage source`, with absolute nice19, CPU30, owned disk TMPDIR. Log:
`/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-parent-core-source-full.log`.
Earlier independent core a0d6e319f9b20a994430fe7b2909cf05d38289ee full stage also
completed exit0:205 checks =204 PASS, same1 baseline WARN. That older run is not
substituted for the combined receipt. No full run was stopped during this batch.
The original historical interrupted143 run remains recorded below as noncoverage.

Combined focused tests: byte storage, all13 public methods, allocation/service,
actual #1727 completion lane+real-service proof, uncertainty projection, no-replay,
connect timeout, metrics, privacy and force-read contract passed. One initial
combined run failed a duplicate privacy fixture host after merge; removal retained
the parent's stronger allocation-counting host and targeted privacy then passed.
The final full stage above covers that correction. Two merge conflicts were test
only: kept parent's function-try parser and actual HttpStatus/uncertainty fields,
adding only the required scratch credit. Production prerequisites auto-merged;
newer parent pre-request write guard is preserved. All baseline #1731 seed and
pacing hooks stay intact; own llappviewer hunk remains only the debug enqueue.

Bounds: total held operation credits4096 data+64 cancel+1 shutdown, including
worker/batch/ready/retry/active/reply/consumer ownership. Ingress4161, terminal
reservation4161 per reply owner and globally constrained by those same operation
credits. Existing ready4096 reused, existing retry4096 retained earliest-time and
cancellation repair. Data requested-capacity credit512MiB, separate control1MiB
and shutdown16KiB. Body/header credit stays with storage through parsing and last
owner; identical shared bodies do not charge twice. Mutable header string
iterators are removed so all supported mutations retain accounting. Pool policy
constructors/parameters and worker-entry RAII are unchanged. One preallocated
stop operation+handle and retained ingress capacity make stop admission/dispatch
allocation-free under full data/terminal/batch occupancy. No overflow spool added.

Risk/measurement limits: counters account requested retained capacities and fixed
metadata allowances, not allocator RSS or library-internal curl/TLS memory.
Opaque consumer callback graphs are not introspected. Those external allocations
remain subject to existing count/connection limits; source-pool/caller budgeting
is still required. No throughput, latency, RSS, frame, GPU or viewer measurement
is claimed. HE_RESPONSE_LIMIT is post-admission and preserves uncertainty; it is
never no-send proof or permission to retry a write. Consumer lifetime/parser and
service hosts are documented doubles where full viewer construction is excluded.

Remaining must-fixes: typed admission at all source/UI callers, serialization
all-or-refusal (temporary body ownership/stream failure), explicit local no-submit
proof in coroutine results, pool partial-start lifetime/nonfatal launch, accepted
operation allocation handling, transactional bounded background reads, model-state
read recovery, bounded mesh/upload/experience/purge source controllers, complete
caller fixtures and final whole changed-tree source stage. The parent base already
has nonfatal LLCoros::tryLaunch; the earlier shared seam request is withdrawn.

All broad WIP was preserved exactly before moving to the validated parent base:
`net/1734-caller-wip-before-78d` =6f07a59bc45548d0b256eec78f615f1a4630b840;
old committed history is `net/1734-before-78d` =90793f7c08376529d9ab765aa2701c6e5dced713.
Caller WIP reapplied with only background-fetch/component fixture conflicts,
resolved to keep bounded typed dispatch and reviewed HOL/normal-path fixes.
InvokeAISCommandCoro, InvokeAISCommandCoroEx (including Gauss resync/opts/privacy),
and onUpdateReceived were verified byte-identical to new parent HEAD after apply.
No foreign worktree was edited. Owned validation children remain under net-1734.
No viewer build/objects/run, live HTTP/write paths, GPU/AMD host, push/tag or
Forgejo/external-message action. Only sanitized audit input was used.

Exact frozen changed paths relative to parent base:
- `indra/llcorehttp/CMakeLists.txt`
- `indra/llcorehttp/_httplibcurl.cpp`
- `indra/llcorehttp/_httpopcancel.h`
- `indra/llcorehttp/_httpoperation.cpp`
- `indra/llcorehttp/_httpoperation.h`
- `indra/llcorehttp/_httpoprequest.cpp`
- `indra/llcorehttp/_httpoprequest.h`
- `indra/llcorehttp/_httpopsetget.cpp`
- `indra/llcorehttp/_httpopsetget.h`
- `indra/llcorehttp/_httppolicy.cpp`
- `indra/llcorehttp/_httppolicy.h`
- `indra/llcorehttp/_httpreplyqueue.h`
- `indra/llcorehttp/_httprequestqueue.cpp`
- `indra/llcorehttp/_httprequestqueue.h`
- `indra/llcorehttp/_httpretryqueue.h`
- `indra/llcorehttp/_httpservice.cpp`
- `indra/llcorehttp/_httpservice.h`
- `indra/llcorehttp/bufferarray.cpp`
- `indra/llcorehttp/bufferarray.h`
- `indra/llcorehttp/httpbytebudget.h`
- `indra/llcorehttp/httpcommon.cpp`
- `indra/llcorehttp/httpcommon.h`
- `indra/llcorehttp/httpheaders.cpp`
- `indra/llcorehttp/httpheaders.h`
- `indra/llcorehttp/httprequest.cpp`
- `indra/llcorehttp/httprequest.h`
- `scripts/check/checks/http_allocation.py`
- `scripts/check/checks/http_byte_admission.py`
- `scripts/check/checks/http_facade_admission.py`
- `scripts/check/checks/http_service_allocation.py`
- `scripts/check/checks/network_metrics.py`
- `scripts/check/http_byte_admission_fixture.cpp.in`
- `scripts/check/http_facade_admission_fixture.cpp.in`
- `scripts/check/http_retry_order_fixture.cpp.in`
- `scripts/check/http_write_retry_fixture.cpp.in`
- `scripts/check/http_write_retry_fixture.py`
- `scripts/check/network_http_fixture.cpp.in`
- `scripts/check/test_http_allocation.cpp`
- `scripts/check/test_http_service_allocation.cpp.in`

Historical entries below do not override this scope/status.

# Active #1734 status: core validation running; caller migration resumed

Coordinator resumed broad work. The old PAUSED entries below are historical.
No whole-ticket readiness claim. No missing source-authorization dependency.

Core candidate: `a0d6e319f9b20a994430fe7b2909cf05d38289ee` on `net/1734-core`,
owned isolated checkout `agents/net_1734/core-source-check` inside net-1734.
Byte/façade commit: `22f5ee2bce`. Existing count/control `8400a08c83` and retry
`74fcd95999` are preserved. Candidate carries the reviewed force-read correction
on its committed source, with no unfinished typed AIS/caller ABI. Parent's
integration has the independent 8c1 prerequisite; do not duplicate it there.

Implementation: end-to-end operation credits (4096 data/64 cancel/1 stop),
existing 4096 ready/retry bounds, reserved intrusive terminal ownership, and
512MiB shared data storage credits plus independent 1MiB control/16KiB stop bytes.
Body and header objects keep their own allocated-capacity credit through reply
and parse/source ownership until their last owner releases them; shared bodies
charge once. Vector allocator charges actual requested capacities, including
old+replacement allocation peaks. Bodies count block allocation sizes and spare
pointer capacity; headers count spare vector and string capacities. Header
iterators are read-only to prevent mutation outside budget-aware methods.
Source/body credit may remain attached after local refusal while an original
source owner still retains that memory; no operation spool or overflow list.

Per-request URL capacity <=1MiB, body allocated capacity <=256MiB, headers <=256
and aggregate header string capacities <=256KiB; incoming header line <=64KiB,
MIME metadata <4096 bytes. Option strings <=1MiB, with bounded reply reservation.
The payload cap is not an RSS measurement: allocator overhead and library-owned
curl/TLS internals are outside the requested-capacity counters and remain limited
by the existing operation/active-connection bounds. Opaque consumer-owned callback
object graphs are not introspected by the HTTP layer; source-pool quotas/caller
retention remain necessary. No measured latency/RSS/throughput claim is made.

HE_QUEUE_FULL remains a local no-send ingress refusal. New HE_RESPONSE_LIMIT
reports capacity exhaustion after admission, preserving possible-send uncertainty
and never granting write replay. All 13 allocating public ingress methods return
explicit no-send allocation refusal without losing the source callback/body.
One stop operation plus handle is preallocated during guarded startup; fixed
4161 ingress capacity stays reserved even after fetchAll transfers a batch.
Shutdown admission and dispatch work with data/terminal/batch ownership saturated
and heap allocation disabled. Worker-entry RAII, retained transport handoffs,
committed reply wake ownership, Gauss retry ordering and log redaction remain.

Production paths are the 21 core files in commit22f5 (including new
`httpbytebudget.h` and its CMake header entry); source fixtures/helpers are the
remaining 14 paths. Current background-fetch WIP also carries corrected early
size rejection, constant-time normal scheduling and bounded blocked-read rotation;
its fixture passed, without changing the independent component branch.

Focused evidence: 14 of15 PASS initially; safe-url-display failed because its
extractor omitted #1737 function-try handlers. Test-only extraction and telemetry
host repaired; targeted privacy/body/façade checks then PASS, no warnings. Privacy
result explicitly says core applied / coroutine pending patch, not fully applied
coroutine privacy. Source fixture logs: net-1734-core-final-focused.log and
net-1734-header-privacy-focused.log. Additional actual storage/queue/service
fixtures cover allocation-index rollback, last-owner charge, preserved callbacks,
response-capacity uncertainty, full control progress and heap-disabled reserved
stop. All fake I/O/transport boundaries are documented in their fixtures.

Full source stage now RUNNING on exact core candidate: nice19, CPU30, owned disk
TMPDIR, `python3 -I -u -X cpu_count=1 scripts/check/run.py --stage source`, bounded
1800s. Log: `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-core-source-full.log`.
No result/count/warnings claimed before completion. Prior parent189/190 PASS are
baseline only; the older owner full run interrupted143 remains noncoverage.

Must-fix after core validation: source/UI write admission graph, transactional
background read handoffs and model-state overflow rederivation, bounded mesh /
upload / experience recovery, allocation-safe complete serialization, source
callback lifetime/duplicate/shutdown fixtures, dependency integration and final
whole changed-tree full source. Unfinished caller WIP stays preserved on net/1734.
No viewer build/objects/run, GPU/AMD host, live production writes, push/tag or remote
application writes were performed. Only sanitized audit input was used.

# Primary-review correction: use the fixed force-read component

Broad #1734 implementation remains PAUSED; all broader WIP is preserved.
The earlier `cbc755c2bab80e6cf1424cec4159b0f095213d05` component ALONE is
superseded after primary found head-of-line blocking and unnecessary scans.

Preferred standalone component: `8c1c66504f2951c47730c25ad2b397d15d6cb233`,
branch `net/1734-force-read-fixed`, sole parent
`30d04ee9b5ba3175c7da9feb0424e6eccd5f93b9`.
Small followup if old cbc was already applied:
`0b6a9d3fc5e2dbb7ae0137a3c834bdb17daf6dd3`, branch `net/1734-force-read`.
These final trees are identical; take the rollup OR old component plus followup.
Neither is whole-ticket readiness or the broader #1734 HTTP core freeze.

API unchanged: `LLAdmission requestFolderResync(const LLUUID& first,
const LLUUID& second = LLUUID::null)`; <=2 known folder IDs atomically.
Accepted holds/upgrades source intent; Busy/AllocationDeferred preserves the
existing pair for caller retention; Closed/Unavailable remain explicit.
Count limits for this new admission are 2048 folder nodes and 2048 markers.
New header remains `llcommon/lladmission.h`, requiring existing `lluuid.h` only.
AIS public header is byte-identical to the parent base; no partial ABI import.

Correction production paths: `llinventorymodelbackgroundfetch.cpp` and `.h`.
Blocked forced reads rotate to the back without losing their marker; processing
visits at most min(initial folder count,2048) and observes the existing time
budget. A deque append completes before popping the original front. If append
allocation fails, the front remains intact and processing stops for this turn.
Rotation temporarily owns at most one extra metadata copy, with no overflow list.
An older A response cannot satisfy fresh reconciliation: unrelated normal B can
submit while A is held, and one A followup submits after older A completion.
The complete legacy `scheduleFolderFetch` body (normal AND forced) is restored
byte-for-byte from the parent base. Its normal front-dedup path remains O(1).
Oversized legacy deque/set now returns Busy BEFORE contains/promote/rollback
scans. Pair-allocation rollback and API semantics are otherwise preserved.
The only header followup removes a duplicate include; no new production fields.

Fixture paths: `scripts/check/checks/inventory_resync_admission.py` and
`scripts/check/force_resync_fixture.cpp.in`. Actual source API, queue, in-flight
guard, scheduler and bounded drain loop compile; model/GET boundaries are inert.
Fixed tree PASS, exit0, no warnings, including A-held/B-ready then one A followup,
all-blocked capped visits, time cutoff, real deque allocation fault and recovery,
constant-time normal dedup, oversized no-scan refusal, pair rollback and shutdown.
Old cbc production with final fixture EXPECTED FAILS the native B-submission
assertion. Separate negative substitutions reproduce the old normal O(n) scan
and old oversized scan via native comparison-count assertions. Initial harness
compile lacked inert logging macros after scheduler extraction; the shim was
added before reproducing those intended production behavior failures.

All checks were serial, absolute nice19, `python3 -I -u -X cpu_count=1`, bounded
100/110s wrappers and owned disk TMPDIR. Logs in owned net-epic cache:
`net-1734-force-hol-before-final.log`, `net-1734-force-normal-scan-negative.log`,
`net-1734-force-oversized-scan-negative.log`, `net-1734-force-review-final.log`.
`git diff --check` passes for both followup and combined component. Broader tracked
WIP and the new utility were verified byte-identical across branch publication.

Risk/remaining scope: this bounds the new resync admission, not legacy producers
or the backend's old pool admission. Those broader migrations stay separate and
paused. Reconciliation gives an eventual snapshot, never proof of mutation
commit. No full changed-tree source-suite result or latency/RSS measurement is
claimed; those remain owed for whole #1734. No viewer/build/GPU/live-write/remote
operation occurred. Older report sections below are historical.

# Coordinator deliverable: standalone force-read prerequisite published

Current scope: broad #1734 caller/core work PAUSED by coordinator; preserved on
`net/1734`. This component does not make ticket #1734 ready.

Take component commit `cbc755c2bab80e6cf1424cec4159b0f095213d05` on branch
`net/1734-force-read`, whose sole parent is exact integration base
`30d04ee9b5ba3175c7da9feb0424e6eccd5f93b9`. It is the identical five-file patch
previously published as `7e0fc531401f23776b42c94354e974005cfe0b7c`; take either
component once, not both. No other #1734 commits or unfinished WIP are required.

Signature: `LLAdmission LLInventoryModelBackgroundFetch::requestFolderResync(
const LLUUID& first, const LLUUID& second = LLUUID::null)`.
Only new header: `indra/llcommon/lladmission.h`, depending on existing `lluuid.h`.
Public AIS header is byte-identical to parent base; no AIS/coprocedure signature
migration prerequisite. Other component paths: background-fetch `.h/.cpp`,
`inventory_resync_admission.py`, `force_resync_fixture.cpp.in`.

At most two known folders per call; duplicate IDs coalesce. Accepted upgrades an
existing queued read or holds one forced followup until an older in-flight read
finishes. Repeated failures coalesce; failures after followup dispatch may own
one next pending generation. Admission checks total folder nodes and force
markers against 2048 each. Busy/AllocationDeferred refuses the whole pair
without modifying existing intent; caller retains the original source state.
Unknown folders return Unavailable, disconnect/exit Closed. No write replay,
version fabrication or local deletion. Accepted describes eventual snapshot
reconciliation, never proof that an uncertain mutation committed.

Exact component CPU fixture PASS, exit0, no warnings, from an isolated archive
of the published commit. Absolute nice19, serial cpu_count=1, bounded110s wrapper,
owned disk TMPDIR. Log: `net-1734-force-read-component.log` in owned disk cache.
Actual API/queue/in-flight guard/drain loop are compiled; GET/model boundaries
are inert. Older-response -> exactly one followup per pending generation,
coalescing, queued upgrade, atomic pair capacity/OOM refusal and Closed covered.
No full source suite claim: parent baseline results are not component validation;
final changed-tree full source suite and runtime measurements remain owed.
Legacy backend/other producer behavior remains for the broader #1734 migration.

All broad uncommitted tracked diff and new admission utility were verified
byte-identical before/after branch extraction. Backup includes tracked patch,
untracked utility and owned fixtures at
`/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-paused-5i4zaot1`.
No viewer/build/GPU/live-write/remote action occurred. No private audit used.

Older status entries below are historical; this coordinator scope supersedes them.

# #1734 current status: force-read prerequisite validated; implementation pending

Owner: GPT-6.1-sol/high; no delegates. No task-readiness claim.

Standalone component SHA: `7e0fc531401f23776b42c94354e974005cfe0b7c`.
Rebased equivalent on current branch: `1c5a17735c`.
The original component applies cleanly to parent integration base `30d04ee9b5`.
This was verified in an isolated disk-cache snapshot, without any working-tree
caller/core changes. Public `llaisapi.h` was byte-identical to that parent base;
there is no partial typed-AIS or coprocedure ABI prerequisite.

Exact component paths:
- `indra/llcommon/lladmission.h` (new; includes existing `lluuid.h` only).
- `indra/newview/llinventorymodelbackgroundfetch.h` and `.cpp`.
- `scripts/check/checks/inventory_resync_admission.py`.
- `scripts/check/force_resync_fixture.cpp.in`.

API: `LLAdmission requestFolderResync(const LLUUID& first,
const LLUUID& second = LLUUID::null)`. Accepted holds/upgrades at most two known
folder intents atomically. Existing queued normal reads are promoted; an older
in-flight read leaves one pending forced node until completion, then one fresh
followup. Repeated failures coalesce on that node; a failure after dispatch can
own one next pending generation. New admission checks both folder queue and force
marker counts against 2048 each. Busy/AllocationDeferred preserves preexisting
pair state for caller retention; unknown folder is Unavailable, exit/disconnect
Closed. This read API never reissues writes or changes model versions/deletes.
It provides eventual snapshot reconciliation, never proof of mutation commit.

Owner check: `python3 -I -u -X cpu_count=1 scripts/check/run.py --only
inventory-resync-admission` PASS, exit 0, no warnings, on the clean parent base
plus ONLY this component. Absolute niceness 19, timeout 100s, owned disk TMPDIR.
Log: `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-force-api-30d04.log`.
Actual source API, queue methods, in-flight guard and drain loop are compiled;
GET dispatch/model boundaries are inert. Cases include older response then one
followup, repeated generations, dedup, queued upgrade, atomic full refusal,
prefix-allocation rollback and shutdown refusal. No live write path was run.

Risk/remaining work: legacy producer/backend admission is deliberately preserved
in this independent prerequisite. This does not bound all background fetches or
make the unfinished #1734 caller/core migration shippable. Remaining source/UI
retention, HTTP all-stage count/allocated-byte quotas, recovery/control progress,
and final full changed-tree suite are owed. No throughput/RSS/runtime measurement
is claimed. All core windows are now granted; there is no permission blocker.

Imported dependency integration focused run: 9 PASS; network-metrics FAIL due to
fixture doubles missing frozen uncertainty/worker-handoff interfaces. Fixing the
fixture does not justify changing those production dependencies. Parent 189/190
PASS results remain baseline evidence only. One earlier owned full run was
interrupted 143 with no completed result; full changed-tree source remains owed.

The following audit checkpoint text is historical and its pinned-base behavior,
grant status, paths and test results are not the current implementation status.

# #1734 owner report: audit and fixtures

Owner: GPT-6.1-sol/high; no delegates or model descendants used.
Base: `52eedc198de732e8ca5c2dc67399689ac5b24d32`.
Original audit/fixture commit: `31c99f3e1a49dbef64ae3f432cafde82ebde1e1b`.
Rebased audit/fixture commit: `962185aa54` onto granted base
`ad5ed38491826b7239ba6196a85d2bcb48d07ab9`.
Branch: `net/1734`. Owned tree: `agents/worktrees/net-1734`.
This report is committed separately so it can name the exact audit commit.
The shared report identifies the current checkpoint; no task-readiness claim applies.

Status: PENDING IMPLEMENTATION / DEPENDENCY INTEGRATION. The original
`974c17172d` checkpoint was audit/fixtures only and its task-readiness label was
incorrect and is withdrawn. The parent granted disjoint caller admission work
on base ad5ed; core integration awaits #1729/#1730/#1737 freeze. No production
change has yet been implemented or passed its contract at this checkpoint.

Changed paths:

* `agents/net_1734/audit.md`: call graph, ownership hazards, explicit admission
  contract, all direct caller migrations, mesh/HTTP seams and remaining blockers.
* `agents/net_1734/callers.json`: 46 direct AIS/coprocedure call sites (one test),
  277 upstream wrapper references, 153 HTTP submission references; lexical index,
  including conditional code and declarations, not a compiler-resolved graph.
* `agents/net_1734/run_contract.py`: verifies that ledger and compiles unchanged
  production AIS enqueue/drain and immediate-delete caller into a CPU fixture.
* `agents/net_1734/ais_admission_fixture.cpp.in`: dependency fakes, fault injection,
  callback/lifetime, saturation, local recovery, closed-pool and deletion checks.
* `agents/codex_net_1734_report.md`: this committed owner report.

The separately written shared `agents/codex_net_1734_report.md` in the main tree
is the only authorized write outside the owned worktree. No production source,
another worktree, private original audit, or remote service was modified.

Principal finding: AIS EnqueueAISCommand is void; immediate and postponed pool
returns are ignored; idle pops the original write even after rejection. The exact
immediate-delete caller also deletes local inventory after rejection. A bounded
queue patch without source/UI backpressure is unsafe. Callback destruction can
trigger appearance work; creation callbacks intentionally report multiple IDs.
Admission rejection cannot masquerade as terminal completion or destroy the last
source-owned callback. Background fetch consumes counts/flags/queue entries before
admission; chunked purge enters WAIT_REPLY and thumbnails report true too early.

Parent seam request: allocate AIS/coprocedure and upstream inventory/source UI,
background fetch, appearance, thumbnails, chunked purge, experience cache and upload
ownership before implementation. Reuse Fermat's 4096 ready cap/HE_QUEUE_FULL and
coordinate Avicenna's allocation transaction; these dependency changes are not
present or independently validated in this pinned base. Never replace source
backpressure with another overflow list or retry an uncertain server write.

Owner tests (serial, launched with nice 19 and bounded timeouts):

* Final: `TMPDIR=/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-tmp nice -n 19 timeout 90 python3 -I -u -X cpu_count=1 agents/net_1734/run_contract.py`: PASS, exit 0.
  Characterizes exactly eight baseline contract gaps, plus accepted and recovered
  local admission paths with one completion and release per fixture operation.
* Same command with `--require-contract`: EXPECTED FAILURE, exit 1; the production
  contract is not implemented. Eight gaps: void result; lost old write/callback
  on full/closed; escaping allocation fault in direct/postponed handoff; unbounded
  postponed storage; local deletion after full/closed rejection. Saturation sample
  retained 64 of 64 operations despite the two-slot fixture waterline.
* Extracted production-function SHA-256:
  `69bd8d171d0736735a34de2d847727f40c983a9dbc4ba2b1bd67a8922bf8d01d`.
* Primary unchanged-base full source suite: **189 checks passed**, verified in
  `/home/bryan/.cache/slipstream-build-tmp/net-epic/base-source.log`. One warning:
  `framegen-local-id` not run because no local application ID. Parent supplied
  this baseline; it is not an independently completed owner full-suite run.
  This is baseline evidence ONLY. It does not validate this rebased checkpoint or
  any forthcoming production changes. Changed-tree full source validation is owed.
* `git diff --cached --check`: PASS for audit/fixture commit.

Full-suite interruption history: one owned run was launched as
`nice -n 19 timeout 1200 python3 -I scripts/check/run.py --stage source` before the
resource-coordination update. The execution environment's inherited niceness
made the initial priority 15; it was explicitly corrected to 19. At the update
the process had one thread and was pinned to CPU 30. Later source helpers use
os.cpu_count compiler pools and TMPDIR was unset (system /tmp is tmpfs). The
redundant run was interrupted with SIGTERM, exit **143**, using only its checked
owned PID (no descendants existed), and was not restarted. Its buffered log
`net-1734-source.log` is empty: no completed count or warning result is claimed.
No foreign process was stopped. The primary baseline is recorded separately; it is not a changed-tree owner
validation result. A completed changed-tree full suite remains owed.

Fixture execution history: initial characterization/strict runs exited 0/1;
the shell priority was then explicitly set to 19 and repeated with exits 0/1.
After resource coordination both final modes were rerun with the command above,
owned disk TMPDIR, unbuffered output and cpu_count=1, again exiting 0/1. Earlier
small temporary fixture executables used default /tmp and were cleaned up. Final
logs are `net-1734-contract-final.log` and `net-1734-strict-contract-final.log` in
the same cache directory; final fixture compiler output has no warnings. Python
3.14.8 reports os.cpu_count() = 1 with the requested flags. Future implementation
full checks must use `python3 -I -u -X cpu_count=1 scripts/check/run.py --stage source`
at niceness 19 with the owned disk TMPDIR and a bounded timeout.

No viewer build/objects, GPU,
viewer launch, server write, AMD host, push, tag or Forgejo write was performed.

Risk: production behavior is unchanged. The fixtures compile only three extracted
functions with fake dependencies; they do not prove the actual pool allocator,
coroutine scheduler, transport, UI, callback destructors or full shutdown safe.
Closed-pool tests simulate shutdown rejection. The source index cannot resolve
function pointers or virtual dispatch. Each source owner still needs review.
The injected full fault models a future nonfatal refusal; the actual base pool
currently terminates on full, while closed already returns a null UUID. The test
executes unchanged AIS callers against those refusal results, not the real pool's
fatal full path. Eight failing contract cases are not eight independent root causes.

Measurement/validation owed after grants: byte/count reservations across ingress,
swapped worker batches, ready/retry/active/reply/result lanes; allocation faults at
all transaction points; callback multiplicity and destructor reentrancy; real UI
source retention; forced-fetch generations; bounded mesh recovery; cancel/control
lane progress; full shutdown. No throughput, latency, RSS, fairness or real-world
inventory safety measurements were made. Never validate by running production
write paths; use owner-approved standalone/local fixtures.

Privacy: read only the cached tickets and supplied sanitized audit sections 1–5.
`epic1724.json` was absent; the actual cached epic is `1724.json`. Both ticket
comments arrays are empty. No private section was read or reproduced.

Integration fixture followup: updated ONLY `scripts/check/network_http_fixture.cpp.in`
test doubles for frozen uncertainty/status and retained-worker interfaces; adjusted
sleep expectation for worker exit before sleeping. `network-metrics` now PASS,
exit 0, no warnings, same bounded serial CPU/disk-cache command. Log:
`/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-metrics-adapted.log`.
The other nine focused integration checks previously passed; this targeted rerun
closes the only failure in that selection. This is not a full changed-tree source
result. Production worker/status/uncertainty/privacy code was not modified.

## HTTP count/control step (review checkpoint, not core freeze)

Commit: `8400a08c83fc7c8b6421bebe6704548c52b85aa1`.
Changed production paths: `_httpoperation.h`, `_httpopcancel.h`,
`_httprequestqueue.h/.cpp`, `_httpreplyqueue.h`, `_httpservice.h/.cpp` in
`indra/llcorehttp`; four source-fixture/helper files under `scripts/check`.
Count credits are held across ingress, swapped batches, ready/retry/active,
retained worker handoff, terminal reply and consumer-held operation destruction.
Limits: 4096 data + 64 cancellation + one shutdown. Duplicate admission refuses;
failed enqueue rolls provisional pipeline credit back without invoking callbacks.
One reply owner reserves terminal capacity for the same 4161 total. No extra
ready queue is introduced. Priority control selection uses existing bounded
ingress storage. Worker owns at most one retained cancellation and one shutdown,
counted by those same credits, and services them before retained transport work.
Cancellation now finds still-queued/retained ingress; shutdown can overtake an
unresolved control wake and full data traffic. Worker entry RAII, terminal
ownership, sticky uncertainty, retry ordering and privacy changes are preserved.

Owner checks: `python3 -I -u -X cpu_count=1 scripts/check/run.py --only
http-allocation --only http-service-allocation --only network-metrics`: 3 PASS,
exit 0, no warnings; absolute nice19, timeout200s, owned disk TMPDIR. Log:
`/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-control-progress.log`.
Production extraction fixtures cover swapped/consumer-held saturation, duplicate
refusal, deferred recovery, cancellation overtaking retained/queued ingress,
and full-data shutdown with a failed cancellation wake and heap disabled.
The first intermediate run had http-allocation PASS and service fixture FAIL:
its old ready-saturation setup expected 4097th data admission. The defensive
ready guard is now tested directly; pipeline ingress refusal is tested separately.
No production refusal was weakened to preserve the old fixture setup.

Remaining/risk: actual allocated-byte accounting, explicit retry container bound,
all source/UI/callback migrations and final full changed-tree source check remain
pending. This step alone is not a shippable #1734 implementation and is not the
freeze needed by #1732. No live transport/write path, viewer or GPU was run.
Runtime latency/RSS/fairness measurements remain owed.

## Retry count checkpoint (not core freeze)

Commit: `74fcd95999804a6b97c174a47d1e92948711664c`. Production paths `_httpretryqueue.h`, `_httppolicy.h/.cpp`;
source fixture paths `network_metrics.py`, `network_http_fixture.cpp.in`,
`http_retry_order_fixture.cpp.in`, `http_write_retry_fixture.py/.cpp.in`.
Existing retry heap has a 4096-entry vector reserved during guarded startup,
explicit boolean insertion refusal, unchanged earliest-first comparator and
cancellation reheap. `HttpPolicy::retryOp` now returns bool. Refusal restores the
prior deadline, preserves uncertainty, sets HE_QUEUE_FULL, and leaves the original
with stageAfterCompletion for one terminal delivery. Retry counters/metrics commit
only after insertion; allocation-failing diagnostics cannot unwind a committed
retry into a second transport handoff. No parallel retry container was added.

Owner tests: four focused checks (http-retry-order, http-write-retry,
http-service-allocation, network-metrics) PASS, no warnings. The additional actual
policy terminal-capacity case then passed in a targeted http-write-retry rerun:
20323 fake-curl status/policy cases. Logs `net-1734-retry-bound.log` and
`net-1734-retry-bound-terminal.log` in the owned disk cache. Absolute nice19,
serial cpu_count=1, bounded240s/100s timeouts. No viewer/live writes were executed.
The separate real-heap fixture covers full refusal and recovery with heap mutation
allocation disabled, timer order and cancellation at every heap position.

This is a count/ownership checkpoint only: actual byte quotas, caller/source UI
migration and final full changed-tree source check remain owed. It is not the
#1734 core freeze or ticket readiness. Runtime measurements remain owed.
