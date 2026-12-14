// #703 retained RmlUi geometry and display lists, independent of window ownership.
#include "linden_common.h"
#include "ssrmluivk.h"
#include "../llvkhitch.h"
#include "ssrmluibackdrop.h"
#include "ssrmluimsaa.h"
#include "ssrmluishaderslots.h"
#include "vk_device.h"
#include "vk_pipeline.h"
#include "vk_ui_surface.h"
#include "vk_ui_texture_host.h"
#include "vk_world_shaders_spv.h"

#include <RmlUi/Core/Dictionary.h>
#include <RmlUi/Core/DecorationTypes.h>
#include <RmlUi/Core/Variant.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/FileInterface.h>
#include <png.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <cstring>
#include <limits>
#include <new>
#include <utility>

namespace
{
// kGeometry: live meshes across every window (one per box, text run, decorator). 8192 ran out with Photo Studio's
// four panes open beside the HUD (#1669): each refused mesh was simply not drawn -- boxes and labels went missing.
// kHoles stays small: allocate() and freeRange() scan it per call. kActions: draw runs, layers and clip masks
// in one frame; 512 ran out typing in People's filter (#1669: every row's round picture is a mask), ~1.1 KB each.
constexpr uint32_t kGeometry = 32768, kHoles = 8192, kDraws = 8192, kActions = 2048;
// kGradients: distinct shaders (identical ones share a slot, ssrmluishaderslots.h); room for a long
// friends list's discs in the Chat panel's Contacts (one gradient per person).
constexpr uint32_t kTextures = 128, kFilters = 128, kGradients = 1024, kLayers = 8;
constexpr uint64_t kPoolBytes = 16ull << 20;
// #703 a draw record's flag: a glass surface's own shape, filled with the frame's shared blur of the
// world at its screen position (clean_rmlui.frag; the blur's slot and "ready" are push constants).
constexpr uint32_t kBackdropSample = 0x800u;
static_assert(ssbackdrop::kFormatR16G16B16Sfloat == VK_FORMAT_R16G16B16_SFLOAT &&
                  ssbackdrop::kFormatR16G16B16A16Sfloat == VK_FORMAT_R16G16B16A16_SFLOAT &&
                  ssbackdrop::kFormatR32G32B32Sfloat == VK_FORMAT_R32G32B32_SFLOAT &&
                  ssbackdrop::kFormatR32G32B32A32Sfloat == VK_FORMAT_R32G32B32A32_SFLOAT &&
                  ssbackdrop::kFormatB10G11R11Ufloat == VK_FORMAT_B10G11R11_UFLOAT_PACK32 &&
                  ssbackdrop::kFormatE5B9G9R9Ufloat == VK_FORMAT_E5B9G9R9_UFLOAT_PACK32,
              "ssrmluibackdrop.h's float formats are Vulkan's");
struct alignas(16) DrawRecord
{
    float    transform[16]{};
    float    translation[4]{};
    float    clip[4]{};
    uint32_t textures[4]{};
    uint64_t vertices = 0, reserved = 0;
};
static_assert(sizeof(DrawRecord) == 128);
struct alignas(16) Gradient
{
    float    p[4]{};
    uint32_t flags[4]{};
    float    colors[16][4]{};
    float    stops[16]{};
};
static_assert(sizeof(Gradient) == 352);
struct Push
{
    uint64_t records = 0, gradients = 0;
    float    viewport[4]{};
    float    params[4] = { 0, 0, 0, 1 };
    float    tint[4]   = { 1, 1, 1, 1 };
    uint32_t images[4]{};
    float    display[4]{}; // x: HDR paper white nits of a linear target (0: SDR / an intermediate)
};
VK_PUSH_BUDGET_CHECK(Push);

// Generational handles never alias a retired slot. No pointer handles escape.
uint64_t handle(uint32_t slot, uint32_t generation)
{ return (uint64_t(generation) << 32) | (slot + 1u); }
uint32_t handleSlot(uint64_t value)
{ return static_cast<uint32_t>(value) - 1u; }
uint32_t handleGeneration(uint64_t value)
{ return static_cast<uint32_t>(value >> 32); }
void identity(float* matrix)
{
    std::fill_n(matrix, 16, 0.f);
    matrix[0] = matrix[5] = matrix[10] = matrix[15] = 1.f;
}
// Stage and access scope of each layout the UI passes use (exact masks, no MEMORY_* catch-alls).
void layoutScope(VkImageLayout layout, VkPipelineStageFlags2& stage, VkAccessFlags2& access)
{
    switch (layout)
    {
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
        stage  = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        access = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        break;
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
        stage  = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        break;
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
        stage  = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        access = VK_ACCESS_2_TRANSFER_READ_BIT;
        break;
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
        stage  = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        break;
    case VK_IMAGE_LAYOUT_UNDEFINED:
        stage  = VK_PIPELINE_STAGE_2_NONE;
        access = 0;
        break;
    default: // a provider layout we do not know (present, general): full scope
        stage  = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        access = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
        break;
    }
}
void barrier(VkCommandBuffer cmd, VkImage image, VkImageLayout before, VkImageLayout after)
{
    VkImageMemoryBarrier2 b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
    layoutScope(before, b.srcStageMask, b.srcAccessMask);
    layoutScope(after, b.dstStageMask, b.dstAccessMask);
    b.oldLayout           = before;
    b.newLayout           = after;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image                                       = image;
    b.subresourceRange                            = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    VkDependencyInfo info{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    info.imageMemoryBarrierCount = 1;
    info.pImageMemoryBarriers    = &b;
    vkCmdPipelineBarrier2(cmd, &info);
}
} // namespace

struct SSRmlUiVK::State
{
    VkDeviceContext&   ctx;
    VkUITextureHost&   world;
    struct Hole
    { uint32_t offset = 0, bytes = 0; };
    struct Geometry
    {
        uint32_t generation = 0, offset = 0, bytes = 0, indexOffset = 0, count = 0;
        uint64_t use  = 0;
        bool     live = false, retained = false;
        // Its vertices' bounding box (local pixels) and whether it is only axis-aligned rectangles
        // (ssrmluimsaa::flatQuads: text, images, square boxes draw the same without multisampling).
        float    bounds[4]{};
        bool     flat = false;
    };
    struct Texture
    {
        GpuImage                          image{};
        GpuBuffer                         staging{};
        VkUITextureHost::Lease            lease{};
        VkImageLayout                     layout     = VK_IMAGE_LAYOUT_UNDEFINED;
        uint32_t                          generation = 0;
        uint64_t                          use = 0, stagingUse = 0;
        bool                              live = false, retained = false, upload = false;
        // Atlas textures keep their staging buffer (it is the CPU copy) and upload only the
        // regions written since the last upload; regionCount > kRegions uploads everything.
        static constexpr uint32_t         kRegions = 32;
        bool                              persistent = false;
        bool                              external   = false; // image owned by the viewer: never destroyed here
        bool                              flipY      = false; // bottom-up rows (viewer textures): sampled with v mirrored
        uint32_t                          regionCount = 0;
        VkRect2D                          regions[kRegions]{};
        // A layer target's multisampled companion (ssrmluimsaa.h): every write of an anti-aliased frame
        // goes there, `dirty` until it is resolved into `image`, which every read (sampling, blits) uses.
        // Never in a descriptor; its bytes are part of the lease. Released with the texture.
        GpuImage                          msaa{};
        VkImageLayout                     msaaLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        uint32_t                          samples    = 1;
        bool                              dirty      = false;
    };
    enum class Kind : uint8_t
    {
        Draw,
        Push,
        Pop,
        Composite,
        Mask,
        Save,
        Backdrop // #703 the shared blur composited into `destination` (mask: texture), mode 4
    };
    struct Action
    {
        Kind                   kind  = Kind::Draw;
        uint32_t               first = 0, count = 0, source = 0, destination = 0;
        uint32_t               filterCount = 0;
        uint64_t               texture     = 0;
        uint64_t               filters[16]{};
        Rml::BlendMode         blend = Rml::BlendMode::Blend;
        Rml::ClipMaskOperation mask  = Rml::ClipMaskOperation::Set;
        float                  clip[4]{};
        float                  area[4]{}; // Mask: the pixels its geometry can cover (end(): the anti-aliased pass's area)
    };
    enum class FilterKind : uint8_t
    {
        None,
        Blur,
        Shadow,
        Opacity,
        Mask
    };
    struct Filter
    {
        FilterKind kind       = FilterKind::None;
        uint32_t   generation = 0;
        float      sigma = 0, opacity = 1, offset[2]{}, color[4]{};
        uint64_t   texture = 0;
        bool       live    = false;
    };
    struct Shader
    {
        uint32_t generation = 0;
        uint64_t use        = 0;
        bool     live = false, retained = false;
    };
    struct ListBuffer
    {
        GpuBuffer data{};
        uint64_t  use = 0;
    };
    struct Snapshot
    {
        VkDescriptorSet set      = VK_NULL_HANDLE;
        uint64_t        revision = 0, use = 0;
        std::array<uint32_t, kTextures> members{};
    };
    struct Timers
    {
        VkQueryPool pool  = VK_NULL_HANDLE;
        uint32_t    count = 0;
        uint64_t    use   = 0;
        const char* names[kActions * 2]{};
    };

    // Callback work is counted, not clocked per primitive (also in diagnostic frames).
    struct CpuCalls { unsigned compile = 0, poolBytes = 0, geometry = 0, scissor = 0, masks = 0; };
    CpuCalls cpuCalls;

    std::array<Geometry, kGeometry>                      geometry{};
    std::array<uint16_t, kDraws>                         retainedGeom{};
    uint32_t                                             retainedGeomCount = 0;
    std::array<Hole, kHoles>                             holes{};
    std::array<Texture, kTextures>                       textures{};
    std::array<Filter, kFilters>                         filters{};
    std::array<std::array<Filter, 16>, kActions>         listFilters{};
    std::array<Shader, kGradients>                       shaders{};
    ssshaderslots::Slots<Gradient, kGradients>         shaderSlots; // who uses each slot (shared when equal)
    std::array<DrawRecord, kDraws>                       records{};
    // CPU-only generational identity, resolved while RenderGeometry already has it.
    // A world bindless slot is not a local texture index (and may be reused later).
    std::array<uint64_t, kDraws>                         drawTextures{};
    std::array<VkDrawIndexedIndirectCommand, kDraws>     draws{};
    std::array<Action, kActions>                         actions{};
    std::array<std::array<uint64_t, 2>, kActions>        actionSamples{};
    std::array<uint8_t, kActions>                        actionMasks{};
    std::array<ListBuffer, 4>                            lists{};
    std::array<Snapshot, 4>                              snapshots{};
    std::array<Timers, 3>                                timers{};
    GpuBuffer                                            pool{}, gradientBuffer{};
    uint32_t         geometryHint = 0, geometryLive = 0, geometryPeak = 0;
    uint32_t         poolHead = 0, poolLive = 0, poolPeak = 0, generation = 0, drawCount = 0, actionCount = 0, listSlot = 0;
    uint32_t         layer = 0, layerStack[kLayers]{}, layerDepth = 0, layerCount = 0;
    uint32_t         maskSlot         = 0;
    uint64_t         white            = 0, layerTextures[kLayers]{}, maskTextures[2]{}, scratch[3]{};
    VkSampler        sampler          = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool   = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout   = VK_NULL_HANDLE;
    VkPipeline       geometryPipeline = VK_NULL_HANDLE, layerPipeline = VK_NULL_HANDLE;
    VkPipeline       maskPipeline = VK_NULL_HANDLE;
    VkPipeline       postPipeline = VK_NULL_HANDLE, replacePipeline = VK_NULL_HANDLE;
    VkPipeline       layerPostPipeline = VK_NULL_HANDLE, layerReplacePipeline = VK_NULL_HANDLE;
    // #703 anti-aliased frames: the same layer pipelines at msSamples (geometry, clip mask, composites).
    VkPipeline       msLayerPipeline = VK_NULL_HANDLE, msMaskPipeline = VK_NULL_HANDLE;
    VkPipeline       msPostPipeline = VK_NULL_HANDLE, msReplacePipeline = VK_NULL_HANDLE;
    uint32_t         msSamples = 0;
    // Pipelines of a previous surface format / sample count, destroyed once the GPU is past `use`.
    struct RetiredPipeline
    {
        VkPipeline pipeline = VK_NULL_HANDLE;
        uint64_t   use      = 0;
    };
    std::array<RetiredPipeline, 32> retiredPipelines{};
    std::chrono::steady_clock::time_point pipelineRetryAt{}, pipelineLogAt{};
    uint64_t         pipelineRequestKey = 0;
    uint32_t         pipelineRetries    = 0;
    VkFormat         format = VK_FORMAT_UNDEFINED;
    VkExtent2D       extent{};
    uint64_t         completed = 0, serial = 0, revision = 1;
    int              failLine = 0; // source line of the first capture failure (diagnostics)
    // #703 z-slot segments: the display list split where the viewer interleaves other UI.
    static constexpr uint32_t kSegments = 8;
    uint32_t         segmentStart[kSegments]{}, segmentCount = 1;
    bool             segmentBreak = false;
    VkDescriptorSet  frameSet     = VK_NULL_HANDLE; // segment 0's snapshot, reused by later segments
    Timers*          frameTimers  = nullptr;
    uint32_t         maxIndirect  = 0;              // limits.maxDrawIndirectCount (queried once)
    uint64_t         frameSegmentSerial = 0;
    // #703 anti-aliasing (ssrmluimsaa.h). samples: the layer targets' sample count (1: none);
    // samplesSupported: VkSampleCountFlags of an RGBA8 colour attachment; heapBytes: the largest
    // device-local heap; pixelRatio: framebuffer pixels per UI unit of the captured list (the host's
    // dp ratio); listMsaa: the captured list has an edge that is not axis-aligned (else it draws as
    // before, single-sampled). base: the anti-aliased base layer, cleared to transparent, drawn
    // multisampled, resolved and composited over the surface at the end of each segment (and before
    // anything reads layer 0); segmentBase: the pixels a segment's base-layer writes can cover.
    uint32_t         samples = 1, samplesSupported = VK_SAMPLE_COUNT_1_BIT, sampleOverride = 0;
    uint64_t         heapBytes = 0;
    float            pixelRatio = 1, capturePixelRatio = 1;
    bool             listMsaa = false, baseCleared = false, baseLive = false;
    uint64_t         base = 0;
    float            segmentBase[kSegments][4]{};
    bool             recordBroken = false; // a pass refused while recording (this frame only)
    bool             msFrame      = false; // this frame draws the layer targets multisampled
    std::chrono::steady_clock::time_point upgradeAt{}; // the next try to give a 1x target its companion
    uint32_t         loggedSamples = 0;    // the last sample count written to the log
    void             fail(int line, const char* reason = "capture") noexcept
    {
        if (!failed)
        {
            failLine   = line;
            failReason = reason;
        }
        failed = true;
    }
    // A record that draws nothing this frame (the list stays valid: the next frame tries again).
    bool             recordFail(int line, const char* reason = nullptr) noexcept
    {
        failLine   = line;
        failReason = reason;
        return false;
    }
    const char*      failReason = nullptr;
    bool             capturing = false, failed = false, visible = false, scissor = false, maskEnabled = false, maskNeeded = false;
    bool             cpuAllocationFailure = false, rendering = false;
    // #703 the shared backdrop (ssrmluibackdrop.h): ONE blur of the world per frame, made before the
    // UI draws when the list has a glass surface, sampled by each of them inside its own shape.
    // backdrop[0]: the half-size box filter (quarter plans), [1]: the blurred result, [2]: the
    // blur's other half. RmlUi's backdrop-filter sequence is recognised while capturing: its
    // temporary layer is never allocated or cleared (virtualLayers), its blur never runs.
    uint64_t         backdrop[3]{};
    ssbackdrop::Plan backdropPlan{};
    // #703 HDR output (ssrmluibackdrop.h Source::Hdr): the world blitted at half size into this float
    // image (its nits kept), encoded into the 8-bit targets at paper white, then blurred as in SDR.
    // Made only while the list blurs a linear-nits world, dropped when HDR goes off or the plan changes.
    uint64_t         backdropHdr       = 0;
    VkFormat         backdropHdrFormat = VK_FORMAT_UNDEFINED;
    bool             hdrBackdrop       = false; // this frame's world is linear nits (set by record)
    bool             hdrFormatKnown    = false; // hdrFormatChosen asked of the device once
    VkFormat         hdrFormatChosen   = VK_FORMAT_UNDEFINED;
    float            backdropSigma    = 0;     // the captured backdrops' blur radius (px, the largest)
    bool             backdropUsed     = false; // the captured list samples the blur
    bool             backdropReady    = false; // this frame's blur ran
    uint32_t         virtualLayers    = 0;     // bit per layer handle: a backdrop's temporary layer
    uint32_t         layerCountAtPush = 0;
    uint32_t         backdropFirst    = 0;           // the first action after a backdrop's blur (its clip follows)
    // Per mask slot: a glass surface's clip mask taken out of the list (its record slot now draws
    // the surface's shape, merged into the draws before it: no extra pass). RmlUi still holds that
    // mask as set, so a later reader of the slot puts it back first (readMask).
    struct PendingMask
    {
        bool                         live = false;
        Action                       action{};
        DrawRecord                   record{};
        VkDrawIndexedIndirectCommand draw{};
    };
    PendingMask      pendingMask[2]{};
    void             readMask(uint32_t slot) noexcept
    {
        if (slot >= 2 || !pendingMask[slot].live)
            return;
        PendingMask& p = pendingMask[slot];
        p.live         = false;
        if (drawCount == kDraws)
        {
            fail(__LINE__);
            return;
        }
        Action* a = action(Kind::Mask);
        if (!a)
            return;
        const uint32_t idx = drawCount++;
        *a                 = p.action;
        a->first           = idx;
        records[idx]       = p.record;
        draws[idx]         = p.draw;
        draws[idx].firstInstance = idx;
    }
    VkImage          restoreImage  = VK_NULL_HANDLE;
    VkImageLayout    restoreLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    float            transform[16]{}, clip[4] = { 0, 0, 1e8f, 1e8f };
    uint32_t         activeGradient = 0;
    Timers*          activeTimers   = nullptr;
    uint64_t         timestampMask  = 0;
    double           timestampMs    = 0;
    struct Timing
    {
        const char* name = nullptr;
        double      sum = 0, peak = 0;
        uint32_t    count = 0;
    };
    Timing                                timings[24]{};
    SSRmlUiVK::NamedTextureSource         namedTexture;
    std::chrono::steady_clock::time_point reportAt = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point refuseAt{};

    State(VkDeviceContext& c, VkUITextureHost& w) : ctx(c), world(w) { identity(transform); }
    ~State();
    bool      init() noexcept;
    bool      pipelines(VkFormat targetFormat, uint32_t multisample) noexcept;
    bool      msPipelinesReady() const noexcept
    {
        return msSamples > 1 && msLayerPipeline && msMaskPipeline && msPostPipeline && msReplacePipeline;
    }
    bool      retirePipeline(VkPipeline& pipeline) noexcept;
    void      destroyRetiredPipelines(bool all) noexcept;
    void      dropTargets() noexcept;
    bool      msaaTargets() noexcept;
    void      resolve(VkCommandBuffer cmd, Texture& t, const VkRect2D* area = nullptr) noexcept;
    uint32_t  allocate(uint32_t bytes) noexcept;
    void      freeRange(uint32_t offset, uint32_t bytes) noexcept;
    Action*   action(Kind kind) noexcept;
    Geometry* geom(uint64_t value) noexcept;
    Texture*  tex(uint64_t value) noexcept;
    Filter*   filter(uint64_t value) noexcept;
    uint64_t  image(uint32_t w, uint32_t h, const Rml::byte* data = nullptr, uint32_t multisample = 1,
                    VkFormat format = VK_FORMAT_R8G8B8A8_UNORM) noexcept;
    VkFormat  hdrBackdropFormat() noexcept;
    bool      ensureTargets(VkExtent2D target) noexcept;
    bool      snapshot(VkDescriptorSet& set) noexcept;
    bool      upload(VkCommandBuffer cmd) noexcept;
    // An anti-aliased frame (msFrame) draws a texture that has a multisampled companion into it.
    void      target(VkCommandBuffer cmd, Texture* t, const VkUISurfaceTarget& surface, bool clear, const VkRect2D* area = nullptr) noexcept;
    void      endTarget(VkCommandBuffer cmd) noexcept;
    void      sample(VkCommandBuffer cmd, Texture& t) noexcept;
    void      post(VkCommandBuffer cmd, Texture& src, Texture* dst, const VkUISurfaceTarget&, VkDescriptorSet, uint32_t mode, bool blend,
                   float opacity = 1, const float* tint = nullptr, float dx = 0, float dy = 0, float sigma = 0, Texture* mask = nullptr,
                   bool clipped = true, const char* name = nullptr, int caller = __builtin_LINE()) noexcept;
    bool      blurBackdrop(const VkUISurfaceTarget&, VkDescriptorSet) noexcept;
    bool      backdropComposite(uint32_t source, uint32_t destination, Rml::Span<const Rml::CompiledFilterHandle> filters) noexcept;
    void      timer(VkCommandBuffer cmd, const char* name = nullptr) noexcept;
    void      refusal(const char* operation, uint64_t bytes) noexcept;
    void      dropTexture(uint64_t id) noexcept
    {
        if (auto* t = tex(id))
            if (t->live)
            {
                t->live = false;
                ++revision;
            }
    }
    uint32_t slot(uint64_t id) noexcept
    {
        auto* t = tex(id);
        return t ? t->lease.slot : 0;
    }
};

SSRmlUiVK::State::~State()
{
    // The caller must retire the final submission before destroying this object.
    // No implicit queue/device wait is hidden in a UI destructor.
    for (auto& t : textures)
        if (t.image.image)
        {
            if (world.release(t.lease, completed) && !t.external)
            {
                ctx.destroyImage(t.image);
                if (t.msaa.image)
                    ctx.destroyImage(t.msaa);
            }
            if (t.staging.buffer && t.stagingUse <= completed)
                ctx.destroyBuffer(t.staging);
        }
    for (auto& b : lists)
        if (b.data.buffer && b.use <= completed)
            ctx.destroyBuffer(b.data);
    if (pool.buffer && serial <= completed)
        ctx.destroyBuffer(pool);
    if (gradientBuffer.buffer && serial <= completed)
        ctx.destroyBuffer(gradientBuffer);
    // Destruction is legal only after completion, including the pools and sampler.
    if (serial > completed)
        return;
    for (auto& t : timers)
        if (t.pool)
            vkDestroyQueryPool(ctx.device(), t.pool, nullptr);
    destroyRetiredPipelines(true);
    for (VkPipeline p : { geometryPipeline, layerPipeline, maskPipeline, postPipeline, replacePipeline, layerPostPipeline,
                          layerReplacePipeline, msLayerPipeline, msMaskPipeline, msPostPipeline, msReplacePipeline })
        if (p)
        {
            vkForgetPipeline(p);
            vkDestroyPipeline(ctx.device(), p, nullptr);
        }
    if (pipelineLayout)
        vkDestroyPipelineLayout(ctx.device(), pipelineLayout, nullptr);
    if (descriptorPool)
        vkDestroyDescriptorPool(ctx.device(), descriptorPool, nullptr);
    if (sampler)
        vkDestroySampler(ctx.device(), sampler, nullptr);
}

namespace
{
const char* gCreateFailure = nullptr; // SSRmlUiVK::createFailure (render thread only)
}

bool SSRmlUiVK::State::init() noexcept
try
{
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(ctx.physicalDevice(), &props);
    timestampMs    = double(props.limits.timestampPeriod) * 1e-6;
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(ctx.physicalDevice(), &count, nullptr);
    if (ctx.queueFamily() < count)
    {
        // Queue family count is device-bounded; allocation failure stays soft.
        try
        {
            std::vector<VkQueueFamilyProperties> families(count);
            vkGetPhysicalDeviceQueueFamilyProperties(ctx.physicalDevice(), &count, families.data());
            const uint32_t bits = families[ctx.queueFamily()].timestampValidBits;
            timestampMask       = bits == 64 ? UINT64_MAX : bits ? (uint64_t(1) << bits) - 1 : 0;
        }
        catch (const std::bad_alloc&)
        {
            gCreateFailure = "out of memory (queue families)";
            return false;
        }
    }
    if (!timestampMask)
    {
        gCreateFailure = "the queue family has no timestamps";
        return false;
    }
    // #703 anti-aliasing: the sample counts an RGBA8 layer target can have (colour attachment, resolved
    // by vkCmdResolveImage: TRANSFER_SRC) and the device-local heap the multisampled targets are capped by.
    {
        VkImageFormatProperties ifp{};
        if (vkGetPhysicalDeviceImageFormatProperties(ctx.physicalDevice(), VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_TYPE_2D,
                                                     VK_IMAGE_TILING_OPTIMAL,
                                                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, 0,
                                                     &ifp) == VK_SUCCESS)
            samplesSupported = (ifp.sampleCounts & props.limits.framebufferColorSampleCounts) | VK_SAMPLE_COUNT_1_BIT;
        VkPhysicalDeviceMemoryProperties memory{};
        vkGetPhysicalDeviceMemoryProperties(ctx.physicalDevice(), &memory);
        for (uint32_t i = 0; i < memory.memoryHeapCount; ++i)
            if (memory.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
                heapBytes = (std::max)(heapBytes, uint64_t(memory.memoryHeaps[i].size));
    }
    VkMemScope                      category(VKMEM_UI);
    VkDeviceContext::SoftAllocScope soft(&ctx);
    pool = ctx.createBuffer(
        kPoolBytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
    gradientBuffer =
        ctx.createBuffer(sizeof(Gradient) * kGradients, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
    if (!pool.buffer || !pool.mapped || !gradientBuffer.buffer || !gradientBuffer.mapped)
    {
        gCreateFailure = "its vertex / gradient buffers could not be made";
        return false;
    }
    VkSamplerCreateInfo sci{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(ctx.device(), &sci, nullptr, &sampler) != VK_SUCCESS)
    {
        gCreateFailure = "vkCreateSampler failed";
        return false;
    }
    const VkDescriptorSetLayout layout = world.layout();
    if (!layout)
    {
        gCreateFailure = "the world renderer has no texture set layout";
        return false;
    }
    VkPipelineLayoutCreateInfo pci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    VkPushConstantRange        push{ VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push) };
    pci.setLayoutCount         = 1;
    pci.pSetLayouts            = &layout;
    pci.pushConstantRangeCount = 1;
    pci.pPushConstantRanges    = &push;
    if (vkCreatePipelineLayout(ctx.device(), &pci, nullptr, &pipelineLayout) != VK_SUCCESS)
    {
        gCreateFailure = "vkCreatePipelineLayout failed";
        return false;
    }
    VkDescriptorPoolSize       size{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, world.capacity() * 4u };
    VkDescriptorPoolCreateInfo dpi{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    dpi.flags         = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    dpi.maxSets       = 4;
    dpi.poolSizeCount = 1;
    dpi.pPoolSizes    = &size;
    if (vkCreateDescriptorPool(ctx.device(), &dpi, nullptr, &descriptorPool) != VK_SUCCESS)
    {
        gCreateFailure = "vkCreateDescriptorPool failed";
        return false;
    }
    const Rml::byte whitePixel[4] = { 255, 255, 255, 255 };
    white                         = image(1, 1, whitePixel);
    if (!white)
        gCreateFailure = "its first image (1x1 white) could not be made or given a world texture slot";
    return white != 0;
}
catch (const std::bad_alloc&)
{
    cpuAllocationFailure = true;
    gCreateFailure       = "out of memory";
    return false;
}

uint32_t SSRmlUiVK::State::allocate(uint32_t bytes) noexcept
{
    bytes = (bytes + 15u) & ~15u;
    for (auto& h : holes)
        if (h.bytes >= bytes)
        {
            const uint32_t offset = h.offset;
            h.offset += bytes;
            h.bytes -= bytes;
            poolLive += bytes;
            poolPeak = (std::max)(poolPeak, poolLive);
            return offset;
        }
    if (bytes > kPoolBytes - poolHead)
    {
        refusal("geometry_pool", bytes);
        return UINT32_MAX;
    }
    const uint32_t offset = poolHead;
    poolHead += bytes;
    poolLive += bytes;
    poolPeak = (std::max)(poolPeak, poolLive);
    return offset;
}
void SSRmlUiVK::State::freeRange(uint32_t offset, uint32_t bytes) noexcept
{
    bytes = (bytes + 15u) & ~15u;
    poolLive -= bytes;
    // Coalesce with the free neighbours on BOTH sides, and give a range that ends at the head back to the
    // head. Merging only one side and never retracting the head split the pool into slivers: the head
    // walked to 16 MB while ~0.6 MB was live, then every new text run was refused (labels vanished).
    uint32_t lo = offset, hi = offset + bytes;
    for (auto& h : holes)
        if (h.bytes && h.offset + h.bytes == lo)
        {
            lo      = h.offset;
            h.bytes = 0;
            break;
        }
    for (auto& h : holes)
        if (h.bytes && h.offset == hi)
        {
            hi      = h.offset + h.bytes;
            h.bytes = 0;
            break;
        }
    if (hi == poolHead)
    {
        poolHead = lo;
        return;
    }
    for (auto& h : holes)
        if (!h.bytes)
        {
            h = { lo, hi - lo };
            return;
        }
}
SSRmlUiVK::State::Geometry* SSRmlUiVK::State::geom(uint64_t value) noexcept
{
    const auto s = handleSlot(value);
    return s < geometry.size() && geometry[s].generation == handleGeneration(value) ? &geometry[s] : nullptr;
}
SSRmlUiVK::State::Texture* SSRmlUiVK::State::tex(uint64_t value) noexcept
{
    const auto s = handleSlot(value);
    return s < textures.size() && textures[s].generation == handleGeneration(value) ? &textures[s] : nullptr;
}
SSRmlUiVK::State::Filter* SSRmlUiVK::State::filter(uint64_t value) noexcept
{
    const auto s = handleSlot(value);
    return s < filters.size() && filters[s].generation == handleGeneration(value) ? &filters[s] : nullptr;
}
SSRmlUiVK::State::Action* SSRmlUiVK::State::action(Kind kind) noexcept
{
    if (!capturing || failed || actionCount == actions.size())
    {
        // #1669 the reason says which (a full table is the frame's draw / layer / mask steps, kActions)
        fail(__LINE__, !capturing ? "action outside a capture" : failed ? "action after a failure" : "action table full");
        return nullptr;
    }
    auto& a = actions[actionCount++];
    a       = {};
    a.kind  = kind;
    if (scissor)
        std::copy_n(clip, 4, a.clip);
    else
    {
        a.clip[2] = a.clip[3] = 1e8f;
    }
    return &a;
}

uint64_t SSRmlUiVK::State::image(uint32_t w, uint32_t h, const Rml::byte* data, uint32_t multisample, VkFormat format) noexcept
{
    // #703 RGBA8 (every UI image), or the HDR backdrop's float image (no data, single-sampled, sampled
    // and blitted into).
    const bool     rgba8 = format == VK_FORMAT_R8G8B8A8_UNORM;
    const uint64_t texel = format == VK_FORMAT_R16G16B16A16_SFLOAT ? 8 : 4;
    // multisample > 1: a layer target with its multisampled companion (no pixels, a colour attachment).
    if (multisample != 1 && (data || !rgba8 || (multisample != 2 && multisample != 4 && multisample != 8)))
        return 0;
    if (!w || !h || w > 8192 || h > 8192 || uint64_t(w) * h * texel > (64ull << 20) || generation == UINT32_MAX || (!rgba8 && data))
    {
        refusal("image_extent", uint64_t(w) * h * texel);
        return 0;
    }
    uint32_t index = 0;
    while (index < textures.size() && textures[index].generation)
        ++index;
    if (index == textures.size())
    {
        refusal("image_slots", uint64_t(w) * h * 4);
        return 0;
    }
    const uint64_t bytes = uint64_t(w) * h * texel * (1u + (multisample > 1 ? multisample : 0u));
    if (bytes > world.budget() || world.bytes() > world.budget() - bytes)
    {
        refusal(multisample > 1 ? "image_budget_msaa" : "image_budget", bytes);
        return 0;
    }
    Texture t;
    try
    {
        VkMemScope                      category(VKMEM_UI);
        VkDeviceContext::SoftAllocScope soft(&ctx);
        t.image = ctx.createImage2D(w, h, format,
                                    rgba8 ? VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                                                VK_IMAGE_USAGE_TRANSFER_SRC_BIT
                                          : VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                    VK_IMAGE_ASPECT_COLOR_BIT);
        if (!t.image.image)
            return 0;
        if (multisample > 1)
        {
            // Written as a colour attachment, read only by vkCmdResolveImage (TRANSFER_SRC); never sampled.
            t.msaa = ctx.createImage2DMultisample(w, h, VK_FORMAT_R8G8B8A8_UNORM,
                                                  VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                                  VkSampleCountFlagBits(multisample));
            if (!t.msaa.image)
            {
                ctx.destroyImage(t.image);
                return 0;
            }
            t.samples = multisample;
        }
        t.lease = world.reserve(t.image.view, sampler, ctx.allocBytes(t.image) + (t.msaa.image ? ctx.allocBytes(t.msaa) : 0));
        if (!t.lease.generation)
        {
            if (t.msaa.image)
                ctx.destroyImage(t.msaa);
            ctx.destroyImage(t.image);
            return 0;
        }
        if (data)
        {
            t.staging = ctx.createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            if (!t.staging.buffer || !t.staging.mapped)
            {
                world.release(t.lease, completed);
                ctx.destroyImage(t.image);
                if (t.staging.buffer)
                    ctx.destroyBuffer(t.staging);
                return 0;
            }
            std::memcpy(t.staging.mapped, data, bytes);
            t.upload = true;
        }
        t.generation    = ++generation;
        t.live          = true;
        textures[index] = t;
        ++revision;
        return handle(index, t.generation);
    }
    catch (const std::bad_alloc&)
    {
        if (t.lease.generation)
            world.release(t.lease, completed);
        if (t.staging.buffer)
            ctx.destroyBuffer(t.staging);
        if (t.msaa.image)
            ctx.destroyImage(t.msaa);
        if (t.image.image)
            ctx.destroyImage(t.image);
        cpuAllocationFailure = true;
        return 0;
    }
}

bool SSRmlUiVK::State::snapshot(VkDescriptorSet& set) noexcept
try
{
    VK_UI_HITCH_SCOPE("vk_uiRmlTextures");
    // An immutable snapshot owns *all* descriptors it contains through its last
    // binding, even when a particular draw does not sample every entry. Dead,
    // unretained images are omitted from new snapshots and can then retire.
    auto pinSnapshot = [&]()
    {
        for (auto& t : textures)
            if (t.generation && (t.live || t.retained))
            {
                t.use = (std::max)(t.use, serial);
                world.pin(t.lease, serial);
            }
    };
    // Backings/leases/sampler are immutable for a Texture generation; creation and
    // retirement also change revision. A new device owns a fresh State/snapshot table.
    // Capture retention can change without any descriptor identity changing: compare
    // the final membership, rather than invalidating while begin() clears its flags.
    std::array<uint32_t, kTextures> members{};
    for (uint32_t i = 0; i < kTextures; ++i)
        if (textures[i].live || textures[i].retained)
            members[i] = textures[i].generation;
    for (auto& s : snapshots)
        if (s.set && s.revision == revision && s.members == members)
        {
            s.use = serial;
            set   = s.set;
            pinSnapshot();
            return true;
        }
    Snapshot* entry = nullptr;
    for (auto& s : snapshots)
        if (!s.set || s.use <= completed)
        {
            entry = &s;
            break;
        }
    if (!entry)
        return false;
    if (entry->set)
    {
        vkFreeDescriptorSets(ctx.device(), descriptorPool, 1, &entry->set);
        *entry = {};
    }
    const VkDescriptorSetLayout layout = world.layout();
    VkDescriptorSetAllocateInfo ai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    ai.descriptorPool     = descriptorPool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts        = &layout;
    if (vkAllocateDescriptorSets(ctx.device(), &ai, &entry->set) != VK_SUCCESS)
        return false;
    if (LLVKHitch::state().ui_detail) LLVKHitch::count("vk_uiRmlDescriptorAllocs");
    std::array<VkDescriptorImageInfo, kTextures> infos{};
    std::array<VkWriteDescriptorSet, kTextures>  writes{};
    uint32_t                                     n = 0;
    for (const auto& t : textures)
        if (t.generation && (t.live || t.retained))
        {
            if (!world.descriptor(t.lease, infos[n]))
                return false;
            auto& w           = writes[n];
            w.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet          = entry->set;
            w.dstBinding      = 0;
            w.dstArrayElement = t.lease.slot;
            w.descriptorCount = 1;
            w.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w.pImageInfo      = &infos[n];
            ++n;
        }
    vkUpdateDescriptorSets(ctx.device(), n, writes.data(), 0, nullptr);
    if (LLVKHitch::state().ui_detail) LLVKHitch::count("vk_uiRmlDescriptorWrites", n);
    entry->members  = members;
    entry->revision = revision;
    entry->use      = serial;
    set             = entry->set;
    pinSnapshot();
    return true;
}
catch (const std::bad_alloc&)
{
    cpuAllocationFailure = true;
    return false;
}

// The UI's pipelines are requested from the render-thread pipeline service (vk_pipeline.h): they
// arrive asynchronously, and a refused request leaves its slot empty. Named "UI ...", they take the
// service's UI lane (its own worker, VKPIPE_PRIO_USER: the next free compile thread, ahead of the
// world's login batch and its FIFO requests; #703: the login card at a cold start waited seconds
// behind them, a grey screen). So every call requests each empty slot that has no request
// pending, and the caller draws only once the set it needs has arrived:
//   the surface set (geometryPipeline, postPipeline, replacePipeline) at the target's format, made
//   again when that format changes (an HDR or frame-generation UI layer is RGBA8, the swapchain BGRA8);
//   the single-sample layer set (RGBA8);
//   with multisample > 1, the multisampled layer set at that count (made again when it changes).
// True: the surface and single-sample sets are ready (msPipelinesReady() says the rest).
bool SSRmlUiVK::State::pipelines(VkFormat targetFormat, uint32_t multisample) noexcept
{
    if (format != targetFormat)
    {
        if (!retirePipeline(geometryPipeline) || !retirePipeline(postPipeline) || !retirePipeline(replacePipeline))
            return false;
        format          = targetFormat;
        pipelineRetryAt = {}; // the new set is requested at once
    }
    if (multisample > 1 && msSamples != multisample)
    {
        if (!retirePipeline(msLayerPipeline) || !retirePipeline(msMaskPipeline) || !retirePipeline(msPostPipeline) ||
            !retirePipeline(msReplacePipeline))
            return false;
        msSamples       = multisample;
        pipelineRetryAt = {};
    }
    struct Want
    {
        VkPipeline* slot;
        const char* name;
        VkFormat    colorFormat;
        uint32_t    samples; // 0: not wanted this call
        bool        post, blend;
    };
    const uint32_t ms     = multisample > 1 ? msSamples : 0u;
    const Want     all[] = {
        { &geometryPipeline, "UI rmlui_geometry", targetFormat, 1, false, true },
        { &postPipeline, "UI rmlui_composite", targetFormat, 1, true, true },
        { &replacePipeline, "UI rmlui_replace", targetFormat, 1, true, false },
        { &layerPipeline, "UI rmlui_layer", VK_FORMAT_R8G8B8A8_UNORM, 1, false, true },
        { &maskPipeline, "UI rmlui_mask", VK_FORMAT_R8G8B8A8_UNORM, 1, false, false },
        { &layerPostPipeline, "UI rmlui_layer_composite", VK_FORMAT_R8G8B8A8_UNORM, 1, true, true },
        { &layerReplacePipeline, "UI rmlui_layer_replace", VK_FORMAT_R8G8B8A8_UNORM, 1, true, false },
        { &msLayerPipeline, "UI rmlui_layer_msaa", VK_FORMAT_R8G8B8A8_UNORM, ms, false, true },
        { &msMaskPipeline, "UI rmlui_mask_msaa", VK_FORMAT_R8G8B8A8_UNORM, ms, false, false },
        { &msPostPipeline, "UI rmlui_layer_composite_msaa", VK_FORMAT_R8G8B8A8_UNORM, ms, true, true },
        { &msReplacePipeline, "UI rmlui_layer_replace_msaa", VK_FORMAT_R8G8B8A8_UNORM, ms, true, false },
    };
    constexpr uint32_t kWants = sizeof(all) / sizeof(all[0]);
    const Want*        missing[kWants]{};
    uint32_t           missingCount = 0;
    // A slot still empty with nothing pending was refused (queue full, quarantined, failed): asked
    // again at most once a second, logged on the first request of a set and then every 30 s.
    const auto now = std::chrono::steady_clock::now();
    if (now >= pipelineRetryAt)
        for (const Want& w : all)
            if (w.samples && !*w.slot && !vkPipelinePending(w.slot))
                missing[missingCount++] = &w;
    if (missingCount)
    {
        pipelineRetryAt = now + std::chrono::seconds(1);
        const uint64_t key   = (uint64_t(uint32_t(targetFormat)) << 8) | multisample;
        const bool     first = key != pipelineRequestKey;
        pipelineRequestKey   = key;
        pipelineRetries      = first ? 0u : pipelineRetries + 1u;
        const auto      t0 = std::chrono::steady_clock::now();
        VkShaderModule  modules[4]{};
        const uint32_t* code[]  = { kWorldRmlUiVertSpv, kWorldRmlUiFragSpv, kWorldRmlUiPostVertSpv, kWorldRmlUiPostFragSpv };
        const size_t    sizes[] = { sizeof(kWorldRmlUiVertSpv), sizeof(kWorldRmlUiFragSpv), sizeof(kWorldRmlUiPostVertSpv),
                                    sizeof(kWorldRmlUiPostFragSpv) };
        const char*     names[] = { "rmlui_vert", "rmlui_frag", "rmlui_post_vert", "rmlui_post_frag" };
        bool            success = true;
        for (uint32_t i = 0; i < 4; ++i)
        {
            VkShaderModuleCreateInfo ci{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
            ci.codeSize = sizes[i];
            ci.pCode    = code[i];
            if (vkCreateShaderModule(ctx.device(), &ci, nullptr, &modules[i]) != VK_SUCCESS)
            {
                success = false;
                break;
            }
            try
            {
                vkNoteShaderModule(modules[i], code[i], sizes[i], names[i]);
            }
            catch (const std::bad_alloc&)
            {
                cpuAllocationFailure = true;
                success              = false;
                break;
            }
        }
        if (success)
        {
            try
            {
                for (uint32_t i = 0; i < missingCount; ++i)
                {
                    const Want&          w = *missing[i];
                    GraphicsPipelineDesc d;
                    d.layout      = pipelineLayout;
                    d.vert        = modules[w.post ? 2 : 0];
                    d.frag        = modules[w.post ? 3 : 1];
                    d.blend       = w.blend;
                    d.colorFormat = w.colorFormat;
                    d.samples     = VkSampleCountFlagBits(w.samples);
                    createGraphicsPipelineInto(ctx.device(), d, w.slot, w.name);
                }
                pipelineBatchFlush(ctx.device());
            }
            catch (const std::bad_alloc&)
            {
                cpuAllocationFailure = true;
                success              = false;
            }
        }
        for (auto module : modules)
            if (module)
            {
                try
                {
                    destroyShaderModuleDeferred(ctx.device(), module);
                }
                catch (const std::bad_alloc&)
                {
                    destroyShaderModuleDeferred(ctx.device(), module, nullptr);
                    cpuAllocationFailure = true;
                    success              = false;
                }
            }
        // (The interface's own pipelines are requested on the render thread at its first frame and
        //  published by the pipeline service when compiled: the UI layer draws once they arrive.)
        if (first || now >= pipelineLogAt)
        {
            pipelineLogAt = now + std::chrono::seconds(30);
            std::fprintf(stderr, "[vkgfx] RmlUi: %u interface pipelines %s in %.0f ms (target format %d, %u samples, retry %u)\n",
                         missingCount, success ? "requested" : "NOT requested",
                         std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), int(targetFormat),
                         multisample, pipelineRetries);
        }
    }
    return geometryPipeline && postPipeline && replacePipeline && layerPipeline && maskPipeline && layerPostPipeline &&
           layerReplacePipeline;
}

bool SSRmlUiVK::State::retirePipeline(VkPipeline& pipeline) noexcept
{
    // A pending request must not publish into this slot later (it was for the old format / count).
    vkPipelineCancelDestination(&pipeline);
    if (!pipeline)
        return true;
    for (auto& r : retiredPipelines)
        if (!r.pipeline)
        {
            r        = { pipeline, serial };
            pipeline = VK_NULL_HANDLE;
            return true;
        }
    return false; // every retirement slot waits for the GPU: keep it, try again next frame
}
void SSRmlUiVK::State::destroyRetiredPipelines(bool all) noexcept
{
    for (auto& r : retiredPipelines)
        if (r.pipeline && (all || r.use <= completed))
        {
            vkForgetPipeline(r.pipeline);
            vkDestroyPipeline(ctx.device(), r.pipeline, nullptr);
            r = {};
        }
}
void SSRmlUiVK::State::dropTargets() noexcept
{
    // Dropped targets retire through collect() once the GPU is past their last use; the new ones are
    // made at once (no frame without the UI layer while the window resizes).
    for (auto& id : layerTextures)
    {
        dropTexture(id);
        id = 0;
    }
    for (auto& id : maskTextures)
    {
        dropTexture(id);
        id = 0;
    }
    for (auto& id : scratch)
    {
        dropTexture(id);
        id = 0;
    }
    for (auto& id : backdrop)
    {
        dropTexture(id);
        id = 0;
    }
    dropTexture(base);
    base = 0;
    dropTexture(backdropHdr);
    backdropHdr  = 0;
    backdropPlan = {};
    extent       = {};
    samples      = 1;
}

bool SSRmlUiVK::State::ensureTargets(VkExtent2D targetExtent) noexcept
{
    // #703 the sample count (ssrmluimsaa.h): from the device, the size, the list's pixel ratio and the
    // memory it costs. A list without slanted or curved edges draws single-sampled and keeps the
    // targets as they are (no churn); a list that wants another count makes them again.
    const uint32_t want =
        listMsaa ? ssrmluimsaa::samples(targetExtent.width, targetExtent.height, pixelRatio, samplesSupported, heapBytes, sampleOverride)
                 : 1u;
    const uint32_t keep = want > 1 || !extent.width ? want : samples;
    if (extent.width && (extent.width != targetExtent.width || extent.height != targetExtent.height || keep != samples))
    {
        // The list's records name the mask targets' slots (resolved at its first record): only a list
        // not yet recorded may see them change. The host recaptures on every size / ratio change.
        if (lists[listSlot].use)
            return recordFail(__LINE__, "targets changed without a recapture");
        dropTargets();
    }
    extent  = targetExtent;
    samples = keep;
    world.targetExtent(extent.width, extent.height, samples);
    // A target made single-sampled because its companion did not fit (typically right after a resize
    // or monitor move, while the previous set still waits for the GPU) is made again with it once it
    // fits: else the list would stay single-sampled until the next size / ratio change. At most once
    // a second; the clip mask only for a list not yet recorded (its records name the mask's slot).
    if (samples > 1 && listMsaa)
    {
        const auto now = std::chrono::steady_clock::now();
        if (now >= upgradeAt)
        {
            const uint64_t bytes = uint64_t(extent.width) * extent.height * 4u * (1u + samples);
            bool           tried = false;
            auto           upgrade = [&](uint64_t& id, bool allowed)
            {
                const Texture* t = tex(id);
                if (!t || (t->msaa.image && t->samples == samples) || !allowed || bytes > world.budget() ||
                    world.bytes() > world.budget() - bytes)
                    return;
                dropTexture(id);
                id    = 0;
                tried = true;
            };
            upgrade(base, true);
            for (uint32_t i = 0; i < layerCount; ++i)
                upgrade(layerTextures[i], true);
            if (maskNeeded)
                upgrade(maskTextures[0], !lists[listSlot].use);
            if (tried)
                upgradeAt = now + std::chrono::seconds(1);
        }
    }
    // A layer target with its multisampled companion when anti-aliasing; refused (the budget), it is
    // made single-sampled and the frames draw as before (msaaTargets() is false).
    auto make = [&](uint64_t& id, uint32_t w, uint32_t h, uint32_t s)
    {
        if (id && !tex(id))
            id = 0; // retired meanwhile
        if (!id && s > 1)
            id = image(w, h, nullptr, s);
        if (!id)
            id = image(w, h);
    };
    for (uint32_t i = 0; i < layerCount; ++i)
        make(layerTextures[i], extent.width, extent.height, samples);
    if (maskNeeded)
    {
        // Slot 0's companion is the clip mask's multisampled scratch for both slots (a mask pass
        // resolves it into its slot); slot 1 needs none.
        make(maskTextures[0], extent.width, extent.height, samples);
        make(maskTextures[1], extent.width, extent.height, 1);
    }
    // The anti-aliased base layer: only for a list that draws anti-aliased.
    if (samples > 1 && listMsaa)
        make(base, extent.width, extent.height, samples);
    bool needPost = false;
    for (uint32_t i = 0; i < actionCount; ++i)
        if (actions[i].kind == Kind::Composite)
            needPost = true;
    if (needPost)
    {
        // The first scratch is full resolution, two blur ping-pong targets half.
        if (!scratch[0])
            scratch[0] = image(extent.width, extent.height);
        for (uint32_t i = 1; i < 3; ++i)
            if (!scratch[i])
                scratch[i] = image((extent.width + 1) / 2, (extent.height + 1) / 2);
    }
    // #703 the shared backdrop's textures follow the list's plan (none without a glass surface). A
    // refused image only leaves the glass unblurred (backdropReady stays false): retried next frame.
    const ssbackdrop::Plan wantBlur = backdropUsed ? ssbackdrop::plan(extent.width, extent.height, backdropSigma) : ssbackdrop::Plan{};
    if (!(wantBlur == backdropPlan))
    {
        for (auto& id : backdrop)
        {
            dropTexture(id);
            id = 0;
        }
        dropTexture(backdropHdr);
        backdropHdr  = 0;
        backdropPlan = wantBlur;
    }
    // #703 HDR: the half-size float image takes the 8-bit half's place (the encode pass makes the
    // quarter); SDR: none. Switching either way drops the other's (freed once its frames complete).
    const VkFormat hdrFormat = wantBlur.run() && hdrBackdrop ? hdrBackdropFormat() : VK_FORMAT_UNDEFINED;
    if (backdropHdr && (hdrFormat == VK_FORMAT_UNDEFINED || hdrFormat != backdropHdrFormat))
    {
        dropTexture(backdropHdr);
        backdropHdr = 0;
    }
    if (hdrFormat != VK_FORMAT_UNDEFINED && backdrop[0])
    {
        dropTexture(backdrop[0]);
        backdrop[0] = 0;
    }
    if (wantBlur.run())
    {
        if (hdrFormat != VK_FORMAT_UNDEFINED)
        {
            if (!backdropHdr)
            {
                // single-sampled (1): the format must not land in the sample count
                backdropHdr       = image(wantBlur.halfWidth, wantBlur.halfHeight, nullptr, 1, hdrFormat);
                backdropHdrFormat = hdrFormat;
            }
        }
        else if (wantBlur.factor == 4 && !backdrop[0])
            backdrop[0] = image(wantBlur.halfWidth, wantBlur.halfHeight);
        for (uint32_t i = 1; i < 3; ++i)
            if (!backdrop[i])
                backdrop[i] = image(wantBlur.width, wantBlur.height);
    }
    for (uint32_t i = 0; i < layerCount; ++i)
        if (!tex(layerTextures[i]))
            return recordFail(__LINE__, "layer target refused");
    if (maskNeeded && (!tex(maskTextures[0]) || !tex(maskTextures[1])))
        return recordFail(__LINE__, "mask target refused");
    if (needPost && (!tex(scratch[0]) || !tex(scratch[1]) || !tex(scratch[2])))
        return recordFail(__LINE__, "filter target refused");
    return true;
}

// Every target an anti-aliased frame writes has its multisampled companion at `samples`.
bool SSRmlUiVK::State::msaaTargets() noexcept
{
    auto has = [&](uint64_t id)
    {
        const Texture* t = tex(id);
        return t && t->msaa.image && t->samples == samples;
    };
    if (samples < 2 || !has(base))
        return false;
    for (uint32_t i = 0; i < layerCount; ++i)
        if (!has(layerTextures[i]))
            return false;
    return !maskNeeded || has(maskTextures[0]);
}

void SSRmlUiVK::State::timer(VkCommandBuffer cmd, const char* name) noexcept
{
    if (activeTimers && activeTimers->count < kActions * 4u)
    {
        if (!(activeTimers->count & 1u))
            activeTimers->names[activeTimers->count / 2] = name;
        vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, activeTimers->pool, activeTimers->count++);
    }
}
void SSRmlUiVK::State::refusal(const char* operation, uint64_t bytes) noexcept
{
    const auto now = std::chrono::steady_clock::now();
    if (now < refuseAt)
        return;
    refuseAt = now + std::chrono::seconds(5);
    VK_LOG("rmlui_refused operation=%s operation_bytes=%llu pool_live=%u pool_capacity=%llu image_live=%llu image_budget=%llu "
           "vk_soft_failures=%u last_use=%llu completed=%llu",
           operation, static_cast<unsigned long long>(bytes), poolLive, static_cast<unsigned long long>(kPoolBytes),
           static_cast<unsigned long long>(world.bytes()), static_cast<unsigned long long>(world.budget()),
           ctx.allocFailures(), static_cast<unsigned long long>(serial), static_cast<unsigned long long>(completed));
}
bool SSRmlUiVK::State::upload(VkCommandBuffer cmd) noexcept
{
    VK_UI_HITCH_SCOPE("vk_uiRmlUpload");
    bool any = false;
    for (auto& t : textures)
        if (t.upload)
        {
            if (!any)
            {
                timer(cmd, "rmlui_upload");
                vkBreadcrumb(cmd, "rmlui_upload");
                any = true;
            }
            barrier(cmd, t.image.image, t.layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            VkBufferImageCopy copies[Texture::kRegions]{};
            uint32_t          copyCount = 1;
            copies[0].imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            copies[0].imageExtent      = { t.image.extent.width, t.image.extent.height, 1 };
            if (t.persistent && t.regionCount && t.regionCount <= Texture::kRegions)
            {
                // Region uploads out of the full-size staging mirror (row length = image width).
                copyCount = t.regionCount;
                for (uint32_t i = 0; i < copyCount; ++i)
                {
                    const VkRect2D& r            = t.regions[i];
                    copies[i]                    = {};
                    copies[i].bufferOffset       = (VkDeviceSize(r.offset.y) * t.image.extent.width + VkDeviceSize(r.offset.x)) * 4;
                    copies[i].bufferRowLength    = t.image.extent.width;
                    copies[i].bufferImageHeight  = t.image.extent.height;
                    copies[i].imageSubresource   = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
                    copies[i].imageOffset        = { r.offset.x, r.offset.y, 0 };
                    copies[i].imageExtent        = { r.extent.width, r.extent.height, 1 };
                }
            }
            t.regionCount = 0;
            vkCmdCopyBufferToImage(cmd, t.staging.buffer, t.image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, copyCount, copies);
            barrier(cmd, t.image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            t.layout     = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            t.upload     = false;
            t.stagingUse = serial;
            t.use        = serial;
            world.pin(t.lease, serial);
        }
    if (any)
        timer(cmd);
    return true;
}
// #703 a layer target's multisampled companion into its single-sample image (the area only, else all):
// done before anything reads the target (sampling, blits), never more than once per write.
void SSRmlUiVK::State::resolve(VkCommandBuffer cmd, Texture& t, const VkRect2D* area) noexcept
{
    if (!t.msaa.image || !t.dirty)
        return;
    const VkRect2D r = area ? *area : VkRect2D{ { 0, 0 }, t.image.extent };
    t.dirty          = false;
    if (!r.extent.width || !r.extent.height)
        return;
    timer(cmd, "rmlui_resolve");
    vkBreadcrumb(cmd, "rmlui_resolve");
    barrier(cmd, t.msaa.image, t.msaaLayout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    t.msaaLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier(cmd, t.image.image, t.layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    t.layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    VkImageResolve region{};
    region.srcSubresource = region.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.srcOffset = region.dstOffset = { r.offset.x, r.offset.y, 0 };
    region.extent                       = { r.extent.width, r.extent.height, 1 };
    vkCmdResolveImage(cmd, t.msaa.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t.image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                      &region);
    t.use = serial;
    world.pin(t.lease, serial);
    timer(cmd);
}
void SSRmlUiVK::State::sample(VkCommandBuffer cmd, Texture& t) noexcept
{
    resolve(cmd, t);
    barrier(cmd, t.image.image, t.layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    t.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    t.use    = serial;
    world.pin(t.lease, serial);
}
void SSRmlUiVK::State::target(VkCommandBuffer cmd, Texture* t, const VkUISurfaceTarget& surface, bool clear, const VkRect2D* area) noexcept
{
    const VkExtent2D size = t ? t->image.extent : surface.extent;
    const bool       ms   = msFrame && t && t->msaa.image;
    if (t)
    {
        if (ms)
        {
            // An anti-aliased frame writes the companion; the single-sample image is stale until resolved.
            barrier(cmd, t->msaa.image, t->msaaLayout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            t->msaaLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            t->dirty      = true;
        }
        else
        {
            barrier(cmd, t->image.image, t->layout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            t->layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            t->dirty  = false; // a single-sample frame: the image is the truth, the companion is not resolved over it
        }
        t->use = serial;
        world.pin(t->lease, serial);
    }
    else
        barrier(cmd, surface.colorImage, surface.colorLayout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkRenderingAttachmentInfo attachment{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    attachment.imageView   = t ? (ms ? t->msaa.view : t->image.view) : surface.colorView;
    attachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachment.loadOp      = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
    attachment.storeOp     = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea           = area ? *area : VkRect2D{ { 0, 0 }, size };
    ri.layerCount           = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments    = &attachment;
    vkCmdBeginRendering(cmd, &ri);
    rendering     = true;
    restoreImage  = t ? VK_NULL_HANDLE : surface.colorImage;
    restoreLayout = surface.colorLayout;
    VkViewport vp{ 0, 0, float(size.width), float(size.height), 0, 1 };
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &ri.renderArea);
}
void SSRmlUiVK::State::endTarget(VkCommandBuffer cmd) noexcept
{
    if (!rendering)
        return;
    vkCmdEndRendering(cmd);
    rendering = false;
    if (restoreImage)
        barrier(cmd, restoreImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, restoreLayout);
    restoreImage = VK_NULL_HANDLE;
}
void SSRmlUiVK::State::post(VkCommandBuffer cmd, Texture& src, Texture* dst, const VkUISurfaceTarget& surface, VkDescriptorSet set,
                            uint32_t mode, bool blend, float opacity, const float* tint, float dx, float dy, float sigma, Texture* mask,
                            bool clipped, const char* name, int caller) noexcept
{
    if (&src == dst || (mask && mask == dst))
    {
        // This frame only: the retained list stays valid (a sticky capture failure would keep the
        // layer undrawn until the next recapture).
        recordBroken = true;
        recordFail(caller, "composite reads its own target");
        return;
    }
    if (!name)
        name = mode == 1 ? (dx != 0 ? "rmlui_blur_h" : "rmlui_blur_v") : mode == 2 ? "rmlui_shadow" : "rmlui_composite";
    // An anti-aliased source is read resolved (its own timed pass, before this one's).
    resolve(cmd, src);
    if (mask)
        resolve(cmd, *mask);
    timer(cmd, name);
    vkBreadcrumb(cmd, name);
    sample(cmd, src);
    if (mask)
        sample(cmd, *mask);
    target(cmd, dst, surface, false);
    if (clipped && mode != 1)
    {
        const VkExtent2D size   = dst ? dst->image.extent : surface.extent;
        const int32_t    x      = static_cast<int32_t>((std::clamp)(clip[0], 0.f, float(size.width)));
        const int32_t    y      = static_cast<int32_t>((std::clamp)(clip[1], 0.f, float(size.height)));
        const uint32_t   right  = static_cast<uint32_t>((std::clamp)(clip[2], float(x), float(size.width)));
        const uint32_t   bottom = static_cast<uint32_t>((std::clamp)(clip[3], float(y), float(size.height)));
        VkRect2D         sc{ { x, y }, { right - uint32_t(x), bottom - uint32_t(y) } };
        vkCmdSetScissor(cmd, 0, 1, &sc);
    }
    const bool ms = msFrame && dst && dst->msaa.image; // into an anti-aliased layer: its multisampled companion
    bindGraphicsPipeline(cmd, dst ? (ms ? (blend ? msPostPipeline : msReplacePipeline) : (blend ? layerPostPipeline : layerReplacePipeline))
                                  : (blend ? postPipeline : replacePipeline));
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &set, 0, nullptr);
    Push push;
    push.params[0] = dx;
    push.params[1] = dy;
    push.params[2] = sigma;
    push.params[3] = opacity;
    push.images[0] = src.lease.slot;
    push.images[1] = mask ? mask->lease.slot : 0;
    push.images[2] = mode;
    push.images[3] = blend ? 0u : 1u;
    push.display[0] = dst ? 0.f : surface.displayPaperWhiteNits;
    if (mask)
    {
        const bool cropped = mask->image.extent.width != surface.extent.width || mask->image.extent.height != surface.extent.height;
        push.viewport[0]   = cropped ? clip[0] : 0;
        push.viewport[1]   = cropped ? clip[1] : 0;
        push.viewport[2]   = 1.f / float(mask->image.extent.width);
        push.viewport[3]   = 1.f / float(mask->image.extent.height);
    }
    if (tint)
        std::copy_n(tint, 4, push.tint);
    vkCmdPushConstants(cmd, pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    endTarget(cmd);
    timer(cmd);
}
// #703 the frame's one blur of the world, before any UI draw (so glass blurs the world, not the UI
// under it): the world box-filtered down by the plan's factor (one or two linear blits), then the
// separable Gaussian there, the result in backdrop[1] ready to sample. Fixed work per frame,
// whatever the number of glass surfaces. False: no blur this frame (the glass draws nothing extra).
// #703 the HDR backdrop's float image: R11G11B10 (4 bytes, no sign or alpha: the world's nits need
// neither) where it can be blitted into and filtered, else RGBA16F (8 bytes; blit-able everywhere).
VkFormat SSRmlUiVK::State::hdrBackdropFormat() noexcept
{
    if (hdrFormatKnown)
        return hdrFormatChosen;
    hdrFormatKnown = true;
    const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_BLIT_DST_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
                                      VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    for (VkFormat f : { VK_FORMAT_B10G11R11_UFLOAT_PACK32, VK_FORMAT_R16G16B16A16_SFLOAT })
    {
        VkFormatProperties props{};
        vkGetPhysicalDeviceFormatProperties(ctx.physicalDevice(), f, &props);
        if ((props.optimalTilingFeatures & need) == need)
            return hdrFormatChosen = f;
    }
    return hdrFormatChosen = VK_FORMAT_UNDEFINED;
}
bool SSRmlUiVK::State::blurBackdrop(const VkUISurfaceTarget& surface, VkDescriptorSet set) noexcept
{
    Texture* down = tex(backdrop[0]);
    Texture* ping = tex(backdrop[1]);
    Texture* pong = tex(backdrop[2]);
    const ssbackdrop::Source source = ssbackdrop::source(uint32_t(surface.sceneFormat), surface.sceneWhiteNits);
    Texture* hdr = source == ssbackdrop::Source::Hdr ? tex(backdropHdr) : nullptr;
    if (!ping || !pong || source == ssbackdrop::Source::None || (source == ssbackdrop::Source::Hdr && !hdr) ||
        (source == ssbackdrop::Source::Display && backdropPlan.factor == 4 && !down))
        return false;
    if (!surface.sceneImage || !(surface.sceneUsage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) || !surface.sceneExtent.width ||
        !surface.sceneExtent.height)
        return false;
    VkFormatProperties props{};
    vkGetPhysicalDeviceFormatProperties(ctx.physicalDevice(), surface.sceneFormat, &props);
    if (!(props.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_SRC_BIT))
        return false;
    // A linear 2:1 blit is the 2x2 box; RGBA8 (the second step) always filters linearly.
    const VkFilter  filter = (props.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) ? VK_FILTER_LINEAR
                                                                                                                 : VK_FILTER_NEAREST;
    VkCommandBuffer cmd    = surface.cmd;
    auto blit = [&](VkImage source, VkExtent2D from, Texture& to, VkFilter f)
    {
        VkImageBlit region{};
        region.srcSubresource = region.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.srcOffsets[1]                          = { int32_t(from.width), int32_t(from.height), 1 };
        region.dstOffsets[1]                          = { int32_t(to.image.extent.width), int32_t(to.image.extent.height), 1 };
        barrier(cmd, to.image.image, to.layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        vkCmdBlitImage(cmd, source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to.image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region, f);
        to.layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        to.use    = serial;
        world.pin(to.lease, serial);
    };
    timer(cmd, "rmlui_backdrop_shared");
    vkBreadcrumb(cmd, "rmlui_backdrop_shared");
    if (hdr)
    {
        // #703 HDR: the world's nits box-filtered into the half-size float image, then encoded at paper
        // white (as the SDR swapchain shows the world: above white clips) into the 8-bit blur target at
        // the plan's size (a quarter plan samples the half's 2x2 boxes at their centres), then the same
        // blur as SDR. One more fullscreen pass at reduced size than SDR.
        barrier(cmd, surface.sceneImage, surface.sceneLayout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        blit(surface.sceneImage, surface.sceneExtent, *hdr, filter);
        barrier(cmd, surface.sceneImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, surface.sceneLayout);
        timer(cmd);
        post(cmd, *hdr, ping, surface, set, 5, false, 1, nullptr, 0, 0, ssbackdrop::hdrWhite(surface.sceneWhiteNits), nullptr, false,
             "rmlui_backdrop_hdr_encode");
    }
    else
    {
    Texture& first = backdropPlan.factor == 4 ? *down : *ping;
    barrier(cmd, surface.sceneImage, surface.sceneLayout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    blit(surface.sceneImage, surface.sceneExtent, first, filter);
    barrier(cmd, surface.sceneImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, surface.sceneLayout);
    if (backdropPlan.factor == 4)
    {
        barrier(cmd, down->image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        down->layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        blit(down->image.image, down->image.extent, *ping, VK_FILTER_LINEAR);
    }
    timer(cmd);
    }
    post(cmd, *ping, pong, surface, set, 1, false, 1, nullptr, 1.f / float(ping->image.extent.width), 0, backdropPlan.sigma, nullptr, true,
         "rmlui_backdrop_blur_h");
    post(cmd, *pong, ping, surface, set, 1, false, 1, nullptr, 0, 1.f / float(pong->image.extent.height), backdropPlan.sigma, nullptr, true,
         "rmlui_backdrop_blur_v");
    sample(cmd, *ping); // read by every glass surface of the frame's segments
    return !failed;
}

SSRmlUiVK::SSRmlUiVK(std::unique_ptr<State> state) noexcept : m(std::move(state))
{
}
SSRmlUiVK::~SSRmlUiVK() = default;
std::unique_ptr<SSRmlUiVK> SSRmlUiVK::create(VkDeviceContext& ctx, VkUITextureHost& world) noexcept
{
    gCreateFailure = nullptr;
    try
    {
        auto state = std::unique_ptr<State>(new (std::nothrow) State(ctx, world));
        if (!state || !state->init())
        {
            if (!gCreateFailure)
                gCreateFailure = "out of memory";
            return {};
        }
        auto out = std::unique_ptr<SSRmlUiVK>(new (std::nothrow) SSRmlUiVK(std::move(state)));
        if (!out)
            gCreateFailure = "out of memory";
        return out;
    }
    catch (const std::bad_alloc&)
    {
        gCreateFailure = "out of memory";
        return {};
    }
}
const char* SSRmlUiVK::createFailure() noexcept
{
    return gCreateFailure;
}
uint64_t SSRmlUiVK::lastSerial() const noexcept
{ return m ? m->serial : 0; }
int SSRmlUiVK::failureLine() const noexcept { return m ? m->failLine : 0; }
bool SSRmlUiVK::allocationFailed() const noexcept
{ return m && m->cpuAllocationFailure; }
SSRmlUiVK::MemoryState SSRmlUiVK::memoryState() const noexcept
{
    MemoryState result;
    if (!m)
        return result;
    result.buffers = m->pool.size + m->gradientBuffer.size;
    for (const auto& list : m->lists)
        result.buffers += list.data.size;
    result.images       = m->world.bytes();
    result.imageBudget  = m->world.budget();
    result.lastUse      = m->serial;
    result.completed    = m->completed;
    result.softFailures = m->ctx.allocFailures();
    return result;
}
bool SSRmlUiVK::releaseGPUState(uint64_t completedSerial) noexcept
{
    if (!m)
        return true;
    collect(completedSerial);
    if (m->serial > m->completed)
        return false;
    m.reset();
    return true;
}
void SSRmlUiVK::collect(uint64_t completedSerial) noexcept
{
    if (!m)
        return;
    m->completed = (std::max)(m->completed, completedSerial);
    for (auto& t : m->timers)
        if (t.pool && t.count && t.use <= m->completed)
        {
            std::array<uint64_t, kActions * 4> values{};
            if (vkGetQueryPoolResults(m->ctx.device(), t.pool, 0, t.count, t.count * sizeof(uint64_t), values.data(), sizeof(uint64_t),
                                      VK_QUERY_RESULT_64_BIT) == VK_SUCCESS)
            {
                for (uint32_t i = 0; i + 1 < t.count; i += 2)
                    if (t.names[i / 2])
                        for (auto& timing : m->timings)
                            if (!timing.name || std::strcmp(timing.name, t.names[i / 2]) == 0)
                            {
                                const double ms = double((values[i + 1] - values[i]) & m->timestampMask) * m->timestampMs;
                                timing.name     = t.names[i / 2];
                                timing.sum += ms;
                                timing.peak = (std::max)(timing.peak, ms);
                                ++timing.count;
                                break;
                            }
            }
            t.count = 0;
        }
    const auto now = std::chrono::steady_clock::now();
    if (std::chrono::duration<double>(now - m->reportAt).count() >= 5)
    {
        for (auto& timing : m->timings)
            if (timing.count)
            {
                VK_LOG("%s avg=%.3f worst=%.3f ms samples=%u", timing.name, timing.sum / timing.count, timing.peak, timing.count);
                timing.sum = timing.peak = 0;
                timing.count             = 0;
            }
        VK_LOG("rmlui_memory geometry=%u/%u (peak %u) pool_live=%u pool_peak=%u pool_high_water=%u pool_capacity=%llu images=%llu/%llu draws=%u actions=%u",
               m->geometryLive, kGeometry, m->geometryPeak, m->poolLive, m->poolPeak, m->poolHead, static_cast<unsigned long long>(kPoolBytes),
               static_cast<unsigned long long>(m->world.bytes()), static_cast<unsigned long long>(m->world.budget()),
               m->drawCount, m->actionCount);
        m->reportAt = now;
    }
    for (uint32_t i = 0; i < m->geometry.size(); ++i)
    {
        auto& g = m->geometry[i];
        if (g.generation && !g.live && !g.retained && g.use <= m->completed)
        {
            m->freeRange(g.offset, g.bytes);
            g = {};
            --m->geometryLive;
            m->geometryHint = (std::min)(m->geometryHint, i);
        }
    }
    for (auto& s : m->shaders)
        if (!s.live && !s.retained && s.use <= m->completed)
            s = {};
    for (auto& t : m->textures)
        if (t.generation)
        {
            if (t.staging.buffer && !t.persistent && !t.upload && t.stagingUse <= m->completed)
                m->ctx.destroyBuffer(t.staging);
            if (!t.live && !t.retained && t.use <= m->completed && m->world.release(t.lease, m->completed))
            {
                if (t.staging.buffer)
                    m->ctx.destroyBuffer(t.staging);
                if (!t.external)
                    m->ctx.destroyImage(t.image);
                if (t.msaa.image)
                    m->ctx.destroyImage(t.msaa);
                t = {};
                ++m->revision;
            }
        }
}
void SSRmlUiVK::hide() noexcept
{
    if (!m)
        return;
    m->visible     = false;
    m->capturing   = false;
    m->actionCount = m->drawCount = 0;
    for (auto& g : m->geometry)
    {
        g.live     = false;
        g.retained = false;
        g.use      = m->serial;
    }
    m->retainedGeomCount = 0;
    for (auto& t : m->textures)
    {
        t.live     = false;
        t.retained = false;
        t.use      = m->serial;
    }
    for (auto& s : m->shaders)
    {
        s.live     = false;
        s.retained = false;
        s.use      = m->serial;
    }
    m->shaderSlots.clear();
}
bool SSRmlUiVK::begin() noexcept
try
{
    VK_UI_HITCH_SCOPE("vk_uiRmlBegin");
    m->capturing  = false;
    m->cpuCalls = {};
    uint32_t slot = 0;
    while (slot < m->lists.size() && m->lists[slot].use > m->completed)
        ++slot;
    if (slot == m->lists.size())
        return false;
    auto& list = m->lists[slot];
    if (!list.data.buffer)
    {
        VkMemScope                      category(VKMEM_UI);
        VkDeviceContext::SoftAllocScope soft(&m->ctx);
        list.data = m->ctx.createBuffer(kDraws * (sizeof(DrawRecord) + sizeof(VkDrawIndexedIndirectCommand)),
                                        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                            VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
                                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
        if (!list.data.buffer || !list.data.mapped)
            return false;
    }
    m->listSlot  = slot;
    m->drawCount = m->actionCount = 0;
    list.use                      = 0;
    // The current CPU display list owns its resources independently of RmlUi's
    // handles. A temporary released immediately after RenderGeometry must still
    // survive its first submission and every unchanged replay.
    // Only reset geometries actually retained by the previous display list instead of
    // scanning all kGeometry (32768) slots on every UI update.
    for (uint32_t i = 0; i < m->retainedGeomCount; ++i)
    {
        auto& g = m->geometry[m->retainedGeom[i]];
        if (g.retained)
        {
            g.retained = false;
            g.use      = (std::max)(g.use, m->serial);
        }
    }
    m->retainedGeomCount = 0;
    for (auto& t : m->textures)
        if (t.retained)
        {
            t.retained = false;
            t.use      = (std::max)(t.use, m->serial);
        }
    for (auto& s : m->shaders)
        if (s.retained)
        {
            s.retained = false;
            s.use      = (std::max)(s.use, m->serial);
        }
    m->layer = m->layerCount = m->layerDepth = 0;
    m->virtualLayers                         = 0;
    m->backdropSigma                         = 0;
    m->backdropUsed                          = false;
    m->pendingMask[0].live = m->pendingMask[1].live = false;
    m->maskEnabled                           = false;
    m->maskNeeded                            = false;
    m->maskSlot                              = 0;
    m->scissor                               = false;
    m->clip[0] = m->clip[1] = 0;
    m->clip[2] = m->clip[3] = 1e8f;
    identity(m->transform);
    m->activeGradient = 0;
    m->failed         = false;
    m->failLine       = 0;
    m->failReason     = nullptr; // (a failed seal names its own, never the last record's)
    m->segmentCount   = 1;
    m->segmentStart[0] = 0;
    m->segmentBreak   = false;
    m->capturing      = true;
    m->visible        = false;
    for (auto& f : m->filters)
        if (!f.live)
            f = {};
    return true;
}
catch (const std::bad_alloc&)
{
    m->cpuAllocationFailure = true;
    return false;
}
bool SSRmlUiVK::end() noexcept
{
    VK_UI_HITCH_SCOPE("vk_uiRmlSeal");
    if (!m->capturing)
        return false;
    m->capturing = false;
    if (m->failed || m->layerDepth)
    {
        m->drawCount = m->actionCount = 0;
        return false;
    }
    uint32_t passBudget = 1; // texture upload batch
    if (m->backdropUsed)
        passBudget += 4; // the shared blur: two blits, two blur passes
    bool maskRead = false;
    for (uint32_t i = 0; i < m->actionCount; ++i)
    {
        m->actionSamples[i] = { 0, 0 };
        m->actionMasks[i]  = 0;
        const auto& action = m->actions[i];
        if (action.kind == State::Kind::Draw || action.kind == State::Kind::Mask)
            for (uint32_t j = action.first; j < action.first + action.count; ++j)
            {
                const auto& record = m->records[j];
                if (auto* geometry = m->geom(record.reserved))
                {
                    if (!geometry->retained)
                    {
                        geometry->retained = true;
                        if (m->retainedGeomCount < kDraws)
                            m->retainedGeom[m->retainedGeomCount++] = uint16_t(geometry - m->geometry.data());
                    }
                }
                if (record.textures[2])
                    m->shaders[record.textures[2] - 1].retained = true;
                auto* texture = m->tex(m->drawTextures[j]);
                if (!texture)
                {
                    // released after its draw was captured: the draw reads white for this frame
                    m->refusal("stale_texture_seal", 0);
                    m->drawTextures[j] = m->white;
                    texture            = m->tex(m->white);
                    if (!texture)
                    {
                        m->fail(__LINE__);
                        return false;
                    }
                }
                const uint32_t texSlot = handleSlot(m->drawTextures[j]);
                m->actionSamples[i][texSlot >> 6] |= 1ull << (texSlot & 63u);
                texture->retained = true;
                const uint32_t mask = record.textures[3] & 3u;
                if (mask)
                    m->actionMasks[i] |= uint8_t(1u << (mask - 1));
            }
        passBudget += m->actions[i].kind == State::Kind::Composite ? 2u + 6u * m->actions[i].filterCount : 1u;
        if (action.kind == State::Kind::Mask || m->actionMasks[i] ||
            ((action.kind == State::Kind::Composite || action.kind == State::Kind::Backdrop) && action.texture))
            maskRead = true;
        if (m->actions[i].kind == State::Kind::Composite)
            for (uint32_t j = 0; j < m->actions[i].filterCount; ++j)
            {
                const auto* f = m->filter(m->actions[i].filters[j]);
                if (!f)
                {
                    m->fail(__LINE__);
                    return false;
                }
                m->listFilters[i][j] = *f;
                if (auto* texture = m->tex(f->texture))
                    texture->retained = true;
            }
        if (action.kind == State::Kind::Save)
            if (auto* texture = m->tex(action.texture))
                texture->retained = true;
    }
    // #703 anti-aliasing: does the list have an edge that is not axis-aligned (a curved / slanted mesh
    // or a transformed draw)? Where can each segment's base-layer writes and each clip mask land? The
    // areas are framebuffer pixels {left, top, right, bottom}, rounded out later; empty: right < left.
    {
        static const float kIdentity[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
        auto finiteRect = [](const float* r)
        {
            return ssrmluimsaa::finite(r[0]) && ssrmluimsaa::finite(r[1]) && ssrmluimsaa::finite(r[2]) && ssrmluimsaa::finite(r[3]);
        };
        // A draw record's pixels: its mesh's box at its translation (one pixel of margin), else
        // everything, inside its scissor.
        auto drawArea = [&](uint32_t j, float* out)
        {
            const DrawRecord& r = m->records[j];
            const auto*       g = m->geom(r.reserved);
            const bool plain    = std::memcmp(r.transform, kIdentity, sizeof(kIdentity)) == 0;
            if (g && plain && finiteRect(g->bounds) && g->bounds[0] <= g->bounds[2] && g->bounds[1] <= g->bounds[3])
            {
                out[0] = g->bounds[0] + r.translation[0] - 1.f;
                out[1] = g->bounds[1] + r.translation[1] - 1.f;
                out[2] = g->bounds[2] + r.translation[0] + 1.f;
                out[3] = g->bounds[3] + r.translation[1] + 1.f;
            }
            else
            {
                out[0] = out[1] = -1e8f;
                out[2] = out[3] = 1e8f;
            }
            out[0] = (std::max)(out[0], r.clip[0]);
            out[1] = (std::max)(out[1], r.clip[1]);
            out[2] = (std::min)(out[2], r.clip[2]);
            out[3] = (std::min)(out[3], r.clip[3]);
            if (!finiteRect(out))
            {
                out[0] = out[1] = 0.f;
                out[2] = out[3] = 1e8f;
            }
            return g && g->flat && plain;
        };
        auto grow = [](float* into, const float* r)
        {
            if (r[2] <= r[0] || r[3] <= r[1])
                return;
            into[0] = (std::min)(into[0], r[0]);
            into[1] = (std::min)(into[1], r[1]);
            into[2] = (std::max)(into[2], r[2]);
            into[3] = (std::max)(into[3], r[3]);
        };
        m->listMsaa = false;
        for (auto& area : m->segmentBase)
        {
            area[0] = area[1] = 1e8f;
            area[2] = area[3] = -1e8f;
        }
        uint32_t layerNow = 0, segment = 0, reads = 0;
        for (uint32_t i = 0; i < m->actionCount; ++i)
        {
            while (segment + 1 < m->segmentCount && m->segmentStart[segment + 1] <= i)
                ++segment;
            auto& a = m->actions[i];
            float area[4];
            switch (a.kind)
            {
                case State::Kind::Push:
                case State::Kind::Pop:
                    layerNow = a.destination;
                    break;
                case State::Kind::Draw:
                    for (uint32_t j = a.first; j < a.first + a.count; ++j)
                    {
                        if (!drawArea(j, area))
                            m->listMsaa = true;
                        if (!layerNow)
                            grow(m->segmentBase[segment], area);
                    }
                    break;
                case State::Kind::Mask:
                    if (!drawArea(a.first, a.area))
                        m->listMsaa = true;
                    break;
                case State::Kind::Composite:
                case State::Kind::Backdrop:
                    if (a.kind == State::Kind::Composite)
                        ++reads;
                    if (!a.destination)
                        grow(m->segmentBase[segment], a.clip);
                    break;
                case State::Kind::Save:
                    ++reads;
                    break;
            }
        }
        // Anti-aliased: per segment the base layer's clear, resolve and composite, and per read of a
        // layer its resolve (and, reading layer 0, the base layer's composite and clear before it).
        if (m->listMsaa)
            passBudget += 3u * m->segmentCount + 3u * reads;
        m->pixelRatio = m->capturePixelRatio;
    }
    if (passBudget > kActions * 2u)
    {
        m->fail(__LINE__);
        return false;
    }
    // The two full-target mask images only when a mask is drawn or read (a glass surface drawn as
    // its own shape leaves its clip mask undrawn).
    m->maskNeeded = maskRead;
    auto* data = static_cast<Rml::byte*>(m->lists[m->listSlot].data.mapped);
    std::memcpy(data, m->records.data(), m->drawCount * sizeof(DrawRecord));
    std::memcpy(data + kDraws * sizeof(DrawRecord), m->draws.data(), m->drawCount * sizeof(VkDrawIndexedIndirectCommand));
    if (LLVKHitch::state().ui_detail)
    {
        LLVKHitch::count("vk_uiRmlCaptures");
        LLVKHitch::count("vk_uiRmlCompileCalls", m->cpuCalls.compile);
        LLVKHitch::count("vk_uiRmlPoolBytes", m->cpuCalls.poolBytes);
        LLVKHitch::count("vk_uiRmlGeometryCalls", m->cpuCalls.geometry);
        LLVKHitch::count("vk_uiRmlScissorCalls", m->cpuCalls.scissor);
        LLVKHitch::count("vk_uiRmlMaskCalls", m->cpuCalls.masks);
    }
    m->visible = m->drawCount != 0;
    return true;
}

Rml::CompiledGeometryHandle SSRmlUiVK::CompileGeometry(Rml::Span<const Rml::Vertex> vertices, Rml::Span<const int> indices)
{
    ++m->cpuCalls.compile;
    static_assert(sizeof(Rml::Vertex) == 20 && sizeof(int) == 4);
    if (vertices.empty() || indices.empty() || m->generation == UINT32_MAX || vertices.size() > kPoolBytes / 20 ||
        indices.size() > kPoolBytes / 4)
        return 0;
    for (const int index : indices)
        if (index < 0 || size_t(index) >= vertices.size())
            return 0;
    // first free slot at or after the hint (every slot below it is taken)
    uint32_t slot = m->geometryHint;
    while (slot < m->geometry.size() && m->geometry[slot].generation)
        ++slot;
    if (slot == m->geometry.size())
    {
        m->refusal("geometry_slots", uint64_t(vertices.size()) * 20u + uint64_t(indices.size()) * 4u);
        return 0;
    }
    const uint32_t vertexBytes = static_cast<uint32_t>(vertices.size() * 20);
    const uint32_t indexStart  = (vertexBytes + 3u) & ~3u;
    const uint32_t bytes       = (indexStart + static_cast<uint32_t>(indices.size() * 4) + 15u) & ~15u;
    const uint32_t offset      = m->allocate(bytes);
    if (offset == UINT32_MAX)
        return 0;
    m->geometryHint = slot + 1;
    m->cpuCalls.poolBytes += vertexBytes + static_cast<uint32_t>(indices.size() * 4);
    auto* data = static_cast<Rml::byte*>(m->pool.mapped) + offset;
    std::memcpy(data, vertices.data(), vertexBytes);
    std::memcpy(data + indexStart, indices.data(), indices.size() * 4);
    auto& g       = m->geometry[slot];
    g.generation  = ++m->generation;
    g.offset      = offset;
    g.bytes       = bytes;
    g.indexOffset = offset + indexStart;
    g.count       = static_cast<uint32_t>(indices.size());
    g.live        = true;
    m->geometryLive++;
    m->geometryPeak = (std::max)(m->geometryPeak, m->geometryLive);
    // #703 the mesh's bounding box (the anti-aliased passes' areas) and whether it is only axis-aligned
    // rectangles (ssrmluimsaa.h: it then looks the same single-sampled). Read from the vertex bytes:
    // x, y are the first two floats of each 20-byte Rml::Vertex.
    const auto* bytesIn = reinterpret_cast<const unsigned char*>(vertices.data());
    g.bounds[0] = g.bounds[1] = std::numeric_limits<float>::max();
    g.bounds[2] = g.bounds[3] = std::numeric_limits<float>::lowest();
    for (size_t i = 0; i < vertices.size(); ++i)
    {
        float xy[2];
        std::memcpy(xy, bytesIn + i * 20u, sizeof(xy));
        g.bounds[0] = (std::min)(g.bounds[0], xy[0]);
        g.bounds[1] = (std::min)(g.bounds[1], xy[1]);
        g.bounds[2] = (std::max)(g.bounds[2], xy[0]);
        g.bounds[3] = (std::max)(g.bounds[3], xy[1]);
    }
    g.flat = ssrmluimsaa::flatQuads(bytesIn, 20u, static_cast<uint32_t>(vertices.size()), indices.data(),
                                    static_cast<uint32_t>(indices.size()));
    return handle(slot, g.generation);
}
void SSRmlUiVK::ReleaseGeometry(Rml::CompiledGeometryHandle value)
{
    if (auto* g = m->geom(value))
    {
        g->live = false;
        g->use  = m->serial;
    }
}
void SSRmlUiVK::RenderGeometry(Rml::CompiledGeometryHandle value, Rml::Vector2f translation, Rml::TextureHandle texture)
{
    ++m->cpuCalls.geometry;
    auto* g = m->geom(value);
    if (!m->capturing || !g || !g->live || m->drawCount == kDraws)
    {
        m->fail(__LINE__);
        return;
    }
    if (!texture)
        texture = m->white;
    auto* t = m->tex(texture);
    if (!t || !t->live)
    {
        // A texture released while an element still draws with it (a picture swapped under a
        // decorator): this one draw is skipped. Failing the capture tore the whole interface down
        // and restarted it five seconds later (#1669: typing in People's filter).
        m->refusal("stale_texture", 0);
        return;
    }
    if (m->maskEnabled)
        m->readMask(m->maskSlot); // a glass surface's clip mask is drawn after all (before this draw)
    State::Action* a = nullptr;
    if (m->actionCount && m->actions[m->actionCount - 1].kind == State::Kind::Draw && !m->segmentBreak)
        a = &m->actions[m->actionCount - 1];
    else
        a = m->action(State::Kind::Draw);
    if (!a)
        return;
    m->segmentBreak = false;
    if (!a->count)
        a->first = m->drawCount;
    ++a->count;
    const uint32_t index = m->drawCount++;
    auto&          r     = m->records[index];
    r                    = {};
    std::copy_n(m->transform, 16, r.transform);
    r.translation[0] = translation.x;
    r.translation[1] = translation.y;
    if (m->scissor)
        std::copy_n(m->clip, 4, r.clip);
    else
    {
        r.clip[2] = r.clip[3] = 1e8f;
    }
    m->drawTextures[index] = texture;
    r.textures[0]   = t->lease.slot;
    r.textures[2]   = m->activeGradient;
    r.textures[3]   = (m->maskEnabled ? m->maskSlot + 1u : 0u) | (t->flipY ? 0x400u : 0u); // mask resolved at replay
    r.vertices      = m->pool.address + g->offset;
    r.reserved      = value; // CPU replay pins the geometry using this generational id
    m->draws[index] = { g->count, 1, g->indexOffset / 4, 0, index };
}
Rml::TextureHandle SSRmlUiVK::GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i size)
{
    if (size.x <= 0 || size.y <= 0 || uint64_t(size.x) * uint64_t(size.y) * 4 != source.size())
        return 0;
    return m->image(static_cast<uint32_t>(size.x), static_cast<uint32_t>(size.y), source.data());
}
Rml::TextureHandle SSRmlUiVK::externalTexture(VkImage image, VkImageView view, uint32_t width, uint32_t height, bool flipY) noexcept
{
    // A viewer-owned image in SHADER_READ_ONLY_OPTIMAL, sampled in place. Its last use is
    // lastSerial(); the owner keeps it alive past that (the caller validates it every frame
    // and releases this handle before the image can go).
    if (!image || !view || !width || !height || m->generation == UINT32_MAX)
        return 0;
    uint32_t index = 0;
    while (index < m->textures.size() && m->textures[index].generation)
        ++index;
    if (index == m->textures.size())
    {
        m->refusal("image_slots", 0);
        return 0;
    }
    State::Texture t;
    t.lease = m->world.reserve(view, m->sampler, uint64_t(width) * height * 4);
    if (!t.lease.generation)
        return 0;
    t.image.image  = image;
    t.image.view   = view;
    t.image.extent = { width, height };
    t.image.format = VK_FORMAT_R8G8B8A8_UNORM;
    t.layout       = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    t.external     = true;
    t.flipY        = flipY;
    t.generation   = ++m->generation;
    t.live         = true;
    m->textures[index] = t;
    ++m->revision;
    return handle(index, t.generation);
}
void SSRmlUiVK::setNamedTextureSource(NamedTextureSource source) noexcept
{
    m->namedTexture = std::move(source);
}
// (here, outside the recorder fixture's ranges: scripts/check/ui_record_fixture.py)
const uint8_t* SSRmlUiVK::atlasPixels(Rml::TextureHandle id, uint32_t& width, uint32_t& height) noexcept
{
    auto* t = m->tex(id);
    if (!t || !t->live || !t->persistent || !t->staging.mapped)
        return nullptr;
    width  = t->image.extent.width;
    height = t->image.extent.height;
    return static_cast<const uint8_t*>(t->staging.mapped);
}
Rml::TextureHandle SSRmlUiVK::createAtlas(uint32_t width, uint32_t height) noexcept
{
    const uint64_t id = m->image(width, height);
    auto*          t  = m->tex(id);
    if (!t)
        return 0;
    {
        VkMemScope                      category(VKMEM_UI);
        VkDeviceContext::SoftAllocScope soft(&m->ctx);
        t->staging = m->ctx.createBuffer(uint64_t(width) * height * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
    if (!t->staging.buffer || !t->staging.mapped)
    {
        // Not usable without its CPU mirror: let collect() retire the image.
        if (t->staging.buffer)
            m->ctx.destroyBuffer(t->staging);
        t->live = false;
        return 0;
    }
    std::memset(t->staging.mapped, 0, uint64_t(width) * height * 4);
    t->persistent  = true;
    t->upload      = true;
    t->regionCount = 0; // first upload: everything (clears the image)
    return id;
}
bool SSRmlUiVK::updateTexture(Rml::TextureHandle id, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint8_t* rgba,
                              uint32_t strideBytes) noexcept
{
    auto* t = m->tex(id);
    if (!t || !t->live || !t->persistent || !t->staging.mapped || !w || !h || x + w > t->image.extent.width ||
        y + h > t->image.extent.height)
        return false;
    // Append-only regions: a pending copy never reads bytes written here, so no wait.
    auto* base = static_cast<uint8_t*>(t->staging.mapped);
    for (uint32_t row = 0; row < h; ++row)
        std::memcpy(base + (size_t(y + row) * t->image.extent.width + x) * 4, rgba + size_t(row) * strideBytes, size_t(w) * 4);
    const VkRect2D region{ { int32_t(x), int32_t(y) }, { w, h } };
    if (!t->upload)
    {
        t->upload      = true;
        t->regionCount = 1;
        t->regions[0]  = region;
    }
    else if (t->regionCount == 0 || t->regionCount > State::Texture::kRegions)
    {
        // a full upload is already pending
    }
    else if (t->regionCount < State::Texture::kRegions)
        t->regions[t->regionCount++] = region;
    else
        t->regionCount = State::Texture::kRegions + 1; // too many regions: one full upload
    return true;
}
Rml::TextureHandle SSRmlUiVK::LoadTexture(Rml::Vector2i& size, const Rml::String& source)
{
    if (source.compare(0, 5, "llui:") == 0 || source.compare(0, 6, "llext:") == 0)
    {
        // Named textures supplied by the viewer (the skin image atlas): created blank, filled
        // through updateTexture by their owner.
        if (!m->namedTexture)
            return 0;
        try
        {
            return m->namedTexture(*this, size, source);
        }
        catch (const std::bad_alloc&)
        {
            return 0;
        }
    }
    if (source != "rmlui:checker")
    {
        auto* files = Rml::GetFileInterface();
        if (!files)
            return 0;
        const auto file = files->Open(source);
        if (!file)
            return 0;
        struct CloseFile
        {
            Rml::FileInterface* files;
            Rml::FileHandle     file;
            ~CloseFile() { files->Close(file); }
        } close{ files, file };
        try
        {
            const size_t length = files->Length(file);
            if (!length || length > (16ull << 20))
                return 0;
            std::vector<Rml::byte> encoded(length);
            if (files->Read(encoded.data(), length, file) != length)
                return 0;
            png_image decoded{};
            decoded.version = PNG_IMAGE_VERSION;
            if (!png_image_begin_read_from_memory(&decoded, encoded.data(), encoded.size()))
                return 0;
            struct FreePNG
            {
                png_image* image;
                ~FreePNG() { png_image_free(image); }
            } freePNG{ &decoded };
            if (!decoded.width || !decoded.height || decoded.width > 8192 || decoded.height > 8192 ||
                uint64_t(decoded.width) * decoded.height * 4 > (64ull << 20))
                return 0;
            decoded.format = PNG_FORMAT_RGBA;
            std::vector<Rml::byte> pixels(size_t(decoded.width) * decoded.height * 4);
            if (!png_image_finish_read(&decoded, nullptr, pixels.data(), 0, nullptr))
                return 0;
            for (size_t i = 0; i < pixels.size(); i += 4)
                for (uint32_t j = 0; j < 3; ++j)
                    pixels[i + j] = Rml::byte((uint32_t(pixels[i + j]) * pixels[i + 3] + 127) / 255);
            const auto texture = m->image(decoded.width, decoded.height, pixels.data());
            if (texture)
                size = { int(decoded.width), int(decoded.height) };
            return texture;
        }
        catch (const std::bad_alloc&)
        {
            return 0;
        }
    }
    // Deterministic proof asset, using the same upload path as PNGs and glyphs.
    std::array<Rml::byte, 16 * 16 * 4> pixels{};
    for (uint32_t y = 0; y < 16; ++y)
        for (uint32_t x = 0; x < 16; ++x)
        {
            const size_t i = (y * 16 + x) * 4;
            pixels[i]      = ((x / 4 + y / 4) & 1u) ? 50 : 210;
            pixels[i + 1]  = 150;
            pixels[i + 2]  = 220;
            pixels[i + 3]  = 255;
        }
    size = { 16, 16 };
    return m->image(16, 16, pixels.data());
}
void SSRmlUiVK::ReleaseTexture(Rml::TextureHandle value)
{ m->dropTexture(value); }
void SSRmlUiVK::EnableScissorRegion(bool enabled)
{ ++m->cpuCalls.scissor; m->scissor = enabled; }
void SSRmlUiVK::SetScissorRegion(Rml::Rectanglei region)
{
    ++m->cpuCalls.scissor;
    m->clip[0] = float(region.Left());
    m->clip[1] = float(region.Top());
    m->clip[2] = float(region.Right());
    m->clip[3] = float(region.Bottom());
}
void SSRmlUiVK::SetTransform(const Rml::Matrix4f* matrix)
{
    if (matrix)
        std::memcpy(m->transform, matrix->data(), 64);
    else
        identity(m->transform);
}

void SSRmlUiVK::EnableClipMask(bool enabled)
{
    m->maskEnabled = enabled;
    m->maskNeeded |= enabled;
}
void SSRmlUiVK::RenderToClipMask(Rml::ClipMaskOperation operation, Rml::CompiledGeometryHandle value, Rml::Vector2f translation)
{
    ++m->cpuCalls.masks;
    if (operation == Rml::ClipMaskOperation::Intersect)
        m->readMask(m->maskSlot); // the intersection reads the current mask: it goes in first
    auto* a = m->action(State::Kind::Mask);
    if (!a)
        return;
    const uint32_t actionIndex = m->actionCount - 1, first = m->drawCount;
    const bool     enabled = m->maskEnabled;
    m->maskEnabled         = operation == Rml::ClipMaskOperation::Intersect;
    // #1669 a clip mask is never scissored. RmlUi keeps a mask while the next elements' mask list is the same,
    // whatever their scissor (RenderManager::SetClipMask), so a mask cut to the scissor of the element that
    // re-applied it hid everything later under it: Photo Studio's window mask, re-applied after a rounded
    // button's text inside one pane's scroll box, blanked every header, combo and label outside that box
    // until the next button re-applied it again.
    const bool scissored = m->scissor;
    m->scissor           = false;
    RenderGeometry(value, translation, 0);
    m->scissor     = scissored;
    m->maskEnabled = enabled;
    if (m->failed || m->drawCount != first + 1)
        return;
    --m->actionCount; // replace the generated Draw action by our Mask action
    a              = &m->actions[actionIndex];
    a->first       = first;
    a->count       = 1;
    a->mask        = operation;
    m->maskSlot    = 1u - m->maskSlot;
    a->destination = m->maskSlot;
    m->pendingMask[m->maskSlot].live = false; // overwritten: a pending mask there is never needed
    m->records[first].textures[3] |= 0x100u;
    if (operation == Rml::ClipMaskOperation::SetInverse)
        m->records[first].textures[3] |= 0x200u;
    m->maskNeeded = true;
}
Rml::LayerHandle SSRmlUiVK::PushLayer()
{
    if (m->layerDepth == kLayers)
    {
        m->fail(__LINE__);
        return 0;
    }
    auto* a = m->action(State::Kind::Push);
    if (!a)
        return 0;
    m->layerStack[m->layerDepth] = m->layer;
    m->layer                     = ++m->layerDepth;
    m->layerCountAtPush          = m->layerCount;
    m->layerCount                = (std::max)(m->layerCount, m->layerDepth);
    a->destination               = m->layer;
    return m->layer;
}
void SSRmlUiVK::PopLayer()
{
    if (!m->layerDepth)
    {
        m->fail(__LINE__);
        return;
    }
    if ((m->virtualLayers >> m->layer) & 1u)
    {
        // A backdrop's virtual layer: its Push never entered the list, so neither does its Pop
        // (an action there would split the UI batch around every glass surface).
        m->virtualLayers &= ~(1u << m->layer);
        m->layer = m->layerStack[--m->layerDepth];
        return;
    }
    auto* a = m->action(State::Kind::Pop);
    if (!a)
        return;
    m->layer       = m->layerStack[--m->layerDepth];
    a->destination = m->layer;
}
// #703 RmlUi's backdrop-filter: blur() (ElementEffects, Enter stage) without its temporary layer,
// copies or per-element blur: the first composite (under -> the layer just pushed, { blur })
// removes that Push and makes the layer virtual; the second (virtual -> under) samples the frame's
// shared blur inside the element's clip (ssbackdrop::sampleThrough). True: handled here.
bool SSRmlUiVK::State::backdropComposite(uint32_t source, uint32_t destination,
                                         Rml::Span<const Rml::CompiledFilterHandle> filterHandles) noexcept
{
    if (source <= kLayers && (virtualLayers >> source) & 1u)
    {
        // The second composite: the element's clip masks (if any) are the actions since the blur.
        bool     masksOnly = true;
        uint32_t ops       = actionCount - backdropFirst;
        for (uint32_t i = backdropFirst; i < actionCount; ++i)
            masksOnly &= actions[i].kind == Kind::Mask;
        const bool firstIsSet = ops && actions[backdropFirst].mask == Rml::ClipMaskOperation::Set;
        const auto how        = masksOnly ? ssbackdrop::sampleThrough(ops, firstIsSet) : ssbackdrop::Sample::Mask;
        backdropUsed          = true;
        if (how == ssbackdrop::Sample::Shape && backdropFirst + 1 == actionCount && actions[backdropFirst].count == 1 &&
            actions[backdropFirst].first + 1 == drawCount)
        {
            // Its own rounded border box: the clip's geometry, drawn in the UI batch with the shared
            // blur. The clip mask (the last action, the last record) leaves the list for pendingMask;
            // its record slot draws the shape, merged into the draws before it (one batch, no pass).
            const uint32_t idx  = drawCount - 1;
            PendingMask&   p    = pendingMask[actions[backdropFirst].destination & 1u];
            p.live              = true;
            p.action            = actions[backdropFirst];
            p.record            = records[idx];
            p.draw              = draws[idx];
            --actionCount;
            auto& r = records[idx];
            if (scissor)
                std::copy_n(clip, 4, r.clip);
            else
            {
                r.clip[0] = r.clip[1] = 0;
                r.clip[2] = r.clip[3] = 1e8f;
            }
            const auto* w = tex(white);
            r.textures[0] = w ? w->lease.slot : 0; // the shader reads the blur's slot from the push constants
            r.textures[1] = r.textures[2] = 0;
            r.textures[3] = kBackdropSample;
            // Merge into the draws before it unless a segment starts here (the mask began it).
            Action* last = actionCount ? &actions[actionCount - 1] : nullptr;
            if (last && last->kind == Kind::Draw && last->first + last->count == idx && segmentStart[segmentCount - 1] != actionCount)
                ++last->count;
            else if (Action* a = action(Kind::Draw))
            {
                a->first = idx;
                a->count = 1;
            }
            return true;
        }
        // No rounded corners (the scissor) or an ancestor's rounded clip (the mask): one composite.
        if (maskEnabled)
            readMask(maskSlot);
        Action* a = action(Kind::Backdrop);
        if (!a)
            return true;
        a->destination = destination;
        a->texture     = maskEnabled ? maskSlot + 1u : 0u;
        return true;
    }
    if (destination <= kLayers && (virtualLayers >> destination) & 1u)
        return true; // nothing else composites into a backdrop's virtual layer (RmlUi does not)
    ssbackdrop::Composite c;
    const Action* last = actionCount ? &actions[actionCount - 1] : nullptr;
    c.lastActionIsPush = last && last->kind == Kind::Push;
    c.pushedLayer      = last ? last->destination : 0;
    c.topLayer         = layer;
    c.layerBelow       = layerDepth ? layerStack[layerDepth - 1] : 0;
    c.source           = source;
    c.destination      = destination;
    c.filterCount      = static_cast<uint32_t>(filterHandles.size());
    float sigma        = 0;
    for (const auto handleValue : filterHandles)
        if (const Filter* f = filter(handleValue); f && f->kind == FilterKind::Blur)
        {
            ++c.blurFilters;
            sigma = f->sigma;
        }
    if (!ssbackdrop::isBackdropBlur(c) || !ssbackdrop::finite(sigma) || sigma <= 0.f || destination > kLayers)
        return false;
    --actionCount;                // the temporary layer is never cleared...
    layerCount = layerCountAtPush; // ...nor allocated
    virtualLayers |= 1u << destination;
    backdropSigma = (std::max)(backdropSigma, sigma);
    backdropFirst = actionCount;
    return true;
}
void SSRmlUiVK::CompositeLayers(Rml::LayerHandle source, Rml::LayerHandle destination, Rml::BlendMode blend,
                                Rml::Span<const Rml::CompiledFilterHandle> filters)
{
    if (source > kLayers || destination > kLayers || filters.size() > 16)
    {
        m->fail(__LINE__);
        return;
    }
    if (m->capturing && !m->failed && m->backdropComposite(static_cast<uint32_t>(source), static_cast<uint32_t>(destination), filters))
        return;
    if (m->maskEnabled)
        m->readMask(m->maskSlot);
    auto* a = m->action(State::Kind::Composite);
    if (!a)
        return;
    a->source      = static_cast<uint32_t>(source);
    a->destination = static_cast<uint32_t>(destination);
    a->blend       = blend;
    a->filterCount = static_cast<uint32_t>(filters.size());
    std::copy(filters.begin(), filters.end(), a->filters);
    a->texture = m->maskEnabled ? m->maskSlot + 1u : 0u;
}
Rml::TextureHandle SSRmlUiVK::SaveLayerAsTexture()
{
    const float w = m->clip[2] - m->clip[0], h = m->clip[3] - m->clip[1];
    if (!std::isfinite(w) || !std::isfinite(h) || w <= 0 || h <= 0 || w > 8192 || h > 8192)
        return 0;
    const auto id = m->image(static_cast<uint32_t>(w), static_cast<uint32_t>(h));
    if (!id)
    {
        m->fail(__LINE__);
        return 0;
    }
    auto* a = m->action(State::Kind::Save);
    if (!a)
    {
        m->dropTexture(id);
        return 0;
    }
    a->source  = m->layer;
    a->texture = id;
    return id;
}
Rml::CompiledFilterHandle SSRmlUiVK::SaveLayerAsMaskImage()
{
    const auto texture = SaveLayerAsTexture();
    if (!texture)
        return 0;
    Rml::Dictionary params;
    const auto      id = CompileFilter("mask", params);
    if (auto* f = m->filter(id))
        f->texture = texture;
    else
        m->dropTexture(texture);
    return id;
}
Rml::CompiledFilterHandle SSRmlUiVK::CompileFilter(const Rml::String& name, const Rml::Dictionary& params)
{
    State::Filter f;
    if (name == "blur")
    {
        f.kind  = State::FilterKind::Blur;
        f.sigma = Rml::Get(params, "sigma", 1.f);
    }
    else if (name == "drop-shadow")
    {
        f.kind            = State::FilterKind::Shadow;
        f.sigma           = Rml::Get(params, "sigma", 0.f);
        const auto offset = Rml::Get(params, "offset", Rml::Vector2f{});
        f.offset[0]       = offset.x;
        f.offset[1]       = offset.y;
        const auto color  = Rml::Get(params, "color", Rml::Colourb{}).ToPremultiplied();
        for (uint32_t i = 0; i < 4; ++i)
            f.color[i] = float(color[i]) / 255.f;
    }
    else if (name == "opacity")
    {
        f.kind    = State::FilterKind::Opacity;
        f.opacity = Rml::Get(params, "value", 1.f);
    }
    else if (name == "mask")
        f.kind = State::FilterKind::Mask;
    else
        return 0;
    if (!std::isfinite(f.sigma) || f.sigma < 0 || f.sigma > 32 || !std::isfinite(f.opacity) || !std::isfinite(f.offset[0]) ||
        !std::isfinite(f.offset[1]) || m->generation == UINT32_MAX)
        return 0;
    for (uint32_t i = 0; i < kFilters; ++i)
        if (!m->filters[i].generation)
        {
            f.generation  = ++m->generation;
            f.live        = true;
            m->filters[i] = f;
            return handle(i, f.generation);
        }
    return 0;
}
void SSRmlUiVK::ReleaseFilter(Rml::CompiledFilterHandle value)
{
    if (auto* f = m->filter(value))
    {
        // Display lists copy filter values in end(), before these can recycle.
        if (f->texture)
            m->dropTexture(f->texture);
        f->live = false;
    }
}
Rml::CompiledShaderHandle SSRmlUiVK::CompileShader(const Rml::String& name, const Rml::Dictionary& params)
{
    Gradient data;
    if (name == "linear-gradient")
    {
        data.flags[0] = 1;
        const auto p  = Rml::Get(params, "p0", Rml::Vector2f{});
        const auto v  = Rml::Get(params, "p1", Rml::Vector2f{}) - p;
        data.p[0]     = p.x;
        data.p[1]     = p.y;
        data.p[2]     = v.x;
        data.p[3]     = v.y;
    }
    else if (name == "radial-gradient")
    {
        data.flags[0] = 2;
        const auto p  = Rml::Get(params, "center", Rml::Vector2f{});
        const auto r  = Rml::Get(params, "radius", Rml::Vector2f(1.f));
        if (r.x <= 0 || r.y <= 0)
            return 0;
        data.p[0] = p.x;
        data.p[1] = p.y;
        data.p[2] = 1.f / r.x;
        data.p[3] = 1.f / r.y;
    }
    else if (name == "conic-gradient")
    {
        data.flags[0] = 3;
        const auto  p = Rml::Get(params, "center", Rml::Vector2f{});
        const float a = Rml::Get(params, "angle", 0.f);
        data.p[0]     = p.x;
        data.p[1]     = p.y;
        data.p[2]     = std::cos(a);
        data.p[3]     = std::sin(a);
    }
    else if (name == "llimage-solid")
        data.flags[0] = 4; // no stops: the fragment shader uses colour x image alpha
    else
        return 0;
    if (m->generation == UINT32_MAX)
        return 0;
    if (data.flags[0] != 4)
    {
        const auto it = params.find("color_stop_list");
        if (it == params.end() || it->second.GetType() != Rml::Variant::COLORSTOPLIST)
            return 0;
        const auto& stops = it->second.GetReference<Rml::ColorStopList>();
        if (stops.empty() || stops.size() > 16)
            return 0;
        data.flags[1] = Rml::Get(params, "repeating", false) ? 1u : 0u;
        data.flags[2] = static_cast<uint32_t>(stops.size());
        for (uint32_t i = 0; i < data.flags[2]; ++i)
        {
            if (!std::isfinite(stops[i].position.number))
                return 0;
            data.stops[i] = stops[i].position.number;
            for (uint32_t j = 0; j < 4; ++j)
                data.colors[i][j] = float(stops[i].color[j]) / 255.f;
        }
    }
    // Equal data shares its slot (every llimage(... solid) icon is the same shader); a slot the
    // backend still holds (retiring until the GPU is done) is not reused.
    bool         shared = false;
    const size_t i      = m->shaderSlots.acquire(data, [this](size_t slot) { return m->shaders[slot].generation != 0; }, &shared);
    if (i == decltype(m->shaderSlots)::npos)
    {
        m->refusal("shader_slots", sizeof(Gradient));
        return 0;
    }
    auto& shader = m->shaders[i];
    if (!shared)
    {
        shader.generation = ++m->generation;
        shader.live       = true;
        std::memcpy(static_cast<Rml::byte*>(m->gradientBuffer.mapped) + sizeof(Gradient) * i, &data, sizeof(data));
    }
    return handle(uint32_t(i), shader.generation);
}
void SSRmlUiVK::ReleaseShader(Rml::CompiledShaderHandle value)
{
    const uint32_t slot = handleSlot(value);
    // A shared slot retires with its last user.
    if (slot < kGradients && m->shaders[slot].generation == handleGeneration(value) && m->shaderSlots.release(slot))
    {
        m->shaders[slot].live = false;
        m->shaders[slot].use  = m->serial;
    }
}
void SSRmlUiVK::RenderShader(Rml::CompiledShaderHandle value, Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation,
                             Rml::TextureHandle texture)
{
    const uint32_t slot = handleSlot(value);
    if (slot >= kGradients || m->shaders[slot].generation != handleGeneration(value))
    {
        m->fail(__LINE__);
        return;
    }
    m->activeGradient = slot + 1;
    RenderGeometry(geometry, translation, texture);
    m->activeGradient = 0;
}

void SSRmlUiVK::beginSegment() noexcept
{
    // Called while capturing (a marker element renders): later actions form the next segment.
    if (!m->capturing || m->segmentCount >= State::kSegments)
        return;
    m->segmentStart[m->segmentCount++] = m->actionCount;
    m->segmentBreak                    = true;
}
uint32_t SSRmlUiVK::segmentCount() const noexcept
{
    return m ? m->segmentCount : 0;
}
void SSRmlUiVK::setPixelRatio(float ratio) noexcept
{
    if (m)
        m->capturePixelRatio = ssrmluimsaa::finite(ratio) && ratio > 0.f ? ratio : 1.f;
}
void SSRmlUiVK::setSampleOverride(uint32_t samples) noexcept
{
    if (m)
        m->sampleOverride = samples;
}
uint32_t SSRmlUiVK::sampleCount() const noexcept
{
    return m && m->msFrame ? m->samples : 1u;
}
const char* SSRmlUiVK::failureReason() const noexcept
{
    return m && m->failReason ? m->failReason : "";
}
bool SSRmlUiVK::record(const VkUISurfaceTarget& surface) noexcept
try
{
    VK_UI_HITCH_SCOPE("vk_uiRmlRecord");
    const uint32_t segment = surface.layerSegment;
    m->recordBroken        = false;
    if (segment > 0)
    {
        // A later z slot of the same frame: only its actions, with segment 0's frame state.
        if (segment >= m->segmentCount || !m->visible)
            return true; // nothing captured there
        if (m->frameSegmentSerial != surface.frameSerial || !m->frameSet || m->failed)
            return m->recordFail(__LINE__, "the frame's first segment was not recorded");
    }
    else
    {
    if (LLVKHitch::state().ui_detail)
    {
        LLVKHitch::count("vk_uiRmlReplays");
        LLVKHitch::count("vk_uiRmlDraws", m->drawCount);
        LLVKHitch::count("vk_uiRmlActions", m->actionCount);
    }
    { VK_UI_HITCH_SCOPE("vk_uiRmlRecordCollect"); collect(surface.completedSerial); }
    m->destroyRetiredPipelines(false);
    // (The precondition is one check per line: the host's "record failed at ssrmluivk.cpp:N" names it.)
    if (m->failed)
        return m->recordFail(__LINE__, "the captured list failed");
    if (!m->visible)
        return true; // nothing captured to draw (an empty document, or hidden): not a failure
    if (!surface.cmd || !surface.colorImage || !surface.colorView || !surface.extent.width || !surface.extent.height)
        return m->recordFail(__LINE__, "no target");
    if (!surface.frameSerial || surface.frameSerial <= m->completed)
        return m->recordFail(__LINE__, "stale frame serial");
    // #703 the blur reads a linear-nits world through its HDR path (its float image made by ensureTargets)
    m->hdrBackdrop = ssbackdrop::source(uint32_t(surface.sceneFormat), surface.sceneWhiteNits) == ssbackdrop::Source::Hdr;
    // A target's extent is part of its retained list. The host must recapture
    // after changing the context dimensions/dp-ratio, before calling record.
    if (!m->ensureTargets(surface.extent))
        return false; // (ensureTargets says why)
    if (!m->pipelines(surface.colorFormat, m->samples))
        return m->recordFail(__LINE__, "interface pipelines not compiled yet");
    // #703 anti-aliased when the list has a curved or slanted edge and everything it needs is there:
    // the multisampled pipelines (compiled asynchronously: until then the frame is single-sampled,
    // as before) and every written target's companion.
    m->msFrame     = m->listMsaa && m->samples > 1 && m->msPipelinesReady() && m->msaaTargets();
    if (const uint32_t drawn = m->msFrame ? m->samples : 1u; m->listMsaa && drawn != m->loggedSamples)
    {
        // Once per change of a list that wants it: what the UI layer draws with now (read off the log).
        m->loggedSamples = drawn;
        std::fprintf(stderr, "[vkgfx] RmlUi: interface layer %ux anti-aliased (target %ux%u, %.2f px per UI unit, %s)\n", drawn,
                     surface.extent.width, surface.extent.height, double(m->pixelRatio),
                     m->samples < 2 ? "device / memory: none"
                     : !m->msPipelinesReady() ? "multisampled pipelines compiling"
                     : !m->msaaTargets() ? "targets refused by the budget"
                                         : "multisampled");
    }
    m->baseCleared = m->baseLive = false;
    auto& list = m->lists[m->listSlot]; // (prep scope)
    // Resolve lazily allocated mask indices once, never mutate a submitted list.
    if (!list.use)
    {
        for (uint32_t i = 0; i < m->drawCount; ++i)
        {
            const uint32_t mask = (m->records[i].textures[3] & 3u);
            if (mask)
                m->records[i].textures[1] = m->slot(m->maskTextures[mask - 1u]);
        }
        std::memcpy(list.data.mapped, m->records.data(), m->drawCount * sizeof(DrawRecord));
    }
    m->serial           = surface.frameSerial;
    VkDescriptorSet set = VK_NULL_HANDLE;
    if (!m->snapshot(set))
        return m->recordFail(__LINE__, "no descriptor snapshot");
    m->frameSet           = set;
    m->frameSegmentSerial = surface.frameSerial;
    list.use        = m->serial;
    m->activeTimers = nullptr;
    if (LLVKHitch::state().ui_detail)
    {
        for (auto& t : m->timers)
            if (t.use <= m->completed)
            {
                if (!t.pool)
                {
                    VkQueryPoolCreateInfo ci{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO };
                    ci.queryType  = VK_QUERY_TYPE_TIMESTAMP;
                    ci.queryCount = kActions * 4u;
                    if (vkCreateQueryPool(m->ctx.device(), &ci, nullptr, &t.pool) != VK_SUCCESS)
                        break;
                }
                t.count         = 0;
                t.use           = m->serial;
                m->activeTimers = &t;
                vkCmdResetQueryPool(surface.cmd, t.pool, 0, kActions * 4u);
                break;
            }
    }
    m->frameTimers = m->activeTimers;
    m->upload(surface.cmd);
    // #703 the frame's one blur of the world, when a glass surface is in the list (any segment).
    m->backdropReady = m->backdropPlan.run() && m->blurBackdrop(surface, set);
    } // segment 0 prep
    auto&           list = m->lists[m->listSlot];
    VkDescriptorSet set  = m->frameSet;
    m->activeTimers      = m->frameTimers;
    const uint32_t  actionBegin = m->segmentStart[segment];
    const uint32_t  actionEnd   = segment + 1 < m->segmentCount ? m->segmentStart[segment + 1] : m->actionCount;
    const bool      ms          = m->msFrame;
    VkCommandBuffer cmd         = surface.cmd;
    // #703 an anti-aliased frame draws layer 0 into the base layer (transparent, multisampled): it is
    // cleared at its first write, and resolved and composited over the surface (premultiplied over)
    // at the segment's end and before anything reads layer 0. Its passes cover only the pixels the
    // segment's base-layer writes can reach (end(): segmentBase).
    State::Texture* base = ms ? m->tex(m->base) : nullptr;
    if (ms && !base)
        return m->recordFail(__LINE__, "no base layer target");
    auto pixels = [&](const float* r) -> VkRect2D
    {
        const float   w = float(surface.extent.width), h = float(surface.extent.height);
        const int32_t x0 = int32_t(std::floor((std::clamp)(r[0], 0.f, w))), y0 = int32_t(std::floor((std::clamp)(r[1], 0.f, h)));
        const int32_t x1 = int32_t(std::ceil((std::clamp)(r[2], 0.f, w))), y1 = int32_t(std::ceil((std::clamp)(r[3], 0.f, h)));
        if (!(r[2] > r[0]) || !(r[3] > r[1]) || x1 <= x0 || y1 <= y0)
            return VkRect2D{};
        return VkRect2D{ { x0, y0 }, { uint32_t(x1 - x0), uint32_t(y1 - y0) } };
    };
    const VkRect2D baseArea = pixels(m->segmentBase[segment]);
    auto           beginBase = [&]()
    {
        if (!base)
            return;
        m->baseLive = true;
        if (m->baseCleared)
            return;
        m->baseCleared = true;
        if (!baseArea.extent.width)
            return; // nothing of it can be drawn (every write is scissored away)
        m->timer(cmd, "rmlui_base_clear");
        vkBreadcrumb(cmd, "rmlui_base_clear");
        m->target(cmd, base, surface, true, &baseArea);
        m->endTarget(cmd);
        m->timer(cmd);
    };
    auto flushBase = [&]()
    {
        if (!base || !m->baseLive)
            return;
        m->baseLive    = false;
        m->baseCleared = false;
        if (!baseArea.extent.width)
            return;
        m->resolve(cmd, *base, &baseArea);
        float saved[4];
        std::copy_n(m->clip, 4, saved);
        m->clip[0] = float(baseArea.offset.x);
        m->clip[1] = float(baseArea.offset.y);
        m->clip[2] = float(baseArea.offset.x) + float(baseArea.extent.width);
        m->clip[3] = float(baseArea.offset.y) + float(baseArea.extent.height);
        m->post(cmd, *base, nullptr, surface, set, 0, true, 1, nullptr, 0, 0, 0, nullptr, true, "rmlui_base_composite");
        std::copy_n(saved, 4, m->clip);
    };
    uint32_t currentLayer = 0;
    // A layer as a write target: layer 0 is the surface, or the base layer in an anti-aliased frame.
    auto     layerTexture = [&](uint32_t layer) -> State::Texture*
    {
        if (!layer)
            return base;
        return layer <= kLayers ? m->tex(m->layerTextures[layer - 1]) : nullptr;
    };
    // A layer as a source: layer 0 is the surface (the scene image), with the base layer's content in it.
    auto layerSource = [&](uint32_t layer) -> State::Texture*
    {
        if (layer)
            return layerTexture(layer);
        flushBase();
        return nullptr;
    };
    auto copy = [&](State::Texture* source, State::Texture& destination, const float* crop) -> bool
    {
        if (source)
            m->resolve(cmd, *source); // an anti-aliased layer is read through its resolved image
        VkImage        image  = source ? source->image.image : surface.sceneImage;
        VkImageLayout  layout = source ? source->layout : surface.sceneLayout;
        VkExtent2D     size   = source ? source->image.extent : surface.sceneExtent;
        const VkFormat format = source ? source->image.format : surface.sceneFormat;
        if (!image || image == destination.image.image || !size.width || !size.height || format == VK_FORMAT_UNDEFINED ||
            (!source && !(surface.sceneUsage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT)))
            return m->recordFail(__LINE__, "layer copy without a source");
        VkFormatProperties props{};
        vkGetPhysicalDeviceFormatProperties(m->ctx.physicalDevice(), format, &props);
        if (!(props.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_SRC_BIT))
            return m->recordFail(__LINE__, "layer copy source cannot be blitted");
        VkImageBlit blit{};
        blit.srcSubresource = blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        blit.srcOffsets[1]                        = { int32_t(size.width), int32_t(size.height), 1 };
        if (crop)
        {
            blit.srcOffsets[0] = { int32_t((std::clamp)(crop[0], 0.f, float(size.width))),
                                   int32_t((std::clamp)(crop[1], 0.f, float(size.height))), 0 };
            blit.srcOffsets[1] = { int32_t((std::clamp)(crop[2], float(blit.srcOffsets[0].x), float(size.width))),
                                   int32_t((std::clamp)(crop[3], float(blit.srcOffsets[0].y), float(size.height))), 1 };
            if (blit.srcOffsets[0].x == blit.srcOffsets[1].x || blit.srcOffsets[0].y == blit.srcOffsets[1].y)
                return m->recordFail(__LINE__, "empty layer copy");
        }
        blit.dstOffsets[1] = { int32_t(destination.image.extent.width), int32_t(destination.image.extent.height), 1 };
        m->timer(cmd, source ? "rmlui_layer_copy" : "rmlui_backdrop_copy");
        vkBreadcrumb(cmd, source ? "rmlui_layer_copy" : "rmlui_backdrop_copy");
        barrier(cmd, image, layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        barrier(cmd, destination.image.image, destination.layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        vkCmdBlitImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, destination.image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                       &blit, VK_FILTER_NEAREST);
        barrier(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, layout);
        destination.layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        destination.use    = m->serial;
        if (source)
        {
            source->use = m->serial;
            m->world.pin(source->lease, m->serial);
        }
        m->world.pin(destination.lease, m->serial);
        m->sample(cmd, destination);
        m->timer(cmd);
        return true;
    };
    VK_UI_HITCH_SCOPE("vk_uiRmlCommands");
    for (uint32_t i = actionBegin; i < actionEnd; ++i)
    {
        const auto& a = m->actions[i];
        std::copy_n(a.clip, 4, m->clip);
        switch (a.kind)
        {
            case State::Kind::Push:
                currentLayer = a.destination;
                m->timer(cmd, "rmlui_layer_clear");
                vkBreadcrumb(cmd, "rmlui_layer_clear");
                m->target(cmd, layerTexture(currentLayer), surface, true);
                m->endTarget(cmd);
                m->timer(cmd);
                break;
            case State::Kind::Pop:
                currentLayer = a.destination;
                break;
            case State::Kind::Draw:
            case State::Kind::Mask:
            {
                const bool      mask        = a.kind == State::Kind::Mask;
                State::Texture* destination = mask ? m->tex(m->maskTextures[a.destination]) : layerTexture(currentLayer);
                // An anti-aliased clip mask is drawn into slot 0's multisampled companion and resolved
                // into its slot (the pass's area; the rest of the slot is cleared first).
                State::Texture* maskSamples = mask && ms ? m->tex(m->maskTextures[0]) : nullptr;
                if (mask && (!destination || (ms && (!maskSamples || !maskSamples->msaa.image))))
                    return m->recordFail(__LINE__, "no mask target");
                if (!mask && !currentLayer)
                    beginBase(); // (its clear pass first: no pass is recorded inside another's timer)
                // All resources sampled in the batch are made readable before
                // entering dynamic rendering; an attachment is never self-sampled.
                for (uint32_t w = 0; w < 2; ++w)
                {
                    uint64_t bits = m->actionSamples[i][w];
                    while (bits)
                    {
                        const uint32_t t = (w << 6) + uint32_t(std::countr_zero(bits));
                        bits &= bits - 1;
                        auto& texture = m->textures[t];
                        if (&texture == destination)
                            return m->recordFail(__LINE__, "a draw samples its own target");
                        m->sample(cmd, texture);
                    }
                }
                for (uint32_t maskIndex = 0; maskIndex < 2; ++maskIndex)
                    if (m->actionMasks[i] & (1u << maskIndex))
                    {
                        auto* texture = m->tex(m->maskTextures[maskIndex]);
                        if (!texture || texture == destination)
                            return m->recordFail(__LINE__, "a draw samples its own clip mask");
                        m->sample(cmd, *texture);
                    }
                m->timer(cmd, mask ? "rmlui_mask" : "rmlui_geometry");
                vkBreadcrumb(cmd, mask ? "rmlui_mask" : "rmlui_geometry");
                const bool inverse = mask && a.mask == Rml::ClipMaskOperation::SetInverse;
                if (maskSamples)
                {
                    // 1. The slot: 0 everywhere (SetInverse: 1), the value outside the mask's area.
                    VkClearColorValue value{};
                    if (inverse)
                        for (float& v : value.float32)
                            v = 1;
                    const VkImageSubresourceRange range{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
                    barrier(cmd, destination->image.image, destination->layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
                    vkCmdClearColorImage(cmd, destination->image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &range);
                    barrier(cmd, destination->image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
                    destination->layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                    destination->use    = m->serial;
                    m->world.pin(destination->lease, m->serial);
                    // 2. The mask's area: drawn multisampled (cleared to the same value, never stored)
                    //    and resolved (average) into the slot.
                    const VkRect2D area = pixels(a.area);
                    if (!area.extent.width)
                    {
                        m->timer(cmd);
                        break; // its geometry is scissored away: the cleared slot is the mask
                    }
                    barrier(cmd, maskSamples->msaa.image, maskSamples->msaaLayout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
                    maskSamples->msaaLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                    maskSamples->use        = m->serial;
                    m->world.pin(maskSamples->lease, m->serial);
                    VkRenderingAttachmentInfo attachment{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
                    attachment.imageView          = maskSamples->msaa.view;
                    attachment.imageLayout        = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                    attachment.loadOp             = VK_ATTACHMENT_LOAD_OP_CLEAR;
                    attachment.storeOp            = VK_ATTACHMENT_STORE_OP_DONT_CARE;
                    attachment.clearValue.color   = value;
                    attachment.resolveMode        = VK_RESOLVE_MODE_AVERAGE_BIT;
                    attachment.resolveImageView   = destination->image.view;
                    attachment.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
                    ri.renderArea           = area;
                    ri.layerCount           = 1;
                    ri.colorAttachmentCount = 1;
                    ri.pColorAttachments    = &attachment;
                    vkCmdBeginRendering(cmd, &ri);
                    m->rendering    = true;
                    m->restoreImage = VK_NULL_HANDLE;
                    VkViewport vp{ 0, 0, float(surface.extent.width), float(surface.extent.height), 0, 1 };
                    vkCmdSetViewport(cmd, 0, 1, &vp);
                    vkCmdSetScissor(cmd, 0, 1, &area);
                }
                else
                {
                    m->target(cmd, destination, surface, mask);
                    if (inverse)
                    {
                        VkClearAttachment clear{};
                        clear.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                        for (float& value : clear.clearValue.color.float32)
                            value = 1;
                        VkClearRect rect{ { { 0, 0 }, surface.extent }, 0, 1 };
                        vkCmdClearAttachments(cmd, 1, &clear, 1, &rect);
                    }
                }
                const bool msTarget = ms && (maskSamples || (destination && destination->msaa.image));
                bindGraphicsPipeline(cmd, mask ? (msTarget ? m->msMaskPipeline : m->maskPipeline)
                                               : destination ? (msTarget ? m->msLayerPipeline : m->layerPipeline)
                                                             : m->geometryPipeline);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m->pipelineLayout, 0, 1, &set, 0, nullptr);
                vkCmdBindIndexBuffer(cmd, m->pool.buffer, 0, VK_INDEX_TYPE_UINT32);
                Push push;
                push.records     = list.data.address;
                push.gradients   = m->gradientBuffer.address;
                push.viewport[0] = float(surface.extent.width);
                push.viewport[1] = float(surface.extent.height);
                push.viewport[2] = 1.f / push.viewport[0];
                push.viewport[3] = 1.f / push.viewport[1];
                push.display[0]  = destination ? 0.f : surface.displayPaperWhiteNits;
                // Glass shapes (kBackdropSample) read the shared blur from here; 0: none this frame.
                push.params[0]   = m->backdropReady ? 1.f : 0.f;
                push.images[0]   = m->slot(m->backdrop[1]);
                vkCmdPushConstants(cmd, m->pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
                if (!m->maxIndirect)
                {
                    VkPhysicalDeviceProperties properties{};
                    vkGetPhysicalDeviceProperties(m->ctx.physicalDevice(), &properties);
                    m->maxIndirect = (std::max)(properties.limits.maxDrawIndirectCount, 1u);
                }
                const uint32_t batchSize = m->maxIndirect;
                for (uint32_t first = 0; first < a.count; first += batchSize)
                {
                    const uint32_t count = (std::min)(a.count - first, batchSize);
                    vkCmdDrawIndexedIndirect(cmd, list.data.buffer,
                                             kDraws * sizeof(DrawRecord) + (a.first + first) * sizeof(VkDrawIndexedIndirectCommand), count,
                                             sizeof(VkDrawIndexedIndirectCommand));
                }
                m->endTarget(cmd);
                m->timer(cmd);
                break;
            }
            case State::Kind::Backdrop:
            {
                // A glass surface without its own shape (square, or inside an ancestor's rounded
                // clip): the shared blur composited through the scissor / clip mask, opaque (mode 4).
                if (!m->backdropReady)
                    break;
                auto*           blurred = m->tex(m->backdrop[1]);
                State::Texture* mask    = a.texture ? m->tex(m->maskTextures[a.texture - 1]) : nullptr;
                if (!blurred || (a.texture && !mask))
                    return m->recordFail(__LINE__, "no shared backdrop");
                if (!a.destination)
                    beginBase();
                m->post(cmd, *blurred, layerTexture(a.destination), surface, set, 4, true, 1, nullptr, 0, 0, 0, mask, true, "rmlui_backdrop");
                break;
            }
            case State::Kind::Save:
            {
                auto* dst = m->tex(a.texture);
                if (!dst || !copy(layerSource(a.source), *dst, a.clip))
                    return m->recordFail(__LINE__, "layer save failed");
                break;
            }
            case State::Kind::Composite:
            {
                auto* full = m->tex(m->scratch[0]);
                auto* ping = m->tex(m->scratch[1]);
                auto* pong = m->tex(m->scratch[2]);
                if (!full || !ping || !pong || !copy(layerSource(a.source), *full, nullptr))
                    return m->recordFail(__LINE__, "layer composite failed");
                State::Texture* src     = full;
                State::Texture* mask    = a.texture ? m->tex(m->maskTextures[a.texture - 1]) : nullptr;
                float           opacity = 1;
                for (uint32_t j = 0; j < a.filterCount; ++j)
                {
                    const auto& f = m->listFilters[i][j];
                    if (f.kind == State::FilterKind::Opacity)
                    {
                        opacity *= f.opacity;
                        continue;
                    }
                    if (f.kind == State::FilterKind::Mask)
                    {
                        mask = m->tex(f.texture);
                        continue;
                    }
                    if (f.kind == State::FilterKind::Blur || f.kind == State::FilterKind::Shadow)
                    {
                        if (f.kind == State::FilterKind::Shadow && src != full && !copy(src, *full, nullptr))
                            return m->recordFail(__LINE__, "shadow copy failed");
                        if (src != ping && !copy(src, *ping, nullptr))
                            return m->recordFail(__LINE__, "blur copy failed");
                        if (f.sigma > 0)
                        {
                            m->post(cmd, *ping, pong, surface, set, 1, false, 1, nullptr, 1.f / float(ping->image.extent.width), 0, f.sigma * 0.5f);
                            m->post(cmd, *pong, ping, surface, set, 1, false, 1, nullptr, 0, 1.f / float(pong->image.extent.height), f.sigma * 0.5f);
                        }
                        if (f.kind == State::FilterKind::Shadow)
                        {
                            m->post(cmd, *ping, pong, surface, set, 2, false, 1, f.color, f.offset[0] / float(surface.extent.width),
                                    f.offset[1] / float(surface.extent.height), 0, nullptr, false);
                            // The unfiltered content is placed over its shadow.
                            m->post(cmd, *full, pong, surface, set, 0, true, 1, nullptr, 0, 0, 0, nullptr, false);
                            src = pong;
                        }
                        else
                            src = ping;
                    }
                }
                if (!a.destination)
                    beginBase();
                m->post(cmd, *src, layerTexture(a.destination), surface, set, 0, a.blend == Rml::BlendMode::Blend, opacity, nullptr, 0, 0, 0,
                        mask);
                break;
            }
        }
    }
    flushBase(); // the segment's anti-aliased base layer over the surface, before the viewer's next UI
    m->activeTimers = nullptr;
    return !m->failed && !m->recordBroken;
}
catch (const std::bad_alloc&)
{
    m->endTarget(surface.cmd);
    m->cpuAllocationFailure = true;
    return false;
}
