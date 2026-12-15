#!/usr/bin/env python3
"""End-to-end verification of Mochi Viewer delta patching:
  1. Compiles mochi_diff, test_patch_e2e, and (on Windows) mochi_updater.exe into a temp dir.
  2. Generates an ephemeral Ed25519 keypair.
  3. Builds fake v1.9.0 and v1.9.1 release ZIPs with an unchanged 4 MB asset, a modified
     2 MB simulated binary (with shifted blocks), a changed XML file, an added file, and a
     removed file.
  4. Runs build_patch_manifest.py to produce .files.json.gz, .mzdiff, update-stable.json,
     and update-matcha.json.
  5. Exercises C++ SLUpdateApply::parseManifest (Stable vs Matcha lane rules, tamper/wrong-key
     rejection), SLUpdatePatch::applyBinaryPatch (happy path + corrupt patch rejection),
     SLUpdatePatch::extractZipEntryFromBuffer/File, and path-traversal rejection.
  6. On Windows, runs mochi_updater.exe --apply on a fake install tree and verifies:
     - Replaced/added/deleted files and updated uninstall_list.nsh.txt
     - Automatic --rollback restores the exact original install tree and writes bad-build.
"""
import hashlib
import json
import os
import random
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
NV = ROOT / "indra" / "newview"
UPD = ROOT / "scripts" / "updater"


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def run(cmd, env=None, expect_rc=0):
    r = subprocess.run(cmd, env=env, capture_output=True, text=True)
    if r.returncode != expect_rc:
        raise AssertionError(
            f"Command {cmd} exited {r.returncode} (expected {expect_rc})\nSTDOUT:\n{r.stdout}\nSTDERR:\n{r.stderr}"
        )
    return r


def make_zip(src_root: Path, top_name: str, out_zip: Path):
    with zipfile.ZipFile(out_zip, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=5) as zf:
        for p in sorted(src_root.rglob("*")):
            if p.is_file():
                rel = f"{top_name}/{p.relative_to(src_root).as_posix()}"
                zf.write(p, rel)


def gen_ed25519_keypair(tmp: Path, name: str) -> tuple[Path, str]:
    pem = tmp / f"{name}.pem"
    run(["openssl", "genpkey", "-algorithm", "ED25519", "-out", str(pem)])
    der = tmp / f"{name}_pub.der"
    run(["openssl", "pkey", "-in", str(pem), "-pubout", "-outform", "DER", "-out", str(der)])
    raw = der.read_bytes()
    assert len(raw) == 44, f"Unexpected Ed25519 SPKI DER length: {len(raw)}"
    pub_hex = raw[-32:].hex()
    return pem, pub_hex


def compile_tools(tmp: Path) -> tuple[Path, Path, Path | None]:
    if os.name == "nt":
        pkg_inc = ROOT / "build-windows-native" / "packages" / "include"
        pkg_lib = None
        for cand in (
            ROOT / "build-windows-native" / "packages" / "lib" / "avx2" / "release",
            ROOT / "build-windows-native" / "packages" / "lib" / "sse" / "release",
            ROOT / "build-windows-native" / "packages" / "lib" / "release",
        ):
            if (cand / "zlib.lib").is_file() and (cand / "libcrypto.lib").is_file():
                pkg_lib = cand
                break
        assert pkg_lib is not None, "Prebuilt zlib.lib and libcrypto.lib not found under build-windows-native/packages/lib"
        zlib_inc = pkg_inc / "zlib-ng"
        zlib_lib = pkg_lib / "zlib.lib"
        crypto_lib = pkg_lib / "libcrypto.lib"

        diff_exe = tmp / "mochi_diff.exe"
        run([
            "clang-cl", "/O2", "/std:c++17", "/EHsc", "/MD",
            f"/I{zlib_inc}", str(UPD / "mochi_diff.cpp"),
            str(zlib_lib), f"/Fe:{diff_exe}",
        ])

        e2e_exe = tmp / "test_patch_e2e.exe"
        run([
            "clang-cl", "/O2", "/std:c++17", "/EHsc", "/MD", "/D_CRT_SECURE_NO_WARNINGS",
            f"/I{NV}", f"/I{pkg_inc}", f"/I{zlib_inc}",
            str(UPD / "test_patch_e2e.cpp"),
            str(NV / "slupdatepatch.cpp"),
            str(NV / "slupdateapply.cpp"),
            str(NV / "slupdateverify.cpp"),
            str(zlib_lib), str(crypto_lib), "ws2_32.lib", "crypt32.lib", "advapi32.lib", "user32.lib",
            f"/Fe:{e2e_exe}",
        ])

        helper_exe = tmp / "mochi_updater.exe"
        run([
            "clang-cl", "/O2", "/std:c++17", "/EHsc", "/MD",
            str(NV / "mochi_updater_win.cpp"),
            "advapi32.lib", f"/Fe:{helper_exe}",
        ])
        return diff_exe, e2e_exe, helper_exe
    else:
        diff_exe = tmp / "mochi_diff"
        run(["g++", "-O2", "-std=c++17", str(UPD / "mochi_diff.cpp"), "-lz", "-o", str(diff_exe)])
        e2e_exe = tmp / "test_patch_e2e"
        run([
            "g++", "-O2", "-std=c++17", f"-I{NV}",
            str(UPD / "test_patch_e2e.cpp"),
            str(NV / "slupdatepatch.cpp"),
            str(NV / "slupdateapply.cpp"),
            str(NV / "slupdateverify.cpp"),
            "-lcrypto", "-lz", "-o", str(e2e_exe),
        ])
        return diff_exe, e2e_exe, None


def main():
    with tempfile.TemporaryDirectory(prefix="mochi-patch-e2e-") as tmp_s:
        tmp = Path(tmp_s)
        diff_exe, e2e_exe, helper_exe = compile_tools(tmp)
        print(f"[e2e] Compiled tools in {tmp}")

        # 1. Path safety unit test.
        run([str(e2e_exe), "path-safety"])
        print("[e2e] Path safety check OK")

        # 2. Construct v1.9.0 and v1.9.1 synthetic release trees.
        rng = random.Random(42)
        big_unchanged = rng.randbytes(4 * 1024 * 1024)
        exe_v1 = bytearray(rng.randbytes(2 * 1024 * 1024))
        # Simulate a point release: insert 4 KB of new code in the middle and patch 120 relative offsets.
        exe_v2 = bytearray(exe_v1[:900_000] + rng.randbytes(4096) + exe_v1[900_000:])
        for off in range(1_000_000, 1_500_000, 4096):
            exe_v2[off : off + 4] = (int.from_bytes(exe_v2[off : off + 4], "little") + 4096).to_bytes(4, "little", signed=False)

        t1 = tmp / "v1"
        t2 = tmp / "v2"
        for d in (t1 / "llplugin", t1 / "app_settings", t2 / "llplugin", t2 / "app_settings"):
            d.mkdir(parents=True, exist_ok=True)

        (t1 / "llplugin" / "libcef.dll").write_bytes(big_unchanged)
        (t1 / "MochiViewer.exe").write_bytes(exe_v1)
        (t1 / "app_settings" / "settings.xml").write_text("<settings v='1'/>\n", encoding="utf-8")
        (t1 / "app_settings" / "obsolete.txt").write_text("old\n", encoding="utf-8")

        (t2 / "llplugin" / "libcef.dll").write_bytes(big_unchanged)
        (t2 / "MochiViewer.exe").write_bytes(exe_v2)
        (t2 / "app_settings" / "settings.xml").write_text("<settings v='2'/>\n", encoding="utf-8")
        (t2 / "app_settings" / "new_feature.txt").write_text("hello matcha\n", encoding="utf-8")

        zip1 = tmp / "Mochi_1.9.0_win64.zip"
        zip2 = tmp / "Mochi_1.9.1-matcha.1_win64.zip"
        make_zip(t1, "Mochi_1.9.0_win64", zip1)
        make_zip(t2, "Mochi_1.9.1-matcha.1_win64", zip2)

        notes = tmp / "notes.md"
        notes.write_text("## v1.9.1-matcha.1 (2026-12-15)\n- Added delta patching.\n- Added Matcha lane.\n", encoding="utf-8")

        pem1, pub1 = gen_ed25519_keypair(tmp, "k1")
        _, pub2 = gen_ed25519_keypair(tmp, "k2")

        # 3. Run build_patch_manifest.py on the Matcha lane release.
        out_dir = tmp / "dist"
        env = dict(os.environ, UPDATE_SIGNING_KEY_FILE=str(pem1))
        r = run([
            sys.executable, str(UPD / "build_patch_manifest.py"), "build",
            "--version", "1.9.1",
            "--build", "1.9.1.1",
            "--label", "1.9.1-matcha.1",
            "--lane", "matcha",
            "--base-url", "https://github.com/MikanRascal/MochiViewer/releases/download/v1.9.1-matcha.1",
            "--notes-url", "https://github.com/MikanRascal/MochiViewer/releases/tag/v1.9.1-matcha.1",
            "--notes-file", str(notes),
            "--out-dir", str(out_dir),
            "--diff-bin", str(diff_exe),
            "--artifact", f"windows_zip={zip2}",
            "--patch-zip", f"windows_x64={zip2}=MochiViewer.exe",
            "--prev-zip", f"windows_x64=v1.9.0={zip1}",
        ], env=env)
        print(r.stdout.strip())

        feed = json.loads((out_dir / "update-matcha.json").read_text(encoding="utf-8"))
        assert feed["lane"] == "matcha"
        assert "Added delta patching." in feed["changelog"]
        assert "update" in feed

        manifest_txt = tmp / "manifest.txt"
        manifest_txt.write_text(feed["update"]["manifest"], encoding="utf-8")
        sig = feed["update"]["signature"]

        # 4. Verify C++ manifest parsing + lane enforcement + tamper rejection.
        run([str(e2e_exe), "verify-manifest", str(manifest_txt), sig, pub1, "matcha"], expect_rc=0)
        # Stable lane MUST reject a Matcha manifest!
        run([str(e2e_exe), "verify-manifest", str(manifest_txt), sig, pub1, "stable"], expect_rc=11)
        # Wrong key MUST fail signature verification!
        run([str(e2e_exe), "verify-manifest", str(manifest_txt), sig, pub2, "matcha"], expect_rc=10)
        print("[e2e] Ed25519 schema-2 manifest + Stable/Matcha lane gating OK")

        # 5. Verify MZDIFF1 binary patch application and corruption rejection.
        manifest_obj = json.loads(feed["update"]["manifest"])
        deltas = manifest_obj["patches"]["windows_x64"]["deltas"]
        assert len(deltas) == 1, f"Expected 1 binary delta, got {deltas}"
        delta = deltas[0]
        patch_file = out_dir / Path(delta["url"]).name
        assert patch_file.is_file()
        assert delta["size"] < 50_000, f"Expected tiny binary delta for shifted 2MB exe, got {delta['size']} bytes"

        patched_exe = tmp / "patched_MochiViewer.exe"
        run([
            str(e2e_exe), "apply-patch",
            str(t1 / "MochiViewer.exe"), str(patch_file), str(patched_exe),
            delta["to_sha256"], str(len(exe_v2)),
        ])
        assert patched_exe.read_bytes() == bytes(exe_v2)

        # Corrupt one byte of the patch and ensure decoder rejects it and cleans up output.
        bad_patch = tmp / "corrupt.mzdiff"
        raw_p = bytearray(patch_file.read_bytes())
        raw_p[-5] ^= 0xFF
        bad_patch.write_bytes(raw_p)
        bad_out = tmp / "bad_out.exe"
        run([
            str(e2e_exe), "apply-patch",
            str(t1 / "MochiViewer.exe"), str(bad_patch), str(bad_out),
            delta["to_sha256"], str(len(exe_v2)),
        ], expect_rc=12)
        assert not bad_out.exists(), "Corrupt patch left behind output file"
        print(f"[e2e] MZDIFF1 binary patch OK ({len(exe_v2)} B -> {delta['size']} B delta, {100.0 * delta['size'] / len(exe_v2):.2f}%)")

        # 6. Verify ZIP HTTP Range extraction (in-memory + file mode).
        files_gz = out_dir / f"{zip2.stem}.files.json.gz"
        ext_settings = tmp / "extracted_settings.xml"
        run([str(e2e_exe), "extract-zip-range", str(files_gz), str(zip2), "app_settings/settings.xml", str(ext_settings)])
        assert ext_settings.read_text(encoding="utf-8") == "<settings v='2'/>\n"
        print("[e2e] ZIP Range extraction + SHA-256 verification OK")

        # 7. On Windows, verify mochi_updater.exe atomic apply + rollback!
        if helper_exe is not None:
            inst = tmp / "install_live"
            state = tmp / "state_live"
            staged = tmp / "staged_payload"
            shutil.copytree(t1, inst)
            state.mkdir()
            (staged / "app_settings").mkdir(parents=True)
            (inst / "uninstall_list.nsh.txt").write_text("D app_settings\r\nD llplugin\r\nF MochiViewer.exe\r\n", encoding="utf-8")

            shutil.copy2(patched_exe, staged / "MochiViewer.exe")
            shutil.copy2(ext_settings, staged / "app_settings" / "settings.xml")
            (staged / "app_settings" / "new_feature.txt").write_text("hello matcha\n", encoding="utf-8")
            new_uninst = tmp / "uninstall_new.txt"
            new_uninst.write_text("D app_settings\r\nD llplugin\r\nF MochiViewer.exe\r\nF .mochi_files.txt\r\n", encoding="utf-8")

            plan = tmp / "apply-plan.txt"
            plan.write_text(
                "\n".join([
                    "MOCHI_PLAN_V1",
                    "BUILD=1.9.1.1",
                    "OLD_BUILD=1.9.0.1",
                    "DISPLAY_VERSION=1.9.1",
                    f"INSTALL_DIR={inst}",
                    f"STATE_DIR={state}",
                    f"STAGED_DIR={staged}",
                    f"RELAUNCH={inst / 'MochiViewer.exe'}",
                    f"UNINSTALL_LIST={new_uninst}",
                    "R MochiViewer.exe",
                    "R app_settings/settings.xml",
                    "R app_settings/new_feature.txt",
                    "D app_settings/obsolete.txt",
                ]) + "\n",
                encoding="utf-8",
            )
            run([str(helper_exe), "--apply", str(plan), "--no-relaunch"])

            assert (inst / "MochiViewer.exe").read_bytes() == bytes(exe_v2)
            assert (inst / "app_settings" / "settings.xml").read_text(encoding="utf-8") == "<settings v='2'/>\n"
            assert (inst / "app_settings" / "new_feature.txt").read_text(encoding="utf-8") == "hello matcha\n"
            assert not (inst / "app_settings" / "obsolete.txt").exists()
            assert (inst / "llplugin" / "libcef.dll").read_bytes() == big_unchanged
            assert (state / "update-unconfirmed").read_text(encoding="utf-8").startswith("1.9.1.1\n")
            assert ".mochi_files.txt" in (inst / "uninstall_list.nsh.txt").read_text(encoding="utf-8")
            print("[e2e] Windows mochi_updater.exe --apply OK")

            # Simulate startup crash before confirmStartup -> rollback!
            run([str(helper_exe), "--rollback", str(inst), str(state), "--no-relaunch"])
            assert (inst / "MochiViewer.exe").read_bytes() == bytes(exe_v1)
            assert (inst / "app_settings" / "settings.xml").read_text(encoding="utf-8") == "<settings v='1'/>\n"
            assert (inst / "app_settings" / "obsolete.txt").read_text(encoding="utf-8") == "old\n"
            assert not (inst / "app_settings" / "new_feature.txt").exists()
            assert (state / "bad-build").read_text(encoding="utf-8").strip() == "1.9.1.1"
            assert not (state / "update-unconfirmed").exists()
            assert not (inst / ".mochi_rollback").exists()
            print("[e2e] Windows mochi_updater.exe --rollback OK")

    print("[e2e] ALL DELTA PATCH TESTS PASSED")


if __name__ == "__main__":
    main()
