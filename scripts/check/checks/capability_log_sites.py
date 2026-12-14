"""Compile exact approved AIS and seed logger sites; callbacks/options untouched."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

NAME = "capability-log-sites"
STAGE = "source"
DESCRIPTION = "AIS, known seed/P2P and ChatHistory log privacy (exact statement fixtures)"
GUARDS = "#1738: cap bearer URLs, payloads, server error text and inventory names in any logger level"


def _logs(code):
    code = re.sub(r"^\s*//[^\n]*", "", code, flags=re.M)
    return re.findall(r"\bLL_(?:DEBUGS|WARNS|INFOS)\b[\s\S]*?LL_ENDL;", code)


def run(ctx, result):
    ais = Path(ctx.path("indra/newview/llaisapi.cpp")).read_text(encoding="utf-8")
    selected = []
    labels = ("AIS category purge", "AIS item purge", "AIS failed response fields", "AIS result fields",
              "AIS library category copy", "AIS category updated", "AIS category version update",
              "AIS reconciliation read not admitted")
    for statement in _logs(ais):
        if (re.search(r"<<\s*url\b(?!\.size\()", statement) or "getName()" in statement
                or "error_description" in statement or "ll_pretty_print_sd" in statement
                or re.search(r"<<\s*(?:result|newInventory)\s*<<", statement)
                or "status.toString()" in statement):
            result.fail("AIS logging bypasses bounded host/count/status privacy")
        if "LLSafeLog::host(" in statement or any(label in statement for label in labels):
            selected.append(statement)
    seeds = []
    for rel in ("llstartup.cpp", "llworld.cpp", "llviewermessage.cpp"):
        code = Path(ctx.path("indra/newview/" + rel)).read_text(encoding="utf-8")
        for statement in _logs(code):
            if "Calling setSeedCapability" in statement or "TeleportFinish message params are:" in statement:
                if "LLSafeLog::host(" not in statement:
                    result.fail(rel + ": known seed log bypasses host display")
                seeds.append(statement)
    if len(seeds) != 5 or len(selected) < 15:
        result.fail("review changed AIS/seed site inventory: %d AIS, %d seed" % (len(selected), len(seeds)))
        return
    chat = Path(ctx.path("indra/newview/llimview.cpp")).read_text(encoding="utf-8")
    chat_sites = []
    for statement in _logs(chat):
        if "No ChatSessionRequest capability;" in statement or "P2P voice start failed status=" in statement or "Failed to start p2p session:" in statement:
            if re.search(r"<<\s*(?:postData|result)\s*<<", statement) or re.search(
                    r"\b(?:sessionID|tempSessionId|otherParticipantId|creatorId)\b", statement):
                result.fail("known chat start logger streams payload or identity")
            chat_sites.append(statement)
    if len(chat_sites) != 3:
        result.fail("review known chat start site inventory")
        return
    history_start = chat.index('void chatterBoxHistoryCoro(std::string url, LLUUID sessionId, std::string from, std::string message, U32 timestamp)\n{')
    history = chat[history_start:chat.index("\n}\n", history_start) + 3]
    history_sites = _logs(history)
    if "LOG_UNHANDLED_EXCEPTION(" in history:
        result.fail("ChatHistory exception logging can expose untrusted diagnostic text")
    for statement in history_sites:
        if (re.search(r"\b(?:sessionId|from|message|timestamp|httpResults)\b", statement)
                or re.search(r"<<\s*(?:url|postData|history|result)\s*<<", statement)
                or "status.toString()" in statement):
            result.fail("ChatHistory logger streams identity, message, payload or raw endpoint")
    if len(history_sites) != 8:
        result.fail("review changed ChatHistory log inventory")
        return
    fixture = Path(ctx.path("scripts/check/capability_log_sites_fixture.cpp.in")).read_text(encoding="utf-8")
    fixture = fixture.replace("/* ACTUAL_AIS_LOGS */", "\n".join(selected))
    fixture = fixture.replace("/* ACTUAL_SEED_LOGS */", "\n".join(seeds))
    fixture = fixture.replace("/* ACTUAL_CHAT_LOGS */", "\n".join(chat_sites))
    fixture = fixture.replace("/* ACTUAL_HISTORY_LOGS */", "\n".join(history_sites))
    cxx = os.environ.get("CXX") or shutil.which("c++")
    if not cxx:
        result.fail("C++ compiler required for actual capability log-site fixtures")
        return
    with tempfile.TemporaryDirectory(prefix="cap-log-sites-") as tmp:
        source, exe = Path(tmp)/"sites.cpp", Path(tmp)/"sites"
        source.write_text(fixture, encoding="utf-8")
        try:
            compiled = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                       "-I" + ctx.path("indra/llcommon"), str(source), "-o", str(exe)],
                                      capture_output=True, text=True, timeout=60)
            if compiled.returncode:
                result.fail(compiled.stdout + compiled.stderr)
                return
            ran = subprocess.run([str(exe)], capture_output=True, text=True, timeout=15)
            if ran.returncode:
                result.fail(ran.stdout + ran.stderr)
                return
            result.summary = "%d actual AIS + %d actual seed + %d known chat + %d ChatHistory sites; %s" % (len(selected), len(seeds), len(chat_sites), len(history_sites), ran.stdout.strip())
        except subprocess.TimeoutExpired:
            result.fail("bounded capability log-site fixture timed out")
