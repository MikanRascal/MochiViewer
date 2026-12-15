#!/usr/bin/env python3
"""Build signed schema-2 delta patch manifests, ZIP file indexes, MZDIFF1 binary deltas,
and Stable/Matcha lane update feeds for Mochi Viewer releases.

Zero external Python dependencies (stdlib + openssl CLI + mochi_diff binary).
"""
import argparse
import base64
import gzip
import hashlib
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import zipfile
from datetime import datetime, timezone
from pathlib import Path

SIGN_PREFIX = b"slipstream-update-v1\n"
HOST_OK = re.compile(
    r"^https://(github\.com/MikanRascal/MochiViewer/|mikanrascal\.github\.io/MochiViewer/"
    r"|git\.slipstreamviewer\.org/|slipstreamviewer\.org/)"
)


def sha256_file(path: Path) -> tuple[str, int]:
    h = hashlib.sha256()
    total = 0
    with path.open("rb") as f:
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            h.update(chunk)
            total += len(chunk)
    return h.hexdigest(), total


def canonical_json(obj: dict) -> str:
    return json.dumps(obj, sort_keys=True, separators=(",", ":"), ensure_ascii=True)


def sign_manifest_bytes(message: bytes) -> str:
    pem = os.environ.get("UPDATE_SIGNING_KEY", "")
    keyfile = os.environ.get("UPDATE_SIGNING_KEY_FILE", "")
    if not pem and not keyfile:
        return ""
    with tempfile.TemporaryDirectory(prefix="mochi-sign-") as tmp:
        if pem:
            keyfile = os.path.join(tmp, "key.pem")
            with open(keyfile, "w", encoding="ascii") as f:
                f.write(pem if pem.endswith("\n") else pem + "\n")
            try:
                os.chmod(keyfile, 0o600)
            except OSError:
                pass
        msg_path = os.path.join(tmp, "msg")
        sig_path = os.path.join(tmp, "sig")
        with open(msg_path, "wb") as f:
            f.write(message)
        r = subprocess.run(
            ["openssl", "pkeyutl", "-sign", "-inkey", keyfile, "-rawin", "-in", msg_path, "-out", sig_path],
            capture_output=True,
        )
        if r.returncode != 0:
            sys.exit("build_patch_manifest: openssl sign failed: " + r.stderr.decode(errors="replace")[:300])
        return base64.b64encode(Path(sig_path).read_bytes()).decode("ascii")


def strip_single_root(names: list[str]) -> str:
    """If every entry in a ZIP shares a single top-level folder prefix, return 'prefix/'."""
    roots = set()
    for name in names:
        if name.endswith("/"):
            continue
        parts = name.split("/", 1)
        if len(parts) == 2:
            roots.add(parts[0])
        else:
            return ""
    return (next(iter(roots)) + "/") if len(roots) == 1 else ""


def index_zip(zip_path: Path, out_gz: Path) -> tuple[dict, str, int]:
    """Scan a non-solid ZIP and emit a compact gzipped file index with exact local-header byte ranges."""
    entries = []
    with zipfile.ZipFile(zip_path, "r") as zf, zip_path.open("rb") as raw_f:
        infos = [i for i in zf.infolist() if not i.is_dir()]
        prefix = strip_single_root([i.filename for i in infos])
        for info in infos:
            if info.compress_type not in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED):
                sys.exit(f"build_patch_manifest: unsupported ZIP method {info.compress_type} for {info.filename}")
            rel = info.filename[len(prefix):] if prefix and info.filename.startswith(prefix) else info.filename
            rel = rel.replace("\\", "/")
            if not rel or rel.startswith("/") or ".." in rel.split("/"):
                sys.exit(f"build_patch_manifest: unsafe ZIP entry path: {info.filename}")

            # Verify Local File Header at header_offset and compute exact entry_bytes.
            raw_f.seek(info.header_offset)
            lh = raw_f.read(30)
            if len(lh) != 30 or struct.unpack("<I", lh[:4])[0] != 0x04034B50:
                sys.exit(f"build_patch_manifest: bad ZIP local header at {info.header_offset} for {rel}")
            name_len, extra_len = struct.unpack("<HH", lh[26:30])
            entry_bytes = 30 + name_len + extra_len + info.compress_size

            h = hashlib.sha256()
            raw_size = 0
            with zf.open(info, "r") as src:
                while True:
                    buf = src.read(1 << 20)
                    if not buf:
                        break
                    h.update(buf)
                    raw_size += len(buf)
            if raw_size != info.file_size:
                sys.exit(f"build_patch_manifest: size mismatch reading {rel}")

            posix_mode = (info.external_attr >> 16) & 0o777
            rec = {
                "p": rel,
                "h": h.hexdigest(),
                "s": raw_size,
                "o": info.header_offset,
                "c": info.compress_size,
                "e": entry_bytes,
                "m": info.compress_type,
            }
            if posix_mode:
                rec["x"] = posix_mode
            entries.append(rec)

    entries.sort(key=lambda r: r["p"])
    doc = {"schema": 1, "files": entries}
    payload = canonical_json(doc).encode("utf-8")
    out_gz.parent.mkdir(parents=True, exist_ok=True)
    with gzip.GzipFile(filename="", mode="wb", fileobj=out_gz.open("wb"), compresslevel=9, mtime=0) as gz:
        gz.write(payload)
    gz_sha, gz_size = sha256_file(out_gz)
    by_path = {e["p"]: e for e in entries}
    return by_path, gz_sha, gz_size


def extract_zip_member(zip_path: Path, target_rel: str, dest: Path) -> bool:
    with zipfile.ZipFile(zip_path, "r") as zf:
        infos = [i for i in zf.infolist() if not i.is_dir()]
        prefix = strip_single_root([i.filename for i in infos])
        for info in infos:
            rel = info.filename[len(prefix):] if prefix and info.filename.startswith(prefix) else info.filename
            if rel.replace("\\", "/") == target_rel:
                dest.parent.mkdir(parents=True, exist_ok=True)
                with zf.open(info, "r") as src, dest.open("wb") as out:
                    while True:
                        buf = src.read(1 << 20)
                        if not buf:
                            break
                        out.write(buf)
                return True
    return False


def summarize_changelog(notes_text: str, max_chars: int = 1000) -> str:
    """Extract clean plain-text changelog bullets suitable for viewer notification dialogs."""
    lines = []
    for raw in notes_text.splitlines():
        s = raw.strip()
        if not s or s.startswith("## "):
            continue
        # Strip markdown bold/backtick formatting.
        s = re.sub(r"`([^`]+)`", r"\1", s)
        s = re.sub(r"\*\*([^*]+)\*\*", r"\1", s)
        s = re.sub(r"^###\s+", "", s)
        lines.append(s)
    text = "\n".join(lines).strip()
    if len(text) > max_chars:
        text = text[: max_chars - 4].rstrip() + "\n..."
    return text


def cmd_build(args):
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    base_url = args.base_url.rstrip("/")
    if not HOST_OK.match(base_url + "/"):
        sys.exit(f"build_patch_manifest: base_url host not allowed: {base_url}")

    lane = args.lane
    if lane not in ("stable", "matcha"):
        sys.exit("build_patch_manifest: --lane must be stable or matcha")

    artifacts = {}
    downloads = {}
    patches = {}

    for spec in args.artifact or []:
        # key=path
        key, path_s = spec.split("=", 1)
        p = Path(path_s)
        sha, sz = sha256_file(p)
        url = f"{base_url}/{p.name}"
        artifacts[key] = {"name": p.name, "url": url, "sha256": sha, "size": sz}
        downloads[key] = url

    # Build per-platform file indexes + optional MZDIFF1 binary deltas.
    for pspec in args.patch_zip or []:
        # platform=zip_path=main_bin_rel
        parts = pspec.split("=", 2)
        if len(parts) != 3:
            sys.exit(f"build_patch_manifest: --patch-zip expects PLATFORM=ZIP=MAIN_BIN, got {pspec}")
        platform, zip_s, main_bin = parts
        zip_path = Path(zip_s)
        archive_sha, archive_size = sha256_file(zip_path)
        files_gz = out_dir / f"{zip_path.stem}.files.json.gz"
        by_path, files_sha, files_size = index_zip(zip_path, files_gz)

        deltas = []
        if args.diff_bin and args.prev_zip and main_bin in by_path:
            target_entry = by_path[main_bin]
            with tempfile.TemporaryDirectory(prefix="mochi-delta-") as tmp:
                tmp_p = Path(tmp)
                new_bin = tmp_p / "new.bin"
                if extract_zip_member(zip_path, main_bin, new_bin):
                    seen_from = set()
                    for prev_spec in args.prev_zip:
                        # platform=prev_tag=prev_zip_path
                        pp = prev_spec.split("=", 2)
                        if len(pp) != 3 or pp[0] != platform:
                            continue
                        _, prev_tag, prev_zip_s = pp
                        prev_zip = Path(prev_zip_s)
                        if not prev_zip.is_file():
                            continue
                        old_bin = tmp_p / f"old_{prev_tag}.bin"
                        if not extract_zip_member(prev_zip, main_bin, old_bin):
                            continue
                        from_sha, _ = sha256_file(old_bin)
                        if from_sha == target_entry["h"] or from_sha in seen_from:
                            continue
                        seen_from.add(from_sha)

                        safe_prev = re.sub(r"[^A-Za-z0-9._-]", "_", prev_tag.lstrip("v"))
                        patch_name = f"{zip_path.stem}_from_{safe_prev}.mzdiff"
                        patch_out = out_dir / patch_name
                        r = subprocess.run([args.diff_bin, str(old_bin), str(new_bin), str(patch_out)], capture_output=True, text=True)
                        if r.returncode != 0:
                            print(f"warning: mochi_diff failed for {prev_tag}: {r.stderr}", file=sys.stderr)
                            continue
                        if r.stdout.strip():
                            print(r.stdout.strip())
                        psha, psize = sha256_file(patch_out)
                        # Only keep binary delta if it is meaningfully smaller than the compressed file in the ZIP.
                        if psize < int(target_entry["c"] * 0.90):
                            deltas.append({
                                "path": main_bin,
                                "from_sha256": from_sha,
                                "to_sha256": target_entry["h"],
                                "url": f"{base_url}/{patch_name}",
                                "sha256": psha,
                                "size": psize,
                            })
                        else:
                            patch_out.unlink(missing_ok=True)
                            print(f"skipping delta from {prev_tag}: {psize} B >= 90% of ZIP entry {target_entry['c']} B")

        patches[platform] = {
            "archive_url": f"{base_url}/{zip_path.name}",
            "archive_sha256": archive_sha,
            "archive_size": archive_size,
            "files_url": f"{base_url}/{files_gz.name}",
            "files_sha256": files_sha,
            "files_size": files_size,
            "deltas": deltas,
        }

    notes_text = Path(args.notes_file).read_text(encoding="utf-8") if args.notes_file and Path(args.notes_file).is_file() else ""
    changelog = summarize_changelog(notes_text)

    manifest = {
        "schema": 2,
        "channel": lane,
        "version": args.version,
        "build": args.build,
        "issued": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "notes_url": args.notes_url,
        "changelog": changelog,
        "artifacts": artifacts,
        "patches": patches,
    }
    manifest_text = canonical_json(manifest)
    signature_b64 = sign_manifest_bytes(SIGN_PREFIX + manifest_text.encode("utf-8"))

    feed = {
        "build": args.build,
        "label": args.label,
        "lane": lane,
        "notes_url": args.notes_url,
        "changelog": changelog,
        "downloads": downloads,
    }
    if signature_b64:
        feed["update"] = {
            "manifest": manifest_text,
            "signature": signature_b64,
            "key_id": args.key_id,
        }
        (out_dir / "update-manifest.json").write_text(
            json.dumps(feed["update"], indent=2) + "\n", encoding="utf-8"
        )
    else:
        print("note: UPDATE_SIGNING_KEY not set; emitting unsigned feed (manual download + changelog only)")

    feed_files = [out_dir / f"update-{lane}.json"]
    if lane == "stable" and args.also_update_matcha:
        matcha_feed = dict(feed)
        matcha_feed["lane"] = "matcha"
        feed_files.append((out_dir / "update-matcha.json", matcha_feed))

    for item in feed_files:
        if isinstance(item, tuple):
            fp, doc = item
        else:
            fp, doc = item, feed
        fp.write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
        print(f"wrote {fp} (signed={'update' in doc}, patches={sorted(patches.keys())})")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("build", help="Index release ZIPs, generate MZDIFF1 deltas, sign manifest, and write lane feed(s)")
    p.add_argument("--version", required=True, help="SemVer display version, e.g. 1.9.1")
    p.add_argument("--build", required=True, help="4-part numeric build, e.g. 1.9.1.1")
    p.add_argument("--label", required=True, help="Human label, e.g. 1.9.1 or 1.9.2-matcha.1")
    p.add_argument("--lane", required=True, choices=("stable", "matcha"))
    p.add_argument("--base-url", required=True, help="Release download base URL (https://github.com/.../releases/download/vX.Y.Z)")
    p.add_argument("--notes-url", required=True, help="Release page URL")
    p.add_argument("--notes-file", default="", help="Markdown release notes file to extract changelog summary from")
    p.add_argument("--out-dir", required=True, help="Output directory for .files.json.gz, .mzdiff, and feed JSON")
    p.add_argument("--artifact", action="append", help="Full fallback artifact KEY=PATH (repeatable)")
    p.add_argument("--patch-zip", action="append", help="Non-solid release ZIP PLATFORM=ZIP_PATH=MAIN_BIN_REL (repeatable)")
    p.add_argument("--prev-zip", action="append", help="Previous release ZIP PLATFORM=PREV_TAG=PREV_ZIP_PATH (repeatable)")
    p.add_argument("--diff-bin", default="", help="Path to compiled mochi_diff executable")
    p.add_argument("--key-id", default="1")
    p.add_argument("--also-update-matcha", action="store_true", help="When building stable, also emit update-matcha.json")
    p.set_defaults(fn=cmd_build)

    args = ap.parse_args()
    args.fn(args)


if __name__ == "__main__":
    main()
