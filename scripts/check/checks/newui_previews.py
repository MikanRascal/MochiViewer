"""The item previews in the new interface (#703, board r6 "Item previews"): indra/newview/ssnewuipreviewrules.h.

Compiles scripts/check/test_newui_previews.cpp with the host C++ compiler (plain and -ffast-math) and runs it:
the description and line cleaning, the animation's two buttons (the playing one is Stop, the other switches)
and its Details numbers, the window fitted to its content; the sound's times (current / length), the playhead
and a seek, the waveform's bars and the player's states; the gesture's steps drawn as groups and waits (start
times, words), moving and dragging a step, the wait's settings, the shortcut's keys (the classic choices), what
works when (the permission rules, preview, loading, Save after a change) and the unsaved-close question.

Source rules:
  ROUTE    each classic preview floater is a row of the routing table and opens its native window, one per
           item (the open-request handler -> ssNewUIShowPreview); the where menu's classic row opens the
           classic preview of the same item (ssNewUIOpenClassicPreview, through the bypass).
  CLASSIC  the classic ways in that bypass LLFloaterReg's open request ask the native window first: the
           inventory's Play rows (LLAnimationBridge::performAction), an object's contents
           (llpanelobjectinventory.cpp), LLPreviewGesture::show (whose callers take a null floater); LLPreview::hide
           closes the native window too; a mouse side button binds itself in the gesture's shortcut.
  DATA     the windows act through the classic previews' calls: the animation's request and local motion
           (sendAnimationRequest, startMotion / stopMotion, createMotion for Details and the preload); the sound's
           in-world trigger (send_sound_trigger) and the classic player's engine part (SLSoundPreview) and
           waveform (SLSoundScrub::waveform); the description through LLPreview::canModify and updateServer /
           the object's updateInventory; the gesture's load, save (both paths, the limits, the active gesture
           replaced, the mouse button kept), preview, activation, controller button and the unsaved-changes question (asked in the window).
           The window's keys are key commands (preview_sound_play, preview_gesture_save, preview_step_up / down).
  WORDS    the documents carry no words of their own (every text is a bound string), and every NewUIPreview*
           string the controller uses is in strings.xml.
  SETTING  the Details fold is remembered (UINewPreviewAnimDetails in settings.xml).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-previews"
STAGE = "source"
DESCRIPTION = "item previews: description cleaning, play buttons, Details, fitted height tested; routing, classic hooks, data paths, words"
GUARDS = ("A classic preview opening beside the native one (or instead of it), an animation played or a description saved "
          "through a path the classic preview does not use, words hard-coded in a preview document.")

HEADER = "indra/newview/ssnewuipreviewrules.h"
TEST = "scripts/check/test_newui_previews.cpp"
CTRL = "indra/newview/ssnewuipreviews.cpp"
DOCS = "indra/newview/ssnewuipreviewdocs.h"
ROUTE = "indra/newview/ssnewuiwindowroute.h"
WHERE = "indra/newview/ssnewuiwindowwhere.h"
WINDOW = "indra/newview/ssnewuiwindow.cpp"
BRIDGE = "indra/newview/llinventorybridge.cpp"
TASKINV = "indra/newview/llpanelobjectinventory.cpp"
PREVIEW = "indra/newview/llpreview.cpp"
STRINGS = "indra/newview/skins/default/xui/en/strings.xml"
GESTURE = "indra/newview/llpreviewgesture.cpp"
VIEWERWINDOW = "indra/newview/llviewerwindow.cpp"
# the classic callers of LLPreviewGesture::show that used its floater: they take a null (the native window opened)
SHOW_CALLERS = {"indra/newview/llfloatergesture.cpp": "if (previewp && !previewp->getHost())",
                "indra/newview/llinventorybridge.cpp": "if (preview) // (null: the new interface's gesture window opened)",
                "indra/newview/llviewerinventory.cpp": "if (preview)\n            {\n                gFloaterView->adjustToFitScreen(preview, false);"}
SETTINGS = "indra/newview/app_settings/settings.xml"

# (classic floater, native kind)
KINDS = (("preview_anim", "animation"), ("preview_sound", "sound"), ("preview_gesture", "gesture"))


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def source_rules(ctx):
    bad = []
    route = _code(_read(ctx, ROUTE))
    where = _code(_read(ctx, WHERE))
    for floater, kind in KINDS:
        if '{ "%s", Gate::Always, Gate::Always, "%s", "" }' % (kind, floater) not in route:
            bad.append("ROUTE: %s lacks the %s panel row" % (ROUTE, kind))
        if '{ "%s", "%s", "" }' % (floater, kind) not in route:
            bad.append("ROUTE: %s does not route %s to %s" % (ROUTE, floater, kind))
        if 'return "%s"' % floater not in where:
            bad.append("ROUTE: the where menu has no classic row for %s (%s)" % (kind, WHERE))
    window = _code(_read(ctx, WINDOW))
    handler = window[window.find("setOpenRequestHandler("):]
    handler = handler[:handler.find("});") + 3]
    if "ssNewUIIsPreviewKind(kind)" not in handler or "ssNewUIShowPreview(" not in handler:
        bad.append("ROUTE: the open-request handler sends the classic previews to ssNewUIShowPreview")
    if "ssNewUIOpenClassicPreview(" not in window:
        bad.append("ROUTE: the where menu's classic row opens the classic preview of the same item (ssNewUIOpenClassicPreview)")
    ctrl = _code(_read(ctx, CTRL))
    if not ctrl:
        bad.append("CTRL: %s is missing" % CTRL)
        return bad
    if "SSNewUIClassicProfile" not in ctrl:
        bad.append("ROUTE: the classic row opens the classic preview through the routing table's bypass")
    if "doOnIdleOneTime(" not in ctrl:
        bad.append("ROUTE: a preview opens at the next idle, never inside a click (the profile's crash)")

    bridge = _code(_read(ctx, BRIDGE))
    perform = bridge[bridge.find("void LLAnimationBridge::performAction("):]
    perform = perform[:perform.find("\n}\n")]
    if 'ssNewUIShowPreview("preview_anim"' not in perform:
        bad.append("CLASSIC: the inventory's Play rows (LLAnimationBridge::performAction) ask the native window first")
    task = _code(_read(ctx, TASKINV))
    if 'ssNewUIShowPreview("preview_anim"' not in task or "ssNewUIHidePreview(" not in task:
        bad.append("CLASSIC: an object's animation opens (and is removed from) the native window too (%s)" % TASKINV)
    if 'ssNewUIShowPreview("preview_sound"' not in task:
        bad.append("CLASSIC: an object's sound opens the native window too (%s)" % TASKINV)
    gesture = _code(_read(ctx, GESTURE))
    show = gesture[gesture.find("LLPreviewGesture* LLPreviewGesture::show("):][:500]
    if 'ssNewUIShowPreview("preview_gesture", item_id, object_id)' not in show:
        bad.append("CLASSIC: LLPreviewGesture::show (the Gestures window, the inventory, a new gesture) asks the native window first")
    for rel, need in SHOW_CALLERS.items():
        if need not in _read(ctx, rel):
            bad.append("CLASSIC: %s uses LLPreviewGesture::show's floater without checking it (null while the native window opens)" % rel)
    if "ssNewUIGesturePickSideButton(clicktype, mask, down)" not in _code(_read(ctx, VIEWERWINDOW)):
        bad.append("CLASSIC: a mouse side button binds itself in the gesture window's shortcut (llviewerwindow.cpp handle_side_button)")
    preview = _code(_read(ctx, PREVIEW))
    hide = preview[preview.find("void LLPreview::hide("):][:400]
    if "ssNewUIHidePreview(" not in hide:
        bad.append("CLASSIC: LLPreview::hide closes the native preview too")

    for need, why in (("sendAnimationRequest(", "Play for everyone is the agent's animation request"),
                      ("ANIM_REQUEST_STOP", "Stop and the close stop the in-world request"),
                      ("startMotion(", "Play just for me is the local motion"),
                      ("stopMotion(", "Stop stops the local motion"),
                      ("createMotion(", "the motion is preloaded and Details reads it"),
                      ("LLPreview::canModify(", "the description is editable as classic allows"),
                      ("updateServer(", "your item's description is saved as LLPreview::onCommit saves it"),
                      ("updateInventory(", "an object's item's description is saved in the object"),
                      ("PermYes", "Loops says the classic Yes / No"),
                      ("send_sound_trigger(", "a sound played for everyone is classic's trigger"),
                      ("SLSoundPreview", "a sound plays just for you through the classic player's engine part"),
                      ("SLSoundScrub::waveform(", "the waveform is the classic scrub bar's peaks"),
                      ('matches("preview_sound_play"', "Space is a key command"),
                      ("getAssetData(", "the gesture loads as LLPreviewGesture::loadAsset loads it"),
                      ('"UpdateGestureAgentInventory"', "your gesture saves through the classic upload"),
                      ('"UpdateGestureTaskInventory"', "an object's gesture saves through the classic upload"),
                      ("tryStoreAssetData(", "the legacy save path is kept"),
                      ('"GestureSaveFailedTooManySteps"', "the classic size limit"),
                      ("replaceGesture(", "an active gesture takes the saved one"),
                      ("setMouseTrigger(", "a mouse side button shortcut is kept by the viewer"),
                      ("setControllerButton(", "the controller button applies at once"),
                      ("activateGesture(", "Active is the gesture manager's"),
                      ("playGesture(", "Preview plays through the gesture manager"),
                      ("stopGesture(", "Stop and the close stop the preview"),
                      ("ask(ssnewui::unsavedQuestion(", "unsaved changes are asked in the window (decision 26)"),
                      ("PERM_ITEM_UNRESTRICTED", "steps and drops take only animations and sounds you may give away"),
                      ("LLIsTypeWithPermissions", "the step lists are classic's"),
                      ('matches("preview_gesture_save"', "Ctrl+S is a key command"),
                      ('matches("preview_step_up"', "Alt+Up is a key command"),
                      ('matches("preview_step_down"', "Alt+Down is a key command")):
        if need not in ctrl:
            bad.append("DATA: %s lacks %s (%s)" % (CTRL, need, why))

    docs = _read(ctx, DOCS)
    for name, rml in re.findall(r'(k\w+Rml) = R"rml\((.*?)\)rml"', docs, flags=re.S):
        body = rml[rml.find("<body"):]
        for text in re.findall(r">([^<>]+)<", body):
            words = re.sub(r"\{\{.*?\}\}", "", text).strip()
            if words:
                bad.append("WORDS: %s carries the words %r (bind a string from strings.xml)" % (name, words[:40]))
        for attr in ("placeholder", "title"):
            for v in re.findall(r'\s%s="([^"]*)"' % attr, body):
                bad.append("WORDS: %s has a literal %s %r (bind it)" % (name, attr, v[:40]))
    strings = _read(ctx, STRINGS)
    for s in sorted(set(re.findall(r'"(NewUIPreview\w+)"', ctrl))):
        if 'name="%s"' % s not in strings:
            bad.append("WORDS: %s uses %s, which is not in strings.xml" % (CTRL, s))
    if "<key>UINewPreviewAnimDetails</key>" not in _read(ctx, SETTINGS):
        bad.append("SETTING: UINewPreviewAnimDetails (the Details fold, remembered) is not in settings.xml")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: preview tests not run")
    else:
        for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_previews")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags +
                                   ["-I" + ctx.path("indra/newview"), ctx.path(TEST), "-o", exe],
                                   capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s: %s%s" % (tag, r.stdout, r.stderr))
                    return
                tested = True
    bad = source_rules(ctx)
    for x in bad:
        result.fail(x)
    if not bad:
        result.summary = ("preview rule tests pass; " if tested else "") + "routing, classic hooks, data paths and words wired"
