# Settings round 3 implementation and validation

Assigned Sol/high, new `settings-round3` tree from
`e16abcd954c49bb2f46fdae9f09bf4b33e6ce0b1`. Previous `prefs-impl` is preserved.
The owner builds the viewer. This task compiles only small standard-library CPU
fixtures and an owned standalone RmlUi/llvmpipe renderer; configured source flags
and existing SDK/standalone archives are read-only inputs. No viewer objects,
viewer executable, GPU test, Ninja/configure, push or shader-header artifact is
produced. The base geometry-pool coalescing code is unchanged.

## Source responsibilities

- `ssnewuisettingsmodel.h`: cached Debug index, stable graph segments/scales,
  source-taxonomy GPU hierarchy and About content-height layout.
- `ssnewuisettingsview.h`: the retained About/Debug/Performance shells and styles.
- `ssnewuisettingspanels.cpp`: actual original setting authority, typed edits,
  callbacks and bounded in-place updates. Main Settings and each graph monitor
  share it. Numeric bounds come from live source widgets or generated explicit
  source metadata; missing float increments use a 1/1000-range slider step.
- `ssnewuisettingsdom.h`: read-only selectable textarea capture for this RmlUi
  dependency's lack of built-in readonly handling; a callback gate prevents native
  SetValue/checked mirror events from invoking real edit callbacks.
- `ssnewuidropdown.h`, `ssnewuikitstyle.cpp`: global native select theme/key helper.
- `ssnewuiwindow.cpp`: native-select keys before normal field/navigation dispatch,
  Debug Escape before framework close, and virtual-list Enter before generic click.
- `llvkperfcapture.{h,cpp}`: one per-pass last-positive-observation timestamp,
  reset with the legacy capture and assigned under its existing GPU mutex.
  No additional query, timer scope, recording identity or async sum is invented.
- `ssnewuimetrics.cpp`: consumes the timestamp and existing numeric producers.
  Native controls use explicit `LLControlVariablePtr`; LLTrace's registry lookup
  uses its declared `std::shared_ptr`, not raw-pointer deduction.

Normal Performance has five independent graph families, a compact tuner strip,
Pause/Resume, a collapsed cost-sorted active tree and one-graph popouts. It drops
the old metric picker, internal page rail, crosshairs and all ancillary overview,
lag/capture/streaming/simulator/avatar/HUD pages from normal browsing. Their
mapped original controls remain available through explicit universal Settings
search and keep their existing callbacks. Source coverage remains 1,305 current
placements/667 keys, including the frozen 958/656; 1,286 non-chrome placements
remain reachable across 46 native collections and all 170 perfstats-study
placements remain mapped. The base's six removed About placements stay removed.

## Reproduce the serial CPU/software validation

From the owned tree:

```sh
nice -n 19 python3 -I scripts/check/run.py --only settings-round3 --only newui-prefs --only newui-prefs-layout --only newui-metrics --only newui-kit --only newui-windows --only win-macros --only camera-rml
nice -n 19 python3 scripts/ui/settings_round3_build.py
nice -n 19 python3 scripts/ui/settings_round3_render.py --out /home/bryan/Documents/git/slipstream/agents/settings-round3-renders/1080
nice -n 19 python3 scripts/ui/settings_round3_render.py --width 3840 --height 2160 --out /home/bryan/Documents/git/slipstream/agents/settings-round3-renders/4k
```

The builder adapts the configured standalone renderer's compile/link inputs into
owned source/output paths. It does not execute existing build wrappers or write
their configured tree. Only the task's fixture, task's kit style and cached
standalone GL3 backend compile; cached dependencies are read-only. Build commands
and logs are in `/home/bryan/.cache/slipstream-build-tmp/settings-round3/software`.
`settings_round3_ranges.py --check` verifies the explicit-range cache.

The renderer refuses hardware, forces llvmpipe/surfaceless EGL and bounds CPU
threads. It renders 1920×1080 and 3840×2160, each at densities 1 and 1.5. Native
production documents/row renderers/styles are used; viewer models and their event
attributes are stripped. All values/histories/names are explicit synthetic input,
with no user settings, private diagnostics, traces or account data read.

The matrix covers About start/credits/licences; Performance rest/expanded and
three frames at synthetic times 60/61/62 seconds; all five graph popouts; Debug
rest/search/bool/F32/U32/S32/string/UUID/LLSD/vector3/vector3d/vector4/quaternion/
rectangle/Color3/Color4/long names; native combo/radio/list/name-list row forms,
preset/main-scope/Debug-scope/tuner-strategy selectors, and an upward bottom popup.
Every select form has closed/open evidence in both themes/densities/resolutions;
a closed gallery includes all four generated row forms. Popup tests use actual
native RmlUi elements and production key handling, not painted popup replicas.
All touched pages have the required dark scale/resolution matrix; representative
About, Debug and Performance pages additionally have light variants.

Native interaction assertions cover popup minimum width, viewport bounds,
over-sibling hit testing, wheel, keyboard open/navigation/Escape, and value clip
space before the chevron. About checks selection/copy, mutation rejection and
scrollHeight<=clientHeight. Debug checks a fixed 24-row pool and row heights.
Performance's three synthetic 1-second frames assert identical card bounds,
preserved tuning-field focus and no line-quad recompilation as curves move.
This demonstrates retained geometry in the standalone GL3 backend; it does not
measure the viewer Vulkan geometry pool, frame time or end-to-end callbacks.

## Practical limits for owner integration

The GPU tree is a queue/source-taxonomy hierarchy, not reconstructed runtime
inclusive nesting. Legacy snapshots cannot provide that nesting or per-frame
identity; the 0.75-second last-positive-harvest window is disclosed in the UI.
Group values are max-child sorting keys, never inclusive totals. These are delayed
EMAs, not marginal setting cost or frame critical-path impact. A zero-duration
observation cannot be distinguished from no work in this legacy pending counter,
so the active tree omits zero/nonreporting passes. Entering Performance or opening a monitor renews the existing live recorder
and pass-timer demand, as the prior metrics service already did. It adds no
instrumentation/query allocation. Ordinary Graphics badges merely observe
snapshots unless their existing explicit Live costs control is enabled.

The render set covers every select markup/form used by the changed Settings
paths, using inert choices. It does not enumerate every runtime device, preset,
account list entry or translated string across all viewer states. The Debug index
refreshes on entry; declarations added during an open visit appear on the next
visit. Unsupported/incomplete typed input retains its actual previous setting.

Source checks, pure CPU tests, syntax-only compilation and software images do
not establish viewer compilation/linking or live controller integration. The
owner's Option A `LLControlVariablePtr` build correction is retained and guarded;
previous source-only READY did not establish real compile success. Primary should
perform the real build and exercise original callbacks, live timer collection,
full-viewer input routing and selectable text/clipboard before release.

## Recorded review

[review.json](../design/settings-round3/review.json) records all 248 final PNG
hashes/dimensions, inspected variants, source hashes, six syntax-only checks,
CPU/source results and exact limitations. Full images stay in the owned external
`agents/settings-round3-renders/{1080,4k}` directories; review contact sheets are
under `review`. The final expanded-tree originals supersede older contact-sheet
arrow glyphs. The full matrix log has 124 passes per resolution; the focused
`render-performance-expanded.log` has the two final density variants at each
resolution. All four final expanded-tree originals were inspected directly.

Visual review caught and corrected selected-value/chevron overlap, a percentage
width on the fixed-position bottom fixture, a high-density expanded tree below
the initial fold, and unsupported arrow glyphs. The final source uses legible
ASCII +/- toggles with expansion titles/ARIA state; leaf toggles are disabled.
The GPU source hierarchy is explicitly disclosed and is never presented as an
additive runtime call tree.

The final native-form fixture also verifies callback feedback: programmatic
checkbox/select synchronization, including delayed select layout, causes zero
commits; user checkbox/select changes each commit exactly once. All Settings
panel callbacks share the synchronization gate, and backend-equality checks reject
delayed mirror events. The source/CPU guard requires the gate to remain present.
The focused software command uses `--case __feedback` and emits no additional
PNGs; its four density/theme contexts exercise the real RmlUi data model/events.

The Debug non-default filter reuses `DebugSettingsHideDefault`, so its existing
preference, the new checkbox, direct edits and resets stay synchronized. Stale
frame values do not produce a numeric current FPS.

The retained-segment CPU fixture also covers over-range continuity while the
axis slowly adapts: both endpoints clip to the same edge, without false zigzags.
