"""RmlUi opens its files (fonts, images, documents) through the viewer's UTF-8 file layer (#1775).

Source rules:
  FILES    ssrmluihost.cpp sets an Rml::FileInterface before Rml::Initialise and clears it at shutdown: RmlUi's
           default one opens with fopen, which on Windows reads the UTF-8 path in the ANSI code page, so an install
           under a folder with accented letters loaded no font and no image (a login screen with no text).
  LLFILE   that file interface opens with LLFile::fopen.
  REQUIRED the regular face (DejaVuSans.ttf) failing to load stops the host, so the classic interface is used instead
           of one with no text (the old test, face[9] == '.', never matched).
"""
import re

NAME = "rmlui-file-paths"
STAGE = "source"
DESCRIPTION = "RmlUi's fonts and images open through LLFile (UTF-8 paths), and a missing regular face stops the host"
GUARDS = "The new interface drawing no text and no images when installed under a folder with accented letters."

FILE = "indra/newview/ssrmluihost.cpp"


def run(ctx, result):
    with open(ctx.path(FILE), encoding="utf-8") as f:
        text = f.read()
    init = text.find("Rml::Initialise()")
    setf = text.find("Rml::SetFileInterface(&")
    if setf < 0 or init < 0 or setf > init:
        result.fail("FILES: %s sets no Rml::FileInterface before Rml::Initialise" % FILE)
    if "Rml::SetFileInterface(nullptr)" not in text:
        result.fail("FILES: %s does not clear its file interface at shutdown" % FILE)
    m = re.search(r"class\s+(\w+)\s+final\s*:\s*public\s+Rml::FileInterface\s*\{(.*?)\n\};", text, re.S)
    if not m or "LLFile::fopen(" not in m.group(2):
        result.fail("LLFILE: the RmlUi file interface does not open with LLFile::fopen")
    if "face[9]" in text or not re.search(r'LoadFontFace\([^;]*\)\)\s*&&\s*std::string\(face\)\s*==\s*"DejaVuSans\.ttf"', text):
        result.fail("REQUIRED: the regular face failing to load does not stop the host")
    result.summary = "RmlUi files open through LLFile; the regular face is required"
