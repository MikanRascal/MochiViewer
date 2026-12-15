/**
 * @file slupdatechecker.cpp
 * @brief Update check (#293): Stable/Matcha lanes, inline changelog, Defer/Skip actions,
 *        and interactive or background handoff to SLUpdater.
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

#include "slupdatechecker.h"
#include "slupdateapply.h"
#include "slupdater.h"

#include <array>
#include <cstdlib>
#include <ctime>
#include <map>
#include <string>

#include <boost/json.hpp>

#include "llapp.h"
#include "llcorehttputil.h"
#include "llcoros.h"
#include "lldir.h"
#include "llfile.h"
#include "llnotificationsutil.h"
#include "llstartup.h"
#include "lltimer.h"
#include "lltrans.h"
#include "llversioninfo.h"
#include "llviewercontrol.h"
#include "llweb.h"

namespace
{
    constexpr size_t MAX_FEED_BYTES = 64 * 1024;
    constexpr unsigned int TIMEOUT_SECONDS = 20;
    constexpr const char* RELEASE_NOTES_FALLBACK = "https://github.com/MikanRascal/MochiViewer/releases";

    using Version = std::array<U64, 4>;

    struct Feed
    {
        Version     version{};
        std::string build;      // e.g. "1.9.1.1"
        std::string label;      // e.g. "1.9.1" or "1.9.2-matcha.1"
        std::string lane;       // "stable" or "matcha"
        std::string notes_url;
        std::string changelog;  // sanitized plain-text changelog summary
        std::map<std::string, std::string> downloads;
        std::string update_manifest;
        std::string update_signature;
    };

    enum class Install { WindowsSetup, WindowsZip, LinuxTarball, Flatpak, Deb, Aur, Other };

    double sNextCheck = 0.0;
    bool sInFlight = false;
    std::string sNotifiedBuild;
    bool sWarnedBadFeed = false;

    U32 now_unix()
    {
        const std::time_t t = std::time(nullptr);
        return t > 0 ? (U32)t : 0u;
    }

    bool parse_version(const std::string& text, Version& out)
    {
        size_t part = 0, digits = 0;
        U64 value = 0;
        for (char c : text)
        {
            if (c >= '0' && c <= '9')
            {
                if (++digits > 9) return false;
                value = value * 10 + (U64)(c - '0');
            }
            else if (c == '.' && digits > 0 && part < 3)
            {
                out[part++] = value;
                value = 0;
                digits = 0;
            }
            else
            {
                return false;
            }
        }
        if (part != 3 || digits == 0) return false;
        out[3] = value;
        return true;
    }

    Version running_version(std::string& display)
    {
        Version v{};
        const std::string fake = gSavedSettings.getString("UpdateCheckFakeVersion");
        if (!fake.empty() && parse_version(fake, v))
        {
            display = fake;
            return v;
        }
        const LLVersionInfo& info = LLVersionInfo::instance();
        v = { (U64)info.getMajor(), (U64)info.getMinor(), (U64)info.getPatch(), info.getBuild() };
        display = llformat("%llu.%llu.%llu.%llu", (unsigned long long)v[0], (unsigned long long)v[1],
                           (unsigned long long)v[2], (unsigned long long)v[3]);
        return v;
    }

    bool is_test_build()
    {
        const LLVersionInfo& info = LLVersionInfo::instance();
        const LLVersionInfo::ViewerMaturity maturity = info.getViewerMaturity();
        return info.getBuild() == 0
            || (maturity != LLVersionInfo::RELEASE_VIEWER && maturity != LLVersionInfo::BETA_VIEWER);
    }

    std::string effective_lane()
    {
        if (LLVersionInfo::instance().getViewerMaturity() != LLVersionInfo::RELEASE_VIEWER)
        {
            return "matcha";
        }
        std::string lane = gSavedSettings.getString("UpdateLane");
        LLStringUtil::toLower(lane);
        if (lane == "matcha" || lane == "fast" || gSavedSettings.getBOOL("UpdaterWillingToTest"))
        {
            return "matcha";
        }
        return "stable";
    }

    std::string feed_url()
    {
        if (SLUpdateApply::isJetstreamBuild())
        {
            return gSavedSettings.getString("UpdateCheckURLJetstream");
        }
        const bool matcha = (effective_lane() == "matcha");
        return gSavedSettings.getString(matcha ? "UpdateCheckURLBeta" : "UpdateCheckURLRelease");
    }

    bool is_https(const std::string& url)
    {
        return url.compare(0, 8, "https://") == 0 && url.size() > 8;
    }

#if LL_LINUX
    std::string read_marker(const std::string& path)
    {
        if (!LLFile::isfile(path)) return std::string();
        llifstream in(path.c_str());
        std::string line;
        std::getline(in, line);
        LLStringUtil::trim(line);
        return line;
    }
#endif

    Install detect_install()
    {
#if LL_WINDOWS
        const std::string list = gDirUtilp->getExecutableDir() + gDirUtilp->getDirDelimiter() + "uninstall_list.nsh.txt";
        return LLFile::isfile(list) ? Install::WindowsSetup : Install::WindowsZip;
#elif LL_LINUX
        if (std::getenv("FLATPAK_ID") || LLFile::isfile("/.flatpak-info"))
        {
            return Install::Flatpak;
        }
        std::string by = read_marker(gDirUtilp->getAppRODataDir() + "/.packaged-by");
        if (by.empty())
        {
            by = read_marker(gDirUtilp->getExecutableDir() + "/../.packaged-by");
        }
        if (by.empty()) return Install::LinuxTarball;
        if (by == "flatpak") return Install::Flatpak;
        if (by == "deb") return Install::Deb;
        return Install::Aur;
#else
        return Install::Other;
#endif
    }

    Install install_kind()
    {
        static const Install kind = detect_install();
        return kind;
    }

    std::string download_url(const Feed& feed)
    {
        const char* first = nullptr;
        const char* second = nullptr;
        switch (install_kind())
        {
            case Install::WindowsSetup: first = "windows_setup"; second = "windows_zip"; break;
            case Install::WindowsZip:   first = "windows_zip";   second = "windows_setup"; break;
            case Install::LinuxTarball: first = "linux_tarball"; break;
            default: break;
        }
        for (const char* key : { first, second })
        {
            if (!key) continue;
            auto it = feed.downloads.find(key);
            if (it != feed.downloads.end()) return it->second;
        }
        return feed.notes_url;
    }

    std::string clean_label(const std::string& label, const std::string& fallback)
    {
        std::string out;
        for (char c : label)
        {
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')
                || c == ' ' || c == '.' || c == '-' || c == '(' || c == ')')
            {
                out += c;
            }
        }
        LLStringUtil::trim(out);
        return out.empty() || out.size() > 64 ? fallback : out;
    }

    std::string clean_changelog(const std::string& raw)
    {
        std::string out;
        out.reserve(std::min<size_t>(raw.size(), 1200));
        for (size_t i = 0; i < raw.size() && out.size() < 1200; ++i)
        {
            const unsigned char c = (unsigned char)raw[i];
            if (c == '\r') continue;
            if (c == '\n' || c == '\t' || (c >= 0x20 && c != 0x7f))
            {
                out.push_back((char)c);
            }
        }
        LLStringUtil::trim(out);
        if (out.empty())
        {
            out = "See full changelog for details.";
        }
        else if (raw.size() > 1200)
        {
            out += "\n...";
        }
        return out;
    }

    std::string json_string(const boost::json::object& obj, const char* key)
    {
        const boost::json::value* v = obj.if_contains(key);
        return v && v->is_string() ? std::string(v->as_string()) : std::string();
    }

    bool parse_feed(const std::string& text, Feed& feed)
    {
        boost::system::error_code ec;
        const boost::json::value doc = boost::json::parse(text, ec);
        if (ec || !doc.is_object()) return false;
        const boost::json::object& obj = doc.as_object();
        feed.build = json_string(obj, "build");
        if (!parse_version(feed.build, feed.version)) return false;
        feed.label = clean_label(json_string(obj, "label"), feed.build);
        feed.lane = json_string(obj, "lane");
        if (feed.lane != "matcha" && feed.lane != "stable")
        {
            feed.lane = effective_lane();
        }
        feed.notes_url = json_string(obj, "notes_url");
        if (!is_https(feed.notes_url)) return false;
        feed.changelog = clean_changelog(json_string(obj, "changelog"));
        if (const boost::json::value* dl = obj.if_contains("downloads"); dl && dl->is_object())
        {
            for (const auto& entry : dl->as_object())
            {
                if (entry.value().is_string() && is_https(std::string(entry.value().as_string())))
                {
                    feed.downloads[std::string(entry.key())] = std::string(entry.value().as_string());
                }
            }
        }
        if (const boost::json::value* up = obj.if_contains("update"); up && up->is_object())
        {
            feed.update_manifest = json_string(up->as_object(), "manifest");
            feed.update_signature = json_string(up->as_object(), "signature");
            if (feed.update_manifest.size() > 64 * 1024 || feed.update_signature.size() > 512)
            {
                feed.update_manifest.clear();
                feed.update_signature.clear();
            }
        }
        return true;
    }

    void warn_bad_feed(const std::string& why)
    {
        if (!sWarnedBadFeed)
        {
            sWarnedBadFeed = true;
            LL_WARNS("UpdateCheck") << "Update check: " << why << LL_ENDL;
        }
    }

    void notify_failed(bool manual)
    {
        if (manual)
        {
            LLNotificationsUtil::add("UpdateCheckFailed");
        }
    }

    void offer_update(const Feed& feed, const std::string& current, const std::string& lane, bool manual)
    {
        const std::string suffix = manual ? "Modal" : "";
        sNotifiedBuild = feed.build;
        LLSD args;
        args["VERSION"] = feed.label;
        args["CURRENT"] = current;
        args["LANE"] = (lane == "matcha") ? "Matcha" : "Stable";
        args["CHANGELOG"] = feed.changelog;

        const std::string notes = feed.notes_url;
        const Install kind = install_kind();
        if (kind == Install::Flatpak || kind == Install::Deb || kind == Install::Aur)
        {
            LLStringUtil::format_map_t how_args;
            const char* app_id = std::getenv("FLATPAK_ID");
            how_args["[APP_ID]"] = app_id && *app_id ? std::string(app_id) : std::string("org.slipstreamviewer.Slipstream");
            args["HOW"] = LLTrans::getString(kind == Install::Flatpak ? "UpdateHowFlatpak"
                                             : kind == Install::Deb   ? "UpdateHowDeb"
                                                                      : "UpdateHowAUR", how_args);
            LLNotificationsUtil::add("UpdateAvailablePackaged" + suffix, args, LLSD(),
                [notes](const LLSD& notification, const LLSD& response)
                {
                    if (LLNotificationsUtil::getSelectedOption(notification, response) == 0)
                    {
                        LLWeb::loadURLExternal(notes);
                    }
                });
            return;
        }

        const bool can_patch = SLUpdater::canHandleManifest(
            feed.update_manifest, feed.update_signature, feed.build, current, lane);

        if (can_patch)
        {
            const std::string manifest = feed.update_manifest;
            const std::string sig = feed.update_signature;
            const std::string build = feed.build;
            const std::string changelog = feed.changelog;
            LLNotificationsUtil::add("UpdateAvailablePatch" + suffix, args, LLSD(),
                [manifest, sig, build, current, lane, notes, changelog](const LLSD& notification, const LLSD& response)
                {
                    switch (LLNotificationsUtil::getSelectedOption(notification, response))
                    {
                        case 0:
                            SLUpdater::startManualUpdate(manifest, sig, build, current, lane, notes, changelog);
                            break;
                        case 1:
                            SLUpdateChecker::deferUpdates(24);
                            break;
                        case 2:
                            gSavedSettings.setString("UpdateCheckSkippedBuild", build);
                            break;
                        case 3:
                            LLWeb::loadURLExternal(notes);
                            break;
                        default:
                            break;
                    }
                });
            return;
        }

        const std::string download = download_url(feed);
        const std::string build = feed.build;
        LLNotificationsUtil::add("UpdateAvailable" + suffix, args, LLSD(),
            [notes, download, build](const LLSD& notification, const LLSD& response)
            {
                switch (LLNotificationsUtil::getSelectedOption(notification, response))
                {
                    case 0: LLWeb::loadURLExternal(download); break;
                    case 1: SLUpdateChecker::deferUpdates(24); break;
                    case 2: gSavedSettings.setString("UpdateCheckSkippedBuild", build); break;
                    case 3: LLWeb::loadURLExternal(notes); break;
                    default: break;
                }
            });
    }

    enum class FetchResult { Ok, HttpFailed, Malformed, Exiting };

    FetchResult fetch_feed(const std::string& url, Feed& feed, std::string& why)
    {
        LLCore::HttpRequest::policy_t policy(LLCore::HttpRequest::DEFAULT_POLICY_ID);
        LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t adapter(new LLCoreHttpUtil::HttpCoroutineAdapter("UpdateCheck", policy));
        LLCore::HttpRequest::ptr_t request(new LLCore::HttpRequest);
        LLCore::HttpOptions::ptr_t options(new LLCore::HttpOptions);
        options->setTimeout(TIMEOUT_SECONDS);
        options->setRetries(0);
        // Follow 302 redirects (required for GitHub Releases static asset downloads).
        options->setFollowRedirects(true);
        options->setMaxBodyBytes(MAX_FEED_BYTES);
        LLCore::HttpHeaders::ptr_t headers(new LLCore::HttpHeaders);
        headers->append(HTTP_OUT_HEADER_ACCEPT, HTTP_CONTENT_JSON);

        LLSD result = adapter->getRawAndSuspend(request, url, options, headers);
        if (LLApp::isExiting()) return FetchResult::Exiting;

        const LLSD& http = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS];
        const LLCore::HttpStatus status = LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(http);
        if (!status)
        {
            why = status.toString();
            return FetchResult::HttpFailed;
        }
        const LLSD::Binary& raw = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS_RAW].asBinary();
        if (raw.size() > MAX_FEED_BYTES || !parse_feed(std::string(raw.begin(), raw.end()), feed))
        {
            why = "malformed feed from " + url;
            return FetchResult::Malformed;
        }
        return FetchResult::Ok;
    }

    void check_coro(std::string url, bool manual)
    {
        Feed feed;
        std::string why;
        const FetchResult fetched = fetch_feed(url, feed, why);
        sInFlight = false;
        if (fetched == FetchResult::Exiting) return;
        if (fetched == FetchResult::HttpFailed)
        {
            LL_INFOS("UpdateCheck") << "Update check failed: " << why << LL_ENDL;
            notify_failed(manual);
            return;
        }
        if (fetched == FetchResult::Malformed)
        {
            warn_bad_feed("ignoring " + why);
            notify_failed(manual);
            return;
        }

        std::string current;
        const Version running = running_version(current);
        const bool newer = feed.version > running;
        const std::string lane = effective_lane();
        LL_INFOS("UpdateCheck") << "Update check (" << lane << " lane): running " << current
                                << ", feed offers " << feed.build << (newer ? " (newer)" : "") << LL_ENDL;
        if (!newer)
        {
            if (manual)
            {
                LLSD args;
                args["CURRENT"] = current;
                LLNotificationsUtil::add("UpdateCheckUpToDate", args);
            }
            return;
        }

        const U32 deferred_until = gSavedSettings.getU32("UpdateCheckDeferredUntil");
        if (!manual && deferred_until > 0 && now_unix() < deferred_until)
        {
            LL_INFOS("UpdateCheck") << "Update " << feed.build << " deferred until " << deferred_until << LL_ENDL;
            return;
        }
        if (!manual && feed.build == gSavedSettings.getString("UpdateCheckSkippedBuild"))
        {
            return;
        }

        if (SLUpdater::onFeedUpdate(feed.update_manifest, feed.update_signature, feed.build, current,
                                    lane, feed.notes_url, feed.changelog))
        {
            sNotifiedBuild = feed.build;
            return;
        }
        if (!manual && feed.build == sNotifiedBuild)
        {
            return;
        }
        offer_update(feed, current, lane, manual);
    }

    void start_check(bool manual)
    {
        if (manual)
        {
            // Explicit manual check clears an active deferral so the user sees the update.
            gSavedSettings.setU32("UpdateCheckDeferredUntil", 0);
        }
        const std::string url = feed_url();
        if (!is_https(url))
        {
            if (!url.empty()) warn_bad_feed("update feed URL is not https, not checking: " + url);
            notify_failed(manual);
            return;
        }
        if (sInFlight)
        {
            return;
        }
        sInFlight = true;
        LLCoros::instance().launch("SLUpdateChecker::check", [url, manual]() { check_coro(url, manual); });
    }

    void release_notes_coro(std::string url)
    {
        std::string notes = RELEASE_NOTES_FALLBACK;
        if (is_https(url))
        {
            Feed feed;
            std::string why;
            const FetchResult fetched = fetch_feed(url, feed, why);
            if (fetched == FetchResult::Exiting) return;
            std::string current;
            const Version running = running_version(current);
            if (fetched == FetchResult::Ok && feed.version == running)
            {
                notes = feed.notes_url;
            }
        }
        LL_INFOS("UpdateCheck") << "Release notes: opening " << notes << LL_ENDL;
        LLWeb::loadURLInternal(notes);
    }
}

namespace SLUpdateChecker
{
    void idle()
    {
        if (LLStartUp::getStartupState() < STATE_STARTED || is_test_build()) return;
        static bool lane_hooked = false;
        if (!lane_hooked)
        {
            lane_hooked = true;
            if (LLControlVariable* lane_ctrl = gSavedSettings.getControl("UpdateLane"))
            {
                lane_ctrl->getSignal()->connect([](LLControlVariable*, const LLSD&, const LLSD&)
                {
                    // Switching lanes clears any prior deferral and checks the newly selected lane immediately.
                    gSavedSettings.setU32("UpdateCheckDeferredUntil", 0);
                    sNotifiedBuild.clear();
                    if (gSavedSettings.getBOOL("UpdateCheckEnabled"))
                    {
                        start_check(false);
                    }
                });
            }
        }
        static LLCachedControl<bool> enabled(gSavedSettings, "UpdateCheckEnabled", true);
        if (!enabled) return;
        const double now = LLTimer::getTotalSeconds();
        if (sNextCheck == 0.0)
        {
            sNextCheck = now + FIRST_CHECK_DELAY;
            return;
        }
        if (now < sNextCheck || sInFlight) return;
        sNextCheck = now + CHECK_INTERVAL;
        start_check(false);
    }

    void checkNow()
    {
        start_check(true);
    }

    void showReleaseNotes()
    {
        const std::string url = feed_url();
        LLCoros::instance().launch("SLUpdateChecker::releaseNotes", [url]() { release_notes_coro(url); });
    }

    std::string selectedLane()
    {
        return effective_lane();
    }

    void deferUpdates(unsigned int hours)
    {
        const U32 until = now_unix() + (U32)hours * 3600u;
        gSavedSettings.setU32("UpdateCheckDeferredUntil", until);
        LL_INFOS("UpdateCheck") << "Update deferred for " << hours << " hours (until " << until << ")" << LL_ENDL;
    }

    const char* installKindName()
    {
        switch (install_kind())
        {
            case Install::WindowsSetup: return "windows_setup";
            case Install::WindowsZip: return "windows_zip";
            case Install::Flatpak: return "flatpak";
            case Install::Deb: return "deb";
            case Install::Aur: return "aur";
            case Install::LinuxTarball: return "tarball";
            default: return "other";
        }
    }

    const char* installArtifactKey()
    {
        switch (install_kind())
        {
            case Install::WindowsSetup: return "windows_setup";
            case Install::LinuxTarball: return "linux_tarball";
            default: return nullptr;
        }
    }

    bool isPatchableWindowsInstall()
    {
#if LL_WINDOWS
        const Install k = install_kind();
        return k == Install::WindowsSetup || k == Install::WindowsZip;
#else
        return false;
#endif
    }

    bool isReleaseBuild()
    {
        return LLVersionInfo::instance().getViewerMaturity() == LLVersionInfo::RELEASE_VIEWER;
    }
}
