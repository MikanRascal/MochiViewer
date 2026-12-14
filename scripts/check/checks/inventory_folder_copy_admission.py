"""Compile the actual recursive-copy replacement and typed public producers."""
import runpy
from pathlib import Path
import re

NAME = "inventory-folder-copy-admission"
STAGE = "source"
DESCRIPTION = "Recursive folder copy: bounded ID plan, typed producers and exact accepted content cursor"
GUARDS = "#1734: recursive producer overflow, raw category capture, refused callback loss or accepted-prefix replay"


def fixture(root):
    root = Path(root)
    helper = runpy.run_path(str(root / "scripts/check/checks/_admission_fixture.py"))
    read = lambda name: (root / name).read_text()
    # Same declared inert value/model/transport boundaries as the UI fixture.
    prefix = read("scripts/check/inventory_bridge_admission_fixture.cpp.in").split("// Inspect bounded ownership")[0]
    prefix = prefix.replace("@ADMISSION@", helper["header"](root / "indra/llcommon/lladmission.h"))
    prefix = prefix.replace("@BYTE_CHARGE@", helper["header"](root / "indra/llmessage/lladmissionutil.h"))
    source = read("indra/newview/llinventoryfunctions.cpp")
    public = []
    for match in re.finditer(r"^LLAdmission copy_inventory_category(?:_content)?\(", source, re.M):
        text = source[match.start():]
        public.append(helper["body"](text, text[:text.index("(") + 1]))
    unit = read("scripts/check/inventory_folder_copy_admission_fixture.cpp.in")
    methods = "class LLInventoryFolderCopySource;\n" + helper["body"](source, "class LLFolderCopyLinkResult :") + ";\n"
    methods += helper["body"](source, "class LLInventoryFolderCopySource\n{") + ";\n"
    methods += helper["body"](source, "LLFolderCopyLinkResult::~LLFolderCopyLinkResult()")
    unit = unit.replace("@BOUNDARIES@", prefix)
    unit = unit.replace("@BOOST_CALLBACK@", helper["body"](read("indra/newview/llviewerinventory.h"), "class LLBoostFuncInventoryCallback:") + ";")
    unit = unit.replace("@COPY_FOLDER_CB@", helper["body"](source, "static void copy_folder_cb("))
    unit = unit.replace("@SOURCE@", methods).replace("@PRODUCERS@", "\n".join(public))
    return unit


def run(ctx, result):
    helper = runpy.run_path(ctx.path("scripts/check/checks/_admission_fixture.py"))
    try:
        helper["execute"](ctx, result, fixture(ctx.root), "folder-copy")
    except (OSError, ValueError) as error:
        result.fail(str(error))
    if result.passed:
        result.summary = "actual plan/producer/dispatch/callback bodies: recursive IDs, second-op Busy/OOM, raw-source deletion, duplicate/partial completion, pause/resume, count/bytes and no uncertain replay"
