"""Guard THE HELD GI's FALLBACK (visq-entry, 2026-11-24): a held GI (no trace this recording -- the visibility queue's
region over its cap, a compile wait) keeps its last completed result only briefly and only at that result's extent.

The owner switched DLSS Ultra Performance -> DLAA with the 4K GI region over its cap: GI was held every recording and
the one-frame-latency combine (GI_F_LAG_STALE) kept painting the radiance cache's cells filled at the old resolution --
blocky dark patches, indefinitely. The fix lives in the GI header (giWriteHeader -> giHoldFade), because under GI_F_LAG
the combine reads the header BEFORE the recording's recordGI can hold. Checked here (source shape):
  HEADER     giWriteHeader calls giHoldFade on the header's flags / intensity / minimum ambient before it publishes them;
  COUNT      giHoldHistory and the header's own hold mark the recording held; a completed trace calls giHoldResume;
  BOUNDED    giHoldFade returns early only for a same-extent hold under kGiHoldSecs; past it the intensity goes to 0,
             the floor to 1, then GI_F_ON is cleared (the GI-off path);
  CLEAN      an extent change's completed fade forgets the last trace and clears the radiance cache (mGiStateFresh);
  LOGGED     one line when it falls back, one when it resumes.
"""
import re

NAME = "gi-hold-fade"
STAGE = "source"
DESCRIPTION = "held GI: brief same-extent holds only; past the hold time or across an extent change GI fades to the GI-off path and its history is invalidated"
GUARDS = "Stale, wrongly-sized GI history (or the old extent's radiance cache) painted for as long as GI stays held."

GI = "indra/newview/vkgfx/llcleangivk.cpp"


def _strip(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def _body(src, sig):
    i = src.find(sig)
    if i < 0:
        return None
    j = src.find("{", i)
    depth = 0
    for k in range(j, len(src)):
        depth += {"{": 1, "}": -1}.get(src[k], 0)
        if depth == 0:
            return src[i:k + 1]
    return None


def run(ctx, result):
    with open(ctx.path(GI), encoding="utf-8", errors="replace") as f:
        src = _strip(f.read())
    fails = []
    hdr = _body(src, "void LLCleanRendererVK::giWriteHeader(") or ""
    fade = _body(src, "void LLCleanRendererVK::giHoldFade(") or ""
    hold = _body(src, "void LLCleanRendererVK::giHoldHistory(") or ""
    resume = _body(src, "void LLCleanRendererVK::giHoldResume(") or ""
    if not fade or not resume:
        fails.append("giHoldFade / giHoldResume missing")
    i, j = hdr.find("giHoldFade(h.cfg[0], h.prm[0], h.prm[1])"), hdr.find("mGiHeaderFlags = h.cfg[0]")
    if i < 0 or j < 0 or i > j or hdr.find("vkCmdUpdateBuffer(cmd, mGiState.buffer, 0, sizeof(h)") < j:
        fails.append("giWriteHeader: giHoldFade must shape the flags / intensity / floor before they are published")
    if hdr.count("mGiHeldThisRec = true") < 1 or "mGiHeldThisRec = true" not in hold:
        fails.append("the held recordings (giHoldHistory, the header's own hold) must be counted (mGiHeldThisRec)")
    if not re.search(r"mGiLagLast\.have = true;\s*giHoldResume\(\);", src):
        fails.append("a completed trace must end the held run (giHoldResume right after mGiLagLast.have = true)")
    for need, why in (("sameExtent && held < kGiHoldSecs", "the brief same-extent hold bound"),
                      ("intensity *= 1.f - mGiHoldFade", "the intensity fade"),
                      ("minAmb += (1.f - minAmb) * mGiHoldFade", "the ambient floor to the GI-off path"),
                      ("flags &= ~GI_F_ON", "the GI-off path at the fade's end"),
                      ("mGiStateFresh = true", "the radiance cache cleared after an extent change"),
                      ("mGiLagLast.have = false", "the last trace forgotten after an extent change"),
                      ("LL_INFOS", "the fallback log line")):
        if need not in fade:
            fails.append("giHoldFade: %s missing (%s)" % (why, need))
    if "LL_INFOS" not in resume:
        fails.append("giHoldResume: the resume log line missing")
    for f in fails:
        result.fail(f)
    if not fails:
        result.summary = "header-time fade, bounded hold, GI-off end state, clean resume, logged"
