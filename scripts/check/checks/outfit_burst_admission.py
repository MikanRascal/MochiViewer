"""#1771: an outfit change's burst of COF writes waits its turn; none of it is refused partway."""
import re
from pathlib import Path

from checks._admission_fixture import body

NAME = "outfit-burst-admission"
STAGE = "source"
DESCRIPTION = ("outfit/COF mutation sources queue past the service slots, and a refused attachment "
               "link is offered again")
GUARDS = ("#1771 (1.6.0 Beta 5): 'The inventory service is busy' on every outfit change; part of the "
          "per-item COF link/unlink burst was refused, leaving stale links, missing body parts and "
          "a COF version mismatch that broke the avatar until another viewer repaired the COF.")

# A large avatar: body parts, head, BOM layers, alphas, HUDs and attachments, each a link and an
# unlink, plus gestures. The wait queue must hold several of these at once.
MIN_WAITING = 1024


def _code(text):
    """The text without // comments (these files keep the old upstream calls commented out)."""
    return re.sub(r"//[^\n]*", "", text)


def _constant(header, name):
    match = re.search(r"static constexpr size_t " + name + r" = (\d+);", header)
    return int(match.group(1)) if match else None


def run(ctx, result):
    root = Path(ctx.root)
    hdr = (root / "indra/newview/llappearancemgr.h").read_text()
    src = (root / "indra/newview/llappearancemgr.cpp").read_text()
    att = (root / "indra/newview/llattachmentsmgr.cpp").read_text()

    waiting = _constant(hdr, "MAX_MUTATION_WAITING")
    if waiting is None or waiting < MIN_WAITING:
        result.fail("MAX_MUTATION_WAITING is %s; a normal outfit change needs >= %d queued sources"
                    % (waiting, MIN_WAITING))

    admit = body(src, "LLAdmission LLAppearanceMgr::admitMutationSource(")
    if "mMutationWaiting[" not in admit:
        result.fail("admitMutationSource no longer queues a source when the service slots are full")

    service = body(src, "void LLAppearanceMgr::serviceMutationSources()")
    if "promoteWaitingMutationSources()" not in service:
        result.fail("serviceMutationSources never promotes waiting sources")

    cleanup = body(src, "void LLAppearanceMgr::cleanupMutationSources()")
    if "mMutationWaitingCount" not in cleanup:
        result.fail("cleanupMutationSources leaves waiting sources without a terminal callback")

    link = _code(body(att, "void LLAttachmentsMgr::linkRecentlyArrivedAttachments()"))
    if "tryAddCOFItemLink(" not in link or ".addCOFItemLink(" in link:
        result.fail("linkRecentlyArrivedAttachments must use tryAddCOFItemLink and keep refused links")
    if not re.search(r"if \(status\.accepted\(\)\)\s*mPendingAttachLinks\.insert", link):
        result.fail("an attachment link is marked pending only when it was admitted")

    result.summary = "wait queue %s sources, promotion + cleanup, attachment link re-offer" % waiting
