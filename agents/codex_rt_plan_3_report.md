# rt-plan-3 report — BLOCKED on Settings round 3 integration

Renderer implementation is complete at `466800a017f069f2d067e992e7180b49b60e1e02`. The final relay SHA also includes the subsequent report/metrics commit. **Native Settings integration remains blocked; do not treat this branch as READY.**

Confirmed worker model: **gpt-6.1-sol / high**, independently verified from this worker's turn metadata. No descendants were created. Branch/worktree: `rt-plan-3`, `/home/bryan/Documents/git/slipstream/agents/worktrees/rt-plan-3`, from pinned `mega-1106` **`8f23d3be51e5d98122753cd4778370d026fdce1a`**. Other worktrees were read only.

Full brief, referenced kernel-unification plan, unit 1 and unit 2 reports (including not-done and dead-code lists), big-pipeline inventory, and coding rules were read before implementation. The brief was checked again before handoff; no addendum changed the scope.

No viewer build, viewer object build, viewer/GPU/testbox run, push, tag, or generated `vk_*_spv.h` commit was performed. Steps 6–8 and the medium/LUT work remain later units.

## Exact ordered implementation commits

```text
5a1639d5ac7b664e8cd0f7a415a5ae009e6dd529 rt-plan-3 1b-a: retire fused desktop GI and hold completed history
ab3520dd58646902a39d809d146ec64ed85961de rt-plan-3 1b-b: compile COMBINE only for explicit split debug views
7b243b33f732bbe851bed253a10435ede0541c5c rt-plan-3 step 4: generate dense mirrors through the reflection wavefront
48caf421fa9565d9f68ed1d208a3ca54fde3c69e rt-plan-3 step 5: share binned GI and reflection hit stages and scratch
466800a017f069f2d067e992e7180b49b60e1e02 rt-plan-3 dead code: retire mask readers and mover-exact plumbing
```

The dead-code commit also contains fixes found by final validation: pass 15's blend-cone extent must not use the reflection ray-length helper; the shared arena's 12 bin lists require 192 bytes per four entries, not 48; mirror placeholders require a layer/extent guard; record diagnostics retain their frame/tag arguments. The CPU arena fixture now executes the production byte-size function against the shader's address range. Cherry-pick through the final implementation commit, not an intermediate checkpoint.

## Concrete integration blocker

The renderer and settings XML now remove `RenderVKProjStochastic` and `RenderVKRTShadowMerge`; their behavior is always enabled whenever the RT shadow path is applicable. The legacy controls/getters and live test-control toggles were removed consistently.

The generated native Settings files still contain these retired settings:

- `indra/newview/llnewuiprefscatalog.h`: both switch rows.
- `indra/newview/llnewuiprefslayoutdata.h`: the stochastic-projector master switch and timer ownership.
- Their input `scripts/ui/settings_layout.py` still treats the retired stochastic switch as a feature master and includes the retired merge switch. The frozen `design/prefs-options` placement audit rejects removal of `ProjStochastic` and `RTShadowMerge` from the legacy XUI inventory.

Settings round 3 must reconcile those retired controls/audited placements, choose the remaining feature owner, and regenerate the catalog/layout. The brief explicitly prohibits this worker from editing `llnewui*` / `llrmlui*`; none were changed. Restoring ignored renderer switches would recreate the mixed state. The two expected integration failures are `newui-prefs` and `rt-plan-deleted`. This blocker was raised during work in the shared report and commentary while independent work continued.

## Per-step result

| Step | Status | Implementation and consumer contract |
| --- | --- | --- |
| 1b-a | done | Desktop fused GI module and pipeline deleted; `RenderVKGISplitKernels` deleted. Split readiness gates replace the fused gate. No fresh recording means no denoiser begin/tail, no parity advance, no false history publication. Readers retain the last completed IN/OUT and parity across repeated skips. Combined SURF continues advancing, so held GI disables the overwritten-normal test. Slot 9 was refilled, then preserved as shared LIGHT's GI identity. VR GI keeps its separate trace until step 7. |
| 1b-b | done | Ordinary feature failure and record-time missing light-prep lists use uber. COMBINE remains **lazy explicit-debug-only**, selected only for the split signal views: RT density 28, denoiser debug, GI debug, cache-specular debug. Pending COMBINE uses uber; its admitted async job is joined/harvested before destruction. Its spec-set slot and startup creation/readiness dependency are gone. View 32768 is deleted. |
| 4 | done | `DeferRtMirror`, its pipeline/layout/set/pool and standalone recording removed. Mirror receivers generate a dense prefix in the existing reflection TRACE, with perfect specular rays and mirror quality. The shared signal gets a dense result layer per eye; forward/water/BASE consumers read it via draw binding 72. Ordinary and partial reflection shares retain their own results. Mirrors are **absent when mark/list generation does not run**: uber, lit-debug twins, VR world-cache GI, compiling/absent resources. Old pixels are cleared/invalidated; placeholders return environment. RT mode requires RT reflections: disabled reflections select the existing desktop planar path and disable stereo mirrors. |
| 5 | done | One generic binned MISS/MAT/LIGHT pipeline set for GI and RT, no consumer specialization. Five classes: terrain, water, PBR mesh, legacy/fullbright mesh, rigged. RT separates ordinary/mirror bins and misses; GI uses the same programs and its consumer epilogue. Runtime data retains arrival normals, point budget, hashed GI versus stratified reflection picks, exact mirror budget, cache/probe policy, weather, haze, clamps, transmission and result publication. Removed RT MAT/LIGHT, GI MISS/HIT-MAT/HIT-LIGHT, live GI queue REQ/resolve/WALK and host scheduling/allocation. One physical transient arena aliases GI, projector and reflection records after GI's kept prefix. |
| unit-2 dead code | renderer done; integration blocked above | Removed shadow-mask readers, b31–34 placeholders/layout entries, dormant VR-point block, mover-exact pass-15 jobs/cull/fold, mover TLAS reclassification/b29 and consumer b17, mover buffers/readback/probes, dead pass-2 main, constant reflection-half plumbing, dead VRAM ladder rungs and old timer prefixes/path text. Kept active moving-caster evidence, adaptive/exact-specular sampling and negative merged-shadow state encoding. |

The historical `indra/vqbench` queue benchmark has an explicit retirement error at configuration/generation; its removed queue record contract cannot produce meaningful A/B results. Historical sources are retained. It was not built or run.

## Pipeline and module ledger

| Family | Before | After | Delta |
| --- | ---: | ---: | ---: |
| GI/RT hit + queue generic VkPipelines | 8 (RT 2 + GI 3 + GI queue 2 + WALK 1) | 3 | **−5** |
| Desktop fused GI generic pipeline | 1 | 0 | −1 |
| Standalone RT mirror generic pipeline | 1 | 0 | −1 |
| COMBINE ordinary generic pipeline | 1, plus optional clock twin | 0 | removed from user path |
| COMBINE per specialization key | 1 | 0 | −1/key |
| COMBINE explicit debug | existing family | one chosen format/clock module on demand | no ordinary compile |
| Beacon physical pipelines, all enabled | 11 | 10 | −1; **11 logical IDs preserved** |

No consumer-specific HIT specialization objects were added. Stage and view specialization remain distinct concepts: all three shared programs use the active view count. RT and GI TRACEs remain generators; forward/pre-trace/probe/VR consumers retain their later-unit paths.

Beacon IDs remain 1–11. Slot 1 is reflection LIGHT, slot 9 GI LIGHT; one binary/object stamps the correct runtime ID. Slot 3 is refilled with shared MISS. Mode 2 remains reflection LIGHT + TRACE (IDs 1/4); it does not instrument GI LIGHT. No renumbering. LIGHT retains `CLEAN_RT_LIST` hard-bounded query loops, query budgets, guard statistics, index clamps and the original shadow hardening.

Measured **generic hit/queue SPIR-V total: 739,881 → 582,817 words (−157,064)**. This includes every old generic hit/queue module and all three replacements; MISS's reflection blend tail is included. The total embedded inventory, including clock/beacon/other variants, is **502 / 24,082,188 → 494 / 21,961,393 words**, **−2,120,795 words (−8.81%)**. No cost was excluded by renaming a batch. Four COMBINE modules remain embedded: 1,200,092 → 1,042,644 words after dead-code removal; their ordinary pipeline creation is removed.

### Removed and replacement modules (measured words)

Counts below compare pinned base to final source; they are not measurements of each intermediate commit. Final retained-module shrinkage includes the dead-code sweep.

| Module | Base words | Final words |
| --- | ---: | ---: |
| `kWorldDeferRtMirrorSpv` | 373,937 | deleted |
| `kWorldDeferGiTraceBcSpv` | 344,516 | deleted |
| `kWorldDeferGiTraceSpv` | 335,336 | deleted |
| `kWorldDeferRtSplitLightBcSpv` | 213,066 | deleted |
| `kWorldDeferRtSplitLightSpv` | 207,416 | deleted |
| `kWorldDeferGiSplitHitLightSpv` | 128,017 | deleted |
| `kWorldDeferRtSplitMatSpv` | 106,705 | deleted |
| `kWorldDeferGiSplitHitMatSpv` | 103,789 | deleted |
| `kWorldDeferGiSplitHitLightVq2Spv` | 68,654 | deleted |
| `kWorldDeferGiSplitMissSpv` | 62,970 | deleted |
| `kWorldDeferVisWalkBcSpv` | 42,026 | deleted |
| `kWorldDeferVisWalkSpv` | 39,596 | deleted |
| `kWorldDeferGiSplitHitReqVq2Spv` | 22,734 | deleted |
| `kWorldHitLightBcSpv` | — | 300,587 |
| `kWorldHitLightSpv` | — | 291,972 |
| `kWorldHitMatSpv` | — | 159,274 |
| `kWorldHitMissBcSpv` | — | 135,890 |
| `kWorldHitMissSpv` | — | 131,571 |

The generator deltas are included in the aggregate: GI TRACE 34,290 → 34,737; RT TRACE 108,581 → 115,279; their beacon twins 36,183 → 36,630 and 111,805 → 118,502. New runtime classification, dense mirrors and bin publication account for growth. Complete before/after and changed-module tables are committed in `agents/rt-plan-3_metrics/`; every manifest variant is counted. The shared report’s attachments are in the owned [metrics directory](/home/bryan/Documents/git/slipstream/agents/worktrees/rt-plan-3/agents/rt-plan-3_metrics/).

## Startup / first-frame peak: measurement versus static inference

**No actual startup, first-frame CPU/RSS/VRAM peak, Vulkan driver compile time, or GPU frame-time measurement was taken.** No before/after speedup or memory-peak saving is claimed. Shader word counts were measured with `glslc`; phase membership below is inferred from source and the startup inventory.

| Static proxy, largest applicable module | Before | After |
| --- | ---: | ---: |
| Login/first-frame inventory, WaterFrag | 435,233 words | 426,801 words |
| RT upgrade without optional beacons, DeferRtFwd | 574,477 | 574,477 |
| RT with full optional beacons, DeferRtFwdBc | 584,927 | 584,931 |
| Largest module anywhere, lazy ProbeRt | 709,688 | 709,688 |

COMBINE stops ordinary compile work, fused GI and standalone mirror compilation disappear, and shared stages reduce aggregate words/objects. These facts do **not** demonstrate a lower driver-memory peak. Shared LIGHT itself is 291,972 words, its beacon twin 300,587. Forward/pre-trace/probe/VR kernels and medium-heavy modules still dominate parts of the inventory. Driver scheduling and allocator effects require parent/owner measurements later.

## Arena and runtime cost accounting

The shared allocation is `max(GI end, projector end, reflection end)`; projector/reflection transient ranges begin after the aligned GI kept prefix. Capacity changes are requested while recording and applied before command buffers. Relayout waits for users; barriers order transfer header resets, TRACE publication, MAT→LIGHT and consumer handoff, including lagged GI. Reflection headers/indirect dispatches use the view's buffer offset; BDA includes that offset. Payload is eight uvec4 = **128 bytes/ray**. Twelve bounded bin lists cost **48 bytes/capacity ray**, plus 192 header bytes; GI prefix is `16 * (8 + 7 * ceil(texels/4))` bytes, then 96-byte records.

For a **full-screen dense mirror at 3840×2088, ordinary fraction 0.25, GI scale 0.5**, source/CPU sizing gives:

| Model only | Desktop (1 view) | Stereo (2 views) |
| --- | ---: | ---: |
| Dense mirror rays | 8,017,920 | 16,035,840 |
| Requested records including ordinary share | 10,022,400 | 20,044,800 |
| Reflection arena incl. bin lists/header | 1,763,942,592 B | 3,527,884,992 B |
| GI kept prefix | 56,125,568 B | 112,251,008 B |
| Reflection end incl. aligned prefix | 1,820,068,288 B | 3,640,136,128 B |

Those are requests/layout envelopes, **not observed allocations or peak VRAM**. The projector end may dominate under another configuration. A refused RT-only growth keeps the previous arena and logs the actual clamp; dense rays are admitted first, then ordinary rays. A joint layout refusal drops unavailable client views: GI holds history, RT has no new signal, projector takes its fallback. Retried after backoff. A frame awaiting its first arena may use environment until the next frame's allocation. Smaller layouts release excess backing at frame start unless pressure keeps an existing larger allocation. Allocate-before-release can transiently require both old/new backing; refusal remains a clamp.

The dense signal plane is still 8 B/pixel, replacing the standalone mirror's result storage: **no mirror-image VRAM saving is claimed**. Ray-list capacity doubles to 128/tile, adding about 4 B/render pixel. Dense signal validity is cleared each recording. Binning adds dispatch/header/list traffic: GI uses MISS + 5 MAT + 5 LIGHT dispatches; RT uses 2 MISS + 10 MAT + 10 LIGHT, including empty indirect dispatches. Removing the queue removes its allocation and REQ/WALK scheduling, but no net GPU-time saving was measured. These costs were not hidden in another batch.

## Expected image differences and remaining risks

1. A desktop GI frame with missing AS/resources/pipelines/list reset holds the last completed denoised image and parity; with no completed image it contributes no GI. No temporal/denoise tail runs on stale samples. Motion/reservoir reuse is rejected across a skip. Held combined-SURF history disables the overwritten normal comparison, which can soften edge rejection. Camera motion through a long hold remains an in-world validation item.
2. Ordinary feature/list failure lights through uber. Split-only GI/stochastic/signal terms and their diagnostic views can be absent during that fallback. Explicit signal debug waits for lazy COMBINE while showing uber; view 32768 is gone. Debug COMBINE otherwise retains its signal readers. These are intentional fallback differences.
3. RT mirror output is absent on every no-mark/list frame (uber, lit-debug twins, VR world-cache GI, pending resources). While RT mirror mode remains selected, the fallback is the ordinary environment, never a stale mirror. With RT reflections disabled, desktop selects the existing planar mirror path; stereo disables the mirror because it cannot use one planar capture for both eyes. Ordinary stereo desktop-tier GI/RT remains layered through the shared path. Placeholder extents/layers are checked before sampling.
4. Dense mirrors trace perfect specular rays with the mirror's length, K and avatar policy; no rough lobe/jitter, SSR, spatial or temporal filtering is applied to their signal. Normal and partial reflection shares retain their ordinary SSR/environment and temporal behavior. Mixing occurs after GI/specular modulation; partial weights are per channel. This can change a previously contaminated mirror/SSR or GI-modulated share. CPU blend algebra passes; visual transitions remain unmeasured.
5. The dominant RR hit-distance guide uses the dense mirror result at weight ≥0.5; partial mixtures still have one guide. Mirror light-pick sequence phase follows the shared reflection frame counter rather than the former standalone schedule, so stochastic pixels can differ even with the same quality/expected energy. Mirror visibility/occlusion handling is conservative in RT mode. Particles were not added to the RT mirror scene.
6. Arena clamping can leave mirror pixels/environment gaps and drop ordinary rays after the dense prefix. First allocation/resizes/backoff can temporarily remove RT signal. Full 4K/stereo dense requests are large; allocation refusal and GPU scheduling behavior were not exercised. View packing retains both high bits, supporting all four view identities without a ray-tag collision.
7. Shared hit shading intends to preserve GI/ordinary RT sampling and material/light terms: hashed GI versus stratified RT, GI arrival normals, cache-only GI environment, RT probes/occlusion, point-light budget, exact mirror budget, fixture handling, weather/snow, haze, clamps, transmission, change tags, debug reasons, and per-view cameras. The CPU sealed-room/own-lamp fixtures execute both runtime consumer arms. Different bin ordering and loss of the queue schedule can still alter floating/statistical ordering; there is no GPU image-equivalence measurement.
8. Removed mask/mover-exact paths were unreachable at the base's intended defaults. Removing the two ignored switches corrects saved-zero mixed states by keeping the required pass active. Negative merged/stale state encoding, actual moving-caster evidence, adaptive masks, >4-sample/high-K extension, exact specular, and denoiser convergence rules remain. Native Settings still requires the integration fix above.
9. Every image/lifetime claim here is source-derived. There was no viewer link, Vulkan validation run, stereo headset run, or #1128 hang reproduction. The original LIGHT hang is not declared fixed. Compile success, SPIR-V validation and CPU fixtures do not prove device correctness or throughput.

## Validation

- All **494/494 final manifest modules compile** with `glslc --target-env=vulkan1.3 -O`; all **494/494 pass `spirv-val --target-env vulkan1.3`**. Counts include optional beacon/clock variants. No binary headers were generated for commit.
- Ten TUs pass sanitized **`g++ -fsyntax-only`**: `llcleanrenderervk.cpp`, `llcleangivk.cpp`, `llcleanprojstochvk.cpp`, `llcleanspecvk.cpp`, `llcleanrtvk.cpp`, `llcleanrtaudit.cpp`, `llvrambudgetvk.cpp`, `llvkautotune.cpp`, `llvkperfcapture.cpp`, `llfloaterpreferencesgraphicsadvanced.cpp`. Commands use the existing pinned build's flags read only, map every source/include under `indra` to this worktree, strip output/dependency/object/PCH flags, textually include this worktree's PCH header, and supply local shader **declarations only** for syntax. Actual shader binaries were independently compiled/validated. No link was attempted.
- CPU production GI hold fixture passes: missing history, IN/OUT, legacy/combined parity, repeated holds and record/tail gates.
- CPU production beacon fixture passes **110 mappings**, narrow/full/off transitions, pending/null twins, XML defaults, and logical 1/9 reuse.
- CPU hit-bin fixture passes **524,690 entries**, indirect row coverage, kept-prefix isolation, four-view packing; it executes the production arena byte-size formula against the shader address envelope.
- Standalone mirror sizing/packing/partial-blend fixture passes, including 4K desktop/stereo requests. Its printed payload excludes bin-list overhead; the complete model is above.
- Sealed-room/own-lamp source fixtures pass actual preprocessed light walks, including **both runtime consumer arms**; GI hit-side/no-probe/lamp-why, ray-origin, reflection lattice/temporal/forward/tile, stereo, adaptive/high-K, scratch and deleted-path guards were updated to inspect the replacement contracts rather than removed queue bodies.
- Full final `python3 -u -I scripts/check/run.py --stage source`: **158 PASS, 1 WARN, 2 FAIL (161 checks)**. Warning: pre-existing `framegen-local-id` has no local ID and is not run. The only failures are `newui-prefs` (frozen placement/catalog generation) and `rt-plan-deleted` (three retired-setting references in protected generated native Settings headers). All renderer guards, including stereo, pass. Full results and syntax/GLSL validation evidence are committed with the metrics. No check is bypassed to conceal these failures. `git diff --check` passes.

## Every final module over 200,000 words (31)

| Module | Base words | Final words |
| --- | ---: | ---: |
| `kWorldProbeRtSpv` | 709,688 | 709,688 |
| `kWorldDeferRtFwdBcSpv` | 584,927 | 584,931 |
| `kWorldDeferRtFwdSpv` | 574,477 | 574,477 |
| `kWorldWaterFragSpv` | 435,233 | 426,801 |
| `kWorldPartFragSpv` | 414,995 | 406,739 |
| `kWorldDeferRtPreTraceSpv` | 350,521 | 350,521 |
| `kWorldSkyFragSpv` | 346,582 | 346,582 |
| `kWorldDeferGiLayerSpv` | 324,647 | 324,647 |
| `kWorldWaterCapFragSpv` | 331,781 | 323,236 |
| `kWorldPartFragLitSpv` | 314,263 | 314,263 |
| `kWorldDeferredLightG11ClockSpv` | 328,071 | 309,376 |
| `kWorldDeferredLightClockSpv` | 328,056 | 309,361 |
| `kWorldDeferredLightG11Spv` | 324,750 | 306,055 |
| `kWorldDeferredLightSpv` | 324,735 | 306,040 |
| `kWorldLightProbeAtmosSpv` | 323,822 | 305,127 |
| `kWorldDeferredLightGiVrG11Spv` | 322,450 | 304,008 |
| `kWorldDeferredLightGiVrSpv` | 322,435 | 303,993 |
| `kWorldHitLightBcSpv` | new | 300,587 |
| `kWorldHitLightSpv` | new | 291,972 |
| `kWorldLightProbeLocalSpv` | 302,154 | 290,749 |
| `kWorldLightProbeOnlyReflSpv` | 301,226 | 289,821 |
| `kWorldFragCapRtSpv` | 282,969 | 281,048 |
| `kWorldDeferGiTraceVrSpv` | 267,800 | 267,800 |
| `kWorldDeferGiSplitReshadeSpv` | 263,099 | 263,099 |
| `kWorldDeferCombineG11ClockSpv` | 301,481 | 262,119 |
| `kWorldDeferCombineClockSpv` | 301,468 | 262,106 |
| `kWorldDeferCombineG11Spv` | 298,578 | 259,216 |
| `kWorldDeferCombineSpv` | 298,565 | 259,203 |
| `kWorldBsVolumeRtSpv` | 237,030 | 233,140 |
| `kWorldFragCapSpv` | 244,119 | 231,366 |
| `kWorldMediumApplySpv` | 202,934 | 202,934 |

Empty flag cells in the inventory TSVs are displayed as `(none)`; this is a metadata marker, not a compiler option. The attached complete inventory and diff include smaller retained modules and every removed/replacement module. Reports exist both in this owned worktree (committed) and at the requested shared `agents/codex_rt_plan_3_report.md` destination.
