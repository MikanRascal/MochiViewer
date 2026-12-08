"""Actual friend-card caller and callback with production intrusive ownership."""
from pathlib import Path
from checks._admission_fixture import body, header, execute

NAME = "friend-card-caller-admission"
STAGE = "source"
DESCRIPTION = "friend-card sent marker follows typed calling-card root admission and real model evidence"
GUARDS = "Root refusal/OOM strands a marker, null completion clears a replay fence, or synchronous success reinstalls sent state."


def fixture(root):
    root = Path(root)
    source = (root / "indra/newview/llfriendcard.cpp").read_text()
    caller = body(source, "void LLFriendCardsManager::addFriendCardToInventory(")
    assert "LLAvatarName" not in caller and "LL_DEBUGS" not in caller
    assert "try_create_inventory_callingcard(" in caller
    template = (root / "scripts/check/friend_card_caller_admission_fixture.cpp.in").read_text()
    refcount = (root / "indra/llcommon/llrefcount.cpp").read_text()
    replacements = {
        "@ADMISSION@": header(root / "indra/llcommon/lladmission.h"),
        "@REFCOUNT@": body((root / "indra/llcommon/llrefcount.h").read_text(), "class LL_COMMON_API LLRefCount") + ";",
        "@REFCTOR@": body(refcount, "LLRefCount::LLRefCount()"),
        "@REFDTOR@": body(refcount, "LLRefCount::~LLRefCount()"),
        "@POINTER@": body((root / "indra/llcommon/llpointer.h").read_text(), "template <class Type> class LLPointer") + ";",
        "@CALLBACKBASE@": body((root / "indra/newview/llviewerinventory.h").read_text(), "class LLInventoryCallback :") + ";",
        "@CALLBACK@": body(source, "class CreateFriendCardCallback :") + ";",
        "@MARKERS@": body(source, "void LLFriendCardsManager::putAvatarData(") + "\n"
            + body(source, "const LLUUID LLFriendCardsManager::extractAvatarID("),
        "@CALLER@": caller,
    }
    for marker, code in replacements.items():
        template = template.replace(marker, code)
    return template


def run(ctx, result):
    execute(ctx, result, fixture(ctx.root), "friend-card-caller")
    result.summary = "actual caller/callback/marker helpers + real LLPointer/LLRefCount: false/OOM rollback, sync normal/null, wrong/missing receipt fences, bounded root pressure and model reconciliation; inert native root"
