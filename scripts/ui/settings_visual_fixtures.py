#!/usr/bin/env python3
"""Inert Settings samples using production cards/tree/rows and explicit synthetic histories."""
import argparse
import os
from pathlib import Path
import subprocess
import xml.etree.ElementTree as ET
from prefs_catalog import ROOT

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--out',type=Path,required=True);args=parser.parse_args()
    args.out.mkdir(parents=True,exist_ok=True)
    subprocess.run(['nice','-n','19','python3',str(ROOT/'scripts/ui/prefs_visual_fixtures.py'),'--out',str(args.out)],check=True)
    source=args.out/'settings-visual.cpp'
    source.write_text(r'''
#include "ssnewuiprefslayout.h"
#include "ssnewuimetricsview.h"
#include "ssnewuiwindowdocs.h"
#include <fstream>
#include <regex>
#include <filesystem>
using namespace ssprefs;
void replace(std::string& text,const std::string& from,const std::string& to) {
 size_t at=0;while((at=text.find(from,at))!=std::string::npos){text.replace(at,from.size(),to);at+=to.size();}
}
int main(int argc,char** argv){
 if(argc!=2)return 2;
 std::vector<State> s(std::size(kPlacements));
#include "visual-states.inc"
 for(size_t i=0;i<s.size();++i){
  const auto& p=kPlacements[i];
  if(std::string(p.owner)=="about"&&std::string(p.kind)=="text_editor"){
   s[i].enabled=false;s[i].readOnly=true;
   s[i].value=std::string(p.name)=="support_editor"?"INERT SYSTEM INFORMATION SAMPLE\nSlipstream — version, build and platform\nGraphics device and driver\nMemory, display, renderer and support information\nNo private account, machine or region data is read by this fixture.":"Public project credits and licence information are filled by the original About controller.\nInert sample only.";
  }
  if(std::string(p.owner)=="settings_debug"){
   if(std::string(p.name).find("val_")==0)s[i].visible=false;
   if(std::string(p.name)=="comment_text"){s[i].readOnly=true;s[i].enabled=false;s[i].value="Original setting description and original typed editor. Inert boolean example.";}
  }
  if(std::string(p.owner)=="report_bug"){
   if(std::string(p.name)=="summary")s[i].value="Example report summary — inert, no send action";
   if(std::string(p.name)=="description")s[i].value="Describe what happened. Original report validation and consent handle the live form.";
   if(std::string(p.name)=="system_info"||std::string(p.name)=="payload"){s[i].readOnly=true;s[i].enabled=false;s[i].value="System details and scrubbed diagnostics appear here only after opening Reports.\nNo local logs were read for this sample.";}
  }
 }
 std::filesystem::path output=argv[1];
 const char* scenes[]={"perf-overview","perf-gpu-search","perf-memory","perf-tuning","perf-quick-settings","monitor-vram","monitor-gpu-tree","about-system","report-composer","debug-settings"};
 for(size_t scene=0;scene<std::size(scenes);++scene){
  bool monitor=scene==5||scene==6;bool tree=scene==1||scene==6;
  Filter f;f.area=scene==7?"About":scene==8?"Logs & Reports":scene==9?"Advanced / Debug":"Performance + Statistics";
  std::string page=scene==3?"Auto tuning":scene==4?"Graphics quick settings":scene==2||scene==5?"Memory & VRAM":tree?"GPU passes":"Overview";
  f.group=scene==3||scene==4?page:scene==7?"Version and system":scene==8?"Report a problem":scene==9?"Internal settings":"__metric_page__";
  if(scene==9)for(size_t i=0;i<s.size();++i)if(std::string(kPlacements[i].name)=="setting_list")s[i].choices={{"Illustrative debug setting",true,true,0}};
  ssmetrics::Series samples;
  for(int i=0;i<=240;++i)samples.append({i*.25,scene==2||scene==5?4.2+std::sin(i*.06)*.3:14.+std::sin(i*.09)*2.+(i==133?24.:0.),i>165&&i<180?ssmetrics::Validity::Missing:ssmetrics::Validity::Valid,uint64_t(i)});
  ssmetrics::Definition d={"fixture",scene==2||scene==5?"Device allocation usage":"Wall frame time",page,scene==2||scene==5?"GiB":"ms","Explicitly synthetic fixture history — demonstrates production min/max reduction, gaps and crosshair. No measured history is invented or claimed.","CPU visual fixture"};
  d.id=(scene==2||scene==5)?"vram":scene==1?"gpu":"frame";
  if(scene==1)d.label="Graphics GPU span · EMA";
  ssmetrics::Reading r={{60,samples.samples.back().value,ssmetrics::Validity::Valid,0},.25,"Synthetic fixture values; not measurements"};
  std::string content;
  if(scene<3||scene==5)content=ssmetrics::toolbar(60,false,monitor)+(monitor?"":ssmetrics::picker({&d},0,d.id))+ssmetrics::card(&d,d.id,r,samples,60,60,95);
  if(scene==6)content+=button("Pause display","");
  if(tree)content+=ssmetrics::gpuTree([](const std::string&){return ssmetrics::Reading{};},"","c_alpha");
  if(!monitor){
   f.tab=f.area=="Performance + Statistics"?(scene==3||scene==4?"Controls":"Metrics"):f.group;
   if(f.group!="__metric_page__"){std::set<std::string>expanded;for(const auto& feature:kFeatures)expanded.insert(feature.id);applyDependencies(kPlacements,s);content+=compactBody(kPlacements,s,f,0,64,expanded,2);}
  }
  std::string doc=monitor?SSNewUIWindowDocs::kMetricMonitorRml:SSNewUIWindowDocs::kPrefsRml;
  replace(doc,"<div id=\"prefsRows\" role=\"tabpanel\" aria-label=\"Selected settings collection\"></div>","<div id=\"prefsRows\">"+content+"</div>");
  replace(doc,"<div id=\"monitorContent\"></div>","<div id=\"monitorContent\">"+content+"</div>");
  std::string sidebar;for(size_t i=0;i<std::size(kAreas);++i)sidebar+=button(kAreas[i],"",true,f.area==kAreas[i]?"on":"");
  replace(doc,"<div id=\"prefsSidebar\"></div>","<div id=\"prefsSidebar\">"+sidebar+"</div>");
  std::string navigation;for(size_t i=0;i<std::size(ssmetrics::kPages);++i){if((scene==3||scene==4)?i<8:i>=8)continue;const auto* candidate=ssmetrics::kPages[i];if(std::string(candidate)=="Capture")continue;navigation+=button(candidate,"",true,page==candidate?"on":"");}
  if(scene<5)replace(doc,"<div id=\"prefsPerfNav\" style=\"display: none;\"></div>","<div id=\"prefsPerfNav\">"+navigation+"</div>");
  if(scene<5)replace(doc,"id=\"prefsMetricSearch\" style=\"display: none;", "id=\"prefsMetricSearch\" style=\"display: block;");
  if(scene==6)replace(doc,"id=\"monitorSearch\" class=\"field\" style=\"display: none;", "id=\"monitorSearch\" class=\"field\" style=\"display: block;");
  std::string groups=tabStrip(tabs(kPlacements,s.size(),f.area),f.tab);
  if(scene==9)groups+=debugScopePicker();
  replace(doc,"<div id=\"prefsGroups\" role=\"tablist\" aria-label=\"Settings collections\"></div>","<div id=\"prefsGroups\">"+groups+"</div>");
  replace(doc,"{{heading}}",escape(f.area+" / "+page));replace(doc,"{{summary}}","INERT SOFTWARE FIXTURE · synthetic numbers · production layout");
  replace(doc,"{{status}}","Inert sample · no viewer model, user settings or private logs accessed");replace(doc,"{{preset}}","Modified");
  replace(doc,"<whead/>","<div class=\"whead\"><span class=\"title\">"+std::string(monitor?"Live monitor · pinned":"Settings")+"</span></div>");replace(doc,"<whead>","<div class=\"whead\"><span class=\"title\">"+std::string(monitor?"Live monitor · pinned":"Settings")+"</span>");replace(doc,"</whead>","</div>");replace(doc,"<wgrip/>","");
  replace(doc,"data-model=\"prefs\"","id=\"mock\"");replace(doc,"data-model=\"metricMonitor\"","id=\"mock\"");
  replace(doc,"<body class=\"window\">",monitor?"<body class=\"window\" style=\"left: 180dp; top: 100dp; width: 540dp; height: 450dp;\">":"<body class=\"window\" style=\"left: 100dp; top: 40dp; width: 1500dp; height: 990dp;\">");
  doc=std::regex_replace(doc,std::regex("<div id=\"prefsPresets\"[\\s\\S]*?</div>"),"");
  doc=std::regex_replace(doc,std::regex(" data-(?:event-[a-z]+|class-[a-z]+|value|if)=\"[^\"]*\""),"");
  std::ofstream(output/(std::string(scenes[scene])+".rml"))<<doc;
 }
}
''')
    exe=args.out/'settings-visual-generator'
    subprocess.run(['nice','-n','19',os.environ.get('CXX','c++'),'-std=c++17','-O0','-I'+str(ROOT/'indra/newview'),str(source),'-o',str(exe)],check=True)
    documents=args.out/'rml';subprocess.run(['nice','-n','19',str(exe),str(documents)],check=True)
    for path in documents.glob('*.rml'):
        text=path.read_text();assert 'data-model=' not in text and 'data-event-' not in text and '{{' not in text;ET.fromstring(text)
    print('Settings production software samples:',len(list(documents.glob('*.rml'))))
if __name__=='__main__':main()
