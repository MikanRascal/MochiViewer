"""#1693/#1694: validate the production parser and receive transaction before motion mutation."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

NAME = "pose-sync"
STAGE = "source"
DESCRIPTION = "pose receive validation, atomic multipart F/D, ordering/wrap and bounded warnings"
GUARDS = "Malformed or partial poses starting motions, overwriting valid state or marking a baseline (#1693)."


def function(source, signature):
    match = re.search(r"^" + re.escape(signature) + r"[^\n]*\n\{.*?^\}", source, re.M | re.S)
    if not match:
        raise ValueError("missing production function: " + signature)
    return match.group(0)


def check_source(source, header, result):
    receive = function(source, "void SLPoseSync::handlePoseLine(")
    apply = function(source, "bool SLPoseSync::applyRecords(")
    reject = function(source, "void SLPoseSync::rejectPose(")
    # Check ordering and the early return gates, not merely presence of validation.
    requirements = (
        (r"if \(!SLPoseSyncParser::parseLine\(fields, SLPoseQuant::decode64, line\)\)\s*"
         r"\{\s*rejectPose\(sender\);\s*return;\s*\}", receive, "parse failure must return"),
        (r"if \(result != SLPoseSyncParser::AssemblyResult::Complete &&\s*"
         r"result != SLPoseSyncParser::AssemblyResult::CompleteAfterGap\)\s*return;", receive,
         "partial assemblies must return before application"),
        (r"if \(!applyRecords\(remote, pose, full\)\)\s*return;", receive,
         "failed application must not mark baseline or refresh lifetime"),
        (r"const SLPoseSyncParser::ParsedPose& pose", apply, "applyRecords must consume parsed records"),
        (r"mMalformedFrom.size\(\) >= MAX_RATE_ENTRIES", reject, "warnings must have bounded sender state"),
        (r"getElapsedTimeF32\(\) >= MALFORMED_LOG_COOLDOWN", reject, "warnings must rate-limit senders"),
    )
    for pattern, text, why in requirements:
        if not re.search(pattern, text):
            result.fail(why)
    order = [receive.find(text) for text in (
        "SLPoseSyncParser::parseLine(", "dropRemote(key, true)", "Remote& remote = mRemotes[key]",
        "assembly.accept(", "if (result != SLPoseSyncParser::AssemblyResult::Complete",
        "if (!applyRecords(", "remote.mLastHeard.reset()", "remote.mHasBaseline = true")]
    if -1 in order or order != sorted(order):
        result.fail("validation/assembly/application must precede motion, baseline and lifetime mutation")
    if receive.count("applyRecords(") != 1 or re.search(
            r"(?:tryPosingAvatar|setPosingAvatarJoint|setJointTargetRotation|loadJointPosition|"
            r"loadJointScale|startBlend|cancelBoneBlend)\(", receive):
        result.fail("handlePoseLine must mutate motion only through the guarded applyRecords call")
    complete_gate = receive.find("if (result != SLPoseSyncParser::AssemblyResult::Complete")
    if any(match.start() < complete_gate for match in re.finditer(r"remote.mHasBaseline\s*=", receive)):
        result.fail("baseline mutation must follow complete-message assembly")
    if "const std::string& data" in apply or "decode64(" in apply or "parseRecords(" in apply:
        result.fail("applyRecords must never parse unvalidated wire input")
    if apply.find("for (const auto& record : pose.records)") > apply.find("animator.tryPosingAvatar("):
        result.fail("bone conversion must finish before starting the posing motion")
    if "mRemotes.size() >= MAX_REMOTES" not in receive or "SLPoseSyncParser::Assembly mDeltaAssembly" not in header:
        result.fail("remote/assembly storage must remain bounded and deltas must be assembled")
    drop = function(source, "void SLPoseSync::dropRemote(")
    if "stop_posing && it->second.mHasMotion" not in drop:
        result.fail("expiring stop tombstones must not stop a motion they never owned")
    tick = function(source, "void SLPoseSync::tick(")
    if "remote.mLastHeard.getElapsedTimeF32() > REMOTE_EXPIRY" not in tick or "dropRemote(key, true)" not in tick:
        result.fail("remote ordering/tombstones must expire with the normal stream lifetime")
    if not re.search(r"constexpr F32\s+REMOTE_EXPIRY\s*= 75.f;", source):
        result.fail("pose stream expiry must retain the existing 75-second compatibility window")
    if "mRemotes.erase(it)" not in drop:
        result.fail("dropping a remote must reset its sequence and pending assemblies")


def run(ctx, result):
    source = Path(ctx.path("indra/newview/slposesync.cpp")).read_text()
    header = Path(ctx.path("indra/newview/slposesync.h")).read_text()
    check_source(source, header, result)
    cxx = os.environ.get("CXX") or shutil.which("c++")
    if not cxx:
        result.fail("C++ compiler required for the production pose parser fixture")
        return
    math = Path(ctx.path("indra/newview/slposemath.cpp")).read_text()
    # Compile the actual handler and decoder bodies, with viewer gates/motion replaced by
    # a recording sink. This tests real mutation ordering without a viewer object/build.
    remote = re.search(r"    struct Remote\n    \{.*?\n    \};", header, re.S)
    if not remote:
        result.fail("missing production Remote state")
        return
    constants = "\n".join(re.findall(
        r"^constexpr (?:size_t|F32)\s+(?:MAX_REMOTES|MAX_RATE_ENTRIES|MALFORMED_LOG_COOLDOWN)\s*=.*?;", source, re.M))
    decoder = (re.search(r'^constexpr char B64\[\].*?;', math, re.M).group(0) + "\n" +
               function(math, "S32 b64Value(") + "\n" + function(math, "std::string encode64(") + "\n" +
               function(math, "bool decode64("))
    cache = Path.home() / ".cache/slipstream-build-tmp"
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="pose-sync-", dir=cache) as tmp:
        Path(tmp, "pose_sync_types.inc").write_text(
            remote.group(0).replace("struct Remote", "struct ProductionRemote") + "\n" + constants +
            "\nnamespace SLPoseQuant {\n" + decoder + "\n}\n")
        Path(tmp, "pose_sync_receive.inc").write_text(
            function(source, "void SLPoseSync::handlePoseLine(") + "\n" +
            function(source, "void SLPoseSync::rejectPose(") + "\n")
        exe = str(Path(tmp, "test_pose_sync"))
        command = [cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
                   "-I" + ctx.path("indra/newview"), "-I" + tmp,
                   ctx.path("scripts/check/test_pose_sync.cpp"), "-o", exe]
        for cmd in (command, [exe]):
            proc = subprocess.run(cmd, capture_output=True, text=True)
            if proc.returncode:
                result.fail("fixture failed:\n" + proc.stdout + proc.stderr)
                return
    result.summary = "production parser + receive transaction: malformed/partial unchanged, F/D/X order, wrap, limits"
