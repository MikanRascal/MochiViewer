"""Source guard: every bindless (runtime-sized) descriptor array index is nonuniformEXT.

Inside one draw or dispatch the index into a runtime-sized sampler array (uTextures[],
RmlUi's images[]) is not dynamically uniform: a multi-draw's fragments from different draws,
or different materials / instances, share a subgroup. Without nonuniformEXT the driver may
load ONE descriptor per subgroup (AMD scalarises it: readfirstlane), so whole waves -- 8 x 8 /
8 x 4 screen blocks -- sample another texture: blocky holes and "other texture" squares that
NVIDIA never shows (#1773 / #1777 investigation: all accesses were qualified at the time;
this keeps it that way).
  QUALIFIED   every `<array>[...]` index of a runtime-sized `uniform sampler*/texture*/image*
              <array>[]` declared in indra/vkclean/shaders is `nonuniformEXT(...)` or an
              integer literal. A provably uniform index (push constant only) may opt out with
              `// nonuniform-ok` on its line.
"""
import os
import re

NAME = "bindless-nonuniform"
STAGE = "source"
DESCRIPTION = "Bindless descriptor array indices in vkclean shaders are nonuniformEXT"
GUARDS = ("#1773 / #1777: blocky holes / wrong-texture squares on AMD only (a wave samples one "
          "descriptor when the index is not marked non-uniform).")

SHADER_DIR = "indra/vkclean/shaders"
EXTS = (".frag", ".vert", ".comp", ".glsl", ".task", ".mesh", ".rgen", ".rchit", ".rahit", ".rmiss",
        ".geom", ".tesc", ".tese")
DECL = re.compile(r"\buniform\s+(?:[iu]?sampler\w*|[iu]?texture\w*|[iu]?image\w*)\s+(\w+)\s*\[\s*\]")


def _strip_comments(text):
    # Keep line structure (block comments become spaces / newlines) so line numbers hold.
    text = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m.group(0)), text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def _index_expr(text, open_pos):
    """The text between the '[' at open_pos and its matching ']' (None if unbalanced)."""
    depth = 0
    for i in range(open_pos, len(text)):
        c = text[i]
        if c == "[":
            depth += 1
        elif c == "]":
            depth -= 1
            if depth == 0:
                return text[open_pos + 1:i]
    return None


def run(ctx, result):
    root = ctx.path(SHADER_DIR)
    files = sorted(f for f in os.listdir(root) if f.endswith(EXTS))
    sources = {}
    arrays = set()
    for f in files:
        raw = open(os.path.join(root, f), encoding="utf-8").read()
        sources[f] = raw
        for m in DECL.finditer(_strip_comments(raw)):
            arrays.add(m.group(1))
    if not arrays:
        result.fail("no runtime-sized descriptor array found in %s (uTextures[] moved?)" % SHADER_DIR)
        return
    use = re.compile(r"\b(" + "|".join(sorted(re.escape(a) for a in arrays)) + r")\s*\[")
    bad = []
    checked = 0
    for f, raw in sources.items():
        raw_lines = raw.split("\n")
        text = _strip_comments(raw)
        for m in use.finditer(text):
            line_no = text.count("\n", 0, m.start()) + 1
            if "nonuniform-ok" in raw_lines[line_no - 1]:
                continue
            expr = _index_expr(text, m.end() - 1)
            if expr is None:
                bad.append("%s:%d: unbalanced index of %s[" % (f, line_no, m.group(1)))
                continue
            e = expr.strip()
            if e == "":
                continue   # the declaration `name[]`
            checked += 1
            if re.fullmatch(r"\d+u?", e) or e.startswith("nonuniformEXT("):
                continue
            bad.append("%s:%d: %s[%s] -- index not wrapped in nonuniformEXT()" % (f, line_no, m.group(1), e))
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "%d bindless array indices (%s) all nonuniformEXT" % (checked, ", ".join(sorted(arrays)))
