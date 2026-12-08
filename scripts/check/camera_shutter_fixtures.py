"""Generate bounded camera control samples from the ACTUAL camera document; no viewer dependencies."""
import argparse,re
from html.parser import HTMLParser
from pathlib import Path
class Part(HTMLParser):
    def __init__(self):super().__init__(convert_charrefs=False);self.depth=0;self.active=0;self.parts=[]
    def handle_starttag(self,tag,attrs):
        attrs=dict(attrs)
        if not self.active and attrs.get('id') in ('bar','tipwrap','help'):
            self.active=self.depth+1
        if self.active:self.parts.append(self.get_starttag_text())
        if tag not in ('input','br','img'):self.depth+=1
    def handle_startendtag(self,tag,attrs):
        if self.active:self.parts.append(self.get_starttag_text())
    def handle_endtag(self,tag):
        if tag in ('input','br','img'):return
        if self.active:self.parts.append('</'+tag+'>')
        self.depth-=1
        if self.depth<self.active:self.active=0
    def handle_data(self,data):
        if self.active:self.parts.append(data)
    def handle_entityref(self,name):
        if self.active:self.parts.append('&'+name+';')
def generate(root,out):
    source=(root/'indra/newview/sscameraview.cpp').read_text()
    raw=re.search(r'kCameraRml = R"rml\((.*?)\)rml"',source,re.S).group(1)
    css=raw[raw.index('<style>'):raw.index('</style>')+8]
    parser=Part();parser.feed(raw[raw.index('<body'):]);body=''.join(parser.parts)
    body=re.sub(r' data-[\w-]+="[^"]*"','',body)
    labels={'leaveLabel':'Leave','saveLabel':'Save to disk','sizeLabel':'1920 × 1080 · PNG','controlsLabel':'Controls','tip':'Take a photograph','tipWhat':'Click to capture. Hold to focus before releasing.','tipClick':'Capture','clickWord':'Click','tipLow':'','tipHigh':'','helpTitle':'Camera help','helpFooter':'Camera controls stay available.','changeKeysLabel':'Change keys'}
    body=re.sub(r'\{\{(.*?)\}\}',lambda m:labels.get(m[1],''),body)
    # Sample only the selected disk destination and help row, never invoke a live action.
    body=re.sub(r'<span ><ic name="(?:box|person|mail)"/></span>','',body)
    body=re.sub(r'<span><ic name="(?:box|person|mail)"/></span>','',body)
    out.mkdir(parents=True,exist_ok=True)
    for theme in ('dark','light'):
      for state in ('normal','hover','pressed','disabled','strip-tip','help'):
        sample=body.replace('id="tipwrap"','id="tipwrap" style="visibility: visible;"' if state in ('strip-tip','hover') else 'id="tipwrap"')
        if state!='help':sample=re.sub(r'<div id="help".*', '', sample,flags=re.S)
        extra='#tipwrap { left: 50%; margin-left: -210dp; }'
        if state=='strip-tip':extra+='#tipwrap { bottom: 96dp; } #control-fixture { position: absolute; bottom: 94dp; left: 25%; width: 50%; height: 70dp; background-color: $raised; pointer-events: auto; }'
        if state=='pressed':sample=sample.replace('id="shutter"','id="shutter" class="down"')
        if state=='disabled':sample=sample.replace('id="shutter"','id="shutter" class="disabled"')
        (out/f'camera-{state}-{theme}.rml').write_text('<rml><head>'+css+'<style>'+extra+'</style></head><body><div>'+sample+('<div id="control-fixture">Exposure · Focus · Lens · Lighting</div>' if state=='strip-tip' else '')+'</div></body></rml>')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--source-root',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args();generate(a.source_root,a.out)
