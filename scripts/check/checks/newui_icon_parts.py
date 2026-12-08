"""The kit's drawn icons keep their shape in every document (#1669).

A drawn icon (<ic name="x"/>) is built from child boxes named by ssnewuikitstyle.cpp's kIcons table
(class "a", "b", "head", ...). A document rule for one of those names that is not scoped under the
document's own class restyles the icon's parts: Pose Studio's buttons were `.b`, which broke the
window frame's close "x" (and its grip). Every new-UI document header is scanned for a selector that
begins with an icon part's class.
"""
import re
from pathlib import Path

NAME = "newui-icon-parts"
STAGE = "source"
DESCRIPTION = "no document styles a kit icon part (.a / .b / .head ...) unscoped"
GUARDS = "A window's own CSS class collides with a drawn icon's part and breaks the close button or grip."


def run(ctx, result):
    root = Path(ctx.root)
    kit = (root / "indra/newview/ssnewuikitstyle.cpp").read_text(encoding="utf-8")
    table = kit[kit.index("const IconParts kIcons[]"):]
    table = table[:table.index("};")]
    parts = set()
    for group in re.findall(r'\{\s*"\w+",\s*\{([^}]*)\}', table):
        parts.update(re.findall(r'"(\w[\w-]*)"', group))
    if len(parts) < 10:
        result.fail("could not read kIcons from ssnewuikitstyle.cpp (%d parts)" % len(parts))
        return
    pattern = re.compile(r'(?:^|[{},])\s*\.(%s)(?=[\s.:{,>#\[])' % "|".join(sorted(map(re.escape, parts))), re.M)
    docs = sorted(set((root / "indra/newview").glob("*doc.h")) | set((root / "indra/newview").glob("*docs.h")))
    bad = []
    for doc in docs:
        text = doc.read_text(encoding="utf-8", errors="replace")
        for m in pattern.finditer(text):
            line = text.count("\n", 0, m.start(1)) + 1
            bad.append("%s:%d: unscoped .%s styles the kit's icon part of that name" % (doc.name, line, m.group(1)))
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "%d document headers, %d icon part classes: none styled unscoped" % (len(docs), len(parts))
