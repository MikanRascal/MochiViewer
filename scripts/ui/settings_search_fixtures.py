#!/usr/bin/env python3
"""Inert fixtures of the Settings search results page and of Ctrl+K's native Settings results.

Settings: the production document (SSNewUIWindowDocs::kPrefsRml + sssettings::document's styles) with
#prefsRows filled by the production results page (ssprefs::SearchIndex / resultRows / searchBody, the
page's own ssprefs::row builders) over the shipped defaults (settings_compact_fixtures.state_lines).
Each scene is written per window variant: "-c1" (the 1280 x 860 dp window: 1920x1080 at UI scale 1
and 1.5, 3840x2160 at 1.5) and "-c3" (3840x2160 at scale 1: 3200 x 1560 dp, three lanes), the column
count the viewer computes for those widths (ssprefs::columnsFor).

Ctrl+K: the production palette document (SSNewUIDocs::kPaletteRml) evaluated for the native Settings
rows the index builds under the new interface (llcommandindex.cpp addNativeSettings: label, the native
breadcrumb ssprefs::settingsPath through slcmd::browsePath, ranked by slcmd::rank, matched letters by
slcmd::highlight), then the three search rows. Menu / window results are not part of this fixture.
No viewer model, settings or logs are read; output names start with "settings-".

    python3 -I scripts/ui/settings_search_fixtures.py --out /path/outside/the/worktree
"""
import argparse
import json
import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path
from types import SimpleNamespace as NS

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from prefs_catalog import ROOT  # noqa: E402
from settings_compact_fixtures import state_lines  # noqa: E402
from newui_modal_fixtures import expand  # noqa: E402

GENERATOR = r'''
#include "ssnewuiprefssearch.h"
#include "ssnewuiwindowdocs.h"
#include "ssnewuisettingsview.h"
#include "llcommandsurface.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
using namespace ssprefs;
static void replace(std::string& text,const std::string& from,const std::string& to){size_t at=0;while((at=text.find(from,at))!=std::string::npos){text.replace(at,from.size(),to);at+=to.size();}}
static std::string json(const std::string& v){std::string o="\"";for(char c:v){if(c=='"'||c=='\\')o+='\\';o+=c;}return o+"\"";}
static std::string clean(std::string l){while(!l.empty()&&(l.back()==':'||l.back()=='.'||l.back()==' '))l.pop_back();return l;}
int main(int argc,char** argv){
 if(argc!=2)return 2;const std::filesystem::path out=argv[1];
 std::vector<State> s(std::size(kPlacements));
#include "search-states.inc"
 SearchIndex index;index.build(kPlacements,s.size());
 struct Scene{const char* name;std::string query;bool changed;std::vector<std::string> modified;};
 const Scene scenes[]={{"search-shadow","shadow",false,{"RenderShadowDetail"}},{"search-voice","voice",false,{}},
                       {"search-empty","fog of the ninth harbour",false,{}},{"changed","",true,{"RenderShadowDetail","RenderFarClip","SlipstreamSLTClock24Hour","EnableVoiceChat"}}};
 for(const auto& scene:scenes)for(int columns:{1,3}){
  std::vector<State> st=s;
  for(const auto& key:scene.modified)for(size_t i=0;i<st.size();++i)if(std::string_view(kPlacements[i].binding)==key){st[i].modified=true;if(key=="RenderFarClip")st[i].value="512";}
  const auto hits=resultRows(kPlacements,st,index,scene.query,Scope::All,scene.changed);
  const size_t shown=std::min(kSearchPage,hits.size());
  std::string body=searchBody(kPlacements,st,hits,shown,columns,scene.query,"Graphics & Display \xe2\x80\xba Rendering",-1,"");
  std::string doc=sssettings::document(SSNewUIWindowDocs::kPrefsRml);
  replace(doc,"<div id=\"prefsRows\" role=\"tabpanel\" aria-label=\"Selected settings collection\"></div>","<div id=\"prefsRows\" role=\"tabpanel\" aria-label=\"Search results\">"+body+"</div>");
  // As ssnewuiprefs.cpp's results page: the side list with no section marked (board 10c).
  replace(doc,"<div id=\"prefsSidebar\" role=\"navigation\" aria-label=\"Sections\"></div>","<div id=\"prefsSidebar\" role=\"navigation\" aria-label=\"Sections\">"+sidebar(std::string())+"</div>");
  replace(doc,"<div id=\"prefsGroups\" role=\"tablist\"","<div id=\"prefsGroups\" style=\"display: none;\" role=\"tablist\"");
  replace(doc,"<div id=\"prefsPresets\" data-if=\"graphics\"></div>","<div id=\"prefsPresets\" style=\"display: none;\"></div>");
  replace(doc,"<button id=\"prefsPrevious\"","<button style=\"display: none;\" id=\"prefsPrevious\"");
  replace(doc,"<button id=\"prefsNext\"","<button style=\"display: none;\" id=\"prefsNext\"");
  replace(doc,"{{heading}}",scene.query.empty()?"Changed from default":"Search results");
  replace(doc,"{{summary}}",escape(searchSummary(hits.size(),shown,scene.query,scene.changed)));
  replace(doc,"{{changedCount}}","4");
  replace(doc,"{{footer}}","");
  replace(doc,"id=\"prefsSearch\"","id=\"prefsSearch\" value=\""+escape(scene.query)+"\"");
  if(scene.changed)replace(doc,"<button id=\"prefsChanged\" class=\"btn tb\" data-class-on=\"changedOnly\"","<button id=\"prefsChanged\" class=\"btn tb on\" data-class-on=\"changedOnly\"");
  replace(doc,"<whead/>","<div class=\"whead\"><span class=\"title\">Settings</span></div>");replace(doc,"<whead>","<div class=\"whead\"><span class=\"title\">Settings</span>");replace(doc,"</whead>","</div>");replace(doc,"<wgrip/>","");
  replace(doc,"data-model=\"prefs\"","id=\"mock\"");
  replace(doc,"<body class=\"window\">",std::string("<body class=\"window\" style=\"left: 60dp; top: 56dp; width: ")+(columns==3?"3200":"1280")+"dp; height: "+(columns==3?"1560":"860")+"dp;\">");
  doc=std::regex_replace(doc,std::regex(" data-(?:event-[a-z]+|class-[a-z]+|attrif-[a-z]+|value|if)=\"[^\"]*\""),"");
  for(const char* theme:{"dark","light"}){
   if(std::string(theme)=="light"&&std::string(scene.name)!="search-shadow")continue;
   std::ofstream(out/(std::string("settings-")+scene.name+"-"+theme+"-c"+std::to_string(columns)+".rml"))<<doc;
  }
 }
 // Ctrl+K: the native Settings rows (llcommandindex.cpp addNativeSettings), ranked as the index ranks.
 for(const std::string query:{std::string("shadow"),std::string("frame gen")}){
  const auto ws=slcmd::words(query);std::string q;for(const auto& w:ws)q+=(q.empty()?"":" ")+w;
  struct Row{size_t score;std::string kind,label,path;bool toggle=false,on=false;};std::vector<Row> rows;std::set<std::string> pages;
  for(size_t i=0;i<s.size();++i){
   const auto& p=kPlacements[i];const std::string_view k(p.kind);
   if(!searchable(p)||k=="text"||k=="stat_bar"||k=="stat_view"||k=="panel")continue;
   const std::string area=p.area,tab=p.tab,group=p.group;
   const std::string keys[]={area,area+"|"+tab,group==tab?std::string():area+"|"+tab+"|"+group};
   const std::string labels[]={area,tab,group};
   const std::string paths[]={"Settings","Settings"+std::string(slcmd::kSep)+area,"Settings"+std::string(slcmd::kSep)+area+slcmd::kSep+tab};
   for(int level=0;level<3;++level){
    if(keys[level].empty()||!pages.insert(keys[level]).second)continue;
    slcmd::RankFields f;f.foldedLabel=slcmd::fold(labels[level]);f.foldedPath=slcmd::fold(paths[level]);size_t score=0;
    if(slcmd::rank(f,slcmd::Group::Other,q,ws,score))rows.push_back({score,"Panel",labels[level],slcmd::browsePath(slcmd::Kind::Panel,paths[level],{})});
   }
   slcmd::RankFields f;const std::string label=clean(p.label);
   f.foldedLabel=slcmd::fold(label);f.foldedPath=slcmd::fold(settingsPath(p));f.foldedSetting=slcmd::fold(std::string(p.binding)+" "+p.name);f.foldedTip=slcmd::fold(std::string(p.tooltip).substr(0,240));
   size_t score=0;if(!slcmd::rank(f,slcmd::Group::Other,q,ws,score))continue;
   Row r{score,"Setting",label,slcmd::browsePath(slcmd::Kind::Setting,settingsPath(p),{})};
   if(k=="check_box"&&*p.binding){r.toggle=true;r.on=s[i].checked;}
   rows.push_back(r);
  }
  std::stable_sort(rows.begin(),rows.end(),[](const Row& a,const Row& b){return a.score<b.score;});
  if(rows.size()>9)rows.resize(9);
  std::ofstream o(out/("palette-"+std::string(query==std::string("shadow")?"shadow":"framegen")+".json"));
  o<<"{\"query\":"<<json(query)<<",\"rows\":[";
  for(size_t n=0;n<rows.size();++n){
   const auto& r=rows[n];o<<(n?",":"")<<"{\"kind\":"<<json(r.kind)<<",\"label\":"<<json(r.label)<<",\"path\":"<<json(r.path)<<",\"toggle\":"<<(r.toggle?"true":"false")<<",\"on\":"<<(r.on?"true":"false")<<",\"parts\":[";
   const auto parts=slcmd::highlight(r.label,query);
   for(size_t m=0;m<parts.size();++m)o<<(m?",":"")<<"{\"text\":"<<json(parts[m].text)<<",\"hit\":"<<(parts[m].hit?"true":"false")<<"}";
   o<<"]}";
  }
  o<<"]}";
 }
 std::cout<<"generated\n";
}
'''


def palette_document(root):
    source = (root / 'indra/newview/ssnewuidocs.h').read_text()
    return re.search(r'kPaletteRml = R"rml\((.*?)\)rml";', source, re.S).group(1)


def palette_scenes(root, out, generated):
    raw = palette_document(root)
    written = []
    for stem in ('shadow', 'framegen'):
        data = json.loads((generated / ('palette-%s.json' % stem)).read_text())
        quoted = '“' + data['query'] + '”'
        rows = [NS(kind=r['kind'], label=r['label'], path=r['path'], shortcut='', check=False, on=r['on'], off=False,
                   parts=[NS(text=p['text'], hit=p['hit']) for p in r['parts']], pin='', toggle=r['toggle'], canPin=False)
                for r in data['rows']]
        for label in ('Search Second Life for ' + quoted, 'Search my inventory for ' + quoted, 'Search settings for "' + data['query'] + '"'):
            rows.append(NS(kind='Search', label=label, path='', shortcut='', check=False, on=False, off=False,
                           parts=[NS(text=label, hit=False)], pin='', toggle=False, canPin=False))
        scope = dict(query=data['query'], prompt='Search menus, windows, settings and places', enterWord='open', selected=0, rows=rows)
        for theme in ('dark', 'light'):
            if theme == 'light' and stem != 'shadow':
                continue
            tree = ET.fromstring(raw)
            expand(tree.find('body'), scope)
            text = ET.tostring(tree, encoding='unicode')
            # empty elements written open and closed (RmlUi keeps <input/> self-closed), as newui_modal_fixtures does
            text = re.sub(r'<((?!input)\w+)([^<>]*?)\s*/>', r'<\1\2></\1>', text)
            path = out / ('settings-palette-%s-%s.rml' % (stem, theme))
            path.write_text(text)
            written.append(path)
    return written


def generate(root, out):
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    work = out / 'gen'
    work.mkdir(exist_ok=True)
    (work / 'search-states.inc').write_text('\n'.join(state_lines()))
    source = work / 'search-fixtures.cpp'
    source.write_text(GENERATOR)
    exe = work / 'search-fixtures'
    env = dict(os.environ, TMPDIR=str(work))
    subprocess.run(['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O1', '-I' + str(Path(root) / 'indra/newview'),
                    '-I' + str(Path(root) / 'indra/llcommon'), '-I' + str(work), str(source), '-o', str(exe)], env=env, check=True)
    subprocess.run(['nice', '-n', '19', str(exe), str(out)], env=env, check=True)
    written = palette_scenes(Path(root), out, out)
    for path in list(out.glob('settings-*.rml')):
        text = path.read_text()
        assert 'data-model=' not in text and 'data-event-' not in text and '{{' not in text, path
        ET.fromstring(text)
    return sorted(out.glob('settings-*.rml'))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', type=Path, required=True)
    a = ap.parse_args()
    files = generate(ROOT, a.out)
    print('Settings search fixtures:', len(files), 'in', a.out)


if __name__ == '__main__':
    main()
