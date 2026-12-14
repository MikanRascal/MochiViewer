// CPU-only fixture of the production scheduler/service. Every Vulkan entry point
// is a fake; this executable never loads a Vulkan driver or creates a GPU device.
#include "../../indra/newview/vkgfx/vk_pipeline.cpp"
#include <cassert>
#include <iostream>

namespace fixture {
std::atomic<uint64_t> memory{64ull << 20};
std::atomic<bool> sharedPresent{false};
VkPipelineCache expectedCache() { return reinterpret_cast<VkPipelineCache>(uintptr_t(sharedPresent ? 9 : 10)); }
std::atomic<unsigned> creates{0}, destroyed{0}, layoutDestroyed{0}, moduleDestroyed{0};
std::atomic<bool> block{false}, entered{false};
std::thread::id mainThread;
std::mutex mutex;
std::condition_variable cv;
std::vector<std::string> events;
uint64_t probe() { return memory.load(); }
void event(bool, const char* line) { std::lock_guard<std::mutex> lock(mutex); events.emplace_back(line); }
VkResult create(VkPipeline* out)
{
    assert(std::this_thread::get_id() != mainThread);
    entered = true;
    cv.notify_all();
    std::unique_lock<std::mutex> lock(mutex);
    cv.wait(lock, [] { return !block.load(); });
    *out = reinterpret_cast<VkPipeline>(uintptr_t(100 + ++creates));
    return VK_SUCCESS;
}
VkResult createCached(VkPipelineCache cache, VkPipeline* out)
{
    assert(cache == expectedCache());
    return create(out);
}
template<class Predicate> void until(Predicate predicate)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!predicate())
    {
        if (std::chrono::steady_clock::now() >= deadline)
        {
            std::cerr << vkPipelineSchedulerText() << "\n";
            { std::lock_guard<std::mutex> lock(asyncService().mutex);
              for (auto& job : asyncService().jobs) std::cerr << "job " << job->running << " " << job->done << " " << job->queue.front().name << "\n"; }
            std::abort();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
void finish(VkDevice device)
{
    until([&] { vkPipelineAsyncPump(device); return vkPipelineAsyncStop(device); });
}
}

void ll_set_current_thread_name(const char*) {}
VkPipelineCache vkSharedPipelineCache() { return fixture::sharedPresent ? fixture::expectedCache() : VK_NULL_HANDLE; }
bool vkDeviceIsLost() { return false; }
void vkDeviceLostRaise(const char*, VkResult, const char*, const char*, int) { std::abort(); }
void (*gVkDeviceLostHandler)(const char*, VkResult, const char*, const char*, int) = nullptr;
void (*gVkFatalHandler)(const char*, VkResult, const char*, int) = nullptr;
const char* vkResultString(VkResult) { return "fixture"; }
uint64_t vkPipelineLayoutContentHash(VkPipelineLayout) { return 7; }
VKAPI_ATTR VkResult VKAPI_CALL vkCreateComputePipelines(VkDevice, VkPipelineCache cache, uint32_t,
    const VkComputePipelineCreateInfo*, const VkAllocationCallbacks*, VkPipeline* out)
{ assert(cache == fixture::expectedCache()); return fixture::create(out); }
VKAPI_ATTR VkResult VKAPI_CALL vkCreateGraphicsPipelines(VkDevice, VkPipelineCache cache, uint32_t,
    const VkGraphicsPipelineCreateInfo*, const VkAllocationCallbacks*, VkPipeline* out)
{ assert(cache == fixture::expectedCache()); return fixture::create(out); }
VKAPI_ATTR void VKAPI_CALL vkDestroyPipeline(VkDevice, VkPipeline, const VkAllocationCallbacks*) { ++fixture::destroyed; }
VKAPI_ATTR void VKAPI_CALL vkDestroyPipelineLayout(VkDevice, VkPipelineLayout, const VkAllocationCallbacks*) { ++fixture::layoutDestroyed; }
VKAPI_ATTR void VKAPI_CALL vkDestroyShaderModule(VkDevice, VkShaderModule, const VkAllocationCallbacks*) { ++fixture::moduleDestroyed; }
VKAPI_ATTR VkResult VKAPI_CALL vkCreatePipelineCache(VkDevice, const VkPipelineCacheCreateInfo*, const VkAllocationCallbacks*, VkPipelineCache* out) { *out = fixture::expectedCache(); return VK_SUCCESS; }
VKAPI_ATTR void VKAPI_CALL vkDestroyPipelineCache(VkDevice, VkPipelineCache cache, const VkAllocationCallbacks*) { assert(cache == fixture::expectedCache()); }
VKAPI_ATTR VkResult VKAPI_CALL vkGetPipelineCacheData(VkDevice, VkPipelineCache, size_t*, void*) { std::abort(); }
VKAPI_ATTR VkResult VKAPI_CALL vkMergePipelineCaches(VkDevice, VkPipelineCache, uint32_t, const VkPipelineCache*) { std::abort(); }

// Exercise the real private UI builder and its scheduler-provided fallback cache too.
#include "../../indra/newview/vkgfx/llrendervk/vk_pipeline_ui.cpp"

int main()
{
    using namespace fixture;
    mainThread = std::this_thread::get_id();
    const auto device = reinterpret_cast<VkDevice>(uintptr_t(1));
    const auto layout = reinterpret_cast<VkPipelineLayout>(uintptr_t(2));
    const auto module = reinterpret_cast<VkShaderModule>(uintptr_t(3));
    std::vector<uint32_t> code(53000, 42);
    vkNoteShaderModule(module, code.data(), code.size()*4, "RT instances");
    vkSetPipelineMemProbe(probe);
    vkSetPipelineEventHook(event);
    vkSetPipelineCompileThreads(2);
    vkSetPipelineRdnaGovernor(true);
    assert(vkPipelineAsyncStart(device));
    VkPipeline compute = VK_NULL_HANDLE, ui = VK_NULL_HANDLE;
    requestComputePipeline(device, module, layout, &compute, "RT instances");
    assert(vkPipelinePending(&compute) && !compute);
    GraphicsPipelineDesc desc;
    desc.vert = module; desc.frag = module; desc.layout = layout;
    UiPipelineDesc uiDesc;
    uiDesc.vert = module; uiDesc.frag = module; uiDesc.layout = layout;
    requestUiPipeline(device, uiDesc, &ui);
    until([&] { return creates.load() == 1; });
    // UI has a separate worker and USER admission: a waiting world batch cannot
    // prevent it compiling while bootstrap holds all other cold driver calls.
    vkPipelineAsyncUiFrameRecorded();
    block = true; entered = false;
    until([&] { vkPipelineAsyncPump(device); return ui != VK_NULL_HANDLE; });
    until([&] { return entered.load(); });
    assert(!compute); // no worker writes owner storage
    memory = 22ull << 30;
    until([&] { std::lock_guard<std::mutex> lock(sched().m); return sched().last == memory.load(); });
    memory = 64ull << 20; // prove the transient peak survives release before return
    block = false; cv.notify_all();
    until([&] { std::lock_guard<std::mutex> lock(asyncService().mutex); return asyncService().jobs.front()->done; });
    assert(!compute);
    vkPipelineAsyncPump(device);
    assert(compute && !vkPipelinePending(&compute));
    sharedPresent = true; // bootstrap proved the fallback cache; remaining cases use the shared cache
    const std::string learned = vkPipelineCostExport();
    assert(vkPipelineLearnedColdBytes(100) >= (21ull << 30));
    assert(vkPipelineCostImport(learned) > 0);
    assert(vkPipelineLearnedColdBytes(100) >= (21ull << 30));
    vkPipelineCostImport("e 123 34359738368 9000 0 0 1 heavier\n", true);
    assert(vkPipelineLearnedColdBytes(100) == (32ull << 30));
    // Main-thread compatibility entry points refuse before invoking any driver.
    const unsigned before = creates;
    assert(!createComputePipeline(device, module, layout));
    assert(!createGraphicsPipeline(device, desc));
    assert(creates == before);

    VkPipeline graphics = VK_NULL_HANDLE;
    requestGraphicsPipeline(device, desc, &graphics, "graphics through the same cache");
    until([&] { vkPipelineAsyncPump(device); return graphics != VK_NULL_HANDLE; });

    // Partial handles from a failed create are destroyed before retry; no failed
    // result reaches the owner. Exercise the production bounded OOM retry ladder.
    VkPipeline retried = VK_NULL_HANDLE;
    auto attempts = std::make_shared<std::atomic<unsigned>>(0);
    const unsigned deadBeforeRetry = destroyed;
    requestCustomPipeline(device, desc, "OOM partial handle", &retried, [attempts](VkPipelineCache cache, VkPipeline* output) {
        createCached(cache, output);
        return ++*attempts < 3 ? VK_ERROR_OUT_OF_HOST_MEMORY : VK_SUCCESS;
    });
    until([&] { vkPipelineAsyncPump(device); return retried != VK_NULL_HANDLE; });
    assert(*attempts == 3 && destroyed == deadBeforeRetry + 2);

    // Cancel while a driver call owns shader/layout inputs: return promptly,
    // revoke owner publication, retain inputs, destroy unpublished result at reap.
    VkPipeline canceled = VK_NULL_HANDLE;
    block = true; entered = false;
    auto owner = std::make_shared<int>(42);
    std::weak_ptr<int> callbackOwner = owner;
    requestCustomPipeline(device, desc, "cancel while compiling", &canceled,
                          [owner](VkPipelineCache cache, VkPipeline* output) { assert(*owner == 42); return createCached(cache, output); });
    owner.reset();
    until([&] { return entered.load(); });
    destroyShaderModuleDeferred(device, module);
    assert(moduleDestroyed == 0);
    vkPipelineDestroyLayoutDeferred(device, layout, nullptr);
    assert(layoutDestroyed == 0 && !vkPipelinePending(&canceled));
    for (unsigned attempt = 0; attempt < 16; ++attempt)
    {
        assert(!vkPipelineAsyncStop(device)); // never joins a stuck driver
        assert(!vkPipelineAsyncAvailable());
        assert(!vkPipelineAsyncStart(reinterpret_cast<VkDevice>(uintptr_t(20 + attempt))));
        std::lock_guard<std::mutex> lock(asyncService().mutex);
        assert(asyncService().device == device && asyncService().jobs.size() == 1);
    }
    assert(!callbackOwner.expired());
    block = false; cv.notify_all();
    until([&] { return callbackOwner.expired(); }); // inputs/callback release even with frame polling stopped
    {
        std::lock_guard<std::mutex> lock(asyncService().mutex);
        assert(asyncService().jobs.empty() && asyncService().bytes == 0 && asyncService().pipelines == 0);
    }
    finish(device);
    assert(!canceled && destroyed >= 1 && layoutDestroyed == 1 && moduleDestroyed == 1);
    assert(vkPipelineAsyncAvailable());
    // Repeated recovery/cancel cycles have one owner and release every job/byte
    // before the next epoch can enter. Includes cancellation before admission.
    for (unsigned epoch = 0; epoch < 8; ++epoch)
    {
        const auto nextDevice = reinterpret_cast<VkDevice>(uintptr_t(1000 + epoch));
        assert(vkPipelineAsyncStart(nextDevice));
        VkPipeline output = VK_NULL_HANDLE;
        desc.vert = desc.frag = VK_NULL_HANDLE;
        requestGraphicsPipeline(nextDevice, desc, &output, "cancel before bootstrap");
        requestGraphicsPipeline(nextDevice, desc, &output, "duplicate ensure");
        { std::lock_guard<std::mutex> lock(asyncService().mutex); assert(asyncService().jobs.size() == 1); }
        finish(nextDevice);
        assert(!output && vkPipelineAsyncAvailable());
        assert(asyncService().jobs.empty() && asyncService().layouts.empty());
        assert(asyncService().bytes == 0 && asyncService().pipelines == 0);
    }
    // Queue overflow is explicit refusal, with a null destination and bounded
    // metadata/held modules. A canceled bootstrap queue drains without a driver.
    assert(vkPipelineAsyncStart(device));
    std::vector<VkPipeline> outputs(kAsyncMaxPipelines + 1, VK_NULL_HANDLE);
    for (auto& output : outputs) requestGraphicsPipeline(device, desc, &output, "bounded queue");
    assert(!vkPipelinePending(&outputs.back()));
    assert(asyncService().pipelines == kAsyncMaxPipelines && asyncService().bytes <= kAsyncMaxBytes);
    finish(device);
    assert(asyncService().jobs.empty() && asyncService().bytes == 0 && vkPipelineAsyncAvailable());
    assert(vkPipelineAsyncStart(device));
    VkPipeline boot = VK_NULL_HANDLE;
    requestCustomPipeline(device, desc, "UI legacy-worker fixture", &boot, createCached);
    vkPipelineAsyncUiFrameRecorded();
    until([&] { vkPipelineAsyncPump(device); return boot != VK_NULL_HANDLE; });
    block = true; entered = false;
    std::atomic<bool> backgroundDone{false}, gpuDone{false}, releaseOwner{false};
    std::thread background([&] {
        VkPipelineDeviceUse deviceUse(device);
        assert(deviceUse.active());
        createCustomPipelineAdmitted(device, desc, "external admitted worker", createCached);
        gpuDone = true;
        std::unique_lock<std::mutex> lock(mutex);
        cv.wait(lock, [&] { return releaseOwner.load(); }); // CPU postprocessing still owns the device inputs
        backgroundDone = true;
    });
    until([&] { return entered.load(); });
    assert(!vkPipelineAsyncStop(device)); // a legacy/FX admitted callback retains the epoch too
    assert(!backgroundDone && !vkPipelineAsyncAvailable());
    block = false; cv.notify_all();
    until([&] { return gpuDone.load(); });
    assert(!vkPipelineAsyncStop(device)); // ownership spans setup/CPU postprocessing, not just a driver call
    releaseOwner = true; cv.notify_all();
    until([&] { return backgroundDone.load(); });
    background.join();
    finish(device);
    assert(vkPipelineAsyncAvailable());
    bool measured = false;
    for (auto& line : events) measured |= line.find("VKPipe: measurement key=") != std::string::npos;
    assert(measured);
    std::cout << "async service: real UI fallback-cache bootstrap, render-thread publication, transient 22 GiB learning/import, main refusal, cancellation/automatic input release, partial-handle OOM retries, external worker ownership, repeated epochs and bounded queue PASS\n";
}
