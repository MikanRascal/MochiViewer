// <psplot>: Photo Studio's live drawings (#1669) -- the tone curve and split tone graphs, the colour wheels' faces, the
// scopes -- each ONE piece of geometry. The page hands the view a mesh in dp (slphotostudiopage.h); the element
// rebuilds its RmlUi geometry only when the mesh differs, and nothing else of the document is dirtied (no layout, no
// style), so a scope's new sample costs a mesh build. RmlUi headers only: the viewer and the lab share it.
#pragma once

#include "ssrmluisession.h"
#include "slphotostudiopage.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/RenderManager.h>

#include <cstddef>
#include <utility>

namespace slps
{
class PlotElement final : public Rml::Element
{
public:
    explicit PlotElement(const Rml::String& name) : Rml::Element(name) {}
    // True when the mesh differed (rebuilt at the next render).
    bool setMesh(Mesh mesh)
    {
        if (mesh == mMesh)
            return false;
        mMesh = std::move(mesh);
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
        if (mMesh.vertices.empty() || mMesh.indices.empty())
        {
            mGeometry = Rml::Geometry();
            return;
        }
        const float dp = GetContext() ? GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        Rml::Mesh mesh;
        mesh.vertices.reserve(mMesh.vertices.size());
        for (const Vertex& v : mMesh.vertices)
        {
            const Rml::Colourb c(v.r, v.g, v.b, v.a);
            mesh.vertices.push_back({ Rml::Vector2f(v.x * dp, v.y * dp), c.ToPremultiplied(), Rml::Vector2f(0.f, 0.f) });
        }
        mesh.indices.assign(mMesh.indices.begin(), mMesh.indices.end());
        mGeometry = GetRenderManager() ? GetRenderManager()->MakeGeometry(std::move(mesh)) : Rml::Geometry();
    }
    Mesh mMesh;
    Rml::Geometry mGeometry;
    bool mDirty = true;
    size_t mBuilds = 0;
};

// Registered for the current RmlUi session (ssrmluisession.h); a second call in one session keeps the first.
inline void registerPlotElement()
{
    ssrmlui::registerSessionElement<Rml::ElementInstancerGeneric<PlotElement>>("psplot");
}
} // namespace slps
