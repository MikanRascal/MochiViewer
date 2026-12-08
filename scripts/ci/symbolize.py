#!/usr/bin/env python3
"""Symbolize the stack frames of a Slipstream crash report (doc/debug-symbols.md).

  python3 -I scripts/ci/symbolize.py --store /srv/slipstream-symbols report.txt
  python3 -I scripts/ci/symbolize.py --store me@starswirl:/srv/slipstream-symbols --version 1.7.0.3 --channel beta crash.log
  python3 -I scripts/ci/symbolize.py --store DIR --sha 0123456789 - < stack.txt

Reads the report text (a file, or - for stdin), finds the build it came from, fetches that
build's symbols from the store (scripts/ci/symbols.py layout), and prints every input line, with
the frames in our modules followed by the resolved function / file:line (inlined callers
included). Lines it cannot resolve are printed as they came, with the reason.

Which build: --key (Linux GNU build-id, or Windows <PDB GUID><age>) is exact; otherwise a
"build-id:" line, "Build commit:" / git_sha, or --sha / --version found in the text picks it
(the commit is not unique when a tag was re-run: --key then chooses). --version takes a label
(1.7.0-beta.3) or X.Y.Z.N with --channel release|beta|jetstream.

Frame formats understood:
  Windows  "#3 SlipstreamViewer.exe+0x1a2b3c"           (module + RVA; also slwhisper.dll, SLPlugin.exe)
  Linux    "exe+0x1a2b3c", "<bin>(+0x1a2b3c) [0x...]", "<bin>(symbol+0x1c) [0x...]"
Frames other than the faulting one (#0 / the "pc" line) hold return addresses and are looked
up at address - 1, so a call at the end of a function is not credited to the next one.
Needs llvm-symbolizer (Windows PDBs need it; Linux can fall back to eu-addr2line) and zstd (or xz).
"""

import argparse
import base64
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile


def die(msg):
    print("symbolize: " + msg, file=sys.stderr)
    sys.exit(2)


def is_remote(store):
    return ":" in store and not os.path.exists(store)


# ---------------------------------------------------------------------------- store access

class Store:
    def __init__(self, store, cache):
        self.store, self.cache = store.rstrip("/"), cache
        self.remote = is_remote(store)
        os.makedirs(cache, exist_ok=True)

    def manifests(self):
        root = self.store
        if self.remote:
            root = os.path.join(self.cache, "manifests")
            os.makedirs(root, exist_ok=True)
            subprocess.run(["rsync", "-rt", "--include=*/", "--include=manifest-*.json", "--exclude=*",
                            self.store + "/", root + "/"], check=True)
        out = []
        for dirpath, _d, files in os.walk(root):
            for f in files:
                if f.startswith("manifest-") and f.endswith(".json"):
                    with open(os.path.join(dirpath, f)) as fh:
                        out.append((json.load(fh), os.path.relpath(dirpath, root)))
        return out

    def fetch(self, reldir, name, sha256=None):
        """Local path of one store file, decompressed when it is .zst / .xz (cached by name).

        sha256: the manifest's digest of the stored (compressed) file; a mismatch (a truncated
        upload) stops here instead of producing wrong frames."""
        dest = os.path.join(self.cache, "data", reldir, name)
        plain = re.sub(r"\.(zst|xz)$", "", dest)
        if os.path.exists(plain):
            return plain
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        if self.remote:
            subprocess.run(["rsync", "-t", "%s/%s/%s" % (self.store, reldir, name), dest], check=True)
        else:
            shutil.copyfile(os.path.join(self.store, reldir, name), dest)
        if sha256:
            h = hashlib.sha256()
            with open(dest, "rb") as fh:
                for chunk in iter(lambda: fh.read(1 << 20), b""):
                    h.update(chunk)
            if h.hexdigest() != sha256:
                os.unlink(dest)
                raise RuntimeError("%s: sha256 differs from the manifest (truncated or corrupt upload in the store)" % name)
        if dest.endswith(".zst"):
            subprocess.run(["zstd", "-q", "-d", "-f", "-o", plain, dest], check=True)
        elif dest.endswith(".xz"):
            with open(plain, "wb") as fh:
                subprocess.run(["xz", "-d", "-c", dest], check=True, stdout=fh)
        else:
            return dest
        os.unlink(dest)
        return plain


def prune_cache(cache, max_gb, keep):
    """Bound the decompressed-file cache: delete the least recently used files over max_gb."""
    files = []
    for dirpath, _d, names in os.walk(os.path.join(cache, "data")):
        for n in names:
            p = os.path.join(dirpath, n)
            if p not in keep:
                st = os.stat(p)
                files.append((st.st_atime, st.st_size, p))
    total = sum(f[1] for f in files) + sum(os.path.getsize(p) for p in keep if os.path.exists(p))
    for _at, size, p in sorted(files):
        if total <= max_gb * 1e9:
            break
        os.unlink(p)
        total -= size


# ---------------------------------------------------------------------------- build selection

def pick_build(manifests, text, args):
    """Candidates (newest first) of (manifest, reldir) for the report."""
    key = (args.key or "").strip()
    sha = (args.sha or "").strip().lower()
    if not key:
        m = re.search(r"build-id:\s*([0-9a-fA-F]{8,})", text)
        if m:
            key = m.group(1)
    if not sha:
        m = re.search(r"(?:Build commit:|git_sha\W+)\s*([0-9a-f]{7,40})", text)
        if m:
            sha = m.group(1).lower()
    out = []
    if key:
        k = key.lower()
        out = [(m, d) for m, d in manifests if any(mod["key"].lower() == k for mod in m["modules"])]
        if not out and not args.allow_mismatch:
            # Falling back to the same version or commit could be a different link of the
            # binary: plausible-looking but wrong frames. Say so instead.
            die("no build with key %s in the store (not archived, or pruned). Pass --allow-mismatch to try "
                "the version / commit instead (frames may be WRONG)" % key)
    if not out and args.version:
        v = args.version.lstrip("v")
        for m, d in manifests:
            full = "%s.%s" % (m["version"], m["build"])
            if m["label"] == v or (full == v and (not args.channel or args.channel.lower() in m["channel"].lower())):
                out.append((m, d))
    if not out and sha:
        out = [(m, d) for m, d in manifests if m["sha"].startswith(sha) or sha.startswith(m["sha"][:len(sha)])]
    out.sort(key=lambda x: x[0]["created"], reverse=True)
    return out


# ---------------------------------------------------------------------------- frames

WIN_FRAME = re.compile(r"(?<![\w.\-])(?P<mod>[\w.\-]+\.(?:exe|dll))\+0x(?P<off>[0-9a-fA-F]+)")
LIN_EXE = re.compile(r"(?<![\w.\-])exe\+0x(?P<off>[0-9a-fA-F]+)")
LIN_BT = re.compile(r"(?P<mod>[\w.\-]+)\((?P<sym>[^()+\s]*)\+0x(?P<off>[0-9a-fA-F]+)\)")


def find_refs(line, platform, modules):
    """[(module dict, offset, sym or None)] for the frames in our modules on this line."""
    by_name = {}
    for mod in modules:
        by_name[os.path.basename(mod["packaged_as"]).lower()] = mod
    main = next((m for m in modules if m["main"]), modules[0])
    refs = []
    if platform == "windows":
        for m in WIN_FRAME.finditer(line):
            mod = by_name.get(m.group("mod").lower())
            if mod:
                refs.append((mod, int(m.group("off"), 16), None))
    else:
        for m in LIN_EXE.finditer(line):
            refs.append((main, int(m.group("off"), 16), None))
        for m in LIN_BT.finditer(line):
            mod = by_name.get(m.group("mod").lower())
            if mod:
                refs.append((mod, int(m.group("off"), 16), m.group("sym") or None))
    return refs


def is_exact_frame(line, platform):
    if platform == "windows":
        return re.match(r"\s*#0\b", line) is not None or re.search(r"\bat [\w.\-]+\+0x", line) is not None
    return re.match(r"pc\s", line) is not None


# ---------------------------------------------------------------------------- symbolizers

def make_pe_stub(stub, path):
    """Recreate the image llvm-symbolizer needs next to a PDB: headers + RSDS, rest sparse."""
    with open(path, "wb") as fh:
        fh.write(base64.b64decode(stub["headers_b64"]))
        fh.seek(stub["rsds_offset"])
        fh.write(base64.b64decode(stub["rsds_b64"]))
        fh.truncate(stub["file_size"])


def llvm_symbolize(binary, addrs, pdb=None):
    cmd = ["llvm-symbolizer", "--inlining", "--demangle"]
    if pdb:
        cmd += ["--pdb=" + pdb, "--relative-address"]
    cmd += ["-e", binary]
    res = subprocess.run(cmd, input="\n".join("0x%x" % a for a in addrs) + "\n", capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(res.stderr.strip() or "llvm-symbolizer failed")
    blocks = res.stdout.rstrip("\n").split("\n\n")
    results = []
    for blk in blocks[:len(addrs)]:
        lines = blk.split("\n")
        frames = [(lines[i], lines[i + 1] if i + 1 < len(lines) else "") for i in range(0, len(lines), 2)]
        results.append(frames)
    while len(results) < len(addrs):
        results.append([])
    return results


def eu_symbolize(binary, addrs):
    """Fallback for Linux when llvm-symbolizer is missing: eu-addr2line (-i inlines, -C demangle)."""
    results = []
    for a in addrs:
        res = subprocess.run(["eu-addr2line", "-e", binary, "-f", "-C", "-i", "0x%x" % a],
                             capture_output=True, text=True)
        lines = res.stdout.strip().split("\n") if res.stdout.strip() else []
        # "callee inlined at FILE:L:C in caller" -> "callee"; the file:line on the next line is the callee's.
        results.append([(re.sub(r" inlined at .*", "", lines[i]), lines[i + 1] if i + 1 < len(lines) else "")
                        for i in range(0, len(lines), 2)])
    return results


def symbol_table(debug):
    """name -> address of defined symbols in the .debug file (for "(symbol+0x..)" frames)."""
    out = {}
    res = subprocess.run(["nm", "--defined-only", debug], capture_output=True, text=True)
    for ln in res.stdout.splitlines():
        parts = ln.split()
        if len(parts) == 3:
            out.setdefault(parts[2], int(parts[0], 16))
    return out


def unresolved(frames):
    return not frames or all(fn in ("??", "") for fn, _ in frames)


# ---------------------------------------------------------------------------- main

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("report", help="report / log text file, or - for stdin")
    ap.add_argument("--store", default=os.environ.get("SLIPSTREAM_SYMBOLS", ""),
                    help="symbol store: a directory, or host:path (rsync). Default $SLIPSTREAM_SYMBOLS")
    ap.add_argument("--cache", default=os.path.expanduser("~/.cache/slipstream-symbols"))
    ap.add_argument("--platform", choices=("auto", "linux", "windows"), default="auto")
    ap.add_argument("--key", default="", help="GNU build-id (Linux) or PDB GUID+age (Windows)")
    ap.add_argument("--sha", default="")
    ap.add_argument("--allow-mismatch", action="store_true",
                    help="when the report's build key is not in the store, fall back to --version / commit")
    ap.add_argument("--cache-gb", type=float, default=8, help="cap for the decompressed-file cache (default 8)")
    ap.add_argument("--version", default="", help="label (1.7.0-beta.3) or X.Y.Z.N")
    ap.add_argument("--channel", default="", help="release | beta | jetstream (with X.Y.Z.N)")
    args = ap.parse_args()
    if not args.store:
        die("no symbol store: pass --store DIR|host:path or set SLIPSTREAM_SYMBOLS")
    text = sys.stdin.read() if args.report == "-" else open(args.report, errors="replace").read()
    lines = text.splitlines()

    store = Store(args.store, args.cache)
    manifests = store.manifests()
    plat = args.platform
    if plat == "auto":
        plat = "windows" if WIN_FRAME.search(text) and not re.search(r"build-id:", text) else "linux"
    cands = pick_build([x for x in manifests if x[0]["platform"] == plat], text, args)
    if not cands:
        die("no matching %s build in the store (give --key, --sha or --version; have %d manifest(s))"
            % (plat, len(manifests)))
    manifest, reldir = cands[0]
    if len(cands) > 1:
        print("symbolize: %d builds match; using the newest (%s, created %s). Pick another with --key: %s"
              % (len(cands), manifest["label"], manifest["created"],
                 ", ".join(c[0]["modules"][0]["key"] for c in cands)), file=sys.stderr)
    print("# symbols: %s %s (%s) commit %s, %s" % (manifest["channel"], manifest["label"], plat,
                                                   manifest["sha"][:10], manifest["created"]))

    modules = manifest["modules"]
    # Gather the addresses per module, then symbolize each module once.
    line_refs = []
    for ln in lines:
        refs = find_refs(ln, plat, modules)
        exact = is_exact_frame(ln, plat)
        line_refs.append([(mod, off, sym, exact) for mod, off, sym in refs])
    tmp = tempfile.mkdtemp(prefix="symbolize-")
    results = {}  # (module name, address) -> frames or Exception text
    try:
        for mod in modules:
            addrs = set()
            tables = {}
            for refs in line_refs:
                for m, off, sym, exact in refs:
                    if m is not mod:
                        continue
                    base = off
                    if sym:
                        if "sym" not in tables:
                            tables["sym"] = symbol_table(store.fetch(reldir, mod["file"], mod["sha256"]))
                        if sym not in tables["sym"]:
                            continue  # reported per line below
                        base = tables["sym"][sym] + off
                    addrs.add(base if exact else max(base - 1, 0))
            if not addrs:
                continue
            ordered = sorted(addrs)
            try:
                data = store.fetch(reldir, mod["file"], mod["sha256"])
                if plat == "windows":
                    stub = os.path.join(tmp, mod["name"])
                    make_pe_stub(mod["pe_stub"], stub)
                    frames = llvm_symbolize(stub, ordered, pdb=data)
                elif shutil.which("llvm-symbolizer"):
                    frames = llvm_symbolize(data, ordered)
                else:
                    frames = eu_symbolize(data, ordered)
                for a, f in zip(ordered, frames):
                    results[(mod["name"], a)] = f
            except (RuntimeError, OSError, subprocess.CalledProcessError) as err:
                for a in ordered:
                    results[(mod["name"], a)] = "%s: %s" % (mod["name"], err)
        # Print the report with the resolved frames under each line.
        tables = {}
        for ln, refs in zip(lines, line_refs):
            print(ln)
            for mod, off, sym, exact in refs:
                base = off
                if sym:
                    tbl = tables.setdefault(mod["name"], symbol_table(store.fetch(reldir, mod["file"], mod["sha256"])))
                    if sym not in tbl:
                        print("      -> unresolved: symbol %s not in the debug file" % sym)
                        continue
                    base = tbl[sym] + off
                addr = base if exact else max(base - 1, 0)
                frames = results.get((mod["name"], addr))
                if isinstance(frames, str) or unresolved(frames):
                    print("      -> unresolved: %s" % (frames if isinstance(frames, str) else "no debug info at %s+0x%x" % (mod["name"], addr)))
                    continue
                for i, (fn, loc) in enumerate(frames):
                    print("      %s %s  [%s]" % ("->" if i == 0 else "inlined by", fn, loc))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
        used = {os.path.join(store.cache, "data", reldir, re.sub(r"\.(zst|xz)$", "", m["file"])) for m in modules}
        prune_cache(store.cache, args.cache_gb, used)
    return 0


if __name__ == "__main__":
    sys.exit(main())
