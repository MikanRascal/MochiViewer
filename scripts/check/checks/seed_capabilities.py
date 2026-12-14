"""#1731 bounded seed state with fake clocks/capability server callbacks."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from checks._packages import include_flags, package_include

NAME = "seed-capabilities"
STAGE = "source"
DESCRIPTION = "bounded seed generation/single-flight/retry/role upgrade and subset fallback CPU fixtures"
GUARDS = "#1731: nested retry storms, stale URL grants, child partial grants advertised as full and missing subset fallback"


def _function(code, signature):
    begin = code.index(signature)
    return code[begin:code.index("\n}\n", begin) + 3]


def _client_fixture(ctx):
    region = Path(ctx.path("indra/newview/llviewerregion.cpp")).read_text(encoding="utf-8")
    header = Path(ctx.path("indra/newview/llviewerregion.h")).read_text(encoding="utf-8")
    agent = Path(ctx.path("indra/newview/llagent.cpp")).read_text(encoding="utf-8")
    world = Path(ctx.path("indra/newview/llworld.cpp")).read_text(encoding="utf-8")
    startup = Path(ctx.path("indra/newview/llstartup.cpp")).read_text(encoding="utf-8")
    app = Path(ctx.path("indra/newview/llappviewer.cpp")).read_text(encoding="utf-8")
    ais = Path(ctx.path("indra/newview/llaisapi.cpp")).read_text(encoding="utf-8")
    fixture = Path(ctx.path("scripts/check/seed_client_fixture.cpp.in")).read_text(encoding="utf-8")
    assigned = agent.index("    mRegionp = regionp;", agent.index("void LLAgent::setRegion("))
    assignment = agent[assigned:agent.index("    // Region ring cap", assigned)]
    world_begin = world.index("\n{", world.index("LLViewerRegion* LLWorld::addRegion(")) + 2
    prelude = world[world_begin:world.index("    U32 iindex = 0;", world_begin)]
    if 'seedUrl' in prelude or 'getCapability("Seed")' in prelude:
        raise ValueError("world replacement must never copy old seed")
    stash = world.index("        if (regionp && !rs.mSeedCap.empty())")
    stash = world[stash:world.index("\n        }", stash) + len("\n        }")]
    state = header.index("    typedef enum\n    {\n        CAPABILITIES_STATE_INIT")
    state = header[state:header.index(" eCababilitiesState;", state) + len(" eCababilitiesState;")]
    glob = region.index("LLSeedCapabilities::WorkerTable sSeedWorkers;")
    glob = region[glob:region.index("} // anonymous namespace", glob)]
    scope = region.index("class SeedRequestScope\n")
    scope = region[scope:region.index("\n};", scope) + 3]
    snippets = {"AGENT_ASSIGNMENT": assignment, "WORLD_REPLACEMENT": prelude,
                "FRESH_STASH": stash, "READY_ENUM": state, "GLOBAL_ADMISSION": glob, "SCOPE": scope}
    initial = startup.index("        LLViewerRegion *regionp = LLWorld::getInstance()->getRegionFromHandle(gFirstSimHandle);")
    initial = startup[initial:startup.index("        // Set agent's initial position", initial)]
    if initial.count("gAgent.setRegion(regionp);") != 1 or initial.count("do_startup_frame();") != 2:
        raise ValueError("initial startup must assign once and retain both frame calls")
    if initial.index("gAgent.setRegion(regionp);") > initial.index("regionp->setSeedCapability("):
        raise ValueError("initial agent identity must precede its first seed request")
    snippets["INITIAL_STARTUP"] = initial
    ais_names = []
    for identifier in ("INVENTORY_CAP_NAME", "LIBRARY_CAP_NAME"):
        start = ais.index("const std::string AISAPI::" + identifier)
        ais_names.append(ais[start:ais.index(";", start) + 1])
    snippets["AIS_NAMES"] = "\n".join(ais_names) + "\n" + _function(ais, "void AISAPI::getCapNames(")
    world_tick = _function(world, "void LLWorld::updateRegions(")
    if not world_tick.rstrip().endswith("LLViewerRegion::serviceSeedClients(); // final action, outside borrowed region iteration\n}"):
        raise ValueError("normal seed scheduler must be final, after all world iteration")
    if "return;" in world_tick or world_tick.count("serviceSeedClients()") != 1:
        raise ValueError("normal scheduler must not have bypassing return or duplicate dispatch")
    for signature in ("void LLViewerRegion::idleUpdate(", "void LLViewerRegion::lightIdleUpdate("):
        if "serviceSeed" in _function(region, signature):
            raise ValueError("borrowed render iteration must not dispatch seed work")
    snippets["WORLD_TICK"] = world_tick
    paced = _function(app, "bool serviceTransportUntilRenderDeadline(")
    peer = paced.index("pumpTransportPeerContinuations();")
    seed_tick = paced.index("LLViewerRegion::serviceSeedClients();")
    wait = paced.index("const auto waitDeadline")
    if not peer < seed_tick < wait or paced.count("serviceSeedClients()") != 1:
        raise ValueError("paced scheduler must follow peer continuation and precede wait")
    # Newer #1727 scheduler delegates owner-OFF pacing to this production
    # helper. Compile its complete body before the caller, never a stub.
    http_paced = "bool serviceHttpUntilRenderDeadline("
    snippets["HTTP_PACED_TICK"] = _function(app, http_paced) if http_paced in app else ""
    if "serviceHttpUntilRenderDeadline(" in paced and not snippets["HTTP_PACED_TICK"]:
        raise ValueError("paced scheduler references an unavailable production HTTP helper")
    snippets["PACED_TICK"] = paced
    for marker, signature in (
        ("SEED_REGION", "LLViewerRegion* LLViewerRegionImpl::seedRegion("),
        ("SEED_CORO", "void LLViewerRegionImpl::requestBaseCapabilitiesCoro("),
        ("FULL_NAMES", "void LLViewerRegionImpl::buildCapabilityNames("),
        ("CANCEL", "void LLViewerRegion::cancelSeedCapabilities("),
        ("STOP", "void LLViewerRegion::stopEventPoll("),
        ("SET_SEED", "void LLViewerRegion::setSeedCapability("),
        ("PROMOTE", "void LLViewerRegion::promoteSeedCapabilities("),
        ("SERVICE", "void LLViewerRegion::serviceSeedCapabilities("),
        ("SERVICE_CLIENTS", "void LLViewerRegion::serviceSeedClients("),
        ("LAUNCH", "void LLViewerRegion::launchSeedRequest("),
        ("STAGE", "void LLViewerRegion::stageSeedCapabilities("),
        ("GET", "std::string LLViewerRegion::getCapability("),
        ("FULL_READY", "bool LLViewerRegion::fullCapabilitiesReceived("),
        ("READY", "bool LLViewerRegion::capabilitiesReceived("),
        ("SIGNAL_READY", "void LLViewerRegion::setCapabilitiesReceived("),
        ("PUBLISH_READY", "void LLViewerRegion::publishSeedReady("),
        ("FEATURE_REGION", "LLViewerRegion* LLViewerRegionImpl::featureRegion("),
        ("FEATURE_CORO", "void LLViewerRegionImpl::requestSimulatorFeatureCoro("),
        ("FEATURE_MARK", "void LLViewerRegion::requestSimulatorFeatures("),
        ("FEATURE_LAUNCH", "void LLViewerRegion::launchSimulatorFeatures("),
    ):
        snippets[marker] = _function(region, signature)
    for marker, snippet in snippets.items():
        fixture = fixture.replace("/* PRODUCTION_" + marker + " */", snippet)
    if "/* PRODUCTION_" in fixture:
        raise ValueError("seed fixture extraction incomplete")
    return fixture


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++")
    if not cxx:
        result.fail("C++ compiler required for seed state fixtures")
        return
    with tempfile.TemporaryDirectory(prefix="seed-state-") as tmp:
        exe = os.path.join(tmp, "fixture")
        try:
            compiled = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                       "-I" + ctx.path("indra/newview"), ctx.path("scripts/check/test_seed_capabilities.cpp"),
                                       "-o", exe], capture_output=True, text=True, timeout=60)
            if compiled.returncode:
                result.fail("seed fixture compile failed:\n" + compiled.stdout + compiled.stderr)
                return
            ran = subprocess.run([exe], capture_output=True, text=True, timeout=15)
            if ran.returncode:
                result.fail("seed fixture failed:\n" + ran.stdout + ran.stderr)
                return
            result.summary = ran.stdout.strip()
            source = os.path.join(tmp, "client.cpp")
            with open(source, "w", encoding="utf-8") as stream:
                stream.write(_client_fixture(ctx))
            found = package_include(ctx, "boost/signals2.hpp")
            boost = Path(ctx.options["seed_boost_root"]) if "seed_boost_root" in ctx.options else (found.parent if found else Path("/usr"))
            if not (boost / "include/boost/signals2.hpp").exists():
                result.fail("actual signal lifetime fixture needs Boost headers (--opt seed_boost_root=DIR)")
                return
            compiled = subprocess.run([cxx, "-std=c++17", "-O1", "-g", "-pthread",
                                       "-I" + str(boost / "include"), "-Wall", "-Wextra", "-Werror",
                                       "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                                       "-I" + ctx.path("indra/newview"), "-I" + ctx.path("indra/llcommon"),
                                       source, "-o", exe], capture_output=True, text=True, timeout=90)
            if compiled.returncode:
                result.fail("actual seed callback fixture compile failed:\n" + compiled.stdout + compiled.stderr)
                return
            ran = subprocess.run([exe], capture_output=True, text=True, timeout=20,
                                 env={**os.environ, "ASAN_OPTIONS": "detect_leaks=1:halt_on_error=1"})
            if ran.returncode:
                result.fail("actual seed callback fixture failed:\n" + ran.stdout + ran.stderr)
                return
            result.summary += "; " + ran.stdout.strip() + "; ASan/UBSan"
        except subprocess.TimeoutExpired:
            result.fail("bounded seed fixture compile/run timed out")
        except ValueError as exc:
            result.fail(str(exc))
