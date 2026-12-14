"""Source guard: the big helpers stay at ONE inlined call site, and the scratch fixes stay in (shader audit 2).

glslc -O inlines every function call, so each call site of a large helper is a full copy of it in the module.
Batch 1 of the shader-size cuts folded these to one site each; a second call site silently brings the copy back:
  CULL       clean_cull.comp: cullOne (~36k words) called once (main's loop; phase 5's view 7 is its 2nd iteration).
  PARTHAZE   clean_particle_light.comp: partHaze (a full atmosDistanceFade, ~50k words) called once.
  HITSKY     clean_deferred_light.comp: rtrHitEnv calls skyColorAtOrigin nowhere itself (the probe consumer goes
             through rtrHitProbes' one rtrRawSky call).
And the RDNA3 scratch causes removed with them (a dynamically indexed local array is placed in scratch):
  CLIP       clean_regir.glsl: emClipHorizon writes its output slots through emClipPut, no local q[] indexed by n.
  HNLOOPS    clean_hit_nee.h: every fixed-count slot loop is HN_UNROLL (unrolled, the slot arrays stay in registers).
"""
import re

NAME = "shader-call-sites"
STAGE = "source"
DESCRIPTION = "cullOne / partHaze / the hit sky keep one inlined call site; the RDNA3 scratch fixes stay in"
GUARDS = ("Cull back to five inlined cullOne copies (~200k words), PartLight's two partHaze copies (+50k each), "
          "HitLight's second sky copy (+22k); per-lane scratch back in the pass-15 kernels and the hit wave's REQ.")

SH = "indra/vkclean/shaders/"


def _strip(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def _calls(text, fn):
    """Call sites of fn (not its definition / prototype)."""
    n = 0
    for m in re.finditer(r"\b%s\s*\(" % re.escape(fn), text):
        line_start = text.rfind("\n", 0, m.start()) + 1
        head = text[line_start:m.start()]
        if re.match(r"\s*(?:uint|vec3|void|float|bool|vec4)\s+$", head):
            continue   # (the definition / a prototype)
        n += 1
    return n


def _body(text, sig):
    i = text.find(sig)
    if i < 0:
        return None
    j = text.find("{", i)
    depth = 0
    for k in range(j, len(text)):
        if text[k] == "{":
            depth += 1
        elif text[k] == "}":
            depth -= 1
            if depth == 0:
                return text[j:k + 1]
    return None


def run(ctx, result):
    def read(rel):
        with open(ctx.path(SH + rel), encoding="utf-8", errors="replace") as f:
            return _strip(f.read())

    bad = []
    cull = read("clean_cull.comp")
    n = _calls(cull, "cullOne")
    if n != 1:
        bad.append("CULL: clean_cull.comp calls cullOne at %d sites (one: each site is a ~36k-word inlined copy)" % n)
    pl = read("clean_particle_light.comp")
    n = _calls(pl, "partHaze")
    if n != 1:
        bad.append("PARTHAZE: clean_particle_light.comp calls partHaze at %d sites (one: ~50k words per copy)" % n)
    dl = read("clean_deferred_light.comp")
    env = _body(dl, "void rtrHitEnv(")
    if env is None:
        bad.append("HITSKY: rtrHitEnv not found in clean_deferred_light.comp")
    elif "skyColorAtOrigin(" in env:
        bad.append("HITSKY: rtrHitEnv calls skyColorAtOrigin itself (a second inlined sky; the probe consumer goes "
                   "through rtrHitProbes with the walk off)")
    rg = read("clean_regir.glsl")
    clip = _body(rg, "uint emClipHorizon(")
    if clip is None or "emClipPut(" not in clip or re.search(r"\bq\s*\[", clip):
        bad.append("CLIP: emClipHorizon indexes a local array by the running count again (RDNA3 scratch in BASE and "
                   "the pass-15 SELECT / VIS / SHADE kernels): write the slots through emClipPut")
    with open(ctx.path(SH + "clean_hit_nee.h"), encoding="utf-8", errors="replace") as f:
        hn = f.read()
    rolled = [i + 1 for i, line in enumerate(hn.splitlines())
              if re.match(r"\s*for \(int j", line)]
    if rolled or "#define HN_UNROLL [[unroll]]" not in hn:
        bad.append("HNLOOPS: clean_hit_nee.h has slot loops without HN_UNROLL (lines %s): rolled, the slot arrays "
                   "go to scratch (the hit wave's REQ: 384 B per lane on RDNA3)" % (", ".join(map(str, rolled)) or "?"))
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "cullOne / partHaze one site each, rtrHitEnv one sky, emClipHorizon + hit NEE slots scratch-free"
