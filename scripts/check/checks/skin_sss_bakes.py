"""Regression guard for the skin SSS face classification (RenderVKSkinSSS, llvovolume.cpp cleanBomSkinBake).

History: the owner's interim rule (2026-11-06, c7469a0130) made every Bakes-on-Mesh slot skin. A user then
reported BoM eyes looking wrong: the eyes bake scattered like skin and smeared the iris / pupil. The eyes
are not skin, so BAKED_EYES is excluded; every other slot (head, upper, lower, hair, skirt, left
arm, left leg, AUX1-3) stays skin.

Rules:
  TABLE   cleanBomSkinBake, compiled with the real EBakedTextureIndex enum, is false for BAKED_EYES
          and BAKED_NUM_INDICES and true for every other slot.
  ROUTE   cleanFaceSkinBake decides through cleanBomSkinBake (the bake index the sentinel maps to), and the
          material descriptor's skin bit (registration and the selected-face diagnostic) comes only from
          cleanFaceSkinBake.
  SYSAV   the system avatar's materials (llcleansysavatar.cpp: body and eyeball meshes) never set the skin bit.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "skin-sss-bakes"
STAGE = "source"
DESCRIPTION = "skin SSS classification: every BoM bake slot is skin except eyes; system avatar meshes never"
GUARDS = "Skin subsurface scattering on BoM eyes (smeared iris / pupil), or a second skin classifier."

VOVOLUME = "indra/newview/llvovolume.cpp"
DEFINES = "indra/llappearance/llavatarappearancedefines.h"
SYSAV = "indra/newview/llcleansysavatar.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _strip(src):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", src, flags=re.S)


def _function(src, signature):
    at = src.find(signature)
    if at < 0:
        return ""
    pos = src.find("{", at)
    depth, end = 1, pos + 1
    while depth and end < len(src):
        depth += {"{": 1, "}": -1}.get(src[end], 0)
        end += 1
    return src[at:end]


def _enum(defines):
    m = re.search(r"enum\s+EBakedTextureIndex\s*\{(.*?)\}", defines, re.S)
    return m.group(1) if m else ""


def _table_test(ctx, result, vov, defines):
    fn = _function(vov, "static bool cleanBomSkinBake(")
    body = _enum(defines)
    if not fn or not body:
        result.fail("TABLE: cleanBomSkinBake (%s) or EBakedTextureIndex (%s) not found" % (VOVOLUME, DEFINES))
        return False
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: the bake table was not compiled")
        return True
    src = ("namespace LLAvatarAppearanceDefines { enum EBakedTextureIndex {" + body + "}; }\n"
           + fn + "\n"
           "#include <cstdio>\n"
           "int main() {\n"
           "  using namespace LLAvatarAppearanceDefines;\n"
           "  int bad = 0;\n"
           "  for (int i = 0; i <= BAKED_NUM_INDICES; ++i) {\n"
           "    const EBakedTextureIndex b = EBakedTextureIndex(i);\n"
           "    const bool want = b != BAKED_EYES && b != BAKED_NUM_INDICES;\n"
           "    if (cleanBomSkinBake(b) != want) { std::printf(\"slot %d: skin=%d, want %d\\n\", i,"
           " int(cleanBomSkinBake(b)), int(want)); ++bad; }\n"
           "  }\n"
           "  return bad;\n"
           "}\n")
    with tempfile.TemporaryDirectory() as tmp:
        cpp = os.path.join(tmp, "skin_bakes.cpp")
        exe = os.path.join(tmp, "skin_bakes")
        with open(cpp, "w", encoding="utf-8") as f:
            f.write(src)
        c = subprocess.run([cxx, "-std=c++17", "-Wall", "-Wextra", "-Werror", cpp, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("TABLE: fixture compile failed:\n" + c.stdout + c.stderr)
            return False
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail("TABLE: cleanBomSkinBake must exclude exactly BAKED_EYES:\n" + r.stdout)
            return False
    return True


def run(ctx, result):
    vov = _strip(_read(ctx, VOVOLUME))
    defines = _strip(_read(ctx, DEFINES))
    sysav = _strip(_read(ctx, SYSAV))
    ok = _table_test(ctx, result, vov, defines)

    face = _function(vov, "static bool cleanFaceSkinBake(")
    if "cleanBomSkinBake(LLAvatarAppearanceDictionary::assetIdToBakedTextureIndex(" not in face:
        result.fail("ROUTE: cleanFaceSkinBake must decide through cleanBomSkinBake(assetIdToBakedTextureIndex(...))")
        ok = False
    sets = re.findall(r"\b(\w+)\.skin\s*=\s*([^;]*);", vov)
    for var, rhs in sets:
        if var in ("desc", "mdesc") and not rhs.strip().startswith("cleanFaceSkinBake("):
            result.fail("ROUTE: %s.skin = %s -- the skin bit comes only from cleanFaceSkinBake" % (var, rhs.strip()))
            ok = False
    if not any(var == "mdesc" for var, _ in sets):
        result.fail("ROUTE: registration (mdesc.skin = cleanFaceSkinBake(...)) not found in %s" % VOVOLUME)
        ok = False
    if re.search(r"\bmd\.skin\s*=", sysav):
        result.fail("SYSAV: %s sets a system avatar material's skin bit (eyeballs must never scatter)" % SYSAV)
        ok = False
    if ok:
        result.summary = "eyes excluded, one classifier, system avatar never skin"
