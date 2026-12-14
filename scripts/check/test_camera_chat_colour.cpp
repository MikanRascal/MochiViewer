// Tests for SSNewUIKit::chatColor (indra/newview/ssnewuikitstyle.cpp): the chat's own colours on the kit's
// surfaces, used by camera mode's chat line (#703, final review D-M4). The function is taken from the source by
// scripts/check/checks/camera_chat.py and included here (chatcolour.inc), so the test runs the shipped code.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>

class SSNewUIKit
{
public:
    enum class Theme
    {
        Dark = 0,
        Light = 1,
        MochiDark = 2,
        MochiLight = 3
    };
    static bool isLightTheme(Theme theme) { return theme == Theme::Light || theme == Theme::MochiLight; }
    static std::string chatColor(std::array<float, 4> rgba, Theme theme);
};

#include "chatcolour.inc"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static double lin(double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
static double lum(double r, double g, double b) { return 0.2126 * lin(r) + 0.7152 * lin(g) + 0.0722 * lin(b); }
static double contrast(double a, double b) { return a > b ? (a + 0.05) / (b + 0.05) : (b + 0.05) / (a + 0.05); }

struct Rgba
{
    double r, g, b, a;
};
static Rgba parse(const std::string& hex)
{
    Rgba c{ 0, 0, 0, 0 };
    if (hex.size() != 9 || hex[0] != '#')
        return c;
    auto byte = [&](int i) { return std::strtol(hex.substr(1 + 2 * i, 2).c_str(), nullptr, 16) / 255.0; };
    return { byte(0), byte(1), byte(2), byte(3) };
}

// The kit's surface (#f5f6f8 light, #10151e dark, the logo's ink, 92 %) over a world behind it, blended as the surface draws.
static double surface(bool light, double world)
{
    const double s = light ? 0xf5 / 255.0 : 0x10 / 255.0, g = light ? 0xf6 / 255.0 : 0x15 / 255.0, b = light ? 0xf8 / 255.0 : 0x1e / 255.0;
    const double k = 0.92;
    return lum(k * s + (1 - k) * world, k * g + (1 - k) * world, k * b + (1 - k) * world);
}

int main()
{
    using T = SSNewUIKit::Theme;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const std::array<std::array<float, 4>, 9> colours = { { { 1, 1, 1, 1 }, { 1, 1, 0, 1 }, { 0, 1, 1, 1 }, { 1, 0.86f, 0.35f, 1 },
                                                           { 0, 0, 1, 1 }, { 0.2f, 0, 0, 1 }, { 0, 0, 0, 1 }, { 0.5f, 0.1f, 0.6f, 1 },
                                                           { 0.7f, 0.9f, 0.7f, 1 } } };
    for (const auto& c : colours)
    {
        // light theme: readable on the light surface over a dark world (4.5:1)
        const Rgba l = parse(SSNewUIKit::chatColor(c, T::Light));
        CHECK(contrast(lum(l.r, l.g, l.b), surface(true, 0.0)) >= 4.5);
        // dark theme: readable on the dark surface over a dark world (4.5:1)
        const Rgba d = parse(SSNewUIKit::chatColor(c, T::Dark));
        CHECK(contrast(lum(d.r, d.g, d.b), surface(false, 0.0)) >= 4.5);
        CHECK(l.a == 1.0 && d.a == 1.0);
    }
    // bright colours are left alone in the dark theme, dark ones in the light theme
    CHECK(SSNewUIKit::chatColor({ 1, 1, 1, 1 }, T::Dark) == "#ffffffff");
    CHECK(SSNewUIKit::chatColor({ 0.7f, 0.9f, 0.7f, 1 }, T::Dark) == "#b3e6b3ff");
    CHECK(SSNewUIKit::chatColor({ 0, 0, 0, 1 }, T::Light) == "#000000ff");
    CHECK(SSNewUIKit::chatColor({ 0.2f, 0, 0, 1 }, T::Light) == "#330000ff");
    // the light theme keeps the hue (darkened, not greyed): yellow stays red = green, blue 0
    {
        const Rgba y = parse(SSNewUIKit::chatColor({ 1, 1, 0, 1 }, T::Light));
        CHECK(y.r == y.g && y.b == 0.0 && y.r > 0.0);
    }
    // the dark theme lightens toward white: blue stays the bluest channel
    {
        const Rgba b = parse(SSNewUIKit::chatColor({ 0, 0, 1, 1 }, T::Dark));
        CHECK(b.b >= b.r && b.b >= b.g && b.r == b.g);
    }
    // alpha kept; nan never "nan"
    CHECK(parse(SSNewUIKit::chatColor({ 1, 1, 1, 0.5f }, T::Dark)).a > 0.49);
    const std::string n = SSNewUIKit::chatColor({ nan, nan, nan, nan }, T::Dark);
    CHECK(n.size() == 9 && n.find("nan") == std::string::npos);
    const std::string m = SSNewUIKit::chatColor({ nan, nan, nan, nan }, T::Light);
    CHECK(m.size() == 9 && m.find("nan") == std::string::npos);
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
