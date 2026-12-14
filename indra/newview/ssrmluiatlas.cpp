// #703 UI on RmlUi: the skin image atlas and the "llimage" decorator (see ssrmluiatlas.h).
#include "llviewerprecompiledheaders.h"
#include "ssrmluiatlas.h"

#include "llimage.h"
#include "llui.h"
#include "llviewertexture.h"
#include "llviewertexturelist.h"
#include "lltexturedata.h"
#include "vkgfx/ssrmluivk.h"
#include "vkgfx/vk_ui_texture_host.h"
#include "llframetimer.h"
#include "ssrmluiaccess.h"
#include "ssrmluisession.h"
#include "ssrmluiwaiting.h"

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/Decorator.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/CompiledFilterShader.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/PropertyDefinition.h>
#include <RmlUi/Core/PropertyDictionary.h>
#include <RmlUi/Core/RenderBox.h>
#include <RmlUi/Core/RenderManager.h>
#include <algorithm>
#include <new>
#include <cstdio>
#include <limits>
#include <cmath>

namespace
{
constexpr uint32_t kPad = 1; // extruded edge around every image (linear filtering)

// LLUIImage::draw as geometry: scale-9 when the image has a scale region, else stretched.
class LLImageDecorator final : public Rml::Decorator
{
public:
    std::string name;
    bool        solid = false;

    bool init(Rml::Texture atlas, std::string image_name, bool solid_fill)
    {
        name  = std::move(image_name);
        solid = solid_fill;
        return AddTexture(atlas) >= 0;
    }
    Rml::DecoratorDataHandle GenerateElementData(Rml::Element* element, Rml::BoxArea paint_area) const override
    {
        const SSRmlUiAtlas::Entry* e = SSRmlUiAtlas::instance().find(name);
        if (!e)
            return Rml::Decorator::INVALID_DECORATORDATAHANDLE;
        const Rml::ComputedValues& computed = element->GetComputedValues();
        const Rml::RenderBox       box      = element->GetRenderBox(paint_area);
        const Rml::Vector2f        offset   = box.GetFillOffset();
        const Rml::Vector2f        size     = box.GetFillSize();
        const float                dp       = element->GetContext() ? element->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        const Rml::ColourbPremultiplied colour = computed.image_color().ToPremultiplied(computed.opacity());
        // Vector icons on: the raster at this exact pixel size, stretched over the box like
        // LLUIImage's vector draw (no scale-9).
        if (!LLUIImage::getClassicIcons())
            if (LLUIImagePtr image = LLUI::getUIImage(name); image.notNull() && image->hasVectorSource())
                if (const SSRmlUiAtlas::Entry* ve =
                        SSRmlUiAtlas::instance().findVector(image.get(), uint32_t(ll_round(size.x)), uint32_t(ll_round(size.y))))
                    e = ve;

        // Border widths in image pixels (= LL UI units), y up in the scale region.
        const float iw = e->w, ih = e->h;
        float bl = e->scale.mLeft * iw, br = (1.f - e->scale.mRight) * iw;
        float bt = (1.f - e->scale.mTop) * ih, bb = e->scale.mBottom * ih;
        bl *= dp; br *= dp; bt *= dp; bb *= dp;
        // gl_draw_scaled_image_with_border: borders shrink to fit a smaller box.
        float shrink = 1.f;
        if (bl + br > size.x && bl + br > 0.f) shrink = std::min(shrink, size.x / (bl + br));
        if (bt + bb > size.y && bt + bb > 0.f) shrink = std::min(shrink, size.y / (bt + bb));
        bl *= shrink; br *= shrink; bt *= shrink; bb *= shrink;

        const float inv = 1.f / float(SSRmlUiAtlas::kSize);
        const float u[4] = { e->x * inv, (e->x + e->scale.mLeft * iw) * inv, (e->x + e->scale.mRight * iw) * inv, (e->x + iw) * inv };
        const float v[4] = { e->y * inv, (e->y + (1.f - e->scale.mTop) * ih) * inv, (e->y + (1.f - e->scale.mBottom) * ih) * inv,
                             (e->y + ih) * inv };
        const float x[4] = { offset.x, offset.x + bl, offset.x + size.x - br, offset.x + size.x };
        const float y[4] = { offset.y, offset.y + bt, offset.y + size.y - bb, offset.y + size.y };

        Rml::Mesh mesh;
        mesh.vertices.reserve(16);
        mesh.indices.reserve(54);
        for (int j = 0; j < 4; ++j)
            for (int i = 0; i < 4; ++i)
            {
                Rml::Vertex vert;
                vert.position  = { x[i], y[j] };
                vert.colour    = colour;
                vert.tex_coord = { u[i], v[j] };
                mesh.vertices.push_back(vert);
            }
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i)
            {
                if (x[i + 1] <= x[i] || y[j + 1] <= y[j])
                    continue;
                const int a = j * 4 + i;
                for (int k : { a, a + 4, a + 5, a, a + 5, a + 1 })
                    mesh.indices.push_back(k);
            }
        if (mesh.indices.empty())
            return Rml::Decorator::INVALID_DECORATORDATAHANDLE;
        auto* data = new (std::nothrow) Data{ element->GetRenderManager()->MakeGeometry(std::move(mesh)), {} };
        if (!data)
            return Rml::Decorator::INVALID_DECORATORDATAHANDLE;
        if (solid) // LLUIImage::drawSolid: the colour through the image's alpha (one shader slot each)
            data->shader = element->GetRenderManager()->CompileShader("llimage-solid", {});
        return reinterpret_cast<Rml::DecoratorDataHandle>(data);
    }
    void ReleaseElementData(Rml::DecoratorDataHandle data) const override { delete reinterpret_cast<Data*>(data); }
    void RenderElement(Rml::Element* element, Rml::DecoratorDataHandle handle) const override
    {
        auto* data = reinterpret_cast<Data*>(handle);
        data->geometry.Render(element->GetAbsoluteOffset(Rml::BoxArea::Border), GetTexture(), data->shader);
    }
    struct Data
    {
        Rml::Geometry       geometry;
        Rml::CompiledShader shader;
    };
};

// #703 z-slot segment marker: rendering it starts the backend's next display-list segment
// (ssrmluiclassic places one just below the first view of each run after the first).
class LLSegmentDecorator final : public Rml::Decorator
{
public:
    Rml::DecoratorDataHandle GenerateElementData(Rml::Element*, Rml::BoxArea) const override { return 1; }
    void                     ReleaseElementData(Rml::DecoratorDataHandle) const override {}
    void                     RenderElement(Rml::Element*, Rml::DecoratorDataHandle) const override
    {
        if (SSRmlUiVK* backend = SSRmlUiAtlas::instance().backend())
            backend->beginSegment();
    }
};
class LLSegmentDecoratorInstancer final : public Rml::DecoratorInstancer
{
public:
    LLSegmentDecoratorInstancer()
    {
        RegisterProperty("segment", "0").AddParser("number");
        RegisterShorthand("decorator", "segment", Rml::ShorthandType::FallThrough);
    }
    Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String&, const Rml::PropertyDictionary&,
                                                     const Rml::DecoratorInstancerInterface&) override
    {
        return Rml::MakeShared<LLSegmentDecorator>();
    }
};

class LLImageDecoratorInstancer final : public Rml::DecoratorInstancer
{
    Rml::PropertyId mImage, mMode;

public:
    LLImageDecoratorInstancer()
    {
        mImage = RegisterProperty("image", "").AddParser("string").GetId();
        mMode  = RegisterProperty("mode", "scale").AddParser("keyword", "scale, solid").GetId();
        RegisterShorthand("decorator", "image, mode", Rml::ShorthandType::FallThrough);
    }
    Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String&, const Rml::PropertyDictionary& properties,
                                                     const Rml::DecoratorInstancerInterface& itf) override
    {
        const Rml::Property* image = properties.GetProperty(mImage);
        const Rml::Property* mode  = properties.GetProperty(mMode);
        if (!image)
            return nullptr;
        std::string name = image->Get<Rml::String>();
        if (name.size() >= 2 && (name.front() == '\'' || name.front() == '"') && name.back() == name.front())
            name = name.substr(1, name.size() - 2); // quoted (names may contain '.')
        if (name.empty() || !SSRmlUiAtlas::instance().find(name))
            return nullptr;
        auto decorator = Rml::MakeShared<LLImageDecorator>();
        if (!decorator->init(itf.GetTexture("llui:atlas"), name, mode && mode->Get<int>() == 1))
            return nullptr;
        return decorator;
    }
};
} // namespace

namespace
{
// A viewer texture's UI image (slUIExternalImage: a bind of its UI cache entry). When the UI had nothing to
// upload -- its CPU copy was dropped (#707) and its UI image evicted, or never made -- the pixels are asked
// for again, as LLTexUnit::bind and LLUIImage::prepareForDraw do for the classic UI. Without it such a
// picture stayed "not on the GPU yet" for good: nothing else re-sources a texture the world never draws.
bool bindViewerImage(LLViewerTexture* texture, VkImage& image, VkImageView& view, VkExtent2D& extent, uint32_t& id)
{
    LLTextureData* data = texture ? texture->getTextureData() : nullptr;
    const bool bound = slUIExternalImage(data, image, view, extent, id);
    if (data && data->takeVKUiNeedsCpu())
        texture->vkRequestCpuCopy();
    return bound;
}
} // namespace

struct SSRmlUiAtlas::ViewerImages
{
    struct Image
    {
        LLPointer<LLViewerTexture> texture;
        VkImage image = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkExtent2D extent{};
        uint32_t id = 0;
        F32 area = 0;
        F64 lastUsed = 0;
        F64 refusedAt = 0;
        bool uiRefused = false;
        std::string source;
    };
    // Room for every picture on screen at once (People, chat, cards, inventory thumbnails share it).
    // Full, the least recently used one not shown for kEvictAfter seconds makes room: a hard refusal
    // at 128 left every later picture blank for good (profile pictures "never load", 2026-11-29).
    static constexpr size_t kLimit = 512;
    static constexpr F64 kEvictAfter = 2.0;
    U32 refusedFull = 0, evicted = 0; // for the once-a-minute summary
    F64 nextSummary = 0;
    std::unordered_map<std::string, Image> images;
    // Asked for, not on the GPU yet: bound every frame until they are (ssrmluiwaiting.h). A once-a-
    // second ask (the Chat panel's Contacts) alone had every upload retired between two asks.
    static constexpr size_t kWaiting = 256; // above what is asked at once: a full list thrashed, nothing finished
    static constexpr F64 kWaitingKeep = 3.0; // seconds since the last ask (the slowest asks once a second)
    sswaiting::Waiting<const LLViewerTexture*, LLPointer<LLViewerTexture>> waiting{ kWaiting };
    U32 frame = 0;
    bool seenFrame = false, changed = false, pendingChange = false;
    uint64_t next = 1;
};

SSRmlUiAtlas::SSRmlUiAtlas() = default;
SSRmlUiAtlas::~SSRmlUiAtlas() = default;

std::string SSRmlUiAtlas::viewerImageSource(LLViewerTexture* texture, F32 area, Rml::Vector2i* dimensions)
{
    if (!mBackend || !texture) return {};
    if (!std::isfinite(area) || area <= 0.f) return {};
    texture->addTextureStats(area); // demand must advance before an image becomes resident
    VkImage image = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; VkExtent2D extent{};
    uint32_t id = 0;
    if (texture->isMissingAsset())
    {
        // the picture's asset is gone from the server: nothing will ever arrive (the caller's placeholder)
        if (mViewerImages) mViewerImages->waiting.forget(texture);
        return {};
    }
    if (!bindViewerImage(texture, image, view, extent, id))
    {
        // Not on the GPU yet. Its upload moves on only while it is bound: syncViewerImages binds it
        // every frame from now on, however rarely the caller asks.
        try
        {
            if (!mViewerImages) mViewerImages = std::make_unique<ViewerImages>();
            mViewerImages->waiting.ask(texture, LLPointer<LLViewerTexture>(texture), area, LLTimer::getTotalSeconds());
        }
        catch (const std::bad_alloc&) { /* asked again at the caller's next poll */ }
        return {};
    }
    if (dimensions) *dimensions = {int(extent.width), int(extent.height)};
    try
    {
        if (!mViewerImages) mViewerImages = std::make_unique<ViewerImages>();
        auto& pool = *mViewerImages;
        pool.waiting.forget(texture);
        char key[96];
        std::snprintf(key, sizeof(key), "llext:viewer/%u-%llx", id,
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(view)));
        auto found = pool.images.find(key);
        if (found == pool.images.end())
        {
            if (pool.next == std::numeric_limits<uint64_t>::max()) return {};
            if (pool.images.size() >= ViewerImages::kLimit)
            {
                auto oldest = pool.images.end();
                for (auto it = pool.images.begin(); it != pool.images.end(); ++it)
                    if (oldest == pool.images.end() || it->second.lastUsed < oldest->second.lastUsed) oldest = it;
                if (oldest == pool.images.end() || LLTimer::getTotalSeconds() - oldest->second.lastUsed < ViewerImages::kEvictAfter)
                {
                    // every one is on screen: asked again at the next poll (say so once)
                    LL_WARNS_ONCE("RmlUi") << "viewer image slots full (" << ViewerImages::kLimit << "): a picture waits" << LL_ENDL;
                    ++pool.refusedFull; return {};
                }
                Rml::ReleaseTexture(oldest->second.source);
                pool.images.erase(oldest);
                pool.changed = pool.pendingChange = true;
                ++pool.evicted;
            }
            ViewerImages::Image entry;
            entry.texture = texture; entry.image = image; entry.view = view; entry.extent = extent; entry.id = id;
            entry.source = std::string(key) + "/" + std::to_string(pool.next++);
            found = pool.images.emplace(key, std::move(entry)).first;
        }
        found->second.area = std::max(found->second.area, area);
        found->second.lastUsed = LLTimer::getTotalSeconds();
        if (found->second.uiRefused)
        {
            if (found->second.lastUsed - found->second.refusedAt < 2.0 ||
                pool.next == std::numeric_limits<uint64_t>::max()) return {};
            auto retrySource = std::string(key) + "/" + std::to_string(pool.next++);
            Rml::ReleaseTexture(found->second.source);
            found->second.source.swap(retrySource);
            found->second.uiRefused = false;
        }
        return found->second.source;
    }
    catch (const std::bad_alloc&) { return {}; }
}

void SSRmlUiAtlas::forgetViewerImageSource(const std::string& source)
{
    if (!mViewerImages || source.empty()) return;
    try
    {
        const auto divider = source.rfind('/');
        if (divider == std::string::npos) return;
        auto found = mViewerImages->images.find(source.substr(0, divider));
        if (found == mViewerImages->images.end() || found->second.source != source) return;
        Rml::ReleaseTexture(found->second.source);
        mViewerImages->images.erase(found);
        mViewerImages->pendingChange = true;
    }
    catch (const std::bad_alloc&) { /* existing bounded TTL still releases it */ }
}

bool SSRmlUiAtlas::touchViewerImageSource(const std::string& source, F32 area)
{
    if (!mViewerImages || !std::isfinite(area) || area <= 0.f) return false;
    try
    {
        const auto divider = source.rfind('/');
        if (divider == std::string::npos) return false;
        auto found = mViewerImages->images.find(source.substr(0, divider));
        if (found == mViewerImages->images.end() || found->second.source != source || found->second.uiRefused) return false;
        found->second.lastUsed = LLTimer::getTotalSeconds();
        found->second.area = std::max(found->second.area, area);
        return true;
    }
    catch (const std::bad_alloc&) { return false; }
}

bool SSRmlUiAtlas::syncViewerImages()
{
    if (!mViewerImages) return false;
    auto& pool = *mViewerImages;
    const U32 frame = LLFrameTimer::getFrameCount();
    if (pool.seenFrame && pool.frame == frame) return pool.changed;
    pool.seenFrame = true; pool.frame = frame; pool.changed = pool.pendingChange; pool.pendingChange = false;
    const F64 now = LLTimer::getTotalSeconds();
    // The pictures still on their way: their demand and a bind every frame, which moves each upload on
    // (the UI texture cache retires prepared work not bound in the last frame).
    pool.waiting.sweep(now, ViewerImages::kWaitingKeep, [](LLPointer<LLViewerTexture>& texture, F32 area)
    {
        if (texture.isNull()) return;
        texture->addTextureStats(area);
        VkImage image = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; VkExtent2D extent{};
        uint32_t id = 0;
        (void)bindViewerImage(texture.get(), image, view, extent, id);
    });
    for (auto it = pool.images.begin(); it != pool.images.end();)
    {
        auto& entry = it->second;
        VkImage image = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; VkExtent2D extent{};
        uint32_t id = 0;
        const bool alive = entry.texture.notNull() &&
            bindViewerImage(entry.texture.get(), image, view, extent, id) &&
            image == entry.image && view == entry.view && id == entry.id &&
            extent.width == entry.extent.width && extent.height == entry.extent.height;
        if (alive && now - entry.lastUsed < 30.0)
        { entry.texture->addTextureStats(entry.area); ++it; continue; }
        Rml::ReleaseTexture(entry.source);
        it = pool.images.erase(it);
        pool.changed = true;
    }
    if (now >= pool.nextSummary)
    {
        if (pool.nextSummary > 0 && (pool.refusedFull || pool.evicted || pool.waiting.size()))
            LL_INFOS("RmlUi") << "UI pictures (last minute): shown " << pool.images.size() << "/" << ViewerImages::kLimit
                              << ", uploading " << pool.waiting.size() << "/" << ViewerImages::kWaiting
                              << ", evicted " << pool.evicted << ", refused (all on screen) " << pool.refusedFull << LL_ENDL;
        // the ones still uploading: which, and how far their download got (a picture that never arrives)
        int listed = 0;
        pool.waiting.each([&](const LLPointer<LLViewerTexture>& tp, double)
        {
            if (tp.isNull() || listed++ >= 4) return;
            LLViewerTexture* t = const_cast<LLViewerTexture*>(tp.get()); // (the getters are not const)
            LL_INFOS("RmlUi") << "UI picture waiting: " << t->getID() << " discard " << t->getDiscardLevel()
                              << " full " << t->getFullWidth() << "x" << t->getFullHeight()
                              << " missing " << t->isMissingAsset() << " boost " << t->getBoostLevel() << LL_ENDL;
        });
        pool.nextSummary = now + 60.0;
        pool.refusedFull = pool.evicted = 0;
    }
    return pool.changed;
}

SSRmlUiAtlas& SSRmlUiAtlas::instance()
{
    static SSRmlUiAtlas atlas;
    return atlas;
}

void SSRmlUiAtlas::attach(SSRmlUiVK& backend)
{
    reset();
    mBackend = &backend;
    // Created now (not when RmlUi first samples it), so images can be packed while styles
    // are computed. Refused: every lookup fails and the LLView renderer stays in charge.
    mTexture = backend.createAtlas(kSize, kSize);
    if (!mTexture)
        LL_WARNS("RmlUi") << "Skin image atlas refused; classic RmlUi presentation disabled" << LL_ENDL;
    backend.setNamedTextureSource([this](SSRmlUiVK& vk, Rml::Vector2i& size, const Rml::String& name) { return source(vk, size, name); });
}

Rml::TextureHandle SSRmlUiAtlas::source(SSRmlUiVK& vk, Rml::Vector2i& size, const Rml::String& name)
{
    if (name.compare(0, 6, "llext:") == 0)
    {
        for (const auto& [prefix, fn] : mPrefixed)
            if (name.compare(0, prefix.size(), prefix) == 0)
                return fn(vk, size, name);
        if (mViewerImages && name.starts_with("llext:viewer/"))
        {
            const auto divider = name.rfind('/');
            auto found = mViewerImages->images.find(name.substr(0, divider));
            if (found == mViewerImages->images.end() || found->second.source != name) return 0;
            auto& entry = found->second;
            const auto handle = vk.externalTexture(entry.image, entry.view, entry.extent.width, entry.extent.height, true);
            if (handle) size = {int(entry.extent.width), int(entry.extent.height)};
            else
            { entry.uiRefused = true; entry.refusedAt = LLTimer::getTotalSeconds(); mViewerImages->pendingChange = true; }
            return handle;
        }
        return mExternal ? mExternal(vk, size, name) : 0;
    }
    if (name != "llui:atlas" || !mTexture)
        return 0;
    size = { int(kSize), int(kSize) };
    if (&vk == mBackend)
        return mTexture;
    for (const Mirror& m : mMirrors)
        if (m.backend == &vk)
            return m.texture;
    return 0;
}

bool SSRmlUiAtlas::attachMirror(SSRmlUiVK& backend)
{
    if (!mBackend || !mTexture || &backend == mBackend)
        return false;
    detachMirror(backend);
    uint32_t w = 0, h = 0;
    const uint8_t* page = mBackend->atlasPixels(mTexture, w, h);
    if (!page || w != kSize || h != kSize)
        return false;
    const Rml::TextureHandle texture = backend.createAtlas(kSize, kSize);
    // (one full upload of the page as packed so far; later regions follow in mirrorRegion)
    if (!texture || !backend.updateTexture(texture, 0, 0, kSize, kSize, page, kSize * 4))
        return false;
    try
    {
        mMirrors.push_back({ &backend, texture });
    }
    catch (const std::bad_alloc&)
    {
        return false;
    }
    backend.setNamedTextureSource([this](SSRmlUiVK& vk, Rml::Vector2i& size, const Rml::String& name) { return source(vk, size, name); });
    return true;
}

void SSRmlUiAtlas::detachMirror(SSRmlUiVK& backend)
{
    mMirrors.erase(std::remove_if(mMirrors.begin(), mMirrors.end(), [&](const Mirror& m) { return m.backend == &backend; }),
                   mMirrors.end());
}

void SSRmlUiAtlas::mirrorRegion(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint8_t* rgba, uint32_t strideBytes)
{
    for (const Mirror& m : mMirrors)
        if (!m.backend->updateTexture(m.texture, x, y, w, h, rgba, strideBytes))
            LL_WARNS_ONCE("RmlUi") << "A pop-out window's copy of the skin atlas refused a region" << LL_ENDL;
}

void SSRmlUiAtlas::registerDecorator()
{
    // One instancer per RmlUi session, never per process: a GPU-loss recovery shuts RmlUi down and
    // initialises it again, and a process-lifetime instancer kept the first session's (freed)
    // property parsers (ssrmluisession.h).
    ssrmlui::registerSessionDecorator<LLImageDecoratorInstancer>("llimage");
    ssrmlui::registerSessionDecorator<LLSegmentDecoratorInstancer>("llsegment");
}

void SSRmlUiAtlas::forgetDevice()
{
    // No RmlUi call: the poisoned runtime is left inert (ssrmluihost.cpp). Only the Vulkan
    // handles of the retired device go, so nothing can hand them to a later backend.
    mViewerImages.reset();
    mBackend = nullptr;
    mTexture = 0;
    mMirrors.clear();
}

void SSRmlUiAtlas::reset()
{
    if (mViewerImages)
        for (const auto& [key, entry] : mViewerImages->images) Rml::ReleaseTexture(entry.source);
    mViewerImages.reset();
    mBackend = nullptr;
    mTexture = 0;
    mMirrors.clear();
    mShelves.clear();
    mEntries.clear();
    mVectorSizes.clear();
    mVectorUsed = 0;
    mNextY = mUsed = mRefused = 0;
}

bool SSRmlUiAtlas::pack(uint32_t w, uint32_t h, uint32_t& x, uint32_t& y)
{
    // Shelf packer: first shelf of a similar height with room, else a new shelf.
    for (Shelf& s : mShelves)
        if (h <= s.h && h * 4 >= s.h * 3 && s.x + w <= kSize)
        {
            x = s.x;
            y = s.y;
            s.x += w;
            return true;
        }
    if (mNextY + h > kSize || w > kSize)
        return false;
    mShelves.push_back({ mNextY, h, w });
    x = 0;
    y = mNextY;
    mNextY += h;
    return true;
}

bool SSRmlUiAtlas::place(const LLImageRaw& raw, Entry& entry)
{
    const uint32_t w = raw.getWidth(), h = raw.getHeight(), c = raw.getComponents();
    uint32_t       ax = 0, ay = 0;
    if (!w || !h || w > kMaxImage || h > kMaxImage || c < 1 || c > 4 || !pack(w + 2 * kPad, h + 2 * kPad, ax, ay))
        return false;
    // Premultiplied RGBA, top-down rows (LLImageRaw is bottom-up), with the edge texels
    // extruded into the padding.
    const uint32_t       pw = w + 2 * kPad, ph = h + 2 * kPad;
    std::vector<uint8_t> px(size_t(pw) * ph * 4);
    const U8*            src = raw.getData();
    for (uint32_t py = 0; py < ph; ++py)
        for (uint32_t pxi = 0; pxi < pw; ++pxi)
        {
            const uint32_t sx = uint32_t(std::clamp<int>(int(pxi) - int(kPad), 0, int(w) - 1));
            const uint32_t sy = uint32_t(std::clamp<int>(int(py) - int(kPad), 0, int(h) - 1));
            const U8*      s  = src + (size_t(h - 1 - sy) * w + sx) * c;
            U8             r, g, b, a;
            if (c >= 3) { r = s[0]; g = s[1]; b = s[2]; a = c == 4 ? s[3] : 255; }
            else        { r = g = b = s[0]; a = c == 2 ? s[1] : 255; }
            U8* d = &px[(size_t(py) * pw + pxi) * 4];
            d[0]  = U8((r * a + 127) / 255);
            d[1]  = U8((g * a + 127) / 255);
            d[2]  = U8((b * a + 127) / 255);
            d[3]  = a;
        }
    if (!mBackend->updateTexture(mTexture, ax, ay, pw, ph, px.data(), pw * 4))
        return false;
    mirrorRegion(ax, ay, pw, ph, px.data(), pw * 4);
    entry.x  = uint16_t(ax + kPad);
    entry.y  = uint16_t(ay + kPad);
    entry.w  = uint16_t(w);
    entry.h  = uint16_t(h);
    entry.ok = true;
    mUsed += pw * ph;
    return true;
}

const SSRmlUiAtlas::Entry* SSRmlUiAtlas::findVector(const LLUIImage* image, uint32_t pixelW, uint32_t pixelH)
{
    const LLUIImage::VectorSpec* spec = image ? image->getVectorSpec() : nullptr;
    if (!spec || !mBackend || !mTexture || !pixelW || !pixelH || pixelW > kMaxImage || pixelH > kMaxImage)
        return nullptr;
    try
    {
        const std::string key = image->getName() + "@" + std::to_string(pixelW) + "x" + std::to_string(pixelH);
        if (auto it = mEntries.find(key); it != mEntries.end())
            return it->second.ok ? &it->second : nullptr;
        // Bounded: a few sizes per icon and a quarter of the atlas for all rasters.
        uint32_t& sizes = mVectorSizes[image->getName()];
        Entry     entry;
        if (sizes < kVectorSizesPerImage && mVectorUsed + (pixelW + 2) * (pixelH + 2) <= kVectorBudget)
        {
            LLPointer<LLImageRaw> raw = LLUIImageList::getInstance()->rasterizeVectorRaw(*spec, S32(pixelW), S32(pixelH));
            if (raw.notNull() && place(*raw, entry))
            {
                ++sizes;
                mVectorUsed += (pixelW + 2) * (pixelH + 2);
            }
        }
        auto res = mEntries.emplace(key, entry);
        return res.first->second.ok ? &res.first->second : nullptr;
    }
    catch (const std::bad_alloc&)
    {
        return nullptr;
    }
}

const SSRmlUiAtlas::Entry* SSRmlUiAtlas::find(const std::string& name)
{
    auto it = mEntries.find(name);
    if (it != mEntries.end())
        return it->second.ok ? &it->second : nullptr;
    LLUIImagePtr image = LLUI::getUIImage(name);
    return image.notNull() && image->getName() == name ? find(image.get()) : nullptr;
}

const SSRmlUiAtlas::Entry* SSRmlUiAtlas::find(const LLUIImage* image)
{
    if (!image)
        return nullptr;
    const std::string& name = image->getName();
    auto               it   = mEntries.find(name);
    if (it != mEntries.end())
        return it->second.ok ? &it->second : nullptr;
    if (!mBackend || !mTexture)
        return nullptr; // the atlas texture is created when the first document loads
    Entry entry;
    try
    {
        auto* fetched = dynamic_cast<const LLViewerFetchedTexture*>(image->getImage().get());
        std::string path = fetched ? fetched->getUrl() : std::string();
        if (path.compare(0, 7, "file://") == 0)
            path.erase(0, 7);
        LLPointer<LLImageFormatted> file = path.empty() ? nullptr : LLImageFormatted::createFromExtension(path);
        LLPointer<LLImageRaw>       raw  = new LLImageRaw();
        if (file.notNull() && file->load(path) && file->decode(raw, 0.f) && place(*raw, entry))
            entry.scale = SSRmlUiClassicAccess::scaleRegion(image);
    }
    catch (const std::bad_alloc&)
    {
        entry.ok = false; // refused, cached below; the caller falls back
    }
    if (!entry.ok)
        ++mRefused;
    try
    {
        auto res = mEntries.emplace(name, entry);
        return res.first->second.ok ? &res.first->second : nullptr;
    }
    catch (const std::bad_alloc&)
    {
        return nullptr;
    }
}

void SSRmlUiAtlas::setExternalSource(const std::string& prefix, ExternalSource source)
{
    for (auto it = mPrefixed.begin(); it != mPrefixed.end(); ++it)
        if (it->first == prefix)
        {
            if (source)
                it->second = std::move(source);
            else
                mPrefixed.erase(it);
            return;
        }
    if (source)
        mPrefixed.emplace_back(prefix, std::move(source));
}
