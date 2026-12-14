"""Execute the loadout folder controllers with inert inventory/settings edges."""
import os
from pathlib import Path
from checks._admission_fixture import body, header, execute
from checks._packages import include_flags, package_include

NAME = "loadout-admission"
STAGE = "source"
DESCRIPTION = "bounded loadout callback owners and refusal cleanup without false folder completion"
GUARDS = "Folder callbacks grow, Busy leaves an owner stuck, or failed folder creation detaches an item."


def run(ctx, result):
    root = Path(ctx.root)
    source = (root / "indra/newview/gmdxloadouts.cpp").read_text()
    selected = "\n".join(body(source, marker) for marker in (
        "LLAdmission GMDXLoadouts::tryWithFolder(",
        "void GMDXLoadouts::withFolder(", "void GMDXLoadouts::withSubfolder("))
    part = body(source, "void GMDXLoadouts::setPartWorn(")
    assert part.index("if (sPendingNotWorn.erase(part) && dest.notNull())") < part.index("removeItemFromAvatar(object)")
    # Prefix/graph/mark-worn behavior is executed against the actual source
    # controller by loadout-prefix-admission; do not pin the removed nested callback.
    unit = (root / "scripts/check/loadout_admission_fixture.cpp.in").read_text()
    unit = unit.replace("@ADMISSION@", header(root / "indra/llcommon/lladmission.h"))
    found = package_include(ctx, "boost/function.hpp")
    boost = Path(ctx.options["seed_boost_root"]) if "seed_boost_root" in ctx.options else (found.parent if found else Path("/usr"))
    if not (boost / "include/boost/function.hpp").exists():
        result.fail("native Boost callback boundary needs Boost headers (--opt seed_boost_root=DIR)")
        return
    execute(ctx, result, unit.replace("@METHODS@", selected), "loadout", include=("-I" + str(boost / "include"),))
    result.summary = "actual folder controllers: callback/count/byte caps, Busy and copy-OOM cleanup, coalesced replies; inert inventory/settings; detach and declared-graph source guards"
