/**
 * @file slphotostudioscopespage.cpp
 * @brief Photo Studio's Scopes page (#1669): histogram, waveform, parade and vectorscope of the presented
 *        frame as rows and plot meshes for the native window.
 *
 * The logic is the classic SLPanelPhotoStudioScopes' (slphotostudioscopes.cpp, originally alfloaterscopes.cpp
 * from Alchemy Viewer's Lightbox, upstream Alchemy, credited), moved off LLView and gGL: what the classic drew
 * with GL lines and triangles is emitted here as filled triangles in dp from the plot's top left.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "slphotostudioscopespage.h"

#include "llfloaterpopout.h"
#include "lluicolortable.h"
#include "llviewercontrol.h"
#include "llviewerwindow.h"
#include "pipeline.h"
#include "slcolorwheelmodel.h"
#include "slscopedata.h"

#include <cmath>
#include <cstring>
#include <utility>

namespace
{
// ---- what a pane shows: the values are persisted (SLPhotoStudioScopePane0..3), never renumber ----
enum EMode : int
{
    MODE_RGB = 0,
    MODE_LUMA,
    MODE_RED,
    MODE_GREEN,
    MODE_BLUE,
    MODE_VECTOR,
    MODE_WAVE_LUMA,
    MODE_WAVE_RGB,
    MODE_PARADE,
    MODE_COUNT,
};

// ---- how the plot area is divided: the combo's order, persisted (SLPhotoStudioScopeLayout) ----
enum ELayout : int
{
    LAYOUT_SINGLE = 0,
    LAYOUT_COLUMNS,
    LAYOUT_ROWS,
    LAYOUT_QUAD,
    LAYOUT_COUNT,
};

// The pane's corner label (the classic panel.strings mode_rgb .. mode_parade), by EMode.
const char* const MODE_NAME[MODE_COUNT] = {
    "RGB", "Luminance", "Red", "Green", "Blue", "Vectorscope", "Waveform", "Waveform RGB", "Parade",
};

// The pane menu (menu_photo_studio_scopes_pane.xml), in its order. Page::Menu has no separators: the classic's
// two (after Blue and after Parade) are dropped.
struct MenuItem
{
    const char* label;
    EMode mode;
};
const MenuItem PANE_MENU[] = {
    { "Histogram: RGB", MODE_RGB },
    { "Histogram: Luminance", MODE_LUMA },
    { "Histogram: Red", MODE_RED },
    { "Histogram: Green", MODE_GREEN },
    { "Histogram: Blue", MODE_BLUE },
    { "Waveform: Luminance", MODE_WAVE_LUMA },
    { "Waveform: RGB", MODE_WAVE_RGB },
    { "Parade: R G B", MODE_PARADE },
    { "Vectorscope", MODE_VECTOR },
};
constexpr int PANE_MENU_COUNT = int(sizeof(PANE_MENU) / sizeof(PANE_MENU[0]));

const char* const LAYOUT_ITEMS[LAYOUT_COUNT] = { "Single", "Side by side", "Stacked", "Four" };

const char* const TIP_LAYOUT =
    "How many scopes to show at once. Right-click any pane to choose which scope it shows: a histogram says how "
    "much of the frame sits at each brightness, a waveform or parade says where in the frame it is, and a "
    "vectorscope says what colour, on the same plane the colour wheels edit. Showing several costs nothing to "
    "measure -- every scope is computed from the same sample whether or not it is on screen.";
const char* const TIP_LOG =
    "Compress tall bins so the rest of the distribution stays readable. A histogram is spiky; on a linear scale "
    "one dominant tone flattens everything else onto the axis.";
const char* const TIP_CLIPPING =
    "Share of sampled pixels sitting exactly on black or exactly on white in their worst channel. Measured from a "
    "point sample of the frame, so it estimates the true share rather than counting every pixel. Point at the "
    "world and this reads the value under the cursor instead.";

const char* const STR_WORLD_PAUSED = "Main view minimized \xe2\x80\x94 showing the last frame";
const char* const STR_WAITING = "Measuring...";
const char* const STR_CLIPPING = "Crushed [LOW]%   Blown [HIGH]%   ([SAMPLES] samples)";
const char* const STR_CLIPPING_PIXEL = "Crushed [LOW]%   Blown [HIGH]%      R [R]  G [G]  B [B]";

// ---- the controls row's widgets ----
constexpr int ROW_CONTROLS = 0;
constexpr int W_LAYOUT_COMBO = 1;
constexpr int W_LOG_CHECK = 3;

// ---- sizes, dp ----
constexpr float PANE_GAP = 4.f;          // between panes side by side (the classic's PANE_GAP)
constexpr float CAPTION_HEIGHT = 16.f;   // a caption row above a plot row
constexpr float PLOT_HEIGHT_FULL = 300.f; // one row of panes (Single, Side by side)
constexpr float PLOT_HEIGHT_HALF = 140.f; // each of two rows of panes (Stacked, Four)

const LLColor4 CHANNEL_COLOR[SLScopeData::CH_COUNT] = {
    LLColor4(0.95f, 0.30f, 0.30f, 0.75f), // red
    LLColor4(0.30f, 0.92f, 0.42f, 0.75f), // green
    LLColor4(0.40f, 0.58f, 0.98f, 0.75f), // blue
    LLColor4(0.88f, 0.88f, 0.88f, 0.85f), // luma
};

/// Curve steepness for the log scale: a bin holding a thousandth of the sample draws about a fifth of the
/// plot's height.
constexpr F32 LOG_SCALE_K = 400.f;

/// How many Scopes pages exist. The renderer samples while there is one.
int sScopesPageCount = 0;

// ---- settings ----
int currentLayout()
{
    static LLCachedControl<S32> layout(gSavedSettings, "SLPhotoStudioScopeLayout", LAYOUT_SINGLE);
    // Clamped rather than trusted: the setting is user-editable and persisted.
    return llclamp((S32)layout(), (S32)LAYOUT_SINGLE, (S32)LAYOUT_COUNT - 1);
}

int paneCount(int layout)
{
    switch (layout)
    {
    case LAYOUT_COLUMNS:
    case LAYOUT_ROWS:
        return 2;
    case LAYOUT_QUAD:
        return SLPhotoStudioScopesPage::MAX_PANES;
    case LAYOUT_SINGLE:
    default:
        return 1;
    }
}

bool useLogScale()
{
    static LLCachedControl<bool> log_scale(gSavedSettings, "SLPhotoStudioScopeLogScale", true);
    return log_scale();
}

const char* const PANE_SETTING[SLPhotoStudioScopesPage::MAX_PANES] = {
    "SLPhotoStudioScopePane0", "SLPhotoStudioScopePane1", "SLPhotoStudioScopePane2", "SLPhotoStudioScopePane3",
};

/// Out-of-range panes read MODE_RGB rather than assert: a stale setting must not be able to break the page.
EMode paneMode(int pane)
{
    if (pane < 0 || pane >= SLPhotoStudioScopesPage::MAX_PANES)
    {
        return MODE_RGB;
    }
    return (EMode)llclamp(gSavedSettings.getS32(PANE_SETTING[pane]), (S32)MODE_RGB, (S32)MODE_COUNT - 1);
}

void setPaneMode(int pane, EMode mode)
{
    if (pane < 0 || pane >= SLPhotoStudioScopesPage::MAX_PANES || mode < MODE_RGB || mode >= MODE_COUNT)
    {
        return;
    }
    gSavedSettings.setS32(PANE_SETTING[pane], (S32)mode);
}

bool isWaveMode(EMode mode)
{
    return mode == MODE_WAVE_LUMA || mode == MODE_WAVE_RGB || mode == MODE_PARADE;
}

/// Bin height as a fraction of the plot, honouring the scale toggle.
F32 barHeight(F32 share, F32 peak, bool log_scale)
{
    if (peak <= 0.f || share <= 0.f)
    {
        return 0.f;
    }
    if (!log_scale)
    {
        return llclamp(share / peak, 0.f, 1.f);
    }
    // Normalised log so the tallest bin still reaches the top of the plot.
    const F32 num = logf(1.f + share * LOG_SCALE_K);
    const F32 den = logf(1.f + peak * LOG_SCALE_K);
    return (den > 0.f) ? llclamp(num / den, 0.f, 1.f) : 0.f;
}

// ---- mesh helpers ----
std::uint8_t toByte(F32 v)
{
    return (std::uint8_t)llclamp(ll_round(v * 255.f), 0, 255);
}

struct Colour
{
    std::uint8_t r = 255, g = 255, b = 255, a = 255;
};

Colour colourOf(const LLColor4& c, F32 alpha)
{
    Colour out;
    out.r = toByte(c.mV[VRED]);
    out.g = toByte(c.mV[VGREEN]);
    out.b = toByte(c.mV[VBLUE]);
    out.a = toByte(alpha);
    return out;
}

Colour colourOf(const LLColor4& c)
{
    return colourOf(c, c.mV[VALPHA]);
}

void fillRect(slps::Mesh& m, float x0, float y0, float x1, float y1, const Colour& c)
{
    if (x1 <= x0 || y1 <= y0 || c.a == 0)
    {
        return;
    }
    m.rect(x0, y0, x1, y1, c.r, c.g, c.b, c.a);
}

/// A 1 dp frame just inside (x0, y0)-(x1, y1): the classic's gl_rect_2d(rect, colour, false).
void frameRect(slps::Mesh& m, float x0, float y0, float x1, float y1, const Colour& c)
{
    constexpr float T = 1.f;
    if (x1 - x0 < 2.f * T || y1 - y0 < 2.f * T)
    {
        fillRect(m, x0, y0, x1, y1, c);
        return;
    }
    fillRect(m, x0, y0, x1, y0 + T, c);
    fillRect(m, x0, y1 - T, x1, y1, c);
    fillRect(m, x0, y0 + T, x0 + T, y1 - T, c);
    fillRect(m, x1 - T, y0 + T, x1, y1 - T, c);
}

/// A straight ribbon `width` dp wide from a to b: the classic's anti-aliased polyline segments, unsmoothed.
void segment(slps::Mesh& m, float ax, float ay, float bx, float by, float width, const Colour& c)
{
    const float dx = bx - ax, dy = by - ay;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len <= 0.f || c.a == 0)
    {
        return;
    }
    const float nx = -dy / len * width * 0.5f;
    const float ny = dx / len * width * 0.5f;
    m.quad(ax + nx, ay + ny, bx + nx, by + ny, bx - nx, by - ny, ax - nx, ay - ny, c.r, c.g, c.b, c.a);
}

struct Theme
{
    Colour bg, grid, edge;
};

Theme theme()
{
    const LLUIColorTable& table = LLUIColorTable::instance();
    Theme t;
    t.bg = colourOf(table.getColor("MenuDefaultBgColor", LLColor4(0.12f, 0.12f, 0.12f, 1.f)).get());
    t.grid = colourOf(table.getColor("DefaultShadowDark", LLColor4(0.f, 0.f, 0.f, 1.f)).get());
    t.edge = colourOf(table.getColor("DefaultShadowLight", LLColor4(0.4f, 0.4f, 0.4f, 1.f)).get());
    return t;
}

// ---- histogram ----
/// One channel across the plot: trapezoids between neighbouring bin centres (they share their edges exactly,
/// so no moire), then the upper edge as a ribbon. In outline mode the ribbon is all of it.
void histogramChannel(slps::Mesh& m, const SLScopeData& data, SLScopeData::EChannel channel, const LLColor4& color,
                      float w, float h, bool filled, bool log_scale)
{
    const F32 peak = data.getPeak(channel);
    if (peak <= 0.f)
    {
        return;
    }

    constexpr int N = SLScopeData::BIN_COUNT;
    float xs[N];
    float ys[N];
    for (int i = 0; i < N; ++i)
    {
        xs[i] = w * ((float)i + 0.5f) / (float)N;
        ys[i] = h - barHeight(data.getBin(channel, i), peak, log_scale) * h; // y down: the base is h
    }

    if (filled)
    {
        const Colour fill = colourOf(color);
        for (int i = 0; i + 1 < N; ++i)
        {
            if (ys[i] >= h && ys[i + 1] >= h)
            {
                continue; // nothing above the axis between these two bins
            }
            m.quad(xs[i], h, xs[i + 1], h, xs[i + 1], ys[i + 1], xs[i], ys[i], fill.r, fill.g, fill.b, fill.a);
        }
    }

    const float edge_w = filled ? 1.2f : 1.6f;
    const Colour edge = colourOf(color, filled ? llmin(1.f, color.mV[VALPHA] * 1.6f) : color.mV[VALPHA]);
    // Kept inside the plot (the classic clipped to it): the ribbon's half width off the top and the floor.
    const float half = edge_w * 0.5f;
    const float top = llmin(half, h * 0.5f), bottom = llmax(h - half, top);
    for (int i = 0; i + 1 < N; ++i)
    {
        segment(m, xs[i], llclamp(ys[i], top, bottom), xs[i + 1], llclamp(ys[i + 1], top, bottom), edge_w, edge);
    }
}

void drawHistogram(slps::Mesh& m, const SLScopeData& data, EMode mode, float w, float h, const Theme& t)
{
    const bool log_scale = useLogScale();
    fillRect(m, 0.f, 0.f, w, h, t.bg);

    // Quarter-tone guides: "is anything in the top quarter?" is most of what a histogram is asked.
    for (int i = 1; i < 4; ++i)
    {
        const float x = std::floor(w * (float)i / 4.f);
        fillRect(m, x, 0.f, x + 1.f, h, t.grid);
    }

    switch (mode)
    {
    case MODE_RGB:
        // Overlapping channels brighten towards white where they agree: the neutral-grey reading.
        for (int c = SLScopeData::CH_RED; c <= SLScopeData::CH_BLUE; ++c)
        {
            histogramChannel(m, data, (SLScopeData::EChannel)c, CHANNEL_COLOR[c], w, h, true, log_scale);
        }
        histogramChannel(m, data, SLScopeData::CH_LUMA, LLColor4(1.f, 1.f, 1.f, 0.55f), w, h, false, log_scale);
        break;
    case MODE_LUMA:
        histogramChannel(m, data, SLScopeData::CH_LUMA, CHANNEL_COLOR[SLScopeData::CH_LUMA], w, h, true, log_scale);
        break;
    case MODE_RED:
    case MODE_GREEN:
    case MODE_BLUE:
    {
        const auto ch = (SLScopeData::EChannel)(mode - MODE_RED);
        histogramChannel(m, data, ch, CHANNEL_COLOR[ch], w, h, true, log_scale);
        break;
    }
    default:
        break;
    }

    frameRect(m, 0.f, 0.f, w, h, t.edge);
}

// ---- waveform ----
/// One channel's waveform into (x0, 0)-(x0 + w, h): one quad per visible cell, intensity on the histogram's
/// curve so the log toggle means the same in both.
void waveChannel(slps::Mesh& m, const SLScopeData& data, SLScopeData::EChannel channel, const LLColor4& color,
                 float x0, float w, float h, bool log_scale)
{
    const F32 peak = data.getWavePeak(channel);
    if (peak <= 0.f || w <= 0.f || h <= 0.f)
    {
        return;
    }

    const float cell_w = w / (float)SLScopeData::WAVE_COLUMNS;
    const float cell_h = h / (float)SLScopeData::WAVE_LEVELS;
    // Below this a cell cannot change an 8-bit pixel; most of a waveform's grid is this.
    constexpr F32 MIN_VISIBLE = 1.f / 255.f;
    const std::uint8_t r = toByte(color.mV[VRED]), g = toByte(color.mV[VGREEN]), b = toByte(color.mV[VBLUE]);

    for (int column = 0; column < SLScopeData::WAVE_COLUMNS; ++column)
    {
        const float cx0 = x0 + (float)column * cell_w;
        const float cx1 = cx0 + cell_w;
        for (int level = 0; level < SLScopeData::WAVE_LEVELS; ++level)
        {
            const F32 share = data.getWaveCell(channel, column, level);
            if (share <= 0.f)
            {
                continue;
            }
            const F32 intensity = barHeight(share, peak, log_scale) * color.mV[VALPHA];
            if (intensity < MIN_VISIBLE)
            {
                continue;
            }
            const std::uint8_t a = toByte(intensity);
            if (a == 0)
            {
                continue;
            }
            // Level 0 is the bottom of the plot; the mesh's y runs down.
            const float y1 = h - (float)level * cell_h;
            const float y0 = y1 - cell_h;
            m.rect(cx0, y0, cx1, y1, r, g, b, a);
        }
    }
}

void drawWaveform(slps::Mesh& m, const SLScopeData& data, EMode mode, float w, float h, const Theme& t)
{
    const bool log_scale = useLogScale();
    fillRect(m, 0.f, 0.f, w, h, t.bg);

    // Guides run horizontally: on a waveform the level is the vertical axis.
    for (int i = 1; i < 4; ++i)
    {
        const float y = std::floor(h - h * (float)i / 4.f);
        fillRect(m, 0.f, y, w, y + 1.f, t.grid);
    }

    switch (mode)
    {
    case MODE_PARADE:
    {
        // The three channels side by side: a cast reads as traces at different heights.
        constexpr float GAP = 3.f;
        const float width = std::floor((w - 2.f * GAP) / 3.f);
        if (width <= 0.f)
        {
            break;
        }
        for (int c = 0; c < 3; ++c)
        {
            const float left = (float)c * (width + GAP);
            // Opaque: side by side there is nothing to see through.
            LLColor4 solid(CHANNEL_COLOR[c]);
            solid.mV[VALPHA] = 1.f;
            waveChannel(m, data, (SLScopeData::EChannel)c, solid, left, width, h, log_scale);
            frameRect(m, left, 0.f, left + width, h, t.grid);
        }
        break;
    }
    case MODE_WAVE_RGB:
        for (int c = SLScopeData::CH_RED; c <= SLScopeData::CH_BLUE; ++c)
        {
            waveChannel(m, data, (SLScopeData::EChannel)c, CHANNEL_COLOR[c], 0.f, w, h, log_scale);
        }
        break;
    case MODE_WAVE_LUMA:
    default:
        waveChannel(m, data, SLScopeData::CH_LUMA, CHANNEL_COLOR[SLScopeData::CH_LUMA], 0.f, w, h, log_scale);
        break;
    }

    frameRect(m, 0.f, 0.f, w, h, t.edge);
}

// ---- vectorscope ----
/// A vectorscope cell's colour: the hue of its own direction (through the wheels' basis, so the trace and a
/// wheel puck agree), saturated by its distance from neutral. Fixed by the index, so built once.
const LLColor4& cellTint(int u, int v)
{
    static std::vector<LLColor4> table;
    if (table.empty())
    {
        table.reserve(SLScopeData::CHROMA_SIZE * SLScopeData::CHROMA_SIZE);
        for (int i = 0; i < SLScopeData::CHROMA_SIZE; ++i)
        {
            for (int j = 0; j < SLScopeData::CHROMA_SIZE; ++j)
            {
                const F32 su = SLScopeData::chromaCellCentre(i);
                const F32 sv = SLScopeData::chromaCellCentre(j);
                const F32 radius = llmin(1.f, sqrtf(su * su + sv * sv));
                const LLVector3 dir = SLColorWheelModel::chromaDirection(atan2f(sv, su));
                table.emplace_back(0.5f + dir.mV[VX] * 0.6f * radius, 0.5f + dir.mV[VY] * 0.6f * radius,
                                   0.5f + dir.mV[VZ] * 0.6f * radius, 1.f);
            }
        }
    }
    return table[u * SLScopeData::CHROMA_SIZE + v];
}

void drawVectorscope(slps::Mesh& m, const SLScopeData& data, float w, float h, const Theme& t)
{
    const bool log_scale = useLogScale();
    fillRect(m, 0.f, 0.f, w, h, t.bg);

    // Square and centred: the chroma plane is isotropic.
    const float side = std::floor(llmin(w, h));
    if (side <= 0.f)
    {
        frameRect(m, 0.f, 0.f, w, h, t.edge);
        return;
    }
    const float left = std::floor((w - side) * 0.5f);
    const float top = std::floor((h - side) * 0.5f);
    const float cx = left + side * 0.5f;
    const float cy = top + side * 0.5f;
    const float radius = side * 0.5f;

    // Graticule: rings at a third, two thirds and full chroma, spokes on the primaries and secondaries. The
    // outer ring is pulled in by half its width so it stays inside the square.
    constexpr int STEPS = 48;
    for (int ring = 1; ring <= 3; ++ring)
    {
        const float r = llmin(radius * (float)ring / 3.f, radius - 0.5f);
        if (r <= 0.f)
        {
            continue;
        }
        for (int i = 0; i < STEPS; ++i)
        {
            const float a0 = F_TWO_PI * (float)i / (float)STEPS;
            const float a1 = F_TWO_PI * (float)(i + 1) / (float)STEPS;
            segment(m, cx + cosf(a0) * r, cy - sinf(a0) * r, cx + cosf(a1) * r, cy - sinf(a1) * r, 1.f, t.grid);
        }
    }
    for (int spoke = 0; spoke < 6; ++spoke)
    {
        const float a = F_TWO_PI * (float)spoke / 6.f;
        const float reach = radius - 0.5f;
        segment(m, cx, cy, cx + cosf(a) * reach, cy - sinf(a) * reach, 1.f, t.grid);
    }

    const F32 peak = data.getChromaPeak();
    if (peak > 0.f)
    {
        // Each cell in the colour it represents, its alpha following how much of the frame sits there.
        const float cell = side / (float)SLScopeData::CHROMA_SIZE;
        for (int u = 0; u < SLScopeData::CHROMA_SIZE; ++u)
        {
            for (int v = 0; v < SLScopeData::CHROMA_SIZE; ++v)
            {
                const F32 share = data.getChromaCell(u, v);
                if (share <= 0.f)
                {
                    continue;
                }
                const std::uint8_t a = toByte(barHeight(share, peak, log_scale));
                if (a == 0)
                {
                    continue;
                }
                const F32 su = SLScopeData::chromaCellCentre(u);
                const F32 sv = SLScopeData::chromaCellCentre(v);
                const float x0 = cx + su * radius - cell * 0.5f;
                const float y0 = cy - sv * radius - cell * 0.5f; // +v is up on the scope, y runs down
                const LLColor4& tint = cellTint(u, v);
                m.rect(x0, y0, x0 + cell, y0 + cell, toByte(tint.mV[VRED]), toByte(tint.mV[VGREEN]),
                       toByte(tint.mV[VBLUE]), a);
            }
        }
    }

    frameRect(m, 0.f, 0.f, w, h, t.edge);
}

// ---- the fingerprint ----
struct Fnv
{
    std::uint64_t h = 1469598103934665603ull;
    void addU32(std::uint32_t v)
    {
        for (int i = 0; i < 4; ++i)
        {
            h ^= (v >> (8 * i)) & 0xffu;
            h *= 1099511628211ull;
        }
    }
    void addF32(float f)
    {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &f, sizeof(bits));
        addU32(bits);
    }
    void addInt(int v) { addU32((std::uint32_t)v); }
};
} // namespace

SLPhotoStudioScopesPage::SLPhotoStudioScopesPage()
{
    ++sScopesPageCount;
    LLPipeline::sScopeCapture = true;
    buildRows(currentLayout(), nullptr, mSlots);
}

SLPhotoStudioScopesPage::~SLPhotoStudioScopesPage()
{
    // The last Scopes page to go stops the sampling.
    if (--sScopesPageCount <= 0)
    {
        sScopesPageCount = 0;
        LLPipeline::sScopeCapture = false;
    }
}

void SLPhotoStudioScopesPage::buildRows(int layout, std::vector<slps::Row>* out, std::vector<PlotSlot>& slots) const
{
    slots.clear();
    const int count = paneCount(layout);
    // Pane rows of the layout: the panes each row shows, left to right; pane 0 on top.
    int grid[2][2] = { { 0, -1 }, { -1, -1 } };
    int grid_rows = 1;
    switch (layout)
    {
    case LAYOUT_COLUMNS:
        grid[0][1] = 1;
        break;
    case LAYOUT_ROWS:
        grid[1][0] = 1;
        grid_rows = 2;
        break;
    case LAYOUT_QUAD:
        grid[0][1] = 1;
        grid[1][0] = 2;
        grid[1][1] = 3;
        grid_rows = 2;
        break;
    case LAYOUT_SINGLE:
    default:
        break;
    }
    const float plot_h = grid_rows > 1 ? PLOT_HEIGHT_HALF : PLOT_HEIGHT_FULL;

    int row_index = 0;
    auto push = [&](slps::Row&& row)
    {
        if (out)
        {
            out->push_back(std::move(row));
        }
        ++row_index;
    };

    // ---- the controls ----
    {
        slps::Row row;
        row.kind = slps::R_LINE;
        if (out)
        {
            const bool log_scale = useLogScale();
            slps::Widget label;
            label.kind = slps::W_TEXT;
            label.label = "Layout";
            label.width = 42.f;
            row.w.push_back(label);

            slps::Widget combo;
            combo.kind = slps::W_COMBO;
            for (const char* item : LAYOUT_ITEMS)
            {
                combo.items.emplace_back(item);
            }
            combo.chosen = layout;
            combo.value = LAYOUT_ITEMS[layout];
            combo.tip = TIP_LAYOUT;
            combo.width = 130.f;
            row.w.push_back(combo);

            slps::Widget spacer;
            spacer.kind = slps::W_TEXT;
            spacer.fill = true;
            row.w.push_back(spacer);

            slps::Widget check;
            check.kind = slps::W_CHECK;
            check.label = "Log scale";
            check.on = log_scale;
            check.tip = TIP_LOG;
            check.width = 90.f;
            row.w.push_back(check);
        }
        push(std::move(row));
    }

    // ---- the panes ----
    for (int gr = 0; gr < grid_rows; ++gr)
    {
        const int n = grid[gr][1] >= 0 ? 2 : 1;
        // Captions only with more than one pane: with one scope filling the panel the classic drew no label.
        if (count >= 2)
        {
            slps::Row caption;
            caption.kind = slps::R_LINE;
            caption.height = CAPTION_HEIGHT;
            if (out)
            {
                for (int i = 0; i < n; ++i)
                {
                    if (i > 0)
                    {
                        slps::Widget gap;
                        gap.kind = slps::W_TEXT;
                        gap.width = PANE_GAP;
                        caption.w.push_back(gap);
                    }
                    slps::Widget text;
                    text.kind = slps::W_TEXT;
                    text.label = MODE_NAME[paneMode(grid[gr][i])];
                    text.fill = true;
                    caption.w.push_back(text);
                }
            }
            push(std::move(caption));
        }

        slps::Row plots;
        plots.kind = slps::R_LINE;
        plots.height = plot_h;
        plots.grow = true; // the plot fills what the pane or the Scopes window has left
        int widget = 0;
        for (int i = 0; i < n; ++i)
        {
            if (i > 0)
            {
                if (out)
                {
                    slps::Widget gap;
                    gap.kind = slps::W_TEXT;
                    gap.width = PANE_GAP;
                    plots.w.push_back(gap);
                }
                ++widget;
            }
            PlotSlot slot;
            slot.row = row_index;
            slot.widget = widget;
            slot.pane = grid[gr][i];
            slots.push_back(slot);
            if (out)
            {
                slps::Widget p;
                p.kind = slps::W_PLOT;
                // The scope's name rides on the plot so a mode change changes the rows even without captions.
                p.label = MODE_NAME[paneMode(slot.pane)];
                p.fill = true;
                plots.w.push_back(p);
            }
            ++widget;
        }
        push(std::move(plots));
    }

    // ---- the clipping readout ----
    {
        slps::Row row;
        row.kind = slps::R_LINE;
        if (out)
        {
            slps::Widget text;
            text.kind = slps::W_TEXT;
            text.label = readoutText();
            text.tip = TIP_CLIPPING;
            text.fill = true;
            row.w.push_back(text);
        }
        push(std::move(row));
    }
}

void SLPhotoStudioScopesPage::rows(std::vector<slps::Row>& out)
{
    out.clear();
    buildRows(currentLayout(), &out, mSlots);
}

int SLPhotoStudioScopesPage::paneFor(int row, int widget) const
{
    for (const PlotSlot& slot : mSlots)
    {
        if (slot.row == row && slot.widget == widget)
        {
            return slot.pane;
        }
    }
    return -1;
}

std::string SLPhotoStudioScopesPage::readoutText() const
{
    if (gViewerWindow && LLFloaterPopout::isWorldViewMinimized())
    {
        return STR_WORLD_PAUSED;
    }

    const SLScopeData& data = gPipeline.getScopeData();
    if (data.isEmpty())
    {
        return STR_WAITING;
    }

    // The worst channel: one blown channel is a clipped pixel even when the other two have headroom.
    F32 low = 0.f;
    F32 high = 0.f;
    for (int c = SLScopeData::CH_RED; c <= SLScopeData::CH_BLUE; ++c)
    {
        const auto ch = (SLScopeData::EChannel)c;
        low = llmax(low, data.getClippedLow(ch));
        high = llmax(high, data.getClippedHigh(ch));
    }

    LLStringUtil::format_map_t args;
    args["[LOW]"] = llformat("%.2f", low * 100.f);
    args["[HIGH]"] = llformat("%.2f", high * 100.f);

    // The value under the cursor, while the pointer is over the main window (the world). A native window's
    // pointer describes another surface: the main window's last mouse point is then stale and not used.
    LLColor4U pixel;
    if (gViewerWindow && gViewerWindow->getMouseInWindow() &&
        gPipeline.getScopePixel(gViewerWindow->getCurrentMouseX(), gViewerWindow->getCurrentMouseY(), pixel))
    {
        args["[R]"] = llformat("%3d", pixel.mV[VRED]);
        args["[G]"] = llformat("%3d", pixel.mV[VGREEN]);
        args["[B]"] = llformat("%3d", pixel.mV[VBLUE]);
        std::string text = STR_CLIPPING_PIXEL;
        LLStringUtil::format(text, args);
        return text;
    }

    args["[SAMPLES]"] = llformat("%d", data.getSampleCount());
    std::string text = STR_CLIPPING;
    LLStringUtil::format(text, args);
    return text;
}

void SLPhotoStudioScopesPage::act(const slps::Action& a)
{
    if (a.act == slps::A_CHOOSE && a.part == slps::P_MENU)
    {
        int pane = paneFor(a.row, a.widget);
        if (pane < 0)
        {
            pane = mMenuPane;
        }
        if (pane >= 0 && a.index >= 0 && a.index < PANE_MENU_COUNT)
        {
            setPaneMode(pane, PANE_MENU[a.index].mode);
        }
        mMenuPane = -1;
        return;
    }

    if (a.act == slps::A_POINTER)
    {
        if (a.phase == slps::PH_RIGHT)
        {
            mMenuPane = paneFor(a.row, a.widget);
        }
        return;
    }

    if (a.row != ROW_CONTROLS)
    {
        return;
    }
    if (a.act == slps::A_CHOOSE && a.widget == W_LAYOUT_COMBO)
    {
        if (a.index >= 0 && a.index < LAYOUT_COUNT)
        {
            gSavedSettings.setS32("SLPhotoStudioScopeLayout", a.index);
        }
        mMenuPane = -1;
    }
    else if (a.act == slps::A_PRESS && a.widget == W_LOG_CHECK)
    {
        gSavedSettings.setBOOL("SLPhotoStudioScopeLogScale", !useLogScale());
    }
}

bool SLPhotoStudioScopesPage::contextMenu(Menu& out)
{
    if (mMenuPane < 0)
    {
        return false;
    }
    out.items.clear();
    out.checked.clear();
    const EMode current = paneMode(mMenuPane);
    for (const MenuItem& item : PANE_MENU)
    {
        out.items.emplace_back(item.label);
        out.checked.push_back(item.mode == current);
    }
    return true;
}

bool SLPhotoStudioScopesPage::plot(int row, int widget, float wDp, float hDp, slps::Mesh& out)
{
    const int pane = paneFor(row, widget);
    if (pane < 0)
    {
        return false;
    }
    out.clear();
    if (wDp <= 0.f || hDp <= 0.f)
    {
        return true;
    }

    const SLScopeData& data = gPipeline.getScopeData();
    const EMode mode = paneMode(pane);
    const Theme t = theme();
    if (mode == MODE_VECTOR)
    {
        drawVectorscope(out, data, wDp, hDp, t);
    }
    else if (isWaveMode(mode))
    {
        drawWaveform(out, data, mode, wDp, hDp, t);
    }
    else
    {
        drawHistogram(out, data, mode, wDp, hDp, t);
    }
    return true;
}

std::uint64_t SLPhotoStudioScopesPage::fingerprint() const
{
    // LLPipeline keeps no sample serial: mScopeData is blended in place on each capture. This hashes what a
    // capture always moves (sample count, peaks, clipping, the 4 x 256 bins) and what the plots draw from.
    const SLScopeData& data = gPipeline.getScopeData();
    Fnv f;
    f.addInt(data.getSampleCount());
    f.addInt(gPipeline.mScopeW);
    f.addInt(gPipeline.mScopeH);
    f.addF32(data.getChromaPeak());
    for (int c = 0; c < SLScopeData::CH_COUNT; ++c)
    {
        const auto ch = (SLScopeData::EChannel)c;
        f.addF32(data.getPeak(ch));
        f.addF32(data.getWavePeak(ch));
        f.addF32(data.getClippedLow(ch));
        f.addF32(data.getClippedHigh(ch));
        for (int i = 0; i < SLScopeData::BIN_COUNT; ++i)
        {
            f.addF32(data.getBin(ch, i));
        }
    }
    // The settings: a pane's scope can change with no row changing (Single shows no caption), and another
    // panel or Debug Settings can change any of them.
    f.addInt(currentLayout());
    f.addInt(useLogScale() ? 1 : 0);
    for (int p = 0; p < MAX_PANES; ++p)
    {
        f.addInt(paneMode(p));
    }
    return f.h;
}

bool SLPhotoStudioScopesPage::plotsChanged()
{
    const std::uint64_t print = fingerprint();
    if (mHavePrint && print == mLastPrint)
    {
        return false;
    }
    mHavePrint = true;
    mLastPrint = print;
    return true;
}
