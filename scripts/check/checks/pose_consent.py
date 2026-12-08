"""Consent v3 CPU fixtures and production integration guards (#1694)."""
import os
import shutil
import subprocess
import tempfile

NAME = "pose-consent"
STAGE = "source"
DESCRIPTION = "fresh CSPRNG consent nonce, legacy ambiguity, expiry, confirm filtering, detach seq"
GUARDS = "Consent tag collision/downgrade, unexpired dialog grants, text-box grants, stale detach stop"


def run(ctx, result):
    def read(path):
        with open(ctx.path(path), encoding="utf-8") as stream:
            return stream.read()

    source = read("indra/newview/slposesync.cpp")
    helper = read("indra/newview/app_settings/slbridge/slipstream_helper.lsl")
    dialogs = read("indra/newview/llviewermessage.cpp")
    bridge = read("indra/newview/slbridge.cpp")
    checks = [
        ('SLPoseConsent::requestTag(sender.asString(), nonce)' in source, "derive tag from verified sender"),
        ('SLPoseConsent::newNonce(RAND_bytes)' in source, "nonce must use OpenSSL CSPRNG"),
        ('if (nonce.empty())' in source and 'reason = "unavailable"' in source, "RNG failure must fail closed"),
        ('bridge.sendControl("ask3|"' in source and '+ nonce + "|" + tag' in source,
         "v3 ask command must supply both raw nonce and bound button tag"),
        ('"R3|" + targetText + "|" + nonce' in helper, "public R3 must carry raw nonce, not derived tag"),
        ('SLPoseConsent::uniqueMatch(' in source, "resolve ambiguity before granting"),
        ('entry.second.getElapsedTimeF32() <= PENDING_EXPIRY' in source, "expired request must not grant"),
        ('SLPoseConsent::grantExpired(' in source, "all remote grants must expire"),
        ('mGrantRenewals[pair_t(poser, target)].reset();' in source, "Accept and G1 must start renewal timer"),
        ('llRegionSay(POSE_CHANNEL, "R3|"' in helper and 'cmd == "ask3"' in helper, "helper must announce v3 requests"),
        ('llStringLength(arg) != 70' in helper and '#slb:err|ask|' in helper, "invalid helper requests must report error"),
        ('llList2String(f, 2) != "L"' in helper, "look-at counter must not change pose sequence"),
        ('P1|0|X|' not in helper and helper.count('gPoseSeq = (gPoseSeq + 1) & 65535;') == 2,
         "detach stops must continue pose sequence with wrap"),
        ('Accept" + version + " " + tag' in helper and 'Stop" + version + " " + tag' in helper,
         "request and stop buttons must carry the same poser-bound tag"),
        ('version == getScriptVersion() && channel > 0' in bridge, "helper source version must gate readiness"),
    ]
    # process_script_dialog handles both llDialog and llTextBox (the callback handles TEXTBOX_MAGIC_TOKEN).
    dialog = dialogs[dialogs.index('void process_script_dialog('):]
    gate = dialog.index('if (chat_channel == SLBridge::CONFIRM_CHANNEL)')
    after_gate = dialog[gate:dialog.index('LLSD args;', gate)]
    checks.append(('return;' in after_gate and gate < dialog.index('LLNotificationPtr notification;'),
                   "confirm-channel dialogs AND text boxes must be dropped before notification"))
    checks.append(('response[TEXTBOX_MAGIC_TOKEN]' in dialogs, "dialog handler must still cover text boxes"))
    for passed, message in checks:
        if not passed:
            result.fail(message)
    cxx = os.environ.get("CXX") or shutil.which("c++")
    if not cxx:
        result.fail("C++ compiler required for strict consent fixtures")
        return
    with tempfile.TemporaryDirectory(dir=ctx.root) as tmp:
        exe = os.path.join(tmp, "pose_consent")
        compiled = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                   "-I" + ctx.path("indra/newview"), ctx.path("scripts/check/test_pose_consent.cpp"),
                                   "-o", exe, "-lcrypto"], capture_output=True, text=True)
        if compiled.returncode:
            result.fail(compiled.stdout + compiled.stderr)
            return
        ran = subprocess.run([exe], capture_output=True, text=True)
        if ran.returncode:
            result.fail(ran.stdout + ran.stderr)
    result.summary = "strict CPU nonce/legacy/expiry fixtures + viewer/helper source guards"
