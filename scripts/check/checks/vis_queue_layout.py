"""Pin THE VISIBILITY QUEUE's region layout (visq-entry, 2026-11-24): the shader's word offsets
(indra/vkclean/shaders/clean_vis_queue.glsl) and the host's sizing (indra/newview/vkgfx/llcleanvisqueuelayout.h) are one
layout, and the host sizes / describes its regions with it.

The 4K DLAA GI region was held on the owner's RTX 5090 (1468 MB for 8,017,920 texels: 192 B per texel at K 1 -- two
48-byte self-contained requests + six 16-byte result slots, two of them never used by GI). The new layout writes each
hit's ray set-up once per entry and a 4-byte request per ray (96 B per texel at K 1). A shader offset that moves
without the host's stride (or the reverse) writes into the next entry or past the region: the check executes the
shader's offset functions as C++ against the header for every K and layout, proves the entry's fields tile it
exactly (no overlap, no gap), and that the request word and every word index fit 32 bits at the host's entry limit.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "vis-queue-layout"
STAGE = "source"
DESCRIPTION = "visibility queue: the shader's entry offsets = the host's sizing (llcleanvisqueuelayout.h); fields tile the entry; host uses it"
GUARDS = ("A region sized by the host for a different entry than the shader writes (an entry's results landing in the "
          "next entry, or past the buffer), or a size / log line that does not describe the allocation.")

GLSL = "indra/vkclean/shaders/clean_vis_queue.glsl"
HDR = "indra/newview/vkgfx/llcleanvisqueuelayout.h"
HOST = "indra/newview/vkgfx/llcleanvisqueuevk.cpp"
_DEFINES = ("VQ_HDR_WORDS", "VQ_HDR_U32", "VQ_SEL_SUN", "VQ_SEL_OCC", "VQ_SEL_K0", "VQ_K_MAX", "VQ_L_OCC", "VQ_L_LAYERS",
            "VQ_E_P", "VQ_E_LIFT", "VQ_E_NG", "VQ_E_FOOT", "VQ_E_W0", "VQ_E_SPREAD", "VQ_E_ANISO", "VQ_E_FLAGS",
            "VQ_E_LI", "VQ_SUN_WORDS", "VQ_SUM_WORDS", "VQ_PICK_WORDS", "VQ_OCC_WORDS", "VQ_LAYER_WORDS",
            "VQ_EF_N_SHIFT", "VQ_EF_FIX0")
_FUNCS = ("vqEoSun", "vqEoSum", "vqEoK", "vqEoOcc", "vqEoLayers", "vqStrideWords", "vqReqPer")


def _strip(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def run(ctx, result):
    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()

    glsl = _strip(read(GLSL))
    fails = []
    defines = {}
    for name in _DEFINES:
        m = re.search(r"#define\s+" + name + r"\s+(\d+)u\b", glsl)
        if not m:
            fails.append("%s: #define %s missing" % (GLSL, name))
        else:
            defines[name] = int(m.group(1))
    funcs = []
    for name in _FUNCS:
        m = re.search(r"uint\s+" + name + r"\s*\([^)]*\)\s*\{[^{}]*\}", glsl)
        if not m:
            fails.append("%s: function %s missing" % (GLSL, name))
        else:
            funcs.append(m.group(0))
    # (the shader's resolve / walk use the offset functions, never literal slot arithmetic of the old layout)
    shaders = "".join(read(p) for p in ("indra/vkclean/shaders/clean_deferred_light.comp",
                                        "indra/vkclean/shaders/clean_hit_wave.glsl", GLSL))
    for old in ("vqResWord", "vqDest(", "vqSlotLayers", "VQ_SLOT_", "VQ_REQ_WORDS"):
        if old in _strip(shaders):
            fails.append("the old 48-byte request / 16-byte slot layout is still referenced: " + old)
    host = _strip(read(HOST))
    for need, why in (("llcleanvq::regionBytes(", "the region's bytes"), ("llcleanvq::strideWords(", "the entry stride"),
                      ("llcleanvq::reqPer(", "the requests per entry"), ("llcleanvq::wordIndexable(", "the 32-bit index bound"),
                      ("llcleanvq::entryBytes(", "the log line's bytes per entry"),
                      ("q.entries * q.reqPer, q.entries, q.stride, q.budgetK", "header word 1 (capacities, stride, K)"),
                      ("recCap, q.layout", "header word 2.w (the layout bits)")):
        if need not in host:
            fails.append("%s: %s not taken from llcleanvisqueuelayout.h / written (%s)" % (HOST, why, need))
    if fails:
        for f in fails:
            result.fail(f)
        return
    compiler = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++")
    if not compiler:
        result.fail("C++ compiler required to execute the layout against the host header")
        return
    cpp = "#include <cstdint>\n#include <cstdio>\n#include \"llcleanvisqueuelayout.h\"\nusing uint = uint32_t;\n"
    cpp += "".join("constexpr uint %s = %du;\n" % (k, v) for k, v in defines.items())
    cpp += "\n".join("constexpr " + f for f in funcs) + "\n"
    cpp += r'''
namespace vq = llcleanvq;
static_assert(VQ_HDR_WORDS * 16u == vq::kHdrBytes && VQ_HDR_U32 * 4u == vq::kHdrBytes, "header size");
static_assert(VQ_K_MAX == vq::kKMax && VQ_L_OCC == vq::kLayoutOcc && VQ_L_LAYERS == vq::kLayoutLayers, "bits");
static_assert(VQ_E_LI == vq::kSetupWords && VQ_SUN_WORDS == vq::kSunWords && VQ_SUM_WORDS == vq::kSumWords
              && VQ_PICK_WORDS == vq::kPickWords && VQ_OCC_WORDS == vq::kOccWords && VQ_LAYER_WORDS == vq::kLayerWords,
              "field sizes");
static_assert(VQ_SEL_K0 + VQ_K_MAX - 1u < 8u && VQ_SEL_SUN < VQ_SEL_K0 && VQ_SEL_OCC < VQ_SEL_K0, "3-bit ray selector");
static_assert(((vq::kMaxEntries - 1u) << 3 | 7u) <= 0xFFFFFFFFull, "request word: entry << 3 | ray");
static_assert(VQ_EF_N_SHIFT + 3u <= 8u && VQ_EF_FIX0 == 65536u, "flags: n below the sun switches, fixtures above");
int main()
{
    int bad = 0;
    for (uint K = 1u; K <= VQ_K_MAX; ++K)
        for (uint lf = 0u; lf < 4u; ++lf)
        {
            const uint S = vqStrideWords(K, lf);
            if (S != vq::strideWords(K, lf) || vqReqPer(K, lf) != vq::reqPer(K, lf))
            { std::fprintf(stderr, "K %u layout %u: shader stride %u / reqPer %u, host %u / %u\n", K, lf, S,
                           vqReqPer(K, lf), vq::strideWords(K, lf), vq::reqPer(K, lf)); ++bad; continue; }
            // every word of the entry has exactly one owner
            unsigned char own[128] = {};
            auto put = [&](uint a, uint n) { for (uint i = 0; i < n; ++i) if (a + i < 128u) ++own[a + i]; else ++bad; };
            put(VQ_E_P, 3u); put(VQ_E_LIFT, 1u); put(VQ_E_NG, 1u); put(VQ_E_FOOT, 1u); put(VQ_E_W0, 1u);
            put(VQ_E_SPREAD, 1u); put(VQ_E_ANISO, 1u); put(VQ_E_FLAGS, 1u); put(VQ_E_LI, K);
            put(vqEoSun(K), VQ_SUN_WORDS); put(vqEoSum(K), VQ_SUM_WORDS);
            for (uint j = 0u; j < K; ++j) put(vqEoK(K, j), VQ_PICK_WORDS);
            if (lf & VQ_L_OCC) put(vqEoOcc(K), VQ_OCC_WORDS);
            if (lf & VQ_L_LAYERS) put(vqEoLayers(K, lf), VQ_LAYER_WORDS);
            for (uint i = 0; i < 128u; ++i)
                if (own[i] != (i < S ? 1u : 0u))
                { std::fprintf(stderr, "K %u layout %u: entry word %u has %u owners (stride %u)\n", K, lf, i, own[i], S); ++bad; break; }
            // the largest region the host admits: every word index below 2^32
            if (vq::wordIndexable(vq::kMaxEntries, K, lf)
                && (uint64_t)VQ_HDR_U32 + vq::kMaxEntries * (vq::reqPer(K, lf) + (uint64_t)S) > 0xFFFFFFFFull)
            { std::fprintf(stderr, "K %u layout %u: indexable but past 2^32 words\n", K, lf); ++bad; }
        }
    if (bad) return 1;
    const uint64_t gi = vq::regionBytes(8017920u, 1u, 0u), giGlass = vq::regionBytes(8017920u, 1u, vq::kLayoutLayers);
    const uint64_t rt = vq::regionBytes(2004480u, 4u, vq::kLayoutOcc | vq::kLayoutLayers);
    std::printf("entry %llu B GI K1 (%llu with gi-glass, K4 %llu), %llu B RT K4; 4K DLAA: GI %.1f MB, +gi-glass %.1f MB, "
                "RT 2004480 records %.1f MB (cap 1024 each)\n",
                (unsigned long long)vq::entryBytes(1u, 0u), (unsigned long long)vq::entryBytes(1u, vq::kLayoutLayers),
                (unsigned long long)vq::entryBytes(4u, 0u),
                (unsigned long long)vq::entryBytes(4u, vq::kLayoutOcc | vq::kLayoutLayers),
                gi / 1048576.0, giGlass / 1048576.0, rt / 1048576.0);
    return 0;
}
'''
    with tempfile.TemporaryDirectory() as tmp:
        src = os.path.join(tmp, "vq.cpp")
        exe = os.path.join(tmp, "vq")
        with open(src, "w") as f:
            f.write(cpp)
        b = subprocess.run([compiler, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I",
                            os.path.dirname(ctx.path(HDR)), src, "-o", exe], capture_output=True, text=True)
        if b.returncode:
            result.fail("layout fixture did not compile:\n" + (b.stdout + b.stderr)[-3000:])
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail("layout mismatch:\n" + (r.stdout + r.stderr)[-3000:])
            return
    result.summary = r.stdout.strip()
