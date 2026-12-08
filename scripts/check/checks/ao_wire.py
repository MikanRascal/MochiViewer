"""AO script protocol v2: reversible names and bounded private error replies."""
import os
import shutil
import subprocess
import tempfile

NAME = "ao-wire"
STAGE = "source"
DESCRIPTION = "AO name escaping in both directions; invalid-channel errors share reply budget"
GUARDS = "Commas/equal signs break AO set selection or status parsing; invalid channels fail silently"


def run(ctx, result):
    with open(ctx.path("indra/newview/slaoengine.cpp"), encoding="utf-8") as stream:
        source = stream.read()
    parser = source[source.index('bool SLAOEngine::processOwnerSay('):source.index('void SLAOEngine::releaseHolds(')]
    status = source[source.index('void SLAOEngine::sendStatusReply('):source.index('// /ao chat command')]
    for passed, reason in [
        ('"slao:set2:"' in parser and 'SLAOWire::decodeName(behaviour.substr(10), name)' in parser,
         "decode percent-encoded set2 names after command/parameter split"),
        ('"slao:set:"' in parser and 'selectSetByName(behaviour.substr(9))' in parser,
         "legacy set names must remain literal"),
        ('SLAOWire::encodeName(set ? set->mName' in status, "status set field must be encoded"),
        ('PROTOCOL_VERSION = SLAOWire::VERSION' in source, "status must advertise v2"),
        ('if (!SLAOWire::validChannel(channel))' in status and
         'SLAOWire::ERROR_CHANNEL, "slao,2,error,invalid_channel"' in status,
         "invalid channels must receive only the generic error on fixed positive channel"),
        (status.index('if (++mStatusReplies > STATUS_REPLY_MAX)') < status.index('SLAOWire::validChannel'),
         "errors must share status reply budget"),
        ('kept += (kept.empty() ? "" : ",") + token;' in parser, "mixed RLV tokens must stay unchanged"),
    ]:
        if not passed:
            result.fail(reason)
    cxx = os.environ.get("CXX") or shutil.which("c++")
    if not cxx:
        result.fail("C++ compiler required for AO CPU fixtures")
        return
    with tempfile.TemporaryDirectory(dir=ctx.root) as tmp:
        exe = os.path.join(tmp, "ao_wire")
        compiled = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                   "-I" + ctx.path("indra/newview"), ctx.path("scripts/check/test_ao_wire.cpp"),
                                   "-o", exe], capture_output=True, text=True)
        if compiled.returncode:
            result.fail(compiled.stdout + compiled.stderr)
            return
        ran = subprocess.run([exe], capture_output=True, text=True)
        if ran.returncode:
            result.fail(ran.stdout + ran.stderr)
    result.summary = "strict CPU escaping/channel fixtures + production parser/reply source guards"
