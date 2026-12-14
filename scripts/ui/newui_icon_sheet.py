#!/usr/bin/env python3
"""Render the new UI's actual skin icons with labels for the round-three audit.

Includes all toolbar commands, including commands not pinned in the default dock,
and literal llimage decorators in the native documents. No viewer or GPU needed.
"""
import argparse
import json
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
SEMANTICS = {
    "NewUI_NoFly_Icon": "Flying forbidden", "NewUI_NoPush_Icon": "Pushing forbidden",
    "NewUI_NoBuild_Icon": "Building forbidden", "NewUI_NoScripts_Icon": "Scripts disabled",
    "NewUI_NoVoice_Icon": "Voice unavailable", "NewUI_HiddenAvatars_Icon": "Avatar visibility restricted", "NewUI_Damage_Icon": "Health",
    "NewUI_Pause_Icon": "Pause media", "NewUI_VolumeMuted_Icon": "Muted",
    "Audio_Off": "Volume / currently speaking",
    "Permission_Visible_Online": "Friend: see online status",
    "Permission_Visible_Map": "Friend: see map location",
    "Permission_Edit_Objects_Mine": "Friend: modify objects",
    "Command_Map_Icon": "Same region", "Command_AboutLand_Icon": "Same parcel", "Play_Off": "Play media", "Pause_Off": "Pause media",
    "NewUI_Typing_Icon": "Typing", "NewUI_Sitting_Icon": "Sitting",
    "NewUI_Payment_Icon": "Payment information",
    "AudioMute_Off": "Muted", "Command_Voice_Icon": "Speaking",
    "Parcel_Voice_Dark": "Voice available", "Nearby_chat_icon": "Within chat range",
    "Home_Off": "Teleport home", "Favorite_Star_Off": "Favourites / friend",
    "Icon_File_Upload": "Upload", "Inv_Notecard": "Personal notes",
    "Command_Snapshot_Icon": "Camera presets",
    "Presets_Icon": "Graphics presets", "Parcel_Build_Dark": "Same parcel",
    "Parcel_ForSale_Light": "Payment information", "TabIcon_People_Off": "Group conversation",
    "Parcel_VoiceNo_Dark": "Voice unavailable", "Parcel_FlyNo_Dark": "Flying forbidden",
    "Parcel_PushNo_Dark": "Pushing forbidden", "Parcel_BuildNo_Dark": "Building forbidden",
    "Parcel_ScriptsNo_Dark": "Scripts disabled", "Parcel_SeeAVsOff_Light": "Avatar visibility restricted",
    "Parcel_Health_Dark": "Health", "Inv_Gesture": "Gestures",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--kit-image", type=Path,
                        help="actual newui-icon-kit 1920x1080 / scale-1 software-render PNG")
    parser.add_argument("--video-ref", help="also audit merged Video Studio at this pinned git ref without importing its implementation")
    args = parser.parse_args()
    viewer = ROOT / "indra/newview"
    uses = {}
    extra_vectors = {}
    video_source = None
    if args.video_ref:
        video_source = subprocess.check_output(["git", "rev-parse", args.video_ref], cwd=ROOT, text=True).strip()
        textures = subprocess.check_output(["git", "show", video_source + ":indra/newview/skins/default/textures/textures.xml"], cwd=ROOT, text=True)
        definition = next(entry for entry in ET.fromstring(textures) if entry.get("name") == "Command_Video_Studio_Icon")
        vector = definition.get("vector_file")
        if not vector:
            raise ValueError("Video Studio has no auditable vector icon")
        extra_vectors["Command_Video_Studio_Icon"] = subprocess.check_output(
            ["git", "show", video_source + ":indra/newview/skins/default/textures/" + vector], cwd=ROOT)
        uses["Command_Video_Studio_Icon"] = {"Video Studio (merged reference)"}

    strings = {entry.get("name"): "".join(entry.itertext()).strip()
               for entry in ET.parse(viewer / "skins/default/xui/en/strings.xml").getroot()}
    for command in ET.parse(viewer / "app_settings/commands.xml").getroot():
        name = command.get("icon")
        if name:
            uses.setdefault(name, set()).add(strings.get(command.get("label_ref"), command.get("name", name)))
    for source in sorted(viewer.glob("ssnewui*")):
        if source.suffix not in (".h", ".cpp"):
            continue
        for name in re.findall(r"llimage\(\s*([\w-]+)", source.read_text()):
            if name in SEMANTICS:
                uses.setdefault(name, set()).add(SEMANTICS[name])
            elif name not in uses:
                uses[name] = {name.replace("_", " ")}
    # Native inventory obtains these dynamically from the classic icon dictionary.
    for name in re.findall(r'new IconEntry\("([^"\s]+)"\)', (viewer / "llinventoryicon.cpp").read_text()):
        if name != "NONE":  # dictionary sentinel: intentionally draws no icon
            label = re.sub(r"(?<=[a-z])(?=[A-Z])", " ", name.removeprefix("Inv_")).replace("_", " ")
            uses.setdefault(name, set()).add("Inventory: " + label)
    # Folder rows use the classic folder dictionary, including the user's
    # open/closed and system-folder icon-style choices.
    for name in set(re.findall(r'"(Inv_[\w]+)"', (viewer / "llviewerfoldertype.cpp").read_text())):
        label = re.sub(r"(?<=[a-z])(?=[A-Z])", " ", name.removeprefix("Inv_")).replace("_", " ")
        uses.setdefault(name, set()).add("Inventory: " + label)
    names = sorted(uses)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="newui-icon-sheet-") as tmp:
        subprocess.run(["python3", str(ROOT / "scripts/ui/newui_lab_icons.py"), tmp, *(name for name in names if name not in extra_vectors)], check=True)
        for name, vector in extra_vectors.items():
            source = Path(tmp) / (name + ".svg"); source.write_bytes(vector)
            target = Path(tmp) / (name + ".png")
            subprocess.run(["rsvg-convert", "-w", "96", "-h", "96", "-o", str(target), str(source)], check=True)
            with Image.open(target) as loaded:
                alpha = loaded.convert("RGBA").getchannel("A")
                glyph = Image.new("RGBA", loaded.size, "white"); glyph.putalpha(alpha); glyph.save(target)
        columns, cell_width, cell_height = 5, 300, 150
        sheet = Image.new("RGB", (columns * cell_width, ((len(names) + columns - 1) // columns) * cell_height), "#20252d")
        draw = ImageDraw.Draw(sheet)
        font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 12)
        for index, name in enumerate(names):
            x, y = (index % columns) * cell_width, (index // columns) * cell_height
            icon = Image.open(Path(tmp) / (name + ".png")).convert("RGBA")
            icon.thumbnail((42, 42), Image.Resampling.LANCZOS)
            sheet.paste(icon, (x + 12, y + 12), icon)
            label = ", ".join(sorted(uses[name]))
            # Measure real glyph widths; neither labels nor long skin IDs may
            # spill into the next cell. Preserve words in action labels.
            def lines(text, words):
                units = text.split() if words else list(text)
                result, current = [], ""
                for unit in units:
                    candidate = current + (" " if words and current else "") + unit
                    if current and draw.textlength(candidate, font=font) > cell_width - 24:
                        result.append(current); current = unit
                    else:
                        current = candidate
                if current: result.append(current)
                return result
            for line, value in enumerate(lines(label, True)[:3]):
                draw.text((x + 12, y + 62 + line * 15), value, font=font, fill="white")
            for line, value in enumerate(lines(name, False)[:2]):
                draw.text((x + 12, y + 111 + line * 15), value, font=font, fill="#bfc9d8")
            draw.rectangle((x, y, x + cell_width - 1, y + cell_height - 1), outline="#34404d")
        if args.kit_image:
            with Image.open(args.kit_image) as kit:
                if kit.size != (1920, 1080):
                    raise ValueError("kit contact sheet expects the 1920x1080 scale-1 render")
                kit = kit.convert("RGB").crop((0, 0, 1920, 420))
                kit = kit.resize((sheet.width, round(420 * sheet.width / 1920)), Image.Resampling.LANCZOS)
                combined = Image.new("RGB", (sheet.width, sheet.height + kit.height), "#20252d")
                combined.paste(sheet, (0, 0)); combined.paste(kit, (0, sheet.height))
                sheet = combined
        sheet.save(args.output)
    args.output.with_suffix(".sources.json").write_text(json.dumps({
        "base": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
        "video_studio_reference": video_source}, indent=2) + "\n")
    args.output.with_suffix(".json").write_text(json.dumps({name: sorted(uses[name]) for name in names}, indent=2) + "\n")


if __name__ == "__main__":
    main()
