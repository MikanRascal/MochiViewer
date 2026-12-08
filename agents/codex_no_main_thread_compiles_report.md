# Async compilation handoff

Status: READY for primary review; all authorized source/CPU/syntax work complete. Configuration: gpt-6.1-sol/high; one owned Sol agent, no subdelegation.

Branch: `async-compiles`. Worktree: `/home/bryan/Documents/git/slipstream/agents/worktrees/async-compiles`. Exact mega-1106 base: `c1526870a77f87bacda1513cf5813b0c30b09358`. Implementation HEAD: `1d7265fbe20d8521d248bf84cc9aa090cd6dce5d`.

Three reviewable implementation commits:

- `57756de705`: early bounded governed compile service, staged publication, peak telemetry and learned-cost transport.
- `df7ad777db`: renderer/UI/FX/replay/VR/upscaler migration; pending-safe consumers; HDR/bootstrap transactions and epoch admission.
- `1d7265fbe2`: source guard, production CPU fixture, whole-job device leases, cancellation cleanup, deferred failure policies and bounded FX retirement.

All six brief requirements are implemented:

1. The in-process compile service starts during context creation, after governor/probe/cache hooks are configured and before renderer initialization. The optional saved-recipe child remains supported. Recovery starts the service before rebuilding a renderer.
2. Every viewer compute/graphics pipeline creation is asynchronous on the render thread. Ordinary helpers, implicit batch flushes, RT instances/debug, probe sky/filter/encoding, VRS, picking, selection/cel, snapshots, replay, display encoding, FSR/DLSS and VR use the service or their existing asynchronous batches. Compatibility synchronous helpers reject the marked render thread before admission. UI builders execute only in service callbacks; FX pass builders execute only through admitted worker callbacks, retaining their separate user-effect cache. Custom callbacks receive the scheduler's actual cache, including a fallback cache.
3. `scripts/check/checks/pipeline_async.py` rejects direct `vkCreateGraphicsPipelines`, `vkCreateComputePipelines`, `createComputePipeline`, `createGraphicsPipeline` and viewer use of the benchmark-only helper outside the approved implementation bodies. Opt-out comments do not bypass it. The fixture mutates an unapproved file to verify rejection of all four required API spellings and checks comment/string handling.
4. Every compile attempt emits its name, stable key/family, driver milliseconds, peak delta, raw delta, concurrency and result. Failed, OOM and discarded attempts are included. Windows measures private commit; other platforms use RSS, sampled about every 15 ms. Existing driver/cache gates, crash crumbs, retries, statistics and recipe/cache reuse contracts remain in force.
5. Measured costs feed the existing bounded persisted key/family tables. RDNA costs conservatively retain the larger raw/attributed peak and do not decay a maintenance-driver peak. A synthetic 22 GiB process-usage spike (>21 GiB measured delta) survives export/import and supersedes the 8 GiB initial floor. Child measurements raise viewer costs via IPC; a child-owned `.worker.costs` sidecar persists results when it finishes after its parent exits. Imports preserve the current session and only raise cold costs, with the existing GPU/driver/CRC validation.
6. UI recording continues while world/RT pipelines are pending. Publication is pumped before world readiness or `w->init` is tested; failed world initialization continues into UI-only recording. A dedicated UI worker and USER admission compile the progress frame before the world gate opens. Display encoders share bootstrap priority so an initial HDR/SDR-layer chain cannot wait behind world admission. FSR, DLSS RR, frame generation, RT/OMM, picking, selection and post effects preserve pending work rather than latching initialization failure or repeatedly destroying it.

Ownership and bounds:

- Service requests stage their outputs; only the frame pump publishes owner addresses. Layout destruction or explicit cancellation revokes those addresses immediately. Held shader modules, layouts, callbacks and unpublished results survive through driver return. Format changes cancel obsolete publications; display-bank swaps remap destination addresses; UI map nodes and FX deque elements provide stable storage.
- Stop atomically closes epoch admission against all compile queues and whole FX GPU-job leases. The FX lease includes setup before the driver call and CPU source decoding afterwards. Stop refuses while any such owner/callback or service cleanup worker remains. Initial creation and recovery refuse another service/device owner; failed recovery retains the existing Impl instead of accumulating a graveyard of live devices.
- Canceled service stages/input holds are reaped automatically on return even if frame polling stopped. A successful stop joins exited service threads and clears the service's device owner before replacement. A driver that never returns leaves one epoch retained and recovery fails closed; it is never interrupted or freed underneath the call. Whole-device destruction still requires the context owner's successful teardown proof.
- Service admission is capped at 2048 pipeline entries and a 256 MiB queued shader/state charge, with two persistent service workers (UI and ordinary), each compiling at most one service item at a time through the process-wide governor. FX queues are capped at 64 jobs; watchdog retention is capped at one retired plus one stopped/current worker, and resumes only after both return. Learned tables retain their 1024-key/256-family bounds.
- Partial handles returned with an error are destroyed before OOM retries and never published. Automatic shader notes retain hash/size rather than dangling pointers to temporary SPIR-V; explicit static notes preserve recipe serialization.

The unavoidable source allowlist contains implementation bodies only; there is no main-thread or first-frame exception:

- `vk_pipeline.cpp`: exactly the two governed Once driver bodies; viewer callers cannot use the old synchronous or benchmark APIs.
- `llrendervk/vk_pipeline_ui.cpp`: exactly two static Once builders, called only from `requestCustomPipeline` callbacks.
- `llfxruntimevk.cpp`: exactly two raw calls, inside `createCustomPipelineAdmitted` callbacks that preserve the selected/private cache and cancellation flag.

Evidence and validation:

- Production CPU fixture: `scripts/check/test_pipeline_async.cpp` includes the actual scheduler/service and private UI builder. Every Vulkan entry point is a fake; it links no Vulkan driver and creates no GPU device. It exercises UI bootstrap ahead of waiting world work, the real UI builder with a fallback cache, publication without a world/RT owner, transient 22 GiB sampled peak learning/export/import, render-thread API refusal, partial-handle OOM retries, cancellation, held shader/layout lifetimes, automatic callback/input release without frame polling, external worker ownership after driver return, 16 busy restart refusals, eight drained epoch cycles, and 2049 requests against the bounded queue.
- Full source stage passed **152 checks**; a subsequent six-check targeted run passed pipeline async, frame-generation direct/FSR, cache gates, RDNA governor and worker module identity. The strengthened real-UI fallback-cache fixture also passed. The final exact-implementation source-stage run passed all 152 checks, including the strengthened ownership/cache fixture.
- **33 changed viewer C++ translation units have passing native g++ syntax logs** using sanitized mega-1106 configured flags, owned source and an owned textual PCH include. The complete 30-unit migration sweep, 14-unit integration/header follow-up (including the other generator backend/presenter), and final lifetime units passed. No dependency, object, archive, generated shader or PCH outputs were requested; configured headers/dependencies were read-only.
- Non-failing source warnings: the local application-ID check is skipped because none is configured; the unchanged `xui_lookup_names.txt` generated file is stale. No UI metadata was regenerated outside this brief.
- All final checks run serially at OS nice 19. Evidence logs are under `/home/bryan/.cache/slipstream-build-tmp/async-compiles/`: `source-final.log`, `source-targeted-final.log`, `source-pipeline-final.log`, `source-final-exact.log`, `syntax-final.log`, `syntax-followup.log`, `syntax-lifetime-final.log`, and per-unit `*.syntax.log`.

Limits: source/CPU and native syntax evidence only. No viewer build/link, viewer/GPU/test-box run, Windows cross-build or actual presentation/RSS reproduction was performed. Sampled memory can miss sub-15-ms spikes; concurrent RDNA raw deltas intentionally overestimate rather than under-reserve. No claim of rendered pixels, real AMD driver behavior, or Windows runtime validation is made. No pushes/tags, additional settings, SPIR-V header commits, private-log copying, writes under `.claude/worktrees`, or external pings occurred. Primary owns review and relay.

Changed paths (relative to the owned worktree):

- `indra/newview/tests/hdr_ui_layer_contract.py`
- `indra/newview/vkgfx/llcelshadevk.cpp`
- `indra/newview/vkgfx/llcleanaudiortvk.cpp`
- `indra/newview/vkgfx/llcleanclusterrtvk.cpp`
- `indra/newview/vkgfx/llcleanclusterselectvk.cpp`
- `indra/newview/vkgfx/llcleanclusterskinvk.cpp`
- `indra/newview/vkgfx/llcleandenoisevk.cpp`
- `indra/newview/vkgfx/llcleandlssrrvk.cpp`
- `indra/newview/vkgfx/llcleandlssrrvk.h`
- `indra/newview/vkgfx/llcleanfsr3vk.cpp`
- `indra/newview/vkgfx/llcleanfsr3vk.h`
- `indra/newview/vkgfx/llcleanpartlowresvk.cpp`
- `indra/newview/vkgfx/llcleanphysskyvk.cpp`
- `indra/newview/vkgfx/llcleanpickvk.cpp`
- `indra/newview/vkgfx/llcleanrenderervk.cpp`
- `indra/newview/vkgfx/llcleanreplayvk.cpp`
- `indra/newview/vkgfx/llcleanrigweldvk.cpp`
- `indra/newview/vkgfx/llcleanrtomm.cpp`
- `indra/newview/vkgfx/llcleanrtomm.h`
- `indra/newview/vkgfx/llcleanrtvk.cpp`
- `indra/newview/vkgfx/llcleanrtvk.h`
- `indra/newview/vkgfx/llcleanseloutlinevk.cpp`
- `indra/newview/vkgfx/llcleansnapmattevk.cpp`
- `indra/newview/vkgfx/llcleansnapshotvk.cpp`
- `indra/newview/vkgfx/llcleanspecvk.cpp`
- `indra/newview/vkgfx/llcleanwaterfxvk.cpp`
- `indra/newview/vkgfx/llfxruntimevk.cpp`
- `indra/newview/vkgfx/llrendervk/llrendervk.cpp`
- `indra/newview/vkgfx/llrendervk/vk_pipeline_ui.cpp`
- `indra/newview/vkgfx/llrendervk/vk_pipeline_ui.h`
- `indra/newview/vkgfx/llrmluivk.cpp`
- `indra/newview/vkgfx/llvkframegen.cpp`
- `indra/newview/vkgfx/llvkframegenfsr.cpp`
- `indra/newview/vkgfx/llvkframegenfsr.h`
- `indra/newview/vkgfx/llvkframegengenerator.h`
- `indra/newview/vkgfx/llvulkancontext.cpp`
- `indra/newview/vkgfx/llxrsession.cpp`
- `indra/newview/vkgfx/vk_common.h`
- `indra/newview/vkgfx/vk_display_encode.cpp`
- `indra/newview/vkgfx/vk_display_encode.h`
- `indra/newview/vkgfx/vk_pipecache.cpp`
- `indra/newview/vkgfx/vk_pipecache.h`
- `indra/newview/vkgfx/vk_pipeline.cpp`
- `indra/newview/vkgfx/vk_pipeline.h`
- `indra/newview/vkgfx/vk_pipeworker.cpp`
- `scripts/check/checks/framegen_fsr.py`
- `scripts/check/checks/pipeline_async.py`
- `scripts/check/test_pipeline_async.cpp`
- `agents/codex_no_main_thread_compiles_report.md`

The final report is also committed at `agents/codex_no_main_thread_compiles_report.md` in this branch. Its commit changes documentation only; the tested implementation is `1d7265fbe20d8521d248bf84cc9aa090cd6dce5d`. No review action or external relay has been sent by this agent.
