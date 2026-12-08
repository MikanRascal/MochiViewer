READY — fg-overlay-order

Configuration confirmed from this session's turn metadata: `gpt-6.1-sol` (Sol), effort `high`. The global config's low default is overridden by this session. Full brief and owned `doc/CODING_RULES.md` read; no applicable `AGENTS.md` found in the worktree or ancestor locations.

Owned branch: `fg-overlay-order`.
Owned worktree: `/home/bryan/Documents/git/slipstream/agents/worktrees/fg-overlay-order`.
Pinned base: `2bcd3d88b4b73a32f1d1ac3c8ffe1f1442eee611`.
Implementation commit: `899fbc24bdef713c6d6e47f49165ad2478ce3920`.
READY implementation/test tip: `ba3c3d74c41b64e5b906523f5d6d28effd539fa5`.
This report is committed immediately after that tip; the shared report records the final delivery commit including this report.

Admission now runs before the selection callback. In the original `fgOverlays` mode, all required selection/gizmo pipelines, outline targets, coverage buffer, descriptors, and source/copy guides are prepared before any world selection color or wireframe clear. The last fallible gate copies the original guides. Selection then records into world color, its guides update the present-slot copies, and gizmos record afterward. Readiness commits only after both guide/color paths. Selection-only frames use the same transaction. Refusal (including pending/failed pipelines, unavailable guides, nonfinite camera inputs, allocation exceptions, previous refusal, or failed input-copy admission) records UI selection and then UI gizmos, sets `mFgOverlayRefused`, and refuses generation at frame end.

Static and rigged selection, CLOD/cluster selection, classic style 0, screen-space outline style 1, triangle style 2, physics fill/edges, and full wireframe retain their colors, widths, depth bias and hidden-selection coefficients. Separate world-format pipeline banks use the display recipe's paper white; classic hidden `SRC_COLOR/ONE` accounts for the hardware square without squaring nits. HUD selection and the ordinary false-mode selection path keep the UI pipelines. Mono/offscreen hook call sites also invoke selection exactly once. No Settings/native UI files changed.

Exact display-pixel selection coverage/depth is captured through BDA only in the admitted callback. Outline masks contribute their geometry depth to contour pixels. A compute pass maps coverage into the slot-owned R32F depth/RG16F motion copies, preserving copied guides outside the selection. Surface-matching fragments inherit source object motion using the existing facade's bounded 3x3 depth search; other fragments use camera reprojection. Nearest selected depth wins overlapping coverage. Gizmo guides then overwrite in their existing order. The upscaler's original depth/motion stay read-only, and frame-end copying cannot overwrite the completed guides.

The pinned baseline's late-pass contract missed late precipitation's world read and the GI 11/12 debug draw. The precipitation uses are now explicitly classified. The GI diagnostic now targets `lateLayer` (its pipeline is built in `uiLayerFormat()`); its source guard checks that correct route. SDR without a layer retains the same target. This is the only adjacent rendering correction.

Validation:

- `python3 -u -I scripts/check/run.py --stage source`: PASS, 157 checks. Two warnings: `framegen-local-id` skipped because no local application ID is configured; `skin-import` reports the pinned XUI lookup list is stale. No Settings/native UI/lookup file was edited.
- `python3 indra/newview/tests/hdr_late_pass_contract.py`: PASS, 15 world-format sites classified, reviewed late targets.
- `python3 indra/newview/tests/hdr_ui_layer_contract.py`: PASS, including executable blend contracts and UI/HUD/ordinary selection targets.
- `python3 indra/newview/tests/hdr_fg_selection_contract.py --shaders`: PASS, 320 executions of the actual production admission-hook body with CPU doubles; all admission/refusal gates and UI/world record ordering checked. Source guards check all selection families' target formats, linear specializations, raster coverage, source/destination descriptor mapping and slot provenance.
- The same command compiles/validates six GLSL variants (selection, ordinary/cluster mask, outline vertex/fragment, guide compute) with `glslc --target-env=vulkan1.3 -O` and `spirv-val`; additionally validates five frozen SDR/HDR/classic-hidden specializations using `spirv-opt`. All 11 pass. Tools: glslc/SPIRV-Tools 2026.4. Scalar address-lane bitcasts avoid an observed glslc vector-bitcast optimization defect; optimized SPIR-V is validated.
- `python3 indra/newview/tests/cluster_selection_checks.py /tmp/fg-overlay-order-cluster-final`: PASS, production legacy fixup/CLOD filter CPU fixtures.
- Targeted `framegen-overlay` and `gi-lamp-why` source checks: PASS. Overlay check now includes the 320-case fixture, plus its existing 108 projection/jitter cases and recorder 12-frame/4-slot fixture.
- `git diff --check`: PASS. No generated `vk_*_spv.h` staged or committed.

Limits: no viewer build or viewer-object target, viewer/GPU/testbox run, push, tag or deployment performed. The allowed source suite compiles/runs standalone CPU fixtures; it does not establish compilation of the changed viewer translation units or visual parity. Parent owns viewer builds and in-world HDR+FG 3x verification for selection styles, physics, wireframe, HUDs and refusal. The parent's normal shader regeneration must include the new `kWorldSelectionFgSpv` manifest entry and updated 96-byte outline push layout; generated headers remain build artifacts.

Coverage buffers are allocated lazily, one per each of two main slots, retained until renderer destruction and replaced for that waited slot on resize. Total scratch is `2 * (16 + width * height * 8)` bytes: 31.64 MiB at 1920x1080, 126.56 MiB at 3840x2160. A cold/pending world selection pipeline or refused scratch allocation temporarily takes the ordered UI fallback and refuses FG for that frame. No GPU performance measurements were permitted.

Exact changed files (relative to pinned base, including this committed report):

- `agents/codex_fg_overlay_order_report.md`
- `indra/newview/tests/hdr_fg_selection_contract.py`
- `indra/newview/tests/hdr_late_pass_contract.py`
- `indra/newview/tests/hdr_ui_layer_contract.py`
- `indra/newview/vkgfx/llcleanphysshapevk.cpp`
- `indra/newview/vkgfx/llcleanrenderervk.cpp`
- `indra/newview/vkgfx/llcleanrenderervk.h`
- `indra/newview/vkgfx/llcleanseloutlinevk.cpp`
- `indra/newview/vkgfx/llvulkancontext.cpp`
- `indra/vkclean/regen_world_spv.py`
- `indra/vkclean/shaders/clean_sel_mask.frag`
- `indra/vkclean/shaders/clean_sel_outline.frag`
- `indra/vkclean/shaders/clean_sel_outline_common.glsl`
- `indra/vkclean/shaders/clean_select.frag`
- `indra/vkclean/shaders/clean_selection_fg.comp`
- `indra/vkclean/shaders/clean_selection_fg.glsl`
- `scripts/check/checks/framegen_overlay.py`
- `scripts/check/checks/gi_lamp_why.py`

Proof logs (local): `/tmp/fg-overlay-order-source-final.log`, `/tmp/fg-overlay-order-hdr-late-final.log`, `/tmp/fg-overlay-order-hdr-ui-final.log`, `/tmp/fg-overlay-order-shaders-final.log`.

Parent relay: this session has no `HERDR_ENV`; parent should relay `CODEX: fg-overlay-order READY <final delivery SHA from shared report>` to w1:p1.
