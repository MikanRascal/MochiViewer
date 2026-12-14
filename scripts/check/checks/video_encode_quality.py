"""Regression guard for the H.264 encoder's quality setup (Video Studio + Instant Replay).

The 2026-11-26 report: recordings at 3.7 Mbit/s against a 60 Mbit/s target, every IDR at QP 50, "compression
blocks everywhere". These rules pin the setup that keeps the encoder honest and the log able to show it:

  QUALITY  a quality level is chosen from the driver's (vkGetPhysicalDeviceVideoEncodeQualityLevelPropertiesKHR),
           the session parameters are made with it, and the reset control sets it.
  RESET    the reset and the rate control go in separate vkCmdControlVideoCodingKHR calls, reset first (no
           driver can apply the reset last and leave its default rate control in place).
  QP       the rate control has QP bounds (VkVideoEncodeH264RateControlLayerInfoKHR useMinQp / useMaxQp on
           the layer), with a ceiling between 28 and 40 (a starved rate control can't go to QP 50).
  GOP      no REGULAR_GOP / reference-pattern flags (submit() inserts IDRs off the pattern).
  HINTS    the profile carries usage hints (high-quality tuning) and falls back to the plain profile.
  LOG      configure logs the driver's caps and the rate-control choice; a save logs the achieved bitrate,
           per-type frame sizes and slice QPs ("rate report").
"""
import re

NAME = "video-encode-quality"
STAGE = "source"
DESCRIPTION = "H.264 encoder: quality level, QP bounds, reset before rate control, usage hints, rate report log"
GUARDS = ("Video Studio / Instant Replay H.264 at a fraction of the target bitrate with QP-50 frames (2026-11-26), "
          "or a quality setup that can regress without the log showing it.")

ENCODER = "indra/newview/vkgfx/llcleanreplayvk.cpp"


def _code(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return re.sub(r"//[^\n]*|/\*.*?\*/", "", f.read(), flags=re.S)
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    c = _code(ctx, ENCODER)
    if not c:
        return ["%s is missing" % ENCODER]

    # QUALITY
    if 'REPLAY_INST(getQualityProps, "vkGetPhysicalDeviceVideoEncodeQualityLevelPropertiesKHR")' not in c:
        bad.append("QUALITY: the encoder must fetch vkGetPhysicalDeviceVideoEncodeQualityLevelPropertiesKHR")
    if "fn.getQualityProps(" not in c:
        bad.append("QUALITY: configure must query the chosen quality level's properties")
    if not re.search(r"qualityLevel\s*=\s*cfg\.record\s*\?", c):
        bad.append("QUALITY: configure must choose the quality level (recording: the best)")
    if not re.search(r"ql\.qualityLevel\s*=\s*qualityLevel;\s*hci\.pNext\s*=\s*&ql;", c):
        bad.append("QUALITY: the session parameters must be created with the session's quality level")

    # RESET
    m = re.search(r"if \(!sessionReset\)\s*\{(.*?)sessionReset = true;", c, flags=re.S)
    body = m.group(1) if m else ""
    flags = re.findall(r"ctl\.flags\s*=\s*([^;]*);", body)
    calls = body.count("fn.controlCoding(")
    if len(flags) < 2 or calls < 2:
        bad.append("RESET: the first scope must issue two coding controls (reset, then rate control)")
    else:
        first, second = flags[0], flags[1]
        if "RESET_BIT" not in first or "RATE_CONTROL_BIT" in first or "QUALITY_LEVEL_BIT" not in first:
            bad.append("RESET: the first control must reset and set the quality level, without the rate control")
        if "RATE_CONTROL_BIT" not in second or "RESET_BIT" in second:
            bad.append("RESET: the second control must set the rate control (and not reset)")

    # QP
    mq = re.search(r"constexpr int32_t kMaxQp\s*=\s*([0-9]+);", c)
    mn = re.search(r"constexpr int32_t kMinQp\s*=\s*([0-9]+);", c)
    if not mq or not 28 <= int(mq.group(1)) <= 40:
        bad.append("QP: kMaxQp must exist and be between 28 and 40")
    if not mn or (mq and int(mn.group(1)) > int(mq.group(1))):
        bad.append("QP: kMinQp must exist and be at most kMaxQp")
    if not re.search(r"h264layer\.useMinQp\s*=\s*h264layer\.useMaxQp\s*=\s*qpBounds", c):
        bad.append("QP: the H.264 rate control layer must use the min / max QP bounds")
    if "layer.pNext = &h264layer;" not in c:
        bad.append("QP: the H.264 layer info must be chained to the rate control layer")
    if not re.search(r"maxQp\s*=\s*h264Caps\.maxQp\s*>\s*0\s*\?\s*std::min\(kMaxQp,\s*h264Caps\.maxQp\)", c):
        bad.append("QP: the ceiling must be clamped to the driver's maxQp")

    # GOP
    if re.search(r"RATE_CONTROL_(REGULAR_GOP|REFERENCE_PATTERN_FLAT|REFERENCE_PATTERN_DYADIC)_BIT", c):
        bad.append("GOP: no REGULAR_GOP / reference-pattern flags (the encoder inserts IDRs off the pattern)")

    # HINTS
    if "VK_VIDEO_ENCODE_TUNING_MODE_HIGH_QUALITY_KHR" not in c or "m.h264Profile.pNext = r.hints ? &m.usage : nullptr;" not in c:
        bad.append("HINTS: the profile must carry the high-quality usage hints, with a rung without them")
    if not re.search(r"\{STD_VIDEO_H264_PROFILE_IDC_MAIN,\s*false\}\s*\}", c):
        bad.append("HINTS: the last profile rung must be the plain Main profile (no hints)")

    # LOG
    for need, why in (("quality levels", "configure logs the driver's caps"),
                      ("m.rateControlText()", "configure and save log the rate-control choice"),
                      ("rate report:", "a save logs the achieved bitrate and QPs"),
                      ("syntax.qp(", "the save reads the slice QPs back")):
        if need not in c:
            bad.append("LOG: %s must contain %r (%s)" % (ENCODER, need, why))
    return bad


def run(ctx, result):
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "quality level, QP bounds, reset before rate control, hints, rate report"
