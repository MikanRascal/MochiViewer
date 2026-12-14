// #703 The chat image preview's rules (an image from a chat link in the new interface's own window,
// ssnewuiimagepreview.cpp; the classic window is LLFloaterChatImage, "chat_image_preview"): the window's title
// from the link, the image fitted in its well and the checker behind it (the llpicture decorator,
// ssnewuiimagegeometry.h), the format's name, whether an animation plays, the more menu's own rows, when Save
// works, and the reason an error shows. Standard headers only (tested by scripts/check/test_newui_imagepreview.cpp).
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

namespace ssimage
{
// The window's default size and its smallest (the classic window's 520 x 440).
constexpr float kWindowW = 520.f, kWindowH = 440.f, kMinW = 320.f, kMinH = 240.f;

// The link's host: lower case, without credentials or port ("" for none).
inline std::string host(const std::string& url)
{
    size_t at = url.find("://");
    at        = at == std::string::npos ? 0 : at + 3;
    size_t end = url.find_first_of("/?#", at);
    std::string h = url.substr(at, end == std::string::npos ? std::string::npos : end - at);
    if (const size_t cred = h.rfind('@'); cred != std::string::npos)
        h = h.substr(cred + 1);
    if (const size_t port = h.find(':'); port != std::string::npos)
        h = h.substr(0, port);
    std::transform(h.begin(), h.end(), h.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return h;
}

// The window's title: the link's file name (its last path part, without the query or the fragment, %XX decoded
// when that gives a printable character), else its host.
inline std::string title(const std::string& url)
{
    size_t at = url.find("://");
    at        = at == std::string::npos ? 0 : at + 3;
    const size_t slash = url.find('/', at);
    std::string  path  = slash == std::string::npos ? std::string() : url.substr(slash);
    path               = path.substr(0, path.find_first_of("?#"));
    const size_t last  = path.rfind('/');
    const std::string raw = last == std::string::npos ? std::string() : path.substr(last + 1);
    std::string name;
    for (size_t i = 0; i < raw.size(); ++i)
    {
        if (raw[i] == '%' && i + 2 < raw.size() && std::isxdigit((unsigned char)raw[i + 1]) && std::isxdigit((unsigned char)raw[i + 2]))
        {
            const int c = std::stoi(raw.substr(i + 1, 2), nullptr, 16);
            if (c >= 0x20 && c != 0x7f && c != '/')
            {
                name += char(c);
                i += 2;
                continue;
            }
        }
        name += raw[i];
    }
    return name.empty() ? host(url) : name;
}

// The image in its well, in dp: inside (boxW x boxH), its aspect kept, never larger than one image pixel per dp
// (the classic window never blows a picture up past 1:1). Nothing for no image or no room.
struct Size
{
    float w = 0.f, h = 0.f;
};
inline Size fit(int imageW, int imageH, float boxW, float boxH)
{
    if (imageW <= 0 || imageH <= 0 || !(boxW > 0.f) || !(boxH > 0.f))
        return {};
    const float scale = std::min(1.f, std::min(boxW / float(imageW), boxH / float(imageH)));
    return { float(imageW) * scale, float(imageH) * scale };
}

// The checker behind a picture (where it is transparent): squares of 8 dp, larger for a picture so big that it
// would take more than kCheckerMax of them (its geometry stays small).
constexpr float kCheckerDp  = 8.f;
constexpr int   kCheckerMax = 4096;
inline float checkerSquare(float wDp, float hDp)
{
    float q = kCheckerDp;
    while (std::ceil(wDp / q) * std::ceil(hDp / q) > float(kCheckerMax))
        q *= 2.f;
    return q;
}

// The format's name, as the classic window's info line says it.
inline const char* typeName(const std::string& mime)
{
    if (mime == "image/png")
        return "PNG";
    if (mime == "image/gif")
        return "GIF";
    if (mime == "image/webp")
        return "WebP";
    return "JPEG";
}

// An animated GIF / WebP plays unless ChatImageAnimate is "never" (0), as in the classic window.
inline bool plays(bool animated, int animateSetting) { return animated && animateSetting > 0; }

enum class State
{
    Loading,
    Ready,
    Failed
};

// The more menu's own rows, above the window's placement rows and "Open classic image preview": Copy link
// (always), Upload to inventory (the classic window's; once the image is in).
enum class Act
{
    Copy,
    Upload
};
struct Row
{
    Act  act;
    bool on;
};
inline std::vector<Row> moreRows(State s) { return { { Act::Copy, true }, { Act::Upload, s == State::Ready } }; }

// Save to disk: once the image's bytes are in.
inline bool canSave(State s, size_t bytes) { return s == State::Ready && bytes > 0; }

// What an error says under "Couldn't load this image": the fetch's reason, else `fallback`: never a blank.
inline std::string reason(const std::string& why, const std::string& fallback)
{
    return why.find_first_not_of(" \t\r\n") == std::string::npos ? fallback : why;
}
} // namespace ssimage
