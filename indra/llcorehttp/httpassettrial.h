/** Build-only asset HTTP trial. No viewer setting or implicit enablement. */
#ifndef LL_HTTPASSETTRIAL_H
#define LL_HTTPASSETTRIAL_H
#include "httppolicyrole.h"
#include <curl/curl.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#ifndef SL_HTTP_ASSET_TRIAL
#define SL_HTTP_ASSET_TRIAL 0
#endif
static_assert(SL_HTTP_ASSET_TRIAL == 0 || SL_HTTP_ASSET_TRIAL == 2 ||
              SL_HTTP_ASSET_TRIAL == 4 || SL_HTTP_ASSET_TRIAL == 20, "invalid asset trial build");
namespace LLCore { namespace AssetTrial {
inline const char* label() noexcept
{
    return SL_HTTP_ASSET_TRIAL == 0 ? "A_H1_BASELINE" : SL_HTTP_ASSET_TRIAL == 2 ? "B_H2_TEXTURE_MESH2_MAX2_EACH" :
           SL_HTTP_ASSET_TRIAL == 4 ? "C_H2_TEXTURE_MESH2_MAX4_EACH" : "D_H2_TEXTURE_MESH2_BASELINE";
}
inline bool runtimeHttp2() noexcept
{
    const auto* info = curl_version_info(CURLVERSION_NOW);
    return info && (info->features & CURL_VERSION_HTTP2) && (info->features & CURL_VERSION_SSL);
}
inline bool enabled() noexcept { return SL_HTTP_ASSET_TRIAL != 0 && runtimeHttp2(); }
inline bool cdnRole(HttpPolicyRole role) noexcept
{ return role == HttpPolicyRole::Texture || role == HttpPolicyRole::Mesh2 || role == HttpPolicyRole::LargeMesh; }
inline bool textureRole(HttpPolicyRole role) noexcept
{ return role == HttpPolicyRole::Texture || role == HttpPolicyRole::TextureAux; }
inline unsigned limit(HttpPolicyRole role, unsigned baseline) noexcept
{
    if (!enabled() || !cdnRole(role) || SL_HTTP_ASSET_TRIAL == 20) return baseline;
    return (std::min)(baseline, unsigned(SL_HTTP_ASSET_TRIAL));
}
inline bool semanticHttp(unsigned type) noexcept
{ return type == 404 || type == 429 || (type >= 499 && type <= 599); }
inline CURLcode configureProtocol(CURL* handle, HttpPolicyRole role, bool bodyGet) noexcept
{
    const bool h2 = bodyGet && cdnRole(role) && enabled();
    const auto code = curl_easy_setopt(handle, CURLOPT_HTTP_VERSION,
                                      h2 ? long(CURL_HTTP_VERSION_2TLS) : long(CURL_HTTP_VERSION_1_1));
    if (code != CURLE_OK) return code;
    return curl_easy_setopt(handle, CURLOPT_PIPEWAIT, h2 ? 1L : 0L);
}
}}
#endif
