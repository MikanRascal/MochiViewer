"""Guards for THE COMBINED DENOISER (RenderVKDenoiseCombined, live A/B; #1670 / #1671).

With the setting on, one shared surface stage (LLCleanDnSurfaceVK, pass 15's CLEAN_DN_SURF kernel) writes every render
pixel's guides once per frame, the projector and GI denoisers take THE COMBINED LAYOUT (their own pass variants, packed
GEOM / AGE, SUNAGE) and the GI keeps only its final image while DLSS RR takes it raw. With it off (the default) every
image, pass and kernel branch must be exactly the old one. Correct only while:
  SETTING     RenderVKDenoiseCombined / ...Debug are nonpersistent, default 0.
  SPIRV       the legacy denoiser variants (kWorldDnTemporalSpv / AtrousSpv / their Gi pair / NoiseSpv) are built
              without DN_COMBINED, the combined ones with it, and the combined block is appended after every other
              world variant (RT_DIAG_K: an insertion would renumber -- and change the SPIR-V of -- every kernel after).
  GATED-DN    in the denoiser shaders every combined binding / helper (uDnSurf, uDnSunAge, dnCSplit*, dnGeomC,
              dnGuidePx, dnSurf*) sits inside a DN_COMBINED preprocessor region: the legacy variants cannot reach it.
  GATED-DL    in clean_deferred_light.comp every use of a combined helper outside its definition is behind a frame-info
              test (dncPdn / dncGi / dncGiRaw / dncSplit) on the same statement: with the bits clear (setting off) each
              site runs its legacy expression.
  LINFO       the host's fwd.z bits come only from dnCombinedLinfoBits, which sets the image bits only for a combined
              instance; an instance turns combined only through ensure(.., LAYOUT_COMBINED) asked for by dnCombWanted,
              which needs the setting's latch (mDnCombNow).
  PRESTEP     SURF is created / freed only in dnSurfPrestep (before the denoisers' prestep), never in a recording; its
              re-creation rewrites set 3 binding 33 and both denoisers' binding 9 (writeDnSurfBinding).
  RR          a combined GI hands DLSS RR no MOT (rrWant tests combined()), and RAW ONLY on / off keeps IN and runs as
              the history-only kind of change (giApply's histMode branch): a flip never changes RR's targets -- else
              each flip resets RR, and an RR restart's non-raw frame flips again (an oscillation).
  RUN         a combined instance runs only on a frame whose stage runs (mDnSurfLive), and the stage is recorded by both
              producers' entry points (recordProjStoch, recordGI) before their kernels.
"""
import re

NAME = "dn-combined"
STAGE = "source"
DESCRIPTION = "RenderVKDenoiseCombined: off = the legacy denoisers bit for bit; on = one shared surface stage, gated reads"
GUARDS = ("The combined denoiser A/B: a legacy pass reaching a combined binding, a lit / producer kernel reading the "
          "combined GEOM words without the frame info's bit, or SURF re-created under an open recording.")

SH = "indra/vkclean/shaders/"
DN = "indra/newview/vkgfx/llcleandenoisevk.cpp"
P = "indra/newview/vkgfx/llcleanprojstochvk.cpp"
GI = "indra/newview/vkgfx/llcleangivk.cpp"
R = "indra/newview/vkgfx/llcleanrenderervk.cpp"
REGEN = "indra/vkclean/regen_world_spv.py"


def _strip(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def _func(src, head):
    i = src.find(head)
    if i < 0:
        return ""
    j = src.find("{", i)
    depth = 0
    for k in range(j, len(src)):
        depth += {"{": 1, "}": -1}.get(src[k], 0)
        if depth == 0:
            return src[i:k + 1]
    return ""


def _combined_lines(src):
    """Line numbers (0-based) inside a preprocessor region that requires DN_COMBINED."""
    stack = []   # per open #if: does this branch require DN_COMBINED
    inside = set()
    for n, line in enumerate(src.split("\n")):
        t = line.strip()
        if t.startswith("#if"):
            stack.append(("DN_COMBINED" in t and "!defined(DN_COMBINED)" not in t and "ifndef" not in t))
        elif t.startswith("#elif") or t.startswith("#else"):
            if stack:
                stack[-1] = "DN_COMBINED" in t and t.startswith("#elif") and "!defined(DN_COMBINED)" not in t
        elif t.startswith("#endif"):
            if stack:
                stack.pop()
        elif any(stack):
            inside.add(n)
    return inside


def run(ctx, result):
    def read(rel, strip=True):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            t = f.read()
        return _strip(t) if strip else t

    bad = []

    # SETTING
    st = read("indra/newview/app_settings/settings.xml", strip=False)
    for key, typ in (("RenderVKDenoiseCombined", "Boolean"), ("RenderVKDenoiseCombinedDebug", "U32")):
        m = re.search(r"<key>%s</key>\s*<map>(.*?)</map>" % key, st, re.S)
        if not m or not re.search(r"<key>Persist</key>\s*<integer>0</integer>", m.group(1)) \
                or not re.search(r"<key>Type</key>\s*<string>%s</string>" % typ, m.group(1)) \
                or not re.search(r"<key>Value</key>\s*<integer>0</integer>", m.group(1)):
            bad.append("SETTING: %s must be a nonpersistent %s, default 0" % (key, typ))

    # SPIRV
    regen = read(REGEN, strip=False)
    entries = re.findall(r'\("(clean_[a-z_]+\.(?:comp|frag|vert|task|mesh))",\s*"\w+",\s*"(\w+)"(?:,\s*\[([^\]]*)\])?\)', regen)
    order = [e[1] for e in entries]
    flags = {e[1]: e[2] for e in entries}
    for sym in ("kWorldDnTemporalSpv", "kWorldDnAtrousSpv", "kWorldDnTemporalGiSpv", "kWorldDnAtrousGiSpv",
                "kWorldDnNoiseSpv"):
        if sym not in flags:
            bad.append("SPIRV: the legacy variant %s is gone" % sym)
        elif "DN_COMBINED" in flags[sym]:
            bad.append("SPIRV: the legacy variant %s is built with DN_COMBINED" % sym)
    comb = ("kWorldDnTemporalCombSpv", "kWorldDnAtrousCombSpv", "kWorldDnTemporalGiCombSpv", "kWorldDnAtrousGiCombSpv",
            "kWorldDnNoiseCombSpv", "kWorldDeferDnSurfSpv")
    for sym in comb:
        if sym not in flags:
            bad.append("SPIRV: the combined variant %s is missing" % sym)
    if all(s in flags for s in comb):
        if any("DN_COMBINED" not in flags[s] for s in comb[:5]) or "CLEAN_DN_SURF" not in flags["kWorldDeferDnSurfSpv"]:
            bad.append("SPIRV: a combined variant lost its DN_COMBINED / CLEAN_DN_SURF flag")
        first = min(order.index(s) for s in comb)
        # (appended after the last world block, the split transparency's: kWorldBsDebugSpv)
        if "kWorldBsDebugSpv" in order and order.index("kWorldBsDebugSpv") > first:
            bad.append("SPIRV: the combined variants are not appended after the last world block (RT_DIAG_K renumbers)")

    # GATED-DN
    for f in ("clean_dn_common.glsl", "clean_dn_temporal.comp", "clean_dn_atrous.comp", "clean_dn_noise.comp"):
        src = read(SH + f, strip=False)
        inside = _combined_lines(src)
        for n, line in enumerate(src.split("\n")):
            code = line.split("//")[0]
            if re.search(r"\b(uDnSurf|uDnSunAge|dnCSplitLoad|dnCSplitStore|dnGeomC|dnGuidePx|dnSurfViewZ|dnSurfGrad"
                         r"|dnSunAgeImg|dnSplitImg|dnSplitWide|dnSplitAgeStoreC)\b", code) and n not in inside:
                bad.append("GATED-DN: %s:%d uses a combined name outside DN_COMBINED: %s" % (f, n + 1, line.strip()))

    # GATED-DL
    dl = read(SH + "clean_deferred_light.comp", strip=False)
    helper_defs = ("dncTexelPx", "dncSurf", "dncSurfZ", "dncPdnPar", "dncPdnGuide", "dncPdnSplit", "dncPdnStoreMeta",
                   "dncPdnStoreSplit", "dncPdnStoreNone", "dncGiGuide", "deferGiGuideY")
    lines = dl.split("\n")
    # the helpers' own bodies (and the stage's kernel) are the definitions
    spans = []
    for name in helper_defs:
        for m in re.finditer(r"^\w[\w ]*\b%s\(" % name, dl, flags=re.M):
            body = _func(dl, dl[m.start():dl.find("(", m.start()) + 1])
            if body:
                a = dl[:m.start()].count("\n")
                spans.append((a, a + body.count("\n")))
    surf_main = dl.find("#elif defined(CLEAN_DN_SURF)")
    if surf_main < 0:
        bad.append("GATED-DL: the shared surface stage's kernel (CLEAN_DN_SURF) is gone")
    else:
        a = dl[:surf_main].count("\n")
        end = dl.find("#else", surf_main)
        spans.append((a, dl[:end].count("\n")))
    def in_def(n):
        return any(a <= n <= b for a, b in spans)
    use = re.compile(r"\b(dncPdnGuide|dncPdnSplit|dncPdnStoreMeta|dncPdnStoreSplit|dncPdnStoreNone|dncGiGuide|dncSurf"
                     r"|dncTexelPx|uDnSurf)\s*\(|\buDnSurf\b")
    gate = re.compile(r"\b(dncPdn|dncGi|dncGiRaw|dncSplit)\(\)")
    for n, line in enumerate(lines):
        code = line.split("//")[0]
        if not use.search(code) or in_def(n) or "layout(" in code:
            continue
        stmt = code
        k = n
        while k > 0 and not re.search(r"[;{}]\s*$", lines[k - 1].split("//")[0]) and n - k < 3:
            k -= 1
            stmt = lines[k].split("//")[0] + stmt
        if not gate.search(stmt):
            bad.append("GATED-DL: clean_deferred_light.comp:%d reads / writes the combined layout without the frame "
                       "info's test: %s" % (n + 1, line.strip()))
    if "#define DNC_LI_PDN    (1u << 9)" not in dl or "#define DNC_LI_RAWGI  (1u << 14)" not in dl:
        bad.append("GATED-DL: the DNC_LI_* bits moved (the host's dnCombinedLinfoBits must agree)")

    # LINFO
    rv = read(R)
    ps = read(P)
    gi = read(GI)
    if not re.search(r"\(kpickPlain \? 128u : 0u\)\s*(//[^\n]*\s*)*\|\s*dnCombinedLinfoBits\(\);", rv):
        bad.append("LINFO: fwd.z no longer takes its combined bits from dnCombinedLinfoBits")
    bits = _func(ps, "uint32_t LLCleanRendererVK::dnCombinedLinfoBits(")
    if "mPdn->combined()" not in bits or "mGiDn->combined()" not in bits or "mDnSurfLive" not in bits:
        bad.append("LINFO: dnCombinedLinfoBits sets bits without the instances' combined images / the live stage")
    wanted = _func(ps, "bool LLCleanRendererVK::dnCombWanted(")
    if "mDnCombNow" not in wanted:
        bad.append("LINFO: dnCombWanted does not need the setting's latch")
    frame = _func(ps, "void LLCleanRendererVK::dnCombinedFrame(")
    if 'LLCachedControl<bool> s_on(gSavedSettings, "RenderVKDenoiseCombined", false);' not in frame \
            or "mDnCombNow = on &&" not in frame:
        bad.append("LINFO: dnCombinedFrame does not latch RenderVKDenoiseCombined (default false)")
    if "const bool dnComb = dnCombWanted(rw, rh) && mPdn->combinedPipelinesReady();" not in ps:
        bad.append("LINFO: pdnFrame picks the combined layout without dnCombWanted")
    if "const bool dnComb = dnCombWanted(rw, rh) && mGiDn->combinedPipelinesReady();" not in gi:
        bad.append("LINFO: giDecide picks the combined layout without dnCombWanted")

    # PRESTEP
    if not re.search(r"deferSplitPrestep\(\);\s*\n\s*dnSurfPrestep\(\);\s*\n\s*pdnPrestep\(\);", rv):
        bad.append("PRESTEP: dnSurfPrestep does not run in the frame-start prestep before pdnPrestep")
    calls = re.findall(r"mDnSurf->(?:ensure|release)\(", rv + ps + gi)
    pre = _func(ps, "void LLCleanRendererVK::dnSurfPrestep(")
    if len(re.findall(r"mDnSurf->(?:ensure|release)\(", pre)) != len(calls):
        bad.append("PRESTEP: SURF is created / freed outside dnSurfPrestep")
    if "writeDnSurfBinding();" not in pre:
        bad.append("PRESTEP: a SURF re-creation does not rewrite set 3 binding 33 / the denoisers' binding 9")
    wb = _func(ps, "void LLCleanRendererVK::writeDnSurfBinding(")
    if "kDsBindingDnSurf" not in wb or "mPdn->setSurf(" not in wb or "mGiDn->setSurf(" not in wb:
        bad.append("PRESTEP: writeDnSurfBinding misses binding 33 or a denoiser's binding 9")

    # RR
    dn = read(DN)
    want = _func(rv, "LLCleanDlssRRVK::Want LLCleanRendererVK::rrWant(")
    if not re.search(r"t\.giMot = \([^;]*!mGiDn->combined\(\)", want):
        bad.append("RR: rrWant hands DLSS RR the combined GI's MOT (a RAW ONLY flip would reset RR)")
    if "mGiDn->rawOnly() != rawOnlyWant" in gi:
        bad.append("RR: RAW ONLY on / off re-creates the GI images through the full path (the frame loses GI, RR resets)")
    ens = _func(dn, "bool LLCleanDenoiserVK::ensure(")
    if "layout == LAYOUT_COMBINED && mNarrowAge" not in ens or "for (uint32_t i = 1; i < kDnImages" not in ens:
        bad.append("RR: the RAW ONLY change does not keep IN (the lag GI's last frame)")

    # RUN
    if "(mPdn->combined() && !mDnSurfLive)" not in ps:
        bad.append("RUN: the projector denoiser can run combined without this frame's surface stage")
    if "if (mGiDn->combined() && !mDnSurfLive)" not in gi:
        bad.append("RUN: the GI denoiser can run combined without this frame's surface stage")
    if "recordDnSurface(cmd, p, viewOff, onAsync);" not in _func(ps, "void LLCleanRendererVK::recordProjStoch(") \
            or "recordDnSurface(cmd, p, viewOff, onAsync);" not in _func(gi, "void LLCleanRendererVK::recordGI("):
        bad.append("RUN: a producer records its kernels without the shared surface stage first")
    dn = read(DN)
    if "if (rawOnly()) return;" not in _func(dn, "void LLCleanDenoiserVK::recordTemporal("):
        bad.append("RUN: a RAW ONLY GI denoiser still records its passes (its images are placeholders)")

    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "legacy variants untouched; combined reads gated; SURF only in the prestep"
