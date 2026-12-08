"""The chat image preview in the new interface (#703): an image from a chat link in a native window.

Compiles scripts/check/test_newui_imagepreview.cpp with the host C++ compiler and runs it: the window's title
from the link (its file name, else its host), the image fitted in its well (aspect kept, never past 1:1), the
checker behind it, the format's name, whether an animation plays, the more menu's own rows, when Save works and
that an error always says why (ssnewuiimagepreviewrules.h).

Source rules:
  OPEN     the open-request handler sends chat_image_preview (routed by ssnewuiwindowroute.h) to
           ssNewUIShowImagePreview with the request's link; the where menu's classic row opens the classic
           window for the same link (ssNewUIOpenClassicImagePreview); the window opens at the next idle, never
           inside the click that asked (a chat card's click runs inside RmlUi).
  SAME     the classic window's handlers: the link opens through LLUrlAction::openURLExternal (the link policy
           and the confirm for an external link), Copy link through LLUrlAction::copyURLToClipboard, Save to disk
           and Upload to inventory through the classic floater's own LLFloaterChatImage::saveImage / uploadImage
           (the same file picker, the same upload floater), the image through LLChatImageCache::requestFull.
  KEYS     Ctrl+C copies the link through the image_preview_copy_link key command; Esc never closes the window (rule 2.7,
           decision 26: it lets go, as every window).
  WORDS    every word the controller shows is a strings.xml string (LLTrans "NewUIImage*"), and every one it
           asks for exists.
  PICTURE  the picture is the llpicture decorator (ssnewuiimagegeometry.h), fitted with ssimage::fit and drawn
           on ssimage::checkerSquare's checker; the window builds it only from a resident viewer image.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-imagepreview"
STAGE = "source"
DESCRIPTION = "the chat image preview's native window: rules tested; routed, the classic handlers, its keys and words"
GUARDS = "The new interface's chat image preview opening the classic window, skipping the link policy, or showing a blank on error."

RULES = "indra/newview/ssnewuiimagepreviewrules.h"
TEST = "scripts/check/test_newui_imagepreview.cpp"
CONTROLLER = "indra/newview/ssnewuiimagepreview.cpp"
FRAMEWORK = "indra/newview/ssnewuiwindow.cpp"
CLASSIC = "indra/newview/llfloaterchatimage.cpp"
GEOMETRY = "indra/newview/ssnewuiimagegeometry.h"
STRINGS = "indra/newview/skins/default/xui/en/strings.xml"
KEYS = "indra/newview/skins/default/xui/en/key_commands.xml"
CMAKE = "indra/newview/CMakeLists.txt"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def _function(text, signature):
    start = text.find(signature)
    if start < 0:
        return ""
    opening = text.find("{", start)
    depth, end = 1, opening + 1
    while depth and end < len(text):
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]


def source_rules(ctx):
    bad = []
    fw = _code(_read(ctx, FRAMEWORK))
    handler = fw[fw.find("setOpenRequestHandler("):]
    handler = handler[:handler.find("});") + 3]
    if "ssNewUIShowImagePreview(" not in handler:
        bad.append("OPEN: the open-request handler does not send chat_image_preview to ssNewUIShowImagePreview")
    if "ssNewUIOpenClassicImagePreview(" not in _function(fw, "void runWhere("):
        bad.append("OPEN: the where menu's classic row does not open the classic image preview of the same link")
    src = _read(ctx, CONTROLLER)
    code = _code(src)
    if not code:
        return bad + ["%s is missing" % CONTROLLER]
    show = _function(code, "bool ssNewUIShowImagePreview(")
    if "doOnIdleOneTime(" not in show or "opensNative(" not in show:
        bad.append("OPEN: ssNewUIShowImagePreview must ask the routing (opensNative) and open at the next idle (doOnIdleOneTime)")
    for call, why in (("LLUrlAction::openURLExternal(", "Open in browser: the link policy and the confirm"),
                      ("LLUrlAction::copyURLToClipboard(", "Copy link"),
                      ("LLFloaterChatImage::saveImage(", "Save to disk: the classic file picker"),
                      ("LLFloaterChatImage::uploadImage(", "Upload to inventory: the classic upload floater"),
                      ("LLChatImageCache::instance().requestFull(", "the image: the classic window's fetch"),
                      ("cancelFull(", "a closed window's fetch cancelled")):
        if call not in code:
            bad.append("SAME: %s does not call %s (%s)" % (CONTROLLER, call, why))
    classic = _code(_read(ctx, CLASSIC))
    for fn in ("LLFloaterChatImage::saveImage(", "LLFloaterChatImage::uploadImage("):
        if fn not in classic:
            bad.append("SAME: %s has no %s (the classic window and the native one share it)" % (CLASSIC, fn))
    if not re.search(r'matches\(\s*"image_preview_copy_link"', code):
        bad.append("KEYS: the window does not copy its link through the image_preview_copy_link key command")
    if not re.search(r'name="image_preview_copy_link"[^>]*shortcut="control\|C"', _read(ctx, KEYS), flags=re.S):
        bad.append("KEYS: key_commands.xml has no image_preview_copy_link on Ctrl+C")
    on_key = _function(code, "bool onKey(")
    if "KEY_ESCAPE" in on_key or "close(this)" in on_key:
        bad.append("KEYS: Esc closes the image window (onKey); rule 2.7: Esc never closes a window, it lets go")
    strings = set(re.findall(r'<string\s+name="([^"]+)"', _read(ctx, STRINGS)))
    asked = set(re.findall(r'LLTrans::getString\(\s*"([^"]+)"', code))
    for name in sorted(asked):
        if name not in strings:
            bad.append("WORDS: strings.xml has no %s" % name)
    if not any(n.startswith("NewUIImage") for n in asked):
        bad.append("WORDS: the window's words do not come from strings.xml (LLTrans NewUIImage*)")
    words = re.search(r'mV\.\w+\s*=\s*"(?!ll\w+\()[A-Za-z][^"]*"', code)  # (a decorator, llpicture(...), is no word)
    if words:
        bad.append("WORDS: a word set in code instead of strings.xml: %s" % words.group(0))
    geometry = _code(_read(ctx, GEOMETRY))
    if '"llpicture"' not in geometry or "ssimage::fit(" not in geometry or "ssimage::checkerSquare(" not in geometry:
        bad.append("PICTURE: %s has no llpicture decorator fitted by ssimage::fit on ssimage::checkerSquare's checker" % GEOMETRY)
    if "viewerImageSource(" not in code:
        bad.append("PICTURE: the window's picture is not a resident viewer image (SSRmlUiAtlas::viewerImageSource)")
    if "ssnewuiimagepreview.cpp" not in _read(ctx, CMAKE):
        bad.append("%s does not build ssnewuiimagepreview.cpp" % CMAKE)
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(RULES)):
        result.fail("%s is missing" % RULES)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: image preview tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_imagepreview")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    problems = source_rules(ctx)
    for p in problems:
        result.fail(p)
    if not problems:
        result.summary = ("image preview rules tested; " if tested else "") + "routed, the classic handlers, keys and words"
