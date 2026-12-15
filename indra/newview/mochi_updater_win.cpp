/**
 * @file mochi_updater_win.cpp
 * @brief Standalone Win32 atomic patch applier and rollback helper for Mochi Viewer.
 *
 * Dependencies: Win32 API (kernel32, advapi32) + C++17 stdlib ONLY.
 * No viewer DLLs are imported so a copy launched from %TEMP% holds zero locks on the
 * install directory and can replace MochiViewer.exe, all DLLs, and itself atomically.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Mochi Viewer Source Code
 * Copyright (C) 2026, Mochi Viewer contributors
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

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace
{
    std::wstring utf8_to_wide(const std::string& s)
    {
        if (s.empty()) return std::wstring();
        const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
        if (n <= 0) return std::wstring();
        std::wstring out((size_t)n, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n);
        return out;
    }

    bool is_safe_rel_path(const std::string& path)
    {
        if (path.empty() || path.size() > 512) return false;
        if (path.front() == '/' || path.back() == '/') return false;
        for (unsigned char c : path)
        {
            if (c < 0x20 || c == 0x7f || c == '\\' || c == ':' || c == '*' || c == '?'
                || c == '"' || c == '<' || c == '>' || c == '|')
            {
                return false;
            }
        }
        size_t pos = 0;
        while (pos < path.size())
        {
            size_t slash = path.find('/', pos);
            if (slash == std::string::npos) slash = path.size();
            const std::string seg = path.substr(pos, slash - pos);
            if (seg.empty() || seg == "." || seg == "..") return false;
            if (seg.back() == ' ' || seg.back() == '.') return false;
            pos = slash + 1;
        }
        return true;
    }

    fs::path join_rel(const fs::path& root, const std::string& rel)
    {
        fs::path out = root;
        size_t pos = 0;
        while (pos < rel.size())
        {
            size_t slash = rel.find('/', pos);
            if (slash == std::string::npos) slash = rel.size();
            out /= utf8_to_wide(rel.substr(pos, slash - pos));
            pos = slash + 1;
        }
        return out;
    }

    bool write_text_atomic(const fs::path& path, const std::string& text)
    {
        std::error_code ec;
        if (path.has_parent_path()) fs::create_directories(path.parent_path(), ec);
        const fs::path tmp = fs::path(path.wstring() + L".tmp");
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out.write(text.data(), (std::streamsize)text.size());
            if (!out.flush()) return false;
        }
        if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
        {
            DeleteFileW(tmp.c_str());
            return false;
        }
        return true;
    }

    // Retries transient sharing violations (e.g. AV scanner or brief process teardown).
    bool move_with_retry(const fs::path& src, const fs::path& dst, int max_attempts = 50)
    {
        std::error_code ec;
        if (dst.has_parent_path()) fs::create_directories(dst.parent_path(), ec);
        for (int attempt = 0; attempt < max_attempts; ++attempt)
        {
            if (MoveFileExW(src.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED))
            {
                return true;
            }
            const DWORD err = GetLastError();
            if (err != ERROR_SHARING_VIOLATION && err != ERROR_ACCESS_DENIED && err != ERROR_LOCK_VIOLATION)
            {
                return false;
            }
            Sleep(100);
        }
        return false;
    }

    bool remove_with_retry(const fs::path& p, int max_attempts = 30)
    {
        for (int attempt = 0; attempt < max_attempts; ++attempt)
        {
            if (DeleteFileW(p.c_str())) return true;
            const DWORD err = GetLastError();
            if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) return true;
            if (err != ERROR_SHARING_VIOLATION && err != ERROR_ACCESS_DENIED) return false;
            Sleep(100);
        }
        return false;
    }

    void wait_for_pid(DWORD pid)
    {
        if (pid == 0) return;
        HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
        if (!h) return;
        WaitForSingleObject(h, 30000);
        CloseHandle(h);
        // Brief grace period for OS file-handle teardown after process exit.
        Sleep(150);
    }

    void launch_exe(const fs::path& exe_path)
    {
        if (exe_path.empty() || !fs::exists(exe_path)) return;
        std::wstring cmd = L"\"" + exe_path.wstring() + L"\"";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(exe_path.c_str(), &cmd[0], nullptr, nullptr, FALSE,
                           DETACHED_PROCESS, nullptr, exe_path.parent_path().c_str(), &si, &pi))
        {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
    }

    void update_hkcu_version_if_installed(const fs::path& install_dir, const std::string& display_version)
    {
        if (display_version.empty()) return;
        HKEY key = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Mochi", 0, KEY_READ | KEY_WRITE, &key) != ERROR_SUCCESS)
        {
            return;
        }
        wchar_t reg_dir[MAX_PATH * 2] = {};
        DWORD sz = sizeof(reg_dir);
        DWORD type = 0;
        bool matches = false;
        if (RegQueryValueExW(key, L"InstallDir", nullptr, &type, reinterpret_cast<LPBYTE>(reg_dir), &sz) == ERROR_SUCCESS
            && type == REG_SZ)
        {
            std::error_code ec1, ec2;
            const fs::path a = fs::weakly_canonical(fs::path(reg_dir), ec1);
            const fs::path b = fs::weakly_canonical(install_dir, ec2);
            matches = (!ec1 && !ec2 && a == b);
        }
        if (matches)
        {
            const std::wstring wver = utf8_to_wide(display_version);
            const DWORD bytes = (DWORD)((wver.size() + 1) * sizeof(wchar_t));
            RegSetValueExW(key, L"Version", 0, REG_SZ, reinterpret_cast<const BYTE*>(wver.c_str()), bytes);
            HKEY uninst = nullptr;
            if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Mochi",
                              0, KEY_WRITE, &uninst) == ERROR_SUCCESS)
            {
                RegSetValueExW(uninst, L"DisplayVersion", 0, REG_SZ, reinterpret_cast<const BYTE*>(wver.c_str()), bytes);
                RegCloseKey(uninst);
            }
        }
        RegCloseKey(key);
    }

    struct Plan
    {
        std::string build;
        std::string old_build;
        std::string display_version;
        fs::path    install_dir;
        fs::path    state_dir;
        fs::path    staged_dir;
        fs::path    relaunch;
        fs::path    uninstall_list;
        std::vector<std::string> replace_files;
        std::vector<std::string> delete_files;
    };

    bool load_plan(const fs::path& plan_path, Plan& plan, std::string& err)
    {
        std::ifstream in(plan_path, std::ios::binary);
        if (!in)
        {
            err = "cannot open apply plan";
            return false;
        }
        std::string line;
        if (!std::getline(in, line))
        {
            err = "empty apply plan";
            return false;
        }
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line != "MOCHI_PLAN_V1")
        {
            err = "unsupported apply plan header";
            return false;
        }
        while (std::getline(in, line))
        {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            if (line.rfind("BUILD=", 0) == 0) plan.build = line.substr(6);
            else if (line.rfind("OLD_BUILD=", 0) == 0) plan.old_build = line.substr(10);
            else if (line.rfind("DISPLAY_VERSION=", 0) == 0) plan.display_version = line.substr(16);
            else if (line.rfind("INSTALL_DIR=", 0) == 0) plan.install_dir = fs::path(utf8_to_wide(line.substr(12)));
            else if (line.rfind("STATE_DIR=", 0) == 0) plan.state_dir = fs::path(utf8_to_wide(line.substr(10)));
            else if (line.rfind("STAGED_DIR=", 0) == 0) plan.staged_dir = fs::path(utf8_to_wide(line.substr(11)));
            else if (line.rfind("RELAUNCH=", 0) == 0) plan.relaunch = fs::path(utf8_to_wide(line.substr(9)));
            else if (line.rfind("UNINSTALL_LIST=", 0) == 0)
            {
                const std::string v = line.substr(15);
                if (!v.empty()) plan.uninstall_list = fs::path(utf8_to_wide(v));
            }
            else if (line.rfind("R ", 0) == 0)
            {
                const std::string rel = line.substr(2);
                if (!is_safe_rel_path(rel)) { err = "unsafe replace path: " + rel; return false; }
                plan.replace_files.push_back(rel);
            }
            else if (line.rfind("D ", 0) == 0)
            {
                const std::string rel = line.substr(2);
                if (!is_safe_rel_path(rel)) { err = "unsafe delete path: " + rel; return false; }
                plan.delete_files.push_back(rel);
            }
        }
        if (plan.build.empty() || plan.install_dir.empty() || plan.state_dir.empty() || plan.staged_dir.empty())
        {
            err = "incomplete apply plan metadata";
            return false;
        }
        return true;
    }

    void record_error(const fs::path& state_dir, const std::string& msg)
    {
        if (!state_dir.empty())
        {
            write_text_atomic(state_dir / L"last-update-error.txt", msg + "\n");
        }
        std::fprintf(stderr, "mochi_updater: %s\n", msg.c_str());
    }

    bool execute_rollback(const fs::path& install_dir, const fs::path& state_dir, bool mark_bad_build)
    {
        const fs::path rb_root = install_dir / L".mochi_rollback";
        const fs::path rb_files = rb_root / L"files";
        const fs::path rb_plan = rb_root / L"rollback-plan.txt";

        std::ifstream in(rb_plan, std::ios::binary);
        if (!in)
        {
            return false;
        }

        std::string new_build;
        std::vector<std::string> to_restore;
        std::vector<std::string> to_remove;
        bool restore_uninst = false;

        std::string line;
        while (std::getline(in, line))
        {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("NEW_BUILD=", 0) == 0) new_build = line.substr(10);
            else if (line == "RESTORE_UNINSTALL_LIST=1") restore_uninst = true;
            else if (line.rfind("RESTORE ", 0) == 0)
            {
                const std::string rel = line.substr(8);
                if (is_safe_rel_path(rel)) to_restore.push_back(rel);
            }
            else if (line.rfind("REMOVE ", 0) == 0)
            {
                const std::string rel = line.substr(7);
                if (is_safe_rel_path(rel)) to_remove.push_back(rel);
            }
        }
        in.close();

        bool all_ok = true;
        for (const std::string& rel : to_remove)
        {
            if (!remove_with_retry(join_rel(install_dir, rel))) all_ok = false;
        }
        for (const std::string& rel : to_restore)
        {
            const fs::path backup = join_rel(rb_files, rel);
            if (fs::exists(backup))
            {
                if (!move_with_retry(backup, join_rel(install_dir, rel))) all_ok = false;
            }
        }
        if (restore_uninst)
        {
            const fs::path uninst_bak = rb_root / L"uninstall_list.nsh.txt";
            if (fs::exists(uninst_bak))
            {
                move_with_retry(uninst_bak, install_dir / L"uninstall_list.nsh.txt");
            }
        }

        if (mark_bad_build && !new_build.empty() && !state_dir.empty())
        {
            write_text_atomic(state_dir / L"bad-build", new_build + "\n");
        }
        if (!state_dir.empty())
        {
            std::error_code ec;
            fs::remove(state_dir / L"update-unconfirmed", ec);
            fs::remove(state_dir / L"pending-update", ec);
        }
        std::error_code ec;
        fs::remove_all(rb_root, ec);
        return all_ok;
    }

    int run_apply(const fs::path& plan_path, DWORD wait_pid, bool do_relaunch)
    {
        wait_for_pid(wait_pid);

        Plan plan;
        std::string err;
        if (!load_plan(plan_path, plan, err))
        {
            std::fprintf(stderr, "mochi_updater: %s\n", err.c_str());
            return 2;
        }

        // Verify all staged replacement files exist before modifying install_dir.
        for (const std::string& rel : plan.replace_files)
        {
            if (!fs::is_regular_file(join_rel(plan.staged_dir, rel)))
            {
                record_error(plan.state_dir, "missing staged file: " + rel);
                std::error_code ec;
                fs::remove(plan.state_dir / L"pending-update", ec);
                if (do_relaunch) launch_exe(plan.relaunch);
                return 3;
            }
        }

        const fs::path rb_root  = plan.install_dir / L".mochi_rollback";
        const fs::path rb_files = rb_root / L"files";
        {
            std::error_code ec;
            fs::remove_all(rb_root, ec);
            fs::create_directories(rb_files, ec);
            if (ec)
            {
                record_error(plan.state_dir, "cannot create rollback dir: " + ec.message());
                if (do_relaunch) launch_exe(plan.relaunch);
                return 4;
            }
        }

        std::string rb_journal;
        rb_journal += "NEW_BUILD=" + plan.build + "\n";
        rb_journal += "OLD_BUILD=" + plan.old_build + "\n";

        auto flush_journal = [&]() {
            write_text_atomic(rb_root / L"rollback-plan.txt", rb_journal);
        };

        // Phase A: backup existing files and move verified staged files into install_dir.
        bool ok = true;
        std::string fail_reason;

        for (const std::string& rel : plan.replace_files)
        {
            const fs::path target = join_rel(plan.install_dir, rel);
            const fs::path staged = join_rel(plan.staged_dir, rel);
            if (fs::exists(target))
            {
                const fs::path backup = join_rel(rb_files, rel);
                if (!move_with_retry(target, backup))
                {
                    ok = false;
                    fail_reason = "failed to back up " + rel;
                    break;
                }
                rb_journal += "RESTORE " + rel + "\n";
            }
            else
            {
                rb_journal += "REMOVE " + rel + "\n";
            }
            flush_journal();

            if (!move_with_retry(staged, target))
            {
                ok = false;
                fail_reason = "failed to install " + rel;
                break;
            }
        }

        if (ok)
        {
            for (const std::string& rel : plan.delete_files)
            {
                const fs::path target = join_rel(plan.install_dir, rel);
                if (fs::exists(target))
                {
                    const fs::path backup = join_rel(rb_files, rel);
                    if (!move_with_retry(target, backup))
                    {
                        ok = false;
                        fail_reason = "failed to remove obsolete " + rel;
                        break;
                    }
                    rb_journal += "RESTORE " + rel + "\n";
                    flush_journal();
                }
            }
        }

        if (!ok)
        {
            record_error(plan.state_dir, fail_reason + " (rolling back)");
            execute_rollback(plan.install_dir, plan.state_dir, false);
            if (do_relaunch) launch_exe(plan.relaunch);
            return 5;
        }

        // Phase B: update NSIS uninstall list + HKCU DisplayVersion if this is an installer copy.
        const fs::path existing_uninst = plan.install_dir / L"uninstall_list.nsh.txt";
        if (!plan.uninstall_list.empty() && fs::is_regular_file(plan.uninstall_list) && fs::is_regular_file(existing_uninst))
        {
            if (move_with_retry(existing_uninst, rb_root / L"uninstall_list.nsh.txt"))
            {
                rb_journal += "RESTORE_UNINSTALL_LIST=1\n";
                flush_journal();
                move_with_retry(plan.uninstall_list, existing_uninst);
            }
        }
        update_hkcu_version_if_installed(plan.install_dir, plan.display_version);

        write_text_atomic(plan.state_dir / L"update-unconfirmed", plan.build + "\n" + plan.old_build + "\n");
        {
            std::error_code ec;
            fs::remove(plan.state_dir / L"pending-update", ec);
            fs::remove_all(plan.staged_dir, ec);
            fs::remove(plan_path, ec);
        }

        if (do_relaunch) launch_exe(plan.relaunch);
        return 0;
    }
}

int wmain(int argc, wchar_t** argv)
{
    bool mode_apply = false;
    bool mode_rollback = false;
    bool do_relaunch = true;
    DWORD wait_pid = 0;
    fs::path plan_path;
    fs::path install_dir;
    fs::path state_dir;
    fs::path relaunch_exe;

    for (int i = 1; i < argc; ++i)
    {
        const std::wstring arg = argv[i];
        if (arg == L"--apply" && i + 1 < argc)
        {
            mode_apply = true;
            plan_path = argv[++i];
        }
        else if (arg == L"--rollback" && i + 2 < argc)
        {
            mode_rollback = true;
            install_dir = argv[++i];
            state_dir = argv[++i];
        }
        else if (arg == L"--wait-pid" && i + 1 < argc)
        {
            wait_pid = (DWORD)std::wcstoul(argv[++i], nullptr, 10);
        }
        else if (arg == L"--relaunch" && i + 1 < argc)
        {
            relaunch_exe = argv[++i];
        }
        else if (arg == L"--no-relaunch")
        {
            do_relaunch = false;
        }
    }

    if (mode_apply)
    {
        return run_apply(plan_path, wait_pid, do_relaunch);
    }
    if (mode_rollback)
    {
        wait_for_pid(wait_pid);
        const bool ok = execute_rollback(install_dir, state_dir, true);
        if (do_relaunch && !relaunch_exe.empty()) launch_exe(relaunch_exe);
        return ok ? 0 : 6;
    }

    std::fprintf(stderr, "usage: mochi_updater --apply <plan> [--wait-pid PID] [--no-relaunch]\n"
                         "       mochi_updater --rollback <install_dir> <state_dir> [--wait-pid PID] [--relaunch EXE]\n");
    return 1;
}
