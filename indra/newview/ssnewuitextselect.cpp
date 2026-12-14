// #1704 Selecting part of a read-only text (ssnewuitextselect.h).
#include "linden_common.h"
#include "ssnewuitextselect.h"

#include "ssnewuichatpanel.h"

#include "lltimer.h"

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/FontEngineInterface.h>
#include <RmlUi/Core/FontMetrics.h>
#include <RmlUi/Core/TextShapingContext.h>

#include <cmath>

namespace
{
// One laid-out line of one text node: where it is and what it holds.
struct Run
{
    Rml::ElementText* text = nullptr;
    std::string       utf8;  // the line as drawn
    LLWString         chars; // the same, one per offset
    int               start = 0; // its first character's offset in the whole text
    float             x = 0.f, top = 0.f, bottom = 0.f, width = 0.f;
};

bool excluded(Rml::Element* e, Rml::Element* root)
{
    for (; e && e != root; e = e->GetParentNode())
        if (e->IsClassSet("nosel"))
            return true;
    return root && root->IsClassSet("nosel");
}

void collect(Rml::Element* e, Rml::Element* root, std::vector<Run>& runs, int& offset)
{
    if (!e || !e->IsVisible())
        return;
    if (e->IsClassSet("nosel"))
        return;
    if (auto* text = dynamic_cast<Rml::ElementText*>(e))
    {
        Rml::FontFaceHandle face = text->GetFontFaceHandle();
        if (!face)
            return;
        const Rml::FontMetrics& metrics = Rml::GetFontEngineInterface()->GetFontMetrics(face);
        const Rml::Vector2f     origin  = text->GetAbsoluteOffset();
        for (const auto& line : text->GetLines())
        {
            Run r;
            r.text   = text;
            r.utf8   = line.text;
            r.chars  = utf8str_to_wstring(line.text);
            r.start  = offset;
            r.x      = origin.x + line.position.x;
            r.top    = origin.y + line.position.y - metrics.ascent;
            r.bottom = origin.y + line.position.y + metrics.descent;
            r.width  = float(line.width);
            offset += int(r.chars.size());
            runs.push_back(std::move(r));
        }
        return;
    }
    for (int i = 0; i < e->GetNumChildren(); ++i)
        collect(e->GetChild(i), root, runs, offset);
}

std::vector<Run> runsOf(Rml::Element* root)
{
    std::vector<Run> runs;
    int              offset = 0;
    if (root && root->IsVisible(true) && !excluded(root->GetParentNode(), nullptr))
        collect(root, root, runs, offset);
    return runs;
}

// Where each character of `r` starts, and where it ends (width of each prefix as the font measures it).
std::vector<float> edgesOf(const Run& r)
{
    std::vector<float> edges;
    edges.reserve(r.chars.size() + 1);
    edges.push_back(r.x);
    const auto&                   computed = r.text->GetComputedValues();
    const Rml::TextShapingContext shaping{ computed.language(), computed.direction(), computed.font_kerning(), computed.letter_spacing() };
    Rml::FontEngineInterface*     fonts = Rml::GetFontEngineInterface();
    const Rml::FontFaceHandle     face  = r.text->GetFontFaceHandle();
    for (size_t k = 1; k <= r.chars.size(); ++k)
    {
        const std::string prefix = wstring_to_utf8str(r.chars.substr(0, k));
        edges.push_back(r.x + float(fonts->GetStringWidth(face, prefix, shaping)));
    }
    if (!r.chars.empty())
        edges.back() = std::max(edges.back(), r.x + r.width); // (the drawn width: the end of the run)
    return edges;
}
} // namespace

namespace ssnewui
{
LLWString selectableText(Rml::Element* root)
{
    LLWString out;
    for (const Run& r : runsOf(root))
        out += r.chars;
    return out;
}

int textOffsetAt(Rml::Element* root, float x, float y)
{
    const std::vector<Run> runs = runsOf(root);
    if (runs.empty())
        return 0;
    if (y < runs.front().top)
        return sschat::kHead;
    if (y > runs.back().bottom)
        return runs.back().start + int(runs.back().chars.size());
    // the band the point is on (or the nearest), then the run on it nearest x
    float best = -1.f, bandTop = 0.f, bandBottom = 0.f;
    for (const Run& r : runs)
    {
        const float d = y < r.top ? r.top - y : (y > r.bottom ? y - r.bottom : 0.f);
        if (best < 0.f || d < best)
        {
            best       = d;
            bandTop    = r.top;
            bandBottom = r.bottom;
        }
    }
    const Run* on   = nullptr;
    float      gap = 0.f;
    for (const Run& r : runs)
    {
        if (r.bottom <= bandTop || r.top >= bandBottom)
            continue;
        const float d = x < r.x ? r.x - x : (x > r.x + r.width ? x - (r.x + r.width) : 0.f);
        if (!on || d < gap)
        {
            on   = &r;
            gap = d;
        }
    }
    if (!on)
        return 0;
    // before the text's first line on its band: what comes before it (a log line's time and name)
    if (on == &runs.front() && x < on->x)
        return sschat::kHead;
    return on->start + int(sschat::nearestEdge(edgesOf(*on), x));
}

void textBoxes(Rml::Element* root, int from, int to, std::vector<TextBox>& out)
{
    if (from < 0)
        from = 0;
    if (to <= from)
        return;
    for (const Run& r : runsOf(root))
    {
        const int a = std::max(from, r.start) - r.start;
        const int b = std::min(to, r.start + int(r.chars.size())) - r.start;
        if (b <= a)
            continue;
        TextBox box;
        if (a == 0 && b == int(r.chars.size())) // (a whole run: its drawn box, nothing to measure)
        {
            box.left  = r.x;
            box.width = r.width;
        }
        else
        {
            const std::vector<float> edges = edgesOf(r);
            box.left  = edges[size_t(a)];
            box.width = edges[size_t(b)] - edges[size_t(a)];
        }
        box.top    = r.top;
        box.height = r.bottom - r.top;
        if (box.width > 0.f)
            out.push_back(box);
    }
}

bool textBounds(Rml::Element* root, TextBox& out)
{
    const std::vector<Run> runs = runsOf(root);
    bool any = false;
    float l = 0.f, t = 0.f, r = 0.f, b = 0.f;
    for (const Run& run : runs)
    {
        if (run.width <= 0.f)
            continue;
        if (!any) { l = run.x; t = run.top; r = run.x + run.width; b = run.bottom; any = true; }
        else { l = std::min(l, run.x); t = std::min(t, run.top); r = std::max(r, run.x + run.width); b = std::max(b, run.bottom); }
    }
    if (any)
        out = { l, t, r - l, b - t };
    return any;
}

void TextSelection::press(Rml::Element* root, float x, float y)
{
    const F64     now = LLTimer::getTotalSeconds();
    Rml::Context* c   = root ? root->GetContext() : nullptr;
    const float   dp  = c ? c->GetDensityIndependentPixelRatio() : 1.f;
    const bool    again = root && root == mRoot.get() && now - mClickAt < 0.45 && std::fabs(x - mX) <= 4.f * dp && std::fabs(y - mY) <= 4.f * dp;
    mClicks  = again ? mClicks + 1 : 1;
    mClickAt = now;
    mRoot    = root ? root->GetObserverPtr() : Rml::ObserverPtr<Rml::Element>();
    mX       = x;
    mY       = y;
    mHeld    = root != nullptr;
    mDragged = false;
}

void TextSelection::move(float x, float y)
{
    Rml::Element* root = mRoot.get();
    if (!mHeld || !root)
        return;
    if (!mDragged)
    {
        Rml::Context* c  = root->GetContext();
        const float   dp = c ? c->GetDensityIndependentPixelRatio() : 1.f;
        if (std::fabs(x - mX) < 3.f * dp && std::fabs(y - mY) < 3.f * dp)
            return;
        mDragged = true;
        mAnchor  = std::max(textOffsetAt(root, mX, mY), 0);
        mOn      = true;
    }
    mFocus = std::max(textOffsetAt(root, x, y), 0);
}

bool TextSelection::release()
{
    const bool was = mHeld;
    mHeld          = false;
    Rml::Element* root = mRoot.get();
    if (!was || !root || mDragged)
        return false;
    if (mClicks >= 2)
    {
        const LLWString text = selectableText(root);
        size_t          from = 0, to = text.size();
        if (mClicks == 2)
            sschat::wordAround(std::u32string(text.begin(), text.end()), size_t(std::max(textOffsetAt(root, mX, mY), 0)), from, to);
        mAnchor = int(from);
        mFocus  = int(to);
        mOn     = from < to;
        return false;
    }
    mOn = false;
    return true;
}

std::string TextSelection::text() const
{
    Rml::Element* root = mRoot.get();
    if (!mOn || !root)
        return std::string();
    const LLWString all  = selectableText(root);
    const size_t    from = size_t(std::min(mAnchor, mFocus)), to = std::min(size_t(std::max(mAnchor, mFocus)), all.size());
    return from < to ? wstring_to_utf8str(all.substr(from, to - from)) : std::string();
}

void TextSelection::boxes(Rml::Element* frame, float dp, std::vector<TextBox>& out) const
{
    Rml::Element* root = mRoot.get();
    if (!mOn || !root || !frame || dp <= 0.f)
        return;
    std::vector<TextBox> parts;
    textBoxes(root, std::min(mAnchor, mFocus), std::max(mAnchor, mFocus), parts);
    const float left = frame->GetAbsoluteLeft(), top = frame->GetAbsoluteTop();
    for (const TextBox& p : parts)
        out.push_back({ std::round((p.left - left) / dp * 2.f) / 2.f, std::round((p.top - top) / dp * 2.f) / 2.f,
                        std::round(p.width / dp * 2.f) / 2.f, std::round(p.height / dp * 2.f) / 2.f });
}
} // namespace ssnewui
