#pragma once
#include "ssnewuisettingsmodel.h"
#include "ssnewuiholds.h"
#include <set>
#include <string>
namespace sssettings
{
inline const char* css = R"rcss(
.settings-card { background-color:$solidRaised; border:1dp $border; border-radius:$radius; padding:12dp; box-sizing:border-box; min-width:0; }
.settings-card-head { display:flex; align-items:center; gap:8dp; min-height:26dp; }
.settings-card-head h2 { flex:1; font-size:$fontTitle; font-weight:bold; margin:0; }
.about-card { margin:10dp 0; width:100%; }
.about-copy { position:relative; margin-top:8dp; }
.about-measure, .about-text { font-family:Inter; font-size:$fontBody; line-height:20dp; white-space:pre-wrap; word-break:break-word; padding:0; border:0; }
.about-measure { visibility:hidden; width:100%; padding-bottom:20dp; }
.about-text { position:absolute; left:0; top:0; width:100%; height:100%; background-color:transparent; color:$text; overflow:hidden; caret-color:#00000000; }
.family-grid { display:flex; flex-wrap:wrap; gap:12dp; align-items:flex-start; padding:12dp 0; }
.family-card { flex:1 1 360dp; min-width:280dp; max-width:560dp; }
.family-card h2 { white-space:nowrap; }
.family-value { display:flex; align-items:center; height:34dp; line-height:34dp; font-size:$fontDisplay; font-weight:bold; white-space:nowrap; overflow:hidden; }
.family-value sllive { display:block; height:34dp; flex:1 1 0; min-width:0; }
.family-value sllive.paired { flex:0 0 150dp; }
.family-value .value-gap { flex:0 0 auto; padding:0 10dp 0 2dp; }
.family-value .value-first { color:$accent; }
.family-value .value-gap { color:$muted; }
.family-value .wait { color:$muted; }
.family-legend .key.wait { background-color:$muted; }
.family-value .vram, .family-value .up { color:$warn; }
.family-legend { display:flex; align-items:center; gap:6dp; height:20dp; white-space:nowrap; overflow:hidden; }
.family-legend .key { display:inline-block; width:12dp; height:3dp; background-color:$accent; margin-left:4dp; }
.family-legend .key.vram, .family-legend .key.up { background-color:$warn; }
.family-legend .key.spike-key { width:2dp; height:10dp; background-color:$bad; }
.family-axis { display:flex; justify-content:space-between; height:18dp; line-height:18dp; }
.family-time { position:relative; height:18dp; line-height:18dp; }
.family-time .family-now { position:absolute; left:0; top:0; white-space:nowrap; }   /* moved by transform: no layout */
.family-plot { position:relative; height:130dp; width:100%; background-color:$field; overflow:hidden; border-bottom:1dp $borderStrong; }
.family-graph { position:absolute; left:0; top:0; right:0; bottom:0; display:block; pointer-events:none; }
.family-guide { position:absolute; left:0; right:0; height:1dp; background-color:$border; pointer-events:none; }
.family-validity { height:32dp; line-height:16dp; overflow:hidden; }
.family-extra { display:block; height:16dp; }
.family-time .time-left { display:block; width:80dp; height:18dp; }
.memory-breakdown { flex:3 1 640dp; min-width:280dp; }
.memory-columns { display:flex; flex-wrap:wrap; gap:24dp; padding-top:6dp; }
.memory-column { flex:1 1 380dp; min-width:280dp; }
.memory-heading { display:block; font-weight:bold; height:24dp; line-height:24dp; white-space:nowrap; overflow:hidden; }
.memory-row { display:flex; align-items:center; gap:10dp; height:22dp; line-height:22dp; }
.memory-name { display:block; flex:0 0 200dp; width:200dp; height:22dp; }
.memory-track { flex:1; min-width:40dp; height:8dp; background-color:$field; border-radius:2dp; }
.memory-bar { display:block; height:8dp; width:100%; background-color:$warn; border-radius:2dp; transform-origin:0 0; transform:scaleX(0); }   /* scaled, not resized: no layout */
.memory-bar.ram { background-color:$accent; }
.memory-size { display:block; flex:0 0 72dp; width:72dp; height:22dp; text-align:right; }
.memory-note { padding-top:4dp; line-height:16dp; }
.tuning-strip { display:flex; flex-wrap:wrap; align-items:center; gap:10dp; padding:10dp; margin-top:8dp; background-color:$solidRaised; border:1dp $border; border-radius:$radius; }
.tuning-strip input.field { width:75dp; }
.tuning-strip select { width:180dp; }
.tuning-strip .spacer { min-width:0; }
.gpu-tree { width:100%; margin:8dp 0; }
#activeGpuRows, #activeGpuEnvelopes { max-width:820dp; }
#activeGpuEnvelopes { display:block; height:16dp; }   /* values stay near their names on wide windows */
.gpu-tree-row { display:flex; align-items:center; height:27dp; line-height:27dp; border-bottom:1dp $border; gap:8dp; }
.gpu-tree-name { display:block; flex:1; min-width:0; height:27dp; }
.gpu-tree-value { display:block; width:90dp; height:27dp; text-align:right; flex:0 0 90dp; }
.gpu-tree-row .btn { height:24dp; width:24dp; padding:0; flex:0 0 24dp; }
.gpu-glyph { display:block; width:24dp; height:24dp; text-align:center; }
#debugPanel { display:flex; flex-direction:column; height:100%; min-height:300dp; }
.debug-toolbar { display:flex; flex-wrap:wrap; gap:8dp; align-items:center; padding:8dp 0; }
.debug-toolbar .field { flex:1; min-width:120dp; } .debug-toolbar select.field { flex:0 0 130dp; }
.debug-columns { display:flex; gap:12dp; flex:1; min-height:0; }
.debug-list { flex:0 0 42%; min-width:180dp; display:flex; flex-direction:column; border:1dp $border; border-radius:$radius; padding:4dp; }
#debugViewport { flex:1; min-height:0; overflow:hidden; }
.debug-key { display:flex; align-items:center; width:100%; height:25dp; min-height:25dp; box-sizing:border-box; padding:0 7dp; gap:6dp; cursor:pointer; }
.debug-key:hover { background-color:$hover; } .debug-key.selected { background-color:$selected; }
.debug-key .key-name { flex:1; min-width:0; white-space:nowrap; overflow:hidden; text-overflow:ellipsis; }
.debug-key .key-mark { width:12dp; flex:0 0 12dp; color:$accent; }
.debug-list-footer { display:flex; align-items:center; justify-content:space-between; height:27dp; flex:0 0 27dp; }
.debug-editor { flex:1; min-width:0; overflow-y:auto; }
.debug-name { font-size:$fontTitle; font-weight:bold; overflow:hidden; white-space:nowrap; text-overflow:ellipsis; min-height:23dp; }
.debug-description { padding:8dp 0; }
.debug-comment-text { white-space:pre-wrap; line-height:20dp; }
.debug-comment.folded { max-height:60dp; overflow:hidden; }   /* kDescriptionLines lines of .debug-comment-text */
.debug-more { display:inline-block; margin-top:4dp; line-height:20dp; }   /* colour: the kit's .link */
.debug-more:hover { text-decoration:underline; }
.debug-default { white-space:pre-wrap; word-break:break-word; color:$muted; padding:8dp 0; }
.debug-values { display:flex; flex-wrap:wrap; gap:8dp; padding:8dp 0; align-items:center; }
.debug-component { min-width:90dp; flex:1; }
.debug-component input { width:100%; }
.debug-apply-row { display:flex; align-items:center; gap:10dp; padding:6dp 0; min-height:34dp; }
.debug-apply-row .btn { flex:0 0 auto; border:1dp $border; }
.btn.debug-apply { tab-index:none; }
.btn.debug-apply.off { opacity:.45; cursor:default; }
.debug-pending { color:$warn; }
.debug-error { color:$bad; }
.debug-editor.pending .debug-component input.field, .debug-editor.pending #debugString, .debug-editor.pending #debugNotation { border-color:$warn; }
#debugString { width:100%; }
#debugNotation { width:100%; height:160dp; }
#debugRange { width:100%; }
#debugSwatch { width:50dp; height:26dp; border:1dp $borderStrong; }
input[type=checkbox] { width:16dp; height:16dp; border:1dp $borderStrong; border-radius:3dp; background-color:$field; }
input[type=checkbox]:checked { background-color:$accent; border-color:$accent; }
input:disabled { opacity:.5; }
/* Memory hold-backs (ssnewuiholds.h): a status strip, not a popup; notes beside held settings. */
.hold-banner { display:block; margin:10dp 0 2dp; padding:8dp 12dp; background-color:$solidRaised; border:1dp $borderStrong; border-left:3dp $warn; border-radius:$radius; }
.hold-title { font-weight:bold; color:$warn; line-height:20dp; }
.hold-items { display:flex; flex-wrap:wrap; gap:6dp; padding:6dp 0 2dp; }
.hold-item { height:auto; min-height:24dp; line-height:18dp; padding:2dp 8dp; border:1dp $border; background-color:$chip; white-space:nowrap; }
.hold-item.plain { display:inline-block; border-radius:$radius; }
.hold-item.restoring { color:$muted; }
.hold-caption { padding-top:2dp; line-height:16dp; }
.held-mark { color:$warn; }
.pref-row.held .pref-label .caption { white-space:normal; }
.feature-label { flex:1 1 0; min-width:0; }
.feature-label .caption { white-space:normal; }
#prefsHolds { flex:0 0 auto; padding:0 16dp; }
.hold-list { padding:4dp 0 10dp; margin-bottom:8dp; border-bottom:1dp $border; }
.hold-row { display:flex; align-items:center; gap:10dp; min-height:22dp; line-height:18dp; max-width:820dp; }   /* durations stay near their rows */
.hold-name { flex:0 0 200dp; overflow:hidden; white-space:nowrap; text-overflow:ellipsis; }
.hold-alert-items { line-height:20dp; padding-top:2dp; }
.hold-state { flex:0 1 240dp; min-width:0; color:$warn; overflow:hidden; white-space:nowrap; text-overflow:ellipsis; }
.hold-row.restoring .hold-state { color:$muted; }
.hold-reason { flex:1 1 0; min-width:0; white-space:nowrap; overflow:hidden; text-overflow:ellipsis; }
.hold-time { display:block; flex:0 0 90dp; width:90dp; height:20dp; text-align:right; }
)rcss";
inline std::string document(const char* source)
{
    std::string result = source;
    auto at = result.find("</style>");
    if (at != std::string::npos)
        result.insert(at, css);
    return result;
}
// BACKGROUND PAUSE (BackgroundPauseRendering): the banner the page shows while rendering is paused
// -- on the last rendered frame, which is the image the window keeps until focus returns.
inline std::string pauseAlertShell()
{
    return "<div id=\"pauseAlert\" class=\"hold-banner\" role=\"status\" style=\"display:none;\"><div class=\"hold-title\">"
           "Paused (not focused)</div><div class=\"caption hold-caption\">Rendering is paused while another window has "
           "focus, so the image and these graphs hold still and the GPU is left to other programs. Click back into "
           "Slipstream to resume.</div></div>";
}
// #prefsRows' overflow for a dedicated area: Advanced / Debug scrolls its own virtual list, so the
// page does not ("hidden"); About and Performance scroll the page ("auto"). Set on EVERY dedicated
// entry: Debug -> Performance / About stays inside the dedicated path, where nothing else restores
// it, and the page kept Debug's "hidden" until a normal area was visited (the "page no longer
// scrolls, then suddenly does" report).
inline const char* rowsOverflow(const std::string& area)
{
    return area == "Debug settings" ? "hidden" : "auto";
}
inline std::string performanceShell(const std::string& monitor = "")
{
    std::string out;
    if (monitor.empty())
        out = R"rml(<div class="tuning-strip"><span>Auto tuning</span><input id="tuneOn" type="checkbox" data-event-change="tuneOn()"/><span>Target FPS</span><input id="tuneTarget" class="field" type="text" data-event-change="tuneTarget(ev.value)"/><select id="tuneStrategy" data-event-change="tuneStrategy(ev.value)"><option value="0">Avatars only</option><option value="1">Avatars and world</option><option value="2">World only</option></select><span class="spacer"></span><button class="btn" data-event-click="graphsPause()"><span id="pauseGraphsText">Pause graphs</span></button></div>)rml";
    else
        out = R"rml(<button class="btn" data-event-click="graphsPause()"><span id="pauseGraphsText">Pause graph</span></button>)rml";
    if (monitor.empty())
        out = pauseAlertShell() + ssholds::alertShell() + out;   // the pause / memory alerts sit above everything else
    out += "<div class=\"family-grid\">";
    for (const auto& f : families)
        if (monitor.empty() || monitor == f.id)
            out += graphCard(f, !monitor.empty());
    if (monitor.empty())
        out += memoryCard();   // beside the Memory graph when there is room
    out += "</div>";
    if (monitor.empty())
    {
        out += R"rml(<div class="settings-card gpu-tree"><div class="settings-card-head"><h2>GPU time by pass</h2><button class="btn" data-event-click="treeToggle(-1)"><span id="treeToggleText">Expand tree</span></button></div><div class="caption">Average GPU time per pass over recent frames, grouped by area; a group is the sum of the passes below it. Only passes that ran in the last 0.75 s are shown. The graphics and async compute queues run in parallel, so their totals are not added.</div><div id="activeGpuRows" style="display:none;"></div><div id="activeGpuEmpty" class="caption">Waiting for active timed passes</div><div id="activeGpuEnvelopesNote" class="caption" style="display:none;">)rml" + std::string(envelopesNote) + R"rml(</div><sllive id="activeGpuEnvelopes" class="caption envelopes"></sllive></div>)rml";
    }
    return out;
}
// DEBUG DESCRIPTION FOLD (owner r6): a long setting comment pushed the value controls down the
// editor card. It folds to kDescriptionLines lines; "Show more" opens that one description in
// place and "Show less" folds it again. Whether a comment is long is MEASURED -- its laid-out
// height against its own line height -- so the card's width and the font decide, not a character
// count. Half a line of slack: rounding is not a fourth line. Before layout (no line height) there
// is nothing to decide, so no fold and no link.
inline constexpr int kDescriptionLines = 3;
struct DescriptionFold
{
    bool folded = false;      // .debug-comment.folded: clamped to kDescriptionLines lines
    bool link = false;        // "Show more" / "Show less" shown
    const char* label = "";
};
inline DescriptionFold descriptionFold(float textHeight, float lineHeight, bool expanded)
{
    const bool longText = lineHeight > 0.f && textHeight > (float(kDescriptionLines) + .5f) * lineHeight;
    return { longText && !expanded, longText, expanded ? "Show less" : "Show more" };
}
// The descriptions the user opened, by setting identity (scope/name). Kept while the Debug page is
// open -- across selections, filters and a rebuilt document -- and cleared on leaving it.
struct DescriptionFolds
{
    std::set<std::string> open;
    bool expanded(const std::string& id) const { return open.count(id) > 0; }
    void toggle(const std::string& id)
    {
        if (!open.erase(id))
            open.insert(id);
    }
    void clear() { open.clear(); }
};
inline std::string debugShell()
{
    std::string out
        = R"rml(<div id="debugPanel"><div class="debug-toolbar"><input id="debugSearch" class="field" type="text" placeholder="Filter setting name or comment" data-event-change="debugQuery(ev.value)"/><select id="debugScope" class="field" data-event-change="debugScope(ev.value)"><option value="all">All settings</option><option value="base">Global</option><option value="account">Account</option><option value="skin">Skin</option></select><input id="debugNondefault" type="checkbox" data-event-change="debugNondefault()"/><span>Non-default only</span><span id="debugCount" class="caption">0 matches</span></div><div class="debug-columns"><div class="debug-list"><div id="debugViewport" role="listbox" aria-label="Debug settings" tabindex="0" data-event-mousescroll="debugScroll(ev.wheel_delta_y)">)rml";
    for (size_t i = 0; i < DebugIndex::visible; ++i)
        out += "<div id=\"debug-row-" + std::to_string(i) + "\" class=\"debug-key\" role=\"option\" data-event-click=\"debugSelect("
            + std::to_string(i) + ")\"><span id=\"debug-mark-" + std::to_string(i)
            + "\" class=\"key-mark\"> </span><span id=\"debug-name-" + std::to_string(i)
            + "\" class=\"key-name\"> </span></div>";
    out += R"rml(</div><div class="debug-list-footer"><button class="btn" data-event-click="debugScroll(-8)">Earlier</button><span id="debugPosition" class="caption"> </span><button class="btn" data-event-click="debugScroll(8)">Later</button></div></div><div class="settings-card debug-editor"><div id="debugName" class="debug-name">Select a setting</div><div id="debugType" class="caption"> </div><div class="debug-description"><div id="debugCommentFold" class="debug-comment"><div id="debugComment" class="debug-comment-text"> </div></div><span id="debugMore" class="link debug-more" role="button" aria-expanded="false" style="display:none;" data-event-click="debugMore()">Show more</span></div><div id="debugBoolean" class="debug-values"><input id="debugBool" type="checkbox" data-event-change="debugBool()"/><span id="debugBoolText"> </span></div><div id="debugNumbers" class="debug-values">)rml";
    for (int i = 0; i < 4; ++i)
        out += "<div id=\"debug-component-" + std::to_string(i)
            + "\" class=\"debug-component\"><span id=\"debug-component-label-" + std::to_string(i)
            + "\">Value</span><input id=\"debug-number-" + std::to_string(i)
            + "\" class=\"field\" type=\"text\" data-event-change=\"debugEdited()\"/></div>";
    out += R"rml(</div><input id="debugRange" class="range" type="range" data-event-change="debugRangeMoved(ev.value)" data-event-dragend="debugApply()" data-event-mouseup="debugApply()" data-event-keyup="debugApply()"/><input id="debugString" class="field" type="text" data-event-change="debugEdited()"/><textarea id="debugNotation" class="field" data-event-change="debugEdited()"></textarea><div id="debugApplyRow" class="debug-apply-row"><button id="debugApply" class="btn accent debug-apply off" disabled="disabled" data-event-click="debugApply()"><span>Apply</span></button><span id="debugPending" class="caption debug-pending"> </span></div><div id="debugSwatch"></div><div id="debugDefault" class="debug-default"> </div><button id="debugReset" class="btn" data-event-click="debugReset()">Reset to default</button><div id="debugError" class="caption"> </div></div></div></div>)rml";
    return out;
}
} // namespace sssettings
