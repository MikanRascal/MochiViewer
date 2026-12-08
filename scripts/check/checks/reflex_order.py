"""Source guards for WHEN the frame waits under Reflex pacing (#1517 frame generation) and for the wait
bookkeeping never becoming a wait itself. One function per rule, called from run(); a self-test on
made-up sources proves each rule fires.

  SLEEP    llappviewer.cpp: the Reflex sleep is one block `{ VK_HITCH_SCOPE("vk_reflexWait");
           LLVKFrameGen::instance().beginFrame(...); }` (the scope times the sleep and nothing else), after
           LLVKHitch::frameBoundary( and before idle(); the very next statement is the SimStart marker;
           SimEnd follows idle(.
  SUBMIT   llvulkancontext.cpp renderFrame: RenderStart is marked after every recording / wait scope of
           the frame and before every submit of it (asyncSubmitFrame(, vkQueueSubmit2(, submitEmptyFrame();
           between RenderStart and RenderEnd the only scope is vk_submit and nothing waits. The renderer
           records the whole frame and hands it to the GPU in that one submit; Reflex wakes the CPU so that
           RENDERSUBMIT_START meets the GPU going idle, so a RenderStart at the top of renderFrame left the
           GPU idle for the whole recording (CPU and GPU stopped overlapping with frame generation on).
  SIMEND   llvkframegen.cpp reflexMarker: SimEnd is decided where it is called (idle()) but SENT with
           RenderStart (VK_LATENCY_MARKER_SIMULATION_END_NV before the RenderStart marker), so SimStart ..
           RenderEnd leaves no CPU time between idle() and the submit outside Reflex's brackets.
  FRAME-IDS  every queue submission of a paced frame carries its id and the real frame's present too:
           asyncSubmitFrame's and submitEmptyFrame's VkSubmitInfo2 (llcleanrenderervk.cpp) and renderFrame's plain
           one chain VkLatencySubmissionPresentIdNV from wsi.latencyPresentId, which renderFrame sets from
           latencySubmitId() right after RenderStart; the present thread's submit() chains it and both of its
           job submits pass j.submitId; the real frame's BatchPresent carries j.presentId (the generated ones
           none) and presentBatch chains VkPresentIdKHR only when ctx.presentId() and the id increases;
           vk_device.cpp enables the presentId feature (VkPhysicalDevicePresentIdFeaturesKHR) and unchains it on
           the retry. TIMINGS: llvkframegen.cpp reads vkGetLatencyTimingsNV through vkGetDeviceProcAddr and
           logs it under RenderVKSectionLog.
  BOOKKEEPING  llvkhitch.h (the hitch sections, wait classification and LLVKHitch::blockedWait) names no
           blocking primitive: no sleep, yield, mutex / lock, condition variable, .wait( or Vulkan call.
           Counting a wait must never add one or move one.
  BOOKED-AFTER  vk_device.cpp: every LLVKHitch::blockedWait( sits in one of the four wait wrappers
           (vkqDeviceWaitIdle, vkqWaitForFences, vkqWaitSemaphores, vkqQueueWaitIdle), after the driver
           wait it books, and nothing else in indra/newview calls it.
  WAIT-CLASS  isWaitSection names vk_reflexWait (the Performance page's Work excludes the Reflex sleep).
"""
import os
import re

from checks.framegen_direct import _bodies, _block_after, _code

NAME = "reflex-order"
STAGE = "source"
DESCRIPTION = ("Reflex pacing: sleep then SimStart, SimEnd + RenderStart right before the frame's submit, the frame's id on "
               "every submission and its present, wait bookkeeping never waits")
GUARDS = ("A Reflex RENDERSUBMIT_START marked before the frame is recorded, or CPU time between SimEnd and "
          "RenderStart (the GPU idles through it: no CPU / GPU overlap with frame generation), anything but the sleep timed as the Reflex wait or work "
          "slipped between the sleep and SimStart, a paced frame's submission or present without its id (the driver "
          "guesses which work is whose), a scope or wait between RenderStart and RenderEnd, and wait "
          "accounting (LLVKHitch) that blocks, books before the wait or is called outside the wait wrappers.")

APP = "indra/newview/llappviewer.cpp"
CTX = "indra/newview/vkgfx/llvulkancontext.cpp"
HITCH = "indra/newview/llvkhitch.h"
DEV = "indra/newview/vkgfx/vk_device.cpp"
FG = "indra/newview/vkgfx/llvkframegen.cpp"
REN = "indra/newview/vkgfx/llcleanrenderervk.cpp"
PT = "indra/newview/vkgfx/llvkframegenpresent.cpp"
SWAP = "indra/newview/vkgfx/vk_swapchain.cpp"

SUBMITS = (r"\basyncSubmitFrame\s*\(", r"\bvkQueueSubmit2\s*\(", r"\bsubmitEmptyFrame\s*\(")
WAITS = (r"\bvkWaitForFences\s*\(", r"\bvkWaitSemaphores\s*\(", r"\bvkDeviceWaitIdle\s*\(", r"\bvkQueueWaitIdle\s*\(",
         r"\bwaitFrameSlot\s*\(", r"\bwaitSlot\s*\(", r"\.\s*wait\s*\(", r"\bsleep_(?:for|until)\s*\(")
BLOCKING = (r"\bsleep_for\b", r"\bsleep_until\b", r"\byield\s*\(", r"\bmutex\b", r"\block_guard\b", r"\bunique_lock\b",
            r"\bscoped_lock\b", r"\bcondition_variable\b", r"\.\s*wait\s*\(", r"\.\s*lock\s*\(", r"\bvk[A-Z]\w*\s*\(",
            r"\bSleep\s*\(", r"\busleep\s*\(", r"\bnanosleep\s*\(")
WRAPPERS = {"vkqDeviceWaitIdle": r"\bvkDeviceWaitIdle\s*\(|\bidleWait\s*\(",
            "vkqWaitForFences": r"\bvkWaitForFences\s*\(",
            "vkqWaitSemaphores": r"\bvkWaitSemaphores\s*\(",
            "vkqQueueWaitIdle": r"\bvkQueueWaitIdle\s*\("}


def _line(text, pos):
    return text.count("\n", 0, pos) + 1


def _read(ctx, rel):
    try:
        return open(ctx.path(rel), encoding="utf-8", errors="replace").read()
    except OSError:
        return None


def rule_sleep(app, bad):
    """SLEEP: the Reflex sleep block, then SimStart; after frameBoundary(, before idle()."""
    code = _code(app)   # (string literals kept: the scope's name is one)
    blocks = list(re.finditer(r"\{\s*VK_HITCH_SCOPE\s*\(\s*\"vk_reflexWait\"\s*\)\s*;", code))
    if len(blocks) != 1:
        bad.append("SLEEP: %s needs exactly one `{ VK_HITCH_SCOPE(\"vk_reflexWait\"); ... }` block (found %d)"
                   % (APP, len(blocks)))
        return
    blk = _block_after(code, blocks[0].start())
    inner = code[blk[0] + 1:blk[1] - 1]
    if not re.fullmatch(r"\s*VK_HITCH_SCOPE\s*\(\s*\"vk_reflexWait\"\s*\)\s*;\s*"
                        r"LLVKFrameGen::instance\(\)\s*\.\s*beginFrame\s*\([^;{}]*\)\s*;\s*", inner):
        bad.append("SLEEP: the vk_reflexWait block (line %d) must hold the scope and LLVKFrameGen::instance()."
                   "beginFrame(...) only (it times the Reflex sleep and nothing else)" % _line(code, blk[0]))
    nxt = re.match(r"\s*LLVKFrameGen::instance\(\)\s*\.\s*marker\s*\(\s*LLVKFrameGen::SimStart\s*\)\s*;",
                   code[blk[1]:])
    if not nxt:
        bad.append("SLEEP: the statement right after the Reflex sleep (line %d) must be the SimStart marker "
                   "(nothing may run between the sleep and the frame's start)" % _line(code, blk[1]))
    fb = code.find("LLVKHitch::frameBoundary(")
    if fb < 0 or fb > blk[0]:
        bad.append("SLEEP: the Reflex sleep must come after LLVKHitch::frameBoundary( (the top of the frame)")
    idle = re.search(r"(?<![\w.>:])idle\s*\(\s*\)\s*;", code[blk[1]:])
    if not idle:
        bad.append("SLEEP: no idle() after the Reflex sleep (the simulation SimStart / SimEnd bracket)")
    else:
        at = blk[1] + idle.end()
        se = re.search(r"\.\s*marker\s*\(\s*LLVKFrameGen::SimEnd\s*\)", code)
        if not se or se.start() < at:
            bad.append("SLEEP: the SimEnd marker must follow idle() (line %d)" % _line(code, at))


def rule_submit(cx, bad):
    """SUBMIT: RenderStart after the frame's recording, right before its submits; only vk_submit until RenderEnd."""
    code = _code(cx)
    frame = _bodies(code, "LLVulkanContext::renderFrame")
    if not frame:
        bad.append("SUBMIT: %s has no LLVulkanContext::renderFrame body" % CTX)
        return
    a, b = frame[0]
    body = code[a:b]
    rs = list(re.finditer(r"\.\s*marker\s*\(\s*LLVKFrameGen::RenderStart\s*\)", body))
    re_ = list(re.finditer(r"\.\s*marker\s*\(\s*LLVKFrameGen::RenderEnd\s*\)", body))
    if len(rs) != 1 or len(re_) != 1:
        bad.append("SUBMIT: renderFrame must mark RenderStart and RenderEnd once each (found %d / %d)"
                   % (len(rs), len(re_)))
        return
    s, e = rs[0].start(), re_[0].start()
    if s > e:
        bad.append("SUBMIT: RenderStart must come before RenderEnd in renderFrame")
        return
    scopes = list(re.finditer(r"VK_HITCH_SCOPE\s*\(\s*\"(\w+)\"\s*\)", body))
    for m in scopes:
        name = m.group(1)
        if s < m.start() < e and name != "vk_submit":
            bad.append("SUBMIT: scope %s (line %d) sits between RenderStart and RenderEnd (only vk_submit may: the "
                       "frame is recorded before RenderStart)" % (name, _line(code, a + m.start())))
    if not any(m.group(1) == "vk_submit" and s < m.start() < e for m in scopes):
        bad.append("SUBMIT: the frame's vk_submit must sit between RenderStart and RenderEnd")
    last_rec = max((m.start() for m in scopes if m.group(1) not in ("vk_submit", "vk_present") and m.start() < e),
                   default=-1)
    if last_rec > s:
        bad.append("SUBMIT: RenderStart (line %d) must come after the frame's last recording / wait scope"
                   % _line(code, a + s))
    for pat in SUBMITS:
        for m in re.finditer(pat, body):
            if m.start() < s:
                bad.append("SUBMIT: a frame submit (line %d) comes before RenderStart (RenderStart goes right before "
                           "the frame's submits)" % _line(code, a + m.start()))
    if not any(re.search(p, body[s:e]) for p in SUBMITS):
        bad.append("SUBMIT: no frame submit between RenderStart and RenderEnd")
    for pat in WAITS:
        for m in re.finditer(pat, body[s:e]):
            bad.append("SUBMIT: a wait (line %d) between RenderStart and RenderEnd" % _line(code, a + s + m.start()))


def rule_simend(fg, bad):
    """SIMEND: reflexMarker defers SimEnd's send to RenderStart (no unbracketed CPU time before the submit)."""
    code = _code(fg)
    body = _bodies(code, "LLVKFrameGen::reflexMarker")
    if not body:
        bad.append("SIMEND: %s has no LLVKFrameGen::reflexMarker body" % FG)
        return
    text = code[body[0][0]:body[0][1]]
    m = re.search(r"else\s+if\s*\(\s*m\s*==\s*SimEnd\s*\)\s*\{", text)
    blk = _block_after(text, m.end() - 1) if m else None
    if not blk:
        bad.append("SIMEND: reflexMarker needs an `else if (m == SimEnd) { ... }` branch")
        return
    if re.search(r"\bsend\s*=", text[blk[0]:blk[1]]):
        bad.append("SIMEND: reflexMarker must not send SimEnd where it is called (idle()): it goes out with "
                   "RenderStart, right before the frame's submit")
    sim = text.find("VK_LATENCY_MARKER_SIMULATION_END_NV")
    last = text.rfind("mLlMarker(")
    if sim < 0 or sim > last or not re.search(r"m\s*==\s*RenderStart", text):
        bad.append("SIMEND: reflexMarker must send VK_LATENCY_MARKER_SIMULATION_END_NV with RenderStart, before "
                   "RenderStart's own marker")


def _submit_infos_tagged(body, where, bad):
    """Every `VkSubmitInfo2 x{...};` in body sets x.pNext to a latency id struct."""
    decls = list(re.finditer(r"VkSubmitInfo2\s+(\w+)\s*\{", body))
    if not decls:
        bad.append("FRAME-IDS: %s builds no VkSubmitInfo2" % where)
    for m in decls:
        name = m.group(1)
        if not re.search(r"\b" + name + r"\.pNext\s*=\s*[^;]*\?\s*&\s*\w*[Ll]atency\w*", body[m.end():]):
            bad.append("FRAME-IDS: %s: VkSubmitInfo2 %s does not chain the frame's VkLatencySubmissionPresentIdNV"
                       % (where, name))


def rule_frame_ids(ren, cx, pt, swap, dev, fg, bad):
    """FRAME-IDS / TIMINGS: the frame's id on its submissions and its real present; the driver's timings logged."""
    ren_c, cx_c, pt_c, swap_c, dev_c, fg_c = (_code(t) for t in (ren, cx, pt, swap, dev, fg))
    for fn in ("LLCleanRendererVK::asyncSubmitFrame", "LLCleanRendererVK::submitEmptyFrame"):
        b = _bodies(ren_c, fn)
        if not b:
            bad.append("FRAME-IDS: %s has no %s" % (REN, fn))
            continue
        body = ren_c[b[0][0]:b[0][1]]
        if "VkLatencySubmissionPresentIdNV" not in body or "wsi.latencyPresentId" not in body:
            bad.append("FRAME-IDS: %s must tag its submissions from wsi.latencyPresentId" % fn)
        _submit_infos_tagged(body, fn, bad)
    frame = _bodies(cx_c, "LLVulkanContext::renderFrame")
    if frame:
        body = cx_c[frame[0][0]:frame[0][1]]
        rs = body.find("LLVKFrameGen::RenderStart")
        m = re.search(r"wsi\.latencyPresentId\s*=\s*LLVKFrameGen::instance\(\)\.latencySubmitId\(\)", body)
        first = min([x.start() for p in SUBMITS for x in re.finditer(p, body)] or [len(body)])
        if not m or not (rs < m.start() < first):
            bad.append("FRAME-IDS: renderFrame must set wsi.latencyPresentId = LLVKFrameGen::instance().latencySubmitId() "
                       "after RenderStart and before the frame's submits")
        _submit_infos_tagged(body, "renderFrame", bad)
        if not re.search(r"fgJob\.submitId\s*=\s*fgd\.latencySubmitId\(\)", body) \
                or not re.search(r"fgJob\.presentId\s*=\s*fgd\.latencyPresentId\(\)", body):
            bad.append("FRAME-IDS: renderFrame must hand the job its ids (fgJob.submitId / fgJob.presentId)")
    sb = _bodies(pt_c, "LLVKFrameGenPresent::submit")
    if not sb or "VkLatencySubmissionPresentIdNV" not in pt_c[sb[0][0]:sb[0][1]]:
        bad.append("FRAME-IDS: LLVKFrameGenPresent::submit must chain VkLatencySubmissionPresentIdNV")
    elif sb:
        _submit_infos_tagged(pt_c[sb[0][0]:sb[0][1]], "LLVKFrameGenPresent::submit", bad)
    jb = _bodies(pt_c, "LLVKFrameGenPresent::presentJob")
    if jb:
        body = pt_c[jb[0][0]:jb[0][1]]
        calls = re.findall(r"(?<![\w:])submit\s*\(([^;]*)\)\s*;", body)
        if len(calls) != 2 or not all(re.search(r"\bj\.submitId\s*$", c.strip()) for c in calls):
            bad.append("FRAME-IDS: presentJob's two submits (generated, real) must pass j.submitId")
        if not re.search(r"BatchPresent\s+last\s*\{[^}]*j\.presentId\s*\}", body):
            bad.append("FRAME-IDS: the real frame's BatchPresent must carry j.presentId")
        if re.search(r"BatchPresent\s+lead\s*\{[^}]*presentId", body) or re.search(r"rest\[[^]]*\]\s*=\s*\{[^}]*presentId", body):
            bad.append("FRAME-IDS: generated frames' presents carry no present id")
    else:
        bad.append("FRAME-IDS: %s has no presentJob" % PT)
    pb = _bodies(swap_c, "VkSwapchain::presentBatch")
    body = swap_c[pb[0][0]:pb[0][1]] if pb else ""
    if "VkPresentIdKHR" not in body or not re.search(r"ctx\.presentId\(\)", body) or "mLastPresentId" not in body:
        bad.append("FRAME-IDS: presentBatch must chain VkPresentIdKHR only when ctx.presentId() and the id increases "
                   "(mLastPresentId)")
    if "VkPhysicalDevicePresentIdFeaturesKHR" not in dev_c or not re.search(r"f12\.pNext\s*=\s*fPresentId\.pNext", dev_c):
        bad.append("FRAME-IDS: vk_device.cpp must enable the presentId feature and unchain it on the retry")
    if not re.search(r"\(PFN_vkGetLatencyTimingsNV\)\s*vkGetDeviceProcAddr\s*\([^)]*\"vkGetLatencyTimingsNV\"", fg_c) \
            or not _bodies(fg_c, "LLVKFrameGen::logReflexTimings"):
        bad.append("TIMINGS: llvkframegen.cpp must read vkGetLatencyTimingsNV (vkGetDeviceProcAddr) in logReflexTimings")
    elif not re.search(r"RenderVKSectionLog[^;]*;\s*if\s*\([^)]*\)\s*logReflexTimings\(\)", fg_c):
        bad.append("TIMINGS: logReflexTimings must run under RenderVKSectionLog")


def rule_bookkeeping(hitch, bad):
    """BOOKKEEPING: llvkhitch.h never blocks."""
    code = _code(hitch, blank_strings=True)
    for pat in BLOCKING:
        for m in re.finditer(pat, code):
            bad.append("BOOKKEEPING: %s line %d names a blocking primitive (%s): wait accounting must never wait"
                       % (HITCH, _line(code, m.start()), m.group(0).strip()))


def rule_booked_after(dev, others, bad):
    """BOOKED-AFTER: blockedWait( only in the four wrappers, after the driver wait."""
    code = _code(dev)
    spans = {}
    for name in WRAPPERS:
        bodies = _bodies(code, name)
        if len(bodies) != 1:
            bad.append("BOOKED-AFTER: %s needs one definition of %s (found %d)" % (DEV, name, len(bodies)))
            continue
        spans[name] = bodies[0]
    calls = [m.start() for m in re.finditer(r"LLVKHitch::blockedWait\s*\(", code)]
    if not calls:
        bad.append("BOOKED-AFTER: %s books no blocking wait (LLVKHitch::blockedWait)" % DEV)
    for c in calls:
        owner = next((n for n, (x, y) in spans.items() if x <= c < y), None)
        if not owner:
            bad.append("BOOKED-AFTER: LLVKHitch::blockedWait( at %s line %d is outside the four wait wrappers"
                       % (DEV, _line(code, c)))
            continue
        x = spans[owner][0]
        if not re.search(WRAPPERS[owner], code[x:c]):
            bad.append("BOOKED-AFTER: %s books its wait (line %d) before the driver wait it measures"
                       % (owner, _line(code, c)))
    for rel, text in others:
        if re.search(r"\bblockedWait\s*\(", _code(text)):
            bad.append("BOOKED-AFTER: %s calls blockedWait( (only vk_device.cpp's wait wrappers book waits)" % rel)


def rule_wait_class(hitch, bad):
    code = _code(hitch)
    m = re.search(r"inline\s+bool\s+isWaitSection\s*\([^)]*\)\s*\{", code)
    blk = _block_after(code, m.end() - 1) if m else None
    if not blk or "\"vk_reflexWait\"" not in code[blk[0]:blk[1]]:
        bad.append("WAIT-CLASS: LLVKHitch::isWaitSection must name vk_reflexWait (the Reflex sleep is a wait, not work)")


GOOD_APP = """
void LLAppViewer::doFrame() {
    LLVKHitch::frameBoundary(a);
    if (fg_paced) {
        { VK_HITCH_SCOPE("vk_reflexWait"); LLVKFrameGen::instance().beginFrame(cap); }   // sleep
        LLVKFrameGen::instance().marker(LLVKFrameGen::SimStart);
    }
    idle();
    LLVKFrameGen::instance().marker(LLVKFrameGen::SimEnd);
}
"""
GOOD_CTX = """
bool LLVulkanContext::renderFrame(int x) {
    { VK_HITCH_SCOPE("vk_uiBuild"); ui(); }
    { VK_HITCH_SCOPE("vk_uiRecord"); rec(); }
    LLVKFrameGen::instance().marker(LLVKFrameGen::RenderStart);
    if (asyncW) { VK_HITCH_SCOPE("vk_submit"); asyncW->asyncSubmitFrame(q, wsi); }
    LLVKFrameGen::instance().marker(LLVKFrameGen::RenderEnd);
    { VK_HITCH_SCOPE("vk_present"); present(); }
    return true;
}
"""
GOOD_FG = """
void LLVKFrameGen::reflexMarker(Marker m)
{
    bool send = false, sendSimEnd = false;
    if (m == SimStart)
        send = mReflexBegun;
    else if (m == SimEnd)
    {
        mReflexOpen = mReflexBegun;
        mReflexSimEndDue = mReflexOpen;
    }
    else
    {
        send = mReflexOpen;
        if (m == RenderStart) { sendSimEnd = send && mReflexSimEndDue; mReflexSimEndDue = false; }
    }
    if (!send) return;
    if (sendSimEnd) { info.marker = VK_LATENCY_MARKER_SIMULATION_END_NV; mLlMarker(d, s, &info); }
    info.marker = (VkLatencyMarkerNV)(uint32_t)m;
    mLlMarker(d, s, &info);
}
"""
GOOD_HITCH = """
inline bool isWaitSection(const char* n) { return n && !std::strcmp(n, "vk_reflexWait"); }
inline void blockedWait(double ms) { if (ms > 0.0) add("vk_blockedWait", ms); }
"""
GOOD_DEV = """
VkResult vkqDeviceWaitIdle(VkDevice dev, const char* file, int line) { r = vkDeviceWaitIdle(dev); LLVKHitch::blockedWait(1.0); return r; }
VkResult vkqWaitForFences(VkDevice d, const char* file, int line) { r = vkWaitForFences(d, 1, f, 1, t); LLVKHitch::blockedWait(ms); return r; }
VkResult vkqWaitSemaphores(VkDevice d, const char* file, int line) { r = vkWaitSemaphores(d, wi, t); LLVKHitch::blockedWait(ms); return r; }
VkResult vkqQueueWaitIdle(VkQueue q, const char* file, int line) { r = vkQueueWaitIdle(q); LLVKHitch::blockedWait(ms); return r; }
"""


def selftest(bad):
    """Each rule passes the good sample and fails a broken one (a rule that can't fire guards nothing)."""
    def fires(fn, *args):
        out = []
        fn(*args, out)
        return bool(out)
    if fires(rule_sleep, GOOD_APP) or fires(rule_submit, GOOD_CTX) or fires(rule_bookkeeping, GOOD_HITCH) \
            or fires(rule_booked_after, GOOD_DEV, []) or fires(rule_wait_class, GOOD_HITCH) \
            or fires(rule_simend, GOOD_FG):
        bad.append("SELFTEST: a rule fails its good sample")
    broken = (
        (rule_sleep, (GOOD_APP.replace("beginFrame(cap); }", "beginFrame(cap); work(); }"),)),
        (rule_sleep, (GOOD_APP.replace("   // sleep\n", "   // sleep\n        input();\n"),)),
        (rule_submit, (GOOD_CTX.replace("    { VK_HITCH_SCOPE(\"vk_uiBuild\")",
                                        "    LLVKFrameGen::instance().marker(LLVKFrameGen::RenderStart);\n"
                                        "    { VK_HITCH_SCOPE(\"vk_uiBuild\")", 1)
                                .replace("    LLVKFrameGen::instance().marker(LLVKFrameGen::RenderStart);\n    if",
                                         "    if"),)),
        (rule_submit, (GOOD_CTX.replace("    if (asyncW)", "    vkWaitForFences(d, 1, f, 1, t);\n    if (asyncW)"),)),
        (rule_bookkeeping, (GOOD_HITCH + "inline void f() { std::this_thread::sleep_for(x); }",)),
        (rule_booked_after, (GOOD_DEV.replace("r = vkWaitForFences(d, 1, f, 1, t); LLVKHitch::blockedWait(ms);",
                                              "LLVKHitch::blockedWait(ms); r = vkWaitForFences(d, 1, f, 1, t);"), [])),
        (rule_booked_after, (GOOD_DEV, [("x.cpp", "void g() { LLVKHitch::blockedWait(1.0); }")])),
        (rule_wait_class, (GOOD_HITCH.replace("vk_reflexWait", "vk_other"),)),
        (rule_simend, (GOOD_FG.replace("mReflexSimEndDue = mReflexOpen;", "send = mReflexOpen;"),)),
        (rule_simend, (GOOD_FG.replace("info.marker = VK_LATENCY_MARKER_SIMULATION_END_NV;", "info.marker = 0;"),)),
    )
    for fn, args in broken:
        if not fires(fn, *args):
            bad.append("SELFTEST: %s does not fire on its broken sample" % fn.__name__)


def run(ctx, result):
    bad = []
    selftest(bad)
    app, cx, hitch, dev, fg, ren, pt, swap = (_read(ctx, p) for p in (APP, CTX, HITCH, DEV, FG, REN, PT, SWAP))
    for rel, text in ((APP, app), (CTX, cx), (HITCH, hitch), (DEV, dev), (FG, fg), (REN, ren), (PT, pt), (SWAP, swap)):
        if text is None:
            bad.append("missing %s" % rel)
    if not bad:
        rule_sleep(app, bad)
        rule_submit(cx, bad)
        rule_simend(fg, bad)
        rule_frame_ids(ren, cx, pt, swap, dev, fg, bad)
        rule_bookkeeping(hitch, bad)
        rule_wait_class(hitch, bad)
        others = []
        root = ctx.path("indra/newview")
        for d, _, files in os.walk(root):
            for f in files:
                if f.endswith((".cpp", ".h")):
                    p = os.path.join(d, f)
                    rel = os.path.relpath(p, ctx.root)
                    if rel in (DEV, HITCH) or "third_party" in rel:
                        continue
                    try:
                        text = open(p, encoding="utf-8", errors="replace").read()
                    except OSError:
                        continue
                    if "blockedWait" in text:
                        others.append((rel, text))
        rule_booked_after(dev, others, bad)
    for b in bad:
        result.fail(b)
    result.summary = "%d problem(s)" % len(bad) if bad else "Reflex pacing order and wait bookkeeping hold"
