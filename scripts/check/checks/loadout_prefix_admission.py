"""Actual loadout root, bounded folder coalescer and typed links with inert inventory edges."""
import os
from pathlib import Path
from checks._admission_fixture import body, header, execute
from checks._packages import include_flags, package_include
NAME = 'loadout-prefix-admission'
STAGE = 'source'
DESCRIPTION = 'actual admitted loadout source retains parent/category IDs and slots through link refusal'
GUARDS = 'Busy creates another folder, drops slots, marks worn before link acceptance, or resurrects a retired owner.'


def fixture(root):
    root = Path(root)
    source = (root/'indra/newview/gmdxloadouts.cpp').read_text()
    declaration = header(root/'indra/newview/gmdxloadouts.h').replace('#pragma once', '').replace('private:', 'public:')
    controller = body(source, 'struct GMDXLoadouts::CreateSource :') + ';'
    methods = '\n'.join(body(source, s) for s in (
        'LLAdmission GMDXLoadouts::tryWithFolder(', 'void GMDXLoadouts::withFolder(',
        'LLAdmission GMDXLoadouts::tryLinkSlots(', 'bool GMDXLoadouts::linkSlots(',
        'void GMDXLoadouts::createLoadout('))
    unit = (root/'scripts/check/loadout_prefix_fixture.cpp.in').read_text()
    return unit.replace('@ADMISSION@', header(root/'indra/llcommon/lladmission.h')).replace(
        '@CLASS@', declaration).replace('@CONTROLLER@', controller).replace('@METHODS@', methods).replace(
        '@CLEAN@', body(source, 'std::string clean_name('))


def run(ctx,result):
    found = package_include(ctx, "boost/function.hpp")
    boost = Path(ctx.options["seed_boost_root"]) if "seed_boost_root" in ctx.options else (found.parent if found else Path("/usr"))
    if not (boost / "include/boost/function.hpp").exists():
        result.fail("native Boost callback boundary needs Boost headers (--opt seed_boost_root=DIR)")
        return
    execute(ctx, result, fixture(ctx.root), "loadout-prefix", include=("-I" + str(boost / "include"),))
    result.summary = 'actual class/root/coalescer/links: reserve-before-write, known8MiB graph, confirmed IDs through Busy/OOM, duplicate Save coalescing, accepted links once before worn, unknown-null no recreate, synchronous completion, waiter caps/copy faults and retired-owner fencing'
