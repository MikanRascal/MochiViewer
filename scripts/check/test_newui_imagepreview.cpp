// #703 Tests for the chat image preview's rules (indra/newview/ssnewuiimagepreviewrules.h): the window's title
// from the link, the image fitted in its well (aspect kept, never past 1:1), the checker behind it, the format's
// name, whether an animation plays, the more menu's own rows and when Save works.
#include "ssnewuiimagepreviewrules.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace
{
int gFailures = 0;
void expect(bool ok, const std::string& what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what.c_str());
        ++gFailures;
    }
}
bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }
} // namespace

int main()
{
    using namespace ssimage;

    // ---- the title: the file name, else the host ----
    expect(title("https://u.pone.rs/gzkcvzzq.png") == "gzkcvzzq.png", "title: the link's file name");
    expect(title("https://i.example.com/a/b/c.jpg?size=large#top") == "c.jpg", "title: without the query and the fragment");
    expect(title("https://example.com/pics/my%20cat.webp") == "my cat.webp", "title: %20 decoded");
    expect(title("https://example.com/") == "example.com", "title: the host when the path names no file");
    expect(title("https://example.com") == "example.com", "title: the host without a path");
    expect(title("https://user@cdn.example.com:8443/x/") == "cdn.example.com", "title: the host without credentials or port");
    expect(title("https://example.com/a%00b.png") == "a%00b.png", "title: a control character is not decoded");
    expect(title("") == "", "title: nothing for no link");
    expect(host("https://u.pone.rs/gzkcvzzq.png") == "u.pone.rs", "host");
    expect(host("http://Example.COM:80/p.png") == "example.com", "host: lower case, no port");

    // ---- fitted in its well: aspect kept, never past 1 image pixel per dp (the classic window's 1:1) ----
    Size s = fit(1600, 900, 500.f, 400.f);
    expect(near(s.w, 500.f) && near(s.h, 281.25f), "fit: a wide image fills the width");
    s = fit(600, 1200, 500.f, 400.f);
    expect(near(s.w, 200.f) && near(s.h, 400.f), "fit: a tall image fills the height");
    s = fit(64, 32, 500.f, 400.f);
    expect(near(s.w, 64.f) && near(s.h, 32.f), "fit: a small image stays at 1:1 (never blown up)");
    s = fit(0, 32, 500.f, 400.f);
    expect(s.w == 0.f && s.h == 0.f, "fit: nothing for no image");
    s = fit(100, 100, 0.f, 400.f);
    expect(s.w == 0.f && s.h == 0.f, "fit: nothing in no room");

    // ---- the checker: 8 dp squares, larger when there would be too many ----
    expect(checkerSquare(400.f, 300.f) == kCheckerDp, "checker: 8 dp squares");
    expect(checkerSquare(4000.f, 4000.f) > kCheckerDp, "checker: bigger squares for a huge picture");
    {
        const float q = checkerSquare(4000.f, 4000.f);
        expect(std::ceil(4000.f / q) * std::ceil(4000.f / q) <= float(kCheckerMax), "checker: never more than kCheckerMax squares");
    }

    // ---- the format ----
    expect(std::strcmp(typeName("image/png"), "PNG") == 0 && std::strcmp(typeName("image/gif"), "GIF") == 0 &&
               std::strcmp(typeName("image/webp"), "WebP") == 0 && std::strcmp(typeName("image/jpeg"), "JPEG") == 0 &&
               std::strcmp(typeName(""), "JPEG") == 0,
           "typeName: PNG, GIF, WebP, else JPEG (the classic window's)");

    // ---- an animation plays unless ChatImageAnimate is "never" (0), as in the classic window ----
    expect(plays(true, 2) && plays(true, 1) && !plays(true, 0) && !plays(false, 2), "plays: animated, and not 'never'");

    // ---- the more menu's own rows (above the window's placement rows and Open classic image preview) ----
    {
        const std::vector<Row> loading = moreRows(State::Loading), ready = moreRows(State::Ready), failed = moreRows(State::Failed);
        expect(loading.size() == 2 && loading[0].act == Act::Copy && loading[1].act == Act::Upload, "more: Copy link, Upload to inventory");
        expect(loading[0].on && !loading[1].on, "more: Copy link always, Upload greyed while it loads");
        expect(ready[0].on && ready[1].on, "more: Upload once loaded");
        expect(failed[0].on && !failed[1].on, "more: Upload greyed when it failed");
    }

    // ---- Save to disk: once its bytes are in ----
    expect(!canSave(State::Loading, 100) && canSave(State::Ready, 100) && !canSave(State::Ready, 0) && !canSave(State::Failed, 100),
           "canSave: loaded with bytes");

    // ---- an error says why, never a blank ----
    expect(reason("HTTP 404", "unknown error") == "HTTP 404" && reason("", "unknown error") == "unknown error" &&
               reason("   ", "unknown error") == "unknown error",
           "reason: the cache's, else the fallback");

    if (gFailures)
        std::printf("%d failure(s)\n", gFailures);
    return gFailures ? 1 : 0;
}
