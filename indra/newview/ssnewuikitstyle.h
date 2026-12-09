// #703 / #1242 The new interface's widget kit: theme tokens and the component stylesheet.
//
// Every screen of the new interface is an RML document styled only by this kit's classes
// (bar, btn, field, chip, panel, popover, list / row, kbd, text styles). Colours, radii,
// spacing and type come from a token table (the boards' values, ssnewuikitvalues.h), so a theme
// is a table: dark and light today; the classic look (a classic skin and layout over the same kit) is another table plus
// its own layout documents later. The stylesheet is generated from the table at load, so a
// theme switch reloads one stylesheet; documents and controllers stay.
//
// This part has no viewer dependencies (std only): the offscreen lab (indra/rmluilab) links it
// to render the kit's documents. Fonts and settings bindings are in ssnewuikit.h.
#pragma once

#include <string>
#include <array>
#include <utility>
#include <vector>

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
    static Theme themeFromSetting(unsigned value)
    {
        switch (value)
        {
            case 1: return Theme::Light;
            case 2: return Theme::MochiDark;
            case 3: return Theme::MochiLight;
            default: return Theme::Dark;
        }
    }
    static unsigned themeSetting(Theme theme) { return static_cast<unsigned>(theme); }
    static bool isLightTheme(Theme theme) { return theme == Theme::Light || theme == Theme::MochiLight; }
    // Token name -> RCSS value ("surface" -> "#16181dff").
    using Tokens = std::vector<std::pair<std::string, std::string>>;
    // `glass`: the target runs the blur ($blur is the 12 dp blur, else none); the surfaces are the
    // boards' 92 / 94 % either way.
    static Tokens tokens(Theme theme, bool glass);
    // The kit stylesheet with every $token replaced (unknown tokens are left visible as-is so a
    // missing one shows in review instead of silently defaulting).
    static std::string stylesheet(const Tokens& tokens);
    // The kit's control templates expanded: <ic name="x" [attributes]/> becomes the drawn icon
    // (a span of classes "ic ic-x" plus any class given, the other attributes kept, its parts
    // inside). Icons: x, dl, box, person, mail, win, dock, mouse, shut, sl, more, find, min. The window
    // frame: <whead/> (header: {{title}}, where it lives, close) and <wgrip/> (resize grip), ssnewuiwindow.h.
    static std::string expandTemplates(const std::string& rml);
    // A document with its templates expanded, the kit stylesheet inserted into its <head> and
    // every $token in its own <style> replaced (its own style is layout only).
    static std::string themed(const char* rml, const Tokens& tokens);
    // Classic chat settings supply the color. Preserve its hue while keeping
    // bright classic-skin text readable on the native light theme.
    static std::string chatColor(std::array<float, 4> rgba, Theme theme);
    // Registers the kit's faces (Inter, with DejaVu as the fallback for missing glyphs). Viewer
    // only (ssnewuikit.cpp).
    static void loadFonts();
    // Text inserted via data-rml: escape markup AND binding delimiters.
    static std::string escapeText(const std::string& text);
};
