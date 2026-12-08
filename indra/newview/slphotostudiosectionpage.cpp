/**
 * @file slphotostudiosectionpage.cpp
 * @brief Photo Studio (#1669): a section page's rows. See slphotostudiosectionpage.h.
 *
 * The section logic was Alchemy Viewer's Lightbox floater (alfloaterlightbox.cpp), then the classic
 * SLPanelPhotoStudioSection; Rye Mutt's notice and terms in slphotostudio.h cover it.
 */

#include "llviewerprecompiledheaders.h"
#include "slphotostudiosectionpage.h"

#include "slphotostudiocatalog.h"

#include <filesystem>
#include "fsyspath.h"

#include "llenvironment.h"
#include "llfile.h"
#include "llfloaterpopout.h"
#include "llfloaterreg.h"
#include "llhazeenv.h"
#include "lltimer.h"
#include "llviewercontrol.h"
#include "llviewerwindow.h" // gDisplayFOV, gDisplayCameraPos (Cam readouts)
#include "pipeline.h"
#include "slcolorwheelmodel.h"
#include "slcurvemodel.h"
#include "slgodraysavail.h"
#include "slphotostudiohaze.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <set>

namespace
{
using namespace slpscat;

constexpr const char* HAZE_START = "RenderVKHazeStartDistance";
constexpr const char* HAZE_OPACITY = "RenderVKHazeMaxOpacity";
// How long a caption stays lit after Find went to its setting.
constexpr double LIT_SECONDS = 2.5;

bool is(const char* a, const char* b)
{
    return a && b && std::strcmp(a, b) == 0;
}

LLControlVariable* control(const char* name)
{
    return (name && *name) ? gSavedSettings.getControl(name).get() : nullptr;
}

bool boolOf(const char* name, bool fallback)
{
    LLControlVariable* c = control(name);
    return c ? c->getValue().asBoolean() : fallback;
}

// The vec3_<Setting>_<n> naming of a vector row's spinners.
bool parseVec3(const char* name, std::string& setting, int& component)
{
    if (!name || std::strncmp(name, "vec3_", 5) != 0)
        return false;
    const std::string s(name);
    const size_t sep = s.rfind('_');
    if (sep <= 5 || sep + 2 != s.size())
        return false;
    const int c = s[sep + 1] - '0';
    if (c < 0 || c > 2)
        return false;
    setting = s.substr(5, sep - 5);
    component = c;
    return true;
}

// A typed value for a setting from a combo item's value text.
LLSD typedValue(LLControlVariable* c, const char* text)
{
    const std::string v = text ? text : "";
    switch (c->type())
    {
        case TYPE_S32:
            return LLSD(std::atoi(v.c_str()));
        case TYPE_U32:
            return LLSD::Integer((U32)std::strtoul(v.c_str(), nullptr, 10));
        case TYPE_F32:
            return LLSD(std::atof(v.c_str()));
        case TYPE_BOOLEAN:
        {
            bool b = false;
            LLStringUtil::convertToBOOL(v, b);
            return LLSD::Boolean(b);
        }
        default:
            return LLSD::String(v);
    }
}

bool sameValue(LLControlVariable* c, const char* text)
{
    const LLSD now = c->getValue();
    const LLSD want = typedValue(c, text);
    if (now.isReal() || want.isReal())
        return std::fabs(now.asReal() - want.asReal()) < 1e-5;
    if (now.isInteger() || now.isBoolean())
        return now.asInteger() == want.asInteger();
    return now.asString() == want.asString();
}

std::string formatNumber(double v, int decimals)
{
    return llformat("%.*f", llclamp(decimals, 0, 6), v);
}

std::string hexColour(const LLSD& v)
{
    const auto c = [&](int i) { return llclamp(int(std::lround(llclamp(v[i].asReal(), 0.0, 1.0) * 255.0)), 0, 255); };
    return llformat("#%02x%02x%02x", c(0), c(1), c(2));
}

// The tone curve's channel list (the classic tone_curve_channel combo): its items are in the catalog.
SLToneCurveSet loadToneCurveSet()
{
    SLToneCurveSet curves;
    for (S32 c = 0; c < SLToneCurveSet::CH_COUNT; ++c)
    {
        const SLToneCurveSet::EChannel channel = static_cast<SLToneCurveSet::EChannel>(c);
        curves.setCurveFromLLSD(channel, gSavedSettings.getLLSD(SLToneCurveSet::settingName(channel)));
    }
    return curves;
}

// Ghosts of the channels not being edited, and the solid handle colour of the one that is.
const std::uint8_t CHANNEL_TINT[3][4] = { { 204, 64, 64, 140 }, { 64, 204, 89, 140 }, { 89, 128, 230, 140 } };
const std::uint8_t CHANNEL_SOLID[3][4] = { { 230, 77, 77, 255 }, { 77, 217, 102, 255 }, { 102, 140, 242, 255 } };
const std::uint8_t COMPOSITE_TINT[4] = { 217, 217, 217, 102 };

const char* const SPLIT_TONE_SHADOW = "RenderSplitToneShadowTint";
const char* const SPLIT_TONE_MIDTONE = "RenderSplitToneMidtoneTint";
const char* const SPLIT_TONE_HIGHLIGHT = "RenderSplitToneHighlightTint";
const char* const SPLIT_TONE_AMOUNT = "RenderSplitToneAmount";
const char* const SPLIT_TONE_MIDTONE_AMOUNT = "RenderSplitToneMidtoneAmount";
const char* const SPLIT_TONE_BALANCE = "RenderSplitToneBalance";
const char* const SPLIT_TONE_SHADOW_WIDTH = "RenderSplitToneShadowWidth";
const char* const SPLIT_TONE_HIGHLIGHT_WIDTH = "RenderSplitToneHighlightWidth";

// The tone curve presets (menu_photo_studio_curve_presets.xml): point lists, both axes 0..1.
struct CurvePreset
{
    const char* label;
    std::vector<SLCurveModel::Point> points;
};
const std::vector<CurvePreset>& curvePresets()
{
    static const std::vector<CurvePreset> presets = {
        { "Linear", { { 0.f, 0.f }, { 1.f, 1.f } } },
        { "Soft S", { { 0.f, 0.f }, { 0.25f, 0.21f }, { 0.75f, 0.79f }, { 1.f, 1.f } } },
        { "Strong S", { { 0.f, 0.f }, { 0.25f, 0.16f }, { 0.75f, 0.84f }, { 1.f, 1.f } } },
        { "Fade", { { 0.f, 0.08f }, { 0.3f, 0.32f }, { 1.f, 1.f } } },
        { "Matte", { { 0.f, 0.08f }, { 0.3f, 0.32f }, { 0.75f, 0.76f }, { 1.f, 0.94f } } },
    };
    return presets;
}

// ---- plot geometry ----
constexpr float HANDLE_R = 4.f;   // dp
constexpr float GRAB_SLOP = 4.f;

struct Plot
{
    float w, h;
    float px(float gx) const { return HANDLE_R + llclamp(gx, 0.f, 1.f) * (w - 2.f * HANDLE_R); }
    float py(float gy) const { return (h - HANDLE_R) - llclamp(gy, 0.f, 1.f) * (h - 2.f * HANDLE_R); }
    float gx(float x) const { return llclamp((x - HANDLE_R) / std::max(1.f, w - 2.f * HANDLE_R), 0.f, 1.f); }
    float gy(float y) const { return llclamp(((h - HANDLE_R) - y) / std::max(1.f, h - 2.f * HANDLE_R), 0.f, 1.f); }
    bool inPlot(float x, float y) const { return x >= HANDLE_R && x <= w - HANDLE_R && y >= HANDLE_R && y <= h - HANDLE_R; }
};

void line(slps::Mesh& m, float ax, float ay, float bx, float by, float width, const std::uint8_t c[4])
{
    const float dx = bx - ax, dy = by - ay;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (!(len > 0.f))
        return;
    const float nx = -dy / len * width * 0.5f, ny = dx / len * width * 0.5f;
    m.quad(ax + nx, ay + ny, bx + nx, by + ny, bx - nx, by - ny, ax - nx, ay - ny, c[0], c[1], c[2], c[3]);
}

void polyline(slps::Mesh& m, const std::vector<std::pair<float, float>>& pts, float width, const std::uint8_t c[4], bool closed = false)
{
    for (size_t i = 0; i + 1 < pts.size(); ++i)
        line(m, pts[i].first, pts[i].second, pts[i + 1].first, pts[i + 1].second, width, c);
    if (closed && pts.size() > 2)
        line(m, pts.back().first, pts.back().second, pts.front().first, pts.front().second, width, c);
}

void disc(slps::Mesh& m, float cx, float cy, float r, const std::uint8_t c[4], int steps = 20)
{
    const int base = int(m.vertices.size());
    m.vertices.push_back({ cx, cy, c[0], c[1], c[2], c[3] });
    for (int i = 0; i <= steps; ++i)
    {
        const float a = F_TWO_PI * float(i) / float(steps);
        m.vertices.push_back({ cx + std::cos(a) * r, cy + std::sin(a) * r, c[0], c[1], c[2], c[3] });
    }
    for (int i = 0; i < steps; ++i)
    {
        m.indices.push_back(base);
        m.indices.push_back(base + 1 + i);
        m.indices.push_back(base + 2 + i);
    }
}

void ring(slps::Mesh& m, float cx, float cy, float r, float width, const std::uint8_t c[4], int steps = 20)
{
    std::vector<std::pair<float, float>> pts;
    for (int i = 0; i < steps; ++i)
    {
        const float a = F_TWO_PI * float(i) / float(steps);
        pts.emplace_back(cx + std::cos(a) * r, cy + std::sin(a) * r);
    }
    polyline(m, pts, width, c, true);
}

const std::uint8_t BG[4] = { 30, 33, 38, 255 };
const std::uint8_t GRID[4] = { 70, 75, 84, 255 };
const std::uint8_t WHITE[4] = { 255, 255, 255, 255 };
const std::uint8_t HANDLE_RING[4] = { 200, 204, 210, 255 };
const std::uint8_t FRAME[4] = { 90, 96, 106, 255 };

void frameAndGrid(slps::Mesh& m, const Plot& p, int divisions, bool diagonal)
{
    m.rect(0.f, 0.f, p.w, p.h, BG[0], BG[1], BG[2], BG[3]);
    for (int i = 1; i < divisions; ++i)
    {
        const float f = float(i) / float(divisions);
        line(m, p.px(f), p.py(0.f), p.px(f), p.py(1.f), 1.f, GRID);
        line(m, p.px(0.f), p.py(f), p.px(1.f), p.py(f), 1.f, GRID);
    }
    if (diagonal)
        line(m, p.px(0.f), p.py(0.f), p.px(1.f), p.py(1.f), 1.f, GRID);
}

template <typename Fn> std::vector<std::pair<float, float>> sample(const Plot& p, Fn&& fn, int samples)
{
    std::vector<std::pair<float, float>> pts;
    pts.reserve(samples);
    for (int i = 0; i < samples; ++i)
    {
        const float gx = float(i) / float(samples - 1);
        pts.emplace_back(p.px(gx), p.py(fn(gx)));
    }
    return pts;
}

template <typename Fn> void fill(slps::Mesh& m, const Plot& p, Fn&& fn, const std::uint8_t c[4], int samples)
{
    const auto pts = sample(p, fn, samples);
    const float base = p.py(0.f);
    for (size_t i = 0; i + 1 < pts.size(); ++i)
        m.quad(pts[i].first, pts[i].second, pts[i + 1].first, pts[i + 1].second, pts[i + 1].first, base, pts[i].first, base, c[0], c[1],
               c[2], c[3]);
}

struct Handle
{
    std::string name;
    float x = 0.f, y = 0.f;
    bool lockX = false, lockY = false;
    std::uint8_t c[4] = { 255, 255, 255, 255 };
};

// The tone curve's handles (one per point of the selected curve) and the split tone graph's three.
std::vector<Handle> toneHandles(int combo_channel)
{
    const SLToneCurveSet curves = loadToneCurveSet();
    const SLToneCurveSet::EChannel channel = SLToneCurveSet::channelFromCombo(combo_channel);
    const SLCurveModel& selected = curves.curve(channel);
    std::vector<Handle> out;
    const std::vector<SLCurveModel::Point>& points = selected.getPoints();
    for (size_t i = 0; i < points.size(); ++i)
    {
        Handle h;
        h.x = points[i].mX;
        h.y = points[i].mY;
        h.lockX = (i == 0 || i + 1 == points.size()); // the model pins the ends
        const std::uint8_t* c = channel == SLToneCurveSet::CH_MASTER ? WHITE : CHANNEL_SOLID[channel - SLToneCurveSet::CH_RED];
        std::copy(c, c + 4, h.c);
        out.push_back(h);
    }
    return out;
}

void bandColour(const char* key, F32 strength, std::uint8_t out[4])
{
    // A band wears the tint it applies, normalised as the renderer normalises it; half brightness so a neutral
    // band is mid grey. Alpha follows the amount and never reaches zero.
    const LLColor3 tint = gSavedSettings.getColor3(key);
    const F32 luma = llmax(tint.mV[0] * 0.2126f + tint.mV[1] * 0.7152f + tint.mV[2] * 0.0722f, 1e-4f);
    for (int i = 0; i < 3; ++i)
        out[i] = (std::uint8_t)llclamp(int(std::lround(llclamp(tint.mV[i] / luma * 0.5f, 0.f, 1.f) * 255.f)), 0, 255);
    out[3] = (std::uint8_t)llclamp(int(std::lround((0.16f + 0.44f * strength) * 255.f)), 0, 255);
}

std::vector<Handle> splitHandles()
{
    const F32 mid = SLCurveModel::splitToneMid(gSavedSettings.getF32(SPLIT_TONE_BALANCE));
    const F32 amount = llclamp(gSavedSettings.getF32(SPLIT_TONE_AMOUNT), 0.f, 1.f);
    const F32 ws = llmax(gSavedSettings.getF32(SPLIT_TONE_SHADOW_WIDTH), SLCurveModel::SPLIT_TONE_MIN_WIDTH);
    const F32 wh = llmax(gSavedSettings.getF32(SPLIT_TONE_HIGHLIGHT_WIDTH), SLCurveModel::SPLIT_TONE_MIN_WIDTH);
    std::vector<Handle> out;
    Handle balance;
    balance.name = "balance";
    balance.x = mid;
    balance.y = 1.f;
    balance.lockY = true;
    out.push_back(balance);
    // A ramp that runs off the plot has its handle held at the edge, locked and dimmed: the slider is its control.
    const auto edge = [&](const char* name, F32 true_x, const char* tint_key)
    {
        Handle h;
        h.name = name;
        h.x = llclamp(true_x, 0.f, 1.f);
        h.y = 1.f;
        h.lockY = true;
        const bool parked = true_x < 0.f || true_x > 1.f;
        h.lockX = parked;
        bandColour(tint_key, amount, h.c);
        h.c[3] = parked ? 128 : 255;
        out.push_back(h);
    };
    edge("shadow_edge", mid - ws, SPLIT_TONE_SHADOW);
    edge("highlight_edge", mid + wh, SPLIT_TONE_HIGHLIGHT);
    return out;
}

int hitHandle(const std::vector<Handle>& handles, const Plot& p, float x, float y)
{
    const float grab = HANDLE_R + GRAB_SLOP;
    int best = -1;
    float best_d = grab * grab + 1.f;
    for (int i = 0; i < (int)handles.size(); ++i)
    {
        const float dx = x - p.px(handles[i].x), dy = y - p.py(handles[i].y);
        const float d = dx * dx + dy * dy;
        if (d < best_d) // strictly nearer: overlapping handles go to the earlier one
        {
            best_d = d;
            best = i;
        }
    }
    return best;
}

void drawHandles(slps::Mesh& m, const Plot& p, const std::vector<Handle>& handles, int active)
{
    for (int i = 0; i < (int)handles.size(); ++i)
    {
        const float cx = p.px(handles[i].x), cy = p.py(handles[i].y);
        disc(m, cx, cy, HANDLE_R, handles[i].c, 16);
        ring(m, cx, cy, HANDLE_R, 1.5f, i == active ? WHITE : HANDLE_RING, 20);
    }
}

// ---- the colour wheels ----
constexpr float RING_THICKNESS = 10.f;
constexpr float PUCK_R = 4.f;
constexpr int RING_STEPS = 72;

SLColorWheelModel wheelModel(const Widget& cw)
{
    SLColorWheelModel model;
    model.configure(cw.centre, cw.minV, cw.maxV, cw.lockMaster);
    model.reset();
    if (LLControlVariable* c = control(cw.control))
    {
        const LLSD v = c->getValue();
        if (v.isArray() && v.size() >= 3)
            model.setRGB(LLVector3((F32)v[0].asReal(), (F32)v[1].asReal(), (F32)v[2].asReal()));
    }
    return model;
}

void writeWheel(const Widget& cw, const SLColorWheelModel& model)
{
    LLControlVariable* c = control(cw.control);
    if (!c)
        return;
    LLSD out = LLSD::emptyArray();
    for (int i = 0; i < 3; ++i)
        out.append(LLSD::Real(model.getRGB().mV[i]));
    c->setValue(out);
}

// The user's LUTs (nothing is bundled, #676): what the renderer's loader reads.
std::vector<std::pair<std::string, std::string>> userLuts()
{
    static const std::vector<std::string> extensions = { "cube", "tga", "png", "jpg", "jpeg", "bmp", "webp" };
    std::vector<std::pair<std::string, std::string>> found;
    const std::string scan_dir = gDirUtilp->getExpandedFilename(LL_PATH_USER_SETTINGS, "colorlut");
    std::error_code ec;
    std::filesystem::path scan_path = fsyspath(scan_dir);
    if (!std::filesystem::is_directory(scan_path, ec) || ec)
        return found;
    std::filesystem::directory_iterator end;
    for (std::filesystem::directory_iterator entry(scan_path, ec); entry != end && !ec; entry.increment(ec))
    {
        std::error_code entry_ec;
        if (!entry->is_regular_file(entry_ec) || entry_ec)
            continue;
#if LL_WINDOWS
        std::string entry_stem = ll_convert_wide_to_string(entry->path().stem().native());
        std::string entry_filename = ll_convert_wide_to_string(entry->path().filename().native());
#else
        std::string entry_stem = entry->path().stem().native();
        std::string entry_filename = entry->path().filename().native();
#endif
        const std::string exten = gDirUtilp->getExtension(entry_filename);
        if (std::find(extensions.begin(), extensions.end(), exten) == extensions.end())
            continue;
        found.emplace_back(std::move(entry_stem), std::move(entry_filename));
    }
    if (ec)
        LL_WARNS() << "Error reading LUT directory " << scan_dir << ": " << ec.message() << LL_ENDL;
    return found;
}

// The tonemapper rows: greyed unless their operator is chosen (and none in vintage mode).
int tonemapperOf(const char* name)
{
    static const std::pair<const char*, int> rows[] = {
        { "tone_aces_white", 2 }, { "tone_reinhard_white", 3 }, { "tone_filmic_white", 4 }, { "tone_agx_contrast", 6 }, { "tone_agx_white", 6 },
    };
    if (!name)
        return -1;
    std::string base(name);
    if (base.size() > 4 && base.compare(base.size() - 4, 4, "_rst") == 0)
        base.erase(base.size() - 4);
    for (const auto& [row, type] : rows)
        if (base == row)
            return type;
    return -1;
}

bool isGodRays(const char* name)
{
    for (const char* n : { "godrays_label", "godrays_combo", "godrays_rst", "godrays_intensity", "godrays_intensity_rst" })
        if (is(name, n))
            return true;
    return false;
}

bool isLegacyFogLight(const char* name)
{
    for (const char* n : { "fog_ambient", "fog_ambient_rst", "fog_sun", "fog_sun_rst" })
        if (is(name, n))
            return true;
    return false;
}

// The section switches drive LLPipeline::sGradeBypassMask: session state with no setting behind it.
U32 bypassBit(const char* which)
{
    static const std::pair<const char*, U32> bits[] = {
        { "basic", LLPipeline::GRADE_BYPASS_BASIC }, { "primaries", LLPipeline::GRADE_BYPASS_PRIMARIES },
        { "split", LLPipeline::GRADE_BYPASS_SPLIT }, { "lut", LLPipeline::GRADE_BYPASS_LUT },
        { "curve", LLPipeline::GRADE_BYPASS_CURVE },
    };
    for (const auto& [n, bit] : bits)
        if (is(which, n))
            return bit;
    return 0;
}

int sectionIndex(const std::string& name)
{
    for (int i = 0; i < kSectionCount; ++i)
        if (name == kSections[i].name)
            return i;
    return -1;
}
} // namespace

SLPhotoStudioSectionPage::SLPhotoStudioSectionPage(const SLPhotoStudio::SectionDef& def) : mDef(def)
{
    // The LUT list, read once as the classic panel read it when built; a saved name no longer on disk (a LUT that
    // used to be bundled, a deleted file) falls back to None quietly.
    if (mDef.mPage == "look")
    {
        mLuts = userLuts();
        const std::string saved = gSavedSettings.getString("RenderColorGradeLUT");
        if (!saved.empty() && std::none_of(mLuts.begin(), mLuts.end(), [&](const auto& e) { return e.second == saved; }))
            gSavedSettings.setString("RenderColorGradeLUT", "");
    }
}

SLPhotoStudioSectionPage::~SLPhotoStudioSectionPage()
{
    if (mLensDirtHeld)
        gPipeline.mLensDirtSliderHeld = false;
}

void SLPhotoStudioSectionPage::hidden()
{
    if (mLensDirtHeld)
    {
        gPipeline.mLensDirtSliderHeld = false;
        mLensDirtHeld = false;
    }
}

bool SLPhotoStudioSectionPage::sectionShown(int section) const
{
    const Section& s = kSections[section];
    return mDef.shows(s.page, s.name) && SLPhotoStudio::shownForRenderer(s.name);
}

bool SLPhotoStudioSectionPage::sectionOpen(int section) const
{
    const auto found = mOpen.find(section);
    return found != mOpen.end() ? found->second : kSections[section].expanded;
}

int SLPhotoStudioSectionPage::catalogWidget(int row, int widget) const
{
    if (row < 0 || row >= (int)mRefs.size() || mRefs[row].row < 0)
        return -1;
    const Row& r = kRows[mRefs[row].row];
    return (widget >= 0 && widget < r.count) ? r.first + widget : -1;
}

void SLPhotoStudioSectionPage::rows(std::vector<slps::Row>& out)
{
    out.clear();
    mRefs.clear();
    if (mLitUntil > 0.0 && LLTimer::getTotalSeconds() > mLitUntil)
    {
        mLitUntil = 0.0;
        mLitKey.clear();
    }
    for (int s = 0; s < kSectionCount; ++s)
    {
        if (!sectionShown(s))
            continue;
        slps::Row head;
        head.kind = slps::R_HEAD;
        head.title = kSections[s].title;
        head.open = sectionOpen(s);
        out.push_back(head);
        mRefs.push_back({ s, -1 });
        if (!head.open)
            continue;
        for (int r = kSections[s].firstRow; r < kSections[s].firstRow + kSections[s].rowCount; ++r)
        {
            slps::Row row;
            row.kind = slps::R_LINE;
            const int h = kRows[r].h;
            row.height = h > 24 ? float(h + 6) : 0.f;
            for (int i = kRows[r].first; i < kRows[r].first + kRows[r].count; ++i)
            {
                slps::Widget w;
                fillWidget(i, w);
                row.w.push_back(std::move(w));
            }
            out.push_back(std::move(row));
            mRefs.push_back({ s, r });
        }
    }
}

void SLPhotoStudioSectionPage::fillWidget(int index, slps::Widget& w)
{
    const Widget& cw = kWidgets[index];
    LLControlVariable* c = control(cw.control);
    w.tip = cw.tip ? cw.tip : "";
    w.width = float(cw.w);
    w.fill = cw.fill;
    w.enabled = (!cw.enabledControl || boolOf(cw.enabledControl, true)) && (!cw.disabledControl || !boolOf(cw.disabledControl, false));
    w.wrap = cw.wrap || (cw.kind == K_TEXT && cw.h > 20);
    if (cw.h > 24)
        w.height = float(cw.h);

    switch (cw.kind)
    {
        case K_TEXT:
            w.kind = slps::W_TEXT;
            w.label = cw.label ? cw.label : "";
            // A sub-heading (the classic bold 15-high captions above a group of rows).
            w.strong = cw.name && std::strstr(cw.name, "_hdr") != nullptr;
            break;
        case K_SLIDER:
        case K_SPINNER:
        {
            w.kind = cw.kind == K_SLIDER ? slps::W_SLIDER : slps::W_SPINNER;
            w.label = (cw.label && cw.labelWidth > 0) ? cw.label : (cw.kind == K_SPINNER && cw.label ? cw.label : "");
            w.labelW = float(cw.labelWidth);
            w.editable = cw.kind == K_SPINNER || cw.editText;
            double v = 0.0;
            std::string setting;
            int component = 0;
            if (parseVec3(cw.name, setting, component))
            {
                if (LLControlVariable* vc = control(setting.c_str()))
                    v = vc->getValue()[component].asReal();
            }
            else if (is(cw.name, "haze_RenderVKHazeStartDistance") || is(cw.name, "haze_RenderVKHazeMaxOpacity"))
            {
                const LLHazeDisplay resolved = llGetHazeDisplay();
                const bool start = is(cw.name, "haze_RenderVKHazeStartDistance");
                v = start ? resolved.startDistance : resolved.maxOpacity * 100.f;
                const bool manual = SLPhotoStudioHaze::isManual(gSavedSettings.getF32(start ? HAZE_START : HAZE_OPACITY));
                w.enabled = resolved.physicalActive && manual;
            }
            else if (is(cw.name, "day_time"))
            {
                if (SLPhotoStudio* studio = SLPhotoStudio::find())
                {
                    const SLPhotoStudio::DayCycleState& day = studio->getDayCycleState();
                    v = day.mPosition;
                    w.enabled = day.mCanChange && day.mFrozen && day.mHasDay;
                }
                else
                    w.enabled = false;
            }
            else if (c)
                v = c->getValue().asReal();
            w.value = formatNumber(v, cw.decimals);
            const float span = cw.maxV - cw.minV;
            w.fraction = span > 0.f ? llclamp(float((v - cw.minV) / span), 0.f, 1.f) : 0.f;
            break;
        }
        case K_CHECK:
            w.kind = slps::W_CHECK;
            w.label = cw.label ? cw.label : "";
            if (c)
                w.on = c->getValue().asBoolean();
            if (is(cw.func, "PhotoStudio.ToggleSection"))
                w.on = (LLPipeline::sGradeBypassMask & bypassBit(cw.param)) == 0;
            else if (is(cw.name, "cam_show_fov"))
                w.on = gDisplayFOV;
            else if (is(cw.name, "cam_show_position"))
                w.on = gDisplayCameraPos;
            else if (is(cw.name, "day_freeze") || is(cw.name, "day_pause_clouds"))
            {
                SLPhotoStudio* studio = SLPhotoStudio::find();
                const SLPhotoStudio::DayCycleState* day = studio ? &studio->getDayCycleState() : nullptr;
                if (is(cw.name, "day_freeze"))
                {
                    w.on = day && day->mFrozen;
                    w.enabled = day && day->mCanChange && day->mHasDay;
                }
                else
                    w.on = LLEnvironment::instance().isCloudScrollPaused();
            }
            else if (is(cw.name, "haze_start_auto") || is(cw.name, "haze_opacity_auto"))
            {
                const bool start = is(cw.name, "haze_start_auto");
                w.on = !SLPhotoStudioHaze::isManual(gSavedSettings.getF32(start ? HAZE_START : HAZE_OPACITY));
                w.enabled = llGetHazeDisplay().physicalActive;
            }
            else if (is(cw.name, "mist_on"))
                w.enabled = w.enabled && (llGetHazeDisplay().physicalActive || gSavedSettings.getU32("RenderVKVolumetricFog") != 0);
            break;
        case K_COMBO:
        {
            w.kind = slps::W_COMBO;
            if (is(cw.name, "colorlut_combo"))
            {
                // None, then the user's own LUTs (by file); the saved name is the file.
                const std::string saved = c ? c->getValue().asString() : std::string();
                for (int i = 0; i < cw.itemCount; ++i)
                {
                    const Item& it = kItems[cw.firstItem + i];
                    w.items.push_back(it.label ? it.label : "");
                    if (saved == (it.value ? it.value : ""))
                        w.chosen = i;
                }
                for (size_t i = 0; i < mLuts.size(); ++i)
                {
                    w.items.push_back(mLuts[i].first);
                    if (saved == mLuts[i].second)
                        w.chosen = int(cw.itemCount + i);
                }
            }
            else
            {
                for (int i = 0; i < cw.itemCount; ++i)
                {
                    const Item& it = kItems[cw.firstItem + i];
                    w.items.push_back(it.label ? it.label : "");
                    if (is(cw.name, "tone_curve_channel"))
                    {
                        if (it.value && std::atoi(it.value) == mToneChannel)
                            w.chosen = i;
                    }
                    else if (c && sameValue(c, it.value))
                        w.chosen = i;
                }
            }
            w.value = (w.chosen >= 0 && w.chosen < (int)w.items.size()) ? w.items[w.chosen] : (c ? c->getValue().asString() : std::string());
            break;
        }
        case K_BUTTON:
            w.kind = slps::W_BUTTON;
            w.label = cw.label ? cw.label : "";
            if (is(cw.icon, "Refresh_Off") && w.label.empty())
                w.icon = "reset";
            if (is(cw.name, "reference_clear"))
                w.enabled = gPipeline.hasReferenceStill();
            else if (is(cw.name, "day_restore_environment") || is(cw.func, "PhotoStudio.DayPreset"))
            {
                SLPhotoStudio* studio = SLPhotoStudio::find();
                const SLPhotoStudio::DayCycleState* day = studio ? &studio->getDayCycleState() : nullptr;
                if (is(cw.name, "day_restore_environment"))
                    w.enabled = day && day->mCanChange && day->mFrozen;
                else
                {
                    static const char* const presets[] = { "sunrise", "noon", "sunset", "midnight" };
                    int which = -1;
                    for (int i = 0; i < 4; ++i)
                        if (is(cw.param, presets[i]))
                            which = i;
                    w.enabled = day && day->mCanChange && day->mHasDay && which >= 0 && day->mPresent[which];
                }
            }
            else if (is(cw.name, "haze_start_rst") || is(cw.name, "haze_opacity_rst"))
                w.enabled = llGetHazeDisplay().physicalActive;
            break;
        case K_SWATCH:
            w.kind = slps::W_SWATCH;
            w.colour = c ? hexColour(c->getValue()) : std::string("#000000");
            break;
        case K_WHEEL:
        {
            w.kind = slps::W_WHEEL;
            w.label = cw.label ? cw.label : "";
            w.noMaster = cw.lockMaster;
            const SLColorWheelModel model = wheelModel(cw);
            const float span = model.getMax() - model.getMin();
            w.fraction = span > 0.f ? llclamp((model.getMaster() - model.getMin()) / span, 0.f, 1.f) : 0.f;
            w.value = formatNumber(model.getMaster(), 2);
            for (int i = 0; i < 3; ++i)
                w.fields.push_back(formatNumber(model.getRGB().mV[i], 2));
            break;
        }
        case K_CURVE:
            w.kind = slps::W_PLOT;
            break;
        case K_MENU:
            w.kind = slps::W_MENU;
            w.label = cw.label ? cw.label : "";
            for (const CurvePreset& p : curvePresets())
                w.items.push_back(p.label);
            break;
    }

    // The rows whose state is not a plain binding.
    if (const int type = tonemapperOf(cw.name); type >= 0)
        w.enabled = gSavedSettings.getBOOL("RenderHDREnabled") && gSavedSettings.getS32("SlipstreamRenderTonemapType") == type;
    if (is(cw.name, "reference_mode"))
        w.enabled = gPipeline.hasReferenceStill();
    else if (is(cw.name, "reference_position"))
        w.enabled = gPipeline.hasReferenceStill() && gSavedSettings.getS32("RenderReferenceWipeMode") == 1;
    if (isGodRays(cw.name))
    {
        // Volumetric fog and the physical sky replace the pass; the values are kept, the controls greyed with why.
        const bool available = SLGodRays::availableFromSettings();
        w.enabled = w.enabled && available;
        if (!available)
            w.tip = SLGodRays::unavailableTip();
    }
    if (isLegacyFogLight(cw.name))
    {
        const bool physical = llGetHazeDisplay().physicalActive;
        w.enabled = w.enabled && !physical && gSavedSettings.getU32("RenderVKVolumetricFog") != 0;
    }
    if (is(cw.name, "haze_inactive"))
        w.label = llGetHazeDisplay().physicalActive ? "" : "Physical sky is inactive; these settings are retained.";
    else if (is(cw.name, "haze_start_resolved") || is(cw.name, "haze_opacity_resolved"))
    {
        const LLHazeDisplay resolved = llGetHazeDisplay();
        const bool start = is(cw.name, "haze_start_resolved");
        w.label = llformat("Resolved: %.1f %s (%s)", start ? resolved.startDistance : resolved.maxOpacity * 100.f, start ? "m" : "%",
                           LLHaze::sourceName(start ? resolved.startSource : resolved.opacitySource));
    }
    // Find's target: its caption lit for a moment (the control's own label, else the text to its left).
    if (!mLitKey.empty() && cw.kind == K_TEXT && cw.label)
    {
        for (const Setting& s : kSettings)
            if (mLitKey == s.key)
            {
                const Row& r = kRows[s.row];
                if (index >= r.first && index < r.first + r.count && std::string(cw.label).compare(0, std::strlen(s.caption), s.caption) == 0)
                    w.lit = true;
                break;
            }
    }
    if (!mLitKey.empty() && (cw.kind == K_SLIDER || cw.kind == K_CHECK || cw.kind == K_WHEEL) && is(cw.control, mLitKey.c_str()))
        w.lit = true;
}

void SLPhotoStudioSectionPage::act(const slps::Action& a)
{
    if (a.row < 0 || a.row >= (int)mRefs.size())
        return;
    if (mRefs[a.row].row < 0)
    {
        // A section's header opens or closes it.
        if (a.act == slps::A_PRESS)
            mOpen[mRefs[a.row].section] = !sectionOpen(mRefs[a.row].section);
        return;
    }
    const int index = catalogWidget(a.row, a.widget);
    if (index >= 0)
        actOn(index, a);
}

void SLPhotoStudioSectionPage::actOn(int index, const slps::Action& a)
{
    const Widget& cw = kWidgets[index];
    LLControlVariable* c = control(cw.control);
    SLPhotoStudio* studio = SLPhotoStudio::find();

    if (cw.kind == K_WHEEL)
    {
        onWheel(index, a);
        return;
    }
    if (cw.kind == K_CURVE)
    {
        if (a.act != slps::A_POINTER)
            return;
        if (a.phase == slps::PH_DOWN)
            mDragWidget = index;
        else if (a.phase == slps::PH_MOVE && mDragWidget != index)
            return; // a drag belongs to the plot it started on
        if (is(cw.name, "tone_curve_graph"))
            onToneCurvePointer(a);
        else
            onSplitTonePointer(a);
        if (a.phase == slps::PH_UP || a.phase == slps::PH_DOUBLE)
            mDragWidget = -1;
        return;
    }
    if (cw.kind == K_MENU)
    {
        // The tone curve presets: one setting, the selected curve.
        if (a.act == slps::A_CHOOSE && a.index >= 0 && a.index < (int)curvePresets().size())
        {
            SLCurveModel curve;
            curve.setPoints(curvePresets()[a.index].points);
            const SLToneCurveSet::EChannel channel = SLToneCurveSet::channelFromCombo(mToneChannel);
            if (LLControlVariable* cc = gSavedSettings.getControl(SLToneCurveSet::settingName(channel)))
                cc->set(SLToneCurveSet::pointsToLLSD(curve.getPoints()));
        }
        return;
    }

    switch (a.act)
    {
        case slps::A_PRESS:
        {
            if (cw.kind == K_CHECK)
            {
                if (is(cw.func, "PhotoStudio.ToggleSection"))
                    toggleBypass(cw.param);
                else if (is(cw.name, "cam_show_fov"))
                    gDisplayFOV = !gDisplayFOV;
                else if (is(cw.name, "cam_show_position"))
                    gDisplayCameraPos = !gDisplayCameraPos;
                else if (is(cw.name, "day_freeze"))
                {
                    if (studio)
                        studio->setDayFrozen(!studio->getDayCycleState().mFrozen);
                }
                else if (is(cw.name, "day_pause_clouds"))
                {
                    // Clouds drift on their own timer: a frozen sky with this off still has weather moving.
                    if (LLEnvironment::instance().isCloudScrollPaused())
                        LLEnvironment::instance().resumeCloudScroll();
                    else
                        LLEnvironment::instance().pauseCloudScroll();
                }
                else if (is(cw.name, "haze_start_auto"))
                    commitHazeAutomatic(0, SLPhotoStudioHaze::isManual(gSavedSettings.getF32(HAZE_START)));
                else if (is(cw.name, "haze_opacity_auto"))
                    commitHazeAutomatic(1, SLPhotoStudioHaze::isManual(gSavedSettings.getF32(HAZE_OPACITY)));
                else if (c)
                    c->setValue(LLSD(!c->getValue().asBoolean()));
                return;
            }
            if (cw.kind != K_BUTTON && cw.kind != K_SWATCH)
                return;
            if (cw.kind == K_SWATCH)
                return; // the view opens its editor
            if (is(cw.func, "PhotoStudio.ResetControlDefault") && cw.param)
            {
                const std::string key = cw.param;
                if (studio)
                    studio->resetSetting(key, studio->captionFor(key));
                else if (LLControlVariable* rc = gSavedSettings.getControl(key))
                    rc->resetToDefault(true);
            }
            else if (is(cw.func, "PhotoStudio.ResetSection") && cw.param)
                resetSection(cw.param);
            else if (is(cw.func, "PhotoStudio.ReferenceGrab"))
            {
                // Serviced on the next frame's blit: what is frozen is what the user sees as they click. The wipe
                // switching on is the feedback that the grab happened.
                LLFloaterPopout::showWorldView();
                gPipeline.requestReferenceStill();
                if (gSavedSettings.getS32("RenderReferenceWipeMode") == 0)
                    gSavedSettings.setS32("RenderReferenceWipeMode", 1);
            }
            else if (is(cw.func, "PhotoStudio.ReferenceClear"))
            {
                gSavedSettings.setS32("RenderReferenceWipeMode", 0);
                gPipeline.clearReferenceStill();
            }
            else if (is(cw.func, "PhotoStudio.PickWhiteBalance"))
            {
                if (studio)
                    studio->pickWhiteBalance();
            }
            else if (is(cw.func, "PhotoStudio.OpenLUTFolder"))
            {
                // The user's folder: the half of the pair that is theirs to put files in.
                const std::string dir = gDirUtilp->getExpandedFilename(LL_PATH_USER_SETTINGS, "colorlut");
                LLFile::mkdir(dir);
                gDirUtilp->openDir(dir);
            }
            else if (is(cw.func, "PhotoStudio.DayPreset") && cw.param)
            {
                if (studio)
                    studio->goToDayPreset(cw.param);
            }
            else if (is(cw.func, "PhotoStudio.RestoreEnvironment"))
            {
                if (studio)
                    studio->restoreEnvironment();
            }
            else if (is(cw.func, "PhotoStudio.ResetToneCurveChannel"))
            {
                const SLToneCurveSet::EChannel channel = SLToneCurveSet::channelFromCombo(mToneChannel);
                if (LLControlVariable* cc = gSavedSettings.getControl(SLToneCurveSet::settingName(channel)))
                    cc->resetToDefault(true);
            }
            else if (is(cw.func, "Floater.Toggle") && cw.param)
                LLFloaterReg::toggleInstance(cw.param);
            else if (is(cw.name, "haze_start_rst") || is(cw.name, "haze_opacity_rst"))
            {
                const char* key = is(cw.name, "haze_start_rst") ? HAZE_START : HAZE_OPACITY;
                if (studio)
                    studio->resetSetting(key, studio->captionFor(key));
                else
                    gSavedSettings.getControl(key)->resetToDefault(true);
            }
            return;
        }
        case slps::A_FRACTION:
        {
            if (cw.kind == K_SWATCH && c && a.part >= slps::P_R && a.part <= slps::P_B)
            {
                LLSD v = c->getValue();
                if (v.isArray() && v.size() >= 3)
                {
                    v[a.part - slps::P_R] = LLSD::Real(llclamp(a.fraction, 0.f, 1.f));
                    c->setValue(v);
                }
                return;
            }
            if (cw.kind != K_SLIDER)
                return;
            // The lens dirt plate is rebuilt when one of its parameters changes, too dear for every frame of a
            // drag: the renderer holds off while a slider is held and rebuilds on release.
            if (is(cw.downFunc, "PhotoStudio.LensDirtSliderDown"))
            {
                mLensDirtHeld = a.dragging;
                gPipeline.mLensDirtSliderHeld = a.dragging;
            }
            float value = cw.minV + llclamp(a.fraction, 0.f, 1.f) * (cw.maxV - cw.minV);
            if (cw.inc > 0.f)
                value = cw.minV + std::round((value - cw.minV) / cw.inc) * cw.inc;
            value = llclamp(value, cw.minV, cw.maxV);
            if (is(cw.name, "day_time"))
            {
                if (studio)
                    studio->scrubDay(value);
                return;
            }
            if (c)
                c->setValue(LLSD::Real(value));
            return;
        }
        case slps::A_STEP:
        case slps::A_TEXT:
        {
            if (cw.kind != K_SLIDER && cw.kind != K_SPINNER)
                return;
            double now = 0.0;
            std::string setting;
            int component = 0;
            const bool vec = parseVec3(cw.name, setting, component);
            const bool haze = is(cw.name, "haze_RenderVKHazeStartDistance") || is(cw.name, "haze_RenderVKHazeMaxOpacity");
            if (vec)
            {
                if (LLControlVariable* vc = control(setting.c_str()))
                    now = vc->getValue()[component].asReal();
            }
            else if (haze)
            {
                const LLHazeDisplay resolved = llGetHazeDisplay();
                now = is(cw.name, "haze_RenderVKHazeStartDistance") ? resolved.startDistance : resolved.maxOpacity * 100.f;
            }
            else if (is(cw.name, "day_time") && studio)
                now = studio->getDayCycleState().mPosition;
            else if (c)
                now = c->getValue().asReal();
            double value = now;
            if (a.act == slps::A_STEP)
                value = now + double(a.step) * (cw.inc > 0.f ? cw.inc : 0.01);
            else
            {
                char* end = nullptr;
                const double typed = std::strtod(a.text.c_str(), &end);
                if (end == a.text.c_str())
                    return; // not a number: nothing changes
                value = typed;
            }
            value = llclamp(value, (double)cw.minV, (double)cw.maxV);
            if (vec)
            {
                // The full component array so one spinner writes back one component; VEC3 and COL3 alike.
                LLControlVariable* vc = control(setting.c_str());
                if (!vc)
                    return;
                const LLSD current = vc->getValue();
                LLSD updated = LLSD::emptyArray();
                for (int i = 0; i < 3; ++i)
                    updated.append(LLSD(current[i].asReal()));
                updated[component] = LLSD::Real(value);
                vc->set(updated);
            }
            else if (haze)
                commitHazeValue(is(cw.name, "haze_RenderVKHazeStartDistance") ? 0 : 1, value);
            else if (is(cw.name, "day_time"))
            {
                if (studio)
                    studio->scrubDay((F32)value);
            }
            else if (c)
                c->setValue(LLSD::Real(value));
            return;
        }
        case slps::A_CHOOSE:
        {
            if (cw.kind != K_COMBO || a.index < 0)
                return;
            if (is(cw.name, "tone_curve_channel"))
            {
                if (a.index < cw.itemCount && kItems[cw.firstItem + a.index].value)
                    mToneChannel = std::atoi(kItems[cw.firstItem + a.index].value);
                return;
            }
            if (!c)
                return;
            if (a.index < cw.itemCount)
                c->setValue(typedValue(c, kItems[cw.firstItem + a.index].value));
            else if (is(cw.name, "colorlut_combo") && size_t(a.index - cw.itemCount) < mLuts.size())
                c->setValue(LLSD::String(mLuts[size_t(a.index - cw.itemCount)].second));
            return;
        }
        default:
            return;
    }
}

void SLPhotoStudioSectionPage::resetSection(const std::string& name)
{
    // The section and its _adv sibling, as Reset All always did.
    std::set<std::string> keys;
    std::string title = name;
    for (const std::string& n : { name, name + "_adv" })
    {
        const int s = sectionIndex(n);
        if (s < 0)
            continue;
        if (n == name)
            title = kSections[s].title;
        for (int k = kSections[s].firstKey; k < kSections[s].firstKey + kSections[s].keyCount; ++k)
            keys.insert(kSectionKeys[k]);
    }
    if (SLPhotoStudio* studio = SLPhotoStudio::find())
        studio->resetSettings(keys, title);
    else
        for (const std::string& key : keys)
            if (LLControlVariable* c = gSavedSettings.getControl(key))
                c->resetToDefault(true);
}

void SLPhotoStudioSectionPage::toggleBypass(const std::string& which)
{
    const U32 bit = bypassBit(which.c_str());
    if (!bit)
        return;
    // Ticked is the section on, so the bit (which suppresses) is set when the box is clear. Nothing goes to
    // gSavedSettings: a comparison built out of a grading setting would mark the active Look dirty.
    LLPipeline::sGradeBypassMask ^= bit;
}

void SLPhotoStudioSectionPage::commitHazeAutomatic(int which, bool automatic)
{
    const char* setting = which == 0 ? HAZE_START : HAZE_OPACITY;
    if (automatic)
    {
        gSavedSettings.setF32(setting, -1.f);
        return;
    }
    const LLHazeDisplay resolved = llGetHazeDisplay();
    const double value = which == 0 ? resolved.startDistance : resolved.maxOpacity;
    F32 preference;
    if (SLPhotoStudioHaze::preferenceFromDisplay(value, 1.0, which == 0 ? 512.0 : 0.95, preference))
        gSavedSettings.setF32(setting, preference);
}

void SLPhotoStudioSectionPage::commitHazeValue(int which, double display)
{
    F32 preference;
    if (SLPhotoStudioHaze::preferenceFromDisplay(display, which == 0 ? 1.0 : 100.0, which == 0 ? 512.0 : 0.95, preference))
        gSavedSettings.setF32(which == 0 ? HAZE_START : HAZE_OPACITY, preference);
}

void SLPhotoStudioSectionPage::onToneCurvePointer(const slps::Action& a)
{
    const Plot p{ a.wDp, a.hDp };
    const float x = a.x * a.wDp, y = a.y * a.hDp;
    const SLToneCurveSet::EChannel channel = SLToneCurveSet::channelFromCombo(mToneChannel);
    LLControlVariable* controlp = gSavedSettings.getControl(SLToneCurveSet::settingName(channel));
    if (!controlp)
        return;
    std::vector<Handle> handles = toneHandles(mToneChannel);
    SLToneCurveSet curves = loadToneCurveSet();
    SLCurveModel& curve = curves.curve(channel);
    bool changed = false;
    switch (a.phase)
    {
        case slps::PH_DOWN:
        {
            const int index = hitHandle(handles, p, x, y);
            mDragHandle = index;
            if (index >= 0)
            {
                // Grabbed by the offset from the handle's centre, so a click a few dp off does not jog the value.
                mGrabX = p.gx(x) - handles[index].x;
                mGrabY = p.gy(y) - handles[index].y;
            }
            return;
        }
        case slps::PH_MOVE:
        {
            if (mDragHandle < 0 || mDragHandle >= curve.getPointCount())
                return;
            const Handle& h = handles[mDragHandle];
            const float gx = h.lockX ? h.x : p.gx(x) - mGrabX;
            const float gy = h.lockY ? h.y : p.gy(y) - mGrabY;
            curve.movePoint(mDragHandle, gx, gy); // clamps into the neighbours' gap; the ends stay pinned
            changed = true;
            break;
        }
        case slps::PH_UP:
            mDragHandle = -1;
            return;
        case slps::PH_DOUBLE:
        {
            mDragHandle = -1;
            const int index = hitHandle(handles, p, x, y);
            if (index >= 0)
                changed = curve.removePoint(index); // false for an end point or a two-point curve
            else if (p.inPlot(x, y))
                changed = curve.addPoint(p.gx(x), p.gy(y)) >= 0; // past the cap the click is ignored (the tip says so)
            break;
        }
        default:
            return;
    }
    // One setting per commit: what lets the history coalesce a drag into a single undo step.
    if (changed)
        controlp->set(SLToneCurveSet::pointsToLLSD(curve.getPoints()));
}

void SLPhotoStudioSectionPage::onSplitTonePointer(const slps::Action& a)
{
    const Plot p{ a.wDp, a.hDp };
    const float x = a.x * a.wDp, y = a.y * a.hDp;
    const std::vector<Handle> handles = splitHandles();
    if (a.phase == slps::PH_DOWN)
    {
        mDragHandle = hitHandle(handles, p, x, y);
        if (mDragHandle >= 0)
            mGrabX = p.gx(x) - handles[mDragHandle].x;
        return;
    }
    if (a.phase == slps::PH_UP)
    {
        mDragHandle = -1;
        return;
    }
    if (a.phase != slps::PH_MOVE || mDragHandle < 0 || mDragHandle >= (int)handles.size())
        return;
    const Handle& h = handles[mDragHandle];
    const float gx = p.gx(x) - mGrabX;
    const F32 mid = SLCurveModel::splitToneMid(gSavedSettings.getF32(SPLIT_TONE_BALANCE));
    // The width sliders' ranges are what the edge handles clamp into (the catalog holds them).
    const auto range = [](const char* name, F32& lo, F32& hi)
    {
        lo = SLCurveModel::SPLIT_TONE_MIN_WIDTH;
        hi = 1.f;
        for (const Widget& w : kWidgets)
            if (is(w.name, name))
            {
                lo = w.minV;
                hi = w.maxV;
                return;
            }
    };
    // One setting per handle, so a drag is one undo step. A handle held at the plot edge writes nothing.
    if (h.name == "balance")
        gSavedSettings.setF32(SPLIT_TONE_BALANCE, SLCurveModel::splitToneBalance(llclamp(gx, 0.f, 1.f)));
    else if (h.name == "shadow_edge" && !h.lockX)
    {
        F32 lo, hi;
        range("split_shadow_width", lo, hi);
        gSavedSettings.setF32(SPLIT_TONE_SHADOW_WIDTH, llclamp(mid - gx, lo, hi));
    }
    else if (h.name == "highlight_edge" && !h.lockX)
    {
        F32 lo, hi;
        range("split_highlight_width", lo, hi);
        gSavedSettings.setF32(SPLIT_TONE_HIGHLIGHT_WIDTH, llclamp(gx - mid, lo, hi));
    }
}

void SLPhotoStudioSectionPage::onWheel(int index, const slps::Action& a)
{
    const Widget& cw = kWidgets[index];
    SLColorWheelModel model = wheelModel(cw);
    if (a.act == slps::A_RESET)
    {
        model.reset();
        mWheelHue[index] = 0.f;
        writeWheel(cw, model);
        return;
    }
    if (a.act == slps::A_FRACTION && a.part == slps::P_MASTER && !cw.lockMaster)
    {
        model.setMaster(model.getMin() + llclamp(a.fraction, 0.f, 1.f) * (model.getMax() - model.getMin()));
        writeWheel(cw, model);
        return;
    }
    if (a.act == slps::A_TEXT && a.part >= slps::P_R && a.part <= slps::P_B)
    {
        char* end = nullptr;
        const double typed = std::strtod(a.text.c_str(), &end);
        if (end == a.text.c_str())
            return;
        model.setChannel(a.part - slps::P_R, (F32)typed);
        if (model.getSat() > 0.f)
            mWheelHue[index] = model.getHue();
        writeWheel(cw, model);
        return;
    }
    if (a.act != slps::A_POINTER || a.part != slps::P_FACE)
        return;
    const float side = std::min(a.wDp, a.hDp);
    const float cx = a.wDp * 0.5f, cy = a.hDp * 0.5f;
    const float radius = std::max(1.f, side * 0.5f - RING_THICKNESS);
    const float dx = a.x * a.wDp - cx, dy = cy - a.y * a.hDp; // y up, as the classic wheel
    const float dist = std::sqrt(dx * dx + dy * dy);
    if (a.phase == slps::PH_DOUBLE)
    {
        // Double-clicking the face neutralises, the gesture every grading tool uses.
        if (dist <= radius)
        {
            model.reset();
            mWheelHue[index] = 0.f;
            writeWheel(cw, model);
        }
        mWheelDrag = -1;
        return;
    }
    if (a.phase == slps::PH_UP)
    {
        mWheelDrag = -1;
        return;
    }
    if (a.phase == slps::PH_DOWN)
    {
        if (dist > radius + PUCK_R + 4.f)
            return;
        mWheelDrag = index;
    }
    else if (a.phase != slps::PH_MOVE || mWheelDrag != index)
        return;
    float hue = mWheelHue.count(index) ? mWheelHue[index] : 0.f;
    float sat = 0.f;
    if (dist >= 1e-3f)
    {
        // Dead centre has no direction: atan2(0, 0) there would flick a puck dragged through the middle to red.
        hue = std::atan2(dy, dx);
        if (hue < 0.f)
            hue += F_TWO_PI;
        sat = std::min(dist / radius, 1.f) * model.getMaxSat(); // clamped to the rim: pushing past is normal
    }
    mWheelHue[index] = hue;
    model.setPolar(hue, sat);
    writeWheel(cw, model);
}

bool SLPhotoStudioSectionPage::plot(int row, int widget, float wDp, float hDp, slps::Mesh& out)
{
    const int index = catalogWidget(row, widget);
    if (index < 0 || wDp <= 2.f || hDp <= 2.f)
        return false;
    const Widget& cw = kWidgets[index];
    out.clear();
    const Plot p{ wDp, hDp };
    if (cw.kind == K_CURVE && is(cw.name, "tone_curve_graph"))
    {
        frameAndGrid(out, p, 4, true);
        const SLToneCurveSet curves = loadToneCurveSet();
        const SLToneCurveSet::EChannel channel = SLToneCurveSet::channelFromCombo(mToneChannel);
        const SLCurveModel selected = curves.curve(channel);
        constexpr int SAMPLES = 192;
        // Behind the curve: what the channel gets once Master is applied, and every other channel not straight.
        if (channel != SLToneCurveSet::CH_MASTER && !SLToneCurveSet::isIdentityCurve(curves.curve(SLToneCurveSet::CH_MASTER)))
            polyline(out, sample(p, [&](float x) { return curves.evaluate(channel, x); }, SAMPLES), 1.6f, COMPOSITE_TINT);
        for (int i = 0; i < 3; ++i)
        {
            const SLToneCurveSet::EChannel other = static_cast<SLToneCurveSet::EChannel>(SLToneCurveSet::CH_RED + i);
            if (other == channel || SLToneCurveSet::isIdentityCurve(curves.curve(other)))
                continue;
            const SLCurveModel ghost = curves.curve(other);
            polyline(out, sample(p, [&](float x) { return ghost.evaluate(x); }, SAMPLES), 1.6f, CHANNEL_TINT[i]);
        }
        polyline(out, sample(p, [&](float x) { return selected.evaluate(x); }, SAMPLES), 1.6f, WHITE);
        drawHandles(out, p, toneHandles(mToneChannel), mDragWidget == index ? mDragHandle : -1);
        return true;
    }
    if (cw.kind == K_CURVE)
    {
        // The split tone bands: where each tint reaches, in its colour, fading with its amount.
        frameAndGrid(out, p, 4, false);
        const F32 mid = SLCurveModel::splitToneMid(gSavedSettings.getF32(SPLIT_TONE_BALANCE));
        const F32 amount = llclamp(gSavedSettings.getF32(SPLIT_TONE_AMOUNT), 0.f, 1.f);
        const F32 mid_amount = llclamp(gSavedSettings.getF32(SPLIT_TONE_MIDTONE_AMOUNT), 0.f, 1.f);
        const F32 ws = gSavedSettings.getF32(SPLIT_TONE_SHADOW_WIDTH);
        const F32 wh = gSavedSettings.getF32(SPLIT_TONE_HIGHLIGHT_WIDTH);
        std::uint8_t c[4];
        constexpr int SAMPLES = 96;
        bandColour(SPLIT_TONE_SHADOW, amount, c);
        fill(out, p, [&](float l) { return SLCurveModel::splitToneWeights(l, mid, ws, wh).mShadow; }, c, SAMPLES);
        bandColour(SPLIT_TONE_MIDTONE, mid_amount, c);
        fill(out, p, [&](float l) { return SLCurveModel::splitToneWeights(l, mid, ws, wh).mMidtone; }, c, SAMPLES);
        bandColour(SPLIT_TONE_HIGHLIGHT, amount, c);
        fill(out, p, [&](float l) { return SLCurveModel::splitToneWeights(l, mid, ws, wh).mHighlight; }, c, SAMPLES);
        drawHandles(out, p, splitHandles(), mDragWidget == index ? mDragHandle : -1);
        return true;
    }
    if (cw.kind == K_WHEEL)
    {
        const SLColorWheelModel model = wheelModel(cw);
        const float side = std::min(wDp, hDp);
        const float cx = wDp * 0.5f, cy = hDp * 0.5f;
        const float radius = std::max(1.f, side * 0.5f - RING_THICKNESS);
        const float outer = radius + RING_THICKNESS;
        // The hue ring, the face, the neutral crosshair, the rim, then the puck (from the stored value, never the
        // pointer, so it sits where the setting is). y up, as the classic wheel drew it.
        for (int i = 0; i < RING_STEPS; ++i)
        {
            const float a0 = F_TWO_PI * float(i) / float(RING_STEPS), a1 = F_TWO_PI * float(i + 1) / float(RING_STEPS);
            const LLVector3 rc = SLColorWheelModel::ringColor(0.5f * (a0 + a1));
            const auto u8 = [](float v) { return (std::uint8_t)llclamp(int(std::lround(v * 255.f)), 0, 255); };
            out.quad(cx + std::cos(a0) * radius, cy - std::sin(a0) * radius, cx + std::cos(a0) * outer, cy - std::sin(a0) * outer,
                     cx + std::cos(a1) * outer, cy - std::sin(a1) * outer, cx + std::cos(a1) * radius, cy - std::sin(a1) * radius,
                     u8(rc.mV[VX]), u8(rc.mV[VY]), u8(rc.mV[VZ]), 255);
        }
        const std::uint8_t face[4] = { 40, 44, 50, 255 };
        disc(out, cx, cy, radius, face, 48);
        line(out, cx - radius, cy, cx + radius, cy, 1.f, GRID);
        line(out, cx, cy - radius, cx, cy + radius, 1.f, GRID);
        ring(out, cx, cy, radius, 1.f, FRAME, 48);
        const float sat_max = model.getMaxSat();
        const float frac = sat_max > 0.f ? model.getSat() / sat_max : 0.f;
        const auto hueFound = mWheelHue.find(index);
        const float hue = model.getSat() > 0.f ? model.getHue() : (hueFound != mWheelHue.end() ? hueFound->second : 0.f);
        const float px = cx + std::cos(hue) * frac * radius, py = cy - std::sin(hue) * frac * radius;
        const LLVector3 tint = SLColorWheelModel::ringColor(hue);
        const std::uint8_t puck[4] = { (std::uint8_t)llclamp(int(tint.mV[VX] * 255.f), 0, 255), (std::uint8_t)llclamp(int(tint.mV[VY] * 255.f), 0, 255),
                                       (std::uint8_t)llclamp(int(tint.mV[VZ] * 255.f), 0, 255), 255 };
        disc(out, px, py, PUCK_R, puck, 16);
        ring(out, px, py, PUCK_R, 1.5f, mWheelDrag == index ? WHITE : FRAME, 20);
        return true;
    }
    return false;
}

int SLPhotoStudioSectionPage::reveal(const std::string& section, const std::string& key)
{
    const int s = sectionIndex(section);
    if (s < 0 || !sectionShown(s))
        return -1;
    // Only the target's own section opens: an Advanced section is a sibling of its essentials, not inside them.
    mOpen[s] = true;
    int target_row = -1;
    if (!key.empty())
    {
        for (const Setting& setting : kSettings)
            if (key == setting.key)
            {
                target_row = setting.row;
                break;
            }
        mLitKey = key;
        mLitUntil = LLTimer::getTotalSeconds() + LIT_SECONDS;
    }
    std::vector<slps::Row> scratch;
    rows(scratch);
    for (size_t i = 0; i < mRefs.size(); ++i)
        if (mRefs[i].section == s && (target_row < 0 ? mRefs[i].row < 0 : mRefs[i].row == target_row))
            return int(i);
    return -1;
}
