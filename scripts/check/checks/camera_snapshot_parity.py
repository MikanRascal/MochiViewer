"""Camera mode (#1572) takes everything the classic Snapshot window takes.

Two guards in one module:

1. CAPTURE. Camera mode's shot passes the chosen layer to rawSnapshot (never a hard-coded
   SNAPSHOT_TYPE_COLOR), forces PNG for an image with alpha, saves a layer only to disk, tells the
   holdout mattes which layer is being saved, and the review draws an alpha shot over a checkerboard.
   The avatar chooser reuses the classic picker's list and ticks (llsnapshotavatars.h), it does not keep
   its own. The layer menu says what the classic combo says.
2. PARITY. Every interactive control of the classic window (floater_snapshot.xml, panel_snapshot_*.xml,
   panel_postcard_*.xml, floater_snapshot_avatar_select.xml) has a row in PARITY below: where it lives in
   camera mode, or why it does not apply. A control the classic window gains later fails this check until
   someone decides. A row that names a camera-mode counterpart must find its markup / callback / model
   function in the source, and a classic option that is a setting is read from the same setting.

Adding a classic option: add it to camera mode (sscameraview.cpp, sscameramodel.cpp) and a row here.
"""
import re
import xml.etree.ElementTree as ET

NAME = "camera-snapshot-parity"
STAGE = "source"
DESCRIPTION = "camera mode passes the shot's layer through and has a counterpart for every classic snapshot option"
GUARDS = ("Camera mode saving every shot as Colors (a hard-coded SNAPSHOT_TYPE_COLOR), losing the alpha of a transparent "
          "layer to JPEG, or a classic snapshot option with no way to reach it from the camera.")

XUI = "indra/newview/skins/default/xui/en/"
CLASSIC = ("floater_snapshot.xml", "panel_snapshot_options.xml", "panel_snapshot_local.xml", "panel_snapshot_inventory.xml",
           "panel_snapshot_profile.xml", "panel_snapshot_postcard.xml", "panel_postcard_message.xml",
           "panel_postcard_settings.xml", "floater_snapshot_avatar_select.xml")
INTERACTIVE = {"check_box", "combo_box", "button", "spinner", "slider", "line_editor", "text_editor", "flyout_button",
               "filter_editor", "scroll_list", "tab_container"}
EXTRA_CONTROLS = {"360_label"}   # a text link, not a widget

VIEW = "indra/newview/sscameraview.cpp"
MODEL = "indra/newview/sscameramodel.cpp"
SOURCES = {"view": VIEW, "model": MODEL, "review": "indra/newview/sscamerareview.cpp",
           "avatars": "indra/newview/llsnapshotavatars.cpp", "strings": XUI + "strings.xml"}

# kind: "here" (a control of camera mode), "same" (the same control as another row's: shared), "equiv" (the
# same feature, a different shape: say how), "na" (does not apply to a camera: say why; the owner reviews these).
# evidence: (source, regex) pairs that must match. A control with a control_name must have that name in the
# model: both windows then agree.
PARITY = {
    # -- the window's own chrome and preview
    "new_snapshot_btn": ("na", "REFRESH re-takes the preview. Camera mode has a live viewfinder and takes a fresh frame at every shutter press; there is no stale preview.", []),
    "retract_btn": ("na", "Folds the classic window's advanced panel. Every option in that panel is reachable from the bar and its menus.", []),
    "extend_btn": ("na", "Unfolds the classic window's advanced panel (see retract_btn).", []),
    "freeze_frame_check": ("na", "Freezes the screen while the classic window frames a stale preview. Camera mode frames the live world and shoots at the shutter, so there is nothing to freeze.", []),
    "auto_snapshot_check": ("na", "Refreshes the classic window's preview by itself. Camera mode has no preview to refresh.", []),
    "ui_check": ("na", "'Interface' puts the viewer's interface in the shot. In camera mode the interface IS the camera overlay, which must never be in a picture; LLViewerWindow::rawSnapshot refuses it on purpose (#1573). Owner decision.", []),
    "balance_check": ("na", "'L$ Balance' belongs to 'Interface' and is moot without it (see ui_check).", []),
    "cancel_btn": ("equiv", "Cancel closes the classic window's panel; Escape backs out of every camera menu and card, and a press of the shutter cancels a running timer.", [("view", r"closePopup")]),
    # -- the shot
    "swap_portrait_btn": ("here", "Size menu: 'Portrait / landscape' swaps width and height.", [("view", r'data-event-click="rotate\(\)"'), ("model", r"void swapOrientation")]),
    "swap_resolution_btn": ("same", "swap_portrait_btn", []),
    "layer_types": ("here", "The Layer dropdown on the bar (Colors, Depth, Avatars only (transparent background), Avatar Matte x2).", [("view", r'id="layer"'), ("model", r"Layer shotLayer")]),
    "avatar_scope_combo": ("here", "The Avatars chooser's All / Selected / Self only buttons.", [("view", r'data-event-click="scope\(it_index\)"'), ("model", r"setAvatarScope")]),
    "avatar_scope_popout_btn": ("here", "The Avatars button on the bar opens the chooser.", [("view", r'id="avatars"'), ("view", r"pop\('avatars'\)")]),
    "avatar_filter": ("here", "The chooser's name filter.", [("view", r'id="avfilter"')]),
    "avatar_list": ("here", "The chooser's ticked list (the classic picker's own list and ticks).", [("view", r"snapshotGatherNearbyAvatars"), ("view", r"snapshotPickerSetTicked")]),
    "select_all_btn": ("here", "The chooser's Select All.", [("view", r'data-event-click="pickall\(\)"')]),
    "clear_btn": ("here", "The chooser's Clear.", [("view", r'data-event-click="pickclear\(\)"')]),
    "refresh_btn": ("here", "The chooser's Refresh.", [("view", r'data-event-click="pickrefresh\(\)"')]),
    "hud_check": ("here", "Shot options: HUDs.", [("view", r'data-event-click="huds\(\)"'), ("model", r"HudHold")]),
    "no_post_check": ("here", "Size menu: Post effects (already there).", [("view", r'data-event-click="post\(\)"')]),
    "aa_check": ("here", "Shot options: Antialias.", [("view", r'data-event-click="antialias\(\)"')]),
    "filters_combobox": ("here", "Shot options: Filter (the classic list, applied to Colors shots).", [("view", r'data-event-click="filterstep\(1\)"'), ("model", r"executeFilter")]),
    "snapshot_timer": ("equiv", "The Drive dial's self-timers (2 s and 10 s; the classic 3 / 5 / 10 s differ by value).", [("model", r"DRIVE_TIMER_10")]),
    "cancel_timer_btn": ("equiv", "A press of the shutter cancels a running timer, burst or bracket.", [("model", r"a press while a sequence runs cancels|stopDrive")]),
    # -- where it goes
    "save_to_computer_btn": ("here", "Save to disk (the bar's first button).", [("view", r"dest\(0\)")]),
    "save_to_inventory_btn": ("here", "Save to inventory.", [("view", r"dest\(1\)")]),
    "save_to_profile_btn": ("here", "Share to profile feed.", [("view", r"dest\(2\)")]),
    "save_to_email_btn": ("here", "Send by e-mail.", [("view", r"dest\(3\)")]),
    "save_btn": ("here", "The shutter saves; 'Save As...' is in the Saved-to-disk menu.", [("view", r'data-event-click="saveas\(\)"'), ("model", r"resetSnapshotLoc")]),
    "post_btn": ("here", "The profile card's Post button.", [("view", r'data-event-click="sendgo\(\)"')]),
    "send_btn": ("same", "post_btn", []),
    "caption": ("here", "The profile card's caption.", [("view", r'id="sendcaption"')]),
    "add_location_cb": ("here", "The profile card's location switch.", [("view", r'data-event-click="sendloc\(\)"')]),
    "postcard_tabs": ("equiv", "One send card holds the postcard's message and settings.", [("view", r'id="sendcard"')]),
    "to_form": ("here", "The e-mail card's To.", [("view", r'id="sendto"')]),
    "name_form": ("here", "The e-mail card's Your name.", [("view", r'id="sendfrom"'), ("model", r'params\["from"\]')]),
    "subject_form": ("here", "The e-mail card's Subject.", [("view", r'id="sendsubject"')]),
    "msg_form": ("here", "The e-mail card's Message.", [("view", r'id="sendmessage"')]),
    # -- size, type, file
    "local_size_combo": ("equiv", "The Size menu: Window, three presets and Custom (any size), with the aspect crop above them.", [("view", r'data-event-click="pickSize\(it_index\)"'), ("view", r'data-event-click="aspect\(it_index\)"')]),
    "texture_size_combo": ("same", "local_size_combo", []),
    "profile_size_combo": ("same", "local_size_combo", []),
    "postcard_size_combo": ("same", "local_size_combo", []),
    "local_snapshot_width": ("here", "The Size menu's custom width.", [("view", r'id="customw"')]),
    "local_snapshot_height": ("here", "The Size menu's custom height.", [("view", r'id="customh"')]),
    "inventory_snapshot_width": ("same", "local_snapshot_width", []),
    "inventory_snapshot_height": ("same", "local_snapshot_height", []),
    "profile_snapshot_width": ("same", "local_snapshot_width", []),
    "profile_snapshot_height": ("same", "local_snapshot_height", []),
    "postcard_snapshot_width": ("same", "local_snapshot_width", []),
    "postcard_snapshot_height": ("same", "local_snapshot_height", []),
    "local_keep_aspect_check": ("here", "The Size menu's Constrain proportions (with Custom).", [("view", r'data-event-click="keepprop\(\)"'), ("model", r"KeepAspectForSnapshot")]),
    "inventory_keep_aspect_check": ("same", "local_keep_aspect_check", []),
    "profile_keep_aspect_check": ("same", "local_keep_aspect_check", []),
    "postcard_keep_aspect_check": ("same", "local_keep_aspect_check", []),
    "local_format_combo": ("here", "The Size menu's file type (PNG forced for alpha).", [("view", r'data-event-click="format\(it_index\)"'), ("model", r"formatLocked")]),
    "image_quality_slider": ("here", "The Size menu's JPEG quality.", [("view", r'data-value="quality"')]),
    "local_name_combo": ("here", "The Saved-to-disk menu's file name.", [("view", r'data-event-click="pattern\(it_index\)"'), ("model", r"SnapshotFileNamePattern")]),
    "local_folder_browse_btn": ("here", "The Saved-to-disk menu's Browse.", [("view", r'data-event-click="browse\(\)"'), ("model", r"SnapshotBaseDir")]),
    "local_folder_open_btn": ("here", "'Show in folder' on the saved notice and the review card.", [("view", r'data-event-click="folder\(\)"')]),
    "local_save_holdout_mattes": ("here", "The Saved-to-disk menu's holdout mattes.", [("view", r'data-event-click="mattes\(\)"')]),
    "local_save_hdr_copy": ("here", "The Saved-to-disk menu's HDR copy (an HDR display only).", [("view", r'data-event-click="hdrcopy\(\)"'), ("model", r"makeHdrSidecar")]),
    "360_label": ("here", "The Saved-to-disk menu's 'Take a 360 snapshot' (leaves camera mode for that window).", [("view", r'data-event-click="snap360\(\)"'), ("view", r'"360capture"')]),
}


def read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


def strip_comments(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def classic_controls(ctx):
    """{name: control_name or ''} of the classic window's controls."""
    found = {}
    for name in CLASSIC:
        root = ET.parse(ctx.path(XUI + name)).getroot()
        for e in root.iter():
            if e.tag in INTERACTIVE and e.get("name"):
                found.setdefault(e.get("name"), e.get("control_name") or "")
    for name in EXTRA_CONTROLS:
        found.setdefault(name, "")
    return found


def capture_rules(ctx, result, src):
    model = strip_comments(src["model"])
    # 1. the layer is passed through
    call = re.search(r"rawSnapshot\(([^;]*?)\);", model, flags=re.S)
    if not call:
        result.fail("CAPTURE: sscameramodel.cpp has no rawSnapshot call")
    else:
        if "SNAPSHOT_TYPE_COLOR" in call.group(1):
            result.fail("CAPTURE: the shot's rawSnapshot call hard-codes SNAPSHOT_TYPE_COLOR; pass the chosen layer")
        if not re.search(r"\blayer\b", call.group(1)):
            result.fail("CAPTURE: the shot's rawSnapshot call does not pass the layer")
    if not re.search(r"const Layer layer = shotLayer\(\)", model):
        result.fail("CAPTURE: capture() must take the layer from shotLayer() (layers apply to disk shots only, as in the classic window)")
    # 2. alpha is PNG
    if not re.search(r"getComponents\(\) == 4[^;{]*?format = LLSnapshotModel::SNAPSHOT_FORMAT_PNG", model, flags=re.S):
        result.fail("CAPTURE: an image with an alpha channel must be saved as PNG (JPEG and BMP lose the alpha)")
    if not re.search(r"setLayer\(Layer layer\)[^}]*SNAPSHOT_FORMAT_PNG", model, flags=re.S):
        result.fail("CAPTURE: choosing the transparent layer must set the file type to PNG (as the classic window)")
    # 3. layers: disk only
    if not re.search(r"bool layersApply\(\)\s*\{\s*return destination\(\) == DEST_DISK", model):
        result.fail("CAPTURE: layers apply to the disk destination only (the classic window forces Colors for inventory, profile, e-mail)")
    # 4. the mattes know the saved layer
    if "snapshotSetSavingLayer(layer)" not in model or "snapshotClearSavingLayer" not in model:
        result.fail("CAPTURE: the holdout mattes must be told the layer being saved (snapshotSetSavingLayer / Clear)")
    if "s_saving_layer_set" not in src["avatars"]:
        result.fail("CAPTURE: snapshotSaveMattes must read the saving layer, not only the classic window's combo")
    # 5. the review keeps alpha visible
    view = strip_comments(src["view"])
    if not re.search(r"comps == 4", view):
        result.fail("REVIEW: the review texture must lay a 4-component shot over a checkerboard (alpha was dropped)")
    if not re.search(r"comps == 4 && p\[3\] == 0", src["review"]):
        result.fail("REVIEW: the histogram must skip fully transparent pixels")
    # 6. the chooser shares the picker's state
    for token in ("snapshotGatherNearbyAvatars", "snapshotPickerTicked", "snapshotPickerSetTicked", "snapshotPickerTickAll"):
        if token not in view:
            result.fail("CHOOSER: camera mode's avatar chooser must use %s (one list, one set of ticks)" % token)
    if re.search(r"std::set<LLUUID>", view) or "gSnapshotSelectedAvatars" in view:
        result.fail("CHOOSER: camera mode must not keep its own selected-avatars state; use the shared picker functions")
    if "snapshotGatherNearbyAvatars" not in src["avatars"] or "LLCharacter::sInstances" not in src["avatars"]:
        result.fail("CHOOSER: the nearby-avatar enumeration lives in llsnapshotavatars.cpp, one copy")
    # 7. the labels are the classic ones
    classic = ET.parse(ctx.path(XUI + "floater_snapshot.xml")).getroot()
    layer = next((e for e in classic.iter("combo_box") if e.get("name") == "layer_types"), None)
    strings = dict(re.findall(r'<string name="(CameraMode\w+)">(.*?)</string>', src["strings"]))
    order = {"Colors": "CameraModeLayerColors", "Depth": "CameraModeLayerDepth", "AvatarTransparent": "CameraModeLayerAvatars",
             "AvatarMaskBlack": "CameraModeLayerMatteBlack", "AvatarMaskWhite": "CameraModeLayerMatteWhite"}
    if layer is None:
        result.fail("CAPTURE: floater_snapshot.xml lost its layer_types combo")
    else:
        for item in layer.iter("combo_box.item"):
            key = order.get(item.get("name"))
            if key is None:
                result.fail("CAPTURE: the classic window has a layer '%s' camera mode does not know" % item.get("name"))
            elif strings.get(key) != item.get("label"):
                result.fail("CAPTURE: camera mode's %s is %r, the classic window says %r" % (key, strings.get(key), item.get("label")))
    # 8. the bar
    if 'id="layer"' not in view or 'id="avatars"' not in view:
        result.fail("BAR: the bar needs the layer dropdown (id=layer) and the avatars button (id=avatars)")


def parity_rules(ctx, result, src):
    classic = classic_controls(ctx)
    # (a control_name the viewer never defined, like PhotoFilters, is not a setting)
    defined = set(re.findall(r"<key>(\w+)</key>", read(ctx, "indra/newview/app_settings/settings.xml")))
    texts = {k: strip_comments(v) if k != "strings" else v for k, v in src.items()}
    texts["view"] = src["view"]   # the markup is inside a raw string: keep it (comments are not in it)
    for name, control in sorted(classic.items()):
        if name not in PARITY:
            result.fail("PARITY: the classic window's '%s' has no row in camera_snapshot_parity.py (add it to camera mode, "
                        "or say why it does not apply)" % name)
            continue
        kind, what, evidence = PARITY[name]
        if kind == "same":
            if what not in PARITY or PARITY[what][0] == "same":
                result.fail("PARITY: '%s' points at '%s', which is not a row of its own" % (name, what))
            continue
        if kind == "na":
            if len(what) < 40:
                result.fail("PARITY: '%s' does not apply, but the reason is missing or too short" % name)
            continue
        if not evidence:
            result.fail("PARITY: '%s' names a counterpart (%s) but no evidence to find" % (name, what))
        for source, pattern in evidence:
            if not re.search(pattern, texts[source]):
                result.fail("PARITY: '%s' -> %s: %r not found in %s" % (name, what, pattern, SOURCES[source]))
        # the same setting as the classic window, where it is one
        if control and control in defined and kind == "here" and control not in texts["model"]:
            result.fail("PARITY: '%s' is the setting %s in the classic window; camera mode's counterpart must use it too" % (name, control))
    for name in PARITY:
        if name not in classic:
            result.fail("PARITY: camera_snapshot_parity.py has a row for '%s', which the classic window no longer has" % name)
    return classic


def run(ctx, result):
    src = {k: read(ctx, v) for k, v in SOURCES.items()}
    capture_rules(ctx, result, src)
    classic = parity_rules(ctx, result, src)
    if not result.failures:
        counts = {}
        for name in classic:
            counts[PARITY[name][0]] = counts.get(PARITY[name][0], 0) + 1
        result.summary = "layer passed through; %d classic controls: %s" % (
            len(classic), ", ".join("%d %s" % (n, k) for k, n in sorted(counts.items())))
