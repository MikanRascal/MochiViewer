// #703 The chat image preview's document (an image from a chat link; data model "imgprev",
// ssnewuiimagepreviewview.h; the controller ssnewuiimagepreview.cpp). The kit's window anatomy: <whead/> with
// the link's file name (or host) as the title, where it lives (Copy link, Upload to inventory, the placements,
// Open classic image preview) and close; the picture fitted in the window on a subtle checker (the llpicture
// decorator, ssnewuiimagegeometry.h); while it loads the kit's spinner, when it fails the kit's state with the
// reason; the footer (the kit's .wfoot, decision 26): the image's size and type, Save to disk, Open in browser (the
// accent, last); <wgrip/>.
// Layout only: colours and type are the kit's.
#pragma once

namespace SSNewUIImagePreviewDocs
{
inline constexpr const char* kImagePreviewRml = R"rml(<rml><head><title>image</title><style>
#ipbody { padding: 8dp 10dp 0 10dp; gap: 0; }
#ipwell { display: block; position: relative; flex: 1 1 0; min-height: 0; }
#ippic { position: absolute; left: 0; top: 0; right: 0; bottom: 0; color: $text; }
#ipstate { position: absolute; left: 0; top: 0; right: 0; bottom: 0; }
</style></head><body><div data-model="imgprev" class="wframe">
<whead/>
<div id="ipbody" class="wbody">
  <div id="ipwell" data-attr-title="url">
    <div id="ippic" data-if="ready" data-style-decorator="pic"></div>
    <div id="ipstate" class="nstate" data-if="!ready">
      <div class="nspin" data-if="loading"></div>
      <div class="nstateic" data-if="failed"></div>
      <span class="nst" data-if="loading">{{wLoading}}</span>
      <span class="nst" data-if="failed">{{wFailed}}</span>
      <span class="nsr" data-if="failed">{{reason}}</span>
    </div>
  </div>
</div>
<div class="wfoot">
  <span class="info">{{info}}</span>
  <div class="spacer"></div>
  <div id="ipsave" class="nbtn" data-if="web" data-class-off="!canSave" data-event-click="ipev('save')">{{wSave}}</div>
  <div id="ipopen" class="nbtn accent" data-if="web" data-event-click="ipev('open')">{{wOpen}}</div>
</div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUIImagePreviewDocs
