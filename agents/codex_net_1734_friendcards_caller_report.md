# #1734 friend-card calling-card admission followup

Owner-configured gpt-6.1-sol/high; no Luna/Terra/descendants. Own branch/tree: `net/1734-friendcards-caller`, `/home/bryan/Documents/git/slipstream/agents/worktrees/net-1734-friendcards-caller`. Exact frozen baseline `5fabadc034bd9c47bf04497e8ca76dd4312d6faa`, a published descendant of supplied parent `be807276f42bb3f327e31f04f42a2991578a7af0` and prior misc import `42a933fdd145d424a6c5b5f7b67f64c23d003c1f`. No primary WIP was copied.

Exact tested own source pick: **`37c4d2fbf055b482ee1cf0b379b27cf7a5d4f4ff`**. Primary imported it as **`1dfc05e860d19e471ccfe18fb1f7f16bd4c4f734`** and reported its actual friend-card-caller/real LLPointer fixture PASS. That is an attributed primary receipt, not a claim of a completed combined full/native gate. Production was then explicitly frozen; this report-only commit follows without new source edits, audit, build or checks.

Changed production scope is only `indra/newview/llfriendcard.cpp`: `LLFriendCardsManager::addFriendCardToInventory` and `CreateFriendCardCallback`. No friend folder controller, putAvatarData/extractAvatarID implementation, header, timer, queue or other caller was changed. Canonical check/fixture: `scripts/check/checks/friend_card_caller_admission.py`, `scripts/check/friend_card_caller_admission_fixture.cpp.in`. This owned committed report is `agents/codex_net_1734_friendcards_caller_report.md`.

## Admission and completion behavior

Callback allocation and any model lookup happen before a new sent marker is installed. Setup/model-query allocation failure reports AllocationDeferred without submitting work or synthesizing an operation callback. The provisional marker is present before `try_create_inventory_callingcard` so a synchronous real completion can reconcile it. A false typed result removes that marker through extractAvatarID and reports the actual admission refusal; it does not fire the operation callback. There is no post-call putAvatarData, so synchronous accepted success cannot reinstall a completed marker.

The callback records its expected owner/avatar and resolves once. Only an existing model item whose type is AT_CALLINGCARD and creator matches that avatar clears the marker. Null, missing model row, wrong creator or wrong type does not clear it or authorize another create. A dead/different manager identity is ignored without recreating the singleton. Duplicate resolved callbacks cannot clear a later request's marker. A later call can reconcile an earlier held marker from the actual friend-card inventory model; a cached creator-set entry alone does not clear the hold. Read/model OOM leaves an existing hold intact. The selected method no longer performs an account-name cache lookup or emits per-buddy account-name/ID debug messages; frozen marker helpers remain unchanged.

No new setting, timer, retry container or alternative source queue was added. Source retention/count/bytes use the actual typed caller root; the fixed callback owns only owner identity, avatar UUID and one resolved flag, with no variable payload graph. Existing creator-set optimization is retained for non-held requests.

## Required dependency order and direct coordination

Russell `01a21f81-e22d-7ad1-8e70-0bd02452c01e` published the exact typed seam and was coordinated directly:

1. **`b718d09448978ef06280797d75c89a6273e523db`**: typed global helper/source owner.
2. **Mandatory `f66e4bb11d57ab1fcca8c64cd5df40fa41856fdf`**: bounded root retains quota for unverified receipts.
3. Caller **`37c4d2fbf055b482ee1cf0b379b27cf7a5d4f4ff`** (primary import above).

Signature: `LLAdmission try_create_inventory_callingcard(const LLUUID& avatar_id, const LLUUID& parent = LLUUID::null, const LLPointer<LLInventoryCallback>& cb = LLPointer<LLInventoryCallback>(), size_t retainedCallbackBytes = 0)`. The old void adapter is preserved by the helper owner.

Root quota handling was explicitly checked during coordination: keeping only the caller marker while releasing an unknown root would allow held markers to accumulate outside the source bound. Russell's mandatory final seam retains the same root count and byte credits for null, missing-row, wrong-creator and wrong-type completion, forwarding the real callback once and never resending. Positive drain requires the same actual model calling-card/creator proof as this callback. No-callback work remains held too. Russell reported his exact-head selected native helper/Werror fixture PASS for those fences and positive drain. These dependency results are peer-reported, not independently rerun here.

Credits may conservatively remain held until teardown even after later model reconciliation clears a marker. This deliberately does not bypass the bounded source owner or automatically replay a potentially accepted create. Parent must retain both prerequisite commits; the source count argument does not hold for a helper version that releases unknown credits.

## Exact validation and history

At source `37c4d2fbf055b482ee1cf0b379b27cf7a5d4f4ff`, ran `python3 -I -u -X cpu_count=1 scripts/check/run.py --only friend-card-caller-admission --only win-macros`, absolute nice19, serial, timeout180, disk TMPDIR `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-friendcards-caller-tmp`. **2 PASS, exit0, no warnings**. Final log `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-friendcards-caller-focused-final.log`. `git diff --check` PASS before the source commit.

The fixture extracts the exact production caller, callback, existing marker helpers, LLInventoryCallback, LLPointer class, and LLRefCount class/default constructor/destructor. It does not substitute std::shared_ptr for intrusive callback ownership. Model lookup and the typed root are inert boundaries; two test credits force local pressure, while actual production quota proof belongs to Russell's dependency/native fixture. Coverage: every root refusal code with no synthetic callback/capture, callback allocation and marker-node OOM, model-query OOM before submit and during held reconciliation, normal deferred completion under allocation poison, synchronous normal/null, missing/foreign/wrong-type holds, pressure rollback, no accepted-null replay, duplicate callback, destroyed owner, missing parent, manager not ready, cached creator set and real later model reconciliation.

First fixture compile included unrelated LLPointer Boost hash specializations without their namespace dependency; the check was corrected to extract the actual instantiated LLPointer class, with those unused hash adapters excluded. The second focused run passed, and the final run after adding explicit model-query OOM coverage also passed. Logs `net-1734-friendcards-caller-focused-1.log`, `...-focused-2.log`, `...-focused-final.log` are in the same net-epic cache directory. No assertions were removed, no interrupted/timed-out/killed check, no foreign process stop or restart.

No full source suite, native/viewer build/run, GPU/AMD host, production traffic, push/tag, external ticket write or #1735 trial change was performed. Parent owns the final combined source/native gate. Runtime calling-card/name-cache/server/UI behavior and throughput/latency remain unmeasured; no live network win or default promotion is claimed.
