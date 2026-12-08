#!/usr/bin/env python3
"""Release debug-symbol archive: collect, upload, list and prune (doc/debug-symbols.md).

  symbols.py collect linux   --package DIR --build-dir DIR --out DIR  <identity args>
  symbols.py collect windows --package DIR --build-dir DIR --out DIR  <identity args>
  symbols.py upload  --src DIR [--key FILE] [--target USER@HOST:]
  symbols.py list    --root DIR
  symbols.py prune   --root DIR [--jetstream-days 21] [--test-days 3] [--budget-gb 60] [--dry-run]

Identity args (all from scripts/ci/version.sh output): --kind release|beta|jetstream|test
--label --version --build --channel --tag --sha.

Store layout (a private directory on the store host, never a public release asset):

  <root>/<class>/<label>/<sha10>/<platform>/manifest-<key16>.json
  <root>/<class>/<label>/<sha10>/<platform>/<module>-<key>.debug.zst      (Linux)
  <root>/<class>/<label>/<sha10>/<platform>/<module>-<key>.pdb.zst        (Windows)

  class  release (kind release|beta: kept forever), jetstream, test (ci-* dry runs)
  label  scripts/ci/version.sh LABEL: 1.7.0, 1.7.0-beta.3, 1.7.0-jetstream.12
  key    Linux: GNU build-id (hex).  Windows: PDB GUID (32 upper hex) + age (hex), the
         symbol-server key of the PE's CodeView record.

A re-run or a moved tag adds files (new key); nothing is overwritten (rsync --ignore-existing).
Only the standard library plus the zstd (or xz), objcopy and readelf tools are used.
"""

import argparse
import base64
import datetime
import hashlib
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

SCHEMA = 1
KIND_CLASS = {"release": "release", "beta": "release", "jetstream": "jetstream", "test": "test"}

# Linux modules we archive: packaged name -> module name. The packaged copy is stripped;
# the unstripped build output with the same GNU build-id is where the debug info comes from.
LINUX_MODULES = {
    "do-not-directly-run-slipstream-bin": ("slipstream-bin", "slipstream-bin"),
    "SLPlugin": ("SLPlugin", "SLPlugin"),
    "libslwhisper.so": ("slwhisper", "libslwhisper.so"),
}


def warn(msg):
    print("::warning::symbols: " + msg, flush=True)


def run(cmd, **kw):
    return subprocess.run(cmd, check=True, **kw)


def have(tool):
    return shutil.which(tool) is not None


# ---------------------------------------------------------------------------- compression

def compress(src, dest_base):
    """Compress src to dest_base + '.zst' (or '.xz' without zstd); returns the path."""
    if have("zstd"):
        out = dest_base + ".zst"
        run(["zstd", "-q", "-T0", "-10", "-f", "-o", out, src])
    elif have("xz"):
        out = dest_base + ".xz"
        with open(out, "wb") as fh:
            run(["xz", "-T0", "-6", "-c", src], stdout=fh)
    else:
        raise RuntimeError("neither zstd nor xz is installed")
    return out


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


# ---------------------------------------------------------------------------- ELF

def elf_build_id(path):
    try:
        out = subprocess.run(["readelf", "-n", path], check=True, capture_output=True, text=True).stdout
    except (OSError, subprocess.CalledProcessError):
        return None
    m = re.search(r"Build ID:\s*([0-9a-fA-F]+)", out)
    return m.group(1).lower() if m else None


def objcopy_debug(src, dest):
    # zstd needs binutils >= 2.40; fall back to zlib, then uncompressed (as viewer_manifest.py does).
    for opt in (["--compress-debug-sections=zstd"], ["--compress-debug-sections=zlib"], []):
        if subprocess.call(["objcopy", "--only-keep-debug"] + opt + [src, dest], stderr=subprocess.DEVNULL) == 0:
            return True
    return False


def find_files(root, name):
    for dirpath, _dirs, files in os.walk(root):
        if name in files:
            yield os.path.join(dirpath, name)


# ---------------------------------------------------------------------------- PE / PDB

def guid_key(guid_bytes, age):
    d1, d2, d3 = struct.unpack("<IHH", guid_bytes[:8])
    return "%08X%04X%04X%s%X" % (d1, d2, d3, guid_bytes[8:].hex().upper(), age)


def pe_codeview(path):
    """CodeView (RSDS) record of a PE: dict(guid, age, pdb_name, key, stub) or None.

    stub = what llvm-symbolizer needs of the image next to the PDB: the PE headers and
    the RSDS record at their file offsets (the rest of the image is not needed).
    """
    with open(path, "rb") as fh:
        head = fh.read(4096)
        if head[:2] != b"MZ":
            return None
        pe = struct.unpack_from("<I", head, 0x3C)[0]
        if pe + 24 > len(head) or head[pe:pe + 4] != b"PE\0\0":
            return None
        opt = pe + 24
        if struct.unpack_from("<H", head, opt)[0] != 0x20B:  # PE32+ only (x64)
            return None
        size_of_headers = struct.unpack_from("<I", head, opt + 60)[0]
        dbg_rva, dbg_size = struct.unpack_from("<II", head, opt + 112 + 6 * 8)
        if not dbg_rva or not dbg_size:
            return None
        nsec = struct.unpack_from("<H", head, pe + 6)[0]
        optsz = struct.unpack_from("<H", head, pe + 20)[0]
        fh.seek(0)
        headers = fh.read(size_of_headers)
        sections = []
        for i in range(nsec):
            o = pe + 24 + optsz + 40 * i
            vsize, vaddr, rawsize, rawptr = struct.unpack_from("<IIII", headers, o + 8)
            sections.append((vaddr, max(vsize, rawsize), rawptr))
        dir_off = None
        for vaddr, size, rawptr in sections:
            if vaddr <= dbg_rva < vaddr + size:
                dir_off = rawptr + (dbg_rva - vaddr)
                break
        if dir_off is None:
            return None
        fh.seek(dir_off)
        raw = fh.read(dbg_size)
        for i in range(len(raw) // 28):
            _ch, _ts, _maj, _min, typ, size, _rva, ptr = struct.unpack_from("<IIHHIIII", raw, i * 28)
            if typ != 2 or size < 24:  # IMAGE_DEBUG_TYPE_CODEVIEW
                continue
            fh.seek(ptr)
            rsds = fh.read(size)
            if rsds[:4] != b"RSDS":
                continue
            age = struct.unpack_from("<I", rsds, 20)[0]
            name = rsds[24:].split(b"\0", 1)[0].decode("utf-8", "replace")
            fh.seek(0, 2)
            return {
                "guid": rsds[4:20].hex(),
                "age": age,
                "pdb_name": name,
                "key": guid_key(rsds[4:20], age),
                "stub": {
                    "file_size": fh.tell(),
                    "headers_b64": base64.b64encode(headers).decode(),
                    "rsds_offset": ptr,
                    "rsds_b64": base64.b64encode(rsds).decode(),
                },
            }
    return None


def pdb_guid_age(path):
    """(guid bytes, age) from the PDB info stream (MSF 7.00), reading only a few blocks."""
    with open(path, "rb") as fh:
        sb = fh.read(56)
        if sb[:29] != b"Microsoft C/C++ MSF 7.00\r\n\x1aDS":
            return None
        bs, _free, _nblocks, dir_bytes, _unk, map_addr = struct.unpack_from("<6I", sb, 32)

        def blocks(ids):
            out = bytearray()
            for b in ids:
                fh.seek(b * bs)
                out += fh.read(bs)
            return bytes(out)

        nmap = math.ceil(dir_bytes / bs)
        fh.seek(map_addr * bs)
        dir_ids = struct.unpack("<%dI" % nmap, fh.read(4 * nmap))
        d = blocks(dir_ids)[:dir_bytes]
        nstreams = struct.unpack_from("<I", d, 0)[0]
        sizes = struct.unpack_from("<%dI" % nstreams, d, 4)
        pos = 4 + 4 * nstreams
        for i, size in enumerate(sizes):
            n = 0 if size == 0xFFFFFFFF else math.ceil(size / bs)
            ids = struct.unpack_from("<%dI" % n, d, pos)
            pos += 4 * n
            if i == 1:
                info = blocks(ids[:1])
                _ver, _sig, age = struct.unpack_from("<III", info, 0)
                return info[12:28], age
    return None


# ---------------------------------------------------------------------------- collect

def class_of(args):
    return KIND_CLASS.get(args.kind, "test")


def platform_dir(args, platform):
    return os.path.join(args.out, class_of(args), args.label, args.sha[:10], platform)


def write_manifest(args, platform, modules):
    d = platform_dir(args, platform)
    main = next((m for m in modules if m["main"]), modules[0])
    manifest = {
        "schema": SCHEMA,
        "platform": platform,
        "class": class_of(args),
        "kind": args.kind,
        "label": args.label,
        "version": args.version,
        "build": args.build,
        "channel": args.channel,
        "tag": args.tag,
        "sha": args.sha,
        "created": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "modules": modules,
    }
    path = os.path.join(d, "manifest-%s.json" % main["key"][:16])
    with open(path, "w") as fh:
        json.dump(manifest, fh, indent=2, sort_keys=True)
        fh.write("\n")
    total = sum(m["bytes"] for m in modules)
    print("symbols: %s: %d module(s), %.1f MB -> %s" % (platform, len(modules), total / 1e6, path))


def collect_linux(args):
    pkg, build = os.path.abspath(args.package), os.path.abspath(args.build_dir)
    d = platform_dir(args, "linux")
    os.makedirs(d, exist_ok=True)
    modules, missing, seen = [], [], set()
    for sub in ("bin", "lib"):
        for dirpath, _dirs, files in os.walk(os.path.join(pkg, sub)):
            for fname in sorted(files):
                if fname not in LINUX_MODULES:
                    continue
                packaged = os.path.join(dirpath, fname)
                name, build_name = LINUX_MODULES[fname]
                seen.add(fname)
                key = elf_build_id(packaged)
                if not key:
                    missing.append("%s: packaged binary has no GNU build-id" % name)
                    continue
                dest = os.path.join(d, "%s-%s.debug" % (name, key))
                with tempfile.TemporaryDirectory(prefix="symbols-") as tmp:
                    debug = None
                    # The archive viewer_manifest.py made at packaging time (slipstream-bin).
                    arch = os.path.join(build, "symbols", ".build-id", key[:2], key[2:] + ".debug")
                    if os.path.isfile(arch):
                        debug = arch
                    else:
                        for cand in find_files(build, build_name):
                            if "/packages/" in cand or "/packaged/" in cand:
                                continue
                            if elf_build_id(cand) == key:
                                debug = os.path.join(tmp, "x.debug")
                                if not objcopy_debug(cand, debug):
                                    debug = None
                                break
                    if not debug:
                        missing.append("%s: no unstripped build output with build-id %s" % (name, key))
                        continue
                    out = compress(debug, dest)
                modules.append({
                    "name": name, "packaged_as": os.path.relpath(packaged, pkg), "main": name == "slipstream-bin",
                    "key": key, "file": os.path.basename(out), "bytes": os.path.getsize(out), "sha256": sha256_file(out),
                })
    for fname in sorted(set(LINUX_MODULES) - seen):
        missing.append("%s is not in the package (renamed or dropped? update LINUX_MODULES)" % fname)
    if any(m["main"] for m in modules):
        write_manifest(args, "linux", modules)
    for msg in missing:
        warn(msg)
    # The main binary is the one a crash report names: without it the collection failed.
    return 0 if any(m["main"] for m in modules) else 1


def collect_windows(args):
    pkg, build = os.path.abspath(args.package), os.path.abspath(args.build_dir)
    d = platform_dir(args, "windows")
    os.makedirs(d, exist_ok=True)
    pdbs = {}
    for dirpath, dirs, files in os.walk(build):
        dirs[:] = [x for x in dirs if x not in ("packages", "package")]  # 3p packages and the staged tree
        for fname in files:
            if fname.lower().endswith(".pdb"):
                path = os.path.join(dirpath, fname)
                try:
                    ident = pdb_guid_age(path)
                except (OSError, ValueError, struct.error) as err:
                    warn("unreadable PDB %s: %s" % (path, err))
                    continue
                if ident:
                    pdbs.setdefault(ident[0].hex(), []).append((path, ident[1]))
    modules, missing, skipped = [], [], 0
    for dirpath, _dirs, files in os.walk(pkg):
        for fname in sorted(files):
            if not fname.lower().endswith((".exe", ".dll")):
                continue
            path = os.path.join(dirpath, fname)
            try:
                cv = pe_codeview(path)
            except (OSError, ValueError, struct.error) as err:
                warn("unreadable image %s: %s" % (path, err))
                cv = None
            if not cv:
                skipped += 1
                continue
            hits = pdbs.get(cv["guid"])
            if not hits:
                skipped += 1  # a third-party module (its PDB is not in our build tree)
                continue
            pdb = hits[0][0]
            rel = os.path.relpath(path, pkg)
            name = os.path.basename(path)
            base = os.path.join(d, "%s-%s.pdb" % (name, cv["key"]))
            out = compress(pdb, base)
            modules.append({
                "name": name, "packaged_as": rel.replace(os.sep, "/"), "main": os.path.dirname(rel) == "" and name.lower().endswith(".exe") and name.lower() != "slplugin.exe",
                "key": cv["key"], "guid": cv["guid"], "age": cv["age"], "pdb_name": cv["pdb_name"],
                "file": os.path.basename(out), "bytes": os.path.getsize(out), "sha256": sha256_file(out),
                "pe_stub": cv["stub"],
            })
    if not any(m["main"] for m in modules):
        missing.append("no shipped .exe has a matching PDB under %s (is /DEBUG on? did the link emit the PDB?)" % build)
    else:
        write_manifest(args, "windows", modules)
    print("symbols: windows: %d module(s) with a PDB, %d without (third-party or no CodeView)" % (len(modules), skipped))
    for msg in missing:
        warn(msg)
    return 0 if any(m["main"] for m in modules) else 1


def cmd_collect(args):
    for field in ("kind", "label", "sha"):
        if not getattr(args, field):
            sys.exit("collect: --%s is required" % field)
    if args.out and os.path.isdir(args.out) and args.clean:
        shutil.rmtree(args.out)
    fn = collect_linux if args.platform == "linux" else collect_windows
    return fn(args)


# ---------------------------------------------------------------------------- upload

def cmd_upload(args):
    """rsync the collected tree to the store host. Never hangs the job: every step is bounded."""
    key = args.key or os.environ.get("SYMBOLS_DEPLOY_KEY", "")
    target = args.target or os.environ.get("SYMBOLS_DEPLOY_TARGET", "")
    if not key or not os.path.isfile(key):
        warn("deploy key %r missing: symbols NOT uploaded (one-time setup: doc/debug-symbols.md)" % key)
        return 0
    if not target:
        warn("no SYMBOLS_DEPLOY_TARGET: symbols NOT uploaded")
        return 0
    if not os.path.isdir(args.src) or not os.listdir(args.src):
        warn("nothing collected under %s: nothing to upload" % args.src)
        return 1
    ssh = ("ssh -i %s -o BatchMode=yes -o IdentitiesOnly=yes -o ConnectTimeout=20 "
           "-o ServerAliveInterval=15 -o ServerAliveCountMax=4 -o StrictHostKeyChecking=accept-new" % key)
    cmd = ["timeout", "--kill-after=30", str(args.timeout), "rsync", "-rt", "--ignore-existing",
           "--timeout=120", "--chmod=D750,F640", "-e", ssh, args.src.rstrip("/") + "/", target]
    rc = subprocess.call(cmd)
    if rc != 0:
        print("::error::symbols: upload to the symbol store FAILED (rsync rc=%d). The release is not affected; "
              "re-run this step, or upload %s by hand." % (rc, args.src), flush=True)
        return rc
    print("symbols: uploaded %s -> %s" % (args.src, target))
    return 0


# ---------------------------------------------------------------------------- store: list / prune

def iter_builds(root):
    """Yield (class, label, sha10, path, created_epoch, bytes) for every build dir in the store."""
    for cls in sorted(os.listdir(root)) if os.path.isdir(root) else []:
        cdir = os.path.join(root, cls)
        if not os.path.isdir(cdir):
            continue
        for label in sorted(os.listdir(cdir)):
            for sha in sorted(os.listdir(os.path.join(cdir, label))):
                path = os.path.join(cdir, label, sha)
                if not os.path.isdir(path):
                    continue
                created, size = None, 0
                for dirpath, _d, files in os.walk(path):
                    for f in files:
                        fp = os.path.join(dirpath, f)
                        size += os.path.getsize(fp)
                        if f.startswith("manifest-") and f.endswith(".json"):
                            try:
                                with open(fp) as fh:
                                    c = json.load(fh)["created"]
                                t = datetime.datetime.strptime(c, "%Y-%m-%dT%H:%M:%SZ").replace(
                                    tzinfo=datetime.timezone.utc).timestamp()
                            except (ValueError, KeyError, OSError):
                                t = os.path.getmtime(fp)
                            created = t if created is None else min(created, t)
                yield cls, label, sha, path, created if created is not None else os.path.getmtime(path), size


def cmd_list(args):
    for cls, label, sha, _path, created, size in sorted(iter_builds(args.root), key=lambda b: (b[0], b[4])):
        when = datetime.datetime.fromtimestamp(created, datetime.timezone.utc).strftime("%Y-%m-%d %H:%M")
        print("%-9s %-24s %s  %s  %8.1f MB" % (cls, label, sha, when, size / 1e6))
    return 0


def cmd_prune(args):
    """Retention: release/ is never touched. jetstream/ and test/ builds older than their age
    limit go; then, if those two classes still exceed the budget, the oldest go until they fit."""
    now = datetime.datetime.now(datetime.timezone.utc).timestamp()
    limits = {"jetstream": args.jetstream_days * 86400, "test": args.test_days * 86400}
    victims, kept = [], []
    for b in iter_builds(args.root):
        cls = b[0]
        if cls not in limits:
            continue
        (victims if now - b[4] > limits[cls] else kept).append((b, "older than %g days" % (limits[cls] / 86400)))
    kept.sort(key=lambda x: x[0][4])  # oldest first
    total = sum(b[5] for b, _ in kept)
    budget = args.budget_gb * 1e9
    while kept and total > budget:
        b, _ = kept.pop(0)
        total -= b[5]
        victims.append((b, "over the %g GB budget" % args.budget_gb))
    for b, why in victims:
        print("%s %s/%s/%s (%.1f MB): %s" % ("would prune" if args.dry_run else "pruning", b[0], b[1], b[2], b[5] / 1e6, why))
        if not args.dry_run:
            shutil.rmtree(b[3])
            parent = os.path.dirname(b[3])
            if not os.listdir(parent):
                os.rmdir(parent)
    print("symbols prune: %d build(s) removed, jetstream+test now %.1f GB of %g GB budget"
          % (len(victims), total / 1e9, args.budget_gb))
    return 0


# ---------------------------------------------------------------------------- main

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    c = sub.add_parser("collect")
    c.add_argument("platform", choices=("linux", "windows"))
    c.add_argument("--package", required=True, help="packaged tree (Linux: .../packaged; Windows: the staged Slipstream_win64)")
    c.add_argument("--build-dir", required=True)
    c.add_argument("--out", required=True)
    c.add_argument("--clean", action="store_true", help="empty --out first")
    for f in ("kind", "label", "version", "build", "channel", "tag", "sha"):
        c.add_argument("--" + f, default="")
    c.set_defaults(fn=cmd_collect)

    u = sub.add_parser("upload")
    u.add_argument("--src", required=True)
    u.add_argument("--key", default="")
    u.add_argument("--target", default="")
    u.add_argument("--timeout", type=int, default=1200, help="seconds before rsync is killed")
    u.set_defaults(fn=cmd_upload)

    ls = sub.add_parser("list")
    ls.add_argument("--root", required=True)
    ls.set_defaults(fn=cmd_list)

    p = sub.add_parser("prune")
    p.add_argument("--root", required=True)
    p.add_argument("--jetstream-days", type=float, default=21)
    p.add_argument("--test-days", type=float, default=3)
    p.add_argument("--budget-gb", type=float, default=60)
    p.add_argument("--dry-run", action="store_true")
    p.set_defaults(fn=cmd_prune)

    args = ap.parse_args()
    return args.fn(args)


if __name__ == "__main__":
    sys.exit(main())
