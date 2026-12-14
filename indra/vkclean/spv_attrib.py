#!/usr/bin/env python3
"""SPIR-V size attribution for the embedded world shaders (plan step 0a of the RT kernel unification).

  spv_attrib.py --sizes [--out FILE.tsv]   every regen_world_spv.py variant's SPIR-V word count, largest first
                                           (TSV: symbol, words, file, flags) -- the before / after table
  spv_attrib.py --attrib [SYMBOL ...]      for each module in ABLATIONS: the base variant and one variant per piece
                                           with that piece stubbed out (-DCLEAN_ABL_<PIECE>); the word delta is
                                           what the piece costs the module
  spv_attrib.py --diff OLD.tsv NEW.tsv     per-symbol before / after of two --sizes tables, modules added /
                                           deleted, totals, the largest module

The CLEAN_ABL_* macros are measuring stubs in the shaders (each replaces a piece with a constant / early-out);
no variant in regen_world_spv.py defines them, so the shipped SPIR-V is unchanged. glslc results are cached
(--cache-dir, default ~/.cache/slipstream-spv-attrib) keyed by the preprocessed source, so reruns are fast.
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import regen_world_spv as regen  # noqa: E402
import spvbuild  # noqa: E402

DEFAULT_CACHE = os.path.join(os.path.expanduser("~"), ".cache", "slipstream-spv-attrib")

# The camera medium's two entry points (clean_medium.glsl) and what the combined stub removes.
_MED_FINITE = "CLEAN_ABL_MEDIUM_FINITE"   # cmFiniteWithAir: the 8-slab finite march
_MED_AT = "CLEAN_ABL_MEDIUM_AT"           # cmAt: the froxel read + analytic tail
_MED_MIST = "CLEAN_ABL_MEDIUM_MIST"       # cmWaterMistTau: the water mist's optical depth

# symbol -> [(piece, [extra -D flags])]
ABLATIONS = {
    "kWorldPartFragLitSpv": [
        ("medium finite march (cmFinite)", ["-D" + _MED_FINITE]),
        ("medium froxel read (cmAt)",      ["-D" + _MED_AT]),
        ("medium water mist",              ["-D" + _MED_MIST]),
        ("particleMediumOver/Atten",       ["-DCLEAN_ABL_PART_MEDIUM"]),
        ("volumetric fog (volFogApply)",   ["-DCLEAN_ABL_VOLFOG"]),
        ("weather veil",                   ["-DCLEAN_ABL_WEATHER_VEIL"]),
        ("far-fade target",                ["-DCLEAN_ABL_FADE_TARGET"]),
        ("all of the above",               ["-DCLEAN_ABL_PART_MEDIUM", "-DCLEAN_ABL_VOLFOG",
                                            "-DCLEAN_ABL_WEATHER_VEIL", "-DCLEAN_ABL_FADE_TARGET"]),
    ],
    "kWorldSkyFragSpv": [
        ("physical sky haze (skySceneryPre)", ["-DCLEAN_ABL_SKY_PHYSICAL"]),
        ("sun / moon / stars (skyBodiesComposite)", ["-DCLEAN_ABL_SKY_BODIES"]),
        ("cloud dome (cloudComposite)",       ["-DCLEAN_ABL_SKY_CLOUDS"]),
        ("volumetric-cloud sky",              ["-DCLEAN_ABL_SKY_VOLCLOUD"]),
        ("aurora + meteors",                  ["-DCLEAN_ABL_SKY_NIGHTFX"]),
        ("horizon water",                     ["-DCLEAN_ABL_SKY_HORIZON_WATER"]),
        ("medium finite march (cmFinite)",    ["-D" + _MED_FINITE]),
        ("medium froxel read (cmAt)",         ["-D" + _MED_AT]),
        ("medium (both)",                     ["-D" + _MED_FINITE, "-D" + _MED_AT]),
    ],
    "kWorldMediumApplySpv": [
        ("medium finite march (cmFinite)", ["-D" + _MED_FINITE]),
        ("medium froxel read (cmAt)",      ["-D" + _MED_AT]),
        ("medium water mist",              ["-D" + _MED_MIST]),
        ("medium (both)",                  ["-D" + _MED_FINITE, "-D" + _MED_AT]),
    ],
    "kWorldDeferAuxBaseSpv": [
        ("probe walk (sampleProbesEx)", ["-DCLEAN_ABL_PROBE_WALK"]),
    ],
    "kWorldHitLightSpv": [
        ("probe walk (sampleProbesEx)", ["-DCLEAN_ABL_PROBE_WALK"]),
    ],
}


def all_entries():
    return list(regen.FSR_SHADERS) + list(regen.SHADERS)


def flag_str(flags):
    return " ".join(f for f in flags if not f.startswith(("-DCLEAN_STAGE_", "-DRT_DIAG_K=")))


def cmd_sizes(a):
    entries = all_entries()
    jobs = [regen.variant(e) for e in entries]
    words = spvbuild.compile_many(jobs, a.cache_dir)
    rows = sorted(((e[2], len(w), os.path.basename(j[0]), flag_str(j[2]))
                   for e, j, w in zip(entries, jobs, words)), key=lambda r: (-r[1], r[0]))
    lines = ["%s\t%d\t%s\t%s" % r for r in rows]
    if a.out:
        with open(a.out, "w", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n")
        print("wrote %s (%d modules, %d words total)" % (a.out, len(rows), sum(r[1] for r in rows)))
    else:
        print("\n".join(lines))
    for r in rows[:10]:
        print("# %-36s %9d" % (r[0], r[1]), file=sys.stderr)


def cmd_attrib(a):
    idx = {e[2]: e for e in all_entries()}
    syms = a.symbols or list(ABLATIONS)
    for s in syms:
        if s not in ABLATIONS:
            raise SystemExit("spv_attrib: no ablation table for %s (known: %s)" % (s, ", ".join(ABLATIONS)))
        if s not in idx:
            raise SystemExit("spv_attrib: regen_world_spv.py builds no %s" % s)
    jobs, owners = [], []
    for s in syms:
        path, stage, flags = regen.variant(idx[s])
        jobs.append((path, stage, flags)); owners.append((s, None))
        for piece, extra in ABLATIONS[s]:
            jobs.append((path, stage, tuple(flags) + tuple(extra))); owners.append((s, piece))
    words = spvbuild.compile_many(jobs, a.cache_dir)
    base = {}
    print("%-30s %10s  %-42s %10s %9s %6s" % ("module", "base_words", "piece", "ablated", "delta", "delta%"))
    for (s, piece), w in zip(owners, words):
        n = len(w)
        if piece is None:
            base[s] = n
            continue
        d = n - base[s]
        print("%-30s %10d  %-42s %10d %9d %5.1f%%" % (s, base[s], piece, n, d, 100.0 * d / base[s]))


def read_tsv(path):
    out = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            p = line.rstrip("\n").split("\t")
            if len(p) >= 2:
                out[p[0]] = int(p[1])
    return out


def cmd_diff(a):
    old, new = read_tsv(a.diff[0]), read_tsv(a.diff[1])
    both = [s for s in old if s in new]
    changed = sorted(((new[s] - old[s], s) for s in both if new[s] != old[s]))
    print("%-40s %10s %10s %9s %7s" % ("symbol", "old", "new", "delta", "delta%"))
    for d, s in changed:
        print("%-40s %10d %10d %9d %6.1f%%" % (s, old[s], new[s], d, 100.0 * d / max(old[s], 1)))
    for s in sorted(set(old) - set(new)):
        print("deleted  %-31s %10d" % (s, old[s]))
    for s in sorted(set(new) - set(old)):
        print("added    %-31s %10d" % (s, new[s]))
    ot, nt = sum(old.values()), sum(new.values())
    print("unchanged modules: %d; changed: %d" % (len(both) - len(changed), len(changed)))
    print("total words: %d -> %d (%+d)" % (ot, nt, nt - ot))
    for label, t in (("old", old), ("new", new)):
        s = max(t, key=t.get)
        print("largest module (%s): %s %d" % (label, s, t[s]))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--sizes", action="store_true", help="every variant's word count, largest first")
    p.add_argument("--out", help="with --sizes: write the TSV here")
    p.add_argument("--attrib", action="store_true", help="ablation table")
    p.add_argument("symbols", nargs="*", help="with --attrib: only these modules")
    p.add_argument("--diff", nargs=2, metavar=("OLD.tsv", "NEW.tsv"))
    p.add_argument("--cache-dir", default=DEFAULT_CACHE)
    a = p.parse_args()
    if a.sizes:
        cmd_sizes(a)
    elif a.attrib:
        cmd_attrib(a)
    elif a.diff:
        cmd_diff(a)
    else:
        p.print_help()
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
