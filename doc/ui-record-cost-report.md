# UI record CPU cost: source investigation and review packet

Worker: one `gpt-6.1-sol`, reasoning `high`, confirmed from this session's runtime
metadata. No descendants. Branch `perf/ui-record-cost`, owned worktree
`agents/worktrees/ui-record-cost`. Base: `a09ddb70a8905bc9794f66099b4d21554657f1ab`.

This removes two reproduced backend costs and adds attribution for the owner live
run. It does **not** establish how much of the reported 2.4–2.8 ms these costs
explain, or establish an after-change viewer CPU time. No viewer build, viewer
object, GPU run, testbox, push, tag, tracker action, thread migration or background
work was used. No Settings/controller or global kit/menu behavior was changed.
The primary coordinated the generic native window seam; it reviews and relays the
result because `HERDR_ENV` is unavailable in this worker.

## Historical measurement versus present evidence

The owner brief establishes Settings CLOSED, `vk_uiRecord` about 2.4–2.8 ms,
`vk_uiBuild` about 0.3 ms and GPU UI about 0.005 ms. Only pertinent `SECTIONS avg`
lines were read from the supplied private log. Three samples in that range were:

| UTC time, 2026-11-25 | vk_uiRecord | vk_uiBuild | display_total | vk_hudText |
| --- | ---: | ---: | ---: | ---: |
| 10:35:35 | 2.444 ms | 0.343 ms | 7.533 ms | 0.065 ms |
| 10:36:56 | 2.645 ms | 0.376 ms | 7.117 ms | 0.063 ms |
| 10:39:47 | 2.528 ms | 0.380 ms | 7.728 ms | 0.073 ms |

These lines contain no new subdivisions and do not independently encode window
visibility. They support the scale of the historical problem, not a new live
before/after comparison. No chat, names or other private log contents are reported.

## What the section actually spans

`indra/newview/vkgfx/llvulkancontext.cpp:6561` wraps `gVK.recordFrame`, including
classic batch replay and the external RmlUi recorder at the batch stream's marker
(`:6549`). Classic draw/build work runs earlier under `vk_uiBuild` (`:5744`).
The RmlUi host's model sync, conditional Context Update/Render, list sealing and
Vulkan record all happen within the external callback, hence within `vk_uiRecord`.

The native framework entry is `SSNewUIWindows::sync`, not a `draw` method.
`ssnewuiwindow.cpp:681` closes the document and removes its window from `wins`
(`:703`); dispatch walks those remaining windows (`:758`). There is no source
basis for a closed Settings sync skip. Generic dispatch, event processing, reopen,
media wakeup, pending document destruction and classic overlay visibility gates
remain intact. Focused input deliberately requests captures for its caret in
`ssnewui.cpp:1072`; this patch does not suppress those updates.

Compiled geometry already exists: `ssrmluivk.cpp:1285` copies new compiled vertices
and indices into the retained pool; `:1327` records handles rather than uploading
all vertices again on every replay. Geometry and full display-list caching were
not missing, so no extra cache bypasses RmlUi invalidation.

## Demonstrated causes and fixes

1. **Draw × texture-table scan when sealing a changed list.**
   The old `SSRmlUiVK::end` searched all 128 local textures for every Draw/Mask
   record's world bindless slot. It now records the validated generational texture
   handle once in `RenderGeometry` (`ssrmluivk.cpp:1367`) and resolves that handle
   directly during sealing (`:1234`). The local index is obtained only after
   generation validation. A missing identity fails the capture rather than indexing
   an invalid slot. The GPU DrawRecord, atlas/external identity, flip flag, mask
   bits, action boundaries, compiled geometry and painter order stay unchanged.

2. **Descriptor invalidation from a temporary retention-flag transition.**
   `begin` used to increment revision for every retained texture while clearing its
   capture flags, even if `end` retained exactly the same resources again. That
   caused descriptor allocation/writes on an otherwise unchanged capture. Clearing
   those flags (`ssrmluivk.cpp:1174`) now preserves revision. Snapshot lookup
   (`:609`) additionally compares the final local generation membership for every
   live or retained texture. Snapshot creation stores that membership (`:663`).

   Membership alone is **not** the identity contract: backing/lease/sampler are
   immutable within a Texture generation; image/external creation (`:573`, `:1410`),
   live-handle release (`:300`) and actual retirement (`:1106`) still revise the
   descriptor namespace. Generation validation distinguishes local-slot and raw
   Vulkan-handle ABA; the host lease has its own generation. A replacement view
   arrives as a new generation. Sampler creation is per backend, with no in-place
   mutation API. Device recovery creates a fresh State and empty snapshot table,
   even if local generations or raw handles repeat. Any future in-place backing or
   sampler mutation must revise the namespace too.

   Every cache hit still updates snapshot use and pins **all** descriptors through
   the new submitted serial (`:596`). Snapshots in flight cannot be overwritten;
   the four-entry limit and allocation failure behavior remain. Geometry and dead
   textures retain their last-use/completion checks. The fixture tests these rules
   using a simulated texture host; actual GPU lifetime validation remains live work.

The additional bounded storage is 64 KiB of CPU texture handles per backend plus
2 KiB of snapshot memberships; snapshot lookup constructs a 512-byte stack key and
checks at most four fixed arrays. No per-frame heap allocation is introduced. The
removed scans and descriptor rewrites are eliminated, not moved to another thread,
pass, queue or background batch. Existing list/pool uploads are not duplicated.

## CPU fixture evidence and exact count definition

`scripts/check/ui_record_fixture.py` extracts production State, handle validation,
pool allocation, Compile/RenderGeometry, masking, begin/end, snapshot, texture
creation/update and collection from `ssrmluivk.cpp`. The harness substitutes RmlUi
value types and Vulkan/device/texture-host sinks; it does not build or run a
viewer, software renderer or Vulkan device. Production control flow is preserved.
No CPU fixture milliseconds were measured: operation counts are the new measured
performance evidence; whole-viewer and RmlUi layout/font timing remain unavailable.

| Scenario | Before fixes | After fixes |
| --- | ---: | ---: |
| Seal 4,096 draws, alternating two live atlas/external textures | 536,576 texture-array access calls | 8,192 texture-array access calls |
| Second unchanged capture + snapshot | 1 descriptor allocation, 1 descriptor written | 0 allocations, 0 descriptors written |

A **texture-array access call** is one call to the fixture's instrumented
`textures.operator[]`, not one comparison, instruction, memory transaction or time
sample. Other arrays, pointer dereferences and range iteration are not counted.
For this sparse two-texture fixture, the old loop makes 128 generation accesses,
two lease-slot accesses and one retained write per draw: `131 × 4096`. The new
validated lookup makes two array accesses per draw: `2 × 4096`. A single bounded
handle store is added during RenderGeometry. The table does not claim a wall-clock
speedup or a 128-fold reduction in comparisons.

The unchanged-capture count uses CPU sinks for actual `vkAllocateDescriptorSets`
and each descriptor passed to `vkUpdateDescriptorSets`; it counts descriptors,
not update API calls. Content-only atlas append preserves the backing while
changing pixels; it still needs no descriptor rewrite. Final retained membership
removal requires a different snapshot even without an intervening revision change.

Before-change production code from diagnostics commit
`c986325ad94daecf136ddac484294a5d52d73091` passes identity/lifetime/bounds checks,
then exits 1 on the scan assertion; running `--unchanged` separately exits 1 on the
rewrite assertion. Both pass after the fixes. Old and new runs use the same extractor and harness, not a copied optimization
algorithm.

Additional passing cases: exact sampled texture sets for atlas/external and mask
actions, Y flip/inverse/intersection flags, released geometry/texture temporaries,
serial pinning on reused snapshots, retirement only after completed use, no viewer
image destruction, changed image/view, release/reacquire, local and bindless slot
reuse with repeated raw handles, new backend epoch with repeated local generation,
explicit backing/sampler revision, four in-flight snapshot refusal, descriptor allocation
failure, exhausted geometry/texture/action/draw capacities, generation exhaustion,
invalid indices, stale geometry generation and an in-flight list ring.

## Diagnostic names, nesting and owner live verification

Enable `RenderVKSectionLog` and allow a frame for the detail flag to latch, then
collect several five-second windows with Settings closed and stable camera/input.
Repeat with Settings open. Scopes use the existing LLVKHitch slot/parent recorder
and Tracy macro integration. Logging/watch disabled means no clock read, slot
lookup or allocation from the new detail scopes. Primitive callbacks only add
fixed integer counters, published once per successful capture. No per-element
scope clocks or dynamic/private section names are introduced.

| Section(s) | Meaning and expected comparison |
| --- | --- |
| `vk_uiRecord` | Inclusive total; compare directly with historical 2.4–2.8 ms. New live time unavailable. |
| `vk_uiClassicVertices`, `vk_uiClassicRecord`, `vk_uiClassicRetire` | Classic VBO preparation, replay and deferred retirement. No optimization to these phases claimed. |
| `vk_uiRmlHost` | Inclusive external callback. Its own time excludes its directly timed children. |
| `vk_uiRmlHostCollect`, `vk_uiRmlRecordCollect` | Distinct collection calls, so collection is not subtracted twice from the host. |
| `vk_uiRmlSync`, `vk_uiWindowSync`, `vk_uiSyncChat`, `vk_uiSyncSettings`, `vk_uiSyncInventory`, `vk_uiSyncPeople`, `vk_uiSyncOther` | Models and per-window sync dispatch. Closed Settings should produce no Settings dispatch work. No specific time reduction claimed here. |
| `vk_uiRmlBegin`, `vk_uiRmlUpdate`, `vk_uiRmlRender` | Capture setup, the explicit host Context Update/layout, and Render/geometry callbacks. Their live split was previously unavailable. |
| `vk_uiRmlSeal` | Interface retention/pool/list bookkeeping; expected to reduce on capture frames after removing the draw × texture scan. Magnitude awaits live. |
| `vk_uiRmlRecord` | Inclusive backend record. |
| `vk_uiRmlTextures`, `vk_uiRmlUpload`, `vk_uiRmlCommands` | Descriptor snapshot/pinning, pending texture upload, aggregate action command recording including masks/scissor/texture sampling. Expect fewer descriptor allocations/writes on otherwise unchanged captures; no numeric ms prediction. |
| `vk_uiClassicOverlays` | Existing early-visibility-gated classic overlays, under UI build, not RmlUi record. |
| `vk_uiNameTagsBuild`, `vk_uiHudTextBuild`, `vk_uiNameTagsRecord`, `vk_uiNameTagsAtlas` | Nametag/HUD build and world/pre-HUD/FG atlas recording. These can be outside `vk_uiRecord`; do not add them to it. |

Counters: `vk_uiRmlCaptures`, `vk_uiRmlCompileCalls`, `vk_uiRmlPoolBytes`,
`vk_uiRmlGeometryCalls`, `vk_uiRmlScissorCalls`, `vk_uiRmlMaskCalls`,
`vk_uiRmlReplays`, `vk_uiRmlDraws`, `vk_uiRmlActions`,
`vk_uiRmlDescriptorAllocs`, `vk_uiRmlDescriptorWrites`. Compile bytes count mapped
compiled-geometry writes, not GPU transfer bandwidth. Scissor/mask counts are
callback/action volume, not individual timed subsections. They contextualize the
aggregate Render/Commands phase without adding clocks per primitive. Compare
phase time with capture/replay counts, since section averages include frames with
zero calls. Unchanged replays should have zero captures/compiles/pool bytes; an
unchanged forced capture should stop producing descriptor rewrites after warmup.
New texture membership/content, pending atlas updates or focused caret captures
are real changes and must remain observable.

All scope times are **inclusive**. Do not sum `vk_uiRecord` with RmlHost, Render,
backend Record and their descendants. Own time is inclusive parent time minus
its **direct**, nonoverlapping timed children; leave uninstrumented callback time
inside Render own. The recorder keeps the first observed parent for a name.
Collection was split by caller to respect that rule. Existing section logging
omits timed averages below 0.01 ms and zero counters, so an absent field is not
proof that the function was never called. Compare total `display_total` as well
as `vk_uiRecord`, to verify cost has not appeared elsewhere.

Owner checks still required: live subdivision and total CPU before/after on the
same scene; Settings close/reopen; chat input/caret/new messages; menu/hover/scroll;
atlas/font growth and new glyphs; UI scale/display resize; external image replacement;
mask clipping and classic overlays; repeated device recovery; renderer validation
for submitted resource lifetimes. No live graphics correctness or GPU validation
result is claimed from these CPU fixtures.

## Validation and commits

- `python3 -I scripts/check/run.py --stage source`: exit 0, **175 checks passed**
  in both the initial diagnostics run and final implementation run. One existing
  WARN: `framegen-local-id` was not run because no local application ID is present.
- `python3 -I scripts/check/run.py --only ui-record-cost`: passed the disabled scope
  fixture and extracted production recorder fixtures.
- The extracted production recorder also passed standalone AddressSanitizer and
  UndefinedBehaviorSanitizer (`-fsanitize=address,undefined`) with all current cases.
- The two cost assertions fail against the before-change production code and pass
  after the fixes; identity/lifetime/bounds cases pass in both versions.
- `git diff --check`: passed.

Local proof logs: `/tmp/ui-record-cost-source-final.log`,
`/tmp/ui-record-cost-fixture-before.log`, `/tmp/ui-record-cost-fixture-after.log`,
`/tmp/ui-record-cost-fixture-asan.log`. These contain check results and numeric
fixture counts, not private viewer log contents.

- Diagnostics: `c986325ad94daecf136ddac484294a5d52d73091`.
- Diagnostic caller accounting/counters: `e1f3c8ae9f9b8548d60d875c2ef0597b459dd82d`.
- Production fixes and CPU fixtures: `d151e687b026dd1d4bb28acad0797a2998576478`.
- This report is a separate documentation commit; the final report/branch HEAD is
  recorded in the shared `agents/codex_ui_record_cost_report.md` handoff.

Changed files relative to the pinned base:

- `indra/newview/llappviewer.cpp`
- `indra/newview/ssnewuiwindow.cpp`
- `indra/newview/ssrmluihost.cpp`
- `indra/newview/llvkhitch.h`
- `indra/newview/vkgfx/llrendervk/llrendervk.cpp`
- `indra/newview/vkgfx/ssrmluivk.cpp`
- `scripts/check/checks/ui_record_cost.py`
- `scripts/check/test_ui_record_scopes.cpp`
- `scripts/check/ui_record_fixture.cpp.in`
- `scripts/check/ui_record_fixture.py`
- `doc/ui-record-cost-report.md`
