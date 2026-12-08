// #703 rmlui-arc-points: RmlUi draws a rounded corner as a curve, not a bevel.
//
// scripts/check/checks/rmlui_arc_points.py writes rmlui_arc_rule.inc: RmlUi 6.3's
// GeometryBackgroundBorder::GetNumPoints as indra/cmake/PatchRmlUiArcPoints.cmake leaves it (or, to show the
// test tells them apart, upstream's), over a few std shims for Rml::Math. This file checks it:
//   CHORDS    every chord of a corner arc stays within 1/16 px of the circle (radii 0.25 - 300 px; at most
//             100 points), and no arc gets fewer points than upstream's.
//   CORNER    the corner of a 1 px (1 dp) border, drawn as RmlUi tessellates it, covers each pixel within
//             0.1 of the true rounded border (exact coverage, 16 x 16 per pixel): the kit's radii, 2 - 14 dp
//             at UI scales 1 - 2. Upstream's 4 points for the 6 dp control radius at scale 1 miss it by 0.2:
//             a focused field's accent outline looked cut off and stepped at the corners.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace Rml
{
namespace Math
{
constexpr float RMLUI_PI = 3.141592653f;
template <typename T> T Max(T a, T b) { return a < b ? b : a; }
template <typename T> T Clamp(T v, T lo, T hi) { return v < lo ? lo : v > hi ? hi : v; }
inline float ACos(float v) { return std::acos(v); }
inline int   RoundToInteger(float v) { return v > 0.f ? int(v + 0.5f) : int(v - 0.5f); }
inline int   RoundUpToInteger(float v) { return int(std::ceil(v)); }
} // namespace Math
struct GeometryBackgroundBorder
{
    int GetNumPoints(float R) const;
};
#include "rmlui_arc_rule.inc"
} // namespace Rml

namespace
{
int failures = 0, chordFailures = 0;
void fail(const char* what, double a, double b, double c, bool chord = false)
{
    ++failures;
    if (!chord || ++chordFailures <= 6) // (a radius sweep: its first few)
        std::printf("FAIL %s (%g, %g, %g)\n", what, a, b, c);
}
int points(float R)
{
    return Rml::GeometryBackgroundBorder().GetNumPoints(R);
}
int upstream(float R)
{
    return Rml::Math::Clamp(3 + Rml::Math::RoundToInteger(R / 6.f), 2, 100);
}

struct P
{
    double x, y;
};
// A rounded rectangle as RmlUi tessellates it: per corner n points from a0 to a1 (DrawArcArc's t = i / (n - 1)).
std::vector<P> rounded(double x0, double y0, double x1, double y1, double R, int n)
{
    const double pi = 3.14159265358979;
    const struct
    {
        double cx, cy, a0;
    } corners[] = { { x0 + R, y0 + R, pi }, { x1 - R, y0 + R, 1.5 * pi }, { x1 - R, y1 - R, 0 }, { x0 + R, y1 - R, 0.5 * pi } };
    std::vector<P> poly;
    for (const auto& c : corners)
        for (int i = 0; i < n; ++i)
        {
            const double a = c.a0 + 0.5 * pi * double(i) / double(n - 1);
            poly.push_back({ c.cx + R * std::cos(a), c.cy + R * std::sin(a) });
        }
    return poly;
}
bool inPolygon(const std::vector<P>& poly, double x, double y)
{
    bool in = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
        if ((poly[i].y > y) != (poly[j].y > y) && x < (poly[j].x - poly[i].x) * (y - poly[i].y) / (poly[j].y - poly[i].y) + poly[i].x)
            in = !in;
    return in;
}
bool inRounded(double x0, double y0, double x1, double y1, double R, double x, double y)
{
    if (x < x0 || x > x1 || y < y0 || y > y1)
        return false;
    const double cx = std::clamp(x, x0 + R, x1 - R), cy = std::clamp(y, y0 + R, y1 - R);
    return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= R * R;
}

// The worst per-pixel coverage difference over the top-left corner of a border box (radius R, border b px).
double cornerError(double R, double b)
{
    const double   x0 = 2, y0 = 2, x1 = x0 + 6 * R + 20, y1 = y0 + 4 * R + 20;
    const int      n     = points(float(R));
    const auto     outer = rounded(x0, y0, x1, y1, R, n);
    const auto     inner = rounded(x0 + b, y0 + b, x1 - b, y1 - b, std::max(R - b, 0.0), n);
    const int      k     = 16;
    const int      span  = int(x0 + R + 3);
    double         worst = 0;
    for (int py = 0; py < span; ++py)
        for (int px = 0; px < span; ++px)
        {
            int drawn = 0, exact = 0;
            for (int sy = 0; sy < k; ++sy)
                for (int sx = 0; sx < k; ++sx)
                {
                    const double x = px + (sx + 0.5) / k, y = py + (sy + 0.5) / k;
                    drawn += inPolygon(outer, x, y) && !inPolygon(inner, x, y);
                    exact += inRounded(x0, y0, x1, y1, R, x, y) && !inRounded(x0 + b, y0 + b, x1 - b, y1 - b, std::max(R - b, 0.0), x, y);
                }
            worst = std::max(worst, std::abs(drawn - exact) / double(k * k));
        }
    return worst;
}
} // namespace

int main()
{
    // CHORDS
    const double pi = 3.14159265358979;
    for (float R = 0.25f; R <= 300.f; R += 0.125f)
    {
        const int n = points(R);
        if (n < 2 || n > 100)
            fail("CHORDS: points outside [2, 100] at radius", R, n, 0, true);
        if (n < upstream(R))
            fail("CHORDS: fewer points than upstream at radius", R, n, upstream(R), true);
        const double sagitta = R * (1.0 - std::cos(0.5 * (0.5 * pi / (n - 1))));
        if (n < 100 && sagitta > 1.0 / 16.0 + 1e-4)
            fail("CHORDS: a chord leaves the circle by more than 1/16 px (radius, points, px)", R, n, sagitta, true);
    }
    // CORNER: the kit's radii (ssnewuikitvalues.h: segment 4, control 6, menu row 8, in-bar 11, popover 14) and 2,
    // with a 1 dp border, at UI scales 1, 1.25, 1.5 and 2.
    for (double scale : { 1.0, 1.25, 1.5, 2.0 })
        for (double radius : { 2.0, 4.0, 6.0, 8.0, 11.0, 14.0 })
        {
            const double e = cornerError(radius * scale, scale);
            if (e > 0.1)
                fail("CORNER: a 1 dp border's corner misses the curve by (radius dp, scale, coverage)", radius, scale, e);
        }
    if (failures)
    {
        std::printf("%d failure(s); the 6 dp control radius at scale 1 gets %d points\n", failures, points(6.f));
        return 1;
    }
    std::printf("ok: chords within 1/16 px, 1 dp border corners within 0.1 coverage (6 dp at scale 1: %d points)\n", points(6.f));
    return 0;
}
