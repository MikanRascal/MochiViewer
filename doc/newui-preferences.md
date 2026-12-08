# Native Settings

`UIRenderer=2` opens the Task atlas Settings window. The first visit opens
Graphics & Display and its actual settings immediately. The sidebar stays fixed;
every area has group headers and a real tab strip. `UINewPreferencesArea` remembers
sidebar selection in the per-account settings group after login. It is not global.
The window framework runs for Settings even when `UINewWindowsDev` is off; the
existing development gate still applies to Conversations, People and Inventory.

The floater registry's existing replacement hook handles Settings, Advanced
Graphics, Advanced camera and Proxy. Those entries select one native Settings
window. Main-tab deep links from volume/media, chat/privacy, graphics presets,
camera key help and controller links carry their original target to this route.
Classic behavior remains selected by the classic UI setting.

## Authority and transactions

`ssnewuiprefsadapter.cpp` keeps registry instances of the existing panels as
controllers, without showing their Settings windows. The Rml document supplies
layout. The original widget supplies live values, enabled/conditional state,
runtime choices, numeric conversion, validation, commit callback and side effects.
The narrow `SSNewUIPrefsAccess` friend exposes validation and original list/cell
preparation rather than assigning settings groups in a generic form handler.

Done runs the original main OK/apply/save flow. Proxy uses its original secure
credential callback; cancellation also restores its unbound credential fields.
Close/Escape uses the original Cancel flow. Destructive/custom actions keep their
existing confirmations and their existing transaction behavior. Color pickers,
preset tools, key-binding dialogs and other existing auxiliary tools retain their
controllers. Settings temporarily yields its document while a focused classic
tool is open, and resumes after that tool closes. It never opens classic
Settings as a fallback.

Keyboard-table selection retains the selected column and commits once. Controller
input selection and axis inversion run the original inspector/table callbacks.
The native controller editor captures gamepad input while being configured, as the
classic controller diagram does. Its inline list editor suppresses only the classic
selector popup; mapping, conflict handling, device options and validation stay in
the original panel. Audio lists run their existing mouse/prearrange callbacks on
the visible page, with explicit Refresh for later device changes; voice tuning
uses the existing initialise/refresh/cleanup lifecycle. Graphics effects follow
the existing graphics panel's state refresh.

## Search, defaults and restart requirements

Search has its own results page (`ssnewuiprefssearch.h`, owner report 2026-11-28). Typing
replaces the page content while a query is on; the area, tab and scroll of the page stay as
they were, so clearing the query or Esc returns to it. Every match is listed as the control it
has on its page, drawn by the same builders (`ssprefs::row`, `ownedActions`) with the same
callbacks, so edits apply, persist and run their side effects exactly as on the page. Results
are grouped by page / section; each group's header opens that page at its first result.
Matching covers the label, tooltip, page (tab) and section names, the setting key and the control
name, case-insensitive, every word somewhere; values are never searched (private response
text, credentials, paths). Ranking: exact label, label prefix (or the setting key itself), a
label word starting with the query, all words in the label, then in the page / section names,
then the key / control name, then the tooltip; outside the label a word shorter than three
letters must start a word. Read-only notes and statistics rank after every setting. A query
applies 0.12 s after typing stops (Enter at once); typing re-ranks a folded index and rebuilds
only the results container. Entering the page reads every placement once (as Changed needs);
later passes re-read only the shown rows, at most 60 before "Show more". Meta areas
(Performance, About, Debug, Report a problem) construct their controllers only when one of their
rows is shown. Matching Performance signals follow the settings (the explorer's search path).
Changed uses the same page (alone, or narrowing a query); the scope filter applies to both. An
empty result says so and where Esc returns. The command surface (Ctrl+K) lists the native pages,
sections and settings under the new interface and opens the window at the setting, scrolled
and highlighted (`reveal("setting:<placementKey>")`, `reveal("page:Area|Tab|Section")`).
The fixed sidebar keeps its
order. Changed is universal and compares the actual control variable against its
actual default, including feature-adjusted defaults. Scope filters use the
inventory's declared global/per-account group. Code-bound/server actions have no
invented default/reset marker. Passwords stay masked and are never included in
search.

Row reset invokes the same widget conversion/validation/commit path as an edit.
Graphics presets use the existing load/save/delete controllers and active-preset
state. Advanced Graphics is included in Graphics & Display. There is no separate
native Advanced Graphics window and no landing directory duplicating the sidebar.

Restart metadata is explicit in `scripts/ui/prefs_catalog.py`; inventory text hints
are not a restart database. Live fonts, upscalers, HDR and region-restart sounds do
not inherit a restart badge from nearby text. The pending summary compares against
values captured when the native framework starts, deduplicating repeated setting
placements. The projector shadow budget gets a restart badge only above its
startup atlas capacity; skin Apply keeps its existing restart flow. Proxy marks
its next-login/restart semantics. An unchanged value has no pending-restart marker.

## Coverage and validation

The imported options inventory/mapping/navigation data comes only from
`be3bbf3b211ac70f0a96e153c77843dd6308db79`. No production history from that branch
was imported. All **958 original placements and 656 keys** are retained, including
hidden/platform-specific widgets. The regular source audit has **959 placements and 657
keys**, including `SkyAutoAdjustLegacy`. Four custom interactive widgets omitted
by that audit are also explicitly retained: the building texture picker, two
building inventory drop targets, and the autoresponse inventory drop target.
The original native preferences catalog has **963 placements / 657 directly bound keys**. The Settings addendum extends it to **1,305 placements / 667 directly bound keys**, including 340 meta-window outputs/controls and two existing FPS-limit controls also reachable on the performance quick-settings page. All 170 placements in the frozen perfstats study have explicit destinations (the status bar itself stays in place).
Inventory drops run the original type/ownership/permission checks and callbacks;
the two building item choices and autoresponse item remain per-account. The
controller diagram's input selection uses the native input selector backed by the
original inspector; its stick and curve previews are read-only source widgets.
Duplicate source names have separate
occurrences, and filename-panel instance-name overrides are preserved. The main
and auxiliary OK/Cancel/search placements map to the native transaction/search
chrome. A bound layout panel remains a section whose existing child callbacks own
its code-bound setting.

Regenerate/check the catalog:

```sh
python3 scripts/ui/prefs_catalog.py
nice -n 19 python3 scripts/check/run.py --only newui-prefs --only newui-prefs-layout --only newui-metrics --only newui-kit --only newui-windows --only win-macros --only camera-rml
```

`newui-prefs` checks the current source against both frozen placement multiplicities
and frozen bound keys, and fails when an addition cannot be assigned unambiguously
to a group. Its small serial C++ fixture uses the production navigation, row
renderer and commit helper. It verifies all pages/areas, search, scope/default
filters, duplicate names, escaping, private-value exclusion, rejection rollback,
disabled edits, original callbacks and reset. At most 64 feature/control roots are shown per page; only expanded feature configurations add child controls.
Periodic polling changes markup/bindings only when their presentation changes.

Generate inert samples directly from the production document/row renderer:

```sh
nice -n 19 python3 scripts/ui/prefs_visual_fixtures.py --out /home/bryan/.cache/slipstream-build-tmp/prefs-impl/visual
python3 /home/bryan/.cache/slipstream-build-tmp/coordinator-software-render.py --rml-dir /home/bryan/.cache/slipstream-build-tmp/prefs-impl/visual/rml --out /home/bryan/Documents/git/slipstream/agents/prefs-impl-renders
```

The second command is the coordinator-provided, explicitly authorized read-only
execution seam for the existing standalone renderer. It forces llvmpipe; all
outputs go to the given owned directory. The samples are inert: no viewer model,
setting reads/writes, or event bindings. Values are shipped defaults and explicit
illustrative changes. No shared Rml lab source/loader change is needed.

These checks and images do not compile or exercise the viewer integration. Primary
owns viewer compilation and live interaction validation. No viewer, viewer-object,
GPU or test-box run is part of this task's fixture workflow.


## Performance and independent monitors (owner round 3)

Performance + Statistics now opens one stable page, with no side tabs, metric
picker or secondary search. Its top strip has only continuous auto tuning,
target FPS, tuning strategy and Pause/Resume. Existing tuner widgets still own
validation and commit callbacks. Five small graph cards show frame time/FPS,
main-thread CPU work, graphics GPU span, UDP in/out plus packet loss, and process
RAM/device VRAM. Each card has at most two labelled lines over up to 60 seconds.
A fixed or slowly adapting range keeps axes stable. The footer discloses actual
retained history; opening the window does not invent a measured past.

`ssnewuisettingspanels.cpp` mounts each page once. Text updates at 4 Hz and graph
transforms at 10 Hz change existing nodes. Every line uses 80 retained quads:
transform updates do not compile new line geometry. Timer badges in Graphics
also update retained text/class/tooltip, outside structural markup comparisons.
The base e16abcd954 geometry-pool coalescing remains untouched.

The GPU tree starts collapsed and lists only positive pass observations harvested
within 0.75 seconds. It has actual expandable queue/source-taxonomy descendants;
siblings sort by cost, and a group's sorting number is its largest child, never
a sum. Hover and keyboard focus freeze sibling identity/order while numbers
refresh. Runtime async/graphics queues stay separate. Source taxonomy does not
claim measured runtime inclusive nesting or critical-path impact. The narrow
capture seam stores the last positive harvest time under the existing mutex;
there are no new GPU queries. Legacy EMAs remain delayed and Partial, without
recording-frame IDs or exclusive/self time. Raw/disabled/stale data stays absent.

The existing recorder supplies original wall frames; existing LLTrace Count
producers supply UDP rates and the existing packet-loss Sample supplies percent.
UDP traffic excludes HTTP/CDN. Histories need renewable demand, expire with it,
and are bounded by 32,768 samples/300 seconds, with at most 96 demanded signals.
This holds about 60 seconds of original frames through 500 FPS. Source gaps stay
gaps. Slower gauges append fresh observations rather than duplicating wall frames.
Each card pops out exactly one graph family into an independent native monitor;
closing Settings preserves its sampling demand. Pause freezes only that display.
Monitors retain geometry and are not restored at login with empty history.

The old overview/metric rail, crosshairs, capture/lag/streaming/simulator subpages,
nearby/HUD lists and GPU-tree popout are absent from the normal Performance page.
Original arbitrary source controls and their callbacks remain reachable through
explicit universal Settings search; their frozen coverage is not silently removed.
The former metric-explorer implementation remains as a search compatibility path,
not the page shown when entering Performance.

## About and Debug (owner round 3)

About has content-height cards in order: version/support, Slipstream contributors,
Other viewers, Licences. The page is the only scrolling container. Selectable
read-only text uses an equal-font hidden measurement node; native textarea copy
and selection remain available, while a capture listener prevents mutations.
Copy, Update and Community keep the original controller actions. The removed
Alchemy supporters and Linden contributor lists remain removed.

Debug opens its own indexed editor without constructing the classic 4,000-row
combo. It caches a case-insensitive name/comment index on entry, filters it on
every input change and retains a fixed pool of 24 list rows (fewer shown in a
short viewport). Hidden controls stay hidden. Registry changes after login are
picked up on the next visit. Scopes and non-default filtering keep real variable
identity; each non-default key has a marker. Long names ellipsize with full-name
tooltips. Up/Down selects, Enter from search/list focuses the editor, and Escape
clears search before closing Settings.

The editor supports bool, signed/unsigned/F32 numbers, string, UUID, vector3/3d/4,
quaternion, rectangle, Color3/4 and LLSD notation. Numeric sliders use a live
widget's bounds when available, otherwise unambiguous explicitly authored XUI
bounds from `settings_round3_ranges.py`; unknown ranges are not guessed. Edits
use `LLControlVariable::setValue` and its validation/commit signals, and Reset
uses the original reset method. Unsigned values preserve their 32-bit pattern;
LLSD scalar strings use quoted notation so they round-trip. Rejected/incomplete
input does not report success. The type, comment and actual default stay visible.

## Global native dropdown contract

The kit styles every native select: field/value, chevron, native popup/options,
selection/hover and scrollbar. Popup width is at least the field width. RmlUi's
native unclipped viewport placement selects above/below as space permits.
The window key bridge handles Enter/Space/Alt-Down, Up/Down/Home/End and Escape
using the actual native select; the popup retains mouse/wheel behavior. A virtual
list's Enter reaches its editor instead of clicking the list container.

Round3 fixture generation and limitations are recorded in
[settings-round3.md](settings-round3.md). These checks do not establish viewer
compilation/linking or live integration; Primary owns those checks.

## Absorbed controllers and destinations

| Existing entry | Settings destination / authority |
| --- | --- |
| Performance / Statistics | Performance + Statistics; original tuner, controls, list actions and capture callbacks |
| Scene load statistics | Performance + Statistics graph families; additional source controls via universal search |
| Lag meter | Performance + Statistics; original diagnosis controls via universal search |
| About (`sl_about`) | About; version/system information first, copy/update/community action, credits and licences |
| Debug Settings | Advanced / Debug; retained index, original variable validation/default and all/base/account/skin filters |
| Report Bug / crash prompt | Report a problem (formerly Logs & Reports); original report form, attachment consent, screenshot preview, scrubbed payload, send/follow-up logic |
| Usage statistics | Report a problem / Usage statistics; original preview/consent/delete/field-guide callbacks |
| Graphics/network/cache preferences | Existing Graphics & Display and Network & Cache areas, using original callbacks and confirmation |
| Chat log paths and privacy | Existing Chat & People / Privacy & Safety groups; original account/server callbacks |

Reports initialise only when their area is opened or explicitly matched by a
search; opening Graphics does not collect diagnostics. Its asynchronous refresh
is shared without drawing the hidden floater. Screenshot preview leases the
existing resident viewer texture and releases its lease on replacement/close.
The preview is a card above the Report and Follow-up tabs' cards, shown while a screenshot is
attached, with a fixed 320 x 180 dp frame (`ssnewuiprefsreport.h`). The page asks for its picture on
every 0.25 s poll while it is shown: a picture uploads to the GPU only while it is asked for, and the
first ask comes before the capture is resident (owner report 2026-11-28: asked once, it never
appeared). The page rebuilds only when what it shows changes (taken, resident, Retake, the interface
box); while a report field is typed in, only the frame changes. The log has one `ReportBug` line per
shot: the preview available after N ms, or given up (not resident 10 s after the capture, or no
capture) and why. Render the page, and every settings section's tabs, with `scripts/ui/settings_logs_render.py` (1080p/4K,
scale 1/1.5, dark/light, scrolled through, with the lab's overlap audit in `overlaps.txt`).
Avatar/HUD actions retain transient selected identities through list refreshes
and validate their continued presence before invoking original custom actions.
No transient selection identities are serialized by the native adapter or included in implementation reports/fixtures.

World editors such as About Land, region debug console, object/script diagnostics,
transaction/conversation histories and abuse reporting remain separate: they
operate on world entities, server sessions, financial records or user content.
Camera, minimap, chat, inventory, avatar tools, preview/file/colour pickers and
preset dialogs keep their feature workflows. Quick preferences remains a compact
in-world shortcut surface. These are not viewer-meta information windows; they
do not open a duplicate classic Settings window. Existing log-folder/open-file
and cache actions retain their focused utility tools and confirmations.

Generate addendum samples with `scripts/ui/settings_visual_fixtures.py`, using
an owned `--out` directory, then pass its inert `rml` directory to the authorised
software-render seam above. Charts are explicitly synthetic fixtures, while
cards, tree, rows and window styles use production render functions. No private
logs or measured traces are read to construct visual samples. The dedicated
`newui-metrics` CPU check covers bounded history/demand, clock resets, measured
zero versus gaps, min/max preservation, frozen displays, registry roles,
original list indices and Settings routes. Syntax-only integration checks strip
PCH, dependency and all object/output flags. They emit no viewer objects.


LLTrace placement IDs retain distinct aggregation views of one producer, so
frame mean and frame median do not alias the latest sample. Definitions identify
the raw producer and the source window (20/200 closed periods by default, or its
XUI override). Count rates and event means use the existing periodic-recording
functions, with explicit mean/median sample views where requested. Other sample
signals expose the latest numeric sample; the classic bar's incidental rapid-change
text smoothing is not applied to that signal. Observation histories and retained
wall-frame populations remain separately labeled.

The registry audit also leaves `grid_status` and `help_browser` separate because
they browse remote service-status/documentation web content. `game_control_debug`
remains a focused live input probe so input can be observed with Settings closed.
Voice-session controls, upload previews, inventory-thumbnail helpers and world
script/region consoles retain their dedicated session/content workflows.


## Owner build finding: owning control pointers

The owner's real build of Option A base `abbe3bb7d6` rejected `auto*` for
`LLControlGroup::getControl`, whose declared return is `LLControlVariablePtr`
(`LLPointer<LLControlVariable>`). Settings now uses that explicit owning type,
matching the owner's test-tree correction. `LLUICtrl::getControlVariable` instead
declares `LLControlVariable*`, so raw-pointer deduction there is valid.

All added `auto*` sites since the assigned c152 test-tree base were audited against
actual API declarations, including LLHandle, floater/view/list accessors, the native
controllers and RmlUi getters; no further smart-pointer return mismatch was found.
The Preferences source guard rejects the original `auto* ...getControl(...)`
pattern while allowing the distinct raw-returning `getControlVariable` API.
Source/CPU checks and syntax-only validation do not establish viewer compilation
or link success. The earlier source-only READY report did not establish that
success; the owner remains responsible for the real viewer build.


## Compact Settings and real tabs (owner Addendum 2)

Top selectors are actual collections, with an active underline and tab/tabpanel
roles. Arrow keys, Home and End select tabs and keep focus; Tab enters the active
tab. Universal search and Changed show the results page across all areas (above). A
results header or a Ctrl+K result validates/selects its original source tab before
revealing/highlighting its setting. Original LLTabContainer validation/commit callbacks run once on a
source-page change; native collections remember original page/list selection.
Per-area native tab selection persists during the visit. Every non-chrome source
placement is reachable across the 46 native tabs; original search/transaction
chrome remains represented by native search/footer.

Groups use two lanes at ordinary wide/1080p sizes, three above 1800dp content
width, and one below 700dp. Cards pack short controls; paths, pickers and text use
the full card. Feature headers contain name, on/off, reset and expand; features
start collapsed. Expanded off features keep grey, disabled children. Original
hardware, server, account and controller disallows remain authoritative. Added
logical dependencies, including exact parent/child IDs and prerequisites, are
listed in [the compact contract](../design/prefs-impl/compact-contract.md).
That contract also lists all inline button ownership and setting/scope mappings.

Every source slider/spinner and the enumerated numeric quality/resolution/count/
multiplier controls use actual range inputs and value labels. Named algorithm,
device, permission and mode enums retain dropdowns. Graphics has a separate top
Quality & presets block: original graphics preset selector/load/save/delete and
master quality slider. The selector commits the existing preset-load controller;
it never writes a preset's individual settings itself. Sound Play/Reset, mute,
cache Browse/Default/Clear and other owned commands sit beside their actual
source widget. Whole-group actions remain specific, labelled buttons. Row scope
labels are removed; only per-account rows/headers carry a person icon and tooltip.
Scope filtering and restart/default behavior remain intact.

Cost badges copy existing recorder EMAs under its existing mutex. Opening Settings
only observes a running snapshot; Enable live costs explicitly requests the
existing timer collection. A feature off shows `off`; absent, stopped, raw-capture,
stale or ambiguous queue data shows `-`. Measured zero is a number. Thresholds and
setting associations come from one canonical table in `settings_layout.py` and its
generated C++ header. Each badge uses one observed scope or listed alternative,
never an inclusive parent plus children, unrelated phases or an async queue sum.
Hover names the actual chosen scope/queue and partial coverage. These observations
are not marginal setting cost or critical-path frame impact. Boundary IDs remain
unavailable, and the current snapshot exports no frame-generation duration.

Generate and render the current compact matrix (all source/output paths owned):

```sh
nice -n 19 python3 scripts/ui/settings_compact_fixtures.py --out /home/bryan/.cache/slipstream-build-tmp/prefs-impl/compact
nice -n 19 python3 scripts/ui/settings_compact_render.py --rml-dir /home/bryan/.cache/slipstream-build-tmp/prefs-impl/compact/1080 --out /home/bryan/Documents/git/slipstream/agents/prefs-impl-compact-renders/1080
nice -n 19 python3 scripts/ui/settings_compact_render.py --rml-dir /home/bryan/.cache/slipstream-build-tmp/prefs-impl/compact/4k --out /home/bryan/Documents/git/slipstream/agents/prefs-impl-compact-renders/4k --width 3840 --height 2160
```

The wrapper executes only the explicitly authorised existing standalone renderer
read-only; it does not build or write its reference tree. Inert documents contain
the owned production styles/render functions, pre-themed light or dark, a visible
`mock` root and no viewer model/events. The 16 required Graphics/Sound variants
cover 1080p/4K × light/dark × parent on/off. Additional samples cover narrow layout,
search selecting Effects, account markers, inline sound/cache actions, microphone
testing and performance tuning. Cost colours use explicitly synthetic numbers,
not invented measured history. `compact-review.json` records hashes/inspection.
