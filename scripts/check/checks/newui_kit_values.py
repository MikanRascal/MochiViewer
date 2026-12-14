"""The new interface's kit values follow the boards (#703, decision 11).

Compiles scripts/check/test_newui_kit_values.cpp with ssnewuikitstyle.cpp (std only) and runs it:
the numbers in ssnewuikitvalues.h (concentric corners, heights, radii, weights), the token table
of both themes (semibold 600, radii 6 / 14 / 16 and the nested ones, bar 28 / controls 22 / rows
28 / dense 22 / tabs 28, solid borders, solid surfaces, Slipstream's colours (decision 18), the bad
colour) and the generated stylesheet (no blur, no box shadow, no bold, accent text only for links, the bad-colour
class for menu rows).

Source rules:
  WEIGHT   no document (the bar, palette, tools, status, menus, windows, camera mode, Video Studio)
           sets font-weight bold or 700: strong text is $weightStrong (rule 5.1).
  BLUR     a document blurs only under .glass (the target runs the blur), only with $blur (the
           boards' 12 dp, rule 10.2), and only a surface the boards draw as glass: the kit blurs
           floating bars, popovers, panels, windows, capsules, tip cards, the Stand up pill, the
           tool tab and chips; camera mode adds its bar, strip, readout and chat field (#bar, #strip,
           #readout, #cline); the chat lines both chat streams share (.ln, ssnewuichatfeeddocs.h). They all sample one shared blur of the world (newui-backdrop), so a small
           surface costs a draw, not a pass. The bar controller puts .glass only on the new
           interface's own documents.
  ACCENT   camera mode's status pills have no accent text (on = tint and semibold, rule 5.5).
  SELECTED no rule draws accent text on the $selected tint (under 4.5:1 with the purple accent; on =
           tint and semibold in the text colour, rule 5.5).
  BEST     a "best" band (the frame rate from 60, a setting's cheapest cost) is $best, the previous blue,
           never the purple $accent (the maintainer's round-3 call).
  RADII    camera mode keeps board 11's corners: #readout on $radiusCamera.
  BAR      ssnewui.cpp places the bar, the status area and the tool grid with sskit::kBarDp, the
           height the kit draws ($barH), not a number of its own.
  CAMERA   camera mode's grid menu opens 8 dp under its chip row (#chips top + $controlH + 8).
  LITERAL  no new-interface stylesheet (the kit's, a document's <style> or an inline style, camera mode's, Video Studio's) writes a raw
           colour (#hex, rgb(), hsl(), a colour name): colours are tokens ($text, $surface, ... in ssnewuikitstyle.cpp's
           token table, one set per theme), or the light theme (board 13, rule 10.4) shows the dark theme's colour. The few
           legitimate literals are in LITERAL_ALLOWED with the reason.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-kit-values"
STAGE = "source"
DESCRIPTION = "kit values follow the boards: weights, radii (concentric), heights, solid borders and surfaces, Slipstream's colours, the bad colour"
GUARDS = "Kit drift from the boards (bold text, 10 dp panels, 32 dp bar, see-through rims, blur, accent names); bars placed at a height the kit no longer draws."

VALUES = "indra/newview/ssnewuikitvalues.h"
KIT = "indra/newview/ssnewuikitstyle.cpp"
TEST = "scripts/check/test_newui_kit_values.cpp"
NEWUI = "indra/newview/ssnewui.cpp"
DOCUMENTS = ("indra/newview/ssnewuidocs.h", "indra/newview/ssnewuistatusdocs.h", "indra/newview/ssnewuiwindowdocs.h",
             "indra/newview/sscameraview.cpp", "indra/newview/slvideostudiodoc.h", "indra/newview/ssnewuiprofiledocs.h")
CAMERA = "indra/newview/sscameraview.cpp"
# The selectors that may blur, per document: the boards' glass surfaces (one shared blur, ssrmluibackdrop.h).
LINE_DOCS = "indra/newview/ssnewuichatfeeddocs.h"
BLUR_ALLOWED = {CAMERA: (".glass #strip", ".glass #bar", ".glass #readout", ".glass #cline"),
                # the top bar's styles (board 1b): the Full width strip, and in No background each control's pill
                "indra/newview/ssnewuidocs.h": (".glass #barwrap.full", ".glass #barwrap.nobg #hamburger", ".glass #barwrap.nobg #place",
                                                ".glass #barwrap.nobg #pins .tbtn")}


# Every file that carries new-interface CSS (the kit's sheet and the documents, in C++ strings): no raw colours in them.
LITERAL_FILES = ("indra/newview/ssnewuikitstyle.cpp",) + DOCUMENTS + (
    "indra/newview/ssnewuipersondocs.h", "indra/newview/ssnewuistreamdocs.h", "indra/newview/ssnewuichatfeeddocs.h",
    "indra/newview/ssnewuiinventory.cpp", "indra/newview/ssnewuipeople.cpp",
    "indra/newview/ssnewuiwindow.cpp", "indra/newview/ssnewui.cpp", "indra/newview/ssnewuinotices.cpp", "indra/newview/ssnewuitools.cpp",
    "indra/newview/ssnewuistatus.cpp", "indra/newview/ssnewuiperson.cpp", "indra/newview/ssnewuiplace.cpp", "indra/newview/ssnewuimenus.cpp",
    "indra/newview/sscamerarail.cpp", "indra/newview/sscamerapanelctl.cpp", "indra/newview/sscameralightctl.cpp", "indra/newview/slvideostudioview.cpp")
# (file, the literal) -> why it is not a theme token
LITERAL_ALLOWED = {
    ("indra/newview/sscameraview.cpp", "#ffffff00"): "the tilt ring's gradient: a line drawn on the world in white in both themes, set from C++ at run time (like the viewfinder's $finder* tokens)",
    ("indra/newview/sscameraview.cpp", "#ffffffa6"): "the tilt ring's gradient (see above)",
}
_COLOUR_PROPS = r"(?:color|background-color|border(?:-[a-z]+)*|outline(?:-color)?|image-color|decorator|font-effect|box-shadow|drop-shadow)"
_COLOUR_NAMES = r"(?:white|black|red|green|blue|orange|yellow|pink|purple|gr[ae]y|silver|gold|cyan|magenta|navy|teal|maroon)"


def literals_in(text):
    """The raw colours a source writes in its CSS: (token, line number). Comments are skipped; "&#8593;" and issue numbers are not colours."""
    found = []
    text = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m.group(0)), text, flags=re.S)
    for number, line in enumerate(text.split("\n"), 1):
        code = line
        if not re.search(r"://", code):
            code = re.sub(r"//.*$", "", code)
        for m in re.finditer(r"(?<![&\w])(#[0-9a-fA-F]{8}|#[0-9a-fA-F]{6})\b", code):
            found.append((m.group(1).lower(), number))
        for m in re.finditer(r"[:,(]\s*(#[0-9a-fA-F]{3,4})\b(?![0-9a-fA-F])", code):
            if not m.group(1)[1:].isdigit():  # "(#703)" is a ticket number, not a colour
                found.append((m.group(1).lower(), number))
        for m in re.finditer(r"\b(?:rgba?|hsla?)\s*\(", code):
            found.append((m.group(0), number))
        for m in re.finditer(r"\b%s\s*:[^;}\"]*?\b(%s)\b" % (_COLOUR_PROPS, _COLOUR_NAMES), code):
            found.append((m.group(1), number))
    return found


def literal_rules(ctx):
    bad = []
    for rel in LITERAL_FILES:
        text = _read(ctx, rel)
        if rel.endswith("ssnewuikitstyle.cpp"):
            # the token table is where the colours live: only the stylesheet's raw strings are checked
            blocks = re.findall(r'R"rcss\((.*?)\)rcss"', text, flags=re.S)
            text = "\n".join(blocks)
        for token, number in literals_in(text):
            if (rel, token) in LITERAL_ALLOWED:
                continue
            bad.append("LITERAL: %s:%d writes the raw colour %s: use a token ($text, $muted, $accent, $friend, $bad, ...) so the light theme has its own"
                       % (rel, number, token))
    return bad


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _styles(text):
    """The CSS of every RML document in a source: its <style> blocks."""
    return "".join(re.findall(r"<style>(.*?)</style>", text, flags=re.S))


def colour_rules(ctx):
    """SELECTED and BEST over the kit's sheet and every document's styles."""
    bad = []
    for rel in ("indra/newview/ssnewuikitstyle.cpp",) + LITERAL_FILES[1:] + ("indra/newview/ssnewuisettingsview.h", "indra/newview/ssnewuistatusdocs.h"):
        text = _read(ctx, rel)
        css = "\n".join(re.findall(r'R"rcss\((.*?)\)rcss"', text, flags=re.S)) if rel.endswith("ssnewuikitstyle.cpp") else _styles(text)
        css = re.sub(r"/\*.*?\*/", "", css, flags=re.S)
        for sel, body in re.findall(r"([^{}]+)\{([^}]*)\}", css):
            sel = " ".join(sel.split())
            if re.search(r"background-color:\s*\$selected\b", body) and re.search(r"(?<![-\w])color:\s*\$accent", body):
                bad.append("SELECTED: %s '%s' draws accent text on the $selected tint (use $text, semibold)" % (rel, sel))
            if re.search(r"(^|[ ,.])(best|cost-blue)\b", sel) and not re.search(r"color:\s*\$best;", body):
                bad.append("BEST: %s '%s' must be $best (the frame rate's blue), not the accent" % (rel, sel))
    return bad


def source_rules(ctx):
    bad = []
    for rel in DOCUMENTS:
        css = re.sub(r"/\*.*?\*/", "", _styles(_read(ctx, rel)), flags=re.S)
        for sel, body in re.findall(r"([^{}]+)\{([^}]*)\}", css):
            sel = " ".join(sel.split())
            if re.search(r"font-weight\s*:\s*(?:bold|bolder|[7-9]00)\b", body):
                bad.append("WEIGHT: %s '%s' is bold (strong text is $weightStrong, semibold 600)" % (rel, sel))
            for value in re.findall(r"backdrop-filter\s*:\s*([^;]+)", body):
                value = value.strip()
                if value == "none":
                    continue
                allowed = BLUR_ALLOWED.get(rel, ())
                for one in (x.strip() for x in sel.split(",")):
                    if value != "$blur" or one not in allowed:
                        bad.append("BLUR: %s '%s' blurs (%s); only %s may, with $blur under .glass"
                                   % (rel, one, value, ", ".join(allowed) or "nothing"))

    newui = _read(ctx, NEWUI)
    if '#include "ssnewuikitvalues.h"' not in newui or not re.search(r"kBarDp\s*=\s*sskit::kBarDp", newui):
        bad.append("BAR: %s must place the bar with sskit::kBarDp (the kit's $barH)" % NEWUI)

    if "newUIDocument(doc)" not in newui or 'SetClass("glass", glass)' not in newui:
        bad.append("BLUR: %s must put .glass on the new interface's own documents only (newUIDocument)" % NEWUI)

    camera = _read(ctx, CAMERA)
    for sel in BLUR_ALLOWED[CAMERA]:
        if not re.search(r"\n[^{}\n]*%s[^{}\n]*\{[^}]*backdrop-filter: \$blur" % re.escape(sel), camera):
            bad.append("BLUR: camera mode's %s is glass on the boards: it must blur ($blur)" % sel)
        # rounded corners: the glass is then drawn as its own shape (no clip mask, no pass)
        own = re.search(r"\n%s \{([^}]*)\}" % re.escape(sel.replace(".glass ", "")), camera)
        if not own or not re.search(r"border-radius:\s*\$radius\w*", own.group(1)):
            bad.append("BLUR: camera mode's glass %s needs a kit radius (its own shape samples the shared blur)" % sel)
    # the chat lines camera mode and the stream over the world share: glass on the boards, on a kit radius
    line = "\n".join(re.findall(r'R"rcss\((.*?)\)rcss"', _read(ctx, LINE_DOCS), flags=re.S))
    if not re.search(r"\n\.glass \.ln \{[^}]*backdrop-filter: \$blur", line):
        bad.append("BLUR: the shared chat line (.glass .ln, %s) is glass on the boards: it must blur ($blur)" % LINE_DOCS)
    own = re.search(r"\n\.ln \{([^}]*)\}", line)
    if not own or not re.search(r"border-radius:\s*\$radius\w*", own.group(1)):
        bad.append("BLUR: the shared chat line .ln needs a kit radius (its own shape samples the shared blur)")
    for sel, body in re.findall(r"([^{}]+)\{([^}]*)\}", re.sub(r"/\*.*?\*/", "", line, flags=re.S)):
        for value in re.findall(r"backdrop-filter\s*:\s*([^;]+)", body):
            if value.strip() != "none" and (value.strip() != "$blur" or " ".join(sel.split()) != ".glass .ln"):
                bad.append("BLUR: %s '%s' blurs; only .glass .ln may, with $blur" % (LINE_DOCS, " ".join(sel.split())))
    if re.search(r"\n#status \.st\.accent \{[^}]*\$accent", camera):
        bad.append("ACCENT: camera mode's #status .st.accent is accent text (on = tint and semibold)")
    readout = re.search(r"\n#readout \{([^}]*)\}", camera)
    if not readout or "border-radius: $radiusCamera" not in readout.group(1):
        bad.append("RADII: camera mode's #readout must keep board 11's corners ($radiusCamera)")
    chips = re.search(r"\n#chips \{[^}]*top: (\d+)dp", camera)
    grid = re.search(r"\n#gridpop \{[^}]*top: (\d+)dp", camera)
    if not chips or not grid or int(grid.group(1)) != int(chips.group(1)) + 22 + 8:
        bad.append("CAMERA: #gridpop must open 8 dp under the 22 dp chip row (#chips top + 22 + 8)")
    return bad


def run(ctx, result):
    for rel in (VALUES, KIT, TEST):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the kit value tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_kit_values")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), ctx.path(KIT), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    bad = source_rules(ctx) + literal_rules(ctx) + colour_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("value tests pass; " if tested else "") + "documents carry no bold; only the boards' glass surfaces blur, under .glass; the bar is placed at the kit's height"
