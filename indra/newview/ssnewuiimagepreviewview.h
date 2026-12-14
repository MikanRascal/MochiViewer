// #703 The chat image preview's data model ("imgprev", SSNewUIImagePreviewDocs::kImagePreviewRml): what the
// document binds and the one event it sends. RmlUi only, no viewer code: the controller (ssnewuiimagepreview.cpp)
// fills it from the viewer, the lab (rmluilab_newui.cpp) from a sample, through the same bind().
#pragma once

#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Variant.h>

#include <functional>
#include <string>

namespace ssimage
{
struct View
{
    std::string url;          // the link (the well's tooltip)
    std::string pic = "none"; // the picture's decorator: llpicture('<source>' w h), "none" until it shows
    bool        loading = true, failed = false, ready = false;
    std::string reason;       // a failure's reason (never empty when failed)
    std::string info;         // "640 × 400 PNG · 52.3 KB", or a passing note ("Link copied")
    bool        canSave = false, web = true;
    // the words (strings.xml NewUIImage*; English here for the lab)
    std::string wOpen = "Open in browser", wSave = "Save to disk", wLoading = "Loading image…", wFailed = "Couldn't load this image";
};

// The document's one event: ipev('name'): "open", "save".
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    bool ok = true;
    ok &= bool(m.Bind("url", &v.url));
    ok &= bool(m.Bind("pic", &v.pic));
    ok &= bool(m.Bind("loading", &v.loading));
    ok &= bool(m.Bind("failed", &v.failed));
    ok &= bool(m.Bind("ready", &v.ready));
    ok &= bool(m.Bind("reason", &v.reason));
    ok &= bool(m.Bind("info", &v.info));
    ok &= bool(m.Bind("canSave", &v.canSave));
    ok &= bool(m.Bind("web", &v.web));
    ok &= bool(m.Bind("wOpen", &v.wOpen));
    ok &= bool(m.Bind("wSave", &v.wSave));
    ok &= bool(m.Bind("wLoading", &v.wLoading));
    ok &= bool(m.Bind("wFailed", &v.wFailed));
    ok &= ssparts::bindEvent(m, "ipev", dispatch);

    return ok;
}
} // namespace ssimage
