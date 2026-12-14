/**
 * @file sldlssmanager.cpp
 * @brief License-clean DLSS runtime manager and pre-init atomic staging swapper.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Mochi Viewer Source Code
 * Copyright (C) 2026, Mochi Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "sldlssmanager.h"

#include "slupdateverify.h"
#include "vkgfx/llvkneuralrecon.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>

#include <boost/json.hpp>

#include "llapp.h"
#include "llcorehttputil.h"
#include "llcoros.h"
#include "lldir.h"
#include "lleventcoro.h"
#include "llfile.h"
#include "llformat.h"
#include "llviewercontrol.h"

#if LL_WINDOWS
#   include "llwin32headers.h"
#   include <shellapi.h>
#   include <softpub.h>
#   include <wincrypt.h>
#   include <wintrust.h>
#   include <winver.h>
#else
#   include <spawn.h>
#   include <sys/stat.h>
#   include <unistd.h>
    extern char** environ;
#endif

namespace SLDlssManager
{
namespace
{
    namespace fs = std::filesystem;

    constexpr uint64_t kChunkBytes    = 2u * 1024u * 1024u;
    constexpr uint64_t kMaxFileBytes  = 256u * 1024u * 1024u;
    constexpr int      kMaxChunkRetry = 4;

    std::atomic<bool> sBusy{false};
    std::atomic<bool> sCancel{false};
    std::string       sLastApplyNote;

#if LL_WINDOWS
    std::wstring utf8ToWide(const std::string& s)
    {
        if (s.empty()) return {};
        const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
        if (n <= 0) return {};
        std::wstring out((size_t)n, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], n);
        return out;
    }

    std::string wideToUtf8(const std::wstring& w)
    {
        if (w.empty()) return {};
        const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        if (n <= 0) return {};
        std::string out((size_t)n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &out[0], n, nullptr, nullptr);
        return out;
    }

    std::string toLowerAscii(std::string s)
    {
        for (char& c : s) c = (char)std::tolower((unsigned char)c);
        return s;
    }
#endif

    fs::path utf8Path(const std::string& p)
    {
#if LL_WINDOWS
        return fs::path(utf8ToWide(p));
#else
        return fs::path(p);
#endif
    }

    std::string pathToUtf8(const fs::path& p)
    {
#if LL_WINDOWS
        return wideToUtf8(p.wstring());
#else
        return p.string();
#endif
    }

    bool hasPrefix(const std::string& s, const std::string& prefix)
    {
        return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
    }

    bool writeTextAtomic(const fs::path& target, const std::string& content)
    {
        const fs::path tmp = target.parent_path() / (target.filename().string() + ".tmp");
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out.write(content.data(), (std::streamsize)content.size());
            if (!out.flush()) return false;
        }
        return LLFile::replace(pathToUtf8(tmp), pathToUtf8(target)) == 0;
    }

    bool readSmallText(const fs::path& target, std::string& out, size_t limit = 64 * 1024)
    {
        std::ifstream in(target, std::ios::binary);
        if (!in) return false;
        out.clear();
        const size_t max_read = (limit < ~size_t(0)) ? (limit + 1) : limit;
        char buf[4096];
        while (in)
        {
            const size_t rem = max_read - out.size();
            const size_t want = rem < sizeof(buf) ? rem : sizeof(buf);
            in.read(buf, (std::streamsize)want);
            const std::streamsize got = in.gcount();
            if (got <= 0) break;
            out.append(buf, (size_t)got);
            if (out.size() > limit) return false;
        }
        return !in.bad() && (in.eof() || !in.fail());
    }

    bool copyFileAtomic(const fs::path& src, const fs::path& dst)
    {
        std::error_code ec;
        fs::create_directories(dst.parent_path(), ec);
        if (ec) return false;
        const fs::path tmp = dst.parent_path() / (dst.filename().string() + ".tmp");
        fs::copy_file(src, tmp, fs::copy_options::overwrite_existing, ec);
        if (ec)
        {
            fs::remove(tmp, ec);
            return false;
        }
        if (LLFile::replace(pathToUtf8(tmp), pathToUtf8(dst)) != 0)
        {
            fs::remove(tmp, ec);
            return false;
        }
        return true;
    }

    bool componentMatchesSlot(Component c, const std::string& filename)
    {
        return classifyFilename(filename) == c;
    }

#if LL_WINDOWS
    // Reads PE version string and detects debug/development watermark builds.
    bool inspectPeVersion(const std::string& file_path, std::string& version_out, bool& dev_build_out)
    {
        version_out.clear();
        dev_build_out = false;
        const std::wstring wpath = utf8ToWide(file_path);
        if (wpath.empty()) return false;

        DWORD dummy = 0;
        const DWORD sz = GetFileVersionInfoSizeW(wpath.c_str(), &dummy);
        if (sz == 0 || sz > 4u * 1024u * 1024u) return false;

        std::vector<uint8_t> buf(sz);
        if (!GetFileVersionInfoW(wpath.c_str(), 0, sz, buf.data())) return false;

        VS_FIXEDFILEINFO* fi = nullptr;
        UINT fi_len = 0;
        if (VerQueryValueW(buf.data(), L"\\", reinterpret_cast<LPVOID*>(&fi), &fi_len) && fi && fi_len >= sizeof(VS_FIXEDFILEINFO))
        {
            version_out = llformat("%u.%u.%u.%u",
                (unsigned)HIWORD(fi->dwFileVersionMS),
                (unsigned)LOWORD(fi->dwFileVersionMS),
                (unsigned)HIWORD(fi->dwFileVersionLS),
                (unsigned)LOWORD(fi->dwFileVersionLS));
            if ((fi->dwFileFlags & fi->dwFileFlagsMask & VS_FF_DEBUG) != 0)
            {
                dev_build_out = true;
            }
        }

        // Also check StringFileInfo fields for development/watermark descriptors.
        struct LangCodePage { WORD lang; WORD cp; };
        LangCodePage* trans = nullptr;
        UINT trans_len = 0;
        if (VerQueryValueW(buf.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<LPVOID*>(&trans), &trans_len)
            && trans && trans_len >= sizeof(LangCodePage))
        {
            const wchar_t* keys[] = { L"FileDescription", L"ProductName", L"InternalName", L"Comments" };
            for (const wchar_t* k : keys)
            {
                wchar_t sub[128];
                std::swprintf(sub, 128, L"\\StringFileInfo\\%04x%04x\\%ls", trans[0].lang, trans[0].cp, k);
                wchar_t* val = nullptr;
                UINT vlen = 0;
                if (VerQueryValueW(buf.data(), sub, reinterpret_cast<LPVOID*>(&val), &vlen) && val && vlen > 0)
                {
                    const std::string lower = toLowerAscii(wideToUtf8(std::wstring(val)));
                    if (lower.find("development") != std::string::npos
                        || lower.find("watermark") != std::string::npos
                        || lower.find("debug") != std::string::npos)
                    {
                        dev_build_out = true;
                    }
                }
            }
        }
        return !version_out.empty();
    }

    // Verifies Authenticode signature via WinVerifyTrust and checks that the leaf signer is NVIDIA Corporation.
    bool verifyNvidiaSignature(const std::string& file_path, std::string& detail_out)
    {
        detail_out.clear();
        const std::wstring wpath = utf8ToWide(file_path);
        if (wpath.empty())
        {
            detail_out = "invalid path";
            return false;
        }

        WINTRUST_FILE_INFO file_info{};
        file_info.cbStruct = sizeof(file_info);
        file_info.pcwszFilePath = wpath.c_str();

        WINTRUST_DATA trust_data{};
        trust_data.cbStruct = sizeof(trust_data);
        trust_data.dwUIChoice = WTD_UI_NONE;
        trust_data.fdwRevocationChecks = WTD_REVOKE_NONE;
        trust_data.dwUnionChoice = WTD_CHOICE_FILE;
        trust_data.pFile = &file_info;
        trust_data.dwStateAction = WTD_STATEACTION_VERIFY;
        trust_data.dwProvFlags = WTD_SAFER_FLAG | WTD_CACHE_ONLY_URL_RETRIEVAL;

        GUID action_id = WINTRUST_ACTION_GENERIC_VERIFY_V2;
        const LONG status = WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action_id, &trust_data);

        bool ok = false;
        if (status == ERROR_SUCCESS)
        {
            CRYPT_PROVIDER_DATA* prov_data = WTHelperProvDataFromStateData(trust_data.hWVTStateData);
            CRYPT_PROVIDER_SGNR* signer = prov_data ? WTHelperGetProvSignerFromChain(prov_data, 0, FALSE, 0) : nullptr;
            CRYPT_PROVIDER_CERT* cert = signer ? WTHelperGetProvCertFromChain(signer, 0) : nullptr;
            if (cert && cert->pCert)
            {
                wchar_t subject[256]{};
                if (CertGetNameStringW(cert->pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, subject, 256) > 1)
                {
                    const std::string signer_name = wideToUtf8(subject);
                    detail_out = signer_name;
                    if (toLowerAscii(signer_name).find("nvidia corporation") != std::string::npos)
                    {
                        ok = true;
                    }
                    else
                    {
                        detail_out = "unexpected signer: " + signer_name;
                    }
                }
                else
                {
                    detail_out = "signer name unavailable";
                }
            }
            else
            {
                detail_out = "certificate chain missing";
            }
        }
        else
        {
            detail_out = llformat("WinVerifyTrust failed (0x%08lx)", (unsigned long)status);
        }

        trust_data.dwStateAction = WTD_STATEACTION_CLOSE;
        WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action_id, &trust_data);
        return ok;
    }
#else
    bool verifyElfHeader(const std::string& file_path, std::string& detail_out)
    {
        std::ifstream in(file_path, std::ios::binary);
        if (!in)
        {
            detail_out = "unreadable file";
            return false;
        }
        unsigned char magic[4]{};
        in.read(reinterpret_cast<char*>(magic), 4);
        if (in.gcount() != 4 || magic[0] != 0x7f || magic[1] != 'E' || magic[2] != 'L' || magic[3] != 'F')
        {
            detail_out = "not an ELF binary";
            return false;
        }
        detail_out = "ELF binary";
        return true;
    }
#endif

    // Verifies a staged or imported file before accepting it.
    // `allow_unsigned_shim` is true for user-built slipstream_ngx binaries.
    bool verifyCandidateFile(const fs::path& file_path, const std::string& filename,
                             bool allow_unsigned_shim, std::string& reason_out)
    {
        reason_out.clear();
        const Component comp = classifyFilename(filename);
        if (comp == Component::Unknown)
        {
            reason_out = "unsupported filename: " + filename;
            return false;
        }

        std::error_code ec;
        const uintmax_t fsize = fs::file_size(file_path, ec);
        if (ec || fsize < 4096 || fsize > kMaxFileBytes)
        {
            reason_out = "invalid file size for " + filename;
            return false;
        }

        const std::string utf8 = pathToUtf8(file_path);
#if LL_WINDOWS
        if (comp == Component::Shim)
        {
            // Confirm MZ header on user-built shim.
            std::ifstream in(file_path, std::ios::binary);
            char mz[2]{};
            if (!in || !in.read(mz, 2) || mz[0] != 'M' || mz[1] != 'Z')
            {
                reason_out = filename + " is not a valid Windows DLL";
                return false;
            }
            return allow_unsigned_shim;
        }
        std::string sig_detail;
        if (!verifyNvidiaSignature(utf8, sig_detail))
        {
            reason_out = filename + ": NVIDIA signature check failed (" + sig_detail + ")";
            return false;
        }
        std::string ver;
        bool is_dev = false;
        inspectPeVersion(utf8, ver, is_dev);
        if (is_dev)
        {
            reason_out = filename + ": refused development/watermark build";
            return false;
        }
        return true;
#else
        (void)allow_unsigned_shim;
        std::string detail;
        if (!verifyElfHeader(utf8, detail))
        {
            reason_out = filename + ": " + detail;
            return false;
        }
        return true;
#endif
    }

    LibraryState inspectLibraryFile(const fs::path& file_path, const std::string& filename)
    {
        LibraryState st;
        st.present = true;
        st.filename = filename;
        const std::string utf8 = pathToUtf8(file_path);
#if LL_WINDOWS
        inspectPeVersion(utf8, st.version, st.isDevBuild);
        st.signatureValid = verifyNvidiaSignature(utf8, st.signatureDetail);
#else
        st.version = extractSoVersion(filename);
        st.signatureValid = verifyElfHeader(utf8, st.signatureDetail);
#endif
        return st;
    }

    std::string formatHttpFailure(const char* prefix, int code, const std::string& detail)
    {
        if (code == 403)
        {
            return llformat("%s (HTTP 403: rate limit or access denied).", prefix);
        }
        if (code > 0)
        {
            return llformat("%s (HTTP %d).", prefix, code);
        }
        if (!detail.empty())
        {
            return llformat("%s (%s).", prefix, detail.c_str());
        }
        return llformat("%s (network error).", prefix);
    }

    // HTTP GET small JSON body.
    bool httpGetJson(const std::string& url, std::string& body_out, int& status_out, std::string& error_out)
    {
        body_out.clear();
        error_out.clear();
        status_out = 0;
        LLCore::HttpRequest::policy_t policy(LLCore::HttpRequest::DEFAULT_POLICY_ID);
        LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t adapter(new LLCoreHttpUtil::HttpCoroutineAdapter("DlssCatalog", policy));
        LLCore::HttpRequest::ptr_t request(new LLCore::HttpRequest);
        LLCore::HttpOptions::ptr_t options(new LLCore::HttpOptions);
        options->setTimeout(30);
        options->setRetries(1);
        options->setFollowRedirects(true);
        options->setSSLVerifyPeer(true);
        options->setSSLVerifyHost(true);
        options->setBlockPrivateAddresses(true);
        options->setMaxBodyBytes(2u * 1024u * 1024u);
        LLCore::HttpHeaders::ptr_t headers(new LLCore::HttpHeaders);
        headers->append("User-Agent", "MochiViewer");
        headers->append("Accept", "application/vnd.github+json");
        LLSD result = adapter->getRawAndSuspend(request, url, options, headers);
        const LLSD& http = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS];
        const LLCore::HttpStatus status = LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(http);
        // LLCore carries the HTTP response code in status.getType(); HTTP_RESULTS_STATUS is the
        // low-level transport status (0 on HTTP 2xx success).
        status_out = status.isHttpStatus() ? static_cast<int>(status.getType()) : 0;
        if (status && status_out == 200)
        {
            const LLSD::Binary& raw = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS_RAW].asBinary();
            body_out.assign(raw.begin(), raw.end());
            return true;
        }
        error_out = status.toString();
        LL_WARNS("DLSSManager") << "GitHub JSON GET failed for " << url
                                << " (http=" << status_out
                                << ", status=" << status.toTerseString()
                                << ", detail=" << error_out << ")" << LL_ENDL;
        return false;
    }

    // HTTP ranged GET for bounded memory downloads.
    int httpGetRange(const std::string& url, uint64_t first, uint64_t last, std::string& body_out, std::string& error_out)
    {
        body_out.clear();
        error_out.clear();
        LLCore::HttpRequest::policy_t policy(LLCore::HttpRequest::DEFAULT_POLICY_ID);
        LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t adapter(new LLCoreHttpUtil::HttpCoroutineAdapter("DlssDownload", policy));
        LLCore::HttpRequest::ptr_t request(new LLCore::HttpRequest);
        LLCore::HttpOptions::ptr_t options(new LLCore::HttpOptions);
        options->setTimeout(60);
        options->setRetries(0);
        options->setFollowRedirects(true);
        options->setSSLVerifyPeer(true);
        options->setSSLVerifyHost(true);
        options->setBlockPrivateAddresses(true);
        LLCore::HttpHeaders::ptr_t headers(new LLCore::HttpHeaders);
        headers->append("User-Agent", "MochiViewer");
        headers->append("Range", llformat("bytes=%llu-%llu", (unsigned long long)first, (unsigned long long)last));
        LLSD result = adapter->getRawAndSuspend(request, url, options, headers);
        const LLSD& http = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS];
        const LLCore::HttpStatus status = LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(http);
        const int code = status.isHttpStatus() ? static_cast<int>(status.getType()) : 0;
        if (status && (code == 206 || code == 200))
        {
            const LLSD::Binary& raw = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS_RAW].asBinary();
            body_out.assign(raw.begin(), raw.end());
        }
        else
        {
            error_out = status.toString();
        }
        return code;
    }

    void removeSlotFilesInDir(const fs::path& dir, Component comp)
    {
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) return;
        std::vector<fs::path> to_remove;
        for (const auto& entry : fs::directory_iterator(dir, ec))
        {
            if (entry.is_regular_file(ec) && componentMatchesSlot(comp, entry.path().filename().string()))
            {
                to_remove.push_back(entry.path());
            }
        }
        for (const fs::path& p : to_remove)
        {
            fs::remove(p, ec);
        }
    }

    struct RemoteItem
    {
        std::string filename;
        std::string downloadUrl;
        uint64_t    size = 0;
        Component   comp = Component::Unknown;
    };

    std::vector<std::string> listAllowedFiles(const fs::path& dir)
    {
        std::vector<std::string> names;
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) return names;
        for (const auto& entry : fs::directory_iterator(dir, ec))
        {
            if (!entry.is_regular_file(ec)) continue;
            const std::string fn = entry.path().filename().string();
            if (classifyFilename(fn) != Component::Unknown)
            {
                names.push_back(fn);
            }
        }
        std::sort(names.begin(), names.end());
        return names;
    }

    std::string readPendingTag(const fs::path& pending_dir)
    {
        std::string text;
        if (!readSmallText(pending_dir / "staged.json", text)) return {};
        try
        {
            const boost::json::value v = boost::json::parse(text);
            if (v.is_object())
            {
                const auto& obj = v.as_object();
                if (const auto* t = obj.if_contains("tag"); t && t->is_string())
                {
                    return std::string(t->as_string().c_str());
                }
            }
        }
        catch (...) {}
        return {};
    }

    void writePendingMetadata(const fs::path& pending_dir, const std::string& tag)
    {
        boost::json::object obj;
        obj["tag"] = tag;
        writeTextAtomic(pending_dir / "staged.json", boost::json::serialize(obj));
    }
} // namespace

bool isValidReleaseTag(const std::string& tag)
{
    if (tag.empty() || tag.size() > 64) return false;
    if (tag.find("..") != std::string::npos) return false;
    for (char c : tag)
    {
        const unsigned char u = (unsigned char)c;
        const bool ok = std::isalnum(u) || c == '.' || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

bool isAllowedRawDownloadUrl(const std::string& url)
{
    if (!hasPrefix(url, kNvidiaRawPrefix)) return false;
    if (url.find("..") != std::string::npos) return false;
    return true;
}

Component classifyFilename(const std::string& filename)
{
    if (filename.empty() || filename.find('/') != std::string::npos || filename.find('\\') != std::string::npos)
        return Component::Unknown;

#if LL_WINDOWS
    const std::string low = toLowerAscii(filename);
    if (low == "slipstream_ngx.dll") return Component::Shim;
    if (low == "nvngx_dlss.dll")     return Component::SuperResolution;
    if (low == "nvngx_dlssd.dll")    return Component::RayReconstruction;
    if (low == "nvngx_dlssg.dll")    return Component::FrameGeneration;
    return Component::Unknown;
#else
    if (filename == "libslipstream_ngx.so") return Component::Shim;
    if (hasPrefix(filename, "libnvidia-ngx-dlss.so.") && !extractSoVersion(filename).empty())
        return Component::SuperResolution;
    if (hasPrefix(filename, "libnvidia-ngx-dlssd.so.") && !extractSoVersion(filename).empty())
        return Component::RayReconstruction;
    if (hasPrefix(filename, "libnvidia-ngx-dlssg.so.") && !extractSoVersion(filename).empty())
        return Component::FrameGeneration;
    return Component::Unknown;
#endif
}

std::string extractSoVersion(const std::string& filename)
{
    const size_t pos = filename.find(".so.");
    if (pos == std::string::npos) return {};
    const std::string tail = filename.substr(pos + 4);
    if (tail.empty()) return {};
    for (char c : tail)
    {
        if (!std::isdigit((unsigned char)c) && c != '.') return {};
    }
    return tail;
}

std::string resolveDir(const std::string& configured_path, const std::string& default_dir)
{
    std::string p = configured_path;
    LLStringUtil::trim(p);
    if (!p.empty() && p[0] == '~')
    {
        const char* home = std::getenv("HOME");
        if (home && *home) p = std::string(home) + p.substr(1);
    }
    if (p.empty()) return default_dir;

    const fs::path fp = utf8Path(p);
    std::error_code ec;
    if (fs::is_directory(fp, ec)) return pathToUtf8(fp);

    const std::string fn = fp.filename().string();
    if (classifyFilename(fn) == Component::Shim)
    {
        return pathToUtf8(fp.parent_path());
    }
    return pathToUtf8(fp);
}

std::string activeDir()
{
    const std::string configured = gSavedSettings.getString("RenderVKDlssShimPath");
    const std::string def_dir = gDirUtilp->add(gDirUtilp->getOSUserAppDir(), "dlss");
    return resolveDir(configured, def_dir);
}

int applyPendingAtStartup(const std::string& dlss_dir)
{
    sLastApplyNote.clear();
    if (dlss_dir.empty()) return 0;

    const fs::path root = utf8Path(dlss_dir);
    const fs::path pending = root / "pending";
    const fs::path backup = root / "backup";

    std::error_code ec;
    if (!fs::is_directory(pending, ec)) return 0;

    const std::vector<std::string> staged = listAllowedFiles(pending);
    if (staged.empty())
    {
        fs::remove_all(pending, ec);
        return 0;
    }

    fs::create_directories(root, ec);
    fs::create_directories(backup, ec);

    int applied = 0;
    int rejected = 0;
    std::string applied_list;
    std::string rejected_reason;

    for (const std::string& fn : staged)
    {
        const fs::path src = pending / utf8Path(fn);
        std::string reason;
        if (!verifyCandidateFile(src, fn, /*allow_unsigned_shim=*/true, reason))
        {
            LL_WARNS("DLSSManager") << "Refused staged file " << fn << ": " << reason << LL_ENDL;
            if (rejected_reason.empty()) rejected_reason = reason;
            ++rejected;
            continue;
        }

        const Component comp = classifyFilename(fn);

        // Snapshot existing files occupying the same component slot before mutating directories.
        std::vector<fs::path> existing_slot_files;
        for (const auto& existing : fs::directory_iterator(root, ec))
        {
            if (existing.is_regular_file(ec) && componentMatchesSlot(comp, existing.path().filename().string()))
            {
                existing_slot_files.push_back(existing.path());
            }
        }

        if (!existing_slot_files.empty())
        {
            // Keep backup/ 1-deep per component slot, copying before swap so a failed replace never leaves root/ empty.
            removeSlotFilesInDir(backup, comp);
            for (const fs::path& existing : existing_slot_files)
            {
                copyFileAtomic(existing, backup / existing.filename());
            }
        }

        const fs::path dst = root / utf8Path(fn);
        if (LLFile::replace(pathToUtf8(src), pathToUtf8(dst)) == 0)
        {
            // On Linux, remove older differently-versioned .so files for the same slot only after swap succeeds.
            for (const fs::path& existing : existing_slot_files)
            {
                if (existing.filename().string() != fn)
                {
                    fs::remove(existing, ec);
                }
            }
            ++applied;
            if (!applied_list.empty()) applied_list += ", ";
            applied_list += fn;
        }
        else
        {
            LL_WARNS("DLSSManager") << "Failed to swap staged file " << fn << " into " << dlss_dir << LL_ENDL;
            ++rejected;
        }
    }

    fs::remove_all(pending, ec);

    if (applied > 0)
    {
        sLastApplyNote = llformat("Applied %d staged DLSS file(s): %s", applied, applied_list.c_str());
        if (rejected > 0) sLastApplyNote += llformat(" (%d refused)", rejected);
        LL_INFOS("DLSSManager") << sLastApplyNote << LL_ENDL;
    }
    else if (rejected > 0)
    {
        sLastApplyNote = "Staged DLSS update refused: " + (rejected_reason.empty() ? std::string("verification failed") : rejected_reason);
        LL_WARNS("DLSSManager") << sLastApplyNote << LL_ENDL;
    }
    return applied;
}

std::string lastApplyNote()
{
    return sLastApplyNote;
}

Status inspect()
{
    Status st;
    st.dir = activeDir();
    st.lastApplyNote = sLastApplyNote;

    const LLVKNeuralRecon& nr = LLVKNeuralRecon::instance();
    st.shimLoaded = nr.loaded();
    if (nr.loaded() && !nr.libraryVersion().empty())
    {
        st.shimVersion = nr.libraryVersion();
    }

    const fs::path root = utf8Path(st.dir);
    std::error_code ec;
    if (fs::is_directory(root, ec))
    {
        for (const auto& entry : fs::directory_iterator(root, ec))
        {
            if (!entry.is_regular_file(ec)) continue;
            const std::string fn = entry.path().filename().string();
            const Component comp = classifyFilename(fn);
            if (comp == Component::Shim)
            {
                st.shimPresent = true;
                st.shimFilename = fn;
#if LL_WINDOWS
                if (st.shimVersion.empty())
                {
                    bool dev = false;
                    inspectPeVersion(pathToUtf8(entry.path()), st.shimVersion, dev);
                }
#endif
            }
            else if (comp == Component::SuperResolution)
            {
                st.sr = inspectLibraryFile(entry.path(), fn);
            }
            else if (comp == Component::RayReconstruction)
            {
                st.rr = inspectLibraryFile(entry.path(), fn);
            }
            else if (comp == Component::FrameGeneration)
            {
                st.fg = inspectLibraryFile(entry.path(), fn);
            }
        }
    }

    const fs::path pending = root / "pending";
    st.pendingFiles = listAllowedFiles(pending);
    if (!st.pendingFiles.empty())
    {
        st.pendingTag = readPendingTag(pending);
    }
    st.backupFiles = listAllowedFiles(root / "backup");
    return st;
}

bool isBusy()
{
    return sBusy.load();
}

void cancelActive()
{
    sCancel.store(true);
}

void fetchReleases(ReleasesCallback cb)
{
    if (sBusy.exchange(true))
    {
        if (cb) cb(false, {}, "Another DLSS operation is in progress.");
        return;
    }
    sCancel.store(false);

    LLCoros::instance().launch("SLDlssFetchReleases", [cb = std::move(cb)]()
    {
        std::string body;
        std::string err;
        int code = 0;
        const bool ok = httpGetJson(kNvidiaReleasesApi, body, code, err);
        sBusy.store(false);
        if (LLApp::isExiting()) return;

        if (!ok)
        {
            if (cb) cb(false, {}, formatHttpFailure("GitHub request failed", code, err));
            return;
        }

        std::vector<ReleaseInfo> releases;
        try
        {
            const boost::json::value root = boost::json::parse(body);
            if (!root.is_array())
            {
                if (cb) cb(false, {}, "Unexpected response from GitHub releases API.");
                return;
            }
            for (const auto& item : root.as_array())
            {
                if (!item.is_object()) continue;
                const auto& o = item.as_object();
                if (const auto* draft = o.if_contains("draft"); draft && draft->is_bool() && draft->as_bool()) continue;
                const auto* tag = o.if_contains("tag_name");
                if (!tag || !tag->is_string()) continue;
                ReleaseInfo ri;
                ri.tag = std::string(tag->as_string().c_str());
                if (!isValidReleaseTag(ri.tag)) continue;
                if (const auto* nm = o.if_contains("name"); nm && nm->is_string())
                    ri.name = std::string(nm->as_string().c_str());
                if (const auto* pub = o.if_contains("published_at"); pub && pub->is_string())
                    ri.publishedAt = std::string(pub->as_string().c_str()).substr(0, 10);
                if (const auto* url = o.if_contains("html_url"); url && url->is_string())
                    ri.htmlUrl = std::string(url->as_string().c_str());
                releases.push_back(std::move(ri));
            }
        }
        catch (const std::exception& e)
        {
            if (cb) cb(false, {}, std::string("Failed to parse release list: ") + e.what());
            return;
        }

        if (releases.empty())
        {
            if (cb) cb(false, {}, "No NVIDIA/DLSS releases found.");
            return;
        }
        if (cb) cb(true, releases, llformat("Loaded %zu official NVIDIA/DLSS releases.", releases.size()));
    });
}

void stageRelease(const std::string& tag, StageSelection sel, ProgressCallback progress_cb, DoneCallback done_cb)
{
    if (!isValidReleaseTag(tag))
    {
        if (done_cb) done_cb(false, "Invalid release tag.");
        return;
    }
    if (!sel.wantSr && !sel.wantRr && !sel.wantFg)
    {
        if (done_cb) done_cb(false, "Select at least one DLSS library to download.");
        return;
    }
    if (sBusy.exchange(true))
    {
        if (done_cb) done_cb(false, "Another DLSS operation is in progress.");
        return;
    }
    sCancel.store(false);

    const std::string dlss_dir = activeDir();

    LLCoros::instance().launch("SLDlssStageRelease",
        [tag, sel, dlss_dir, progress_cb = std::move(progress_cb), done_cb = std::move(done_cb)]()
    {
        auto finish = [&](bool ok, const std::string& msg)
        {
            sBusy.store(false);
            if (!LLApp::isExiting() && done_cb) done_cb(ok, msg);
        };

#if LL_WINDOWS
        const char* plat = "Windows_x86_64";
#else
        const char* plat = "Linux_x86_64";
#endif
        const std::string list_url = llformat(
            "https://api.github.com/repos/NVIDIA/DLSS/contents/lib/%s/rel?ref=%s",
            plat, tag.c_str());

        if (progress_cb) progress_cb("Listing " + tag + " runtime files...", 0.0);

        std::string list_body;
        std::string list_err;
        int code = 0;
        if (!httpGetJson(list_url, list_body, code, list_err))
        {
            finish(false, formatHttpFailure(llformat("Failed to list %s/rel", tag.c_str()).c_str(), code, list_err));
            return;
        }

        std::vector<RemoteItem> items;
        uint64_t total_bytes = 0;
        try
        {
            const boost::json::value root = boost::json::parse(list_body);
            if (!root.is_array())
            {
                finish(false, "Unexpected directory response from GitHub.");
                return;
            }
            for (const auto& entry : root.as_array())
            {
                if (!entry.is_object()) continue;
                const auto& o = entry.as_object();
                const auto* nm = o.if_contains("name");
                const auto* dl = o.if_contains("download_url");
                const auto* sz = o.if_contains("size");
                if (!nm || !nm->is_string() || !dl || !dl->is_string() || !sz || !sz->is_int64()) continue;

                const std::string fn(nm->as_string().c_str());
                const std::string url(dl->as_string().c_str());
                const int64_t raw_sz = sz->as_int64();
                if (raw_sz <= 0 || (uint64_t)raw_sz > kMaxFileBytes) continue;

                const Component comp = classifyFilename(fn);
                const bool wanted = (comp == Component::SuperResolution && sel.wantSr)
                                 || (comp == Component::RayReconstruction && sel.wantRr)
                                 || (comp == Component::FrameGeneration && sel.wantFg);
                if (!wanted) continue;
                if (!isAllowedRawDownloadUrl(url))
                {
                    finish(false, "Refused unexpected download host for " + fn);
                    return;
                }

                RemoteItem ri;
                ri.filename = fn;
                ri.downloadUrl = url;
                ri.size = (uint64_t)raw_sz;
                ri.comp = comp;
                total_bytes += ri.size;
                items.push_back(std::move(ri));
            }
        }
        catch (const std::exception& e)
        {
            finish(false, std::string("Failed to parse file list: ") + e.what());
            return;
        }

        if (items.empty())
        {
            finish(false, "None of the selected DLSS libraries exist in release " + tag + ".");
            return;
        }

        const fs::path root_dir = utf8Path(dlss_dir);
        const fs::path pending_dir = root_dir / "pending";
        const fs::path dl_dir = pending_dir / ".download";
        std::error_code ec;
        fs::create_directories(dl_dir, ec);
        if (ec)
        {
            finish(false, "Could not create staging directory in " + dlss_dir);
            return;
        }

        uint64_t done_bytes = 0;
        std::vector<std::pair<fs::path, std::string>> downloaded;

        for (const RemoteItem& ri : items)
        {
            if (sCancel.load() || LLApp::isExiting())
            {
                fs::remove_all(dl_dir, ec);
                finish(false, "Download cancelled.");
                return;
            }

            const fs::path part_path = dl_dir / (ri.filename + ".part");
            fs::remove(part_path, ec);

            uint64_t have = 0;
            int failures = 0;
            std::ofstream out(part_path, std::ios::binary | std::ios::trunc);
            if (!out)
            {
                fs::remove_all(dl_dir, ec);
                finish(false, "Cannot write temporary file for " + ri.filename);
                return;
            }

            while (have < ri.size && !sCancel.load() && !LLApp::isExiting())
            {
                const uint64_t chunk_end = std::min<uint64_t>(have + kChunkBytes, ri.size) - 1;
                std::string chunk;
                std::string range_err;
                const int rcode = httpGetRange(ri.downloadUrl, have, chunk_end, chunk, range_err);
                if (sCancel.load() || LLApp::isExiting()) break;

                if (rcode == 200 && have == 0 && chunk.size() == ri.size)
                {
                    out.write(chunk.data(), (std::streamsize)chunk.size());
                    if (!out)
                    {
                        out.close();
                        fs::remove_all(dl_dir, ec);
                        finish(false, "Disk write error for " + ri.filename);
                        return;
                    }
                    have = ri.size;
                    done_bytes += chunk.size();
                    if (progress_cb && total_bytes > 0)
                    {
                        progress_cb(llformat("Downloading %s (%.1f / %.1f MB)",
                                             ri.filename.c_str(),
                                             (double)done_bytes / (1024.0 * 1024.0),
                                             (double)total_bytes / (1024.0 * 1024.0)),
                                    (double)done_bytes / (double)total_bytes);
                    }
                    break;
                }

                const uint64_t expected = chunk_end - have + 1;
                if (rcode != 206 || chunk.size() != expected)
                {
                    if (++failures >= kMaxChunkRetry)
                    {
                        out.close();
                        fs::remove_all(dl_dir, ec);
                        finish(false, formatHttpFailure(llformat("Download failed for %s", ri.filename.c_str()).c_str(), rcode, range_err));
                        return;
                    }
                    llcoro::suspendUntilTimeout(1.5f * failures);
                    continue;
                }

                failures = 0;
                out.write(chunk.data(), (std::streamsize)chunk.size());
                if (!out)
                {
                    out.close();
                    fs::remove_all(dl_dir, ec);
                    finish(false, "Disk write error for " + ri.filename);
                    return;
                }
                have += chunk.size();
                done_bytes += chunk.size();
                if (progress_cb && total_bytes > 0)
                {
                    progress_cb(llformat("Downloading %s (%.1f / %.1f MB)",
                                         ri.filename.c_str(),
                                         (double)done_bytes / (1024.0 * 1024.0),
                                         (double)total_bytes / (1024.0 * 1024.0)),
                                (double)done_bytes / (double)total_bytes);
                }
            }

            out.flush();
            out.close();

            if (sCancel.load() || LLApp::isExiting())
            {
                fs::remove_all(dl_dir, ec);
                finish(false, "Download cancelled.");
                return;
            }
            if (have != ri.size)
            {
                fs::remove_all(dl_dir, ec);
                finish(false, "Incomplete download for " + ri.filename);
                return;
            }
            downloaded.emplace_back(part_path, ri.filename);
        }

        // Verify signatures & hashes off the main thread so the UI never hitches.
        if (progress_cb) progress_cb("Verifying signatures...", 0.98);
        std::atomic<bool> verify_done{false};
        bool verify_ok = true;
        std::string verify_err;
        std::thread worker([&]()
        {
            for (const auto& pair : downloaded)
            {
                std::string reason;
                if (!verifyCandidateFile(pair.first, pair.second, /*allow_unsigned_shim=*/false, reason))
                {
                    verify_ok = false;
                    verify_err = reason;
                    break;
                }
                unsigned long long bytes = 0;
                const std::string sha = SLUpdateVerify::sha256File(pathToUtf8(pair.first), &bytes);
                if (sha.empty())
                {
                    verify_ok = false;
                    verify_err = "SHA-256 read failed for " + pair.second;
                    break;
                }
                LL_INFOS("DLSSManager") << "Verified " << pair.second << " (" << bytes << " B, sha256 " << sha.substr(0, 16) << "...)" << LL_ENDL;
            }
            verify_done.store(true);
        });
        while (!verify_done.load() && !LLApp::isExiting())
        {
            llcoro::suspendUntilTimeout(0.05f);
        }
        worker.join();

        if (!verify_ok)
        {
            fs::remove_all(dl_dir, ec);
            finish(false, verify_err);
            return;
        }

        // Replace any older pending files occupying the same slots, then move verified files into pending/.
        std::string staged_names;
        for (const auto& pair : downloaded)
        {
            const Component comp = classifyFilename(pair.second);
            removeSlotFilesInDir(pending_dir, comp);
            const fs::path dst = pending_dir / utf8Path(pair.second);
            if (LLFile::replace(pathToUtf8(pair.first), pathToUtf8(dst)) != 0)
            {
                fs::remove_all(dl_dir, ec);
                finish(false, "Failed to move verified file into staging folder: " + pair.second);
                return;
            }
            if (!staged_names.empty()) staged_names += ", ";
            staged_names += pair.second;
        }

        fs::remove_all(dl_dir, ec);
        writePendingMetadata(pending_dir, tag);
        if (progress_cb) progress_cb("Staged " + tag, 1.0);
        finish(true, llformat("Staged %s (%s). Restart Mochi Viewer to apply.", tag.c_str(), staged_names.c_str()));
    });
}

void stageLocalPaths(const std::vector<std::string>& paths, DoneCallback done_cb)
{
    if (paths.empty())
    {
        if (done_cb) done_cb(false, "No files selected.");
        return;
    }
    if (sBusy.exchange(true))
    {
        if (done_cb) done_cb(false, "Another DLSS operation is in progress.");
        return;
    }

    const std::string dlss_dir = activeDir();

    LLCoros::instance().launch("SLDlssStageLocal", [paths, dlss_dir, done_cb = std::move(done_cb)]()
    {
        std::atomic<bool> done{false};
        bool ok = false;
        std::string msg;

        std::thread worker([&]()
        {
            std::vector<fs::path> candidates;
            std::error_code ec;
            for (const std::string& raw : paths)
            {
                const fs::path p = utf8Path(raw);
                if (fs::is_directory(p, ec))
                {
                    for (const auto& entry : fs::directory_iterator(p, ec))
                    {
                        if (entry.is_regular_file(ec)
                            && classifyFilename(entry.path().filename().string()) != Component::Unknown)
                        {
                            candidates.push_back(entry.path());
                        }
                    }
                }
                else if (fs::is_regular_file(p, ec))
                {
                    if (classifyFilename(p.filename().string()) != Component::Unknown)
                    {
                        candidates.push_back(p);
                    }
                }
            }

            if (candidates.empty())
            {
#if LL_WINDOWS
                msg = "No recognized DLSS libraries found (expected nvngx_dlss.dll, nvngx_dlssd.dll, nvngx_dlssg.dll, or slipstream_ngx.dll).";
#else
                msg = "No recognized DLSS libraries found (expected libnvidia-ngx-dlss.so.*, libnvidia-ngx-dlssd.so.*, libnvidia-ngx-dlssg.so.*, or libslipstream_ngx.so).";
#endif
                done.store(true);
                return;
            }

            const fs::path pending_dir = utf8Path(dlss_dir) / "pending";
            fs::create_directories(pending_dir, ec);
            if (ec)
            {
                msg = "Could not create staging directory in " + dlss_dir;
                done.store(true);
                return;
            }

            int staged_count = 0;
            std::string names;
            std::string first_err;
            for (const fs::path& src : candidates)
            {
                const std::string fn = src.filename().string();
                std::string reason;
                if (!verifyCandidateFile(src, fn, /*allow_unsigned_shim=*/true, reason))
                {
                    if (first_err.empty()) first_err = reason;
                    continue;
                }
                const Component comp = classifyFilename(fn);
                removeSlotFilesInDir(pending_dir, comp);
                if (copyFileAtomic(src, pending_dir / utf8Path(fn)))
                {
                    ++staged_count;
                    if (!names.empty()) names += ", ";
                    names += fn;
                }
                else if (first_err.empty())
                {
                    first_err = "Failed to copy " + fn;
                }
            }

            if (staged_count > 0)
            {
                writePendingMetadata(pending_dir, "local import");
                ok = true;
                msg = llformat("Staged %d file(s): %s. Restart Mochi Viewer to apply.", staged_count, names.c_str());
                if (!first_err.empty()) msg += " Skipped: " + first_err;
            }
            else
            {
                msg = first_err.empty() ? "No valid DLSS files were staged." : first_err;
            }
            done.store(true);
        });

        while (!done.load() && !LLApp::isExiting())
        {
            llcoro::suspendUntilTimeout(0.05f);
        }
        worker.join();
        sBusy.store(false);
        if (!LLApp::isExiting() && done_cb) done_cb(ok, msg);
    });
}

bool stageRollback(std::string& message_out)
{
    if (sBusy.load())
    {
        message_out = "Wait for the active DLSS operation to finish.";
        return false;
    }

    const fs::path root = utf8Path(activeDir());
    const fs::path backup = root / "backup";
    const fs::path pending = root / "pending";
    const std::vector<std::string> files = listAllowedFiles(backup);
    if (files.empty())
    {
        message_out = "No previous DLSS backup is available.";
        return false;
    }

    std::error_code ec;
    fs::create_directories(pending, ec);
    int copied = 0;
    std::string names;
    for (const std::string& fn : files)
    {
        const fs::path src = backup / utf8Path(fn);
        std::string reason;
        if (!verifyCandidateFile(src, fn, /*allow_unsigned_shim=*/true, reason))
        {
            continue;
        }
        if (copyFileAtomic(src, pending / utf8Path(fn)))
        {
            ++copied;
            if (!names.empty()) names += ", ";
            names += fn;
        }
    }

    if (copied == 0)
    {
        message_out = "Backup files failed verification and were not staged.";
        return false;
    }
    writePendingMetadata(pending, "rollback");
    message_out = llformat("Staged rollback (%s). Restart Mochi Viewer to restore.", names.c_str());
    return true;
}

bool clearPending(std::string& message_out)
{
    if (sBusy.load())
    {
        message_out = "Cancel the active download before clearing staged files.";
        return false;
    }
    const fs::path pending = utf8Path(activeDir()) / "pending";
    std::error_code ec;
    if (!fs::exists(pending, ec))
    {
        message_out = "No staged DLSS files to clear.";
        return true;
    }
    fs::remove_all(pending, ec);
    if (ec)
    {
        message_out = "Failed to remove staged files.";
        return false;
    }
    message_out = "Cleared staged DLSS update.";
    return true;
}

bool openDlssFolder()
{
    const std::string dir = activeDir();
    std::error_code ec;
    fs::create_directories(utf8Path(dir), ec);
#if LL_WINDOWS
    const std::wstring wdir = utf8ToWide(dir);
    HINSTANCE res = ShellExecuteW(nullptr, L"open", wdir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<intptr_t>(res) > 32;
#else
    char* const argv[] = { const_cast<char*>("xdg-open"), const_cast<char*>(dir.c_str()), nullptr };
    pid_t pid = 0;
    return posix_spawnp(&pid, "xdg-open", nullptr, nullptr, argv, environ) == 0;
#endif
}

std::string buildShimCommand()
{
#if LL_WINDOWS
    return "powershell -ExecutionPolicy Bypass -File contrib\\ngxshim\\build.ps1 -FetchTag latest";
#else
    return "contrib/ngxshim/build.sh /path/to/DLSS";
#endif
}

} // namespace SLDlssManager
