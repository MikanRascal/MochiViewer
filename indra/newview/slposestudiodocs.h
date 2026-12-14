/**
 * @file slposestudiodocs.h
 * @brief The native Pose Studio's documents (#1669): Pose Studio and Pose Creator, kit windows
 *        (ssnewuikit.h themes them). Controls carry the classic XUI names as their ids; the
 *        controllers (slposestudiopanel.cpp, slposecreatorpanel.cpp) write them through
 *        slpose::Window. Layout only here: no logic, no bindings.
 *
 * The frame (<whead/>, <wgrip/>, the data model's title) is ssnativewindows.h's.
 * Markup conventions (slposewindow.h): act="..." on a clickable element runs that action; a switch is
 * class "ck" with act="tg"; a numeric field is class "num" (its - / + carry act="step"); list rows
 * are built by the controller. Tooltips are the classic ones (title).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#ifndef SL_POSESTUDIODOCS_H
#define SL_POSESTUDIODOCS_H

namespace slpose
{
// Shared by both windows: the controls the kit has no class for (bordered buttons, switches with a
// label, the numeric field, row lists, the figure, the dials). Layout and tokens only.
constexpr const char* kPoseStyle = R"rcss(
#wdtabs { display: none; } /* (native only: no docking, no tabs; #wwhere is where it lives: Float / Own window) */
.pbody { flex: 1 1 0; min-height: 0; overflow-y: auto; padding: 2dp 12dp 14dp 12dp; gap: 0; display: block; }
.pbody scrollbarvertical { width: 8dp; margin-right: 2dp; }
.pbody scrollbarvertical slidertrack { background-color: transparent; }
.pbody scrollbarvertical sliderbar { background-color: $borderStrong; border-radius: 4dp; min-height: 24dp; }
.psr { display: flex; flex-direction: row; align-items: center; gap: 6dp; margin-top: 8dp; flex-wrap: nowrap; }
.psr.wrap { flex-wrap: wrap; row-gap: 6dp; }
.pcol { display: flex; flex-direction: column; }
.lbl { color: $muted; white-space: nowrap; flex: 0 0 auto; }
.sec { display: flex; flex-direction: row; align-items: center; gap: 8dp; margin-top: 14dp; padding-top: 10dp; border-top: 1dp $border;
       font-weight: $weightStrong; color: $text; white-space: nowrap; }
.sec.first { margin-top: 10dp; padding-top: 0; border-top-width: 0; }
.sec .sp { flex: 1 1 0; }
.sec select, .sec .lbl { font-weight: normal; }
.pb { display: block; box-sizing: border-box; flex: 0 0 auto; height: 24dp; line-height: 22dp; padding: 0 10dp; border-radius: $radius;
     border: 1dp $border; background-color: $chip; color: $text; text-align: center; white-space: nowrap; cursor: pointer; tab-index: auto; }
.pb:hover { background-color: $hover; border-color: $borderStrong; }
.pb:active { background-color: $pressed; }
.pb:focus { border-color: $accent; }
.pb.on { background-color: $selected; border-color: $accent; font-weight: $weightStrong; }
.pb.accent { background-color: $accent; border-color: $accent; color: $onAccent; font-effect: none; }
.off, .pb.off, .ck.off, .num.off { opacity: 0.45; cursor: default; }
.pb.off:hover { background-color: $chip; border-color: $border; }
.hid { display: none; }
.ck { display: flex; flex-direction: row; align-items: center; gap: 7dp; flex: 0 0 auto; height: 22dp; cursor: pointer; white-space: nowrap; }
.ck .toggle { flex: 0 0 30dp; }
.ck.on .toggle { background-color: $accent; }
.ck.on .toggle .knob { left: 16dp; background-color: $onAccent; }
.ck:hover .toggle { border: 1dp $borderStrong; }
.num { display: flex; flex-direction: row; align-items: center; gap: 2dp; flex: 0 0 auto; }
.num .nl { color: $muted; white-space: nowrap; margin-right: 5dp; }
.num .nf { flex: 0 0 auto; width: 58dp; height: 24dp; line-height: 22dp; padding: 0 4dp; }
.num .nf input { text-align: right; }
.num .psst { flex: 0 0 14dp; width: 14dp; height: 24dp; line-height: 22dp; text-align: center; color: $muted; border-radius: $radius; cursor: pointer; }
.num .psst:hover { background-color: $hover; color: $text; }
.num.off .psst:hover { background-color: transparent; color: $muted; }
select { height: 24dp; line-height: 22dp; }
.pslist { display: block; box-sizing: border-box; overflow-y: auto; border: 1dp $border; border-radius: $radius; background-color: $field; padding: 2dp; }
.pslist scrollbarvertical { width: 8dp; }
.pslist scrollbarvertical slidertrack { background-color: transparent; }
.pslist scrollbarvertical sliderbar { background-color: $borderStrong; border-radius: 4dp; min-height: 20dp; }
.prw { display: flex; flex-direction: row; align-items: center; height: 22dp; padding: 0 6dp; border-radius: $radiusControl; white-space: nowrap; cursor: pointer; }
.prw:hover { background-color: $hover; }
.prw.sel { background-color: $selected; }
.prw .c { flex: 0 0 auto; overflow: hidden; text-overflow: ellipsis; }
.prw .c.grow { flex: 1 1 0; min-width: 0; }
.phead { display: flex; flex-direction: row; height: 20dp; padding: 0 8dp; color: $muted; font-size: $fontCaption; white-space: nowrap; }
.phead .c { flex: 0 0 auto; } .phead .c.grow { flex: 1 1 0; }
.status { margin-top: 6dp; color: $muted; min-height: 32dp; }
.note { margin-top: 4dp; color: $accent; }
.fig { position: relative; flex: 0 0 auto; width: 300dp; height: 330dp; border-radius: $radius; background-color: $field; border: 1dp $border; box-sizing: border-box; }
.fig .ln { position: absolute; height: 1.5dp; background-color: $borderStrong; transform-origin: 0 50%; }
.fig .psdot { position: absolute; width: 10dp; height: 10dp; margin-left: -5dp; margin-top: -5dp; border-radius: 5dp; background-color: $muted; cursor: pointer; }
.fig .psdot.ch { background-color: #4dccffff; }
.fig .psdot.miss { opacity: 0.3; cursor: default; }
.fig .psdot.sel { width: 13dp; height: 13dp; margin-left: -6.5dp; margin-top: -6.5dp; border-radius: 6.5dp; background-color: #ffcc33ff; border: 2dp $text; box-sizing: border-box; }
.fig .psdot:hover { border: 2dp $text; box-sizing: border-box; }
.fig.off .psdot { opacity: 0.5; }
.dials { display: flex; flex-direction: row; gap: 20dp; margin-left: 7dp; } /* each over its field (108 dp columns, 6 dp apart) */
.dial { position: relative; flex: 0 0 94dp; width: 94dp; height: 70dp; cursor: pointer; }
.dial .sg { position: absolute; width: 6dp; height: 6dp; margin-left: -3dp; margin-top: -3dp; border-radius: 3dp; background-color: $chip; }
.dial .sg.z { width: 2dp; height: 10dp; margin-left: -1dp; margin-top: -5dp; border-radius: 1dp; background-color: $muted; }
.dial.x .sg.on { background-color: #ff4d4dff; } .dial.y .sg.on { background-color: #4de64dff; } .dial.z .sg.on { background-color: #598cffff; }
.dial .kn { position: absolute; width: 10dp; height: 10dp; margin-left: -5dp; margin-top: -5dp; border-radius: 5dp; border: 1.5dp $text; box-sizing: border-box; }
.dial.x .kn { background-color: #ff4d4dff; } .dial.y .kn { background-color: #4de64dff; } .dial.z .kn { background-color: #598cffff; }
.dial.drag .kn { width: 12dp; height: 12dp; margin-left: -6dp; margin-top: -6dp; border-radius: 6dp; }
.dial .pt { position: absolute; height: 1.5dp; margin-top: -0.75dp; background-color: $text; transform-origin: 0 50%; }
.dial .hub { position: absolute; left: 44dp; top: 49dp; width: 6dp; height: 6dp; border-radius: 3dp; background-color: $text; }
.dial .cap { position: absolute; left: 0; right: 0; bottom: 0; height: 14dp; line-height: 14dp; text-align: center; font-size: $fontCaption; white-space: nowrap; }
.dial.x .cap { color: #ff6b6bff; } .dial.y .cap { color: #5fe05fff; } .dial.z .cap { color: #7aa2ffff; }
.dial.off { opacity: 0.4; cursor: default; }
.bone { font-weight: $weightStrong; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; flex: 1 1 0; }
)rcss";

constexpr const char* kStudioRml = R"rml(<rml><head><title>Pose Studio</title><style>
$POSESTYLE
.top select { flex: 0 0 auto; }
#target_combo { width: 170dp; } #figure_combo { width: 140dp; } #view_combo { width: 150dp; }
#pose_btn { width: 104dp; }
.main { display: flex; flex-direction: row; gap: 14dp; margin-top: 8dp; }
.pside { display: flex; flex-direction: column; width: 300dp; flex: 0 0 300dp; }
.tools { display: flex; flex-direction: column; flex: 1 1 0; min-width: 290dp; }
.nums3 .num, .xyz .num { width: 108dp; flex: 0 0 108dp; }
.nums3 .nf, .xyz .nf { flex: 1 1 0; width: auto; min-width: 46dp; }
#snap_combo { width: 72dp; min-width: 72dp; }
#synced_combo { width: 120dp; min-width: 100dp; flex: 1 1 0; }
.lists { display: flex; flex-direction: row; gap: 14dp; }
.lists > .pcol { flex: 1 1 0; min-width: 0; }
#pose_list { height: 152dp; } #sequence_list { height: 132dp; }
#pose_name { flex: 1 1 0; min-width: 80dp; }
#ik_eyes_combo { width: 216dp; }
#lookat_map_combo { width: 150dp; } #lookat_people_combo { flex: 1 1 0; min-width: 120dp; }
.lk { gap: 14dp; }
#dial_frame_combo { width: 100dp; }
</style></head>
<body class="window"><div data-model="posestudio" class="wframe">
<whead/>
<div class="wbody pbody" id="body">
  <div class="psr top">
    <span class="lbl">Posing</span>
    <select id="target_combo" class="field" title="Who to pose: yourself, an animated object you own, or someone who accepted your request (Pose other...)"></select>
    <div id="pose_btn" class="pb" act="pose" title="Start or stop posing the selected avatar. Posing is local: only you see it unless you share it.">Pose</div>
    <select id="figure_combo" class="field" title="Bone picker figure: human or pony / quadruped"></select>
    <span class="lbl">View</span>
    <select id="view_combo" class="field" title="Which part of the figure to show: body, hands, face, tail and wings"></select>
  </div>
  <div class="main">
    <div class="pside">
      <div id="figure" class="fig" title="Click a dot to pick a bone. Blue dots are edited bones -- the ones a save writes and sharing sends; grey ones are not in this skeleton."></div>
      <div class="psr">
        <span id="bone_name" class="bone">Head</span>
        <div id="stop_posed_btn" class="pb hid" act="stop_posed" title="End every pose request you accepted. Everyone stops seeing you posed.">Stop being posed</div>
      </div>
    </div>
    <div class="tools">
      <div class="dials">
        <div id="dial_x" class="dial x" title="X, as on the OP Pose HUD (head: tilt along the nose). Drag around the dial to turn it (Shift: fine). Click the centre dot to reset to 0."></div>
        <div id="dial_y" class="dial y" title="Y, as on the OP Pose HUD (head: nod; legs: swing forward and back). Drag around the dial to turn it (Shift: fine). Click the centre dot to reset to 0."></div>
        <div id="dial_z" class="dial z" title="Z, as on the OP Pose HUD (head: turn side to side). Drag around the dial to turn it (Shift: fine). Click the centre dot to reset to 0."></div>
      </div>
      <div class="psr nums3">
        <div id="spin_x" class="num" title="X in degrees (OP Pose HUD numbers)"></div>
        <div id="spin_y" class="num" title="Y in degrees (OP Pose HUD numbers)"></div>
        <div id="spin_z" class="num" title="Z in degrees (OP Pose HUD numbers)"></div>
      </div>
      <div class="psr">
        <span class="lbl">Snap</span>
        <select id="snap_combo" class="field" title="Off (default): dials move smoothly at full precision. Or round drags to a step; Bone uses each bone's OP Pose HUD step.">
          <option value="0">Off</option><option value="1">1°</option><option value="5">5°</option><option value="10">10°</option>
          <option value="15">15°</option><option value="45">45°</option><option value="-1">Bone</option>
        </select>
        <div id="mirror_check" class="ck" act="tg" title="Posing one limb also poses the opposite one, mirrored across the spine"><div class="toggle"><div class="knob"></div></div><span>Mirror</span></div>
        <div id="freeze_check" class="ck" act="tg" title="Hold every bone still. Untick to let your animations keep playing on the bones you have not changed."><div class="toggle"><div class="knob"></div></div><span>Freeze</span></div>
      </div>
      <div class="psr">
        <div id="undo_btn" class="pb" act="undo" title="Undo the last change to this bone, or the last IK handle drag (every bone it moved)">Undo</div>
        <div id="redo_btn" class="pb" act="redo" title="Redo the last undone change to this bone, or IK handle drag">Redo</div>
        <div id="reset_bone_btn" class="pb" act="reset_bone" title="Put this bone back (and its mirror partner, in mirror mode)">Reset bone</div>
        <div id="reset_all_btn" class="pb" act="reset_all" title="Put every bone back">Reset all</div>
      </div>
      <div class="psr">
        <span class="lbl">Position / scale (metres)</span>
        <span class="sp" style="flex: 1 1 0;"></span>
        <div id="ik_check" class="ck" act="tg" title="Show IK handles on the avatar you are posing. Drag a cone to move a hand, foot or the head (it stays where you drop it; Shift: along one axis); Ctrl+drag turns it, Ctrl+Shift+drag rolls it. Click a cone to select it: its arrows and squares move it along an axis or plane; hold Ctrl for rotate rings. Drag the small diamond at an elbow or knee to aim it, the big one under the hips to move the whole body. The cone on the nose pulls the head (the neck bends); the white diamond is where the eyes look (eyes first, then head, then neck). The box at the hips moves them with the feet planted; the box at the chest bends the spine. Right-click a cone (or the eye diamond) to pin it in place. Undo takes back a whole drag."><div class="toggle"><div class="knob"></div></div><span>IK handles</span></div>
        <div id="ik_unpin_btn" class="pb" act="ik_unpin" title="Release every pinned IK handle">Unpin</div>
        <div id="ik_snap_btn" class="pb" act="ik_snap" title="Put every IK handle (and elbow / knee pole) back on its bones as they are now">Snap</div>
      </div>
      <div class="psr xyz">
        <div id="pos_x" class="num" label="X" title="Position offset, X"></div>
        <div id="pos_y" class="num" label="Y" title="Position offset, Y"></div>
        <div id="pos_z" class="num" label="Z" title="Position offset, Z"></div>
      </div>
      <div class="psr xyz">
        <div id="scale_x" class="num" label="X" title="Scale change, X"></div>
        <div id="scale_y" class="num" label="Y" title="Scale change, Y"></div>
        <div id="scale_z" class="num" label="Z" title="Scale change, Z"></div>
      </div>
      <div class="psr">
        <div id="export_btn" class="pb" act="export" title="Open your poses folder; pose files are plain XML you can copy and share">Export</div>
        <div id="pose_other_btn" class="pb" act="pose_other" title="Ask someone nearby to let you pose them. They get a dialog in any viewer; once they accept, pick them under Posing.">Pose other...</div>
        <div id="release_btn" class="pb" act="release" title="Stop posing everyone and let your animations take over again">Release</div>
        <div id="edit_ease_spin" class="num" label="Ease" title="Seconds a bone change eases in over instead of snapping (0 = at once): typed or stepped dial values, undo / redo. Dragging a dial or IK handle follows the mouse. Shared poses send it, so other Slipstream viewers see the same ease."></div>
      </div>
      <div class="psr">
        <div id="share_check" class="ck" act="tg" title="Show your pose to other Slipstream users nearby who have 'Show poses' on. Uses a small helper object (#Slipstream Helper) while sharing."><div class="toggle"><div class="knob"></div></div><span>Share my pose with Slipstream users nearby</span></div>
      </div>
      <div class="psr">
        <div id="show_others_check" class="ck" act="tg" title="See the poses other Slipstream users share with you (uses a small helper object while on)"><div class="toggle"><div class="knob"></div></div><span>Show poses other Slipstream users share</span></div>
      </div>
      <div class="psr">
        <select id="synced_combo" class="field" title="People whose shared poses you see, people you ignore, and people whose pose requests you blocked"></select>
        <div id="ignore_btn" class="pb" act="ignore" title="Stop showing (or show again) this person's shared poses; for someone whose pose requests you blocked, allow their requests again">Ignore</div>
        <div id="classic_btn" class="pb" act="classic" title="Open the classic poser (BVH export, hand presets, 3D gizmo)">Classic...</div>
        <div id="creator_btn" class="pb" act="creator" title="Pose Creator: capture keyframes of this pose and make an animation (.anim) to upload">Creator...</div>
      </div>
      <div id="status_text" class="status">Not posing.</div>
    </div>
  </div>
  <div class="psr wrap">
    <div id="fk_bones_check" class="ck" act="tg" title="Draw the skeleton as bones. Click a bone to pick it (the dials follow). Drag a bone's far half to swing it and its parent (the chain follows its tip); drag its near half to swing the chain above it. Shift+drag moves the bone on its own (disconnects it: saved as a position offset). Ctrl shows the rotate rings (the bone's own axes)."><div class="toggle"><div class="knob"></div></div><span>FK bones</span></div>
    <div id="fk_all_bento_check" class="ck" act="tg" title="FK bones: also show the wing, tail, hind-limb and extra spine bones when no worn mesh uses them (off: only the ones a worn rigged mesh uses). Never the face bones."><div class="toggle"><div class="knob"></div></div><span>Show all Bento bones</span></div>
    <div id="ik_bento_check" class="ck" act="tg" title="Also show IK handles on the ears and hind legs when a worn rigged mesh uses them (the tail and wings show whenever they are worn)"><div class="toggle"><div class="knob"></div></div><span>Bento IK (ears, hind legs)</span></div>
    <div id="bone_alone_check" class="ck" act="tg" title="Dials and FK rings turn only the picked bone: no bones follow it (the OP Pose HUD moves e.g. a whole finger with its first bone) and its children keep their direction in the world"><div class="toggle"><div class="knob"></div></div><span>Move bone alone</span></div>
  </div>
  <div class="lists">
    <div class="pcol">
      <div class="sec"><span>Poses</span></div>
      <div id="pose_list" class="pslist" title="Your saved poses (also the classic poser's). Double-click to load."></div>
      <div class="psr">
        <div id="pose_name_field" class="field" style="flex: 1 1 0; min-width: 80dp;" title="Name to save the pose under"><input id="pose_name" class="bare" type="text" maxlength="64" placeholder="Pose name"/></div>
        <div id="save_btn" class="pb" act="save">Save</div>
        <div id="load_btn" class="pb" act="load">Load</div>
        <div id="delete_btn" class="pb" act="delete">Delete</div>
      </div>
      <div class="psr">
        <div id="save_ease_spin" class="num" label="Ease in (s)" title="Saved with the pose: how long playing it blends from the current pose into it (0 = snap)"></div>
        <div id="set_ease_btn" class="pb" act="set_ease" title="Write this ease-in into the selected saved pose without re-saving its bones">Set</div>
      </div>
      <div class="psr">
        <div id="add_seq_btn" class="pb" act="add_seq" title="Append the selected pose to the sequence, held for the time set on the right">Add to sequence</div>
      </div>
    </div>
    <div class="pcol">
      <div class="sec"><span>Sequence</span></div>
      <div class="phead"><span class="c" style="width: 14dp;"></span><span class="c grow">Pose</span><span class="c" style="width: 50dp;">Hold</span><span class="c" style="width: 40dp;">Ease</span></div>
      <div id="sequence_list" class="pslist" title="Ctrl- or Shift-click to select several steps: Hold, Ease and Remove then change all of them"></div>
      <div class="psr">
        <div id="prev_btn" class="pb" act="prev" title="Previous pose">Prev</div>
        <div id="play_btn" class="pb" act="play" title="Play the sequence">Play</div>
        <div id="stop_btn" class="pb" act="stop" title="Stop playing">Stop</div>
        <div id="next_btn" class="pb" act="next" title="Next pose">Next</div>
        <div id="loop_check" class="ck" act="tg" title="Start over after the last pose"><div class="toggle"><div class="knob"></div></div><span>Loop</span></div>
      </div>
      <div class="psr">
        <div id="hold_spin" class="num" label="Hold" title="Seconds to hold the selected steps (also used for poses you add)"></div>
        <div id="seq_ease_spin" class="num" label="Ease" title="Ease-in for the selected sequence steps, in seconds; -1 uses each pose file's own. The pose files are not changed."></div>
      </div>
      <div class="psr">
        <div id="seq_up_btn" class="pb" act="seq_up" title="Move up">Up</div>
        <div id="seq_down_btn" class="pb" act="seq_down" title="Move down">Down</div>
        <div id="seq_remove_btn" class="pb" act="seq_remove" title="Remove the selected steps from the sequence">Remove</div>
      </div>
    </div>
  </div>
  <div class="sec"><span>Look-at for mesh bodies</span><span class="sp"></span>
    <span class="lbl">Eye IK turns</span>
    <select id="ik_eyes_combo" class="field" title="Which bones the IK eye handle (the white diamond) turns, eyes first, then head, then neck. Auto: the pair your worn rigged mesh is weighted to: the alternate eyes on a Bento mesh head, the classic eyes otherwise, and the nose left / right bones when no eye bone is rigged (the Open Pony rig keeps its eyes there). A classic avatar uses the classic eyes.">
      <option value="0">Auto</option><option value="1">Eyes (mEyeLeft / mEyeRight)</option><option value="2">Alternate eyes (mFaceEyeAlt)</option>
      <option value="3">Nose left / right (Open Pony eyes)</option><option value="4">Eyes + alternate eyes</option>
    </select>
  </div>
  <div class="psr">
    <div id="lookat_send_check" class="ck" act="tg" title="Other Slipstream users with 'Show look-at' on see your mesh body turn its own neck and head (pony, Bento neck, human) toward what you look at, even over animations. Sends a direction only, never what you look at. Cannot be switched on while 'Don't send my Look At target to others' (Preferences, Privacy) is on; nothing is sent while your AO holds your head either. Uses the small helper object while on."><div class="toggle"><div class="knob"></div></div><span>Send where I look</span></div>
    <div id="lookat_show_check" class="ck" act="tg" title="Turn other Slipstream users' heads by the look-at they send (needs 'Show poses' on). A bone that a Pose Studio pose holds keeps the pose."><div class="toggle"><div class="knob"></div></div><span>Show look-at</span></div>
    <div id="lookat_self_check" class="ck" act="tg" title="While sending, turn your own avatar's head the same way here, so you see what others see"><div class="toggle"><div class="knob"></div></div><span>Show mine on me</span></div>
    <div id="lookat_move_eyes_check" class="ck" act="tg" title="The live look-at moves the eyes: they lead and the head follows (Eyes); an Open Pony's pupils slide to look. Off: the head leads as before and the look-at never touches the eye bones (SL's own eye motion is unchanged). Pose Studio's eye IK handle is separate. Applies to everyone you see."><div class="toggle"><div class="knob"></div></div><span>Move eyes</span></div>
  </div>
  <div class="psr">
    <span class="lbl">Body</span>
    <select id="lookat_map_combo" class="field" title="Which bones turn your head (sent with your look-at). Auto: the Pose Studio figure you picked, else what your worn meshes are rigged to, else Human. The maps are in app_settings/posestudio/lookat_maps.xml."></select>
    <select id="lookat_people_combo" class="field" title="People whose look-at you see, and the ones you muted"></select>
    <div id="lookat_mute_btn" class="pb" act="lookat_mute" title="Stop (or start again) turning this person's head by their look-at">Mute</div>
  </div>
  <div class="psr lk">
    <div id="lookat_strength_spin" class="num" label="Strength" title="How far your head turns toward what you look at (sent with your look-at)"></div>
    <div id="lookat_limit_spin" class="num" label="Limits" title="Scales how far each neck and head bone may turn, for the avatars you see"></div>
    <div id="lookat_ease_spin" class="num" label="Ease" title="Seconds a head takes to settle onto a new look-at target and to fade in or out, for you and for the people you see (0 = no easing). Sent with your look-at, so others see your preference."></div>
    <div id="lookat_eye_range_spin" class="num" label="Eyes" title="Degrees the eyes turn on their own before the head follows: a glance inside this moves only the eyes; past it the head turns toward the target and the eyes re-centre (0 = the head always follows). The eye bones are the ones 'Eye IK turns' picks (Auto: an Open Pony's pupils on its nose bones slide to look; for them this is also how far they go)."></div>
  </div>
  <div id="lookat_privacy_note" class="note hid">"Send where I look" needs "Don't send my Look At target to others" off (Preferences &gt; Privacy).</div>
  <div id="lookat_status_text" class="status" style="min-height: 18dp;"></div>
  <div class="sec"><span>IK and bones</span></div>
  <div class="psr">
    <div id="ik_follow_check" class="ck" act="tg" title="Dragging the root diamond (under the hips) or the chest box carries the IK targets of the hands, feet, head and tail along. Untick to leave the targets where they are: the limbs then stretch or bend to keep reaching them. The hips box always keeps the feet planted."><div class="toggle"><div class="knob"></div></div><span>IK targets follow the hips</span></div>
  </div>
  <div class="psr">
    <span class="lbl">Dial axes</span>
    <select id="dial_frame_combo" class="field" title="What the X / Y / Z dials turn about. HUD: the OP Pose HUD's own numbers (a dial's axis depends on the other two). Local: the bone's own axes. Parent: the parent bone's axes. World: the world's axes. In Local / Parent / World each dial turns the bone from where it is, starting at 0, about the same axis as the matching FK ring.">
      <option value="0">HUD</option><option value="1">Local</option><option value="2">Parent</option><option value="3">World</option>
    </select>
    <div id="upload_play_btn" class="pb" act="upload_play" title="Make an animation of your current pose (a still, looped, priority 4), upload it under the pose name above and play it on yourself. When the upload costs L$ you are asked first, with the price. Posing yourself stops so the animation shows.">Upload and play</div>
  </div>
</div>
<wgrip/>
</div></body></rml>)rml";

constexpr const char* kCreatorRml = R"rml(<rml><head><title>Pose Creator</title><style>
$POSESTYLE
.kf { display: flex; flex-direction: row; gap: 10dp; margin-top: 4dp; }
.kf > .pcol { flex: 1 1 0; min-width: 0; }
#key_list { height: 162dp; }
.kbtns { flex: 0 0 116dp; width: 116dp; display: flex; flex-direction: column; gap: 6dp; padding-top: 20dp; }
.kbtns .pb { width: 116dp; }
.opts .num .nl { width: 112dp; }
#ease_out_spin .nl { width: auto; }
#hand_combo { width: 230dp; }
#anim_name_field { flex: 1 1 0; min-width: 120dp; }
</style></head>
<body class="window"><div data-model="posecreator" class="wframe">
<whead/>
<div class="wbody pbody" id="body">
  <div class="sec first"><span>Keyframes</span></div>
  <div class="kf">
    <div class="pcol">
      <div class="phead"><span class="c" style="width: 30dp;">#</span><span class="c grow">Time (s)</span><span class="c" style="width: 50dp;">Bones</span></div>
      <div id="key_list" class="pslist"></div>
    </div>
    <div class="kbtns">
      <div id="add_btn" class="pb" act="add" title="Capture the target's current pose at the time below">Add keyframe</div>
      <div id="update_btn" class="pb" act="update" title="Re-capture the selected keyframe from the current pose">Update</div>
      <div id="goto_btn" class="pb" act="goto" title="Pose the target (while posing) to the selected keyframe's edited bones">Pose to</div>
      <div id="delete_btn" class="pb" act="delete" title="Remove the selected keyframe">Delete</div>
      <div id="clear_btn" class="pb" act="clear" title="Remove every keyframe">Clear all</div>
    </div>
  </div>
  <div class="psr">
    <div id="key_time" class="num" label="Time" title="Seconds from the start: the time of the next keyframe you add, or of the selected keyframe (moves it)"></div>
  </div>
  <div class="sec"><span>Animation</span></div>
  <div class="psr opts">
    <div id="duration_spin" class="num" label="Length (0 = auto)" title="Length in seconds. 0 = up to the last keyframe (one second for a single pose)."></div>
    <div id="loop_check" class="ck on" act="tg" title="Play the animation in a loop (a single pose is always a looped pose)"><div class="toggle"><div class="knob"></div></div><span>Loop</span></div>
  </div>
  <div class="psr opts">
    <div id="priority_spin" class="num" label="Priority" title="Animation priority (0-4). 4 overrides most AOs."></div>
  </div>
  <div class="psr opts">
    <div id="ease_in_spin" class="num" label="Ease in" title="Seconds the animation blends in"></div>
    <div id="ease_out_spin" class="num" label="Out" title="Seconds the animation blends out"></div>
  </div>
  <div class="psr">
    <select id="hand_combo" class="field" title="Hand pose the animation asks for (fingers you did not key)">
      <option value="0">Hands: spread</option><option value="1">Hands: relaxed</option><option value="2">Hands: point</option>
      <option value="3">Hands: fist</option><option value="4">Hands: relaxed left</option><option value="5">Hands: point left</option>
      <option value="6">Hands: fist left</option><option value="7">Hands: relaxed right</option><option value="8">Hands: point right</option>
      <option value="9">Hands: fist right</option><option value="10">Hands: salute right</option><option value="11">Hands: typing</option>
      <option value="12">Hands: peace right</option><option value="13">Hands: palm right</option>
    </select>
    <div id="edited_only_check" class="ck on" act="tg" title="Key only the bones you edited in Pose Studio (and bones that move between keyframes); off keys every bone"><div class="toggle"><div class="knob"></div></div><span>Edited bones only</span></div>
  </div>
  <div class="psr">
    <div id="pelvis_pos_check" class="ck on" act="tg" title="Write pelvis position keys when the pelvis moves between keyframes or was edited"><div class="toggle"><div class="knob"></div></div><span>Pelvis position (when it moves)</span></div>
  </div>
  <div class="psr">
    <div id="preview_btn" class="pb" act="preview" title="Play the animation on the target locally (stop posing first)">Preview</div>
    <div id="stop_preview_btn" class="pb" act="stop_preview" title="End the preview">Stop</div>
    <div id="save_btn" class="pb" act="save" title="Write the animation to a .anim file (uploadable, playable as a local animation)">Save .anim...</div>
    <div id="upload_btn" class="pb" act="upload" title="Open the animation upload with this animation">Upload...</div>
  </div>
  <div class="psr">
    <div id="anim_name_field" class="field" title="Inventory name for Upload and play"><input id="anim_name" class="bare" type="text" maxlength="63" value="Pose Creator animation"/></div>
    <div id="upload_play_btn" class="pb" act="upload_play" title="Upload this animation to your inventory and play it on yourself in one go. When the upload costs L$, you are asked first (with the price). Stops posing yourself so the animation shows.">Upload and play</div>
    <div id="anim_ease_btn" class="pb" act="anim_ease" title="Pick a saved .anim file and write the Ease in / Ease out above into it. Only those two values change; the keys stay exactly as saved.">Set .anim ease...</div>
  </div>
  <div id="status_text" class="status"></div>
</div>
<wgrip/>
</div></body></rml>)rml";
}

#endif // SL_POSESTUDIODOCS_H
