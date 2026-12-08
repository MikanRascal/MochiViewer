"""Regression guard: a GI ray hit takes its indirect light from the radiance cache only -- never the probes or a flat ambient.

The leak (agents/claude_env_ambient_gi_report.md, 2026-11-22): with RenderVKGIHitAmbient 2 (the default) a GI hit whose
radiance-cache cell was missing fell through to the probe walk, and a legacy (non-PBR) material hit on a classic sky
took `amblit` -- the flat EEP sky ambient, no occlusion, indoors or out. The receivers' GI and the cache spread it over
the room: sealed rooms were not dark, an even grey lift. Owner decision: the probes are gated off whenever the GI
runs, so the probe path at GI hits is deleted with the setting; a hit with no cell (or no cache) contributes nothing.
And the cache's LINEAR irradiance is encoded for the classic hit shading (which decodes irr as sRGB), unclamped.

The check runs the shaders' own code: every clean_deferred_light.comp variant regen_world_spv.py builds with
-DCLEAN_GI_TRACE is preprocessed (glslc -E with its flags) and its rtrHitEnv must read the cache, encode it with
atmosLinearToSrgbHdr, and name no probe walk (rtrHitProbes / sampleProbes*), no probe irradiance and no amblit outside
its parameter list. The RT reflection kernels (no -DCLEAN_GI_TRACE) must still walk the probes (GI off: their
environment). Plus the wiring: the setting is gone, and the host gates the probes while the GI runs.
"""
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

NAME = "gi-hit-no-probe"
STAGE = "source"
DESCRIPTION = "GI ray hits: the radiance cache else nothing; no probe walk or flat ambient; probes gated under GI"
GUARDS = ("Sealed rooms lit by an even grey lift under GI: a GI hit with no radiance-cache cell lit by the probes' "
          "unshadowed captures or, on a classic sky, by the flat EEP ambient; the cache's linear irradiance read as "
          "sRGB at classic hits; the reflection probes left running while the GI owns the indirect light.")

_FN = "void rtrHitEnv("
_BAD = re.compile(r"\b(rtrHitProbes|sampleProbes\w*|probeIrr|pirr)\b")


def _body(text):
    """rtrHitEnv's signature and body (through its matching brace); None when the variant has none."""
    i = text.find("\n" + _FN)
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
                return text[i + 1:j], text[j:k + 1]
    return None


def _wiring(ctx):
    missing = []

    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()

    if "<key>RenderVKGIHitAmbient</key>" in read("indra/newview/app_settings/settings.xml"):
        missing.append("settings.xml still has RenderVKGIHitAmbient (removed: a GI hit takes the cache, else nothing)")
    gi = read("indra/newview/vkgfx/llcleangivk.cpp")
    if "\"RenderVKGIHitAmbient\"" in gi:
        missing.append("llcleangivk.cpp still reads RenderVKGIHitAmbient")
    if len(re.findall(r"mGiGatesProbes = [^;]*kGiProbeGateTransient[^;]*;", gi)) < 2:
        missing.append("giDecide / giDecideVr do not both set mGiGatesProbes (the probes' GI gate)")
    r = read("indra/newview/vkgfx/llcleanrenderervk.cpp")
    if not re.search(r"mPrbActive = [^;]*wf\.probes_enabled && !mGiGatesProbes", r):
        missing.append("setProbes does not gate the reflection probes off while the GI runs (mGiGatesProbes)")
    return missing


def run(ctx, result):
    missing = _wiring(ctx)
    glslc = os.environ.get("GLSLC") or shutil.which("glslc")
    if not glslc:
        if missing:
            result.fail("\n".join(missing))
            return
        result.warn("no glslc: the kernels' rtrHitEnv not checked (wiring checked)")
        result.summary = "wiring only"
        return
    vk = ctx.path("indra/vkclean")
    sys.path.insert(0, vk)
    try:
        import regen_world_spv as regen
    finally:
        sys.path.pop(0)
    entries = [e for e in regen.SHADERS if e[0] == "clean_deferred_light.comp"]
    jobs = [regen.variant(e) for e in entries]

    def pre(job):
        path, stage, flags = job
        r = subprocess.run([glslc, "-E", "-fshader-stage=" + stage, "--target-env=vulkan1.3",
                            *[f for f in flags if f.startswith(("-D", "-I"))], path], capture_output=True, text=True)
        return _body(r.stdout) if r.returncode == 0 else ("ERR", r.stderr)

    with ThreadPoolExecutor(max_workers=max(1, os.cpu_count() or 1)) as ex:
        cut = list(ex.map(pre, jobs))
    fails = list(missing)
    n_gi = n_rt = 0
    for e, c in zip(entries, cut):
        name = e[2]
        if isinstance(c, tuple) and c and c[0] == "ERR":
            fails.append("glslc -E failed for %s:\n%s" % (name, c[1][:2000]))
            continue
        if c is None:
            continue
        sig, body = c
        gi = "-DCLEAN_GI_TRACE" in (e[3] if len(e) > 3 else ())
        if gi:
            if any(f.startswith('-DCLEAN_SHARED_HIT=') for f in e[3]) and '-DCLEAN_HIT_GI_ONLY' not in e[3]:
                # The GI arm returns before the reflection/probe arm; inspect that arm separately.
                arm=body.find('if (hitConsumerGi()')   # (also '... && !probeHit)': the probe consumer skips it)
                assert arm>=0
                op=body.index('{',arm);level=1;end=op+1
                while level:
                    level+=(body[end]=='{')-(body[end]=='}');end+=1
                reflection=body[end:]
                assert 'rtrHitProbes(' in reflection
                body=body[op:end]
                assert body.rstrip().endswith('return;\n    }')
            n_gi += 1
            bad = sorted(set(_BAD.findall(body)))
            if bad:
                fails.append("%s: rtrHitEnv (a GI hit) names %s -- a probe walk / probe irradiance at GI hits"
                             % (name, ", ".join(bad)))
            if re.search(r"\bamblit\b", body):
                fails.append("%s: rtrHitEnv (a GI hit) uses amblit -- the flat sky ambient at GI hits" % name)
            if "giCacheRead(" not in body:
                fails.append("%s: rtrHitEnv (a GI hit) no longer reads the radiance cache" % name)
            if "atmosLinearToSrgbHdr(" not in body:
                fails.append("%s: rtrHitEnv (a GI hit) hands the cache's LINEAR irradiance to the classic shading "
                             "unencoded (or clamped at 1): atmosLinearToSrgbHdr missing" % name)
        else:
            n_rt += 1
            if "rtrHitProbes(" not in body:
                fails.append("%s: rtrHitEnv (an RT reflection / mirror hit) lost its probe walk -- GI off, its "
                             "environment is the probes / sky" % name)
    if n_gi == 0:
        fails.append("no -DCLEAN_GI_TRACE variant compiles rtrHitEnv any more: the check covers nothing")
    if fails:
        result.fail("\n".join(fails))
        return
    result.summary = "%d GI hit kernels without a probe path, %d RT hit kernels with one" % (n_gi, n_rt)
