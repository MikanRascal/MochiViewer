#!/usr/bin/env python3
"""Generate the Classic UI Mochi Dark and Mochi Light skins.

Builds indra/newview/skins/mochi_dark and indra/newview/skins/mochi_light from
the geometry and alpha shapes of skins/default, matching
the Modern UI Mochi Dark / Mochi Light palette tokens in ssnewuikitstyle.cpp.

    python scripts/content_tools/mochi_skin_textures.py

Requires Pillow (PIL).
"""

import colorsys
import json
import os
import shutil
import xml.etree.ElementTree as ET
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SKINS = os.path.join(ROOT, "indra", "newview", "skins")
SLIP = os.path.join(SKINS, "slipstream")
DEFAULT = os.path.join(SKINS, "default")


def hex_to_rgb(h):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def rgb_to_f4(rgb, a=1.0):
    return f"{rgb[0] / 255.0:.4f} {rgb[1] / 255.0:.4f} {rgb[2] / 255.0:.4f} {a:g}"


def clamp8(x):
    return max(0, min(255, int(round(x))))


def mix(a, b, t):
    return tuple(clamp8(x + (y - x) * t) for x, y in zip(a, b))


def grey_of(px):
    return (px[0] + px[1] + px[2]) / 3.0


def rel_luminance(rgb):
    def chan(v):
        s = v / 255.0
        return s / 12.92 if s <= 0.03928 else ((s + 0.055) / 1.055) ** 2.4
    return 0.2126 * chan(rgb[0]) + 0.7152 * chan(rgb[1]) + 0.0722 * chan(rgb[2])


def contrast_ratio(c1, c2):
    l1, l2 = rel_luminance(c1), rel_luminance(c2)
    hi, lo = max(l1, l2), min(l1, l2)
    return (hi + 0.05) / (lo + 0.05)


THEMES = {
    "mochi_dark": {
        "display_name": "Mochi Dark",
        "is_light": False,
        "notes": "Default Mochi Viewer skin: warm charcoal surfaces, cream text, and sakura-mochi accents.",
        "bg_deep": hex_to_rgb("#100E12"),
        "input": hex_to_rgb("#141117"),
        "panel": hex_to_rgb("#181519"),
        "raised": hex_to_rgb("#211D23"),
        "bar": hex_to_rgb("#1F1A22"),
        "line": hex_to_rgb("#342E38"),
        "line_strong": hex_to_rgb("#4A4250"),
        "text": hex_to_rgb("#F2ECEE"),
        "text_dim": hex_to_rgb("#C4B9C1"),
        "text_muted": hex_to_rgb("#9E939B"),
        "accent": hex_to_rgb("#E08AA4"),
        "accent_text": hex_to_rgb("#E89CB3"),
        "accent_deep": hex_to_rgb("#7C3651"),
        "accent_hover": hex_to_rgb("#964463"),
        "accent_soft": hex_to_rgb("#2E222A"),
        "on_accent": hex_to_rgb("#FFFFFF"),
        "on_accent_bright": hex_to_rgb("#181519"),
        "good": hex_to_rgb("#7ED49B"),
        "warn": hex_to_rgb("#F2C66D"),
        "bad": hex_to_rgb("#F08080"),
        "friend": hex_to_rgb("#A8C5F0"),
        "object": hex_to_rgb("#EAB574"),
        "btn_off": (hex_to_rgb("#241F27"), hex_to_rgb("#3B3440")),
        "btn_over": (hex_to_rgb("#2E2832"), hex_to_rgb("#524859")),
        "btn_press": (hex_to_rgb("#1A161C"), hex_to_rgb("#E08AA4")),
        "btn_sel": (hex_to_rgb("#34252E"), hex_to_rgb("#E08AA4")),
        "btn_sel_press": (hex_to_rgb("#422B38"), hex_to_rgb("#E08AA4")),
        "btn_dis": (hex_to_rgb("#1D191F"), hex_to_rgb("#2B262F")),
        "login": (hex_to_rgb("#8C3B59"), hex_to_rgb("#A14668"), hex_to_rgb("#702D46")),
        "tab_off": (hex_to_rgb("#1E1A20"), hex_to_rgb("#342E38")),
        "tab_sel": (hex_to_rgb("#2B212A"), hex_to_rgb("#E08AA4")),
        "field_off": (hex_to_rgb("#120F14"), hex_to_rgb("#342E38")),
        "field_act": (hex_to_rgb("#0E0C10"), hex_to_rgb("#E08AA4")),
        "field_dis": (hex_to_rgb("#1A171C"), hex_to_rgb("#2A252E")),
        "scroll_thumb": hex_to_rgb("#453D4B"),
        "tooltip": (hex_to_rgb("#211D23"), hex_to_rgb("#4A4250")),
        "icon_color": hex_to_rgb("#F2ECEE"),
        "icon_disabled": hex_to_rgb("#786E76"),
        "icon_selected": hex_to_rgb("#FFFFFF"),
        "icon_widget_frame": (hex_to_rgb("#0B090D"), 0.9),
        "icon_widget_fill": (hex_to_rgb("#2A242E"), 0.88),
        "icon_widget_fill_press": (hex_to_rgb("#1F1B22"), 0.92),
        "icon_widget_mark": (hex_to_rgb("#F2ECEE"), 1.0),
        "icon_widget_arrow": (hex_to_rgb("#C4B9C1"), 1.0),
        "icon_widget_tile": (hex_to_rgb("#241F27"), 1.0),
        "icon_widget_tile_over": (hex_to_rgb("#332C38"), 1.0),
    },
    "mochi_light": {
        "display_name": "Mochi Light",
        "is_light": True,
        "notes": "Light Mochi Viewer skin: warm rice-paper surfaces, roasted-ink text, and sakura-berry accents.",
        "bg_deep": hex_to_rgb("#EDE5DF"),
        "input": hex_to_rgb("#FFFFFF"),
        "panel": hex_to_rgb("#FAF6F2"),
        "raised": hex_to_rgb("#FFFDFA"),
        "bar": hex_to_rgb("#F1E9E3"),
        "line": hex_to_rgb("#DFD5CE"),
        "line_strong": hex_to_rgb("#C7B9B0"),
        "text": hex_to_rgb("#262024"),
        "text_dim": hex_to_rgb("#574D53"),
        "text_muted": hex_to_rgb("#6E6269"),
        "accent": hex_to_rgb("#B84B6E"),
        "accent_text": hex_to_rgb("#A63D60"),
        "accent_deep": hex_to_rgb("#9E385A"),
        "accent_hover": hex_to_rgb("#B84B6E"),
        "accent_soft": hex_to_rgb("#F2DCE4"),
        "on_accent": hex_to_rgb("#FFFFFF"),
        "on_accent_bright": hex_to_rgb("#FFFFFF"),
        "good": hex_to_rgb("#246B42"),
        "warn": hex_to_rgb("#8A5400"),
        "bad": hex_to_rgb("#B02A2A"),
        "friend": hex_to_rgb("#2E548A"),
        "object": hex_to_rgb("#8F5100"),
        "btn_off": (hex_to_rgb("#FFFDFA"), hex_to_rgb("#D3C7BF")),
        "btn_over": (hex_to_rgb("#F5EDE8"), hex_to_rgb("#BFAEA4")),
        "btn_press": (hex_to_rgb("#EBE0DA"), hex_to_rgb("#B84B6E")),
        "btn_sel": (hex_to_rgb("#F4E1E8"), hex_to_rgb("#B84B6E")),
        "btn_sel_press": (hex_to_rgb("#EBD0DA"), hex_to_rgb("#9E385A")),
        "btn_dis": (hex_to_rgb("#F2ECE7"), hex_to_rgb("#E0D6CF")),
        "login": (hex_to_rgb("#B84B6E"), hex_to_rgb("#C9587C"), hex_to_rgb("#9A3A59")),
        "tab_off": (hex_to_rgb("#EFE7E1"), hex_to_rgb("#D6CAC2")),
        "tab_sel": (hex_to_rgb("#FFFDFA"), hex_to_rgb("#B84B6E")),
        "field_off": (hex_to_rgb("#FFFFFF"), hex_to_rgb("#CFC3BB")),
        "field_act": (hex_to_rgb("#FFFFFF"), hex_to_rgb("#B84B6E")),
        "field_dis": (hex_to_rgb("#F2ECE7"), hex_to_rgb("#E0D6CF")),
        "scroll_thumb": hex_to_rgb("#C6B9B1"),
        "tooltip": (hex_to_rgb("#FFFDFA"), hex_to_rgb("#C7B9B0")),
        "icon_color": hex_to_rgb("#262024"),
        "icon_disabled": hex_to_rgb("#9E9299"),
        "icon_selected": hex_to_rgb("#9E385A"),
        "icon_widget_frame": (hex_to_rgb("#B8AAA1"), 0.95),
        "icon_widget_fill": (hex_to_rgb("#FFFDFA"), 0.96),
        "icon_widget_fill_press": (hex_to_rgb("#EDE5DF"), 0.96),
        "icon_widget_mark": (hex_to_rgb("#262024"), 1.0),
        "icon_widget_arrow": (hex_to_rgb("#574D53"), 1.0),
        "icon_widget_tile": (hex_to_rgb("#EFE7E1"), 1.0),
        "icon_widget_tile_over": (hex_to_rgb("#E4D8D0"), 1.0),
    },
}


def load_rgba(path):
    return Image.open(path).convert("RGBA")


def save_png(img, dst):
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    img.save(dst, optimize=True)


def paint_flat_box(src_img, fill, border, alpha_scale=1.0, preserve_glyph=False, glyph_color=None, glyph_thresh=110):
    """Paint a crisp flat fill + 1px border inside src_img's alpha silhouette."""
    out = src_img.copy()
    p = out.load()
    w, h = out.size
    # Detect opaque bounding box inside alpha mask
    alpha_grid = [[p[x, y][3] for x in range(w)] for y in range(h)]
    for y in range(h):
        for x in range(w):
            r, g, b, a = p[x, y]
            if a == 0:
                continue
            na = clamp8(a * alpha_scale)
            if preserve_glyph and grey_of((r, g, b)) > glyph_thresh:
                t = min(1.0, (grey_of((r, g, b)) - glyph_thresh) / 70.0)
                c = mix(fill, glyph_color, t)
                p[x, y] = c + (na,)
                continue
            is_edge = (
                x == 0 or y == 0 or x == w - 1 or y == h - 1
                or alpha_grid[y][x - 1] < 64
                or alpha_grid[y][x + 1] < 64
                or alpha_grid[y - 1][x] < 64
                or alpha_grid[y + 1][x] < 64
            )
            p[x, y] = (border if is_edge else fill) + (na,)
    return out


def paint_window(src_img, theme, with_title):
    out = paint_flat_box(src_img, theme["panel"], theme["line"])
    if not with_title:
        return out
    p = out.load()
    w, h = out.size
    bar = theme["bar"]
    rule = mix(theme["line"], theme["accent"], 0.22)
    for y in range(1, min(25, h - 1)):
        for x in range(1, w - 1):
            a = p[x, y][3]
            if a:
                p[x, y] = (rule if y == 24 else bar) + (a,)
    return out


def paint_tab_selected(src_img, theme):
    fill, accent = theme["tab_sel"]
    out = paint_flat_box(src_img, fill, theme["line"])
    p = out.load()
    w, h = out.size
    for y in range(0, min(2, h)):
        for x in range(w):
            a = p[x, y][3]
            if a:
                p[x, y] = accent + (a,)
    return out


def paint_solid_tint(src_img, color, alpha_override=None):
    out = src_img.copy()
    p = out.load()
    w, h = out.size
    for y in range(h):
        for x in range(w):
            a = p[x, y][3]
            if a:
                na = clamp8(a * alpha_override) if alpha_override is not None else a
                p[x, y] = color + (na,)
    return out


def recolor_icon_glyph(src_img, theme, accent_mode=False):
    """Recolor blue/grey icon artwork to Mochi text or accent color while preserving shading."""
    out = src_img.copy()
    p = out.load()
    w, h = out.size
    base_col = theme["accent"] if accent_mode else theme["icon_color"]
    for y in range(h):
        for x in range(w):
            r, g, b, a = p[x, y]
            if a == 0:
                continue
            h0, s0, v0 = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
            # Slipstream blue/purple accent pixels -> Mochi accent
            if s0 > 0.20 and (170.0 / 360.0 <= h0 <= 300.0 / 360.0):
                shade = 0.55 + 0.45 * v0
                c = tuple(clamp8(ch * shade) for ch in theme["accent"])
                p[x, y] = c + (a,)
            elif max(r, g, b) - min(r, g, b) <= 14:
                # Monochrome icon stroke -> theme icon color
                if theme["is_light"]:
                    # Map light grey strokes onto dark ink
                    ink_t = min(1.0, max(0.0, (v0 - 0.15) / 0.75))
                    c = mix(theme["line_strong"], base_col, ink_t)
                else:
                    c = tuple(clamp8(ch * (0.35 + 0.65 * v0)) for ch in base_col)
                p[x, y] = c + (a,)
    return out


def paint_checkbox(src_path, theme, checked, disabled=False, pressed=False):
    img = load_rgba(src_path)
    w, h = img.size
    if disabled:
        fill, border = theme["btn_dis"]
        mark = theme["text_muted"]
    elif checked:
        fill = theme["accent_hover"] if pressed else theme["accent"]
        border = theme["accent_deep"] if theme["is_light"] else theme["accent"]
        mark = theme["on_accent_bright"]
    else:
        fill, border = theme["btn_press"] if pressed else theme["field_off"]
        mark = theme["text"]

    off_img = load_rgba(os.path.join(SLIP, "textures/widgets/Checkbox_Off.png")).load()
    out = img.copy()
    p = out.load()
    for y in range(h):
        for x in range(w):
            r, g, b, a = p[x, y]
            if a == 0:
                continue
            v = grey_of((r, g, b))
            ov = grey_of(off_img[x, y])
            is_edge = x <= 1 or y <= 1 or x >= w - 2 or y >= h - 2
            if checked and v < 45 and ov > 10:
                p[x, y] = mark + (a,)
            elif is_edge:
                p[x, y] = border + (a,)
            else:
                p[x, y] = fill + (a,)
    return out


def paint_radio(name, theme):
    off_px = load_rgba(os.path.join(DEFAULT, "textures/widgets/RadioButton_Off.png")).load()
    img = load_rgba(os.path.join(DEFAULT, "textures/widgets", name + ".png"))
    p = img.load()
    w, h = img.size
    is_on = "On" in name
    is_dis = "Disabled" in name
    is_press = "Press" in name
    fill = theme["btn_dis"][0] if is_dis else (theme["btn_press"][0] if is_press else theme["field_off"][0])
    border = theme["line_strong"]
    dot_col = theme["text_muted"] if is_dis else theme["accent"]
    for y in range(h):
        for x in range(w):
            r, g, b, a = p[x, y]
            if a == 0:
                continue
            v = grey_of((r, g, b))
            ov = grey_of(off_px[x, y])
            # Outer rim in default radio PNG is darker than interior
            base = mix(border, fill, min(1.0, v / 90.0))
            if is_on:
                t = max(0.0, (v - ov) / max(1.0, 255.0 - ov))
                if t > 0.08:
                    base = mix(base, dot_col, min(1.0, t * 1.35))
            p[x, y] = base + (a,)
    return img


def paint_slider_thumb(src_img, theme, disabled=False, pressed=False):
    col = theme["line_strong"] if disabled else (theme["accent_hover"] if pressed else theme["accent"])
    ring = theme["line"] if disabled else (theme["panel"] if not theme["is_light"] else theme["accent_deep"])
    return paint_flat_box(src_img, col, ring)


def generate_textures(skin_id, theme):
    src_root = os.path.join(SLIP, "textures")
    dst_root = os.path.join(SKINS, skin_id, "textures")
    count = 0

    for dp, _, files in os.walk(src_root):
        for name in sorted(files):
            if not name.endswith(".png"):
                continue
            src = os.path.join(dp, name)
            rel = os.path.relpath(src, src_root).replace("\\", "/")
            dst = os.path.join(dst_root, rel)
            img = load_rgba(src)

            if rel == "windows/Window_Foreground.png":
                out = paint_window(img, theme, True)
            elif rel in ("windows/Window_Background.png", "windows/Window_NoTitle_Foreground.png", "windows/Window_NoTitle_Background.png"):
                out = paint_window(img, theme, False)
            elif rel == "windows/Volume_Background.png":
                out = paint_flat_box(img, theme["panel"], theme["line"])
            elif rel == "windows/Toast_Over.png":
                out = paint_flat_box(img, theme["raised"], theme["accent"])
            elif rel == "windows/Wearables_Divider.png":
                out = paint_solid_tint(img, theme["line"])
            elif rel == "windows/startup_logo.png":
                out = img
            elif rel.startswith("containers/TabTop_") and rel.endswith("_Selected.png"):
                out = paint_tab_selected(img, theme)
            elif rel.startswith("containers/TabTop_") and rel.endswith("_Off.png"):
                out = paint_flat_box(img, *theme["tab_off"])
            elif rel == "containers/Accordion_Off.png":
                out = paint_flat_box(img, theme["raised"], theme["line"])
            elif rel == "containers/Accordion_Selected.png":
                out = paint_flat_box(img, theme["accent_soft"], theme["accent"])
            elif rel.startswith("containers/Toolbar_"):
                if rel.endswith("_Flash.png"):
                    out = paint_solid_tint(img, theme["accent"], 0.65)
                elif rel.endswith("_Selected.png"):
                    out = paint_solid_tint(img, theme["accent"], 0.35 if theme["is_light"] else 0.45)
                elif rel.endswith("_Over.png"):
                    col = theme["text"] if theme["is_light"] else hex_to_rgb("#FFFFFF")
                    out = paint_solid_tint(img, col, 0.14)
                else:
                    col = theme["bar"] if theme["is_light"] else theme["raised"]
                    out = paint_solid_tint(img, col, 0.85)
            elif rel == "navbar/NavBar_BG.png":
                out = paint_flat_box(img, theme["bar"], theme["line"])
            elif rel in ("widgets/PushButton_Off.png", "widgets/SegmentedBtn_Left_Off.png", "widgets/SegmentedBtn_Right_Off.png"):
                out = paint_flat_box(img, *theme["btn_off"])
            elif rel in ("widgets/PushButton_Over.png", "widgets/SegmentedBtn_Left_Over.png"):
                out = paint_flat_box(img, *theme["btn_over"])
            elif rel in ("widgets/PushButton_Press.png", "widgets/SegmentedBtn_Right_Press.png"):
                out = paint_flat_box(img, *theme["btn_press"])
            elif rel in ("widgets/PushButton_Selected.png", "widgets/PushButton_On.png", "widgets/SegmentedBtn_Left_Selected_Over.png"):
                out = paint_flat_box(img, *theme["btn_sel"])
            elif rel == "widgets/PushButton_Selected_Press.png":
                out = paint_flat_box(img, *theme["btn_sel_press"])
            elif rel == "widgets/PushButton_Disabled.png":
                out = paint_flat_box(img, *theme["btn_dis"])
            elif rel in ("widgets/PushButton_Default_Off.png", "widgets/PushButton_Default_Press.png"):
                # Neutral white base tinted at runtime by ButtonDefaultImageColor
                lvl = 255 if rel.endswith("_Off.png") else 215
                out = paint_flat_box(img, (lvl, lvl, lvl), (max(0, lvl - 24),) * 3)
            elif rel == "widgets/PushButton_Login.png":
                out = paint_solid_tint(img, theme["login"][0])
            elif rel == "widgets/PushButton_Login_Over.png":
                out = paint_solid_tint(img, theme["login"][1])
            elif rel == "widgets/PushButton_Login_Pressed.png":
                out = paint_solid_tint(img, theme["login"][2])
            elif rel in ("widgets/DropDown_Off.png", "widgets/ComboButton_Off.png", "widgets/ComboButton_UpOff.png"):
                out = paint_flat_box(img, *theme["btn_off"], preserve_glyph=True, glyph_color=theme["text"], glyph_thresh=90)
            elif rel in ("widgets/DropDown_On.png", "widgets/ComboButton_Selected.png", "widgets/ComboButton_UpSelected.png"):
                out = paint_flat_box(img, *theme["btn_sel"], preserve_glyph=True, glyph_color=theme["text"], glyph_thresh=90)
            elif rel == "widgets/DropDown_Press.png":
                out = paint_flat_box(img, *theme["btn_press"], preserve_glyph=True, glyph_color=theme["text"], glyph_thresh=90)
            elif rel in ("widgets/DropDown_Disabled.png", "widgets/ComboButton_Disabled.png"):
                out = paint_flat_box(img, *theme["btn_dis"], preserve_glyph=True, glyph_color=theme["text_muted"], glyph_thresh=90)
            elif rel == "widgets/MarketplaceBtn_Off.png":
                out = paint_flat_box(img, *theme["btn_off"], preserve_glyph=True, glyph_color=theme["text"], glyph_thresh=90)
            elif rel == "widgets/MarketplaceBtn_Selected.png":
                out = paint_flat_box(img, *theme["btn_sel"], preserve_glyph=True, glyph_color=theme["accent"], glyph_thresh=90)
            elif rel in ("widgets/TextField_Off.png", "widgets/TextField_Search_Off.png"):
                out = paint_flat_box(img, *theme["field_off"], preserve_glyph=True, glyph_color=theme["text_muted"], glyph_thresh=110)
            elif rel in ("widgets/TextField_Active.png", "widgets/TextField_Search_Active.png", "widgets/TextField_Search_Highlight.png"):
                out = paint_flat_box(img, *theme["field_act"], preserve_glyph=True, glyph_color=theme["accent"], glyph_thresh=110)
            elif rel in ("widgets/TextField_Disabled.png", "widgets/TextField_Search_Disabled.png"):
                out = paint_flat_box(img, *theme["field_dis"], preserve_glyph=True, glyph_color=theme["text_muted"], glyph_thresh=110)
            elif rel == "widgets/Tooltip.png":
                out = paint_flat_box(img, *theme["tooltip"])
            elif rel == "widgets/bevel_background.png":
                out = paint_flat_box(img, theme["bg_deep"], theme["line"])
            elif rel == "widgets/ListItem_Over.png":
                out = paint_solid_tint(img, theme["accent"], 0.65 if theme["is_light"] else 1.0)
            elif rel == "widgets/ListItem_Select.png":
                out = paint_solid_tint(img, theme["accent"], 0.55 if theme["is_light"] else 0.9)
            elif rel in ("widgets/ScrollThumb_Horiz.png", "widgets/ScrollThumb_Vert.png"):
                out = paint_solid_tint(img, theme["scroll_thumb"])
            elif rel == "widgets/ProgressBar.png":
                out = paint_flat_box(img, theme["bg_deep"], theme["line"])
            elif rel == "widgets/ProgressBarSolid.png":
                out = paint_solid_tint(img, theme["accent"])
            elif rel == "widgets/Badge_Background.png":
                out = paint_solid_tint(img, theme["accent_deep"])
            elif rel == "widgets/Badge_Border.png":
                out = paint_solid_tint(img, theme["accent"])
            elif rel.startswith("widgets/Checkbox_"):
                out = paint_checkbox(
                    src,
                    theme,
                    checked="_On" in rel,
                    disabled="Disabled" in rel,
                    pressed="Press" in rel,
                )
            elif rel.startswith("widgets/RadioButton_"):
                out = paint_radio(os.path.splitext(name)[0], theme)
            elif rel == "widgets/SliderThumb_Off.png":
                out = paint_slider_thumb(img, theme)
            elif rel == "widgets/SliderThumb_Press.png":
                out = paint_slider_thumb(img, theme, pressed=True)
            elif rel == "widgets/SliderThumb_Disabled.png":
                out = paint_slider_thumb(img, theme, disabled=True)
            elif rel.startswith("icons/Parcel_"):
                out = img
            else:
                accent_hint = any(k in rel for k in ("_On.png", "_Selected.png", "_Active.png", "_In.png", "VoicePTT_", "Info_Over"))
                out = recolor_icon_glyph(img, theme, accent_mode=accent_hint)

            save_png(out, dst)
            count += 1
    return count


def generate_textures_xml(skin_id, theme):
    """Copy Slipstream 9-slice scale metadata and add vector_color overrides for Mochi palettes."""
    slip_xml = os.path.join(SLIP, "textures", "textures.xml")
    dst_xml = os.path.join(SKINS, skin_id, "textures", "textures.xml")
    with open(slip_xml, "r", encoding="utf-8") as fp:
        content = fp.read()

    # Override hardcoded vector_color entries from default/textures/textures.xml
    overrides = [
        '  <texture name="Cam_Rotate_Center" vector_color="IconAccentColor" />',
        '  <texture name="Cam_Preset_Back_On" vector_color="IconAccentColor" />',
        '  <texture name="Cam_Preset_Front_On" vector_color="IconAccentColor" />',
        '  <texture name="Cam_Preset_Side_On" vector_color="IconAccentColor" />',
        '  <texture name="Cam_Ortho_On" vector_color="IconAccentColor" />',
    ]

    if theme["is_light"]:
        # Re-tint neutral light-grey hardcoded hex icons from default/textures/textures.xml so
        # they stay legible on warm rice-paper surfaces.
        def_tree = ET.parse(os.path.join(DEFAULT, "textures", "textures.xml"))
        already = {"Cam_Rotate_Center", "Cam_Preset_Back_On", "Cam_Preset_Front_On", "Cam_Preset_Side_On", "Cam_Ortho_On"}
        for el in def_tree.getroot().findall("texture"):
            tname = el.get("name")
            if not tname or tname in already:
                continue
            attrs = []
            for a_name in ("vector_color", "vector_color2", "vector_color3"):
                val = el.get(a_name)
                if not val or not val.startswith("#") or len(val) not in (7, 9):
                    continue
                rgb = hex_to_rgb(val[:7])
                h0, s0, v0 = colorsys.rgb_to_hsv(rgb[0] / 255.0, rgb[1] / 255.0, rgb[2] / 255.0)
                alpha_hex = val[7:9] if len(val) == 9 else ""
                if s0 < 0.22 and v0 > 0.55:
                    target = f"IconColor@{alpha_hex}" if alpha_hex else "IconColor"
                    attrs.append(f'{a_name}="{target}"')
            if attrs:
                overrides.append(f'  <texture name="{tname}" ' + " ".join(attrs) + " />")

    block = "\n  <!-- Mochi theme vector icon overrides -->\n" + "\n".join(overrides) + "\n</textures>\n"
    idx = content.rfind("</textures>")
    if idx != -1:
        content = content[:idx] + block
    os.makedirs(os.path.dirname(dst_xml), exist_ok=True)
    with open(dst_xml, "w", encoding="utf-8", newline="\n") as fp:
        fp.write(content)


def build_colors_xml(skin_id, theme):
    """Build complete colors.xml for Mochi Dark or Mochi Light from Slipstream's structure."""
    slip_colors = os.path.join(SLIP, "colors.xml")
    with open(slip_colors, "r", encoding="utf-8") as fp:
        text = fp.read()

    is_light = theme["is_light"]
    # Strip the top Slipstream palette block and replace with Mochi palette + role mappings
    end_marker = "<!-- ======================= end of palette ======================= -->"
    body = text.split(end_marker, 1)[1]

    # Map Slipstream palette symbol names inside body to Mochi equivalents
    replacements = [
        ("SlipstreamBgDeep_60", "MochiBgDeep_60"),
        ("SlipstreamPanel_33", "MochiPanel_33"),
        ("SlipstreamPanel_66", "MochiPanel_66"),
        ("SlipstreamBlue_13", "MochiAccent_13"),
        ("SlipstreamBlue_35", "MochiAccent_35"),
        ("SlipstreamPurple_13", "MochiAccent_13"),
        ("SlipstreamPurple_15", "MochiAccent_15"),
        ("SlipstreamPurple_35", "MochiAccent_35"),
        ("SlipstreamPurple_50", "MochiAccent_50"),
        ("SlipstreamBgDeep", "MochiBgDeep"),
        ("SlipstreamInput", "MochiInput"),
        ("SlipstreamPanel", "MochiPanel"),
        ("SlipstreamRaised", "MochiRaised"),
        ("SlipstreamLine", "MochiLine"),
        ("SlipstreamTextDim", "MochiTextDim"),
        ("SlipstreamTextMuted", "MochiTextMuted"),
        ("SlipstreamText", "MochiText"),
        ("SlipstreamBar", "MochiBar"),
        ("SlipstreamBlueDeep", "MochiAccentDeep"),
        ("SlipstreamBlue", "MochiAccent"),
        ("SlipstreamPurpleDeep", "MochiAccentDeep"),
        ("SlipstreamPurple", "MochiAccent"),
    ]
    for old, new in replacements:
        body = body.replace(old, new)

    # Fix light-skin specific contrast entries where dark skin used White / hard dark values
    if is_light:
        light_overrides = [
            ('name="AgentChatColor"\n     value="0.8705882352941176 0.8705882352941176 0.8705882352941176 1"',
             'name="AgentChatColor"\n     reference="MochiText"'),
            ('name="UserChatColor"\n     value="0.601563 0.601563 0.601563 1"',
             'name="UserChatColor"\n     reference="MochiTextDim"'),
            ('name="FriendChatColor"\n     reference="White"',
             'name="FriendChatColor"\n     reference="MochiFriend"'),
            ('name="ChatHistoryTextColor"\n     reference="AlchemyWhite"',
             'name="ChatHistoryTextColor"\n     reference="MochiText"'),
            ('name="NotifyTextColor"\n     reference="AlchemyWhite"',
             'name="NotifyTextColor"\n     reference="MochiText"'),
            ('name="NotifyCautionWarnColor"\n     reference="AlchemyWhite"',
             'name="NotifyCautionWarnColor"\n     reference="MochiWarn"'),
            ('name="AlertCautionTextColor"\n     reference="LtYellow"',
             'name="AlertCautionTextColor"\n     reference="MochiWarn"'),
            ('name="llOwnerSayChatColor"\n     value="0.957 0.745 0.286 1"',
             'name="llOwnerSayChatColor"\n     reference="MochiObject"'),
            ('name="DirectChatColor"\n     reference="LtOrange"',
             'name="DirectChatColor"\n     reference="MochiObject"'),
            ('name="ObjectChatColor"\n     reference="AlSuccessGreen"',
             'name="ObjectChatColor"\n     reference="MochiGood"'),
            ('name="LabelDisabledColor"\n     reference="White_25"',
             'name="LabelDisabledColor"\n     reference="MochiTextMuted"'),
            ('name="LabelSelectedDisabledColor"\n     reference="White_25"',
             'name="LabelSelectedDisabledColor"\n     reference="MochiTextMuted"'),
            ('name="ButtonLabelDisabledColor"\n     reference="LtGray"',
             'name="ButtonLabelDisabledColor"\n     reference="MochiTextMuted"'),
            ('name="ButtonLabelSelectedDisabledColor"\n     reference="White_25"',
             'name="ButtonLabelSelectedDisabledColor"\n     reference="MochiTextMuted"'),
            ('name="ScrollDisabledColor"\n     reference="White_25"',
             'name="ScrollDisabledColor"\n     reference="MochiTextMuted"'),
            ('name="ScrollBgWriteableColor"\n     reference="White_05"',
             'name="ScrollBgWriteableColor"\n     reference="MochiInput"'),
            ('name="MenuItemDisabledColor"\n\t reference="LtGray_50"',
             'name="MenuItemDisabledColor"\n\t reference="MochiTextMuted"'),
            ('name="TextCursorColor"\n     reference="White"',
             'name="TextCursorColor"\n     reference="MochiText"'),
            ('name="FloaterButtonImageColor"\n     reference="LtGray"',
             'name="FloaterButtonImageColor"\n     reference="MochiTextDim"'),
            ('name="ButtonImageColor"\n     reference="White"',
             'name="ButtonImageColor"\n     reference="White"'),
            ('name="IconEnabledColor"\n     reference="White"',
             'name="IconEnabledColor"\n     reference="MochiText"'),
            ('name="IconDisabledColor"\n\t reference="White_25"',
             'name="IconDisabledColor"\n\t reference="MochiTextMuted"'),
            ('name="SelectedOutfitTextColor"\n     reference="White"',
             'name="SelectedOutfitTextColor"\n     reference="MochiAccentText"'),
            ('name="GroupVisibleInProfile"\n        reference="White"',
             'name="GroupVisibleInProfile"\n        reference="MochiText"'),
            ('name="MeshImportTableNormalColor"\n      value="1 1 1 1"',
             'name="MeshImportTableNormalColor"\n      reference="MochiText"'),
            ('name="FilterBackgroundColor"\n     value="0.01 0.01 0.01 0.7"',
             'name="FilterBackgroundColor"\n     value="0.95 0.92 0.89 0.92"'),
            ('name="PieMenuBgColor"\n     value="0.24 0.24 0.24 0.59"',
             'name="PieMenuBgColor"\n     value="0.98 0.965 0.95 0.92"'),
            ('name="PieMenuBgColorOverride"\n     value="0.24 0.24 0.24 1.0"',
             'name="PieMenuBgColorOverride"\n     value="0.98 0.965 0.95 1.0"'),
            ('name="PieMenuLineColor"\n     value="0 0 0 0.5"',
             'name="PieMenuLineColor"\n     value="0.78 0.72 0.69 0.8"'),
            ('name="PieMenuSelectedColor"\n     value="0.72 0.72 0.74 0.3"',
             'name="PieMenuSelectedColor"\n     value="0.722 0.294 0.431 0.22"'),
            ('name="ColumnHeaderFlatSeparatorColor"\n     reference="White_10"',
             'name="ColumnHeaderFlatSeparatorColor"\n     reference="MochiLine"'),
            ('name="InventoryMouseOverColor"\n     reference="White_25"',
             'name="InventoryMouseOverColor"\n     reference="MochiAccent_13"'),
            ('name="ScrollbarThumbColor"\n     reference="White"',
             'name="ScrollbarThumbColor"\n     reference="MochiLineStrong"'),
            ('name="ScrollbarTrackColor"\n     reference="Black"',
             'name="ScrollbarTrackColor"\n     reference="MochiBgDeep"'),
            ('name="SliderThumbCenterColor"\n     reference="White"',
             'name="SliderThumbCenterColor"\n     reference="MochiAccent"'),
            ('name="SliderThumbOutlineColor"\n     reference="White"',
             'name="SliderThumbOutlineColor"\n     reference="MochiAccentDeep"'),
            ('name="SliderDisabledThumbColor"\n     reference="White_25"',
             'name="SliderDisabledThumbColor"\n     reference="MochiLineStrong"'),
            ('name="MultiSliderThumbCenterColor"\n     reference="AlchemyWhite"',
             'name="MultiSliderThumbCenterColor"\n     reference="MochiAccent"'),
            ('name="ToolTipBgColor"\n     value="0.937 0.89 0.655 1"',
             'name="ToolTipBgColor"\n     reference="MochiRaised"'),
            ('name="ToolTipBorderColor"\n     value="0.812 0.753 0.451 1"',
             'name="ToolTipBorderColor"\n     reference="MochiLineStrong"'),
            ('name="ResizebarBorderDark"\n    value="0.102 0.1373 0.1961 1"',
             'name="ResizebarBorderDark"\n    reference="MochiLineStrong"'),
            ('name="ResizebarBody"\n    value="0.1412 0.1922 0.2745 1"',
             'name="ResizebarBody"\n    reference="MochiBgDeep"'),
            ('name="NameTagFriend"\n     value="0.6314 0.7529 0.9255 1"',
             'name="NameTagFriend"\n     value="0.6588 0.7725 0.9412 1"'),
            ('name="StatBarBackgroundColor"\n   value="0.2975 0.4269 0.5783 1"',
             'name="StatBarBackgroundColor"\n   reference="MochiAccent"'),
            ('name="StatBarBackgroundColor_25"\n   value="0.2975 0.4269 0.5783 0.25"',
             'name="StatBarBackgroundColor_25"\n   reference="MochiAccent_35"'),
            ('name="ToolbarDropZoneColor"\n      value=".48 .69 1 .5"',
             'name="ToolbarDropZoneColor"\n      reference="MochiAccent_50"'),
            ('name="PanelNotificationListItem"\n      value="0.3 0.3 0.3 .3"',
             'name="PanelNotificationListItem"\n      value="0.87 0.83 0.80 0.45"'),
            ('name="FloaterFocusBorderColor"\n     reference="Black_50"',
             'name="FloaterFocusBorderColor"\n     reference="MochiLineStrong"'),
            ('name="FloaterUnfocusBorderColor"\n     reference="Black_50"',
             'name="FloaterUnfocusBorderColor"\n     reference="MochiLine"'),
            ('name="DefaultShadowDark"\n     reference="Black_50"',
             'name="DefaultShadowDark"\n     value="0.15 0.12 0.14 0.18"'),
            ('name="DefaultShadowLight"\n     reference="Black_50"',
             'name="DefaultShadowLight"\n     value="0.15 0.12 0.14 0.12"'),
            ('name="LoginProgressBoxCenterColor"\n     value="0 0 0 0.78"',
             'name="LoginProgressBoxCenterColor"\n     value="0.98 0.965 0.95 0.94"'),
            ('name="LoginProgressBoxShadowColor"\n     value="0 0 0 0.78"',
             'name="LoginProgressBoxShadowColor"\n     value="0.15 0.12 0.14 0.22"'),
            ('name="MenuNonProductionBgColor"\n     reference="Black"',
             'name="MenuNonProductionBgColor"\n     reference="MochiBar"'),
        ]
        for old, new in light_overrides:
            body = body.replace(old, new)
    else:
        dark_overrides = [
            ('name="ToolTipBgColor"\n     value="0.937 0.89 0.655 1"',
             'name="ToolTipBgColor"\n     reference="MochiRaised"'),
            ('name="ToolTipBorderColor"\n     value="0.812 0.753 0.451 1"',
             'name="ToolTipBorderColor"\n     reference="MochiLineStrong"'),
            ('name="PieMenuBgColor"\n     value="0.24 0.24 0.24 0.59"',
             'name="PieMenuBgColor"\n     value="0.0941 0.0824 0.0980 0.88"'),
            ('name="PieMenuBgColorOverride"\n     value="0.24 0.24 0.24 1.0"',
             'name="PieMenuBgColorOverride"\n     value="0.0941 0.0824 0.0980 1.0"'),
            ('name="PieMenuSelectedColor"\n     value="0.72 0.72 0.74 0.3"',
             'name="PieMenuSelectedColor"\n     value="0.8784 0.5412 0.6431 0.28"'),
            ('name="ResizebarBorderDark"\n    value="0.102 0.1373 0.1961 1"',
             'name="ResizebarBorderDark"\n    reference="MochiBgDeep"'),
            ('name="ResizebarBody"\n    value="0.1412 0.1922 0.2745 1"',
             'name="ResizebarBody"\n    reference="MochiRaised"'),
            ('name="StatBarBackgroundColor"\n   value="0.2975 0.4269 0.5783 1"',
             'name="StatBarBackgroundColor"\n   reference="MochiAccentDeep"'),
            ('name="StatBarBackgroundColor_25"\n   value="0.2975 0.4269 0.5783 0.25"',
             'name="StatBarBackgroundColor_25"\n   reference="MochiAccent_35"'),
            ('name="ToolbarDropZoneColor"\n      value=".48 .69 1 .5"',
             'name="ToolbarDropZoneColor"\n      reference="MochiAccent_50"'),
            ('name="NameTagFriend"\n     value="0.6314 0.7529 0.9255 1"',
             'name="NameTagFriend"\n     value="0.6588 0.7725 0.9412 1"'),
        ]
        for old, new in dark_overrides:
            body = body.replace(old, new)

    # Inject FPSFrameGenTextColor + Phosphor IconColor / IconWidget* overrides right before </colors>
    icon_additions = f"""    <!-- Mochi vector icon and frame-gen colors -->
    <color
     name="IconColor"
     value="{rgb_to_f4(theme['icon_color'])}" />
    <color
     name="IconColorDisabled"
     value="{rgb_to_f4(theme['icon_disabled'])}" />
    <color
     name="IconColorSelected"
     value="{rgb_to_f4(theme['icon_selected'])}" />
    <color
     name="IconAccentColor"
     reference="MochiAccent" />
    <color
     name="IconWarningColor"
     reference="MochiWarn" />
    <color
     name="IconErrorColor"
     reference="MochiBad" />
    <color
     name="IconSuccessColor"
     reference="MochiGood" />
    <color
     name="IconWidgetFrame"
     value="{rgb_to_f4(*theme['icon_widget_frame'])}" />
    <color
     name="IconWidgetFrameDisabled"
     value="{rgb_to_f4(theme['icon_widget_frame'][0], 0.35)}" />
    <color
     name="IconWidgetFill"
     value="{rgb_to_f4(*theme['icon_widget_fill'])}" />
    <color
     name="IconWidgetFillPress"
     value="{rgb_to_f4(*theme['icon_widget_fill_press'])}" />
    <color
     name="IconWidgetFillDisabled"
     value="{rgb_to_f4(theme['icon_widget_fill'][0], 0.45)}" />
    <color
     name="IconWidgetMark"
     value="{rgb_to_f4(*theme['icon_widget_mark'])}" />
    <color
     name="IconWidgetMarkDisabled"
     value="{rgb_to_f4(theme['text_muted'], 0.55)}" />
    <color
     name="IconWidgetArrow"
     value="{rgb_to_f4(*theme['icon_widget_arrow'])}" />
    <color
     name="IconWidgetTile"
     value="{rgb_to_f4(*theme['icon_widget_tile'])}" />
    <color
     name="IconWidgetTileOver"
     value="{rgb_to_f4(*theme['icon_widget_tile_over'])}" />
    <color
     name="FPSFrameGenTextColor"
     reference="MochiGood" />
</colors>
"""
    body = body.replace("</colors>", icon_additions)

    header = f"""<?xml version="1.0" encoding="utf-8" standalone="yes" ?>
<colors>
    <!-- ================================================================
         {theme['display_name']} Classic UI palette (synced with Modern UI tokens).
         Textures generated by scripts/content_tools/mochi_skin_textures.py.
         ================================================================ -->
    <color
     name="MochiBgDeep"
     value="{rgb_to_f4(theme['bg_deep'])}" />
    <color
     name="MochiInput"
     value="{rgb_to_f4(theme['input'])}" />
    <color
     name="MochiPanel"
     value="{rgb_to_f4(theme['panel'])}" />
    <color
     name="MochiRaised"
     value="{rgb_to_f4(theme['raised'])}" />
    <color
     name="MochiBar"
     value="{rgb_to_f4(theme['bar'])}" />
    <color
     name="MochiLine"
     value="{rgb_to_f4(theme['line'])}" />
    <color
     name="MochiLineStrong"
     value="{rgb_to_f4(theme['line_strong'])}" />
    <color
     name="MochiText"
     value="{rgb_to_f4(theme['text'])}" />
    <color
     name="MochiTextDim"
     value="{rgb_to_f4(theme['text_dim'])}" />
    <color
     name="MochiTextMuted"
     value="{rgb_to_f4(theme['text_muted'])}" />
    <color
     name="MochiAccent"
     value="{rgb_to_f4(theme['accent'])}" />
    <color
     name="MochiAccentText"
     value="{rgb_to_f4(theme['accent_text'])}" />
    <color
     name="MochiAccentDeep"
     value="{rgb_to_f4(theme['accent_deep'])}" />
    <color
     name="MochiAccentSoft"
     value="{rgb_to_f4(theme['accent_soft'])}" />
    <color
     name="MochiGood"
     value="{rgb_to_f4(theme['good'])}" />
    <color
     name="MochiWarn"
     value="{rgb_to_f4(theme['warn'])}" />
    <color
     name="MochiBad"
     value="{rgb_to_f4(theme['bad'])}" />
    <color
     name="MochiFriend"
     value="{rgb_to_f4(theme['friend'])}" />
    <color
     name="MochiObject"
     value="{rgb_to_f4(theme['object'])}" />
    <color
     name="MochiBgDeep_60"
     value="{rgb_to_f4(theme['bg_deep'], 0.6)}" />
    <color
     name="MochiPanel_33"
     value="{rgb_to_f4(theme['panel'], 0.33)}" />
    <color
     name="MochiPanel_66"
     value="{rgb_to_f4(theme['panel'], 0.85 if is_light else 0.78)}" />
    <color
     name="MochiAccent_13"
     value="{rgb_to_f4(theme['accent'], 0.13)}" />
    <color
     name="MochiAccent_15"
     value="{rgb_to_f4(theme['accent'], 0.15)}" />
    <color
     name="MochiAccent_35"
     value="{rgb_to_f4(theme['accent'], 0.28 if is_light else 0.35)}" />
    <color
     name="MochiAccent_50"
     value="{rgb_to_f4(theme['accent'], 0.45 if is_light else 0.5)}" />
    {end_marker}"""

    dst = os.path.join(SKINS, skin_id, "colors.xml")
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    with open(dst, "w", encoding="utf-8", newline="\n") as fp:
        fp.write(header + body)


def copy_xui_and_meta(skin_id, theme):
    skin_dir = os.path.join(SKINS, skin_id)
    os.makedirs(skin_dir, exist_ok=True)

    # manifest.json
    manifest = {
        "name": theme["display_name"],
        "author": "ReiWorks",
        "url": "https://github.com/MikanRascal/MochiViewer",
        "notes": theme["notes"],
    }
    with open(os.path.join(skin_dir, "manifest.json"), "w", encoding="utf-8", newline="\n") as fp:
        json.dump(manifest, fp, indent=2)
        fp.write("\n")

    # skin_settings.xml
    shutil.copy2(os.path.join(SLIP, "skin_settings.xml"), os.path.join(skin_dir, "skin_settings.xml"))

    # XUI overrides
    xui_src = os.path.join(SLIP, "xui", "en")
    xui_dst = os.path.join(skin_dir, "xui", "en")
    for dp, _, files in os.walk(xui_src):
        for name in files:
            src_f = os.path.join(dp, name)
            rel = os.path.relpath(src_f, xui_src)
            dst_f = os.path.join(xui_dst, rel)
            os.makedirs(os.path.dirname(dst_f), exist_ok=True)
            with open(src_f, "r", encoding="utf-8") as fp:
                txt = fp.read()
            txt = txt.replace("SlipstreamBlueDeep", "MochiAccentDeep")
            txt = txt.replace("Slipstream:", f"{theme['display_name']}:")
            txt = txt.replace("blue->purple gradient", "accent fill")
            txt = txt.replace("deep blue, since selected text\n     is drawn White and EmphasisColor is light purple in this skin.",
                              "deep sakura-berry so selected white text keeps high contrast.")
            with open(dst_f, "w", encoding="utf-8", newline="\n") as fp:
                fp.write(txt)


def audit_contrast(skin_id, theme):
    checks = [
        ("text on panel", theme["text"], theme["panel"], 7.0),
        ("text_dim on panel", theme["text_dim"], theme["panel"], 4.5),
        ("text_muted on panel", theme["text_muted"], theme["panel"], 4.5),
        ("accent_text on panel", theme["accent_text"], theme["panel"], 4.5),
        ("on_accent on accent_deep", theme["on_accent"], theme["accent_deep"], 4.5),
        ("text on raised", theme["text"], theme["raised"], 7.0),
        ("text on bar", theme["text"], theme["bar"], 7.0),
        ("text on input", theme["text"], theme["input"], 7.0),
        ("on_accent on login", theme["on_accent"], theme["login"][0], 4.5),
    ]
    failed = []
    for label, fg, bg, req in checks:
        cr = contrast_ratio(fg, bg)
        if cr < req:
            failed.append(f"{skin_id}: {label} = {cr:.2f}:1 (< {req}:1)")
    if failed:
        raise SystemExit("Contrast check failed:\n  " + "\n  ".join(failed))


def main():
    for skin_id, theme in THEMES.items():
        audit_contrast(skin_id, theme)
        n = generate_textures(skin_id, theme)
        generate_textures_xml(skin_id, theme)
        build_colors_xml(skin_id, theme)
        copy_xui_and_meta(skin_id, theme)
        print(f"Generated {skin_id}: {n} textures + colors.xml + textures.xml + xui + manifest.json")


if __name__ == "__main__":
    main()
