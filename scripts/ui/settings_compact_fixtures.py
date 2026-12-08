#!/usr/bin/env python3
"""Standalone CPU samples of production compact Settings, pre-themed for read-only rendering."""
import argparse,json,os,re,subprocess
from pathlib import Path
import xml.etree.ElementTree as ET
from prefs_catalog import ROOT,CATALOG
from prefs_visual_fixtures import defaults

def state_lines():
    """C++ statements filling std::vector<State> s with the shipped defaults (inert fixtures)."""
    data=json.loads(CATALOG.read_text());global_values=defaults('settings.xml');account_values=defaults('settings_per_account.xml')
    q=lambda value:json.dumps(str(value),ensure_ascii=True)
    lines=[]
    for i,row in enumerate(data['controls']):
        values=account_values if row['scope']=='account' else global_values
        value=row['label'] if row['kind']=='text' else values.get(row['binding'],'false' if row['kind'] in ('check_box','button') else '0')
        lines += [f's[{i}].available=s[{i}].enabled=true;',f's[{i}].value={q(value)};',f's[{i}].label={q(row["label"])};',f's[{i}].checked={str(value.lower() in ("true","1")).lower()};',f's[{i}].resettable={str(bool(row["binding"]) and row["kind"]!="panel").lower()};']
        for field in ('minimum','maximum','increment'):
            if row[field]:lines.append(f's[{i}].{field}={float(row[field])}f;')
        for choice in row['choices']:
            lines.append('s[%d].choices.push_back({%s,%s,%s,-1,%s});'%(i,q(choice['label']),str(choice['enabled']).lower(),str(choice['value'].lower()==value.lower()).lower(),q(choice['value'])))
    return lines

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--out',type=Path,required=True);args=parser.parse_args()
    args.out.mkdir(parents=True,exist_ok=True)
    (args.out/'compact-states.inc').write_text('\n'.join(state_lines()))
    source=args.out/'compact-visual.cpp';source.write_text(r'''
#include "ssnewuiprefslayout.h"
#include "ssnewuiprefssearch.h"
#include "ssnewuiwindowdocs.h"
#include "ssnewuikitstyle.h"
#include <filesystem>
#include <fstream>
#include <regex>
using namespace ssprefs;
void replace(std::string& text,const std::string& from,const std::string& to){size_t at=0;while((at=text.find(from,at))!=std::string::npos){text.replace(at,from.size(),to);at+=to.size();}}
int main(int argc,char** argv){
 if(argc!=2)return 2;std::filesystem::path output=argv[1];
 for(int area=0;area<8;++area)for(int size=0;size<3;++size)for(bool light:{false,true})for(bool off:{false,true}){
  if(size==2&&(light||off))continue;
  if(area>=2&&(size!=0||light||off))continue;
  const bool graphics=area==0||area==3;
  std::vector<State>s(std::size(kPlacements));
#include "compact-states.inc"
  auto set=[&](const std::string& key,const std::string& value){for(size_t i=0;i<s.size();++i)if(settingId(kPlacements[i])==key){s[i].value=value;s[i].checked=numberValue(value)!=0;for(auto& choice:s[i].choices)choice.selected=choice.value==value;}};
  for(const auto& f:kFeatures)if(std::string(f.parent).find("Mute")==std::string::npos)set(f.parent,"1");
  set("RenderVKFrameGen","2");set("RenderShadowDetail","2");set("RenderVKSunShadows","2");set("RenderVKProjectorShadows","2");set("RenderVKRayTracing","true");set("RenderQualityPerformance","5");
  set("RenderVKGI",off?"0":"1");set("MuteAudio",off?"true":"false");
  GpuCostSnapshot costs;costs.running=true;costs.harvestAge=.2;costs.graphicsSpan=3.4;
  costs.passes={{"c_shadows",false,.30},{"g_ssao_half",false,.04},{"c_gi_trace",true,.28},{"c_defer_shadowsun",false,.30},{"c_vcloud_march",true,.90},{"c_defer_rtrefl_trace",false,3.6},{"c_projshadow",false,2.7},{"c_defer_shadow",false,.70},{"p_bloom",false,.3}};
  applyDependencies(kPlacements,s);applyCosts(kPlacements,s,costs);
  Filter f;f.area=graphics?"Graphics & Display":"Audio & Voice";f.tab=graphics?"Rendering":"Sound";
  if(area==2)f.tab="UI sounds";
  if(area==3){f.tab="Effects";f.query="Frame generation";}
  if(area==4){f.area="Chat & People";f.tab="Autoresponse";f.scope=Scope::Account;f.query="SlipstreamAutoresponse";}
  if(area==5){f.area="Performance + Statistics";f.tab="Controls";f.group="Auto tuning";}
  if(area==6){f.area="Network & Cache";f.tab="Caches";}
  if(area==7)f.tab="Voice";
  std::set<std::string>expanded={"gi","clouds","rt-reflections","audio-master","voice","voice-test"};
  const int width=size==1?3840:1920,height=size==1?2160:1080;
  const int panelWidth=size==2?840:width-80,panelHeight=height-80;
  std::string doc=SSNewUIWindowDocs::kPrefsRml;
  replace(doc,"<div id=\"prefsRows\" role=\"tabpanel\" aria-label=\"Selected settings collection\"></div>","<div id=\"prefsRows\" role=\"tabpanel\" aria-label=\"Selected settings collection\">"+compactBody(kPlacements,s,f,0,64,expanded,columnsFor(float(panelWidth-225)))+"</div>");
  replace(doc,"<div id=\"prefsGroups\" role=\"tablist\" aria-label=\"Settings collections\"></div>","<div id=\"prefsGroups\" role=\"tablist\" aria-label=\"Settings collections\">"+tabStrip(tabs(kPlacements,s.size(),f.area),f.tab)+"</div>");
  std::string sidebar;for(size_t i=0;i<std::size(kAreas);++i)sidebar+=button(kAreas[i],"",true,f.area==kAreas[i]?"on":"");
  replace(doc,"<div id=\"prefsSidebar\"></div>","<div id=\"prefsSidebar\">"+sidebar+"</div>");
  std::vector<Choice> presets={{"Default",true,false},{"Synthetic fixture setup",true,true}};
  replace(doc,"<div id=\"prefsPresets\" data-if=\"graphics\"></div>",graphics?"<div id=\"prefsPresets\">"+qualityArea(kPlacements,s,presets,"Synthetic fixture setup")+"</div>":"<div id=\"prefsPresets\" style=\"display:none;\"></div>");
  replace(doc,"{{heading}}",escape(f.area));
  replace(doc,"<span>Live costs Off</span>","<span>Live costs Shared</span>");
  replace(doc,"{{summary}}","SYNTHETIC CPU FIXTURE · badge values are illustrative, not measured · "+std::string(off?"parent off":"parent on"));
  replace(doc,"{{status}}","Inert fixture · original production renderer · no viewer model, settings or private logs read");
  replace(doc,"<whead/>","<div class=\"whead\"><span class=\"title\">Settings</span></div>");replace(doc,"<whead>","<div class=\"whead\"><span class=\"title\">Settings</span>");replace(doc,"</whead>","</div>");replace(doc,"<wgrip/>","");
  replace(doc,"data-model=\"prefs\"","id=\"mock\"");
  replace(doc,"<body class=\"window\">","<body class=\"window\" style=\"left:40dp;top:30dp;width:"+std::to_string(panelWidth)+"dp;height:"+std::to_string(panelHeight)+"dp;\">");
  const std::string matrixStem=std::string(graphics?"graphics":"sound")+"-"+(size==1?"4k":size==2?"narrow":"1080")+"-"+(light?"light":"dark")+"-"+(off?"off":"on");
  const char* extras[]={"sound-inline-actions","graphics-search-framegen","account-search-autoresponse","performance-auto-tuning","network-caches-actions","voice-devices-test"};
  const std::string stem=area<2?matrixStem:extras[area-2];
  if(!f.query.empty()){
   // The search results page (ssnewuiprefssearch.h) replaces the page while a query is on.
   SearchIndex index;index.build(kPlacements,s.size());
   const auto hits=resultRows(kPlacements,s,index,f.query,f.scope,false);
   std::string body=searchBody(kPlacements,s,hits,std::min(kSearchPage,hits.size()),columnsFor(float(panelWidth-225)),f.query,std::string(f.area)+" › "+f.tab);
   replace(doc,"id=\"prefsSearch\"","id=\"prefsSearch\" value=\""+escape(f.query)+"\"");
   doc=std::regex_replace(doc,std::regex("<div id=\"prefsGroups\" role=\"tablist\"[^>]*>[\\s\\S]*?</div><div id=\"prefsRows\""),"<div id=\"prefsGroups\" style=\"display:none;\"></div><div id=\"prefsRows\"");
   const auto at=doc.find("<div id=\"prefsRows\"");const auto end=doc.find("</div>\n </div></div>",at);
   if(at!=std::string::npos&&end!=std::string::npos)doc.replace(at,end-at,"<div id=\"prefsRows\" role=\"tabpanel\" aria-label=\"Search results\">"+body);
   replace(doc,"<div id=\"prefsPresets\">","<div id=\"prefsPresets\" style=\"display:none;\">");
   replace(doc,escape(f.area)+"</div><div class=\"caption\">","Search results</div><div class=\"caption\">");
  }
  doc=std::regex_replace(doc,std::regex(" data-(?:event-[a-z]+|class-[a-z]+|value|if)=\"[^\"]*\""),"");
  // Bake the production light/dark kit into the inert document. The existing
  // renderer's default dark wrapper is earlier in the cascade, so this wins.
  doc=SSNewUIKit::themed(doc.c_str(),SSNewUIKit::tokens(light?SSNewUIKit::Theme::Light:SSNewUIKit::Theme::Dark,false));
  const auto directory=output/(size==1?"4k":"1080");std::filesystem::create_directories(directory);
  std::ofstream(directory/(stem+".rml"))<<doc;
 }
}
''')
    executable=args.out/'compact-generator';env=dict(os.environ,TMPDIR=str(args.out))
    subprocess.run(['nice','-n','19',os.environ.get('CXX','c++'),'-std=c++17','-O0','-I'+str(ROOT/'indra/newview'),str(source),str(ROOT/'indra/newview/ssnewuikitstyle.cpp'),'-o',str(executable)],env=env,check=True)
    subprocess.run(['nice','-n','19',str(executable),str(args.out)],env=env,check=True)
    documents=list(args.out.glob('*/*.rml'))
    for path in documents:
        text=path.read_text();assert 'data-model=' not in text and 'data-event-' not in text and '{{' not in text;ET.fromstring(text)
    print('Compact Settings samples:',len(documents),'in',args.out)
if __name__=='__main__':main()
