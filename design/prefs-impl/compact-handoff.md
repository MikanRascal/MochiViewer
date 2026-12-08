# Expanded Settings — Addendum 2 handoff

Status: READY for Primary source/CPU review at this documentation commit; production implementation is `f320fe00a7daa7f0175737d8c793a77d7d73954a`. Exact final SHA is recorded in the central assigned report. Dedicated assigned **gpt-6.1-sol / high reasoning effort**; runtime identity is not independently introspectable. Owned tree/branch `agents/worktrees/prefs-impl` / `prefs-impl`. No further agents. Primary reviews and relays w1:p1; no HERDR_ENV or duplicate external messages.

Read the entire shared brief, both addenda including item 9, owned `doc/CODING_RULES.md` and applicable parent instructions. Earlier import constraints remain respected: only prefs-options mapping/inventory data from `be3bbf3b211ac70f0a96e153c77843dd6308db79` and perfstats source/data contract from `d7ed90cbdb732c442d4971123fd28884f71d6dbc`; no design lineage cherry-pick or design-tree edits. Option A `abbe3bb7d6d11652a387b2125e7c970b384c0c22` and explicit LLControlVariablePtr correction `a591f2c6fbc7238e80649a831aa9014079a248fd` remain reviewable ancestors.

## Delivered in this addendum

Settings opens directly on Graphics; the last sidebar area is remembered per-account. **Performance + Statistics ships** with Option B metric explorer, its internal page rail, 524-ID GPU pass tree, all original tuning/capture/list controls and independent live pop-out monitors. About, caches/network, logs/reports, telemetry and Debug Settings remain integrated through their existing controllers; the prior handoff below lists each destination and intentionally separate utility.

Top selectors are real active tabs, not group jump chips. There are **46 collections across 13 areas / 79 groups**. Graphics has Rendering, Display, Avatars, Effects, VR and World detail; Sound has Sound, Voice, UI sounds and Spatial audio. Performance has Metrics, Controls and Capture, each with its own relevant internal rail. A search/Changed result selects and validates the original source tab first, then opens its native collection, expands the feature, pages, scrolls and highlights the result/group. Left/Right/Home/End navigate the strip with retained focus; active-tab roving focus, tab/tabpanel roles and selected/expanded state are present. Original LLTabContainer validation and commit callbacks run only on a source-page change; original models/list selection are preserved and remembered during the visit. Failed original validation refuses tab/area switching.

Groups use **2 columns at 1080p, 3 for wide/4K content, 1 narrow**, with short controls packed inside cards and long inputs/pickers across the card. Lane balancing uses structural rows, so changing a live value or off caption does not reorder the groups. Features start collapsed with name/on-off/expand. Expanded off children remain visible, grey and disabled; original hardware/server/controller disallows are only further restricted, never overridden. Numeric source sliders/spinners and quality/resolution/count/multiplier combos are actual range inputs with labels, including GI, god rays, stochastic sample level and frame-generation multiplier. Named algorithms/devices/modes retain enumerations. Graphics has its separate top preset picker + master quality slider, invoking the actual original preset loader/validation/save/delete paths.

No generic Action/service/Run rows remain. **137 original actions** sit beside their source field or feature header (sound Play/Reset, volume Mute, microphone Unmute, cache Browse/Default/Clear, log/transcript actions, item Clear, popup actions, font/skin commands, etc.); commands without an owning field remain specific group buttons. Cache path buttons were brought into the owning cache area rather than left in an unrelated classic tab. Row global/account labels are removed; per-account rows/headers show only a small person icon with tooltip. Scope filters, per-row reset and correct restart badges remain.

## Dependencies added / preserved

Canonical source is `scripts/ui/settings_layout.py`; generated C++ data is `indra/newview/llnewuiprefslayoutdata.h`. Exact **92 feature parent/child mappings**, prerequisites and **137 inline action owners** are enumerated in [`compact-contract.md`](compact-contract.md), committed with this handoff. This is also the complete added dependency list; original panel rules still apply.

- Graphics: Shadows uses **RenderShadowDetail** (zero really disables shadows); RenderVKSunShadows remains its technique enum, because both of its values enable a technique. Projector/stochastic prerequisites retain shadow-detail/projector/RT requirements. GI, AO, physical sky, volumetric fog/clouds, particle fog, god rays, water, probes, RT reflections, mirrors, HDR, upscaling, frame generation, motion blur, bloom, DoF, cel shading, post-effect presets, terrain smoothing and particles gate their listed modifiers. RT reflections require RT; mirrors require probes.
- Sound: inverted master MuteAudio gates its mixer controls/actions; voice gates voice options, microphone test also requires Voice, and media/acoustics/speakers/emitter filtering gate modifiers. Each configured UI sound gates its picker/Play/Reset. Voice device/tuning work starts only for an expanded microphone test with voice enabled.
- Elsewhere: autoresponse/non-friend/away responses and items; chat images/commands/keyword alerts; third-person/speed-FOV/hit-marker/kill-feed modifiers; Discord/RLVa/pie-menu modifiers; custom prim-size axes; GPU texture-cache size; auto-tune avatar distance; web/SOCKS/custom-port fields. The contract lists the exact current-source children, rather than relying on an inferred wildcard at runtime.

## Existing timer costs and limits

**41 centralized setting/scope associations** and one threshold table drive badges. Blue `<0.1 ms`, green `0.1–0.5 ms` inclusive, yellow `>0.5–2 ms`, red `>2 ms`. Feature off is `off`; missing/stopped/raw/stale/ambiguous timer data is `-`; measured zero is numeric. Hover names the mapped alternatives, single chosen scope, actual runtime queue and partial coverage. The table below is copied from the canonical data contract.

Badges observe existing rolling numeric snapshots under the existing GPU mutex. Enable live costs is explicit opt-in to the existing collection; opening Settings merely observes shared timers. No new GPU queries/instrumentation, queue/frame joins, envelope+child sums or marginal-setting/critical-path claims. Alternative scope spellings select **one**, never add. Per-pass recording identity/completeness/age are unavailable in the legacy snapshot; latest graphics harvest age is disclosed separately. pass1/pass2 and other boundary/derived-sum IDs are rejected as durations. Frame generation currently exports no public duration; its badge truthfully shows off/unavailable. A numeric frame-generation badge would need a coordinator-owned read-only measurement seam; none is required for the current truthful unavailable state, and no renderer edits were made.

| Setting | One existing scope, in fallback order | Coverage |
| --- | --- | --- |
| `RenderQualityPerformance` | `$graphics-span` | Graphics recording span, not isolated quality cost |
| `RenderVKSunShadows` | `c_defer_shadowsun` or `g_defer_shadowsun` | Sun shadow evaluation |
| `RenderShadowDetail` | `c_shadows` | Raster shadow work; other shadow stages excluded |
| `RenderVKProjectorShadows` | `c_projshadow` | Projector shadow maps |
| `RenderVKProjStochastic` | `c_defer_shadow` or `g_defer_shadow` | Stochastic shadow evaluation; denoise excluded |
| `RenderVKDenoiseAtrous` | `c_defer_shadowmerge` or `g_defer_shadowmerge` | Shadow resolve/merge only |
| `RenderVKGI` | `c_gi_trace` or `g_gi_trace` | GI tracing only; cache/lighting/denoise excluded |
| `RenderDeferredSSAO` | `q_ao` or `g_rtao_half` or `g_gtao_half` or `g_ssao_half` | AO envelope or one main AO scope; no child passes added |
| `RenderVKPhysicalSky` | `g_sky` | Sky raster only |
| `RenderVKVolumetricFog` | `q_volumetrics` or `c_vol_light` | Volumetrics envelope or lighting scope; other stages excluded |
| `RenderVKVolumetricClouds` | `c_vcloud_march` | Cloud ray marching only; history/composite excluded |
| `RenderVKVolCloudShadows` | `c_vcloud_shadow` | Cloud shadow work |
| `RenderVKParticleFog` | `c_pfog_march` | Particle fog marching only |
| `RenderVKGodRays` | `q_godrays` or `c_godrays_rt` or `c_godrays` | One god-ray envelope or trace scope; no children added |
| `RenderTransparentWater` | `g_p2_water` | Water raster work only |
| `RenderReflectionsEnabled` | `q_probe_rt` or `pr_rt_light` or `pr_light` | One probe envelope or lighting scope; no derived probe sum |
| `RenderVKRTReflections` | `c_defer_rtrefl_trace` or `g_defer_rtrefl_trace` | Reflection tracing only; other reflection stages excluded |
| `RenderVKLightGrid` | `c_light_grid` or `g_light_grid` | Light grid construction; shared lighting scope |
| `RenderScreenSpaceReflections` | `p_prelude_ssr` | Screen-space reflection work |
| `RenderMirrors` | `g_mirror` | Mirror scope if exported by current renderer |
| `RenderVKUpscaler` | `p_dlsssr` or `p_dlssrr` or `p_fsr` | One active upscaler scope; copy and sharpening excluded |
| `RenderVKDlssRayReconstruction` | `p_dlssrr` | DLSS ray reconstruction scope only |
| `RenderVKFrameGen` | Unavailable: no exported duration | No frame-generation duration is exported in the current pass snapshot |
| `RenderCASSharpness` | `p_rcas` | Sharpening scope |
| `RenderFSAAType` | `p_aa` | Anti-aliasing scope |
| `RenderVKMotionBlur` | `p_mblur` | Motion blur resolve only |
| `RenderGlow` | `p_bloom` | Bloom scope; cross/combine stages excluded |
| `RenderClassicGlow` | `p_glow` | Classic glow scope |
| `RenderDynamicExposureEnabled` | `p_exposure` | Exposure reduction scope |
| `SlipstreamRenderTonemapType` | `p_tonemap` | Tonemap scope |
| `RenderDepthOfField` | `p_dof` | Depth-of-field scope |
| `RenderVKCel` | `c_cel_filter` | Cel filter only; mask raster excluded |
| `@FxEnabled` | `p_fx` | Post-processing scope |
| `RenderMaxPartCount` | `g_particles` or `c_particles` | One particle scope; alternate phases are not summed |
| `RenderVKParticleShadows` | `g_part_shadow` | Particle shadow scope |
| `RenderVKWeatherVramTier` | `g_weather` | Weather raster only |
| `RenderVKSkinSSS` | `c_defer_sss` or `g_defer_sss` | Skin subsurface vertical filter only; horizontal pass excluded |
| `RenderVKClusterLOD` | `q_cluster_up` | Cluster update envelope alone |
| `RenderFarClip` | `q_frontend` or `g_gbuf_static` | Frontend envelope or static-geometry scope; not marginal draw-distance cost |
| `RenderVolumeLODFactor` | `q_frontend` or `g_gbuf_static` | Frontend envelope or static-geometry scope; not isolated object-detail cost |
| `RenderAnisotropicLevel` | `g_gbuf_static` | Static-geometry shading scope; not isolated filtering cost |

## Validation and evidence

- **7/7 focused checks PASS**, serial nice 19: newui-prefs-layout, newui-prefs, newui-metrics, newui-kit, newui-windows, win-macros, camera-rml. Log: `/home/bryan/.cache/slipstream-build-tmp/prefs-impl/compact/source-final.log`.
- All **1,311 placements / 667 bound keys** remain, retaining frozen 958/656 and all current additions. New compact CPU fixture enumerates all **1,292 non-chrome placements across 46 tabs**, all pages and expanded feature configurations, rejects duplicate DOM IDs, and covers hidden-tab search reveal, default collapse/off gates, original disallow, numeric sliders/actions, threshold boundaries, missing/zero and non-additive inclusive/async costs. The 19 original chrome placements are represented by native search/transaction chrome. All 170 frozen perfstats placements remain mapped; metric/history/monitor guards pass.
- **Four changed integration units syntax-only PASS**: llnewuiprefs.cpp, llnewuiprefsadapter.cpp, llnewuimetrics.cpp, llnewuimetricsexplorer.cpp. Configured flags/headers were read-only references; PCH, object/output and dependency-writing flags were stripped. Commands/logs: `/home/bryan/.cache/slipstream-build-tmp/prefs-impl/addendum/*-command.json` / `*.cpp.log`.
- The owner real-build fix remains explicit **LLControlVariablePtr** for LLControlGroup::getControl. Re-audited new auto-pointer sites: RmlUi GetTargetElement/GetElementById/GetFocusElement/GetParentNode declare Element*, dynamic casts are raw, and featureFor returns const FeatureDefinition*. No new smart-pointer/raw-pointer deduction mismatch was found; the source regression guard remains. **Previous source-only READY did not establish compile success. No viewer build/link or live viewer integration was performed here.**
- **34 final inert llvmpipe images rendered and inspected**: required 16 Graphics/Sound ×1080p/4K ×light/dark ×parent on/off, 2 narrow, 6 focused search/account/actions/voice/tuning samples, plus 10 explorer/GPU tree/memory/tuning/quick-settings/compact-monitor/About/report/Debug scenes. All four cost colours use clearly labelled synthetic fixture values; none claims measured history. Renderer logs have no warnings/RCSS errors.
- Render evidence: `/home/bryan/Documents/git/slipstream/agents/prefs-impl-compact-renders/{1080,4k,metrics}`. Source/input/image hashes, dimensions and inspection record: `design/prefs-impl/compact-review.json`. Current reproduction: `doc/newui-preferences.md` and `scripts/ui/settings_compact_{fixtures,render}.py`; metric scenes use `settings_visual_fixtures.py`.

No viewer/viewer-object/GPU/test-box runs, pushes/tags, extra agents, writes anywhere under `.claude/worktrees`, generated vk_*_spv.h commits, private-log reads or avatar-name PII copies. The authorised existing standalone renderer was executed read-only; source/output/cache paths remained owned. No shared Rml lab fixture/loader hook was needed.

## Reconciliation / primary review

Addendum 2 changes `llnewuiwindowdocs.h` only in **kPrefsRml**: compact card styles, preset block, tablist/tabpanel/search-results containers and explicit live-cost toggle. `llnewuimetricsexplorer` adds collection filtering to its existing rail. `llnewuimetrics` adds the read-only existing-EMA cost snapshot through the already-owned friend. No new shared capture-header, Rml lab, async-worker, vkgfx, compile-worker or pose changes beyond the earlier seam list below.

Implementation commit: `f320fe00a7daa7f0175737d8c793a77d7d73954a`. Evidence/documentation accompanies this handoff. Primary still owns the real viewer build and live validation of original callback/validation behavior, preset apply/Cancel, server/account fields, device/picker lifecycles, keyboard/search routing, monitors after Settings closes and actual timer snapshots. No blocking dependency requires coordinator work.

