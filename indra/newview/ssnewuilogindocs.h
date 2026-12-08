// #703 The login card's document (ssnewuilogincard.cpp, model "login"; the mockup's frames L1-L4). L1, once on a fresh
// install: the card 640 dp wide with the Modern and Classic tiles (the approved drawings, PNGs from the mockup's SVGs),
// Continue and a hint; the selected tile drives the backdrop as the segmented control does. L2-L4: over the whole
// window a backdrop (Modern: the account's last screen, lightly blurred under a vignette, drifting and following the
// pointer, with the Flow light over it -- five soft colour fields along the logo's diagonal -- or the Flow light alone
// over the base; Classic: the same, standing still); centred on it the kit's
// card, 380 dp wide: the title (the logo mark, a PNG, and the word), the saved-account chips (initials on the accent;
// right-click: Forget), Username, Password (Show, the Caps Lock tag, IME off), the local error under its field,
// Remember me, the Options fold (Grid, Start at with a typed region, Start in VR: a restart into VR, as the classic
// button), Log in, Create an account / Forgot password, then the foot:
// the Modern / Classic segmented control and Options. In the corners: the Menu button (top right, the login
// menu's items in a kit menu), the version (bottom left) and Quit (bottom right). Every label is the
// controller's (strings.xml); colours, corners and heights are the kit's.
// L3, one button: a saved account whose password is remembered shows no fields, only "Logging in as <name>" (the name
// and Change bring the fields back), Start at (out of the Options fold) and Log in (sslogin::oneButton).
// A certificate prompt at login is a step above every other (Task 5): the classic dialog's lines and its own choices,
// the safe one last and filled (Enter and Escape answer it, ssdialog::plan). The terms of service and a critical message show in a kit
// window over the dimmed card (#tlayer), around the classic floater's own page and controls (sspanellogincard.cpp).
// On a fresh install, after L1: "Coming from another viewer?", the first-run window's choices as tiles (Task 5).
// The panes sit in #panes, whose height follows a pane change (sslogin::paneHeight).
#pragma once

namespace SSNewUILoginDocs
{
inline constexpr const char* kLoginRml = R"rml(<rml><head><title>login</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; }
#lroot { position: absolute; left: 0; top: 0; right: 0; bottom: 0; } /* its opacity: the card's fade-in (sslogin::launch) */
#bd { position: absolute; left: 0; top: 0; right: 0; bottom: 0; background-color: $solid; overflow: hidden; }
/* the last screen: prepared blurred and dithered (ssnewuiloginblur.h), no filter here; it fades in when it arrives. Under
   Modern it drifts (#cam) and follows the pointer (#par), both transforms set by the card (sslogin::driftPose,
   sslogin::parallaxTarget). Over it the shade: the base as the demo's vignette (sslogin::shadeRcss). */
#bd #par, #bd #cam { position: absolute; left: 0; top: 0; right: 0; bottom: 0; }
#bd .snap { position: absolute; left: 0; top: 0; width: 100%; height: 100%; animation: 0.4s cubic-out loginSnapIn; }
@keyframes loginSnapIn { from { opacity: 0; } to { opacity: 1; } }
#bd .tint { position: absolute; left: 0; top: 0; right: 0; bottom: 0; decorator: radial-gradient(ellipse farthest-corner at 50% 45%, $base18 0%, $base61 55%, $basea8 100%); }
/* the Flow light: five fields, each a stretched radial gradient (its stops the blurred cone, sslogin::flowDecorator)
   in a box centred on the window, turned onto the logo's diagonal and moved along it by its transform (sslogin::flowField) */
#bd #flow { position: absolute; left: 0; top: 0; right: 0; bottom: 0; }
#bd .fld { position: absolute; }
#bd .dith { position: absolute; left: 0; top: 0; right: 0; bottom: 0; }
/* the card's middle scrolls on a small screen (1280x720 at UI scale 2 is 360 dp tall): #cwrap is at least the window's
   height and centres the card, clear of the corners (the status pill and Menu above, the version and Quit below) */
#centre { position: absolute; left: 0; top: 0; right: 0; bottom: 0; display: block; overflow-y: auto; }
#cwrap { display: flex; flex-direction: column; align-items: center; justify-content: center; min-height: 100%; box-sizing: border-box;
         padding: 52dp 16dp 40dp; }
#card { position: relative; width: 380dp; padding: 26dp 28dp 20dp; gap: 0; }
#card.wide { width: 640dp; }
#card.mid { width: 460dp; }
/* the panes: the card's height follows a pane change (sslogin::paneHeight: held, then to the new pane's, then auto) */
#panes { display: block; overflow: hidden; transition: height 0.2s cubic-out; }
/* Task 5: the first-run choice ("Coming from another viewer?"): the first-run window's choices as tiles with a radio,
   a viewer found on this computer tagged; under each its line of what it changes (the chosen one in full); the import
   switch where the window offers it; Skip and Continue; the help link */
#card .wlist { display: flex; flex-direction: column; gap: 6dp; margin: 6dp 0 14dp; }
#card .wtile { display: block; padding: 8dp 10dp; border: 1dp $border; border-radius: $radiusControl; cursor: pointer; }
#card .wtile:hover { border-color: $accent60; }
#card .wtile.on { border-color: $accent; background-color: $selected; }
#card .wtile .wt { display: flex; flex-direction: row; align-items: center; gap: 0; color: $text; }
#card .wtile .rdo { flex: 0 0 16dp; width: 16dp; height: 16dp; margin-right: 8dp;
                    decorator: radial-gradient(circle closest-side, $muted00 74%, $muted 82%, $muted 92%, $muted00 100%); }
#card .wtile.on .rdo { decorator: radial-gradient(circle closest-side, $accent00 30%, $accent 40%, $accent 92%, $accent00 100%); }
#card .wtile .wl { flex: 1 1 0; min-width: 0; font-weight: $weightStrong; }
#card .wtile .wfound { flex: 0 0 auto; margin-left: 8dp; padding: 1dp 8dp; line-height: 16dp; border-radius: $radiusPill; font-size: $fontCaption;
                       background-color: $selected; color: $accentText; }
#card .wtile .wd { display: block; margin: 3dp 0 0 24dp; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden;
                   text-overflow: ellipsis; }
#card .wtile.on .wd { white-space: normal; color: $text; }
#card .cmsg.wnote { margin: -8dp 0 14dp; font-size: $fontCaption; }
#card .links.wlinks { justify-content: center; }
#card .pane { display: flex; flex-direction: column; animation: 0.2s cubic-out loginPaneIn; } /* a step changing fades in */
#card .choose { display: flex; flex-direction: row; gap: 14dp; margin: 4dp 0 16dp; }
#card .tile { flex: 1 1 0; padding: 10dp; border: 1dp $border; border-radius: $radiusPanel; background-color: $hover; cursor: pointer; }
#card .tile:hover { border-color: $accent60; }
#card .tile.on { border-color: $accent; background-color: $selected; }
#card .tile .prev { display: block; width: 100%; height: 150dp; }
/* the radio: a ring drawn as a gradient (a 16 dp bordered box drew as a rounded square); on, the mockup's thick accent ring */
#card .tile .rdo { flex: 0 0 16dp; width: 16dp; height: 16dp; margin-right: 8dp;
                   decorator: radial-gradient(circle closest-side, $muted00 74%, $muted 82%, $muted 92%, $muted00 100%); }
#card .tile.on .rdo { decorator: radial-gradient(circle closest-side, $accent00 30%, $accent 40%, $accent 92%, $accent00 100%); }
#card .tile .tt { display: flex; flex-direction: row; align-items: center; gap: 0; margin: 10dp 2dp 2dp; font-size: $fontTitle;
                  font-weight: $weightStrong; color: $text; }
#card .tile .desc { display: block; margin: 0 2dp 2dp; font-size: $fontCaption; color: $muted; }
#card .hint { display: block; margin-top: 12dp; text-align: center; font-size: $fontCaption; color: $muted; }
#card .mark { display: flex; flex-direction: row; align-items: center; justify-content: center; gap: 8dp; margin-bottom: 20dp;
              font-size: $fontDisplay; font-weight: $weightStrong; color: $text; }
#card .mark .logo { flex: 0 0 22dp; width: 22dp; height: 16dp; margin-top: 1dp; } /* the logo's three strokes at the word's height */
#card .who { display: block; margin: -4dp 0 16dp; text-align: center; font-size: $fontBody; color: $muted; }
#card .who .nm { margin-left: 4dp; font-weight: $weightStrong; color: $text; cursor: pointer; }
#card .who .chg { margin-left: 8dp; font-size: $fontCaption; color: $best; cursor: pointer; }
#card .who .nm:hover, #card .who .chg:hover { text-decoration: underline; }
#card .fields { display: block; }
/* L7: the card turns into the login's progress: the account, the steps (done: the ok dot; now: an accent ring that
   breathes), the message of the day, the status on the busy button with its progress line, the interface and Cancel */
@keyframes loginPaneIn { from { opacity: 0; } to { opacity: 1; } }
@keyframes loginStepNow { from { opacity: 0.45; } to { opacity: 1; } }
#card .status { display: flex; flex-direction: column; gap: 9dp; margin: 0 0 16dp; }
#card .status .st { display: flex; flex-direction: row; align-items: center; gap: 10dp; color: $muted; }
#card .status .st.done, #card .status .st.now { color: $text; }
#card .status .si { width: 14dp; height: 14dp; flex: 0 0 14dp;
                    decorator: radial-gradient(circle closest-side, $border00 66%, $border 74%, $border 92%, $border00 100%); }
#card .status .done .si { decorator: radial-gradient(circle closest-side, $ok 90%, $ok00 100%); }
#card .status .now .si { decorator: radial-gradient(circle closest-side, $accent00 62%, $accent 70%, $accent 92%, $accent00 100%);
                         animation: 0.9s sine-in-out infinite alternate loginStepNow; }
#card .motd { display: block; margin: -6dp 0 14dp; font-size: $fontCaption; color: $muted; }
#card .nbtn.busy { position: relative; cursor: default; overflow: hidden; }
#card .nbtn.busy:hover { background-color: $accent; }
#card .nbtn.busy .bar { position: absolute; left: 0; bottom: 0; height: 2dp; background-color: $onAccent99; }
#card .foot .cancel { color: $text; cursor: pointer; }
/* L5: the two-factor code: Back, the title, the grid's text (an error after a refused code), six boxes over one input
   (typed or pasted: digits only, the sixth submits), Trust this computer when offered */
#card .back { display: block; margin: -6dp 0 12dp; font-size: $fontBody; color: $muted; cursor: pointer; }
#card .back:hover { color: $text; }
#card .ttl { display: block; margin: 0 0 4dp; font-size: $fontTitle; font-weight: $weightStrong; color: $text; }
#card .cmsg { display: block; margin: 0 0 14dp; font-size: $fontBody; color: $muted; }
#card .cmsg.err { color: $bad; }
#card .code { position: relative; display: flex; flex-direction: row; justify-content: center; gap: 8dp; margin: 4dp 0 16dp; }
#card .code .box { width: 42dp; height: 50dp; line-height: 48dp; box-sizing: border-box; text-align: center; border-radius: 9dp;
                   border: 1dp $border; background-color: $field; font-size: $fontDisplay; font-weight: $weightStrong; color: $text; }
#card .code .box.gap { margin-left: 6dp; }
#card .code .box.focus { border-color: $accent; }
#card .code .codein { position: absolute; left: 0; top: 0; right: 0; bottom: 0; opacity: 0; }
#card .nbtn.off { opacity: 0.45; cursor: default; }
#card .nbtn.accent.off:hover { background-color: $accent; }
/* Task 5: a certificate prompt (above every step): the classic dialog's first line, its reason, the server, the
   certificate's lines (subject, issuer, validity, the SHA1 fingerprint; the rest folded), the question, then its own
   choices as a dialog's foot (ssdialog::plan): the risky one plain in the bad colour, the safe one last, filled (Enter
   and Escape) */
#card .chost { display: flex; flex-direction: row; gap: 8dp; margin: 2dp 0 14dp; font-size: $fontCaption; color: $muted; }
#card .chost .v { color: $text; word-break: break-word; }
#card .cinfo { display: block; margin-bottom: 14dp; }
#card .certbox { display: block; max-height: 230dp; overflow-y: auto; padding: 6dp 10dp; border: 1dp $border; border-radius: $radiusPanel;
                 background-color: $field; }
#card .certrow { display: flex; flex-direction: row; gap: 10dp; padding: 4dp 0; font-size: $fontCaption; }
#card .certrow .k { flex: 0 0 104dp; color: $muted; }
#card .certrow .v { flex: 1 1 0; min-width: 0; color: $text; word-break: break-word; }
#card .certfold { display: block; margin-top: 6dp; font-size: $fontCaption; color: $best; cursor: pointer; }
#card .cq { display: block; margin: 0 0 14dp; color: $text; }
/* a step's foot: the kit's buttons at the right, the primary last (the dialog rule) */
#card .cbtns { display: flex; flex-direction: row; justify-content: flex-end; align-items: center; gap: 8dp; }
#card .nbtn.bad { color: $bad; }
/* L6: the grids: the list (the current one marked, Remove on added ones), Add by login address under it */
#card .glist { display: block; margin: 0 0 14dp; border: 1dp $border; border-radius: $radiusPanel; overflow: hidden; }
#card .grow { display: flex; flex-direction: row; align-items: center; gap: 10dp; padding: 9dp 12dp; border-top: 1dp $border; cursor: pointer; }
#card .grow:first-child { border-top-width: 0; }
#card .grow:hover { background-color: $hover; }
#card .grow.on { background-color: $selected; }
#card .grow .gn { flex: 1 1 0; min-width: 0; color: $text; }
#card .grow .gu { display: block; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
#card .grow .x { font-size: $fontCaption; color: $muted; }
#card .grow .x:hover { color: $bad; }
#card .row2 { display: flex; flex-direction: row; align-items: center; gap: 8dp; }
#card .row2 .field { flex: 1 1 0; margin-bottom: 0; }
#card .gmsg { margin-top: 8dp; }
/* folds (Options, the one-button rows <-> the fields): max-height from the content's measured height (the controller's
   sslogin::foldMax) and opacity, 200 ms ease-out; no transition until the card's first layout (.ready) */
#card .fold { overflow: hidden; opacity: 1; }
#card.ready .fold { transition: max-height opacity 0.2s cubic-out; }
#card .fold.shut { opacity: 0; }
#card .foldin { display: flex; flex-direction: column; }
#card .lbl { display: block; margin-bottom: 5dp; font-size: $fontCaption; color: $muted; }
/* the fields at the kit's row height ($rowH, the confirm card's field), over the kit's 22 dp buttons (owner 2026-11-30) */
#card .field { display: flex; flex-direction: row; align-items: center; height: $rowH; line-height: 26dp; padding: 0 10dp; margin-bottom: 14dp;
               border: 1dp $border; border-radius: $radiusControl; }
#card .field.focus { border-color: $accent; }
#card .field.err { border-color: $bad; }
#card .field input.bare { flex: 1 1 0; height: 26dp; line-height: 26dp; }
#card .field .end { flex: 0 0 auto; margin-left: 8dp; font-size: $fontCaption; color: $muted; cursor: pointer; }
#card .field .end:hover { color: $text; }
#card .field .caps { flex: 0 0 auto; margin-left: 8dp; padding: 1dp 6dp; line-height: 16dp; border-radius: $radiusSegment; font-size: $fontCaption;
                     background-color: $warn; color: $onAccent; }
#card select.field { display: block; width: 100%; height: $rowH; line-height: 26dp; padding: 0 10dp; }
#card select.field selectarrow { margin-top: 8dp; } /* (the kit's arrow sits for a 22 dp select: centred in 28 dp) */
#card .errmsg { display: block; margin: -8dp 0 14dp; font-size: $fontCaption; color: $bad; }
#card .check { display: flex; flex-direction: row; align-items: center; gap: 8dp; margin: -2dp 0 16dp; color: $text; cursor: pointer; }
#card .check .hint { flex: 1 1 0; text-align: right; font-size: $fontCaption; color: $muted; }
/* the buttons are the kit's (.nbtn, $controlH, owner 2026-11-30: no taller login exception); a step's one action (Log in,
   Continue) spans the card */
#card .nbtn { text-align: center; }
#card .nbtn.whole { display: block; width: 100%; }
#card .links { display: flex; flex-direction: row; justify-content: space-between; margin-top: 14dp; font-size: $fontCaption; color: $best; }
#card .links span { cursor: pointer; }
#card .sep { display: block; height: 1dp; margin: 16dp -28dp 12dp; background-color: $border; }
#card .foot { display: flex; flex-direction: row; align-items: center; justify-content: space-between; font-size: $fontCaption; color: $muted; }
#card .foot .segmented { width: 170dp; }
#card .disc { color: $text; cursor: pointer; }
#card .opts { display: block; padding: 12dp 12dp 2dp; margin-bottom: 14dp; border: 1dp $border; border-radius: $radiusPanel; background-color: $field; }
#card .manage { display: block; margin: -8dp 0 12dp; font-size: $fontCaption; color: $best; cursor: pointer; }
#card .vr { display: flex; flex-direction: row; align-items: center; margin: -2dp 0 16dp; color: $best; cursor: pointer; }
#card .vr .hint { flex: 1 1 0; text-align: right; font-size: $fontCaption; color: $muted; }
#card .accts { display: flex; flex-direction: row; justify-content: center; gap: 10dp; margin-bottom: 18dp; }
#card .acct { width: 96dp; padding: 10dp 6dp 8dp; border-radius: $radiusControl; border: 1dp transparent; text-align: center;
              font-size: $fontCaption; color: $muted; cursor: pointer; }
#card .acct:hover { background-color: $hover; }
#card .acct.on { background-color: $selected; border-color: $accent60; color: $text; }
#card .acct .av { display: block; position: relative; width: 46dp; height: 46dp; margin: 0 auto 6dp; border-radius: 23dp; line-height: 46dp; text-align: center;
                  font-size: $fontTitle; font-weight: $weightStrong; color: $onAccent;
                  decorator: radial-gradient(circle farthest-corner, $accent 0%, $best 100%); }
#card .acct .av.add { decorator: none; box-sizing: border-box; line-height: 44dp; border: 1dp $border; color: $muted; }
#card .acct .av .pic { position: absolute; left: 0; top: 0; width: 46dp; height: 46dp; } /* the cached picture, over the initials */
#card .acct .nm { display: block; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.corner { position: absolute; font-size: $fontCaption; color: $muted; }
#ver { left: 18dp; bottom: 14dp; }
#quit { right: 18dp; bottom: 14dp; cursor: pointer; }
#quit:hover, #mbtn:hover { color: $text; }
#mbtn { right: 18dp; top: 16dp; padding: 4dp 12dp; border-radius: $radiusPill; background-color: $surface; border: 1dp $border; color: $text; cursor: pointer; }
/* the Menu: the new interface's actions menu (ssnewuistatusdocs.h smenu): a tick column, the label, the key hint, a
   chevron on a submenu's row; the submenu (Help, Develop) beside it, to its left (the Menu sits at the right edge) */
#lmenu { right: 18dp; top: 46dp; width: 290dp; box-sizing: border-box; }
#lfly { right: 312dp; width: 260dp; box-sizing: border-box; overflow-y: auto; }
#lmenu .opt, #lfly .opt { height: $rowH; gap: 10dp; white-space: nowrap; }
#lmenu .opt.open { background-color: $hover; }
.mk { width: 14dp; height: 14dp; flex: 0 0 14dp; }
.atick { width: 13dp; height: 13dp; decorator: llimage(NewUI_Check_Icon solid); image-color: $accent; }
.achev { width: 12dp; height: 12dp; flex: 0 0 12dp; margin-left: auto; decorator: llimage(NewUI_ChevronRight_Icon solid); image-color: $muted; }
#lmenu .label, #lfly .label { flex: 1 1 0; min-width: 0; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
#lfly .mhd { display: block; height: 24dp; line-height: 24dp; padding: 0 8dp; font-size: $fontCaption; color: $muted; }
#catch { position: absolute; left: 0; top: 0; right: 0; bottom: 0; }
/* the grid status pill (top left): a dot and its words, never the dot alone; a click opens the status page */
#gstat { left: 18dp; top: 16dp; display: flex; flex-direction: row; align-items: center; gap: 8dp; padding: 4dp 12dp;
         border-radius: $radiusPill; background-color: $surface; border: 1dp $border; color: $text; cursor: pointer; }
#gstat .dot { width: 8dp; height: 8dp; flex: 0 0 8dp; decorator: radial-gradient(circle closest-side, $ok 80%, $ok00 100%); }
#gstat .dot.warn { decorator: radial-gradient(circle closest-side, $warn 80%, $warn00 100%); }
/* a classic prompt over the card (a certificate, the terms, a critical message): the card dims behind it */
#dim { position: absolute; left: 0; top: 0; right: 0; bottom: 0; background-color: $scrim; opacity: 0; pointer-events: none; transition: opacity 0.2s cubic-out; }
#dim.on { opacity: 1; pointer-events: auto; }
/* Task 5: the terms of service / a critical message in the kit's window anatomy over the dimmed card: the header (title,
   close), the heading, the page's place (the floater's own browser is drawn over #tpagein; a critical message's text is
   the card's), the agreement, Cancel and Continue. The floater's own controls lie, undrawn, where these are drawn, and
   take the clicks and keys (the card follows their state: enabled, checked, hover, focus). No box shadow (the kit's
   rule): a soft edge of three rings of the base colour. */
#tlayer { position: absolute; left: 0; top: 0; right: 0; bottom: 0; display: flex; align-items: center; justify-content: center; }
#tbox { position: relative; width: 600dp; height: 540dp; max-width: 94%; max-height: 92%; }
#tbox .tsh { position: absolute; border-radius: $radiusPanel; }
#tbox .t1 { left: -1dp; right: -1dp; top: 0dp; bottom: -3dp; background-color: $base40; }
#tbox .t2 { left: -3dp; right: -3dp; top: 1dp; bottom: -7dp; background-color: $base26; }
#tbox .t3 { left: -6dp; right: -6dp; top: 2dp; bottom: -12dp; background-color: $base14; }
#twin { position: absolute; left: 0; top: 0; right: 0; bottom: 0; display: flex; flex-direction: column; box-sizing: border-box;
        background-color: $solidRaised; border: 1dp $borderStrong; border-radius: $radiusPanel; } /* opaque: no card through it */
#twin .wtitle { color: $text; }
#twin .wbtn.hov { background-color: $hover; }
#twin .wbtn.hov .ic-x { image-color: $text; }
#twin .tbody { flex: 1 1 0; min-height: 0; display: flex; flex-direction: column; gap: 12dp; padding: 10dp 12dp 12dp; } /* the title's inset */
#twin .thead { display: block; flex: 0 0 auto; line-height: 19dp; color: $text; }
#twin .tpage { position: relative; flex: 1 1 0; min-height: 120dp; border: 1dp $border; border-radius: $radiusControl; background-color: $field; }
#twin .tpagein { position: absolute; left: 2dp; top: 2dp; right: 2dp; bottom: 2dp; }
#twin .tmsg { position: absolute; left: 0; top: 0; right: 0; bottom: 0; overflow-y: auto; padding: 10dp 12dp; white-space: pre-wrap;
              word-break: break-word; line-height: 19dp; color: $text; }
#twin .tagree { display: flex; flex-direction: row; align-items: flex-start; gap: 10dp; flex: 0 0 auto; line-height: 18dp; color: $text; }
#twin .tagree.off { opacity: 0.45; }
#twin .tchk { flex: 0 0 18dp; width: 18dp; height: 18dp; margin-top: 1dp; box-sizing: border-box; border: 1dp $borderStrong;
              border-radius: $radiusSegment; background-color: $field; }
#twin .tchk.hov { border-color: $accent; }
#twin .tchk.foc { border: 2dp $accent; }
#twin .tchk.on { background-color: $accent; border-color: $accent; }
#twin .tchk .atick { margin: 2dp; image-color: $onAccent; }
#twin .tfoot { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 auto; }
#twin .tfoot .gap { flex: 1 1 0; }
#twin .tfoot .nbtn { min-width: 64dp; text-align: center; }
#twin .tfoot .nbtn.hov { background-color: $pressed; }
#twin .tfoot .nbtn.accent.hov { background-color: $accentText; }
#twin .tfoot .nbtn.foc { border-color: $text; }
#twin .tfoot .nbtn.off { opacity: 0.45; }
</style></head><body><div data-model="login"><div id="lroot" data-style-opacity="reveal">
<div id="bd">
  <div id="par" data-if="snap" data-style-transform="parT"><div id="cam" data-style-transform="camT"><img class="snap" data-attr-src="snapshot"/></div></div>
  <div class="tint" data-if="snap"></div>
  <div id="flow">
    <div class="fld" data-style-left="flL" data-style-top="flT" data-style-width="flW" data-style-height="flH" data-style-decorator="fd0" data-style-transform="ft0" data-style-opacity="fo0"></div>
    <div class="fld" data-style-left="flL" data-style-top="flT" data-style-width="flW" data-style-height="flH" data-style-decorator="fd1" data-style-transform="ft1" data-style-opacity="fo1"></div>
    <div class="fld" data-style-left="flL" data-style-top="flT" data-style-width="flW" data-style-height="flH" data-style-decorator="fd2" data-style-transform="ft2" data-style-opacity="fo2"></div>
    <div class="fld" data-style-left="flL" data-style-top="flT" data-style-width="flW" data-style-height="flH" data-style-decorator="fd3" data-style-transform="ft3" data-style-opacity="fo3"></div>
    <div class="fld" data-style-left="flL" data-style-top="flT" data-style-width="flW" data-style-height="flH" data-style-decorator="fd4" data-style-transform="ft4" data-style-opacity="fo4"></div>
  </div>
  <div class="dith" data-style-decorator="dither"></div>
</div>
<div id="centre"><div id="cwrap"><div id="card" class="ncard" data-class-wide="chooser &amp;&amp; !welcome" data-class-mid="welcome" data-class-ready="foldReady">
<div id="panes" data-style-height="panesH">
<div class="pane prog" data-if="cert">
  <div class="mark"><img class="logo" data-if="hasMark" data-attr-src="markSrc"/><span>{{lTitle}}</span></div>
  <div class="ttl">{{cHead}}</div>
  <div class="cmsg err" data-if="cReason != ''">{{cReason}}</div>
  <div class="chost" data-if="cHost != ''"><span class="k">{{lCertServer}}</span><span class="v">{{cHost}}</span></div>
  <div class="cinfo" data-if="cRows.size &gt; 0">
    <label class="lbl">{{lCertInfo}}</label>
    <div class="certbox">
      <div class="certrow" data-for="r : cRows"><span class="k">{{r.label}}</span><span class="v">{{r.value}}</span></div>
      <div data-if="certMoreOpen"><div class="certrow" data-for="r : cMore"><span class="k">{{r.label}}</span><span class="v">{{r.value}}</span></div></div>
    </div>
    <div class="certfold" data-if="cMore.size &gt; 0" data-event-click="certMore()">{{certMoreLabel}}</div>
  </div>
  <div class="cq" data-if="cQuestion != ''">{{cQuestion}}</div>
  <div class="cbtns"><div class="nbtn" data-for="c : certChoices" data-class-accent="it_index == certKey" data-class-bad="!c.safe" data-event-click="certPick(it_index)">{{c.label}}</div></div>
</div>
<div class="pane prog" data-if="mfa &amp;&amp; !cert">
  <div class="mark"><img class="logo" data-if="hasMark" data-attr-src="markSrc"/><span>{{lTitle}}</span></div>
  <div class="back" data-event-click="codeBack()">&#x2039; {{lBack}}</div>
  <div class="ttl">{{lCodeTitle}}</div>
  <div class="cmsg" data-class-err="mfaErr">{{mfaMsg}}</div>
  <div class="code">
    <div class="box" data-for="b : mfaBoxes" data-class-focus="it_index == mfaFocus" data-class-gap="it_index == 3">{{b}}</div>
    <input id="lmfa" class="codein" type="text" maxlength="24" data-value="mfaCode" data-event-keydown="key()"/>
  </div>
  <div class="check" data-if="mfaTrustShown" data-event-click="codeTrust()"><div class="toggle" data-class-on="mfaTrust"><div class="knob"></div></div><span>{{lTrust}}</span></div>
  <div class="nbtn accent whole" data-class-off="!mfaReady" data-event-click="codeGo()">{{lContinue}}</div>
</div>
<div class="pane prog" data-if="gridStep &amp;&amp; !mfa &amp;&amp; !progress &amp;&amp; !cert">
  <div class="mark"><img class="logo" data-if="hasMark" data-attr-src="markSrc"/><span>{{lTitle}}</span></div>
  <div class="back" data-event-click="gridsBack()">&#x2039; {{lBack}}</div>
  <div class="ttl">{{lGrids}}</div>
  <div class="glist"><div class="grow" data-for="g : gridRows" data-class-on="g.on" data-event-click="gridPick(it_index)">
    <span class="gn">{{g.name}}<span class="gu">{{g.uri}}</span></span><span class="x" data-if="g.removable" data-event-click="gridRemove(it_index)">{{lRemove}}</span></div></div>
  <label class="lbl">{{lAddGrid}}</label>
  <div class="row2"><div class="field"><input id="lgrid" class="bare" type="text" maxlength="255" data-value="gridUri" data-attr-placeholder="lAddHint" data-event-keydown="key()"/></div>
    <div class="nbtn" data-class-off="!gridCanAdd" data-event-click="gridAdd()">{{lAdd2}}</div></div>
  <div class="cmsg gmsg" data-if="gridMsg != ''" data-class-err="gridErr">{{gridMsg}}</div>
</div>
<div class="pane prog" data-if="progress &amp;&amp; !mfa &amp;&amp; !cert">
  <div class="mark"><img class="logo" data-if="hasMark" data-attr-src="markSrc"/><span>{{lTitle}}</span></div>
  <div class="accts"><div class="acct on"><div class="av">{{pInitials}}<div class="pic" data-if="pHasPic" data-style-decorator="pPic"></div></div><span class="nm">{{pName}}</span></div></div>
  <div class="status"><div class="st" data-for="st : steps" data-class-done="st.state == 2" data-class-now="st.state == 1"><div class="si"></div><span>{{st.label}}</span></div></div>
  <div class="motd" data-if="pMotd != ''">{{pMotd}}</div>
  <div class="nbtn accent whole busy"><span>{{pText}}</span><div class="bar" data-style-width="pBar"></div></div>
  <div class="sep"></div>
  <div class="foot"><span>{{pIface}}</span><span class="cancel" data-if="pCancel" data-event-click="cancel()">{{pQuit ? lQuit : lCancel}}</span></div>
</div>
<div class="pane prog" data-if="welcome &amp;&amp; !cert &amp;&amp; !mfa &amp;&amp; !progress &amp;&amp; !gridStep">
  <div class="mark"><img class="logo" data-if="hasMark" data-attr-src="markSrc"/><span>{{lTitle}}</span></div>
  <div class="ttl">{{lWTitle}}</div>
  <div class="wlist"><div class="wtile" data-for="w : wTiles" data-class-on="it_index == wChosen" data-event-click="wPick(it_index)">
    <div class="wt"><div class="rdo"></div><span class="wl">{{w.label}}</span><span class="wfound" data-if="w.found">{{lWFound}}</span></div>
    <div class="wd">{{w.desc}}</div></div></div>
  <div class="check" data-if="wImportShown" data-event-click="wImport()"><div class="toggle" data-class-on="wImportOn"><div class="knob"></div></div><span>{{lWImport}}</span></div>
  <div class="cmsg wnote" data-if="wImportShown">{{wImportText}}</div>
  <div class="cbtns"><div class="nbtn" data-event-click="wSkip()">{{lWSkip}}</div><div class="nbtn accent" data-class-off="!wGoOn" data-event-click="wGo()">{{lWGo}}</div></div>
  <div class="links wlinks"><span data-event-click="wHelp()">{{lWHelp}}</span></div>
</div>
<div class="pane" data-if="chooser &amp;&amp; !welcome &amp;&amp; !progress &amp;&amp; !mfa &amp;&amp; !gridStep &amp;&amp; !cert">
  <div class="mark"><img class="logo" data-if="hasMark" data-attr-src="markSrc"/><span>{{lTitle}}</span></div>
  <div class="choose">
    <div class="tile" data-class-on="modern" data-event-click="choose(0)">
      <img class="prev" data-attr-src="prevModern"/>
      <div class="tt"><div class="rdo"></div><span>{{lModern}}</span></div>
      <div class="desc">{{lModernDesc}}</div></div>
    <div class="tile" data-class-on="!modern" data-event-click="choose(1)">
      <img class="prev" data-attr-src="prevClassic"/>
      <div class="tt"><div class="rdo"></div><span>{{lClassic}}</span></div>
      <div class="desc">{{lClassicDesc}}</div></div>
  </div>
  <div class="nbtn accent whole" data-event-click="chooserDone()">{{lContinue}}</div>
  <div class="hint">{{lChooseHint}}</div>
</div>
<div class="pane" data-if="!chooser &amp;&amp; !welcome &amp;&amp; !progress &amp;&amp; !mfa &amp;&amp; !gridStep &amp;&amp; !cert">
  <div class="mark"><img class="logo" data-if="hasMark" data-attr-src="markSrc"/><span>{{lTitle}}</span></div>
  <div class="accts" data-if="chips">
    <div class="acct" data-for="a : accounts" data-class-on="it_index == account" data-event-click="pickAccount(it_index)" data-event-mousedown="accountDown(it_index)">
      <div class="av">{{a.initials}}<div class="pic" data-if="a.hasPic" data-style-decorator="a.pic"></div></div><span class="nm">{{a.label}}</span></div>
    <div class="acct" data-class-on="account &lt; 0" data-event-click="pickAccount(-1)"><div class="av add">+</div><span class="nm">{{lAdd}}</span></div>
  </div>
  <div class="fold" data-class-shut="!one" data-style-max-height="foldOne"><div id="fold1in" class="foldin">
  <div class="who"><span>{{lAs}}</span><span class="nm" data-event-click="reveal()">{{name}}</span><span class="chg" data-event-click="reveal()">{{lChange}}</span></div>
  <label class="lbl" data-if="startsShown">{{lStartAt}}</label>
  <select class="field" data-if="startsShown" data-value="start" data-event-change="startChanged()"><option data-for="s : starts" data-attr-value="it_index">{{s}}</option></select>
  <div class="field" data-if="one &amp;&amp; regionShown"><input id="lregion" class="bare" type="text" maxlength="255" data-value="region" data-attr-placeholder="lRegion" data-event-keydown="key()"/></div>
  </div></div>
  <div class="fold" data-class-shut="one" data-style-max-height="foldFields"><div id="fold2in" class="foldin">
  <div class="fields">
  <label class="lbl">{{lUsername}}</label>
  <div class="field" data-class-err="nameErr" data-class-focus="nameFocused"><input id="lname" class="bare" type="text" maxlength="64" data-value="name" data-attr-placeholder="lUsername" data-event-keydown="key()" data-event-focus="nameFocus(true)" data-event-blur="nameFocus(false)"/></div>
  <div class="errmsg" data-if="nameErr">{{lNameErr}}</div>
  <label class="lbl">{{lPassword}}</label>
  <div class="field" data-class-err="passErr" data-class-focus="passFocused">
    <input id="lpass" class="bare" type="password" maxlength="16" data-if="!passShown" data-value="pass" data-attr-placeholder="passHint" data-event-keydown="key()" data-event-focus="passFocus(true)" data-event-blur="passFocus(false)"/>
    <input id="lpassv" class="bare" type="text" maxlength="16" data-if="passShown" data-value="pass" data-event-keydown="key()" data-event-focus="passFocus(true)" data-event-blur="passFocus(false)"/>
    <span class="caps" data-if="caps">{{lCaps}}</span>
    <span class="end" data-if="canShow" data-event-click="toggleShow()">{{showLabel}}</span>
  </div>
  <div class="errmsg" data-if="passErr">{{lPassErr}}</div>
  <div class="errmsg" data-if="errShown">{{error}}</div>
  <div class="check" data-event-click="toggleRemember()"><div class="toggle" data-class-on="remember"><div class="knob"></div></div><span>{{lRemember}}</span></div>
  </div>
  </div></div>
  <div class="fold" data-class-shut="!optionsOpen" data-style-max-height="foldOpts"><div id="fold3in" class="foldin">
  <div class="opts">
    <label class="lbl" data-if="gridShown">{{lGrid}}</label>
    <select class="field" data-if="gridShown" data-value="grid" data-event-change="gridChanged()"><option data-for="g : grids" data-attr-value="it_index">{{g}}</option></select>
    <div class="manage" data-if="gridShown" data-event-click="manageGrids()">{{lManageGrids}}</div>
    <label class="lbl" data-if="startsShown &amp;&amp; !one">{{lStartAt}}</label>
    <select class="field" data-if="startsShown &amp;&amp; !one" data-value="start" data-event-change="startChanged()"><option data-for="s : starts" data-attr-value="it_index">{{s}}</option></select>
    <div class="field" data-if="regionShown &amp;&amp; !one"><input id="lregion" class="bare" type="text" maxlength="255" data-value="region" data-attr-placeholder="lRegion" data-event-keydown="key()"/></div>
    <div class="vr" data-if="vrShown" data-event-click="startVr()"><span>{{lVr}}</span><span class="hint">{{lVrHint}}</span></div>
  </div>
  </div></div>
  <div class="nbtn accent whole" data-event-click="submit()">{{lLogIn}}</div>
  <div class="links" data-if="!one"><span data-event-click="createAccount()">{{lCreate}}</span><span data-event-click="forgot()">{{lForgot}}</span></div>
  <div class="sep"></div>
  <div class="foot">
    <div class="segmented"><div class="seg" data-class-on="modern" data-event-click="choose(0)">{{lModern}}</div><div class="seg" data-class-on="!modern" data-event-click="choose(1)">{{lClassic}}</div></div>
    <span class="disc" data-event-click="toggleOptions()">{{optionsLabel}}</span>
  </div>
</div>
</div>
</div></div></div>
<div id="gstat" class="corner" data-if="statusShown" data-event-click="openStatus()"><div class="dot" data-class-warn="!statusOk"></div><span>{{statusText}}</span></div>
<div id="ver" class="corner">{{version}}</div>
<div id="quit" class="corner" data-if="!progress" data-event-click="quit()">{{lQuit}}</div>
<div id="mbtn" class="corner" data-if="!progress" data-event-click="toggleMenu()">{{lMenu}}</div>
<div id="catch" data-if="menuOpen || chipMenu" data-event-click="closeMenus()"></div>
<div id="lmenu" class="popover menu" data-if="menuOpen">
  <div data-for="m : menu"><div class="sep" data-if="m.sep"></div>
    <div class="opt" data-if="!m.sep" data-class-off="!m.enabled" data-class-open="m.branch &amp;&amp; it_index == flyOf"
         data-event-mouseover="menuHover(it_index)" data-event-click="menuPick(it_index)">
      <div class="mk"><div class="atick" data-if="m.on"></div></div><div class="label">{{m.label}}</div>
      <div class="hk" data-if="m.keys != ''">{{m.keys}}</div><div class="achev" data-if="m.branch"></div></div></div>
</div>
<div id="lfly" class="popover menu" data-if="menuOpen &amp;&amp; flyOf >= 0" data-style-top="flyTop" data-style-max-height="flyMax">
  <div data-for="m : fly"><div class="sep" data-if="m.sep"></div><div class="mhd" data-if="m.head">{{m.label}}</div>
    <div class="opt" data-if="!m.sep &amp;&amp; !m.head" data-class-off="!m.enabled" data-event-click="flyPick(it_index)">
      <div class="mk"><div class="atick" data-if="m.on"></div></div><div class="label">{{m.label}}</div>
      <div class="hk" data-if="m.keys != ''">{{m.keys}}</div></div></div>
</div>
<div id="chipmenu" class="popover menu" data-if="chipMenu" data-style-left="chipMenuX" data-style-top="chipMenuY">
  <div class="opt bad" data-event-click="forgetAccount()"><span class="t">{{lForget}}</span></div>
</div>
<div id="dim" data-class-on="dim"></div>
<div id="tlayer" data-if="terms"><div id="tbox"><div class="tsh t3"></div><div class="tsh t2"></div><div class="tsh t1"></div>
<div id="twin">
  <div class="whead"><div class="wtitle"><span class="wtt">{{tTitle}}</span></div>
    <div id="tclose" class="wbtn" data-if="tClose" data-class-hov="tHover == 4"><div class="ic ic-x"></div></div></div>
  <div class="tbody">
    <div class="thead">{{tHeading}}</div>
    <div id="tpage" class="tpage" data-if="tPage || tCritical"><div id="tpagein" class="tpagein"></div>
      <div id="tmsg" class="tmsg" data-if="tCritical">{{tMessage}}</div></div>
    <div id="tagree" class="tagree" data-if="tAgreeShown" data-class-off="!tAgreeOn">
      <div id="tchk" class="tchk" data-class-on="tChecked" data-class-hov="tHover == 1" data-class-foc="tFocus == 1"><div class="atick" data-if="tChecked"></div></div>
      <span>{{tAgree}}</span></div>
    <div class="tfoot">
      <div class="gap"></div>
      <div id="tcancel" class="nbtn" data-if="tCancelShown" data-class-hov="tHover == 2" data-class-foc="tFocus == 2">{{tCancel}}</div>
      <div id="tgo" class="nbtn accent" data-class-off="!tGoOn" data-class-hov="tHover == 3 &amp;&amp; tGoOn" data-class-foc="tFocus == 3">{{tGo}}</div>
    </div>
  </div>
</div></div></div>
</div></div></body></rml>)rml";
}
