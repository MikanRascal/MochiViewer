/**
 * @file slupdater.cpp
 * @brief Auto-updater (#421): signed delta patching (ZIP HTTP Range + MZDIFF1 binary diff)
 *        with full-installer fallback, Windows mochi_updater.exe atomic apply & rollback,
 *        and changelog / defer / skip notifications.
 */

#include "llviewerprecompiledheaders.h"

#include "slupdater.h"

#include "slupdateapply.h"
#include "slupdatechecker.h"
#include "slupdatepatch.h"
#include "slupdateverify.h"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <thread>
#include <vector>

#include <boost/json.hpp>

#include "llapp.h"
#include "llappviewer.h"
#include "llcorehttputil.h"
#include "llcoros.h"
#include "lldir.h"
#include "lldiriterator.h"
#include "lleventcoro.h"
#include "llfile.h"
#include "llnotificationsutil.h"
#include "llstartup.h"
#include "llversioninfo.h"
#include "llviewercontrol.h"
#include "llweb.h"

#if LL_WINDOWS
#   ifndef WIN32_LEAN_AND_MEAN
#       define WIN32_LEAN_AND_MEAN
#   endif
#   ifndef NOMINMAX
#       define NOMINMAX
#   endif
#   include <windows.h>
#endif

namespace fs = std::filesystem;

namespace
{
    constexpr U64  CHUNK_BYTES = 2u * 1024 * 1024;
    constexpr F32  CHUNK_PAUSE = 0.25f;
    constexpr S32  MAX_CHUNK_FAILURES = 4;

    bool sActive = false;
    std::string sActiveBuild;
    std::string sStagedBuild;
    bool sApplyOnExitRequested = false;

    std::string state_dir()
    {
#if LL_WINDOWS
        const char* local = std::getenv("LOCALAPPDATA");
        const char* leaf = SLUpdateApply::isJetstreamBuild() ? "\\MochiViewer\\update-jetstream" : "\\MochiViewer\\update";
        return local && *local ? std::string(local) + leaf : std::string();
#else
        return SLUpdateApply::stateDir();
#endif
    }

    std::string join_path(const std::string& dir, const std::string& name)
    {
#if LL_WINDOWS
        return dir + "\\" + name;
#else
        return dir + "/" + name;
#endif
    }

    fs::path join_rel_path(const fs::path& root, const std::string& rel)
    {
        fs::path out = root;
        size_t pos = 0;
        while (pos < rel.size())
        {
            size_t slash = rel.find('/', pos);
            if (slash == std::string::npos) slash = rel.size();
            out /= rel.substr(pos, slash - pos);
            pos = slash + 1;
        }
        return out;
    }

    bool read_text(const std::string& path, std::string& out, size_t limit = 256 * 1024)
    {
        std::ifstream in(path, std::ios::binary);
        if (!in) return false;
        out.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        return out.size() <= limit;
    }

    std::string trim_nl(std::string s)
    {
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
        return s;
    }

    bool write_text_atomic(const std::string& path, const std::string& text)
    {
        std::error_code ec;
        const fs::path p(path);
        if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
        const std::string tmp = path + ".tmp";
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out.write(text.data(), (std::streamsize)text.size());
            if (!out.flush()) return false;
        }
        return LLFile::replace(tmp, path) == 0;
    }

    void cancel_pending()
    {
        const std::string dir = state_dir();
        if (!dir.empty()) LLFile::remove(join_path(dir, "pending-update"));
        sStagedBuild.clear();
        sApplyOnExitRequested = false;
    }

    bool is_bad_build(const std::string& build)
    {
        std::string text;
        return read_text(join_path(state_dir(), "bad-build"), text, 256) && trim_nl(text) == build;
    }

    std::string updates_dir()
    {
        return gDirUtilp->getExpandedFilename(LL_PATH_CACHE, "updates");
    }

    std::string install_root()
    {
#if LL_WINDOWS
        return gDirUtilp->getExecutableDir();
#else
        return gDirUtilp->getExecutableDir() + "/..";
#endif
    }

    bool dir_writable(const std::string& dir)
    {
#if LL_WINDOWS
        const std::string probe = join_path(dir, ".mochi_update_probe");
        {
            std::ofstream out(probe, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out << "ok";
        }
        LLFile::remove(probe);
        return true;
#else
        return access(dir.c_str(), W_OK | X_OK) == 0;
#endif
    }

    void prune_updates(const std::string& keep_build)
    {
        const std::string dir = updates_dir();
        std::string name;
        LLDirIterator iter(dir, "*");
        while (iter.next(name))
        {
            if (name != keep_build) gDirUtilp->deleteDirAndContents(gDirUtilp->add(dir, name));
        }
    }

    std::string format_bytes(U64 bytes)
    {
        if (bytes < 1024ull * 1024ull)
        {
            return llformat("%.0f KB", (double)bytes / 1024.0);
        }
        return llformat("%.1f MB", (double)bytes / (1024.0 * 1024.0));
    }

    // ---- HTTP helpers ------------------------------------------------------------

    struct Job
    {
        SLUpdateApply::Manifest manifest;
        std::string             manifest_text;
        std::string             signature;
        std::string             artifact_key;  // linux_tarball / windows_setup (fallback)
        std::string             patch_key;     // windows_x64 / linux_x86_64
        std::string             version_label;
        std::string             notes_url;
        std::string             changelog;
        bool                    manual_trigger = false;
    };

    S32 get_range(const std::string& url, U64 first, U64 last, std::string& body)
    {
        LLCore::HttpRequest::policy_t policy(LLCore::HttpRequest::DEFAULT_POLICY_ID);
        LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t adapter(new LLCoreHttpUtil::HttpCoroutineAdapter("UpdateDownload", policy));
        LLCore::HttpRequest::ptr_t request(new LLCore::HttpRequest);
        LLCore::HttpOptions::ptr_t options(new LLCore::HttpOptions);
        options->setTimeout(60);
        options->setRetries(0);
        options->setFollowRedirects(true);
        LLCore::HttpHeaders::ptr_t headers(new LLCore::HttpHeaders);
        headers->append("Range", llformat("bytes=%llu-%llu", (unsigned long long)first, (unsigned long long)last));
        LLSD result = adapter->getRawAndSuspend(request, url, options, headers);
        const LLSD& http = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS];
        const S32 code = http[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS_STATUS].asInteger();
        const LLCore::HttpStatus status = LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(http);
        if (status && (code == 206 || code == 200))
        {
            const LLSD::Binary& raw = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS_RAW].asBinary();
            body.assign(raw.begin(), raw.end());
        }
        return code;
    }

    // Downloads [remote_first, remote_last] into `dest_path` using resumable 2 MiB ranged GETs.
    bool download_ranged_to_file(const std::string& url, U64 remote_first, U64 remote_size,
                                 const std::string& dest_path, U64& bytes_downloaded_out,
                                 F32 chunk_pause)
    {
        const std::string part = dest_path + ".part";
        U64 have = 0;
        if (LLFile::isfile(part))
        {
            llstat st;
            have = LLFile::stat(part, &st) == 0 ? (U64)st.st_size : 0;
            if (have > remote_size) { LLFile::remove(part); have = 0; }
        }
        S32 failures = 0;
        while (have < remote_size && !LLApp::isExiting())
        {
            const U64 chunk_len = std::min<U64>(CHUNK_BYTES, remote_size - have);
            const U64 req_first = remote_first + have;
            const U64 req_last  = req_first + chunk_len - 1;
            std::string body;
            const S32 code = get_range(url, req_first, req_last, body);
            if (LLApp::isExiting()) return false;
            const bool full_small_200 = (code == 200 && remote_first == 0 && have == 0 && body.size() == remote_size);
            if ((!full_small_200 && code != 206) || body.size() != (size_t)chunk_len)
            {
                LL_WARNS("SLUpdater") << "Range " << req_first << "-" << req_last << " failed: HTTP " << code
                                      << ", got " << body.size() << " bytes" << LL_ENDL;
                if (++failures >= MAX_CHUNK_FAILURES || (code == 200 && !full_small_200)) return false;
                llcoro::suspendUntilTimeout(3.f * failures);
                continue;
            }
            failures = 0;
            {
                std::ofstream out(part, std::ios::binary | std::ios::app);
                out.write(body.data(), (std::streamsize)body.size());
                if (!out.flush()) return false;
            }
            have += body.size();
            bytes_downloaded_out += body.size();
            if (have < remote_size && chunk_pause > 0.f)
            {
                llcoro::suspendUntilTimeout(chunk_pause);
            }
        }
        if (have < remote_size) return false;
        return LLFile::replace(part, dest_path) == 0;
    }

    template <typename Fn>
    void run_off_main_thread(Fn&& fn)
    {
        std::atomic<bool> done(false);
        std::thread worker([&]()
        {
            fn();
            done = true;
        });
        while (!done && !LLApp::isExiting())
        {
            llcoro::suspendUntilTimeout(0.05f);
        }
        worker.join();
    }

    void notify_staged(const Job& job, const std::string& summary_text)
    {
        const std::string build = job.manifest.build;
        const std::string notes = !job.notes_url.empty() ? job.notes_url : job.manifest.notes_url;
        const std::string changelog = !job.changelog.empty() ? job.changelog : job.manifest.changelog;

        LLSD args;
        args["VERSION"] = job.version_label;
        args["SUMMARY"] = summary_text;
        args["CHANGELOG"] = changelog.empty() ? "See full changelog for details." : changelog;

        const bool use_modal = job.manual_trigger || (LLStartUp::getStartupState() < STATE_STARTED);
        LLNotificationsUtil::add(use_modal ? "UpdateStagedModal" : "UpdateStaged", args, LLSD(),
            [build, notes](const LLSD& notification, const LLSD& response)
            {
                switch (LLNotificationsUtil::getSelectedOption(notification, response))
                {
                    case 0: // Restart and update
                        sApplyOnExitRequested = true;
                        if (LLAppViewer::instance())
                        {
                            LLAppViewer::instance()->userQuit();
                        }
                        break;
                    case 1: // Install next start
                        break;
                    case 2: // Later (defer 24h, keep cached payload)
                        SLUpdater::deferPending(24);
                        break;
                    case 3: // Skip this version
                        cancel_pending();
                        gSavedSettings.setString("UpdateCheckSkippedBuild", build);
                        break;
                    case 4: // Full changelog
                        if (!notes.empty()) LLWeb::loadURLExternal(notes);
                        break;
                    default:
                        break;
                }
            });
    }

    // ---- Delta patch downloader (Tier 1 ZIP Range + Tier 2 MZDIFF1) --------------

    bool run_delta_patch_download(const Job& job, const std::string& dir, std::string& summary_out)
    {
        auto pt_it = job.manifest.patches.find(job.patch_key);
        if (pt_it == job.manifest.patches.end()) return false;
        const SLUpdateApply::PatchTarget& pt = pt_it->second;

        U64 total_downloaded = 0;
        const std::string files_gz = gDirUtilp->add(dir, "files.json.gz");

        const F32 pause = job.manual_trigger ? 0.f : CHUNK_PAUSE;

        // 1. Fetch & verify the signed file index (.files.json.gz).
        bool have_valid_index = false;
        if (LLFile::isfile(files_gz))
        {
            unsigned long long sz = 0;
            const std::string h = SLUpdateVerify::sha256File(files_gz, &sz);
            have_valid_index = (sz == pt.files_size && SLUpdateVerify::sameDigest(h, pt.files_sha256));
        }
        if (!have_valid_index)
        {
            if (!download_ranged_to_file(pt.files_url, 0, pt.files_size, files_gz, total_downloaded, pause))
            {
                return false;
            }
            unsigned long long sz = 0;
            const std::string h = SLUpdateVerify::sha256File(files_gz, &sz);
            if (sz != pt.files_size || !SLUpdateVerify::sameDigest(h, pt.files_sha256))
            {
                LL_WARNS("SLUpdater") << "Downloaded files.json.gz failed SHA-256 verification" << LL_ENDL;
                LLFile::remove(files_gz);
                return false;
            }
        }

        std::vector<SLUpdatePatch::FileEntry> files;
        std::string parse_err;
        if (!SLUpdatePatch::parseFilesIndexGz(files_gz, files, parse_err))
        {
            LL_WARNS("SLUpdater") << "Failed to parse files.json.gz: " << parse_err << LL_ENDL;
            return false;
        }

        const fs::path root(install_root());
        const fs::path payload_dir = fs::path(dir) / "payload";
        {
            std::error_code ec;
            fs::create_directories(payload_dir, ec);
        }

        // Map deltas by target file path for O(log N) lookup.
        std::map<std::string, std::vector<SLUpdatePatch::DeltaEntry>> deltas_by_path;
        for (const SLUpdatePatch::DeltaEntry& d : pt.deltas)
        {
            deltas_by_path[d.path].push_back(d);
        }

        // 2. Scan installed tree & already-staged payload off the main thread.
        struct DeltaWork
        {
            SLUpdatePatch::FileEntry  file;
            SLUpdatePatch::DeltaEntry delta;
            std::string               local_path;
        };
        std::vector<DeltaWork> delta_jobs;
        std::vector<SLUpdatePatch::FileEntry> range_needed;
        size_t unchanged_count = 0;

        run_off_main_thread([&]()
        {
            for (const SLUpdatePatch::FileEntry& fe : files)
            {
                if (LLApp::isExiting()) return;
                const fs::path staged_p = join_rel_path(payload_dir, fe.path);
                std::error_code ec;
                if (fs::is_regular_file(staged_p, ec) && fs::file_size(staged_p, ec) == fe.raw_size)
                {
                    unsigned long long sz = 0;
                    if (SLUpdateVerify::sameDigest(SLUpdateVerify::sha256File(staged_p.string(), &sz), fe.sha256))
                    {
                        continue; // already verified in staging cache
                    }
                }

                const fs::path local_p = join_rel_path(root, fe.path);
                if (fs::is_regular_file(local_p, ec))
                {
                    const uint64_t local_sz = fs::file_size(local_p, ec);
                    const bool has_delta = deltas_by_path.count(fe.path) > 0;
                    if (!ec && (local_sz == fe.raw_size || has_delta))
                    {
                        unsigned long long sz = 0;
                        const std::string local_sha = SLUpdateVerify::sha256File(local_p.string(), &sz);
                        if (local_sz == fe.raw_size && SLUpdateVerify::sameDigest(local_sha, fe.sha256))
                        {
                            ++unchanged_count;
                            continue;
                        }
                        if (has_delta && !local_sha.empty())
                        {
                            bool matched_delta = false;
                            for (const SLUpdatePatch::DeltaEntry& d : deltas_by_path[fe.path])
                            {
                                if (SLUpdateVerify::sameDigest(local_sha, d.from_sha256)
                                    && SLUpdateVerify::sameDigest(fe.sha256, d.to_sha256))
                                {
                                    delta_jobs.push_back({ fe, d, local_p.string() });
                                    matched_delta = true;
                                    break;
                                }
                            }
                            if (matched_delta) continue;
                        }
                    }
                }
                range_needed.push_back(fe);
            }
        });
        if (LLApp::isExiting()) return false;

        LL_INFOS("SLUpdater") << "Delta plan for " << job.manifest.build << ": "
                              << unchanged_count << " unchanged, "
                              << delta_jobs.size() << " binary delta(s), "
                              << range_needed.size() << " ZIP range file(s)" << LL_ENDL;

        // 3. Tier 2: download and apply MZDIFF1 binary deltas (falling back to Tier 1 on error).
        size_t delta_applied = 0;
        for (size_t i = 0; i < delta_jobs.size() && !LLApp::isExiting(); ++i)
        {
            const DeltaWork& dw = delta_jobs[i];
            const std::string patch_file = gDirUtilp->add(dir, llformat("delta_%u.mzdiff", (unsigned)i));
            bool ok = download_ranged_to_file(dw.delta.url, 0, dw.delta.size, patch_file, total_downloaded, pause);
            if (ok)
            {
                unsigned long long psz = 0;
                const std::string psha = SLUpdateVerify::sha256File(patch_file, &psz);
                if (psz != dw.delta.size || !SLUpdateVerify::sameDigest(psha, dw.delta.sha256))
                {
                    LL_WARNS("SLUpdater") << "Binary delta hash mismatch for " << dw.file.path << "; falling back to ZIP range" << LL_ENDL;
                    ok = false;
                }
            }
            if (ok)
            {
                const fs::path staged_out = join_rel_path(payload_dir, dw.file.path);
                std::string patch_err;
                bool applied = false;
                run_off_main_thread([&]()
                {
                    applied = SLUpdatePatch::applyBinaryPatch(
                        dw.local_path, patch_file, staged_out.string(),
                        dw.file.sha256, dw.file.raw_size, patch_err);
                });
                ok = applied;
                if (!ok)
                {
                    LL_WARNS("SLUpdater") << "Binary patch apply failed for " << dw.file.path << ": " << patch_err
                                          << "; falling back to ZIP range" << LL_ENDL;
                }
            }
            LLFile::remove(patch_file);
            if (ok)
            {
                ++delta_applied;
            }
            else
            {
                range_needed.push_back(dw.file);
            }
        }
        if (LLApp::isExiting()) return false;

        // 4. Tier 1: coalesce and fetch remaining changed files via HTTP Range from release ZIP.
        std::vector<SLUpdatePatch::RangeBatch> batches;
        SLUpdatePatch::coalesceZipRanges(range_needed, batches);

        for (size_t bi = 0; bi < batches.size() && !LLApp::isExiting(); ++bi)
        {
            const SLUpdatePatch::RangeBatch& batch = batches[bi];
            const U64 batch_len = (batch.last_byte - batch.first_byte) + 1;

            if (batch.entries.size() == 1 && batch_len > 4ull * 1024 * 1024)
            {
                // Large single file: stream in 2 MiB resumable chunks to disk, then inflate off main thread.
                const SLUpdatePatch::FileEntry& fe = batch.entries[0];
                const std::string slice_file = gDirUtilp->add(dir, llformat("slice_%u.bin", (unsigned)bi));
                if (!download_ranged_to_file(pt.archive_url, batch.first_byte, batch_len, slice_file, total_downloaded, pause))
                {
                    return false;
                }
                const fs::path staged_out = join_rel_path(payload_dir, fe.path);
                std::string ext_err;
                bool ok = false;
                run_off_main_thread([&]()
                {
                    ok = SLUpdatePatch::extractZipEntryFromFile(
                        slice_file, batch.first_byte, fe, staged_out.string(), ext_err);
                });
                LLFile::remove(slice_file);
                if (!ok)
                {
                    LL_WARNS("SLUpdater") << "ZIP slice extract failed for " << fe.path << ": " << ext_err << LL_ENDL;
                    return false;
                }
            }
            else
            {
                // Small/coalesced batch (<= 4 MiB): single HTTP Range request + in-memory inflate.
                std::string body;
                S32 failures = 0;
                bool fetched = false;
                while (!fetched && !LLApp::isExiting())
                {
                    const S32 code = get_range(pt.archive_url, batch.first_byte, batch.last_byte, body);
                    if (LLApp::isExiting()) return false;
                    if (code == 206 && body.size() == (size_t)batch_len)
                    {
                        fetched = true;
                        total_downloaded += body.size();
                    }
                    else
                    {
                        LL_WARNS("SLUpdater") << "Batch range " << batch.first_byte << "-" << batch.last_byte
                                              << " failed: HTTP " << code << " (" << body.size() << " bytes)" << LL_ENDL;
                        if (++failures >= MAX_CHUNK_FAILURES || code == 200) return false;
                        llcoro::suspendUntilTimeout(3.f * failures);
                    }
                }
                if (!fetched) return false;

                std::string ext_err;
                bool all_ok = true;
                run_off_main_thread([&]()
                {
                    for (const SLUpdatePatch::FileEntry& fe : batch.entries)
                    {
                        if (LLApp::isExiting()) { all_ok = false; return; }
                        const fs::path staged_out = join_rel_path(payload_dir, fe.path);
                        if (!SLUpdatePatch::extractZipEntryFromBuffer(
                                reinterpret_cast<const uint8_t*>(body.data()), body.size(),
                                batch.first_byte, fe, staged_out.string(), ext_err))
                        {
                            all_ok = false;
                            return;
                        }
                    }
                });
                if (!all_ok)
                {
                    LL_WARNS("SLUpdater") << "ZIP batch extract failed: " << ext_err << LL_ENDL;
                    return false;
                }
                if (bi + 1 < batches.size() && pause > 0.f)
                {
                    llcoro::suspendUntilTimeout(pause);
                }
            }
        }
        if (LLApp::isExiting()) return false;

        // 5. Write staged.json + pending-update pointer.
        boost::json::object rec;
        rec["mode"] = "patch";
        rec["manifest"] = job.manifest_text;
        rec["signature"] = job.signature;
        rec["platform"] = job.patch_key;
        rec["files_index"] = files_gz;
        rec["payload_dir"] = payload_dir.string();
        rec["downloaded_bytes"] = (int64_t)total_downloaded;

        const std::string staged = gDirUtilp->add(dir, "staged.json");
        { std::error_code mk_ec; fs::create_directories(state_dir(), mk_ec); }
        if (!write_text_atomic(staged, boost::json::serialize(rec))
            || !write_text_atomic(join_path(state_dir(), "pending-update"), staged + "\n"))
        {
            LL_WARNS("SLUpdater") << "Cannot record staged delta patch" << LL_ENDL;
            return false;
        }

        summary_out = format_bytes(total_downloaded) + (delta_applied > 0 ? " binary delta patch" : " file delta patch");
        LL_INFOS("SLUpdater") << "Delta patch for " << job.manifest.build << " verified (" << summary_out << ")" << LL_ENDL;
        return true;
    }

    // ---- Full installer fallback (schema 1 or missing patch target) --------------

    bool run_full_artifact_download(const Job& job, const std::string& dir, std::string& summary_out)
    {
        auto it = job.manifest.artifacts.find(job.artifact_key);
        if (it == job.manifest.artifacts.end()) return false;
        const SLUpdateApply::Artifact& art = it->second;
        const std::string final_path = gDirUtilp->add(dir, art.name);

        const F32 pause = job.manual_trigger ? 0.f : CHUNK_PAUSE;
        U64 total_downloaded = 0;
        if (!download_ranged_to_file(art.url, 0, art.size, final_path, total_downloaded, pause))
        {
            return false;
        }

        unsigned long long size = 0;
        std::string digest;
        run_off_main_thread([&]()
        {
            digest = SLUpdateVerify::sha256File(final_path, &size);
        });
        if (LLApp::isExiting()) return false;
        if (size != art.size || !SLUpdateVerify::sameDigest(digest, art.sha256))
        {
            LL_WARNS("SLUpdater") << "Downloaded installer failed SHA-256 verification; discarding" << LL_ENDL;
            LLFile::remove(final_path);
            return false;
        }

        boost::json::object rec;
        rec["mode"] = "full";
        rec["manifest"] = job.manifest_text;
        rec["signature"] = job.signature;
        rec["artifact"] = job.artifact_key;
        rec["file"] = final_path;

        const std::string staged = gDirUtilp->add(dir, "staged.json");
        { std::error_code mk_ec; fs::create_directories(state_dir(), mk_ec); }
        if (!write_text_atomic(staged, boost::json::serialize(rec))
            || !write_text_atomic(join_path(state_dir(), "pending-update"), staged + "\n"))
        {
            return false;
        }

        summary_out = format_bytes(art.size) + " full installer";
        return true;
    }

    void download_coro(Job job)
    {
        auto finish = [&]() { sActive = false; sActiveBuild.clear(); };
        const std::string build = job.manifest.build;
        const std::string dir = gDirUtilp->add(updates_dir(), build);
        LLFile::mkdir(updates_dir());
        prune_updates(build);
        LLFile::mkdir(dir);

        std::string summary;
        bool ok = false;
        if (!job.patch_key.empty() && job.manifest.patches.count(job.patch_key))
        {
            ok = run_delta_patch_download(job, dir, summary);
        }
        if (!ok && !LLApp::isExiting() && !job.artifact_key.empty() && job.manifest.artifacts.count(job.artifact_key))
        {
            LL_INFOS("SLUpdater") << "Falling back to full artifact download for " << build << LL_ENDL;
            ok = run_full_artifact_download(job, dir, summary);
        }
        if (ok && !LLApp::isExiting())
        {
            sStagedBuild = build;
            notify_staged(job, summary);
        }
        else if (!ok && job.manual_trigger && !LLApp::isExiting())
        {
            const std::string notes = !job.notes_url.empty() ? job.notes_url : job.manifest.notes_url;
            LLSD args;
            args["VERSION"] = job.version_label;
            LLNotificationsUtil::add("UpdateDownloadFailed", args, LLSD(),
                [notes](const LLSD& notification, const LLSD& response)
                {
                    if (LLNotificationsUtil::getSelectedOption(notification, response) == 0 && !notes.empty())
                    {
                        LLWeb::loadURLExternal(notes);
                    }
                });
        }
        finish();
    }

    bool prepare_job(const std::string& manifest_text, const std::string& signature,
                     const std::string& feed_build, const std::string& current_build,
                     const std::string& lane, const std::string& notes_url,
                     const std::string& changelog, Job& job)
    {
        if (manifest_text.empty() || signature.empty() || !SLUpdater::supported()) return false;
        std::string error;
        if (!SLUpdateApply::parseManifest(manifest_text, signature, job.manifest, error))
        {
            LL_WARNS("SLUpdater") << "Ignoring update manifest: " << error << LL_ENDL;
            return false;
        }
        const SLUpdateApply::Manifest& m = job.manifest;
        if (m.build != feed_build || !SLUpdateApply::laneAllowsChannel(lane, m.channel))
        {
            LL_WARNS("SLUpdater") << "Signed manifest (" << m.build << ", " << m.channel
                                  << ") rejected for lane '" << lane << "' / feed " << feed_build << LL_ENDL;
            return false;
        }
        if (SLUpdateApply::compareBuild(m.build, current_build) != 1) return false;
        if (is_bad_build(m.build))
        {
            LL_INFOS("SLUpdater") << "Build " << m.build << " failed to start before; skipping" << LL_ENDL;
            return false;
        }

        const char* pkey = SLUpdater::patchPlatformKey();
        const char* akey = SLUpdater::artifactKey();
        const bool has_patch = pkey && m.patches.count(pkey) > 0;
        const bool has_art   = akey && m.artifacts.count(akey) > 0;
        if (!has_patch && !has_art) return false;

        job.manifest_text = manifest_text;
        job.signature     = signature;
        job.patch_key     = has_patch ? pkey : std::string();
        job.artifact_key  = has_art ? akey : std::string();
        job.version_label = m.version;
        job.notes_url     = notes_url;
        job.changelog     = changelog;
        return true;
    }

#if LL_WINDOWS
    bool launch_win_helper(const fs::path& helper_src, const std::wstring& args)
    {
        if (!fs::is_regular_file(helper_src)) return false;
        wchar_t temp_dir[MAX_PATH * 2] = {};
        if (GetTempPathW((DWORD)(sizeof(temp_dir) / sizeof(temp_dir[0])), temp_dir) == 0) return false;
        const fs::path helper_tmp = fs::path(temp_dir) / (L"mochi_updater_" + std::to_wstring(GetCurrentProcessId()) + L".exe");
        if (!CopyFileW(helper_src.c_str(), helper_tmp.c_str(), FALSE)) return false;

        std::wstring cmd = L"\"" + helper_tmp.wstring() + L"\" " + args;
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(helper_tmp.c_str(), &cmd[0], nullptr, nullptr, FALSE,
                            CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, temp_dir, &si, &pi))
        {
            DeleteFileW(helper_tmp.c_str());
            return false;
        }
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return true;
    }

    // Re-verifies staged patch payload against signed manifest and hands off to mochi_updater.exe.
    bool apply_windows_staged_patch(const boost::json::object& doc,
                                    const SLUpdateApply::Manifest& m,
                                    const std::string& running_build,
                                    const std::string& dir_state,
                                    const fs::path& install_dir,
                                    const std::wstring& exe_path)
    {
        auto str = [&](const char* k) {
            const boost::json::value* v = doc.if_contains(k);
            return v && v->is_string() ? std::string(v->as_string()) : std::string();
        };
        auto pt_it = m.patches.find("windows_x64");
        if (pt_it == m.patches.end()) return false;
        const SLUpdateApply::PatchTarget& pt = pt_it->second;

        const std::string files_index = str("files_index");
        const std::string payload_str = str("payload_dir");
        if (files_index.empty() || payload_str.empty()) return false;

        unsigned long long idx_sz = 0;
        const std::string idx_sha = SLUpdateVerify::sha256File(files_index, &idx_sz);
        if (idx_sz != pt.files_size || !SLUpdateVerify::sameDigest(idx_sha, pt.files_sha256)) return false;

        std::vector<SLUpdatePatch::FileEntry> files;
        std::string parse_err;
        if (!SLUpdatePatch::parseFilesIndexGz(files_index, files, parse_err)) return false;

        const fs::path payload_dir(payload_str);
        std::map<std::string, SLUpdatePatch::FileEntry> by_path;
        for (const SLUpdatePatch::FileEntry& fe : files) by_path[fe.path] = fe;

        // Verify every staged replacement file matches the signed manifest SHA-256 and size.
        std::vector<std::string> replace_list;
        std::error_code ec;
        for (const auto& entry : fs::recursive_directory_iterator(payload_dir, ec))
        {
            if (ec) return false;
            if (!entry.is_regular_file(ec)) continue;
            fs::path rel_p = fs::relative(entry.path(), payload_dir, ec);
            if (ec) return false;
            std::string rel = rel_p.generic_string();
            auto it = by_path.find(rel);
            if (it == by_path.end()) return false; // stray unsigned file in staging
            unsigned long long sz = 0;
            const std::string h = SLUpdateVerify::sha256File(entry.path().string(), &sz);
            if (sz != it->second.raw_size || !SLUpdateVerify::sameDigest(h, it->second.sha256)) return false;
            replace_list.push_back(rel);
        }
        if (replace_list.empty()) return false;

        // Compute obsolete files only from previously tracked manifest files (never user files).
        std::vector<std::string> delete_list;
        const fs::path tracked_file = install_dir / ".mochi_files.txt";
        if (fs::is_regular_file(tracked_file, ec))
        {
            std::ifstream tf(tracked_file, std::ios::binary);
            std::string line;
            while (std::getline(tf, line))
            {
                line = trim_nl(line);
                if (!line.empty() && SLUpdatePatch::isSafeRelPath(line) && by_path.find(line) == by_path.end())
                {
                    delete_list.push_back(line);
                }
            }
        }

        // Write updated .mochi_files.txt into payload_dir so future updates can prune removed files.
        {
            std::string tracked_out;
            for (const SLUpdatePatch::FileEntry& fe : files)
            {
                tracked_out += fe.path + "\n";
            }
            const fs::path staged_tracked = payload_dir / ".mochi_files.txt";
            if (write_text_atomic(staged_tracked.string(), tracked_out))
            {
                replace_list.push_back(".mochi_files.txt");
            }
        }

        // Build updated NSIS uninstall_list.nsh.txt if this is an NSIS install.
        std::string new_uninst_path;
        if (fs::is_regular_file(install_dir / "uninstall_list.nsh.txt", ec))
        {
            std::set<std::string> top_dirs;
            std::set<std::string> top_files;
            for (const SLUpdatePatch::FileEntry& fe : files)
            {
                const size_t slash = fe.path.find('/');
                if (slash == std::string::npos) top_files.insert(fe.path);
                else top_dirs.insert(fe.path.substr(0, slash));
            }
            top_files.insert(".mochi_files.txt");
            std::string uninst_text;
            for (const std::string& d : top_dirs)  uninst_text += "D " + d + "\r\n";
            for (const std::string& f : top_files) uninst_text += "F " + f + "\r\n";
            new_uninst_path = (payload_dir.parent_path() / "uninstall_list.new.txt").string();
            write_text_atomic(new_uninst_path, uninst_text);
        }

        const fs::path plan_path = payload_dir.parent_path() / "apply-plan.txt";
        std::string plan_text = "MOCHI_PLAN_V1\n";
        plan_text += "BUILD=" + m.build + "\n";
        plan_text += "OLD_BUILD=" + running_build + "\n";
        plan_text += "DISPLAY_VERSION=" + m.version + "\n";
        plan_text += "INSTALL_DIR=" + install_dir.string() + "\n";
        plan_text += "STATE_DIR=" + dir_state + "\n";
        plan_text += "STAGED_DIR=" + payload_dir.string() + "\n";
        plan_text += "RELAUNCH=" + ll_convert_wide_to_string(exe_path) + "\n";
        plan_text += "UNINSTALL_LIST=" + new_uninst_path + "\n";
        for (const std::string& r : replace_list) plan_text += "R " + r + "\n";
        for (const std::string& d : delete_list)  plan_text += "D " + d + "\n";

        if (!write_text_atomic(plan_path.string(), plan_text)) return false;

        fs::path helper_src = payload_dir / "mochi_updater.exe";
        if (!fs::is_regular_file(helper_src, ec))
        {
            helper_src = install_dir / "mochi_updater.exe";
        }
        const std::wstring args = L"--apply \"" + plan_path.wstring() + L"\" --wait-pid "
                                + std::to_wstring(GetCurrentProcessId());
        return launch_win_helper(helper_src, args);
    }
#endif
}

namespace SLUpdater
{
    const char* artifactKey()
    {
        return SLUpdateChecker::installArtifactKey();
    }

    const char* patchPlatformKey()
    {
#if LL_WINDOWS
        if (!SLUpdateChecker::isPatchableWindowsInstall()) return nullptr;
        const fs::path helper = fs::path(install_root()) / "mochi_updater.exe";
        std::error_code ec;
        return fs::is_regular_file(helper, ec) ? "windows_x64" : nullptr;
#elif LL_LINUX
        return (artifactKey() != nullptr) ? "linux_x86_64" : nullptr;
#else
        return nullptr;
#endif
    }

    bool supported()
    {
        if (!SLUpdateVerify::keyConfigured()) return false;
#if LL_LINUX
        if (!artifactKey()) return false;
        const std::string root = install_root();
        const std::string parent = root + "/..";
        return access(root.c_str(), W_OK | X_OK) == 0 && access(parent.c_str(), W_OK | X_OK) == 0
            && !LLFile::isfile(root + "/.packaged-by");
#elif LL_WINDOWS
        if (!SLUpdateChecker::isPatchableWindowsInstall()) return false;
        if (!patchPlatformKey() && !artifactKey()) return false;
        return dir_writable(install_root());
#else
        return false;
#endif
    }

    bool canHandleManifest(const std::string& manifest_text, const std::string& signature,
                           const std::string& feed_build, const std::string& current_build,
                           const std::string& lane)
    {
        Job job;
        return prepare_job(manifest_text, signature, feed_build, current_build, lane, "", "", job);
    }

    bool startManualUpdate(const std::string& manifest_text, const std::string& signature,
                           const std::string& feed_build, const std::string& current_build,
                           const std::string& lane, const std::string& notes_url,
                           const std::string& changelog)
    {
        Job job;
        if (!prepare_job(manifest_text, signature, feed_build, current_build, lane, notes_url, changelog, job))
        {
            return false;
        }
        job.manual_trigger = true;
        if (sStagedBuild == job.manifest.build)
        {
            notify_staged(job, "verified update");
            return true;
        }
        if (sActive)
        {
            return sActiveBuild == job.manifest.build;
        }
        // Check if already staged by an earlier session.
        std::string pointer;
        if (read_text(join_path(state_dir(), "pending-update"), pointer, 4096))
        {
            std::string rec;
            boost::system::error_code ec;
            if (read_text(trim_nl(pointer), rec))
            {
                const boost::json::value doc = boost::json::parse(rec, ec);
                if (!ec && doc.is_object())
                {
                    const boost::json::value* mt = doc.as_object().if_contains("manifest");
                    if (mt && mt->is_string() && std::string(mt->as_string()) == manifest_text)
                    {
                        sStagedBuild = job.manifest.build;
                        notify_staged(job, "verified update");
                        return true;
                    }
                }
            }
        }

        sActive = true;
        sActiveBuild = job.manifest.build;
        if (LLStartUp::getStartupState() >= STATE_STARTED)
        {
            LLSD args;
            args["VERSION"] = job.version_label;
            LLNotificationsUtil::add("UpdateDownloading", args);
        }
        LLCoros::instance().launch("SLUpdater::download", [job]() { download_coro(job); });
        return true;
    }

    bool onFeedUpdate(const std::string& manifest_text, const std::string& signature,
                      const std::string& feed_build, const std::string& current_build,
                      const std::string& lane, const std::string& notes_url,
                      const std::string& changelog)
    {
        if (!gSavedSettings.getBOOL("UpdateAutoInstall")) return false;
        Job job;
        if (!prepare_job(manifest_text, signature, feed_build, current_build, lane, notes_url, changelog, job))
        {
            return false;
        }
        job.manual_trigger = false;
        if (sStagedBuild == job.manifest.build) return true;
        if (sActive) return sActiveBuild == job.manifest.build;
        std::string pointer;
        if (read_text(join_path(state_dir(), "pending-update"), pointer, 4096))
        {
            std::string rec;
            boost::system::error_code ec;
            if (read_text(trim_nl(pointer), rec))
            {
                const boost::json::value doc = boost::json::parse(rec, ec);
                if (!ec && doc.is_object())
                {
                    const boost::json::value* mt = doc.as_object().if_contains("manifest");
                    if (mt && mt->is_string() && std::string(mt->as_string()) == manifest_text) return true;
                }
            }
        }
        sActive = true;
        sActiveBuild = job.manifest.build;
        LLCoros::instance().launch("SLUpdater::download", [job]() { download_coro(job); });
        return true;
    }

    void deferPending(unsigned int hours)
    {
        cancel_pending();
        SLUpdateChecker::deferUpdates(hours);
    }

    void confirmStartup()
    {
        static bool hooked = false;
        if (!hooked)
        {
            hooked = true;
            if (LLControlVariable* control = gSavedSettings.getControl("UpdateAutoInstall"))
            {
                control->getSignal()->connect([](LLControlVariable*, const LLSD& value, const LLSD&)
                {
                    if (!value.asBoolean()) cancel_pending();
                });
            }
        }
        const std::string dir = state_dir();
        if (dir.empty()) return;
        const std::string marker = join_path(dir, "update-unconfirmed");
        if (LLFile::isfile(marker))
        {
            LL_INFOS("SLUpdater") << "Updated viewer reached the login screen; confirming the update" << LL_ENDL;
            LLFile::remove(marker);
#if LL_WINDOWS
            std::error_code ec;
            fs::remove_all(fs::path(install_root()) / ".mochi_rollback", ec);
            // Prune leftover temp copies of mochi_updater_<pid>.exe from prior updates.
            wchar_t temp_dir[MAX_PATH * 2] = {};
            if (GetTempPathW((DWORD)(sizeof(temp_dir) / sizeof(temp_dir[0])), temp_dir) > 0)
            {
                for (const auto& entry : fs::directory_iterator(fs::path(temp_dir), ec))
                {
                    if (ec) break;
                    const std::wstring fn = entry.path().filename().wstring();
                    if (fn.rfind(L"mochi_updater_", 0) == 0 && fn.size() > 4
                        && fn.compare(fn.size() - 4, 4, L".exe") == 0)
                    {
                        std::error_code rm_ec;
                        fs::remove(entry.path(), rm_ec);
                    }
                }
            }
#endif
        }
    }

    bool applyPendingAtStartup()
    {
#if LL_WINDOWS
        const std::string dir = state_dir();
        if (dir.empty()) return false;

        wchar_t exe_buf[MAX_PATH * 2] = {};
        if (GetModuleFileNameW(nullptr, exe_buf, (DWORD)(sizeof(exe_buf) / sizeof(exe_buf[0]))) == 0)
        {
            return false;
        }
        const std::wstring exe_w(exe_buf);
        const fs::path install_dir = fs::path(exe_w).parent_path();

        // 1. Automatic rollback if a previous patched update died before reaching the login screen.
        const std::string marker = join_path(dir, "update-unconfirmed");
        const fs::path rb_plan = install_dir / L".mochi_rollback" / L"rollback-plan.txt";
        std::error_code ec;
        if (LLFile::isfile(marker) && fs::is_regular_file(rb_plan, ec))
        {
            const fs::path helper_src = install_dir / L"mochi_updater.exe";
            const std::wstring args = L"--rollback \"" + install_dir.wstring() + L"\" \""
                                    + ll_convert_string_to_wide(dir) + L"\" --wait-pid "
                                    + std::to_wstring(GetCurrentProcessId())
                                    + L" --relaunch \"" + exe_w + L"\"";
            if (launch_win_helper(helper_src, args))
            {
                return true;
            }
            LLFile::remove(marker);
            return false;
        }

        // 2. Check for a pending staged update.
        const std::string pending_file = join_path(dir, "pending-update");
        std::string pointer;
        if (!read_text(pending_file, pointer, 4096)) return false;
        auto drop = [&]() { LLFile::remove(pending_file); };

        std::string rec;
        boost::system::error_code jec;
        if (!read_text(trim_nl(pointer), rec)) { drop(); return false; }
        const boost::json::value doc = boost::json::parse(rec, jec);
        if (jec || !doc.is_object()) { drop(); return false; }

        auto str = [&](const char* k) {
            const boost::json::value* v = doc.as_object().if_contains(k);
            return v && v->is_string() ? std::string(v->as_string()) : std::string();
        };

        SLUpdateApply::Manifest m;
        std::string error;
        if (!SLUpdateApply::parseManifest(str("manifest"), str("signature"), m, error)) { drop(); return false; }

        const LLVersionInfo& info = LLVersionInfo::instance();
        const std::string running = llformat("%d.%d.%d.%d", info.getMajor(), info.getMinor(), info.getPatch(), (S32)info.getBuild());
        if (SLUpdateApply::compareBuild(m.build, running) != 1 || is_bad_build(m.build))
        {
            drop();
            return false;
        }

        if (str("mode") == "patch")
        {
            if (apply_windows_staged_patch(doc.as_object(), m, running, dir, install_dir, exe_w))
            {
                return true;
            }
            drop();
            return false;
        }

        // Legacy full NSIS installer fallback.
        auto art = m.artifacts.find("windows_setup");
        const std::string file = str("file");
        if (art == m.artifacts.end() || str("artifact") != "windows_setup" || file.empty())
        {
            drop();
            return false;
        }
        unsigned long long size = 0;
        const std::string digest = SLUpdateVerify::sha256File(file, &size);
        if (size != art->second.size || !SLUpdateVerify::sameDigest(digest, art->second.sha256)) { drop(); return false; }

        std::string previous;
        if (read_text(marker, previous, 256) && trim_nl(previous).rfind(m.build, 0) == 0)
        {
            write_text_atomic(join_path(dir, "bad-build"), m.build + "\n");
            LLFile::remove(marker);
            drop();
            return false;
        }
        write_text_atomic(marker, m.build + "\n" + running + "\n");
        drop();

        const std::wstring wfile = ll_convert_string_to_wide(file);
        std::wstring cmd = L"cmd.exe /d /s /c \"ping -n 4 127.0.0.1 >nul & \"" + wfile + L"\" /S & \"" + exe_w + L"\"\"";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr,
                            nullptr, &si, &pi))
        {
            LLFile::remove(marker);
            return false;
        }
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return true;
#else
        return false;
#endif
    }

    bool applyPendingOnExit()
    {
#if LL_WINDOWS
        if (!sApplyOnExitRequested) return false;
        sApplyOnExitRequested = false;
        return applyPendingAtStartup();
#else
        return false;
#endif
    }
}
