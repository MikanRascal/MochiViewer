# Debug symbols for release builds

Every `v*` and `jetstream-*` release build archives the debug info that a crash report needs to
be turned back into function names and source lines, in a **private** store (never a public
release asset: the files are large and describe our code). `ci-*` dry runs archive too, into a
class that is pruned after 3 days, so the pipeline can be tested.

| Platform | Kept | Key a crash identifies it by |
| --- | --- | --- |
| Linux | `.debug` file per shipped binary (`slipstream-bin`, `SLPlugin`, `libslwhisper.so`): `objcopy --only-keep-debug`, the file `viewer_manifest.py` (`archive_debug_symbols`) already makes for the viewer | GNU build-id, printed in the fatal-signal header (`*** build-id: ...`) |
| Windows | PDB of every shipped exe / DLL that has one (viewer exe, `SLPlugin.exe`, `slwhisper.dll`), found by the GUID in the image's CodeView record, plus a small PE-header stub so `llvm-symbolizer` can use the PDB without the 270 MB exe | the build: `Build commit:` / `git_sha` plus the version (the `#Crash#` line carries `module.exe+0xRVA`) |

The Windows crash line does not carry the PDB GUID, so the build is found from the commit and
version that every Report Bug and startup log already carries (`Build commit: <sha10>`,
`git_sha`, `Version`). If a tag is re-run on the same commit the store holds both builds and
`symbolize.py` lists their keys so you can choose. A report that names a Linux build-id the store
does not hold stops with an error (`--allow-mismatch` falls back to version / commit; frames from
a different link of the binary can be wrong).

## Sizes (measured where it says so)

| What | Size |
| --- | --- |
| Linux `slipstream-bin.debug`, full `-g -gdwarf64` | about 1.3 GB (3.5 GB raw, zstd-compressed sections; `viewer_manifest.py` figure) |
| Linux, `-g1` | est. 0.3-0.4 GB (a toy TU measured 4.3x smaller; not measured on the real tree) |
| Windows `viewer.pdb` | 659 MB raw, 115 MB with `zstd -10` (measured on the Nov 19 build) |
| One build now | about 1.45 GB (Linux + Windows) |
| One build with `make DEBUG_LEVEL=1` | about 0.45 GB |

`-g1` keeps function names, file:line tables and inlined-call chains (checked: identical
`llvm-symbolizer --inlining` output to full `-g` on a test binary) and drops local variables
and types, so `gdb` on a core file loses variable values. It is **off by default**; turn it on
for CI by adding `DEBUG_LEVEL=1` to the `make build` line in `release.yml` (one full rebuild on
the persistent tree, since the flags change).

## Store

A directory on starswirl, `/srv/slipstream-symbols`, reached over the same kind of rsync-only
deploy key as the apt, pacman and Flatpak repos. It is not served by nginx.

```
<root>/<class>/<label>/<sha10>/<platform>/manifest-<key16>.json
<root>/<class>/<label>/<sha10>/<platform>/<module>-<key>.debug.zst      Linux
<root>/<class>/<label>/<sha10>/<platform>/<module>-<key>.pdb.zst        Windows
```

`class` is `release` (final and beta tags), `jetstream` or `test`. `label` is the
`scripts/ci/version.sh` label (`1.7.0`, `1.7.0-beta.3`, `1.7.0-jetstream.12`). Uploads use
`rsync --ignore-existing`: a re-run or a moved tag adds files, it never overwrites.

Retention (`symbols.py prune`, run by a daily timer on the store host):

* `release/`: kept forever. About 6 GB per release cycle (three betas and the final) at full `-g`.
* `jetstream/`: 21 days.
* `test/`: 3 days.
* Budget: `jetstream` + `test` together are held to 60 GB; if they exceed it the oldest builds go
  first. At full `-g` and four Jetstreams a day the budget binds after about 10 days (about 41
  builds); with `DEBUG_LEVEL=1` the 21 days fit in about 38 GB.

## CI flow

`release.yml`, `build` and `windows` jobs, last step: **Archive debug symbols (private store)**.

* Runs only after the build, package and release publish steps succeeded, on `v*`, `jetstream-*`
  and `ci-*` tags.
* `continue-on-error`, a 30 minute step timeout, and the transfer is wrapped in `timeout` with
  ssh `BatchMode`, `ConnectTimeout` and rsync `--timeout`: it cannot block or fail the release.
  A failure prints `::error::` / `::warning::` lines in the job log (collection failure, upload
  failure, missing deploy key, a binary whose debug info is missing).
* `scripts/ci/symbols.py collect` builds a local staging tree and a manifest per platform;
  `scripts/ci/symbols.py upload` rsyncs it. Re-run the step to retry.

## Symbolizing a user report

You need `llvm-symbolizer` (LLVM; Windows PDBs require it) and `zstd`.

```sh
# a report or log excerpt from Help > Report Bug, or an issue body
python3 -I scripts/ci/symbolize.py --store me@starswirl:/srv/slipstream-symbols report.txt
# on starswirl itself
python3 -I scripts/ci/symbolize.py --store /srv/slipstream-symbols report.txt
# the report has no commit line: name the build
python3 -I scripts/ci/symbolize.py --store ... --version 1.7.0.3 --channel beta stack.txt
python3 -I scripts/ci/symbolize.py --store ... --key 4f13686eea88... stack.txt        # Linux build-id
```

`SLIPSTREAM_SYMBOLS` can hold the store so `--store` is optional. Downloads are checked against the
manifest's sha256 and cached, decompressed, in `~/.cache/slipstream-symbols`; the least recently
used files are deleted beyond `--cache-gb` (default 8).

It reads the stack lines, picks the build (key, then version, then commit), downloads that
build's debug file, and prints the report with the function and `file:line` (and inlined callers)
under each frame in our modules. Frames in other modules (the C library, drivers, `ntdll`) are
left as they were. Frames other than the faulting one (`#0` on Windows, the `pc` line on Linux)
hold return addresses and are looked up at `address - 1`.

Formats understood: `SlipstreamViewer.exe+0x1a2b3c` (Windows module + RVA); `exe+0x1a2b3c`,
`<binary>(+0x1a2b3c)` and `<binary>(symbol+0x1c)` (Linux fatal-signal output; the offsets are
in-binary offsets, i.e. address minus the printed load base).

By hand, without the script:

```sh
llvm-symbolizer --inlining --demangle -e slipstream-bin-<build-id>.debug 0x1a2b3c         # Linux
llvm-symbolizer --inlining --demangle --pdb=<exe>-<key>.pdb --relative-address -e <stub.exe> 0x1a2b3c   # Windows
eu-addr2line -e <build-id>.debug -f -C -i 0x1a2b3c                                         # Linux fallback
```

Use `llvm-symbolizer` or `eu-addr2line`, **not** GNU `addr2line`: the viewer is built with
`-gdwarf64` and binutils `addr2line` fails to read it (`DWARF error: offset ... greater than or
equal to .debug_line_str size`). The `addr2line` hint printed in the crash header (`llapp.cpp`)
and in `viewer_manifest.py` predates this.

The Windows stub (`pe_stub` in the manifest) is the PE headers and CodeView record of the
shipped image; `symbolize.py` rebuilds it as a sparse file. Nothing else of the exe is needed.

## One-time setup of the store (owner, not CI)

On **starswirl** as root (check space first: `df -h /srv`; the store wants at least 100 GB free
with the default budget):

```sh
useradd --system --create-home --home-dir /home/symdeploy --shell /bin/sh symdeploy
install -d -o symdeploy -g symdeploy -m 750 /srv/slipstream-symbols
install -d -o symdeploy -g symdeploy -m 700 /home/symdeploy/.ssh
usermod -aG symdeploy <your-login>        # read access to the store for you (files are 640 / 750)
```

On **applejack** (CT 125) as root, create the key and print its public half:

```sh
sudo -u ci ssh-keygen -t ed25519 -N '' -C 'applejack symbols deploy' -f /home/ci/.ssh/slipstream_symbols_deploy
cat /home/ci/.ssh/slipstream_symbols_deploy.pub
```

On **starswirl**, put that public key into `/home/symdeploy/.ssh/authorized_keys` as one line,
forced to write-only rsync (CI never reads the store back):

```
command="rrsync -wo /srv/slipstream-symbols",restrict ssh-ed25519 AAAA...(the .pub above)... applejack symbols deploy
```

```sh
chown symdeploy:symdeploy /home/symdeploy/.ssh/authorized_keys && chmod 600 /home/symdeploy/.ssh/authorized_keys
```

Check from applejack with the real upload code (write-only, so a listing is refused by design;
the check build lands in the `test` class and is pruned after 3 days):

```sh
mkdir -p /tmp/symtest/test/0.0.0-ping/0000000000/linux
echo ok > /tmp/symtest/test/0.0.0-ping/0000000000/linux/ping
sudo -u ci python3 -I /srv/ci/slipstream/scripts/ci/symbols.py upload --src /tmp/symtest
```

It prints `symbols: uploaded ...` on success. Then on starswirl `symbols.py list` shows nothing for it
(no manifest) but `ls -R /srv/slipstream-symbols/test` shows the `ping` file.

Pruning timer, on **starswirl** (the script is standard-library Python 3):

```sh
install -d /opt/slipstream-symbols
git -C /path/to/slipstream-checkout show main:scripts/ci/symbols.py > /opt/slipstream-symbols/symbols.py
sudo -u symdeploy python3 -I /opt/slipstream-symbols/symbols.py prune --root /srv/slipstream-symbols --dry-run
echo '17 4 * * * symdeploy python3 -I /opt/slipstream-symbols/symbols.py prune --root /srv/slipstream-symbols' > /etc/cron.d/slipstream-symbols-prune
```

Until the key exists the CI steps print a warning and skip; nothing else changes. To see what
the store holds: `python3 -I symbols.py list --root /srv/slipstream-symbols`.
