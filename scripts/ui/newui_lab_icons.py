#!/usr/bin/env python3
"""Skin images for slrmluilab's stand-in of the viewer's llimage() decorator (#703).

The lab has no LLUIImage list, so the new interface's documents (ssnewuidocs.h) draw their
icons from PNGs this script writes, named after the textures.xml entries:
  <out>/<name>.png        white through the image's alpha (llimage's "solid" mode: the
                          element's image-color tints it, as in the viewer)
  <out>/<name>.color.png  the image as the viewer draws it in "scale" mode (the skin bitmap)
Vector entries (vector_file, the Phosphor icons) are rasterised with rsvg-convert.

Usage: newui_lab_icons.py <out dir> [name ...]   (no names: every texture the lab's scenes use)
"""
import os
import re
import shutil
import subprocess
import sys

from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TEXTURES = os.path.join(ROOT, "indra/newview/skins/default/textures")

# What indra/rmluilab/rmluilab.cpp's --newui scenes draw: the default toolbars' commands
# (app_settings/toolbars.xml) and a few inventory types.
DEFAULT = [
    "Command_AboutLand_Icon", "Command_Chat_Icon", "Command_Speak_Icon", "Command_People_Icon", "Command_Profile_Icon", "Command_Map_Icon",
    "Command_Move_Icon", "Command_View_Icon", "Command_Snapshot_Icon", "Command_HowTo_Icon", "Command_Avatar_Icon",
    "Command_Appearance_Icon", "Command_Inventory_Icon", "Command_Search_Icon", "Command_Places_Icon",
    "Command_Destinations_Icon", "Command_MiniMap_Icon", "Command_Environments_Icon", "Command_Stats_Icon",
    "Command_Performance_Icon", "Command_QuickPrefs_Icon", "Command_Photo_Studio_Icon", "Command_Build_Icon",
    "Command_Preferences_Icon", "Inv_FolderClosed", "Inv_FolderOpen", "Inv_Clothing", "Inv_Object", "Inv_Notecard",
    "Inv_Texture", "Inv_Landmark",
    # the status bar (ssnewuistatusdocs.h)
    "Parcel_VoiceNo_Dark", "Parcel_FlyNo_Dark", "Parcel_PushNo_Dark", "Parcel_BuildNo_Dark", "Parcel_ScriptsNo_Dark",
    "Parcel_SeeAVsOff_Light", "Parcel_Health_Dark", "Presets_Icon", "Cam_FreeCam_Off", "Inv_Gesture", "Play_Off", "Pause_Off",
    "Audio_Off", "AudioMute_Off", "Icon_File_Upload", "Home_Off", "Favorite_Star_Off",
    "Command_Voice_Icon", "Parcel_Voice_Dark", "Nearby_chat_icon", "Parcel_Build_Dark", "Parcel_ForSale_Light", "TabIcon_People_Off",
    "Permission_Visible_Online", "Permission_Visible_Map", "Permission_Edit_Objects_Mine",
    "NewUI_Typing_Icon", "NewUI_Sitting_Icon", "NewUI_Payment_Icon", "NewUI_StandUp_Icon",
    "NewUI_NoFly_Icon", "NewUI_NoPush_Icon", "NewUI_NoBuild_Icon", "NewUI_NoScripts_Icon",
]


def entries():
    text = open(os.path.join(TEXTURES, "textures.xml"), encoding="utf-8").read()
    out = {}
    for m in re.finditer(r"<texture\s+([^>]*?)/?>", text, flags=re.S):
        attrs = dict(re.findall(r'(\w+)="([^"]*)"', m.group(1)))
        if "name" in attrs:
            out[attrs["name"]] = attrs
    return out


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    out = sys.argv[1]
    table = entries()
    # the board icon set (scripts/ui/newui_board_icons.py) is always there
    names = sys.argv[2:] or DEFAULT + sorted(n for n in table if re.fullmatch(r"NewUI_[A-Za-z0-9]+_Icon", n) and n not in DEFAULT)
    os.makedirs(out, exist_ok=True)
    missing = []
    for name in names:
        e = table.get(name)
        if not e:
            missing.append(name)
            continue
        bitmap = os.path.join(TEXTURES, e.get("file_name", ""))
        if e.get("file_name") and os.path.isfile(bitmap):
            shutil.copyfile(bitmap, os.path.join(out, name + ".color.png"))
        source = None
        if e.get("vector_file"):
            raster = os.path.join(out, name + ".vector.png")
            subprocess.run(["rsvg-convert", "-w", "96", "-h", "96", "-o", raster, os.path.join(TEXTURES, e["vector_file"])], check=True)
            source = raster
        elif os.path.isfile(bitmap):
            source = bitmap
        if not source:
            missing.append(name)
            continue
        img = Image.open(source).convert("RGBA")
        alpha = img.getchannel("A")
        white = Image.new("RGBA", img.size, (255, 255, 255, 0))
        white.putalpha(alpha)
        white.save(os.path.join(out, name + ".png"))
        if not os.path.isfile(os.path.join(out, name + ".color.png")):
            img.save(os.path.join(out, name + ".color.png"))
    if missing:
        print("missing: " + ", ".join(missing))
        return 1
    # Synthetic, local-only portraits and photos for actual native-UI render tests.
    # No network assets, account names, or owner screenshots enter the fixture.
    for index, color in enumerate(("#326e9e", "#824e93", "#337b6d", "#a06432")):
        portrait = Image.new("RGBA", (64, 64), color)
        draw = ImageDraw.Draw(portrait)
        draw.ellipse((22, 9, 42, 30), fill="#eee4d7")
        draw.rounded_rectangle((12, 35, 52, 76), radius=17, fill="#d6dfe8")
        draw.ellipse((27, 18, 29, 20), fill="#28323c")
        draw.ellipse((35, 18, 37, 20), fill="#28323c")
        portrait.save(os.path.join(out, "fixture-avatar-%d.png" % index))
    place = Image.new("RGBA", (256, 144), "#8dbfd5")
    draw = ImageDraw.Draw(place)
    draw.rectangle((0, 88, 256, 144), fill="#608b65")
    draw.rectangle((64, 57, 192, 118), fill="#e8d6ae")
    draw.polygon(((48, 60), (128, 15), (208, 60)), fill="#785850")
    draw.rectangle((113, 81, 141, 118), fill="#526579")
    draw.rectangle((78, 75, 98, 94), fill="#7299b5")
    draw.rectangle((158, 75, 178, 94), fill="#7299b5")
    place.save(os.path.join(out, "fixture-place.png"))
    place.transpose(Image.Transpose.FLIP_LEFT_RIGHT).save(os.path.join(out, "fixture-preview.png"))
    print("%d skin images + 6 synthetic fixtures in %s" % (len(names), out))
    return 0


sys.exit(main())
