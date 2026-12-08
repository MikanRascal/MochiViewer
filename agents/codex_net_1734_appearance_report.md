# #1734 appearance and wearables — frozen source handoff

Final own production SHA: `b87bcbf86686af9f66da1cc6a63f8abfaa92c15c`.
Branch/tree: `net/1734-appearance`, `agents/worktrees/net-1734-appearance`, from `b76c6a226c`.
Production and tests are frozen. Parent reports the final correction imported as `5b5ded54f2`; its final census and combined full-source gate are resuming. This is source READY for parent integration, with final combined/native acceptance owned by primary. No further source/test work is scheduled absent an actual reported failure.

Same assigned worker; no descendants. Read owned CODING_RULES and applicable sanitized audit/ticket material. No private audit section was used or reproduced. No foreign worktree production edits, viewer build/objects, viewer execution, GPU/remote-host work, live production writes, push/tag, or Forgejo writes. Earlier experience UI/consumer/container work was published before this assignment and remains separate.

## Own ordered picks

These are own source/test picks, not a replacement baseline. Primary has already imported them; after its `326076f428` the only required new pick was the last correction, now imported as above.

1. `e43ad590ab86890834e6b0c920716d3838632049` — typed whole item-wear source/API.
2. `06abcd7b5f351c6153d59800a3565a4c3b301ed9` — test-only lazy Boost-helper discovery fix.
3. `c7abd20f7905b89455b2528e37182a0ad5c77a42` — bounded creation and confirmed Save As replacement.
4. `5b3d475861fc99b594188f43c897de8bf4c3f4c3` — ordinary saves, missing-item fallback, whole standard-wearable cursor.
5. `117e3e474eb233c3477495ea117bc2eac19b5023` — optional COF refresh owned by the same save source.
6. `9c874055291b82471158017c4ccce920f40bf77a` — bounded appearance batches and staged paired ordering swap.
7. `6f0be43a91b191449a6d6005fccfc94c967e5aa8` — category/copy/deferred-COF phases and explicit continuations.
8. `a45f8344db35355262c333f9e8fee66ef998f873` — recovery-create source and both read-helper closures.
9. `b87bcbf86686af9f66da1cc6a63f8abfaa92c15c` — actual remaining duplicate-asset update in `LLWearableHoldingPattern::onWearableAssetFetch` (not `handleLateArrivals`).

Report-only checkpoint `63ebf8d6b5` is superseded by this report; no source dependency on it.

Dependencies already present in primary: category-wear source `8cbff0b9d1219fb857d91658e6d1d00602e73fad` (own imported equivalent `a4379a282741f2ed8f0ae76d3d303dd3d785e814`) before e43; Gauss attachment child `fe48701ec9e75b1bfc7cdfa13220adc47f88111d` and confirmation API `e4805e024c` (own equivalents bdc633139b/0099db4d93). Gauss's mandatory registered-handler/UUID-alias follow-up is `02b222b3d0ee61beb3f0e9071874a8cf85df1671`. Do not duplicate primary's equivalents or revert its later compatibility/contracts/compile fixes. Existing base contains the published LLAdmission/callback-byte contracts. Gauss reports final two category-drag caller adaptation `dd0789137fd5f2a6beb3730d64340d4fd7f89e0a`, a separate owner pick, compatible with the final API.

## Changed paths

Production scope is exactly:

- `indra/newview/llappearancemgr.cpp`
- `indra/newview/llappearancemgr.h`
- `indra/newview/llagentwearables.cpp`
- `indra/newview/llagentwearables.h`

Own canonical fixtures/checks:

- `scripts/check/appearance_items_source_fixture.cpp.in`
- `scripts/check/appearance_mutation_source_fixture.cpp.in`
- `scripts/check/wearable_inventory_source_fixture.cpp.in`
- `scripts/check/checks/appearance_items_source.py`
- `scripts/check/checks/appearance_mutation_source.py`
- `scripts/check/checks/appearance_wear_admission.py`
- `scripts/check/checks/wearable_inventory_source.py`

Owned committed and shared report path: `agents/codex_net_1734_appearance_report.md` in the own tree and primary workspace respectively. The old category-wear fixture is superseded by the canonical mutation-source fixture; its check now executes the typed source rather than assuming the old void adapter owns work.

## Behavior and bounds

Whole intent is accepted into an owning source before advancing a producer cursor. Typed entries borrow their original callback/payload on refusal. Native operations receive weak, guarded receipts; terminal NULL/timeout is a held uncertainty requiring verification, never an automatic network retry. Explicit source Retry resumes only refused/unsent work. Fixed callbacks and logs contain no newly captured PII or capability URLs. Caller-supplied owning callback graphs use the published trailing byte declaration; zero is for fixed/nonowning graphs.

- Item wear: 8 sources, 32 MiB aggregate, 1024 IDs/source; actual vector capacities and declared callback graph charged. Confirmed library UUID and each removal/link cursor survive later Busy. Attachment work uses Gauss's typed UUID admission and human-confirmation receipts.
- Appearance mutation: 32 sources, 32 MiB aggregate, 1024 rows/source; actual row/vector/string/LLSD capacities and owned snapshot strings charged. First-member leases release last. Completed phases reuse their own slot, so a full table cannot deadlock all parents waiting for a child slot. Generation/row/terminal guards reject stale or duplicate receipts.
- Wearable creation/save: 32 sources, 16 MiB aggregate; original copy, callback and at most1024 old COF link IDs retained. Save As and optional ordinary-save refresh confirm the replacement link before removing the exact old-link snapshot. Ordinary save keeps its asset/cursor across local refusal; missing-item creation fallback remains. Standard creation retains one fixed type mask and reserved ID vector; no inventory producer runs from its callback destructor.
- Recovery: one latest derived owner with fixed WT_COUNT records, weak lifetime, confirmed UUID retained across link refusal. Superseded derived tracking can be discarded; native admitted inventory writes remain core-owned. No new retry queue or per-failure idle registration.
- Final duplicate-asset correction: the existing found row retains the original cache handle, one prepared cache copy and fixed weak callback, with a1024-preparation bound and three-allocation-attempt pause. Source refusal leaves the original found data and inventory unchanged. Existing MutationSource.Update owns the immutable inventory snapshot; real native receipt precedes local model publication and found-data commit. Local publication allocation failure cannot replay the admitted update. Weak callback re-finds item/original-asset/prepared identity rather than retaining a list-node address.

Paired clothing-order writes use clones and commit both native admissions before publishing either local inventory item or moving the avatar layer. Category/read callbacks revalidate category completeness; a failed read wakeup never becomes an empty outfit or false not-found. Both legacy read helpers retain the callback in a bounded read source when the typed getter refuses, preserving the UDP COF observer reset after source acceptance.

## Targeted validation

Final correction command, nice19, CPU45, bounded serial180s, owned disk TMPDIR:

```
python3 -I -u -X cpu_count=1 scripts/check/run.py --only appearance-mutation-source --only wearable-inventory-source --only win-macros
```

**3 PASS, exit0**, no final warnings. Log: `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-appearance-duplicate-final.log`. `git diff --check` passed before commit.

The preceding a45 snapshot passed **5 checks, exit0**: appearance-mutation-source, appearance-wear-admission, appearance-items-source, wearable-inventory-source, win-macros. Log: `/home/bryan/.cache/slipstream-build-tmp/net-epic/net-1734-appearance-last-source.log`. Earlier API attachment checks also passed; those are previous receipts, not a claim they were rerun after the final correction.

Fixtures compile actual production declarations, field layouts, source/controller/receipt/cleanup bodies and selected producer bodies. Final coverage executes the full actual `onWearableAssetFetch` duplicate block and prepared-source helpers, and separately executes actual MutationSource.Update snapshot admission, native Busy/receipt handling, deferred model publication and publication OOM without resend. Explicit boundaries include the inventory/model/avatar/cache/asset upload, clock/UI, LLPointer representation and native transport helpers. Recovery fixture combines the actual caller with actual wearable-source creation; actual COF mutation is exercised in its companion fixture. Category success uses an explicit existing COF-model-builder boundary whose child acceptance is real production source admission. These are standalone production CPU proofs, not a whole-viewer or server/runtime proof.

History is not hidden: new fixture setup initially failed on Python syntax, absent timer/const/enum/mock interfaces, legacy-comment extraction, a derived-to-base temporary refcount observation, LLSD{} selecting a mock null-string assignment, and existing signed-loop/initializer-order warnings exposed by Werror. The new full-block fixture initially lacked mock UUID streaming; corrected. Final runs above passed. A temporary standalone ASan fixture diagnosed the mock LLSD null assignment; no viewer code ran. No #1734 full-source stage was run or interrupted by this worker. No duplicate final full suite was launched.

## Risk, owner checks and measurements owed

Source READY is qualified by primary's final combined full-source check, final regenerated caller census and real configured-library gate. Parent reported prior combined/native foundations passing; its final gates were paused for the actual duplicate-asset finding and are resuming at the final import. This report does not claim those gates have finished.

Inventory phases are more serial than the original optimistic loops; runtime throughput, source residence, UI latency, real server callback/error behavior and steady-state/peak memory remain unmeasured and owner-owed. Prepared wearable assets live in the existing globally-owned wearable cache; queue ledgers account owned inventory snapshots/rows and declared callback graphs, not cache/asset residency. No independent progress is promised while the main CPU thread is blocked. Real viewer/network measurements and runtime acceptance remain owner work under the source-only constraint.

Parent should retain its existing callback ABI, category fixes, attachment follow-ups, compile fixes and consumer adaptations while integrating these own-only picks. No pending permission or foreign-file ownership dependency remains. Production/tests remain frozen; report-only completion follows.
