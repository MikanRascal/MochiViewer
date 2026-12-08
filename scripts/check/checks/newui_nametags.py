"""Name tags and speech bubbles (#703, decision 20, boards 20 and 20b), in both interfaces.

Compiles scripts/check/test_newui_nametags.cpp with the host C++ compiler and runs it: the bubble's
lines (four at most, two a message, newest kept), their 15 s fade, their colours, the name's colour
precedence (RLVa's anonym, group, contact set, you, friend, blocked, Linden), the friend icon and the
typing dots.

Source rules:
  TAG      llhudnametag.cpp draws the kit surface (NameTag_Surface, one 9-slice quad), no text shadow,
           its parts in llnametagrules.h's order (name lines, the 1 dp line and the chat, the typing
           dots last), the chat faded and the dots lit at draw time; no vertex buffer of its own.
  AVATAR   llvoavatar.cpp plans the bubble, picks the name's colour and the friend icon, and shows
           typing (your own from your own typing) through llnametagrules.h; RLVa's anonym stays.
  ASSETS   NameTag_Surface / _Line / _Friend are in textures.xml and shipped.
  FONTS    fonts.xml and every font set define Inter, InterSemi and the Tag / TagCaption sizes.
  DEFAULTS ChatBubbleOpacity is 0.8 by default, NameTagShowFriends on; the kit colours are in
           colors.xml; the status words are in sentence case.
"""
import os
import re
import shutil
import struct
import subprocess
import tempfile
import zlib

NAME = "newui-nametags"
STAGE = "source"
DESCRIPTION = "Name tags and speech bubbles: bubble, fade, colour and typing rules tested; tag drawing, fonts, assets and defaults wired"
GUARDS = "A tag that loses its kit surface, its friend mark or RLVa's anonym; a bubble that grows past ten lines; tags that cost more than one quad and their glyphs."

HEADER = "indra/newview/llnametagrules.h"
TEST = "scripts/check/test_newui_nametags.cpp"
TAG = "indra/newview/llhudnametag.cpp"
AVATAR = "indra/newview/llvoavatar.cpp"
TEXTURES_DIR = "indra/newview/skins/default/textures/"
TEXTURES = TEXTURES_DIR + "textures.xml"
FONTS = "indra/newview/skins/default/xui/en/fonts.xml"
FONTSETS = "indra/newview/fontsets"
SETTINGS = "indra/newview/app_settings/settings.xml"
COLORS = "indra/newview/skins/default/colors.xml"
SKIN_COLORS = "indra/newview/skins/slipstream/colors.xml"
STRINGS = "indra/newview/skins/default/xui/en/strings.xml"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _setting(xml, key):
    m = re.search(r"<key>%s</key>\s*<map>(.*?)</map>" % re.escape(key), xml, re.S)
    if not m:
        return None
    v = re.search(r"<key>Value</key>\s*<(?:real|integer|boolean|string)>([^<]*)<", m.group(1))
    return v.group(1).strip() if v else None


def _png_pixel(path, x, y):
    """One RGBA pixel of an 8-bit RGBA, non-interlaced PNG (enough for the tag's baked surface)."""
    with open(path, "rb") as f:
        data = f.read()
    pos, idat, w, h = 8, b"", 0, 0
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        if kind == b"IHDR":
            w, h, depth, ctype, _, _, lace = struct.unpack(">IIBBBBB", body)
            if depth != 8 or ctype != 6 or lace:
                return None
        elif kind == b"IDAT":
            idat += body
        pos += 12 + n
    raw, stride, rows, prev = zlib.decompress(idat), w * 4, [], bytearray(w * 4)
    for r in range(h):
        ft, line = raw[r * (stride + 1)], bytearray(raw[r * (stride + 1) + 1:(r + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - 4] if i >= 4 else 0
            b = prev[i]
            c = prev[i - 4] if i >= 4 else 0
            if ft == 1:
                line[i] = (line[i] + a) & 255
            elif ft == 2:
                line[i] = (line[i] + b) & 255
            elif ft == 3:
                line[i] = (line[i] + (a + b) // 2) & 255
            elif ft == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(line)
        prev = line
    return tuple(rows[y][x * 4:x * 4 + 4])


def _contrast(fg, bg):
    def lum(rgb):
        ch = [(v / 255.0) / 12.92 if v / 255.0 <= 0.04045 else ((v / 255.0 + 0.055) / 1.055) ** 2.4 for v in rgb]
        return 0.2126 * ch[0] + 0.7152 * ch[1] + 0.0722 * ch[2]
    a, b = lum(fg), lum(bg)
    return (max(a, b) + 0.05) / (min(a, b) + 0.05)


def source_rules(ctx):
    bad = []
    tag = _read(ctx, TAG)
    for needle in ('"NameTag_Surface"', '"NameTag_Line"', "sltag::lineAlpha(", "sltag::typingDotLit(",
                   "LLFontGL::NO_SHADOW", "addBubbleLine(", "mBubbleSegments",
                   "sltag::tagParts(", "mTypingSegments"):
        if needle not in tag:
            bad.append("TAG: %s lacks %s" % (TAG, needle))
    if "DROP_SHADOW" in tag:
        bad.append("TAG: %s draws a text shadow (decision 20: none)" % TAG)
    if "LLVertexBuffer" in tag:
        bad.append("TAG: %s builds geometry of its own (one quad and its glyphs per tag)" % TAG)
    if "mLabelSegments" in tag or "Rounded_Rect_Top" in tag:
        bad.append("TAG: %s still draws the classic bubble label strip" % TAG)

    av = _read(ctx, AVATAR)
    for needle in ("sltag::planBubble(", "sltag::chatTone(", "sltag::nameColour(", "sltag::friendIcon(",
                   "sltag::typingShown(", "sltag::lineAlive(", "LLHUDNameTag::getTagNameFont()",
                   "LLHUDNameTag::getTagCaptionFont()", "setLastLineIcon(", "setTyping(", "sltag::typingOf(",
                   "AGENT_STATE_TYPING",
                   "RlvStrings::getAnonym(", "is_anonymised", '"NameTag_Friend"'):
        if needle not in av:
            bad.append("AVATAR: %s lacks %s" % (AVATAR, needle))

    textures = _read(ctx, TEXTURES)
    for name in ("NameTag_Surface", "NameTag_Line", "NameTag_Friend"):
        m = re.search(r'<texture name="%s"[^>]*file_name="([^"]+)"' % name, textures)
        if not m:
            bad.append("ASSETS: textures.xml has no %s" % name)
        elif not os.path.isfile(ctx.path(TEXTURES_DIR + m.group(1))):
            bad.append("ASSETS: %s's %s is not shipped" % (name, m.group(1)))

    sets = [FONTS] + sorted(os.path.join(FONTSETS, f) for f in os.listdir(ctx.path(FONTSETS))
                            if f.startswith("fonts_") and f.endswith(".xml"))
    for rel in sets:
        xml = _read(ctx, rel)
        for needle in ('<font name="Inter"', '<font name="InterSemi"', "<file>Inter-Regular.ttf</file>",
                       "<file>Inter-SemiBold.ttf</file>", '<font_size name="Tag"', '<font_size name="TagCaption"'):
            if needle not in xml:
                bad.append("FONTS: %s lacks %s (a font set without it draws tags in the classic font)" % (rel, needle))

    settings = _read(ctx, SETTINGS)
    if _setting(settings, "ChatBubbleOpacity") not in ("0.8", "0.80"):
        bad.append("DEFAULTS: ChatBubbleOpacity's default must be 0.8 (decision 20, the owner's lighter tag)")
    if _setting(settings, "NameTagShowFriends") not in ("1", "true"):
        bad.append("DEFAULTS: NameTagShowFriends must be on by default")
    # The owner's lighter tag (2026-11-29): on the slate at the default opacity over a white sky,
    # the name's text colour keeps 7:1 and the tag's muted and friend colours 4.5:1.
    surface = ctx.path(TEXTURES_DIR + "NameTag_Surface.png")
    px = _png_pixel(surface, 8, 8) if os.path.isfile(surface) else None
    try:
        opacity = float(_setting(settings, "ChatBubbleOpacity") or "nan")
    except ValueError:
        opacity = float("nan")
    if not px or px[3] != 255:
        bad.append("DEFAULTS: NameTag_Surface.png's centre must be an opaque RGBA pixel")
    elif not opacity == opacity:
        bad.append("DEFAULTS: no ChatBubbleOpacity default to test the tag's contrast with")
    else:
        over_white = tuple(opacity * v + (1.0 - opacity) * 255.0 for v in px[:3])
        default_colors, skin_colors = _read(ctx, COLORS), _read(ctx, SKIN_COLORS)
        for name, need, sources in (("NameTagText", 7.0, (default_colors,)),
                                    ("NameTagCaption", 4.5, (default_colors,)),
                                    ("NameTagFriend", 4.5, (default_colors, skin_colors))):
            for xml in sources:
                m = re.search(r'name="%s"\s*value="([\d.]+) ([\d.]+) ([\d.]+)' % name, xml)
                if not m:
                    bad.append("DEFAULTS: %s must be a plain value in every skin that sets it" % name)
                    continue
                rgb = tuple(float(v) * 255.0 for v in m.groups())
                ratio = _contrast(rgb, over_white)
                if ratio < need:
                    bad.append("DEFAULTS: %s on the tag over a white sky is %.2f:1 (needs %.1f:1)" % (name, ratio, need))
    colors = _read(ctx, COLORS)
    for name, value in (("NameTagText", "0.9098 0.9176 0.9294 1"), ("NameTagCaption", "0.7255 0.7451 0.7686 1"),
                        ("NameTagEdge", "0.1961 0.2314 0.3059 1")):
        if not re.search(r'name="%s"\s*value="%s"' % (name, re.escape(value)), colors):
            bad.append("DEFAULTS: colors.xml's %s must be the kit's %s" % (name, value))
    strings = _read(ctx, STRINGS)
    for name, text in (("AvatarDoNotDisturb", "Do not disturb"), ("AvatarAutoResponse", "Auto-response"),
                       ("AvatarEditingAppearance", "Editing appearance"), ("AvatarLoading", "Loading")):
        if '<string name="%s">%s</string>' % (name, text) not in strings:
            bad.append("DEFAULTS: strings.xml's %s must read '%s' (sentence case)" % (name, text))
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the name tag rule tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_nametags")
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
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("rule tests pass; " if tested else "") + "tag drawing, avatar rules, assets, fonts and defaults wired"
