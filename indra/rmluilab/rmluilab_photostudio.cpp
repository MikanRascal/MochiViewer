// #1669 Photo Studio's native window offscreen (CPU only, Mesa llvmpipe; scripts/ui/photo_studio_render.py builds and
// runs it). The document, its data model and its binding are the viewer's (newview/slphotostudiodoc.h), the plots the
// viewer's element (slphotostudioplot.h), the rows the catalog's (slphotostudiocatalog.h) with sample values: what the
// viewer shows, laid out for review without the viewer. Scenes: four / two / one panes, a pane out in its window with
// the History and the Scopes window, the popups, the light theme.
#include "ssnewuikitstyle.h"
#include "rmluilab_newui.h"
#include "slphotostudiocatalog.h"
#include "slphotostudiodoc.h"
#include "slphotostudioplot.h"

#include "RmlUi_Renderer_GL3.h"
#include <RmlUi/Core.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include "RmlUi_Include_GL3.h"
#include <png.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
void require(bool ok, const char* message)
{
    if (!ok)
        throw std::runtime_error(message);
}
class Renderer final : public RenderInterface_GL3
{
public:
    std::filesystem::path iconDirectory;

private:
    Rml::TextureHandle LoadTexture(Rml::Vector2i& size, const Rml::String& source) override
    {
        png_image image{};
        image.version = PNG_IMAGE_VERSION;
        const auto file = iconDirectory / std::filesystem::path(source).filename();
        if (!png_image_begin_read_from_file(&image, file.c_str()))
            return 0;
        image.format = PNG_FORMAT_RGBA;
        std::vector<unsigned char> bytes(PNG_IMAGE_SIZE(image));
        if (!png_image_finish_read(&image, nullptr, bytes.data(), 0, nullptr))
        {
            png_image_free(&image);
            return 0;
        }
        size = { int(image.width), int(image.height) };
        png_image_free(&image);
        for (size_t i = 0; i < bytes.size(); i += 4)
            for (size_t c = 0; c < 3; ++c)
                bytes[i + c] = static_cast<unsigned char>((unsigned(bytes[i + c]) * bytes[i + 3] + 127) / 255);
        return GenerateTexture(bytes, size);
    }
};
class System final : public Rml::SystemInterface
{
public:
    double GetElapsedTime() override { return 1.0; }
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override
    {
        std::cerr << int(type) << ": " << message << '\n';
        return true;
    }
};
void save(const std::filesystem::path& path, int width, int height)
{
    std::vector<unsigned char> raw(size_t(width) * size_t(height) * 4), top(raw.size());
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, raw.data());
    const size_t stride = size_t(width) * 4;
    for (int y = 0; y < height; ++y)
        std::copy_n(raw.data() + size_t(height - 1 - y) * stride, stride, top.data() + size_t(y) * stride);
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    image.width = unsigned(width);
    image.height = unsigned(height);
    image.format = PNG_FORMAT_RGBA;
    require(png_image_write_to_file(&image, path.c_str(), 0, top.data(), 0, nullptr) != 0, "write PNG");
}

// ---- sample rows, as the section page builds them (slphotostudiosectionpage.cpp) with sample values ----
struct SectionView
{
    const char* label;
    const char* page;
    std::vector<std::string> only; // sec_ names (with their _adv), empty: the page
};
bool shows(const SectionView& v, const slpscat::Section& s)
{
    if (std::strcmp(v.page, s.page) != 0)
        return false;
    if (v.only.empty())
        return true;
    std::string base = s.name;
    if (base.size() > 4 && base.compare(base.size() - 4, 4, "_adv") == 0)
        base.erase(base.size() - 4);
    return std::find(v.only.begin(), v.only.end(), base) != v.only.end();
}
std::vector<slps::Row> sectionRows(const SectionView& v, int openAll)
{
    using namespace slpscat;
    std::vector<slps::Row> out;
    int seen = 0;
    for (int s = 0; s < kSectionCount; ++s)
    {
        if (!shows(v, kSections[s]) || std::strcmp(kSections[s].name, "sec_glow") == 0 || std::strcmp(kSections[s].name, "sec_glow_adv") == 0)
            continue;
        slps::Row head;
        head.kind = slps::R_HEAD;
        head.title = kSections[s].title;
        head.open = kSections[s].expanded || seen < openAll;
        ++seen;
        out.push_back(head);
        if (!head.open)
            continue;
        for (int r = kSections[s].firstRow; r < kSections[s].firstRow + kSections[s].rowCount; ++r)
        {
            slps::Row row;
            row.height = kRows[r].h > 24 ? float(kRows[r].h + 6) : 0.f;
            for (int i = kRows[r].first; i < kRows[r].first + kRows[r].count; ++i)
            {
                const Widget& cw = kWidgets[i];
                slps::Widget w;
                w.width = float(cw.w);
                w.fill = cw.fill;
                w.tip = cw.tip ? cw.tip : "";
                w.wrap = cw.wrap || (cw.kind == K_TEXT && cw.h > 20);
                if (cw.h > 24)
                    w.height = float(cw.h);
                const float f = float((i * 37) % 100) / 100.f;
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%.*f", std::min(cw.decimals, 3), cw.minV + f * (cw.maxV - cw.minV));
                switch (cw.kind)
                {
                    case K_TEXT:
                        w.kind = slps::W_TEXT;
                        w.label = cw.label ? cw.label : "";
                        if (std::strcmp(cw.name, "haze_start_resolved") == 0)
                            w.label = "Resolved: 186.0 m (Sky)";
                        if (std::strcmp(cw.name, "haze_opacity_resolved") == 0)
                            w.label = "Resolved: 62.0 % (Derived)";
                        w.strong = cw.name && std::strstr(cw.name, "_hdr") != nullptr;
                        break;
                    case K_SLIDER:
                    case K_SPINNER:
                        w.kind = cw.kind == K_SLIDER ? slps::W_SLIDER : slps::W_SPINNER;
                        w.label = cw.label ? cw.label : "";
                        w.labelW = float(cw.labelWidth);
                        w.value = buf;
                        w.fraction = f;
                        w.editable = cw.kind == K_SPINNER || cw.editText;
                        break;
                    case K_CHECK:
                        w.kind = slps::W_CHECK;
                        w.label = cw.label ? cw.label : "";
                        w.on = (i % 3) != 0;
                        break;
                    case K_COMBO:
                        w.kind = slps::W_COMBO;
                        for (int k = 0; k < cw.itemCount; ++k)
                            w.items.push_back(kItems[cw.firstItem + k].label ? kItems[cw.firstItem + k].label : "");
                        w.chosen = w.items.empty() ? -1 : 0;
                        w.value = w.items.empty() ? "None" : w.items[0];
                        break;
                    case K_BUTTON:
                        w.kind = slps::W_BUTTON;
                        w.label = cw.label ? cw.label : "";
                        if (cw.icon && std::strcmp(cw.icon, "Refresh_Off") == 0 && w.label.empty())
                            w.icon = "reset";
                        break;
                    case K_SWATCH:
                        w.kind = slps::W_SWATCH;
                        w.colour = "#d9a066";
                        break;
                    case K_WHEEL:
                        w.kind = slps::W_WHEEL;
                        w.label = cw.label ? cw.label : "";
                        w.noMaster = cw.lockMaster;
                        w.fraction = 0.5f;
                        w.value = "0.00";
                        w.fields = { "0.02", "-0.01", "0.00" };
                        break;
                    case K_CURVE:
                        w.kind = slps::W_PLOT;
                        break;
                    case K_MENU:
                        w.kind = slps::W_MENU;
                        w.label = cw.label ? cw.label : "";
                        break;
                }
                row.w.push_back(w);
            }
            out.push_back(row);
        }
    }
    return out;
}
std::vector<slps::Row> scopesRows(int panes)
{
    std::vector<slps::Row> out;
    slps::Row top;
    slps::Widget t;
    t.kind = slps::W_TEXT;
    t.label = "Layout";
    t.width = 42.f;
    top.w.push_back(t);
    slps::Widget c;
    c.kind = slps::W_COMBO;
    c.value = panes == 1 ? "Single" : panes == 2 ? "Side by side" : "Four";
    c.width = 130.f;
    top.w.push_back(c);
    slps::Widget sp;
    sp.kind = slps::W_TEXT;
    sp.fill = true;
    top.w.push_back(sp);
    slps::Widget ck;
    ck.kind = slps::W_CHECK;
    ck.label = "Log scale";
    ck.on = true;
    ck.width = 90.f;
    top.w.push_back(ck);
    out.push_back(top);
    const char* names[] = { "RGB", "Waveform", "Vectorscope", "Parade" };
    const int lines = panes == 4 ? 2 : 1;
    for (int l = 0; l < lines; ++l)
    {
        const int per = panes == 1 ? 1 : 2;
        if (panes > 1)
        {
            slps::Row cap;
            cap.height = 16.f;
            for (int i = 0; i < per; ++i)
            {
                slps::Widget n;
                n.kind = slps::W_TEXT;
                n.label = names[(l * 2 + i) % 4];
                n.fill = true;
                cap.w.push_back(n);
            }
            out.push_back(cap);
        }
        slps::Row plots;
        plots.height = panes == 4 ? 140.f : 300.f;
        plots.grow = true;
        for (int i = 0; i < per; ++i)
        {
            slps::Widget p;
            p.kind = slps::W_PLOT;
            p.fill = true;
            plots.w.push_back(p);
        }
        out.push_back(plots);
    }
    slps::Row clip;
    slps::Widget cr;
    cr.kind = slps::W_TEXT;
    cr.label = "Crushed 0.31%   Blown 1.20% (Red)   (51200 samples)";
    cr.fill = true;
    clip.w.push_back(cr);
    out.push_back(clip);
    return out;
}
std::vector<slps::Row> effectsRows()
{
    std::vector<slps::Row> out;
    const auto line = [&](std::vector<slps::Widget> ws, int kind = slps::R_LINE, bool sel = false)
    {
        slps::Row r;
        r.kind = kind;
        r.selected = sel;
        r.w = std::move(ws);
        out.push_back(r);
    };
    const auto text = [](const char* s, float w = 0.f, bool fill = false)
    {
        slps::Widget x;
        x.kind = slps::W_TEXT;
        x.label = s;
        x.width = w;
        x.fill = fill;
        return x;
    };
    const auto check = [](const char* s, bool on, float w = 0.f)
    {
        slps::Widget x;
        x.kind = slps::W_CHECK;
        x.label = s;
        x.on = on;
        x.width = w;
        return x;
    };
    const auto button = [](const char* s, float w = 0.f, const char* icon = "")
    {
        slps::Widget x;
        x.kind = slps::W_BUTTON;
        x.label = s;
        x.width = w;
        x.icon = icon;
        return x;
    };
    slps::Widget preset;
    preset.kind = slps::W_COMBO;
    preset.value = "Golden hour";
    preset.fill = true;
    line({ check("Effects", true, 80.f), button("Reload", 70.f), button("", 60.f, "folder") });
    line({ text("Preset", 60.f), preset, button("Save", 50.f), button("Delete", 60.f) });
    line({ button("Import...", 80.f), button("Export...", 80.f), check("Auto-save", true, 100.f) });
    slps::Widget field;
    field.kind = slps::W_FIELD;
    field.label = "Search techniques";
    field.fill = true;
    line({ field, button("", 40.f, "arrow_up"), button("", 50.f, "arrow_down") });
    line({ text("", 24.f), text("Technique", 0.f, true), text("GPU ms", 60.f) });
    line({ check("", true, 24.f), text("Clarity (Clarity.fx)", 0.f, true), text("0.41", 60.f) }, slps::R_ITEM, true);
    line({ check("", false, 24.f), text("LUT (LUT.fx)", 0.f, true), text("", 60.f) }, slps::R_ITEM);
    line({ check("", true, 24.f), text("Vibrance (Vibrance.fx)", 0.f, true), text("0.08", 60.f) }, slps::R_ITEM);
    line({ text("Clarity.fx", 0.f, true), button("Reset effect", 100.f) });
    slps::Row cat;
    cat.kind = slps::R_HEAD;
    cat.title = "Clarity";
    out.push_back(cat);
    slps::Widget s;
    s.kind = slps::W_SLIDER;
    s.label = "Strength";
    s.labelW = 140.f;
    s.fill = true;
    s.fraction = 0.4f;
    s.value = "0.40";
    s.editable = true;
    slps::Widget rst;
    rst.kind = slps::W_BUTTON;
    rst.icon = "reset";
    rst.width = 18.f;
    line({ s, rst });
    s.label = "Radius";
    s.fraction = 0.7f;
    s.value = "3.50";
    line({ s, rst });
    return out;
}

// ---- sample plots ----
void sampleCurve(slps::Mesh& m, float w, float h)
{
    m.rect(0, 0, w, h, 30, 33, 38, 255);
    for (int i = 1; i < 4; ++i)
    {
        m.rect(w * i / 4.f, 0, w * i / 4.f + 1.f, h, 70, 75, 84, 255);
        m.rect(0, h * i / 4.f, w, h * i / 4.f + 1.f, 70, 75, 84, 255);
    }
    float px = 0, py = h;
    for (int i = 1; i <= 64; ++i)
    {
        const float x = i / 64.f, y = x + 0.12f * std::sin(x * 6.2831f);
        const float nx = x * w, ny = h - std::clamp(y, 0.f, 1.f) * h;
        m.quad(px, py - 0.8f, nx, ny - 0.8f, nx, ny + 0.8f, px, py + 0.8f, 255, 255, 255, 255);
        px = nx;
        py = ny;
    }
}
void sampleHistogram(slps::Mesh& m, float w, float h, int seed)
{
    m.rect(0, 0, w, h, 24, 26, 30, 255);
    const std::uint8_t cols[3][3] = { { 230, 77, 77 }, { 77, 217, 102 }, { 102, 140, 242 } };
    for (int c = 0; c < 3; ++c)
        for (int b = 0; b < 128; ++b)
        {
            const float x = b / 128.f;
            const float v = 0.5f + 0.45f * std::sin(x * (5.f + c + seed) + c) * std::exp(-((x - 0.45f) * (x - 0.45f)) * 4.f);
            m.rect(x * w, h - v * h * 0.9f, (b + 1) / 128.f * w, h, cols[c][0], cols[c][1], cols[c][2], 90);
        }
}
void sampleWheel(slps::Mesh& m, float w, float h)
{
    const float cx = w * 0.5f, cy = h * 0.5f, r = std::min(w, h) * 0.5f - 10.f;
    for (int i = 0; i < 72; ++i)
    {
        const float a0 = 6.2831f * i / 72.f, a1 = 6.2831f * (i + 1) / 72.f;
        const auto u8 = [](float v) { return (std::uint8_t)std::clamp(int(v * 255.f), 0, 255); };
        const float hr = 0.5f + 0.5f * std::cos(a0), hg = 0.5f + 0.5f * std::cos(a0 - 2.094f), hb = 0.5f + 0.5f * std::cos(a0 + 2.094f);
        m.quad(cx + std::cos(a0) * r, cy - std::sin(a0) * r, cx + std::cos(a0) * (r + 10), cy - std::sin(a0) * (r + 10), cx + std::cos(a1) * (r + 10),
               cy - std::sin(a1) * (r + 10), cx + std::cos(a1) * r, cy - std::sin(a1) * r, u8(hr), u8(hg), u8(hb), 255);
    }
    for (int i = 0; i < 48; ++i)
    {
        const float a0 = 6.2831f * i / 48.f, a1 = 6.2831f * (i + 1) / 48.f;
        m.quad(cx, cy, cx + std::cos(a0) * r, cy - std::sin(a0) * r, cx + std::cos(a1) * r, cy - std::sin(a1) * r, cx, cy, 40, 44, 50, 255);
    }
    m.rect(cx + 8, cy - 12, cx + 16, cy - 4, 230, 160, 90, 255);
}

struct Pane
{
    std::string label;
    std::vector<slps::Row> rows;
    int scopes = 0; // a scope page: how many plots
};
struct Scene
{
    std::string name;
    bool light = false;
    int layout = 4;
    std::vector<Pane> panes;  // 0..3
    int popped = -1;          // a pane out in its window
    bool history = false, scopesWin = false, listOpen = false, colourOpen = false, tipOpen = false;
};

void fillModel(slpsdoc::Model& m, const Scene& s, float vw, float vh)
{
    m = slpsdoc::Model();
    m.wins.assign(7, slpsdoc::VWin());
    for (int i = 0; i < 7; ++i)
    {
        auto& w = m.wins[i];
        w.head = "wh-" + std::to_string(i);
        w.close = "wc-" + std::to_string(i);
        w.grip = "wg-" + std::to_string(i);
        w.left = w.top = w.width = w.height = "0dp";
    }
    const float mw = std::min(1100.f, vw - 48.f), mh = std::min(820.f, vh - 48.f);
    auto& main = m.wins[0];
    main.shown = true;
    main.active = true;
    main.title = "Photo Studio";
    main.left = slpsdoc::dp(24.f);
    main.top = slpsdoc::dp(24.f);
    main.width = slpsdoc::dp(mw);
    main.height = slpsdoc::dp(mh);
    m.looks = "Golden hour *";
    m.canSave = m.canDelete = m.canRevert = m.canUndo = true;
    m.layout = s.layout;
    m.findStatus = "1 of 3: Exposure (Exposure & Tone)";
    m.panes.assign(5, slpsdoc::VP());
    for (int i = 0; i < 5; ++i)
    {
        auto& p = m.panes[i];
        p.slot = i;
        p.body = "body-" + std::to_string(i);
        p.secId = "sec-" + std::to_string(i);
        p.popId = "pop-" + std::to_string(i);
        p.putId = "put-" + std::to_string(i);
        p.left = p.top = p.width = p.height = "0%";
    }
    for (int i = 0; i < s.layout && i < (int)s.panes.size(); ++i)
    {
        auto& p = m.panes[i];
        p.shown = true;
        p.popped = i == s.popped;
        p.label = s.panes[i].label;
        const int cols = s.layout == 1 ? 1 : 2, rows = s.layout == 4 ? 2 : 1;
        const int c = i % cols, r = i / cols;
        p.left = slpsdoc::percent(float(c) / cols);
        p.top = slpsdoc::percent(float(r) / rows);
        // a 4 dp gap between panes: the percentages leave it to the margin of the grid
        p.width = slpsdoc::percent(1.f / cols - 0.004f);
        p.height = slpsdoc::percent(1.f / rows - 0.006f);
        for (size_t k = 0; k < s.panes[i].rows.size(); ++k)
            p.rows.push_back(slpsdoc::toView(i, int(k), s.panes[i].rows[k]));
    }
    if (s.popped >= 0)
    {
        auto& w = m.wins[1 + s.popped];
        w.shown = true;
        w.title = "Photo Studio: " + s.panes[s.popped].label;
        w.left = slpsdoc::dp(std::min(vw - 460.f, 24.f + mw - 200.f));
        w.top = slpsdoc::dp(80.f);
        w.width = slpsdoc::dp(440.f);
        w.height = slpsdoc::dp(std::min(560.f, vh - 120.f));
        main.active = false;
        w.active = true;
    }
    if (s.history)
    {
        auto& w = m.wins[5];
        w.shown = true;
        w.title = "Photo Studio: History";
        w.left = slpsdoc::dp(vw - 380.f);
        w.top = slpsdoc::dp(vh - 340.f);
        w.width = slpsdoc::dp(340.f);
        w.height = slpsdoc::dp(300.f);
        const char* what[][2] = { { "Start of history", "" }, { "Exposure", "Exposure & Tone" }, { "Look: Golden hour", "" },
                                  { "Reset Bloom (HDR)", "Bloom (HDR)" }, { "White balance pick", "Basic" }, { "Clarity.fx: Strength", "Effects" } };
        for (int i = 0; i < 6; ++i)
        {
            slpsdoc::VH h;
            h.id = "hrow-" + std::to_string(i);
            h.what = what[i][0];
            h.where = what[i][1];
            h.now = i == 3 ? "(now)" : "";
            h.selected = i == 3;
            h.undone = i > 3;
            m.history.push_back(h);
        }
        m.historyEmpty = false;
    }
    if (s.scopesWin)
    {
        auto& w = m.wins[6];
        w.shown = true;
        w.title = "Scopes";
        w.left = slpsdoc::dp(vw - 440.f);
        w.top = slpsdoc::dp(24.f);
        w.width = slpsdoc::dp(420.f);
        w.height = slpsdoc::dp(340.f);
        auto& p = m.panes[4];
        p.shown = true;
        const auto rows = scopesRows(1);
        for (size_t k = 0; k < rows.size(); ++k)
            p.rows.push_back(slpsdoc::toView(4, int(k), rows[k]));
    }
    if (s.listOpen)
    {
        m.listShown = true;
        m.listLeft = slpsdoc::dp(40.f);
        m.listTop = slpsdoc::dp(140.f);
        m.listWidth = slpsdoc::dp(220.f);
        const char* items[] = { "Look (everything)", "Look: Exposure & Tone", "Look: Color Grading", "Lens (everything)", "Lens: Depth of Field",
                                "Lens: Bloom, Flare & Dirt", "Lens: Film & Optics", "Scene", "Sky", "Cam", "Scopes", "Effects (ReShade FX)" };
        for (int i = 0; i < 12; ++i)
        {
            slpsdoc::VL l;
            l.id = "li-" + std::to_string(i);
            l.label = items[i];
            l.chosen = i == 2;
            l.checked = i == 2;
            m.list.push_back(l);
        }
    }
    if (s.colourOpen)
    {
        m.colourShown = true;
        m.colLeft = slpsdoc::dp(mw * 0.5f);
        m.colTop = slpsdoc::dp(300.f);
        m.colR = "85.0%";
        m.colG = "63.0%";
        m.colB = "40.0%";
        m.colRv = "0.85";
        m.colGv = "0.63";
        m.colBv = "0.40";
        m.colSwatch = "#d9a066";
    }
    if (s.tipOpen)
    {
        m.tipShown = true;
        m.tipLeft = slpsdoc::dp(300.f);
        m.tipTop = slpsdoc::dp(200.f);
        m.tip = "Overall image brightness applied by the tonemapper (off with Preferences > Graphics > HDR and Emissive off)";
    }
}

// The plots: each psplot gets a sample mesh for its kind.
void fillPlots(Rml::ElementDocument* doc, float dp)
{
    Rml::ElementList plots;
    doc->GetElementsByTagName(plots, "psplot");
    int n = 0;
    for (Rml::Element* e : plots)
    {
        auto* plot = dynamic_cast<slps::PlotElement*>(e);
        require(plot != nullptr, "psplot is the viewer's plot element");
        const float w = e->GetClientWidth() / dp, h = e->GetClientHeight() / dp;
        slps::Mesh mesh;
        if (e->GetParentNode() && e->GetParentNode()->IsClassSet("pswheel"))
            sampleWheel(mesh, w, h);
        else if (h > 120.f || (w > 0.f && w / std::max(h, 1.f) < 2.6f && h > 60.f))
            sampleHistogram(mesh, w, h, n);
        else
            sampleCurve(mesh, w, h);
        plot->setMesh(std::move(mesh));
        ++n;
    }
}

std::vector<Scene> scenes()
{
    const SectionView look{ "Look (everything)", "look", {} }, lens{ "Lens (everything)", "lens", {} }, sky{ "Sky", "sky", {} },
        grading{ "Look: Color Grading", "look", { "sec_grading", "sec_basic", "sec_primaries", "sec_split", "sec_lut", "sec_curve" } },
        scene{ "Scene", "scene", {} }, cam{ "Cam", "cam", {} }, dof{ "Lens: Depth of Field", "lens", { "sec_dof", "sec_bokeh" } };
    const auto pane = [](const SectionView& v, int open) { return Pane{ v.label, sectionRows(v, open) }; };
    std::vector<Scene> out;
    Scene four{ "photostudio-four" };
    four.panes = { pane(look, 0), pane(lens, 0), pane(sky, 0), Pane{ "Scopes", scopesRows(4), 4 } };
    out.push_back(four);
    Scene light = four;
    light.name = "photostudio-four-light";
    light.light = true;
    out.push_back(light);
    Scene two{ "photostudio-two-grading" };
    two.layout = 2;
    two.panes = { pane(grading, 6), Pane{ "Effects (ReShade FX)", effectsRows() } };
    out.push_back(two);
    Scene one{ "photostudio-one-scene" };
    one.layout = 1;
    one.panes = { pane(scene, 3) };
    out.push_back(one);
    Scene windows{ "photostudio-windows" };
    windows.layout = 2;
    windows.panes = { pane(cam, 5), pane(dof, 4) };
    windows.popped = 1;
    windows.history = true;
    windows.scopesWin = true;
    out.push_back(windows);
    Scene popups{ "photostudio-popups" };
    popups.layout = 2;
    popups.panes = { pane(grading, 2), pane(lens, 2) };
    popups.listOpen = popups.colourOpen = popups.tipOpen = true;
    out.push_back(popups);
    return out;
}
} // namespace

int main(int argc, char** argv)
{
    try
    {
        require(argc == 6, "source-root icons output width height");
        require(std::getenv("LIBGL_ALWAYS_SOFTWARE") && std::string(std::getenv("LIBGL_ALWAYS_SOFTWARE")) == "1", "software-only environment required");
        const int width = std::stoi(argv[4]), height = std::stoi(argv[5]);
        require(width > 0 && width <= 3840 && height > 0 && height <= 2160, "bounded render dimensions");
        auto display = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
        require(display != EGL_NO_DISPLAY && eglInitialize(display, nullptr, nullptr), "Mesa EGL initialise");
        require(eglBindAPI(EGL_OPENGL_API), "OpenGL API");
        const EGLint attributes[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                                      EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 8, EGL_NONE };
        EGLConfig config{};
        EGLint count = 0;
        require(eglChooseConfig(display, attributes, &config, 1, &count) && count == 1, "EGL config");
        const EGLint surfaceAttributes[] = { EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE };
        auto surface = eglCreatePbufferSurface(display, config, surfaceAttributes);
        const EGLint contextAttributes[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3, EGL_CONTEXT_OPENGL_PROFILE_MASK,
                                             EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE };
        auto glContext = eglCreateContext(display, config, EGL_NO_CONTEXT, contextAttributes);
        require(eglMakeCurrent(display, surface, surface, glContext), "EGL current");
        require(RmlGL3::Initialize(), "GL3 initialize");
        const std::string device = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        require(device.find("llvmpipe") != std::string::npos || device.find("softpipe") != std::string::npos, "refusing hardware renderer");
        {
            Renderer renderer;
            renderer.iconDirectory = argv[2];
            renderer.SetViewport(width, height);
            System system;
            Rml::SetSystemInterface(&system);
            Rml::SetRenderInterface(&renderer);
            require(Rml::Initialise(), "RmlUi init");
            const std::filesystem::path root = argv[1];
            for (const char* file : { "Inter-Regular.ttf", "Inter-Medium.ttf", "Inter-SemiBold.ttf", "Inter-Bold.ttf" })
                require(Rml::LoadFontFace((root / "indra/newview/fontsets" / file).string()), "Inter font");
            for (const char* file : { "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf" })
                if (std::filesystem::is_regular_file(file))
                    Rml::LoadFontFace(file, true);
            labRegisterImageDecorator(argv[2]);
            slps::registerPlotElement();
            std::filesystem::create_directories(argv[3]);
            const char* only = std::getenv("SL_PS_ONLY");
            for (float density : { 1.f, 1.5f })
            {
                auto* context = Rml::CreateContext("software", { width, height });
                require(context, "context");
                context->SetDensityIndependentPixelRatio(density);
                slpsdoc::Model model;
                Rml::DataModelConstructor ctor = context->CreateDataModel("pstudio");
                require(slpsdoc::bind(ctor, model), "data model");
                Rml::DataModelHandle handle = ctor.GetModelHandle();
                const float vw = width / density, vh = height / density;
                for (const Scene& scene : scenes())
                {
                    if (only && *only && scene.name.find(only) == std::string::npos)
                        continue;
                    fillModel(model, scene, vw, vh);
                    // SL_PS_DYNAMIC=1: as the viewer does it -- the document first shows the panes with no rows, the rows
                    // arrive afterwards (pane by pane, a frame apart)
                    const char* dynamicEnv = std::getenv("SL_PS_DYNAMIC");
                    const bool dynamic = dynamicEnv && *dynamicEnv == '1';
                    const slpsdoc::Model full = model;
                    if (dynamic)
                        model.panes.assign(full.panes.size(), slpsdoc::VP());
                    handle.DirtyAllVariables();
                    const auto tokens = SSNewUIKit::tokens(scene.light ? SSNewUIKit::Theme::Light : SSNewUIKit::Theme::Dark, false);
                    auto* doc = context->LoadDocumentFromMemory(SSNewUIKit::themed(slpsdoc::rml().c_str(), tokens), "photostudio.rml");
                    require(doc, "document");
                    doc->Show();
                    context->Update();
                    if (dynamic)
                    {
                        renderer.BeginFrame();
                        context->Render();
                        renderer.EndFrame();
                        for (size_t i = 0; i < model.panes.size() && i < full.panes.size(); ++i)
                        {
                            model.panes[i] = full.panes[i];
                            handle.DirtyVariable("panes");
                            context->Update();
                            renderer.BeginFrame();
                            context->Render();
                            renderer.EndFrame();
                        }
                    }
                    fillPlots(doc, density);
                    for (int frame = 0; frame < 2; ++frame)
                    {
                        context->Update();
                        const float g = scene.light ? 0.55f : 0.08f;
                        glClearColor(g, g + 0.02f, g + 0.05f, 1.f);
                        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
                        renderer.BeginFrame();
                        context->Render();
                        renderer.EndFrame();
                    }
                    // Every window inside the viewport (the viewer clamps them: ssnewuiwindowlayout.h's rule).
                    for (int i = 0; i < 7; ++i)
                        if (auto* w = doc->GetElementById("ps" + std::to_string(i)); w && w->IsVisible(true))
                            require(w->GetAbsoluteLeft() >= 0 && w->GetAbsoluteTop() >= 0 && w->GetAbsoluteLeft() + w->GetOffsetWidth() <= width + 1 &&
                                        w->GetAbsoluteTop() + w->GetOffsetHeight() <= height + 1,
                                    "Photo Studio window fits the viewport");
                    const auto name = scene.name + "_" + std::to_string(width) + "x" + std::to_string(height) + "_" + (density == 1.f ? "1" : "1.5") + ".png";
                    save(std::filesystem::path(argv[3]) / name, width, height);
                    std::cout << name << '\n';
                    doc->Close();
                    context->Update();
                }
                Rml::RemoveContext("software");
            }
            Rml::Shutdown();
        }
        RmlGL3::Shutdown();
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglDestroyContext(display, glContext);
        eglDestroySurface(display, surface);
        eglTerminate(display);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
