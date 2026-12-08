"""All actual public AIS command factories, no network execution."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME = "ais-command-admission"
STAGE = "source"
DESCRIPTION = "all 16 public AIS commands refuse before capture and preserve original callback/body"
GUARDS = "AIS posts a callback before capacity exists or consumes source writes on Busy/OOM/Closed."


def without_includes(source):
    import re
    return re.sub(r'^#include[^\n]*', '', source, flags=re.M)


def fixture(root):
    root = Path(root)
    source = (root / "indra/newview/llaisapi.cpp").read_text()
    assert "sPostponedQuery" not in source and "void AISAPI::onIdle" not in source
    # The command implementations are contiguous and have no network execution
    # outside the unchanged Invoke methods, replaced here by inert dependencies.
    methods = source[source.index("LLAdmission AISAPI::CreateInventory("):
                     source.index("/*static*/\nvoid AISAPI::onUpdateReceived(")]
    header = (root / "indra/newview/llaisapi.h").read_text()
    command_class = body(header, "class AISAPI\n") + ";"
    manager = (root / "indra/llmessage/llcoproceduremanager.h").read_text()
    factory = body(manager, "class CoProcedureFactory") + ";"
    template = (root / "scripts/check/ais_command_admission_fixture.cpp.in").read_text()
    for marker, value in {
        "@KIND@": body(manager, "enum class WorkClass") + ";",
        "@ADMISSION@": without_includes((root / "indra/llcommon/lladmission.h").read_text()),
        "@PAYLOAD@": without_includes((root / "indra/llmessage/lladmissionutil.h").read_text()),
        "@FACTORY@": factory, "@CLASS@": command_class, "@METHODS@": methods,
    }.items():
        template = template.replace(marker, value)
    return template


def run(ctx, result):
    include = ["-I" + ctx.path("indra/llcommon")]
    if ctx.options.get("boost_include"):
        include += ["-I" + ctx.options["boost_include"]]
    execute(ctx, result, fixture(ctx.root), "ais", include)
    result.summary = "all actual16 methods: Busy/Closed/no-cap/OOM, reservation before callback capture and accepted body lifetime; inert HTTP"
