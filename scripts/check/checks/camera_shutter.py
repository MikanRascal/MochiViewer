"""Camera capture affordance must survive decorator refusal; help shares a foreground layer."""
from pathlib import Path
import re,sys
NAME='camera-shutter'
STAGE='source'
DESCRIPTION='camera shutter has independent ring/disc geometry and shared viewport-bounded foreground help'
GUARDS='A decorator-only invisible shutter, or camera hover/help being occluded by a later control bar.'
def run(ctx,result):
    root=Path(ctx.path('.'));source=(root/'indra/newview/sscameraview.cpp').read_text()
    raw=re.search(r'kCameraRml = R"rml\((.*?)\)rml"',source,re.S).group(1)
    normal=re.search(r'^#shutter \{([^}]*)\}',raw,re.M).group(1)
    if 'decorator:' in normal or 'border:' not in normal or 'height: 46dp' not in normal:result.fail('shutter must have independent visible fixed-size ring geometry')
    if '<div class="shutter-disc"></div>' not in raw or '#shutter.down .shutter-disc' not in raw or '#shutter.disabled' not in raw:result.fail('disc/pressed/disabled affordance missing')
    for id in ('tipwrap','help'):
        tag=re.search(r'<div[^>]*id="'+id+r'"[^>]*>',raw)
        if not tag or 'camera-help-layer' not in tag[0]:result.fail(id+' must use the common foreground layer')
    if '.camera-help-layer { z-index: 100;' not in raw or 'sscamera::fitHelpLayer(v.document, v.W, v.H, v.density * v.k)' not in source:result.fail('shared help stacking/viewport fit not wired')
    # Exercise the actual source extraction used by the software renderer, including new nested disc markup.
    sys.path.insert(0,str(root/'scripts/check'))
    try:
        from camera_shutter_fixtures import generate
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            out=Path(tmp);generate(root,out)
            files=list(out.glob('*.rml'))
            if len(files)!=12:result.fail('expected six states in both themes')
            if not all('id="shutter"' in p.read_text() and 'shutter-disc' in p.read_text() for p in files):result.fail('fixture lost the production shutter markup')
    finally:sys.path.pop(0)
    if not result.failures:result.summary='ring/disc and six-state source fixtures verified; both help surfaces share bounded foreground placement'
