// Native pictures: fixed geometry, with an antialiased circular avatar edge.
// Shared by the viewer and actual-RmlUi software renderer. No rounded clip mask
// or full-screen intermediate is allocated per avatar.
#pragma once

#include "ssnewuiimagepreviewrules.h"
#include "ssrmluisession.h"

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Decorator.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/MeshUtilities.h>
#include <RmlUi/Core/PropertyDefinition.h>
#include <RmlUi/Core/PropertyDictionary.h>
#include <RmlUi/Core/RenderBox.h>
#include <RmlUi/Core/RenderManager.h>
#include <algorithm>
#include <cmath>
#include <new>

namespace ssnewui::detail
{
class NativeImageDecorator final : public Rml::Decorator
{
    bool mRound = true;
    float mAspect = 0.f;
public:
    bool init(Rml::Texture texture, bool round, float aspect = 0.f) { mRound = round; mAspect = std::isfinite(aspect) && aspect > 0.f ? std::clamp(aspect, 1.f/4096.f, 4096.f) : 0.f; return AddTexture(texture) >= 0; }
    Rml::DecoratorDataHandle GenerateElementData(Rml::Element* element, Rml::BoxArea area) const override
    {
        try
        {
            constexpr int segments = 32;
            const auto box = element->GetRenderBox(area);
            const auto size = box.GetFillSize();
            const auto origin = box.GetFillOffset();
            const float radius = std::min(size.x, size.y) * .5f;
            if (!(radius > 0.f) || !std::isfinite(radius)) return INVALID_DECORATORDATAHANDLE;
            const auto color = element->GetComputedValues().image_color().ToPremultiplied(element->GetComputedValues().opacity());
            const Rml::Vector2f center = origin + size * .5f;
            const auto dimensions = GetTexture().GetDimensions();
            if (dimensions.x <= 0 || dimensions.y <= 0) return INVALID_DECORATORDATAHANDLE;
            Rml::Vector2f uvRange{1.f, 1.f};
            const float imageAspect = mAspect > 0.f ? mAspect : float(dimensions.x) / float(dimensions.y);
            const float boxAspect = mRound ? 1.f : size.x / size.y;
            if (imageAspect > boxAspect) uvRange.x = boxAspect / imageAspect;
            else uvRange.y = imageAspect / boxAspect;
            Rml::Mesh mesh;
            if (!mRound)
            {
                // Inline screenshots/photos keep every pixel; avatars alone use
                // a centred crop. Letterboxing never samples a white fallback.
                auto fitted = size;
                if (imageAspect > boxAspect) fitted.y = size.x / imageAspect;
                else fitted.x = size.y * imageAspect;
                Rml::MeshUtilities::GenerateQuad(mesh, origin + (size - fitted) * .5f, fitted, color,
                    {0.f, 0.f}, {1.f, 1.f});
            }
            else
            {
            mesh.vertices.reserve(1 + segments * 2); mesh.indices.reserve(segments * 9);
            mesh.vertices.push_back({center, color, {.5f, .5f}});
            for (int segment = 0; segment < segments; ++segment)
            {
                const float angle = float(segment) * (6.28318530718f / float(segments));
                const Rml::Vector2f direction{std::cos(angle), std::sin(angle)};
                const float inner = std::max(0.f, radius - .75f);
                mesh.vertices.push_back({center + direction * inner, color, Rml::Vector2f{.5f,.5f} + Rml::Vector2f{direction.x * uvRange.x, direction.y * uvRange.y} * (inner / (2.f * radius))});
                mesh.vertices.push_back({center + direction * radius, {0,0,0,0}, Rml::Vector2f{.5f,.5f} + Rml::Vector2f{direction.x * uvRange.x, direction.y * uvRange.y} * .5f});
                const int current = 1 + 2 * segment, next = 1 + 2 * ((segment + 1) % segments);
                for (int index : {0, current, next, current, current + 1, next + 1, current, next + 1, next})
                    mesh.indices.push_back(index);
            }
            }
            auto* geometry = new (std::nothrow) Rml::Geometry(element->GetRenderManager()->MakeGeometry(std::move(mesh)));
            return geometry ? reinterpret_cast<Rml::DecoratorDataHandle>(geometry) : INVALID_DECORATORDATAHANDLE;
        }
        catch (const std::bad_alloc&) { return INVALID_DECORATORDATAHANDLE; }
    }
    void ReleaseElementData(Rml::DecoratorDataHandle data) const override { delete reinterpret_cast<Rml::Geometry*>(data); }
    void RenderElement(Rml::Element* element, Rml::DecoratorDataHandle data) const override
    {
        const auto dimensions = GetTexture().GetDimensions();
        if (dimensions.x <= 0 || dimensions.y <= 0) return; // never submit an untextured white picture
        reinterpret_cast<Rml::Geometry*>(data)->Render(element->GetAbsoluteOffset(Rml::BoxArea::Border), GetTexture());
    }
};

class NativeImageDecoratorInstancer final : public Rml::DecoratorInstancer
{
    Rml::PropertyId mSource, mAspect;
    bool mRound;
public:
    explicit NativeImageDecoratorInstancer(bool round) : mRound(round)
    {
        mSource = RegisterProperty("source", "").AddParser("string").GetId();
        mAspect = RegisterProperty("aspect", "0").AddParser("number").GetId();
        RegisterShorthand("decorator", "source, aspect", Rml::ShorthandType::FallThrough);
    }
    Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String&, const Rml::PropertyDictionary& properties,
        const Rml::DecoratorInstancerInterface& instancerInterface) override
    {
        try
        {
            const auto* property = properties.GetProperty(mSource);
            if (!property) return {};
            std::string source = property->Get<Rml::String>();
            if (source.size() >= 2 && (source.front() == '\'' || source.front() == '"') && source.back() == source.front())
                source = source.substr(1, source.size() - 2);
            if (source.empty()) return {};
            const auto texture = instancerInterface.GetTexture(source);
            const auto dimensions = texture.GetDimensions();
            if (dimensions.x <= 0 || dimensions.y <= 0) return {};
            auto decorator = Rml::MakeShared<NativeImageDecorator>();
            const auto* aspect = properties.GetProperty(mAspect);
            return decorator->init(texture, mRound, aspect ? aspect->Get<float>() : 0.f) ? decorator : nullptr;
        }
        catch (const std::bad_alloc&) { return {}; }
    }
};

// #703 The chat image preview's picture (ssnewuiimagepreview.cpp): llpicture('<source>' <width> <height>), the
// image's own size in pixels (its texture may be stretched to a power of two). Fitted in the element's box
// (ssimage::fit: its aspect kept, never past one image pixel per dp), centred, on a checker of the element's text
// colour (its transparent parts show; ssimage::checkerSquare) drawn only behind the picture. Two geometries, no
// clip and no layer.
class PictureDecorator final : public Rml::Decorator
{
    int mW = 0, mH = 0;
    struct Data
    {
        Rml::Geometry checker, picture;
    };
public:
    bool init(Rml::Texture texture, int w, int h) { mW = w; mH = h; return w > 0 && h > 0 && AddTexture(texture) >= 0; }
    Rml::DecoratorDataHandle GenerateElementData(Rml::Element* element, Rml::BoxArea area) const override
    {
        try
        {
            const auto box = element->GetRenderBox(area);
            const Rml::Vector2f size = box.GetFillSize(), origin = box.GetFillOffset();
            const float dp = element->GetContext() ? element->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
            const auto dimensions = GetTexture().GetDimensions();
            if (dimensions.x <= 0 || dimensions.y <= 0 || !(dp > 0.f)) return INVALID_DECORATORDATAHANDLE;
            const ssimage::Size fitted = ssimage::fit(mW, mH, size.x / dp, size.y / dp);
            if (!(fitted.w > 0.f) || !(fitted.h > 0.f)) return INVALID_DECORATORDATAHANDLE;
            const Rml::Vector2f pictureSize{ std::round(fitted.w * dp), std::round(fitted.h * dp) };
            const Rml::Vector2f at = origin + Rml::Vector2f{ std::round((size.x - pictureSize.x) * .5f), std::round((size.y - pictureSize.y) * .5f) };
            const auto& computed = element->GetComputedValues();
            // the checker: every other square in the text colour at 9 % over whatever is under the element
            Rml::Colourb ink = computed.color();
            ink.alpha        = Rml::byte(float(ink.alpha) * .09f * computed.opacity());
            const Rml::ColourbPremultiplied square = ink.ToPremultiplied();
            const float q = std::round(ssimage::checkerSquare(fitted.w, fitted.h) * dp);
            Rml::Mesh checker;
            for (float y = 0.f, row = 0.f; y < pictureSize.y; y += q, row += 1.f)
                for (float x = std::fmod(row, 2.f) * q; x < pictureSize.x; x += 2.f * q)
                    Rml::MeshUtilities::GenerateQuad(checker, at + Rml::Vector2f{ x, y },
                                                     { std::min(q, pictureSize.x - x), std::min(q, pictureSize.y - y) }, square);
            Rml::Mesh picture;
            Rml::MeshUtilities::GenerateQuad(picture, at, pictureSize, computed.image_color().ToPremultiplied(computed.opacity()),
                                             { 0.f, 0.f }, { 1.f, 1.f });
            auto* data = new (std::nothrow) Data{ element->GetRenderManager()->MakeGeometry(std::move(checker)),
                                                  element->GetRenderManager()->MakeGeometry(std::move(picture)) };
            return data ? reinterpret_cast<Rml::DecoratorDataHandle>(data) : INVALID_DECORATORDATAHANDLE;
        }
        catch (const std::bad_alloc&) { return INVALID_DECORATORDATAHANDLE; }
    }
    void ReleaseElementData(Rml::DecoratorDataHandle data) const override { delete reinterpret_cast<Data*>(data); }
    void RenderElement(Rml::Element* element, Rml::DecoratorDataHandle handle) const override
    {
        const auto dimensions = GetTexture().GetDimensions();
        if (dimensions.x <= 0 || dimensions.y <= 0) return; // never an untextured white picture
        auto* data = reinterpret_cast<Data*>(handle);
        const Rml::Vector2f offset = element->GetAbsoluteOffset(Rml::BoxArea::Border);
        data->checker.Render(offset);
        data->picture.Render(offset, GetTexture());
    }
};

class PictureDecoratorInstancer final : public Rml::DecoratorInstancer
{
    Rml::PropertyId mSource, mW, mH;
public:
    PictureDecoratorInstancer()
    {
        mSource = RegisterProperty("source", "").AddParser("string").GetId();
        mW      = RegisterProperty("width", "0").AddParser("number").GetId();
        mH      = RegisterProperty("height", "0").AddParser("number").GetId();
        RegisterShorthand("decorator", "source, width, height", Rml::ShorthandType::FallThrough);
    }
    Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String&, const Rml::PropertyDictionary& properties,
        const Rml::DecoratorInstancerInterface& instancerInterface) override
    {
        try
        {
            const auto* property = properties.GetProperty(mSource);
            const auto* w = properties.GetProperty(mW);
            const auto* h = properties.GetProperty(mH);
            if (!property || !w || !h) return {};
            std::string source = property->Get<Rml::String>();
            if (source.size() >= 2 && (source.front() == '\'' || source.front() == '"') && source.back() == source.front())
                source = source.substr(1, source.size() - 2);
            if (source.empty()) return {};
            const auto texture = instancerInterface.GetTexture(source);
            const auto dimensions = texture.GetDimensions();
            if (dimensions.x <= 0 || dimensions.y <= 0) return {};
            auto decorator = Rml::MakeShared<PictureDecorator>();
            return decorator->init(texture, int(w->Get<float>()), int(h->Get<float>())) ? decorator : nullptr;
        }
        catch (const std::bad_alloc&) { return {}; }
    }
};
}

namespace ssnewui
{
// After Rml::Initialise, in every RmlUi session (ssrmluisession.h: never a process-lifetime instancer).
inline void registerNativeImageDecorators()
{
    ssrmlui::registerSessionDecorator<detail::NativeImageDecoratorInstancer>("llavatar", true);
    ssrmlui::registerSessionDecorator<detail::NativeImageDecoratorInstancer>("llphoto", false);
    ssrmlui::registerSessionDecorator<detail::PictureDecoratorInstancer>("llpicture"); // the chat image preview
}
}
