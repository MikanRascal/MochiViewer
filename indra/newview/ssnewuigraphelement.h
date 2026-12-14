// <slgraph>: a Settings graph drawn as ONE piece of geometry. Shared by the native viewer and
// the standalone render / cost fixture.
//
// The Performance page used to draw each graph with ~80-160 retained 100 dp divs (one per line
// segment, plus 82 spike marks on the frame graph), each placed by a transform string: ~650
// SetProperty("transform") parses per refresh, plus ~1000 absolutely positioned boxes in every
// document layout. Here a graph is one element: the controller hands it the polylines and the
// spike bars in dp; it rebuilds one mesh when they changed and renders it. Nothing else of the
// document is dirtied (no layout, no style), so a graph update costs a mesh build.
#pragma once
#include "ssnewuisettingsmodel.h"
#include "ssrmluisession.h"
#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/FontEngineInterface.h>
#include <RmlUi/Core/FontMetrics.h>
#include <RmlUi/Core/TextShapingContext.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/RenderManager.h>
#include <cmath>
#include <utility>
#include <vector>
namespace sssettings
{
class GraphElement final : public Rml::Element
{
public:
    // A stroke in dp: a polyline (points; a NaN x breaks it) or vertical bars (pairs top, bottom).
    struct Stroke
    {
        std::vector<Rml::Vector2f> points;
        Rml::Colourb colour{ 255, 255, 255, 255 };
        float width = 1.5f;   // dp
        bool bars = false;
        bool operator==(const Stroke& o) const
        {
            return bars == o.bars && width == o.width && colour == o.colour && points == o.points;
        }
    };
    explicit GraphElement(const Rml::String& tag) : Rml::Element(tag) {}
    // True when the strokes differed and the mesh will be rebuilt at the next render.
    bool setStrokes(std::vector<Stroke> strokes)
    {
        if (strokes == mStrokes)
            return false;
        mStrokes = std::move(strokes);
        mDirty = true;
        return true;
    }
    size_t meshBuilds() const { return mBuilds; }
protected:
    void OnResize() override { mDirty = true; }
    void OnRender() override
    {
        if (mDirty)
            rebuild();
        if (mGeometry)
            mGeometry.Render(GetAbsoluteOffset(Rml::BoxArea::Content));
    }
private:
    void rebuild()
    {
        mDirty = false;
        ++mBuilds;
        Rml::Mesh mesh;
        const float dp = GetContext() ? GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        const auto quad = [&](Rml::Vector2f a, Rml::Vector2f b, Rml::Vector2f c, Rml::Vector2f d, Rml::ColourbPremultiplied colour)
        {
            const int base = int(mesh.vertices.size());
            for (const auto& p : { a, b, c, d })
                mesh.vertices.push_back({ p, colour, { 0.f, 0.f } });
            for (int index : { 0, 1, 2, 0, 2, 3 })
                mesh.indices.push_back(base + index);
        };
        for (const auto& stroke : mStrokes)
        {
            const auto colour = stroke.colour.ToPremultiplied();
            const float half = stroke.width * dp * .5f;
            if (stroke.bars)
            {
                for (size_t i = 0; i + 1 < stroke.points.size(); i += 2)
                {
                    const Rml::Vector2f top = stroke.points[i] * dp, bottom = stroke.points[i + 1] * dp;
                    quad({ top.x - half, top.y }, { top.x + half, top.y }, { bottom.x + half, bottom.y },
                        { bottom.x - half, bottom.y }, colour);
                }
                continue;
            }
            for (size_t i = 0; i + 1 < stroke.points.size(); ++i)
            {
                const Rml::Vector2f a = stroke.points[i] * dp, b = stroke.points[i + 1] * dp;
                if (!std::isfinite(a.x) || !std::isfinite(b.x))
                    continue;
                Rml::Vector2f d = b - a;
                const float length = std::sqrt(d.x * d.x + d.y * d.y);
                if (!(length > 0.f))
                    continue;
                const Rml::Vector2f n{ -d.y / length * half, d.x / length * half };
                quad(a + n, b + n, b - n, a - n, colour);
            }
        }
        mGeometry = mesh.vertices.empty() ? Rml::Geometry() : GetRenderManager()->MakeGeometry(std::move(mesh));
    }
    std::vector<Stroke> mStrokes;
    Rml::Geometry mGeometry;
    bool mDirty = true;
    size_t mBuilds = 0;
};
// <sllive>: a one-line live value (a reading, a pass time, a memory size) drawn from its own
// glyph meshes. Its box comes from CSS (a fixed width and height), so a new value never dirties
// the document layout -- an RmlUi text change re-lays out the WHOLE document (~2-3 ms for the
// Performance page), and these values change several times a second. Left / right / centre
// follow text-align; the text is vertically centred in the box. No wrapping, no ellipsis: size
// the box for the longest value.
class LiveTextElement final : public Rml::Element
{
public:
    explicit LiveTextElement(const Rml::String& tag) : Rml::Element(tag) {}
    bool setText(const std::string& text)
    {
        if (text == mText)
            return false;
        mText = text;
        mDirty = true;
        return true;
    }
    // Left inset in dp (tree depth, memory sub-rows): moves the glyphs, not the box.
    bool setIndent(float dp)
    {
        if (dp == mIndent)
            return false;
        mIndent = dp;
        mDirty = true;
        return true;
    }
    const std::string& text() const { return mText; }
    size_t meshBuilds() const { return mBuilds; }
protected:
    void OnResize() override { mDirty = true; }
    void OnPropertyChange(const Rml::PropertyIdSet& changed) override
    {
        Rml::Element::OnPropertyChange(changed);
        mDirty = true;   // colour, font, alignment (rare: theme or class changes)
    }
    void OnRender() override
    {
        const auto face = GetFontFaceHandle();
        if (!face)
            return;
        auto* engine = Rml::GetFontEngineInterface();
        if (mDirty || engine->GetVersion(face) != mFontVersion)
            rebuild(face, engine);
        const auto offset = GetAbsoluteOffset(Rml::BoxArea::Content);
        for (const auto& [geometry, texture] : mMeshes)
            geometry.Render(offset, texture);
    }
private:
    void rebuild(Rml::FontFaceHandle face, Rml::FontEngineInterface* engine)
    {
        mDirty = false;
        mFontVersion = engine->GetVersion(face);
        ++mBuilds;
        mMeshes.clear();
        if (mText.empty())
            return;
        const auto& computed = GetComputedValues();
        const Rml::TextShapingContext shaping{ computed.language(), computed.direction(), computed.font_kerning(), computed.letter_spacing() };
        const auto& metrics = engine->GetFontMetrics(face);
        const auto size = GetBox().GetSize(Rml::BoxArea::Content);
        const float width = float(engine->GetStringWidth(face, mText, shaping));
        const float dpr = GetContext() ? GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        float x = mIndent * dpr;
        if (computed.text_align() == Rml::Style::TextAlign::Right)
            x = size.x - width;
        else if (computed.text_align() == Rml::Style::TextAlign::Center)
            x = (size.x - width) * .5f;
        const float baseline = std::round((size.y + metrics.ascent - metrics.descent) * .5f);
        Rml::TexturedMeshList meshes;
        engine->GenerateString(*GetRenderManager(), face, 0, mText, { std::round(x), baseline },
            computed.color().ToPremultiplied(), computed.opacity(), shaping, meshes);
        for (auto& m : meshes)
            if (m.mesh)
                mMeshes.emplace_back(GetRenderManager()->MakeGeometry(std::move(m.mesh)), m.texture);
    }
    std::string mText;
    float mIndent = 0.f;
    std::vector<std::pair<Rml::Geometry, Rml::Texture>> mMeshes;
    int mFontVersion = -1;
    bool mDirty = true;
    size_t mBuilds = 0;
};
// A family card's strokes: its traces through the bucket means, then the spike bars.
// colour(key) returns the legend key's colour ("0", "1", "spike"), so the theme decides.
template <class Colour>
std::vector<GraphElement::Stroke> graphStrokes(const Family& f, const std::vector<Point> (&points)[2], double ceiling,
    float width, float height, Colour colour)
{
    std::vector<GraphElement::Stroke> strokes;
    for (int trace = 0; trace < (*f.second ? 2 : 1); ++trace)
    {
        GraphElement::Stroke s;
        s.colour = colour(trace ? "1" : "0");
        for (const auto& v : polyline(points[trace], ceiling, width, height))
            s.points.push_back({ float(v.x), float(v.y) });
        strokes.push_back(std::move(s));
    }
    if (f.spikes)
    {
        GraphElement::Stroke bars;
        bars.bars = true;
        bars.width = 2.f;
        bars.colour = colour("spike");
        for (const auto& v : spikeBars(points[0], ceiling, width, height))
            bars.points.push_back({ float(v.x), float(v.y) });
        strokes.push_back(std::move(bars));
    }
    return strokes;
}
// Call after every Rml::Initialise (viewer: SSRmlUiHost; fixture: after Rml::Initialise); the
// instancers live for that RmlUi session (ssrmluisession.h).
inline void registerGraphElement()
{
    ssrmlui::registerSessionElement<Rml::ElementInstancerGeneric<GraphElement>>("slgraph");
    ssrmlui::registerSessionElement<Rml::ElementInstancerGeneric<LiveTextElement>>("sllive");
}
} // namespace sssettings
