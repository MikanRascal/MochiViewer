"""Regression guard (#1714): no snapshot starts from inside a frame's recording.

Native Settings syncs its pages inside LLVulkanContext::renderFrame (the UI recorder), after
recordWorld has recorded this frame's async compute segments and before asyncSubmitFrame submits
them. A search that matched Logs & Reports (now "Report a problem") built the hidden report floater there; its onOpen took
a screenshot; the live snapshot's first use only queues its pipelines, so the shot fell back to
renderOffscreen, whose second recording's texture retire wait (texRetireCompWait) waited forever
for timeline values only the outer frame's submit signals (a 5 s "GPU STALL" at w_rigfill, then
the viewer was killed). With the pipelines ready the live path would instead call display(): a
renderFrame inside renderFrame.

Checks:
  - renderFrame refuses a nested call and counts its depth (frameRecording());
  - renderOffscreen and rawSnapshot refuse while a frame records;
  - LLFloaterReportBug::takeScreenshot defers itself to idle while a frame records, and a hidden
    onOpen (native Settings' instance, also built by a search) leaves the shot to the page.
"""
import re

NAME = "snapshot-frame-nesting"
STAGE = "source"
DESCRIPTION = "#1714: snapshots never start inside renderFrame's recording (deferred / refused)"
GUARDS = ("A hang (endless timeline wait in the retire guard) or a nested renderFrame when a native "
          "window's sync takes a screenshot, e.g. typing a search in the new Settings window.")

CTX_H = "indra/newview/vkgfx/llvulkancontext.h"
CTX = "indra/newview/vkgfx/llvulkancontext.cpp"
VIEWER_WINDOW = "indra/newview/llviewerwindow.cpp"
REPORT = "indra/newview/llfloaterreportbug.cpp"


def body(src, signature):
    start = src.find(signature)
    if start < 0:
        return None
    brace = src.find("{", start)
    depth = 0
    for i in range(brace, len(src)):
        if src[i] == "{":
            depth += 1
        elif src[i] == "}":
            depth -= 1
            if depth == 0:
                return src[brace:i + 1]
    return None


def read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


def run(ctx, result):
    hdr = read(ctx, CTX_H)
    cpp = read(ctx, CTX)
    vw = read(ctx, VIEWER_WINDOW)
    rep = read(ctx, REPORT)

    if not re.search(r"bool frameRecording\(\) const \{ return mFrameRecordDepth > 0; \}", hdr):
        result.fail("%s: frameRecording() (mFrameRecordDepth > 0) is missing" % CTX_H)

    rf = body(cpp, "bool LLVulkanContext::renderFrame(")
    if rf is None:
        result.fail("%s: renderFrame not found" % CTX)
    else:
        refuse = rf.find("if (mFrameRecordDepth > 0)")
        scope = rf.find("frameRecordScope(mFrameRecordDepth)")
        if refuse < 0 or scope < 0 or scope < refuse:
            result.fail("%s: renderFrame must refuse a nested call, then count its depth (FrameRecordScope)" % CTX)
        elif rf.find("vkPipelineAsyncPump", 0, scope) >= 0:
            result.fail("%s: renderFrame's depth scope must open before any of its work" % CTX)

    ro = body(cpp, "bool LLVulkanContext::renderOffscreen(")
    if ro is None:
        result.fail("%s: renderOffscreen not found" % CTX)
    else:
        guard = ro.find("if (frameRecording())")
        idle = ro.find("vkDeviceWaitIdle(dev)")
        if guard < 0 or idle < 0 or guard > idle:
            result.fail("%s: renderOffscreen must refuse inside a frame's recording before it waits or records" % CTX)

    rs = body(vw, "bool LLViewerWindow::rawSnapshot(")
    if rs is None:
        result.fail("%s: rawSnapshot not found" % VIEWER_WINDOW)
    else:
        guard = rs.find("LLVulkanContext::instance().frameRecording()")
        live = rs.find("vk_live_snapshot(")
        if guard < 0 or live < 0 or guard > live:
            result.fail("%s: rawSnapshot must refuse inside a frame's recording before the live / offscreen paths"
                        % VIEWER_WINDOW)

    ts = body(rep, "void LLFloaterReportBug::takeScreenshot()")
    if ts is None:
        result.fail("%s: takeScreenshot not found" % REPORT)
    else:
        guard = ts.find("LLVulkanContext::instance().frameRecording()")
        defer = ts.find("doOnIdleOneTime(")
        shot = ts.find("rawSnapshot(")
        if guard < 0 or defer < 0 or shot < 0 or not (guard < defer < shot):
            result.fail("%s: takeScreenshot must defer itself to idle while a frame records" % REPORT)
    op = body(rep, "void LLFloaterReportBug::onOpen(")
    if op is None or "mShotWanted = true;" not in op or "if (getVisible())" not in op:
        result.fail("%s: a hidden onOpen (native Settings, a search) must leave the shot to the page" % REPORT)
    ns = body(rep, "LLViewerTexture* LLFloaterReportBug::nativeScreenshot()")
    if ns is None or "mShotWanted" not in ns or "takeScreenshot();" not in ns:
        result.fail("%s: nativeScreenshot must take the shot a hidden open left wanted" % REPORT)
