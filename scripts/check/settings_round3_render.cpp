// Standalone RmlUi/llvmpipe interaction + retained-geometry fixture. No viewer model.
#include "linden_common.h"
#include "ssnewuisettingsview.h"
#include "ssnewuisettingsdom.h"
#include "ssnewuisettingsretained.h"
#include "ssnewuigraphelement.h"
#include <chrono>
#include "ssnewuidropdown.h"
#include "ssnewuiwindowdocs.h"
#include "ssnewuikitstyle.h"
#include "ssnewuiprefscatalog.h"
#include "ssnewuiprefslayout.h"
#include "ssnewuiprefsfeatures.h"
#include "ssnewuiholds.h"
#include "RmlUi_Renderer_GL3.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/Elements/ElementFormControlTextArea.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include "RmlUi_Include_GL3.h"
#include <png.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <cmath>
#include <map>
#include <set>
namespace {
void require(bool b,const std::string& message){if(!b)throw std::runtime_error(message);}
struct System: Rml::SystemInterface { std::string clipboard;void SetClipboardText(const Rml::String& s) override{clipboard=s;}void GetClipboardText(Rml::String& s) override{s=clipboard;}double at=0;double GetElapsedTime() override{return at;}bool LogMessage(Rml::Log::Type type,const Rml::String& text) override{std::cerr<<int(type)<<": "<<text<<"\n";return true;} };
struct Renderer:RenderInterface_GL3 {
 size_t smallCompiles=0;
 Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices,Rml::Span<const int> indices) override {
  if(vertices.size()==4){float width=0,height=0;for(const auto& v:vertices){width=std::max(width,std::abs(v.position.x-vertices[0].position.x));height=std::max(height,std::abs(v.position.y-vertices[0].position.y));}if(width<=2.1f&&height<=3.1f)++smallCompiles;}
  return RenderInterface_GL3::CompileGeometry(vertices,indices);
 }
};
void replace(std::string& s,const std::string& a,const std::string& b){size_t at=0;while((at=s.find(a,at))!=std::string::npos){s.replace(at,a.size(),b);at+=b.size();}}
void text(Rml::ElementDocument* d,const std::string& id,const std::string& value){if(auto* e=d->GetElementById(id)){if(auto* live=dynamic_cast<sssettings::LiveTextElement*>(e))live->setText(value);else if(auto* t=dynamic_cast<Rml::ElementText*>(e->GetFirstChild()))t->SetText(value);else e->SetInnerRML(ssprefs::escape(value));}}
void value(Rml::ElementDocument* d,const std::string& id,const std::string& v){if(auto* e=dynamic_cast<Rml::ElementFormControl*>(d->GetElementById(id)))e->SetValue(v);}
void show(Rml::ElementDocument* d,const std::string& id,bool on,const char* display="block"){if(auto* e=d->GetElementById(id))e->SetProperty("display",on?display:"none");}
void save(const std::filesystem::path& path,int width,int height){std::vector<unsigned char>a(size_t(width)*height*4),b(a.size());glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,a.data());for(int y=0;y<height;++y)std::copy_n(a.data()+size_t(height-1-y)*width*4,size_t(width)*4,b.data()+size_t(y)*width*4);png_image p{};p.version=PNG_IMAGE_VERSION;p.width=width;p.height=height;p.format=PNG_FORMAT_RGBA;require(png_image_write_to_file(&p,path.c_str(),0,b.data(),0,nullptr),"write PNG");}
std::string markup(const std::string& area,const std::string& body,float width,float height,bool light,bool monitor=false){
 std::string doc=sssettings::document(monitor?SSNewUIWindowDocs::kMetricMonitorRml:SSNewUIWindowDocs::kPrefsRml);
 replace(doc,"<div id=\"prefsRows\" role=\"tabpanel\" aria-label=\"Selected settings collection\"></div>","<div id=\"prefsRows\" role=\"tabpanel\">"+body+"</div>");
 replace(doc,"<div id=\"monitorContent\"></div>","<div id=\"monitorContent\">"+body+"</div>");
 std::string sidebar;for(const auto* a:ssprefs::kAreas)sidebar+=ssprefs::button(a,"",true,a==area?"on":"");replace(doc,"<div id=\"prefsSidebar\"></div>","<div id=\"prefsSidebar\">"+sidebar+"</div>");
 replace(doc,"{{heading}}",ssprefs::escape(area));replace(doc,"{{summary}}","SYNTHETIC CPU FIXTURE · no viewer state or measured history");replace(doc,"{{status}}","Owned standalone software fixture · actual native controls and retained line nodes");
 replace(doc,"<whead/>","<div class=\"whead\"><span class=\"title\">"+std::string(monitor?"Live monitor · pinned":"Settings")+"</span></div>");replace(doc,"<whead>","<div class=\"whead\"><span class=\"title\">"+std::string(monitor?"Live monitor · pinned":"Settings")+"</span>");replace(doc,"</whead>","</div>");replace(doc,"<wgrip/>","");replace(doc,"data-model=\"prefs\"","id=\"mock\"");replace(doc,"data-model=\"metricMonitor\"","id=\"mock\"");
 replace(doc,"<body class=\"window\">","<body class=\"window\" style=\"left:20dp;top:15dp;width:"+ssmetrics::number(width)+"dp;height:"+ssmetrics::number(height)+"dp;\">");
 doc=std::regex_replace(doc,std::regex(" data-(?:event-[a-z]+|class-[a-z]+|value|if)=\"[^\"]*\""),"");
 return SSNewUIKit::themed(doc.c_str(),SSNewUIKit::tokens(light?SSNewUIKit::Theme::Light:SSNewUIKit::Theme::Dark,false));
}
std::string about(){std::string out;std::string support="INERT SUPPORT INFORMATION\nVersion, platform and graphics device information\nCopy uses the original support controller.\nNo private account, machine or region data is read.\n";for(int i=0;i<5;++i)support+="Public support field "+std::to_string(i)+": illustrative text\n";out+=sssettings::aboutCard("support_editor","Version and support",support,ssprefs::button("Copy info",""));out+=sssettings::aboutCard("slipstream_contributor_names","Slipstream contributors","Contributor A — example contribution\nContributor B — example contribution\nFixture names only, original content remains in its controller.");out+=sssettings::aboutCard("tpv_names","Other viewers","Viewer A: example contribution.\nViewer B: example contribution.\nViewer C: example contribution.");std::string licences;for(int i=0;i<90;++i)licences+="Illustrative licence paragraph "+std::to_string(i)+". Open-source licence terms appear here in the live viewer. This is inert sample text, not a substitute licence.\n";return out+sssettings::aboutCard("licenses_editor","Licences",licences);}
void prepareDebug(Rml::ElementDocument* doc,const std::string& scene){
 auto* root=doc->GetElementById("prefsRows");root->SetProperty("overflow-y","hidden");
 const bool searching=scene=="debug-search";value(doc,"debugSearch",searching?"render":"");text(doc,"debugCount",searching?"24 matches":"4,000 indexed settings");
 const bool boolean=scene=="debug-bool"||scene=="debug-rest"||scene.find("debug-scope")==0,number=scene=="debug-number"||scene=="debug-pending"||scene=="debug-invalid"||scene=="debug-u32"||scene=="debug-s32"||searching,string=scene=="debug-string"||scene=="debug-long-name"||scene=="debug-uuid",vector=scene.find("debug-vector")==0||scene=="debug-quaternion"||scene=="debug-rect",color=scene=="debug-colour"||scene=="debug-colour3",notation=scene=="debug-llsd";
 const int components=scene=="debug-vector"||scene=="debug-vector3d"||scene=="debug-colour3"?3:4;
 for(int i=0;i<24;++i){const std::string id=std::to_string(i);text(doc,"debug-name-"+id,(searching?"Render":"ExampleSetting")+std::to_string(i)+(i==3?"WithAnExtremelyLongNameThatMustTruncateWithoutOverlappingAnything":""));text(doc,"debug-mark-"+id,i%3==0?"*":" ");doc->GetElementById("debug-row-"+id)->SetClass("selected",i==0);doc->GetElementById("debug-row-"+id)->SetAttribute("title","Full setting name and comment");}
 const std::string name=scene=="debug-long-name"?"ExampleSettingWithAnExtremelyLongNameThatMustTruncateAtTheEdgeAndShowItsFullTooltip_ExampleSettingWithAnExtremelyLongNameThatMustTruncateAtTheEdgeAndShowItsFullTooltip_ExampleSettingWithAnExtremelyLongNameThatMustTruncateAtTheEdgeAndShowItsFullTooltip":boolean?"ExampleBoolean":number?"RenderFarClip":scene=="debug-rect"?"ExampleRectangle":vector?"ExampleVector3":color?"ExampleColour4":"ExampleString";
 text(doc,"debugName",name);doc->GetElementById("debugName")->SetAttribute("title",name);text(doc,"debugType",scene=="debug-u32"?"U32":scene=="debug-s32"?"S32":scene=="debug-uuid"?"UUID":scene=="debug-llsd"?"LLSD":scene=="debug-quaternion"?"Quaternion":scene=="debug-rect"?"Rect":scene=="debug-vector3d"?"Vector3d":scene=="debug-vector4"?"Vector4":scene=="debug-colour3"?"Color3":boolean?"BOOL":number?"F32":vector?"Vector3":color?"Color4":"String");text(doc,"debugComment","Indexed setting comment. Edits use the actual setting's validation and commit signals. This fixture reads no user values.");text(doc,"debugDefault",boolean?"Default: false":number?"Default: 128":vector?(components==3?"Default: [0, 0, 0]":"Default: [0, 0, 0, 0]"):color?"Default: [1, 1, 1, 1]":"Default: empty string");
 show(doc,"debugBoolean",boolean,"flex");show(doc,"debugApplyRow",!boolean,"flex");if(scene=="debug-pending"||scene=="debug-invalid"){doc->GetElementById("debugApply")->RemoveAttribute("disabled");doc->GetElementById("debugApply")->SetClass("off",false);doc->GetElementById("debugApply")->GetParentNode()->GetParentNode()->SetClass("pending",true);text(doc,"debugPending","Edited, not applied. Enter applies, Esc reverts.");}if(scene=="debug-invalid"){text(doc,"debugError","Not a complete number. The setting was not changed.");doc->GetElementById("debugError")->SetClass("debug-error",true);}if(boolean){doc->GetElementById("debugBool")->SetAttribute("checked",true);text(doc,"debugBoolText","On");}show(doc,"debugNumbers",number||vector||color,"flex");show(doc,"debugString",string);show(doc,"debugNotation",notation);value(doc,"debugNotation","{ 'example': i1, 'enabled': true }");show(doc,"debugRange",number);show(doc,"debugSwatch",color);
 for(int i=0;i<4;++i){show(doc,"debug-component-"+std::to_string(i),(number&&i==0)||(vector&&i<components)||(color&&i<components));text(doc,"debug-component-label-"+std::to_string(i),number?"Value":color?std::array<const char*,4>{"Red","Green","Blue","Alpha"}[i]:scene=="debug-rect"?std::array<const char*,4>{"Left","Top","Right","Bottom"}[i]:std::array<const char*,4>{"X","Y","Z","W"}[i]);value(doc,"debug-number-"+std::to_string(i),number?(scene=="debug-u32"?"4294967295":scene=="debug-s32"?"-12":"256"):color?ssmetrics::number(.2+i*.2):scene=="debug-rect"?std::to_string(i*10):ssmetrics::number(i+.5));}
 if(scene=="debug-pending")value(doc,"debug-number-0","18");if(scene=="debug-invalid")value(doc,"debug-number-0","18x");value(doc,"debugString",scene=="debug-uuid"?"00000000-0000-0000-0000-000000000000":"Illustrative string value");if(auto* range=doc->GetElementById("debugRange")){range->SetAttribute("min",32);range->SetAttribute("max",512);range->SetAttribute("value",256);}doc->GetElementById("debugSwatch")->SetProperty("background-color","#336699cc");
}
// Realistic synthetic history (one session's magnitudes: ~30 ms GPU-bound frames, waits > work),
// driven through the SAME model functions the controller uses (window, buckets, scale, text).
double noise(unsigned& seed){seed=seed*1103515245u+12345u;return double((seed>>16)%1000)/1000.-.5;}
bool gFramegen=false;
std::map<std::string,ssmetrics::Series> history(double now,double retained){
 std::map<std::string,ssmetrics::Series> out;unsigned seed=11;
 // Absolute-time generator (fixed origin): the same instant always gets the same sample.
 // gFramegen: DLSS frame generation's paced REAL frames (17 / 28.8 ms alternating, a 37 ms frame every
 // 15th, ~23 ms steady) with one real 80 ms hitch -- the old mean rule marked nearly every bucket.
 if(gFramegen){int k=0;for(double at=-300;at<=now;++k){double ms=k%2?28.8:17.;if(k%15==7)ms=37.;if(k==14000)ms=80.;if(at>=now-retained)out["frame"].append({at,ms,ssmetrics::Validity::Valid,0});at+=ms/1000.;}}
 else for(double at=-300;at<=now;){double ms=30.4+noise(seed)*4.;if(std::fmod(at+300.,9.3)<.03)ms=74.;if(at>=now-retained)out["frame"].append({at,ms,ssmetrics::Validity::Valid,0});at+=ms/1000.;}
 unsigned seed2=23;for(int k=-3000;k*.1<=now+1e-9;++k){const double at=k*.1;const double n[5]={noise(seed2),noise(seed2),noise(seed2),noise(seed2),noise(seed2)};if(at<now-retained)continue;const auto put=[&](const char* id,double v){out[id].append({at,v,ssmetrics::Validity::Valid,0});};
  const double* nz=n;put("cpu",8.9+nz[0]*.4);put("wait",20.9+nz[1]*.6);put("gpu",30.06+nz[2]*.5);put("net:in",180+90*std::sin(at*.21)+nz[3]*30);put("net:out",22+nz[4]*8);put("rss",1.95+(at+300.)*.0001);put("vram",11.65);}
 return out;}
std::map<std::string,ssmetrics::Reading> readings(std::map<std::string,ssmetrics::Series>& h){
 std::map<std::string,ssmetrics::Reading> r;for(auto& [id,series]:h)if(!series.samples.empty())r[id].sample=series.samples.back();
 const auto put=[&](const char* id,double v){r[id].sample={0,v,ssmetrics::Validity::Valid,0};};put("present",.35);put("sleep",0);put("budget",16.74);put("available",172.4);put("net:loss",.2);return r;}
void graphs(Rml::ElementDocument* doc,double now,float density,double retained,std::map<std::string,sssettings::Scale>& scales,bool textDue=true,bool bgPaused=false){
 auto h=history(now,retained);auto r=readings(h);const auto read=[&](const char* id){return r[id];};
 for(const auto& f:sssettings::families){auto* plot=doc->GetElementById("plot-"+std::string(f.id));if(!plot)continue;const std::string id=f.id;
  double first=sssettings::firstSampleAt(h[f.first],now);if(*f.second)first=std::min(first,sssettings::firstSampleAt(h[f.second],now));const auto window=sssettings::window(first,now);
  std::vector<sssettings::Point> points[2];double top=0;for(int trace=0;trace<(*f.second?2:1);++trace){points[trace]=sssettings::buckets(h[trace?f.second:f.first],window);top=std::max(top,sssettings::plottedTop(points[trace]));}
  auto& scale=scales[id];scale.update(top,f.floor,now);const float width=plot->GetClientWidth()/density,height=plot->GetClientHeight()/density;
  if(auto* graph=dynamic_cast<sssettings::GraphElement*>(doc->GetElementById("graph-"+id)))graph->setStrokes(sssettings::graphStrokes(f,points,scale.ceiling,width,height,[&](const char* key){auto* e=doc->GetElementById("key-"+id+"-"+key);return e?e->GetComputedValues().background_color():Rml::Colourb();}));
  const auto axis=sssettings::timeAxis(window);auto* nowLabel=doc->GetElementById("time-now-"+id);nowLabel->SetProperty("transform","translateX("+ssmetrics::number(axis.nowX*width,1)+"dp)"+(axis.nowX>.12?std::string(" translateX(-100%)"):std::string()));
  if(!textDue)continue;const auto words=sssettings::familyText(f,read,h[f.first],now,bgPaused);text(doc,"reading-"+id,words.first);if(*f.second)text(doc,"reading-"+id+"-second",words.second);text(doc,"axis-"+id,sssettings::format(f.unit,scale.ceiling,true));text(doc,"time-left-"+id,axis.showLeft?axis.left:"");text(doc,"extra-"+id,words.extra);text(doc,"validity-"+id,words.note);
 }
}
// The memory breakdown and the pass tree, filled exactly as the controller fills its pooled rows.
void memory(Rml::ElementDocument* doc){
 const double mb=1048576.;sssettings::VramInput v;v.valid=true;v.usage=11927*mb;v.budget=17137*mb;v.tracked=10854*mb;v.swapchain=96*mb;v.overhead=977*mb;
 const std::pair<const char*,double> cats[]={{"tex",1169},{"geom",443},{"scene",227},{"cull",117},{"targets",4391},{"probes",60},{"shadow",19},{"mirror",0},{"rt-as",438},{"rt-aux",85},{"rt-mask",64},{"staging",1},{"readback",0},{"part",130},{"ui",244},{"upscale",143},{"texenc",85},{"rig",136},{"denoise",3028}};for(const auto& c:cats)v.categories.push_back({c.first,c.second*mb});
 // Sub-rows: the live page names the renderer's own objects; these names are placeholders.
 v.details={{"targets","synthetic history A",1210*mb},{"targets","synthetic G-buffer B",870*mb},{"targets","synthetic GI cache C",640*mb},{"denoise","synthetic denoiser history D",1900*mb},{"denoise","synthetic denoiser moments E",760*mb}};
 sssettings::RamInput ram;ram.valid=true;ram.rss=2014*mb;ram.textureCopies=83*mb;ram.textureWorkers=115*mb;ram.meshStore=274*mb;ram.hostVisible=402*mb;ram.cacheIndex=9*mb;
 const std::pair<const char*,sssettings::MemoryList> lists[]={{"vram",sssettings::vramList(v)},{"ram",sssettings::ramList(ram)}};
 for(const auto& [side,list]:lists){text(doc,std::string("mem-")+side+"-heading",list.heading);text(doc,std::string("mem-")+side+"-note",list.note);const double largest=list.rows.empty()?0:list.rows.front().bytes;
  for(size_t i=0;i<sssettings::memoryRowSlots;++i){const std::string id=std::string(side)+"-"+std::to_string(i);const bool used=i<list.rows.size();show(doc,"mem-row-"+id,used,"flex");if(!used)continue;text(doc,"mem-name-"+id,list.rows[i].label);if(auto* live=dynamic_cast<sssettings::LiveTextElement*>(doc->GetElementById("mem-name-"+id)))live->setIndent(list.rows[i].depth?16.f:0.f);text(doc,"mem-size-"+id,sssettings::bytesText(list.rows[i].bytes));doc->GetElementById("mem-bar-"+id)->SetProperty("transform","scaleX("+ssmetrics::number(std::clamp(list.rows[i].bytes/largest,.01,1.),3)+")");}}
}
const std::vector<sssettings::ActivePass> kOwnerPasses={
#include "perf_page_passes.inc"
};
bool gLegacyMarkup=false;   // the cost fixture's round-3 document: plain spans, no <sllive>
void tree(Rml::ElementDocument* doc,int depth){
 std::string rows;for(int i=0;i<96;++i){const auto id=std::to_string(i);rows+="<div id=\"gpu-row-"+id+"\" class=\"gpu-tree-row\" style=\"display:none;\"><button id=\"gpu-toggle-"+id+"\" class=\"btn\">"+(gLegacyMarkup?std::string("·"):std::string("<sllive id=\"gpu-glyph-"+id+"\" class=\"gpu-glyph\"></sllive>"))+"</button>"+(gLegacyMarkup?std::string("<span id=\"gpu-name-"+id+"\" class=\"gpu-tree-name\"> </span>"):std::string("<sllive id=\"gpu-name-"+id+"\" class=\"gpu-tree-name\"></sllive>"))+(gLegacyMarkup?std::string("<span id=\"gpu-ms-"+id+"\" class=\"gpu-tree-value\"> </span>"):std::string("<sllive id=\"gpu-ms-"+id+"\" class=\"gpu-tree-value\"></sllive>"))+"</div>";}
 doc->GetElementById("activeGpuRows")->SetInnerRML(rows);show(doc,"activeGpuRows",true);text(doc,"treeToggleText","Collapse tree");
 std::set<std::string> open;for(int pass=0;pass<depth;++pass)for(const auto& n:sssettings::passTree(kOwnerPasses,open))if(!n.leaf&&n.depth<size_t(depth)&&(n.depth<1||n.label=="Scene"||n.label=="Lighting"||n.label=="Shadows"||n.label=="Post"))open.insert(n.id);
 const auto nodes=sssettings::passTree(kOwnerPasses,open);require(!nodes.empty(),"owner passes build a tree");
 for(size_t slot=0;slot<96;++slot){const auto id=std::to_string(slot);const bool used=slot<nodes.size();show(doc,"gpu-row-"+id,used,"flex");if(!used)continue;const auto& n=nodes[slot];if(gLegacyMarkup)doc->GetElementById("gpu-row-"+id)->SetProperty("padding-left",std::to_string(n.depth*14)+"dp");else{doc->GetElementById("gpu-toggle-"+id)->SetProperty("transform","translateX("+std::to_string(n.depth*14)+"dp)");if(auto* live=dynamic_cast<sssettings::LiveTextElement*>(doc->GetElementById("gpu-name-"+id)))live->setIndent(float(n.depth*14));}text(doc,"gpu-name-"+id,n.label);text(doc,"gpu-ms-"+id,ssmetrics::number(n.ms)+" ms");text(doc,gLegacyMarkup?"gpu-toggle-"+id:"gpu-glyph-"+id,n.leaf?"·":open.count(n.id)?"−":"+");}
 show(doc,"activeGpuEmpty",false);text(doc,"activeGpuEnvelopes",sssettings::excludedPasses(kOwnerPasses));show(doc,"activeGpuEnvelopesNote",true);
}
// REFRESH COST (owner HITCH 2026-11-25): one Performance-page text refresh -- every graph
// transform, the readings, a full memory breakdown and the expanded pass tree with the owner's
// ~150 passes, the values jittered each tick so text really changes -- written through the
// controller's RetainedDom, the round-3 way (legacy: a document lookup per write, before the
// change check) and the fixed way. Reports the write time and RmlUi's Update (layout) time.
struct RefreshCost{double writeMs=0,updateMs=0,worstWrite=0,worstUpdate=0;size_t lookups=0,writes=0;};
RefreshCost refreshCost(Rml::Context* context,Rml::ElementDocument* doc,float density,bool legacy,System& system){
 sssettings::RetainedDom dom;dom.reset(doc);dom.legacy=legacy;RefreshCost cost;std::map<std::string,sssettings::Scale> scales;std::set<std::string> open;
 for(int pass=0;pass<6;++pass)for(const auto& n:sssettings::passTree(kOwnerPasses,open))if(!n.leaf)open.insert(n.id);
 const int ticks=40;
 for(int tick=0;tick<ticks;++tick){
  const double now=60+tick*.25;system.at=now;
  const auto t0=std::chrono::steady_clock::now();
  auto h=history(now,300);auto r=readings(h);const auto read=[&](const char* id){return r[id];};
  const auto tGen=std::chrono::steady_clock::now();   // (synthetic data generation is not controller cost)
  for(const auto& f:sssettings::families){auto* plot=dom.element("plot-"+std::string(f.id));const std::string id=f.id;
   double first=sssettings::firstSampleAt(h[f.first],now);if(*f.second)first=std::min(first,sssettings::firstSampleAt(h[f.second],now));const auto window=sssettings::window(first,now);
   std::vector<sssettings::Point> pts[2];double top=0;for(int t=0;t<(*f.second?2:1);++t){pts[t]=sssettings::buckets(h[t?f.second:f.first],window);top=std::max(top,sssettings::plottedTop(pts[t]));}
   auto& scale=scales[id];scale.update(top,f.floor,now);const float w=plot?plot->GetClientWidth()/density:440.f,hh=plot?plot->GetClientHeight()/density:130.f;
   if(legacy){   // round 3: one transformed 100 dp node per segment and spike, placed by a parsed transform string
    for(int t=0;t<(*f.second?2:1);++t)for(size_t i=0;i+1<sssettings::graphPoints;++i){std::string tr="scale(0)";if(i+1<pts[t].size()){const auto& a0=pts[t][i];const auto& b0=pts[t][i+1];if(a0.count&&b0.count&&b0.x>a0.x){const double la=std::clamp(a0.mean/scale.ceiling,0.,1.),lb=std::clamp(b0.mean/scale.ceiling,0.,1.),x=a0.x*w,y=hh-la*hh,dx=(b0.x-a0.x)*w,dy=(la-lb)*hh;tr="translate("+ssmetrics::number(x,3)+"dp,"+ssmetrics::number(y,3)+"dp) rotate("+ssmetrics::number(std::atan2(dy,dx)*180./3.141592653589793,3)+"deg) scaleX("+ssmetrics::number(std::hypot(dx,dy)/100.,5)+")";}}dom.property("line-"+id+"-"+std::to_string(t)+"-"+std::to_string(i),"transform",tr);}
    if(f.spikes)for(size_t i=0;i<sssettings::graphPoints;++i){std::string tr="scale(0)";if(i<pts[0].size()&&sssettings::spike(pts[0][i])){const auto& p0=pts[0][i];const double top=hh-std::clamp(p0.peak/scale.ceiling,0.,1.)*hh,bottom=hh-std::clamp(p0.mean/scale.ceiling,0.,1.)*hh;tr="translate("+ssmetrics::number(p0.x*w-1,3)+"dp,"+ssmetrics::number(top,3)+"dp) scaleY("+ssmetrics::number((bottom-top)/100.,5)+")";}dom.property("spike-"+id+"-"+std::to_string(i),"transform",tr);}
    const auto axis=sssettings::timeAxis(window);dom.property("time-now-"+id,"left",ssmetrics::number(axis.nowX*100.,2)+"%");
   }else{
    if(auto* graph=dynamic_cast<sssettings::GraphElement*>(dom.element("graph-"+id)))graph->setStrokes(sssettings::graphStrokes(f,pts,scale.ceiling,w,hh,[&](const char* key){auto* e=dom.element("key-"+id+"-"+key);return e?e->GetComputedValues().background_color():Rml::Colourb();}));
    const auto axis=sssettings::timeAxis(window);dom.property("time-now-"+id,"transform","translateX("+ssmetrics::number(axis.nowX*w,1)+"dp)"+(axis.nowX>.12?std::string(" translateX(-100%)"):std::string()));
   }
   const auto words=sssettings::familyText(f,read,h[f.first],now);dom.text("reading-"+id,words.first);if(*f.second)dom.text("reading-"+id+"-second",words.second);dom.text("axis-"+id,sssettings::format(f.unit,scale.ceiling,true));
   if(legacy)dom.text("validity-"+id,words.note+(words.extra.empty()?"":" "+words.extra));   // round 3: the numbers were in the wrapping note
   else{dom.text("extra-"+id,words.extra);dom.text("validity-"+id,words.note);}}
  {const double mb=1048576.,j=tick*3.;sssettings::VramInput v;v.valid=true;v.usage=(11927+j)*mb;v.budget=17137*mb;v.tracked=(10854+j)*mb;v.swapchain=96*mb;v.overhead=977*mb;
   const std::pair<const char*,double> cats[]={{"tex",1169+j},{"geom",443},{"scene",227},{"cull",117},{"targets",4391},{"probes",60},{"shadow",19},{"rt-as",438},{"rt-aux",85},{"rt-mask",64},{"staging",1},{"part",130},{"ui",244},{"upscale",143},{"texenc",85},{"rig",136},{"denoise",3028}};for(const auto& c:cats)v.categories.push_back({c.first,c.second*mb});
   for(int d=0;d<6;++d){v.details.emplace_back("targets","target "+std::to_string(d),(300+d*40)*mb);v.details.emplace_back("denoise","denoise "+std::to_string(d),(200+d*30)*mb);}
   sssettings::RamInput ram;ram.valid=true;ram.rss=(2014+j)*mb;ram.textureCopies=83*mb;ram.textureWorkers=115*mb;ram.meshStore=274*mb;ram.hostVisible=402*mb;ram.cacheIndex=9*mb;
   const std::pair<const char*,sssettings::MemoryList> lists[]={{"vram",sssettings::vramList(v)},{"ram",sssettings::ramList(ram)}};
   for(const auto& [side,list]:lists){dom.text(std::string("mem-")+side+"-heading",list.heading);dom.text(std::string("mem-")+side+"-note",list.note);const double largest=list.rows.empty()?0:list.rows.front().bytes;
    for(size_t i=0;i<sssettings::memoryRowSlots;++i){const std::string id=std::string(side)+"-"+std::to_string(i);const bool used=i<list.rows.size();dom.display("mem-row-"+id,used,"flex");if(!used)continue;dom.text("mem-name-"+id,list.rows[i].label);if(legacy)dom.property("mem-name-"+id,"padding-left",list.rows[i].depth?"16dp":"0dp");else dom.indent("mem-name-"+id,list.rows[i].depth?16.f:0.f);dom.text("mem-size-"+id,sssettings::bytesText(list.rows[i].bytes));if(legacy)dom.property("mem-bar-"+id,"width",ssmetrics::number(std::clamp(list.rows[i].bytes/largest*100.,1.,100.),1)+"%");else dom.property("mem-bar-"+id,"transform","scaleX("+ssmetrics::number(std::clamp(list.rows[i].bytes/largest,.01,1.),3)+")");}}}
  {auto passes=kOwnerPasses;for(size_t i=0;i<passes.size();++i)passes[i].ms*=1.+.03*std::sin(tick*.9+double(i));
   // The controller: order and the envelope sentence every 2 s (8 ticks), values in place every tick.
   static std::vector<sssettings::TreeNode> order;const bool reorder=legacy||tick%8==0||order.empty();
   auto nodes=sssettings::passTree(passes,open);dom.text("activeGpuEnvelopes",sssettings::excludedPasses(passes));if(reorder)order=nodes;else for(auto& n:order)for(const auto& m:nodes)if(m.id==n.id){n.ms=m.ms;break;}
   for(size_t slot=0;slot<96;++slot){const auto id=std::to_string(slot);const bool used=slot<order.size();dom.display("gpu-row-"+id,used,"flex");if(!used)continue;const auto& n=order[slot];
    if(legacy)dom.property("gpu-row-"+id,"padding-left",std::to_string(n.depth*14)+"dp");else{dom.property("gpu-toggle-"+id,"transform","translateX("+std::to_string(n.depth*14)+"dp)");dom.indent("gpu-name-"+id,float(n.depth*14));}
    dom.text("gpu-name-"+id,n.label);dom.text("gpu-ms-"+id,ssmetrics::number(n.ms)+" ms");dom.text(legacy?"gpu-toggle-"+id:"gpu-glyph-"+id,n.leaf?"·":open.count(n.id)?"−":"+");}}
  const auto t1=std::chrono::steady_clock::now();if(doc)context->Update();const auto t2=std::chrono::steady_clock::now();
  const double write=std::chrono::duration<double,std::milli>(t1-tGen).count()+0*std::chrono::duration<double,std::milli>(tGen-t0).count(),update=std::chrono::duration<double,std::milli>(t2-t1).count();
  if(tick>=4){cost.writeMs+=write;cost.updateMs+=update;cost.worstWrite=std::max(cost.worstWrite,write);cost.worstUpdate=std::max(cost.worstUpdate,update);}   // (after the first fill)
 }
 cost.writeMs/=ticks-4;cost.updateMs/=ticks-4;cost.lookups=dom.lookups;cost.writes=dom.writes;return cost;}
std::string dropdowns(bool bottom){
 std::string out="<div class=\"settings-card\" style=\"height:"+std::string(bottom?"75%":"300dp")+";\"><h2>Native dropdowns · closed/open/keyboard</h2><p>Production row controls with inert choices. The popup must overlay siblings and remain inside the viewport.</p>";
 const char* kinds[]={"combo_box","radio_group","scroll_list","name_list"};
 for(int c=0;c<4;++c){ssprefs::Placement p{};p.name="fixture";p.kind=kinds[c];p.label=kinds[c];p.binding="Fixture";p.scope="global";p.tooltip="Synthetic choices";p.restart="";p.owner="fixture";ssprefs::State state;state.available=state.enabled=true;for(int i=0;i<20;++i)state.choices.push_back({"Illustrative choice "+std::to_string(i),true,i==3});auto row=ssprefs::row(c,p,state,false);replace(row,"<select ","<select id=\"fixtureSelect"+std::to_string(c)+"\" ");out+=row;}
 return out+"</div><div class=\"settings-card\"><h2>Sibling card behind popup</h2><p>The popup should be above this card.</p></div>";
}
// Synthetic memory hold-backs (the registry's entries as owners publish them): GI held off for
// VRAM and GI resolution reduced (the latter is a fixture-only case: no owner scales GI today).
std::vector<llholdback::Entry> holdEntries(double now){
 llholdback::Entry gi;gi.id="gi";gi.feature="Global illumination";gi.settings={"RenderVKGI"};gi.off=true;gi.restore="when video memory frees and stays free";gi.since=now-140;
 llholdback::Entry scale;scale.id="gi.scale";scale.feature="GI resolution";scale.settings={"RenderVKGIScale"};scale.effective="1/2 resolution";scale.restore="when video memory frees and stays free";scale.since=now-35;
 return {gi,scale};}
ssholds::Budget holdCard(){ssholds::Budget b;const double gb=1024.*1024.*1024.;b.heap=24*gb;b.osBudget=18.7*gb;b.grantTracksOthers=true;return b;}
// The Performance alert and list, filled as the controller fills them (SSNewUISettingsPanels::holds).
void holds(Rml::ElementDocument* doc,bool on){
 const auto view=ssholds::perfView(on?holdEntries(60):std::vector<llholdback::Entry>{},60,holdCard());
 show(doc,"holdAlert",view.show);show(doc,"holdList",view.show);if(!view.show)return;
 text(doc,"holdAlertTitle",view.title);text(doc,"holdAlertItems",view.items);text(doc,"holdAlertBudget",view.budget);text(doc,"holdListBudget",view.budget);
 for(size_t i=0;i<ssholds::rowSlots;++i){const auto id=std::to_string(i);const bool used=i<view.rows.size();show(doc,"hold-row-"+id,used,"flex");if(!used)continue;const auto& r=view.rows[i];text(doc,"hold-name-"+id,r.name);text(doc,"hold-state-"+id,r.state);text(doc,"hold-reason-"+id,r.reason);text(doc,"hold-time-"+id,r.duration);}
}
// Graphics tabs as the controller builds them (compactBody), from shipped defaults with a few
// rows marked Changed (scripts/ui/settings_graphics_states.py writes compact-states.inc).
#if __has_include("compact-states.inc")
std::string graphicsTab(const std::string& tab,float panelWidth,std::string& strip,const std::string& area="Graphics",std::string* quality=nullptr,std::string* banner=nullptr,int pauseOn=-1){
 using namespace ssprefs;std::vector<State> s(std::size(kPlacements));
#include "compact-states.inc"
 // Background pause scenes: "Pause rendering while not focused" ticked (1) or not (0), before the
 // dependencies grey the background FPS limit.
 if(pauseOn>=0)for(size_t i=0;i<s.size();++i)if(std::string_view(kPlacements[i].binding)=="BackgroundPauseRendering"){s[i].checked=pauseOn==1;s[i].value=pauseOn==1?"true":"false";s[i].modified=pauseOn==1;}
 // Hold-back scenes: the user has GI on (a hold-back is only ever published for a feature that is on).
 if(banner)for(size_t i=0;i<s.size();++i)if(std::string_view(kPlacements[i].binding)=="RenderVKGI"&&!s[i].choices.empty()){for(auto& c:s[i].choices)c.selected=false;s[i].choices.back().selected=true;s[i].value=s[i].choices.back().value;}
 applyDependencies(kPlacements,s);GpuCostSnapshot costs;costs.running=true;costs.harvestAge=.2;costs.graphicsSpan=30.;
 costs.passes={{"g_defer_shadowsun",false,2.1},{"g_gi_trace",false,0.},{"c_vcloud_march",true,.16},{"g_defer_sss",false,.27},{"p_dlssrr",false,6.8},{"p_bloom",false,.06}};applyCosts(kPlacements,s,costs);
 if(banner){
  const auto entries=holdEntries(60);ssholds::apply(kPlacements,s,entries);*banner=ssholds::banner(kPlacements,s.size(),entries);}
 Filter f;f.area=area;f.tab=tab;std::set<std::string> expanded={"gi","sun-shadows","hdr","upscale","clouds","probes"};
 int highlighted=-1;if(tab=="Avatars")for(size_t i=0;i<s.size();++i)if(std::string_view(kPlacements[i].binding)=="RenderAvatarComplexityMode"&&!kPlacements[i].hidden){highlighted=int(i);break;}
 strip=tabStrip(tabs(kPlacements,s.size(),f.area),tab);
 if(quality){std::vector<Choice> presetChoices={{"Default",true,false},{"Synthetic fixture setup",true,true}};*quality=qualityArea(kPlacements,s,presetChoices,"Synthetic fixture setup");}
 return compactBody(kPlacements,s,f,0,256,expanded,columnsFor(panelWidth-225),highlighted);}   // every unit: Performance Controls has more than one page of 64
#endif
// NORMAL-TAB POLL COST (owner, 2026-11-25): what ssnewuiprefs.cpp did 4x a second on every normal
// tab, minus the per-placement reads through the legacy controls (viewer-only; 1303 of them, each
// a recursive name walk) -- a full state copy, dependencies, costs and the tab's whole markup,
// compared with the last -- against the event-driven light poll (costs + the shown badges).
#if __has_include("compact-states.inc")
void normalTabPollCost(){
 using namespace ssprefs;std::vector<State> s(std::size(kPlacements));
#include "compact-states.inc"
 GpuCostSnapshot costs;costs.running=true;costs.harvestAge=.2;costs.graphicsSpan=30.;costs.passes={{"g_defer_shadowsun",false,2.1},{"c_vcloud_march",true,.16},{"p_dlssrr",false,6.8},{"p_bloom",false,.06}};
 Filter f;f.area="Graphics";f.tab="Rendering";std::set<std::string> expanded={"gi","sun-shadows","clouds","probes"};std::string last;size_t areaRows=0;for(const auto& p:kPlacements)areaRows+=std::string_view(p.area)==f.area;
 double legacy=0,light=0,worstLegacy=0,worstLight=0;const int ticks=40;std::vector<std::pair<size_t,bool>> costRows;
 applyCosts(kPlacements,s,costs);for(size_t i=0;i<s.size();++i)if(!s[i].cost.empty()&&f.area==kPlacements[i].area)costRows.emplace_back(i,s[i].cost!="off");   // (the last full pass)
 for(int tick=0;tick<ticks;++tick){
  const auto t0=std::chrono::steady_clock::now();
  {std::vector<State> st=s;applyDependencies(kPlacements,st);applyCosts(kPlacements,st,costs);auto markupStates=st;for(auto& x:markupStates)if(!x.cost.empty()){x.cost="-";x.costColor="unavailable";}
   const std::string markup=qualityArea(kPlacements,markupStates,{},"Modified")+compactBody(kPlacements,markupStates,f,0,64,expanded,columnsFor(1400),-1);if(markup!=last)last=markup;}
  const auto t1=std::chrono::steady_clock::now();
  {for(const auto& [i,on]:costRows)applyCost(s[i],kPlacements[i],costs,on);}
  const auto t2=std::chrono::steady_clock::now();
  const double a=std::chrono::duration<double,std::milli>(t1-t0).count(),b=std::chrono::duration<double,std::milli>(t2-t1).count();legacy+=a;light+=b;worstLegacy=std::max(worstLegacy,a);worstLight=std::max(worstLight,b);}
 std::cout<<"NORMAL TAB POLL: old "<<legacy/ticks<<" ms (worst "<<worstLegacy<<") + "<<std::size(kPlacements)<<" legacy control reads; light "<<light/ticks<<" ms (worst "<<worstLight<<"), no reads; a full pass now reads "<<areaRows<<" placements (the shown area), only on a change\n";
}
#endif
std::string presets(){std::vector<ssprefs::State> states;std::vector<ssprefs::Choice> choices={{"Illustrative low preset"},{"Illustrative medium preset"},{"Illustrative high preset"}};auto body=ssprefs::qualityArea(ssprefs::kPlacements,states,choices,"Modified");replace(body,"<select ","<select id=\"fixturePreset\" ");return body;}

}
int main(int argc,char** argv){try{
 require(argc==5,"root output width height");require(std::getenv("LIBGL_ALWAYS_SOFTWARE")&&std::string(std::getenv("LIBGL_ALWAYS_SOFTWARE"))=="1","software required");const std::filesystem::path root=argv[1],out=argv[2];const int width=std::stoi(argv[3]),height=std::stoi(argv[4]);std::filesystem::create_directories(out);
 auto display=eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA,EGL_DEFAULT_DISPLAY,nullptr);require(display!=EGL_NO_DISPLAY&&eglInitialize(display,nullptr,nullptr),"EGL");require(eglBindAPI(EGL_OPENGL_API),"GL api");const EGLint cfg[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_DEPTH_SIZE,24,EGL_STENCIL_SIZE,8,EGL_NONE};EGLConfig config{};EGLint count=0;require(eglChooseConfig(display,cfg,&config,1,&count)&&count==1,"EGL config");const EGLint surf[]={EGL_WIDTH,width,EGL_HEIGHT,height,EGL_NONE};auto surface=eglCreatePbufferSurface(display,config,surf);const EGLint ctx[]={EGL_CONTEXT_MAJOR_VERSION,3,EGL_CONTEXT_MINOR_VERSION,3,EGL_CONTEXT_OPENGL_PROFILE_MASK,EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,EGL_NONE};auto gl=eglCreateContext(display,config,EGL_NO_CONTEXT,ctx);require(eglMakeCurrent(display,surface,surface,gl),"current");require(RmlGL3::Initialize(),"GL3");require(std::string(reinterpret_cast<const char*>(glGetString(GL_RENDERER))).find("llvmpipe")!=std::string::npos,"refuse hardware");
 {Renderer renderer;renderer.SetViewport(width,height);System system;Rml::SetRenderInterface(&renderer);Rml::SetSystemInterface(&system);require(Rml::Initialise(),"Rml init");sssettings::registerGraphElement();for(const char* font:{"Inter-Regular.ttf","Inter-Bold.ttf"})require(Rml::LoadFontFace((root/"indra/newview/fontsets"/font).string()),"font");
  for(float density:{1.f,1.5f})for(bool light:{false,true}){
   auto* context=Rml::CreateContext("settings-round3",{width,height});context->SetDensityIndependentPixelRatio(density);
   const std::vector<std::string> scenes={"cost-performance","scroll-performance","scroll-about","scroll-debug-then-performance","scroll-debug-then-about","about-start","about-credits","about-licences","performance-rest","performance-framegen","performance-filling","performance-narrow","performance-memory","performance-expanded","performance-tree-deep","debug-rest","debug-search","debug-bool","debug-number","debug-pending","debug-invalid","debug-string","debug-vector","debug-colour","debug-long-name","debug-u32","debug-s32","debug-vector3d","debug-vector4","debug-quaternion","debug-rect","debug-colour3","debug-uuid","debug-llsd","dropdown-closed","dropdown-open","dropdown-audio-open","dropdown-list-open","dropdown-names-open","dropdown-preset-closed","dropdown-preset-open","dropdown-scope-closed","dropdown-scope-open","debug-scope-closed","debug-scope-open","performance-strategy-closed","performance-strategy-open","dropdown-bottom-closed","dropdown-bottom-open","monitor-frame","monitor-cpu","monitor-gpu","monitor-network","monitor-memory","graphics-Rendering","graphics-Display","graphics-Avatars","graphics-Effects","graphics-VR","graphics-World detail","graphics-wide-Rendering","graphics-holds-Rendering","graphics-holds-World detail","performance-holds","performance-holds-memory","graphics-pause-on-Display","graphics-pause-off-Display","performance-paused","area-Sound and voice:UI sounds","area-Sound and voice:Sound","area-Sound and voice:Voice","area-Controls:Key bindings","area-Network and updates:Updates and cache","area-Interface:Skins and fonts","area-Chat and people:Alerts","area-Chat and people:Conversations","area-Camera and movement:Camera","area-Combat:Combat","area-Interface:Name tags","area-Performance:Controls","tip-below-Display:RenderFarClip","tip-above-Display:RenderVKRayTracing","tip-below-Rendering:RenderShadowDetail","tip-below-Effects:RenderVKMotionBlur"};
   for(const auto& scene:scenes){
    if(const char* wanted=std::getenv("SL_SETTINGS_CASE");wanted&&scene.find(wanted)==std::string::npos)continue;
    // The full required scale matrix is dark; theme-specific controls/cards also get light inspection.
    if(light && (scene.find("graphics-")==0||scene.find("area-")==0) && scene!="graphics-Avatars" && scene!="graphics-holds-Rendering" && scene!="graphics-pause-on-Display")continue;
    if(light && scene.find("graphics-")!=0 && scene.find("area-")!=0 && scene.find("tip-")!=0 && scene.find("dropdown")!=0 && scene.find("scope")==std::string::npos && scene.find("strategy")==std::string::npos && scene!="about-start" && scene!="debug-colour" && scene!="performance-rest" && scene!="performance-holds" && scene!="performance-paused")continue;
    if(scene=="cost-performance"){
     if(light)continue;
#if __has_include("compact-states.inc")
     if(density==1)normalTabPollCost();
#endif
     auto* doc=context->LoadDocumentFromMemory(markup("Performance",sssettings::performanceShell(),std::min(3200.f,width/density-40),height/density-30,false),"settings-round3");require(doc,"document");doc->Show();
     for(const char* id:{"prefsPresets","prefsGroups","prefsMetricSearch","prefsPerfNav","prefsPrevious","prefsNext","prefsToolbar"})show(doc,id,false);
     tree(doc,6);context->Update();context->Update();
     // The round-3 document: the same page with ~1000 per-segment nodes in the plots.
     std::string legacyShell=sssettings::performanceShell();replace(legacyShell,"<sllive","<span");replace(legacyShell,"</sllive>","</span>");
     auto* legacyDoc=context->LoadDocumentFromMemory(markup("Performance",legacyShell,std::min(3200.f,width/density-40),height/density-30,false),"settings-round3");require(legacyDoc,"legacy document");legacyDoc->Show();
     for(const char* id:{"prefsPresets","prefsGroups","prefsMetricSearch","prefsPerfNav","prefsPrevious","prefsNext","prefsToolbar"})show(legacyDoc,id,false);
     for(const auto& f:sssettings::families){std::string nodes;for(int i=1;i<4;++i)nodes+="<div class=\"family-guide\" style=\"top:"+std::to_string(i*25)+"%;\"></div>";
      for(int t=0;t<(*f.second?2:1);++t)for(size_t i=0;i+1<sssettings::graphPoints;++i)nodes+="<div id=\"line-"+std::string(f.id)+"-"+std::to_string(t)+"-"+std::to_string(i)+"\" style=\"position:absolute;left:0;top:0;width:100dp;height:1.5dp;background-color:#6aafff;transform-origin:0 0;transform:scale(0);\"></div>";
      if(f.spikes)for(size_t i=0;i<sssettings::graphPoints;++i)nodes+="<div id=\"spike-"+std::string(f.id)+"-"+std::to_string(i)+"\" style=\"position:absolute;left:0;top:0;width:2dp;height:100dp;background-color:#ff8a80;transform-origin:0 0;transform:scale(0);\"></div>";
      legacyDoc->GetElementById("plot-"+std::string(f.id))->SetInnerRML(nodes);}
     gLegacyMarkup=true;tree(legacyDoc,6);gLegacyMarkup=false;doc->Hide();context->Update();context->Update();
     const auto before=refreshCost(context,legacyDoc,density,true,system);legacyDoc->Close();doc->Show();context->Update();context->Update();
     const auto after=refreshCost(context,doc,density,false,system);
     const auto model=refreshCost(context,nullptr,density,false,system);   // the same refresh with no document: model + text only
     std::cout<<"REFRESH MODEL ONLY: "<<model.writeMs<<" ms (worst "<<model.worstWrite<<")\n";
     std::cout<<"REFRESH COST scale "<<density<<" "<<width<<"x"<<height<<": legacy writes "<<before.writeMs<<" ms (worst "<<before.worstWrite<<"), update "<<before.updateMs<<" ms (worst "<<before.worstUpdate<<"), "<<before.lookups<<" document lookups; retained writes "<<after.writeMs<<" ms (worst "<<after.worstWrite<<"), update "<<after.updateMs<<" ms (worst "<<after.worstUpdate<<"), "<<after.lookups<<" lookups, "<<after.writes<<" writes\n";
     require(after.writeMs<before.writeMs,"retained writes cost less than per-write lookups");
     glClearColor(.08f,.10f,.13f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);renderer.BeginFrame();context->Render();renderer.EndFrame();
     save(out/(std::string("cost-performance-dark-scale")+(density==1?"1":"1.5")+".png"),width,height);
     doc->Close();context->Update();continue;
    }
    if(scene.find("scroll-")==0){
     if(light)continue;
     // Scroll extent across the state transitions the owner hit: a Debug visit first (Debug's
     // #prefsRows overflow), banners appearing / disappearing, a window resize. Each step asserts
     // the page scrolls to its last pixel with the wheel; the PNG is the page scrolled to the end.
     const bool toAbout=scene.find("about")!=std::string::npos,afterDebug=scene.find("debug")!=std::string::npos;
     const std::string area=toAbout?"About Slipstream":"Performance";
     const float panelW=std::min(1180.f,width/density-40),panelH=std::min(760.f,height/density-30);
     auto* doc=context->LoadDocumentFromMemory(markup(area,toAbout?about():sssettings::performanceShell(),panelW,panelH,false),"settings-round3");require(doc,"document");doc->Show();
     for(const char* id:{"prefsPresets","prefsGroups","prefsMetricSearch","prefsPerfNav","prefsPrevious","prefsNext","prefsToolbar"})show(doc,id,false);
     std::map<std::string,sssettings::Scale> sc;if(!toAbout){memory(doc);graphs(doc,60,density,300,sc);}context->Update();context->Update();
     auto* rows=doc->GetElementById("prefsRows");
     const auto wheelToEnd=[&](const std::string& step){context->Update();rows->SetScrollTop(0);context->Update();
      const float extent=rows->GetScrollHeight()-rows->GetClientHeight();
      context->ProcessMouseMove(int(rows->GetAbsoluteLeft()+rows->GetClientWidth()/2),int(rows->GetAbsoluteTop()+rows->GetClientHeight()/2),0);
      for(int i=0;i<400&&rows->GetScrollTop()<extent-1;++i){context->ProcessMouseWheel(Rml::Vector2f(0.f,6.f),0);system.at+=.05;context->Update();}   // (smooth scrolling runs on time)
      std::cout<<scene<<" "<<step<<": extent "<<extent<<" scrolled "<<rows->GetScrollTop()<<"\n";
      return extent>20*density&&rows->GetScrollTop()>=extent-1;};
     // Every from -> to pair: the overflow writes of both controllers on an area switch,
     // old (5818ee1cc3) and fixed. Only the fixed path may scroll after every predecessor; the
     // old one fails exactly when the previous page was Advanced / Debug (the owner's repro).
     if(!afterDebug){
      const auto dedicated=[](const std::string& a){return a=="About Slipstream"||a=="Debug settings"||a=="Performance";};
      for(bool fixed:{false,true})for(const auto* from:ssprefs::kAreas){
       if(std::string(from)==area)continue;
       rows->RemoveProperty("overflow-y");std::string previous="Graphics";
       for(const std::string next:{std::string(from),area}){
        if(dedicated(next)){if(fixed)rows->SetProperty("overflow-y",sssettings::rowsOverflow(next));else if(next=="Debug settings")rows->SetProperty("overflow-y","hidden");}
        else if(dedicated(previous))rows->RemoveProperty("overflow-y");   // ssnewuiprefs.cpp leaving the dedicated path
        previous=next;}
       const bool ok=wheelToEnd(std::string(fixed?"fixed":"old")+" from "+from);
       if(fixed)require(ok,std::string("page scrolls to its end when entered from ")+from);
       else require(ok==(std::string(from)!="Debug settings"),std::string("old path: only a Debug predecessor breaks scrolling; from ")+from);
      }
      rows->RemoveProperty("overflow-y");
     }
     if(afterDebug){
      rows->SetProperty("overflow-y","hidden");   // what Debug left behind (ssnewuisettingspanels.cpp:1071 at 5818ee1cc3)
      require(!wheelToEnd("old: Debug's overflow kept"),"control: Debug's hidden overflow blocks the wheel (the reported state)");
      rows->SetProperty("overflow-y",sssettings::rowsOverflow(area));   // the fix: every dedicated entry sets it
     }else rows->SetProperty("overflow-y",sssettings::rowsOverflow(area));
     require(wheelToEnd("entered"),"page scrolls to its end after entering");
     if(auto* pause=doc->GetElementById("pauseAlert")){pause->SetProperty("display","block");require(wheelToEnd("pause banner shown"),"scrolls with the pause banner");pause->SetProperty("display","none");require(wheelToEnd("pause banner hidden"),"scrolls after the banner hides");}
     Rml::Element* body=doc;body->SetProperty("height",ssmetrics::number(panelH*.7)+"dp");require(wheelToEnd("window shorter"),"scrolls after a resize");
     body->SetProperty("height",ssmetrics::number(panelH)+"dp");require(wheelToEnd("window restored"),"scrolls after the resize back");
     glClearColor(.08f,.10f,.13f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);renderer.BeginFrame();context->Render();renderer.EndFrame();
     const std::string stem=scene+"-bottom-dark-scale"+(density==1?"1":"1.5");save(out/(stem+".png"),width,height);std::cout<<stem<<" PASS\n";
     doc->Close();context->Update();continue;
    }
    gFramegen=scene=="performance-framegen";
    const bool perf=scene.find("performance")==0,debug=scene.find("debug")==0,aboutScene=scene.find("about")==0,dropdown=scene.find("dropdown")==0,monitor=scene.find("monitor")==0;
    // r4 tooltips: "tip-below-<tab>:<setting>" draws that Graphics tab with the row's tip card shown as the
    // window shows it on a rest (tipCard, tipPlace); "tip-above-" first scrolls the row to the page's end.
    const bool tipScene=scene.find("tip-")==0;const bool tipAbove=scene.find("tip-above-")==0;
    const std::string tipTab=tipScene?scene.substr(10,scene.find(':')-10):"",tipKey=tipScene?scene.substr(scene.find(':')+1):"";
    const bool otherArea=scene.find("area-")==0;const bool graphicsScene=scene.find("graphics-")==0||otherArea||tipScene;const bool wideGraphics=scene.find("graphics-wide-")==0;const bool holdScene=scene.find("-holds")!=std::string::npos;
    std::string area=aboutScene?"About Slipstream":debug?"Debug settings":dropdown||graphicsScene?"Graphics":"Performance";
    const float panelWidth=monitor?540:(scene=="performance-narrow"||(graphicsScene&&!wideGraphics))?std::min(1180.f,width/density-40):std::min(3200.f,width/density-40);
    std::string strip;
    std::string body=aboutScene?about():debug?sssettings::debugShell():dropdown?(scene.find("preset")!=std::string::npos?presets():dropdowns(scene.find("bottom")!=std::string::npos)):graphicsScene?std::string():sssettings::performanceShell(monitor?scene.substr(8):"");
#if __has_include("compact-states.inc")
    std::string quality,banner;
    const bool pauseScene=scene.find("graphics-pause-")==0;const int pauseOn=pauseScene?(scene.find("graphics-pause-on-")==0?1:0):-1;
    if(graphicsScene&&!otherArea)body=graphicsTab(tipScene?tipTab:scene.substr(pauseScene?(pauseOn?18:19):wideGraphics?14:holdScene?15:9),panelWidth,strip,"Graphics",&quality,holdScene?&banner:nullptr,pauseOn);
    if(otherArea){const auto colon=scene.find(':');area=scene.substr(5,colon-5);body=graphicsTab(scene.substr(colon+1),panelWidth,strip,area);}
#else
    if(graphicsScene)continue;
#endif
    std::string rml=markup(area,body,panelWidth,monitor?450:height/density-30,light,monitor);
    if(!quality.empty())replace(rml,"<div id=\"prefsPresets\"></div>","<div id=\"prefsPresets\">"+quality+"</div>");
    if(!banner.empty())replace(rml,"<div id=\"prefsHolds\"></div>","<div id=\"prefsHolds\">"+banner+"</div>");
    if(graphicsScene)replace(rml,"<div id=\"prefsGroups\" role=\"tablist\" aria-label=\"Settings collections\"></div>","<div id=\"prefsGroups\" role=\"tablist\" aria-label=\"Settings collections\">"+strip+"</div>");auto* doc=context->LoadDocumentFromMemory(rml,"settings-round3");require(doc,"document");doc->Show();sssettings::ReadonlyText readonly;doc->AddEventListener("keydown",&readonly,true);doc->AddEventListener("textinput",&readonly,true);
    if(dropdown){Rml::ElementList selectors;doc->GetElementById("prefsToolbar")->GetElementsByTagName(selectors,"select");require(selectors.size()==1,"main scope selector");selectors.front()->SetId("fixtureScope");}
    if(perf||debug)show(doc,"prefsToolbar",false);
    for(const char* id:{"prefsPresets","prefsGroups","prefsMetricSearch","prefsPerfNav","prefsPrevious","prefsNext"})if(!(graphicsScene&&std::string(id)=="prefsGroups")&&!(!quality.empty()&&std::string(id)=="prefsPresets"))show(doc,id,false);context->Update();context->Update();if(debug)prepareDebug(doc,scene);
    if(aboutScene){auto* rows=doc->GetElementById("prefsRows");const char* id=scene=="about-credits"?"slipstream_contributor_names":scene=="about-licences"?"licenses_editor":"support_editor";auto* target=doc->GetElementById(id);require(target,"about section");context->Update();rows->SetScrollTop(rows->GetScrollTop()+target->GetAbsoluteTop()-rows->GetAbsoluteTop()-30*density);auto* input=dynamic_cast<Rml::ElementFormControlTextArea*>(target);require(input,"selectable text");const auto before=input->GetValue();input->Focus();context->ProcessTextInput("x");require(input->GetValue()==before,"read-only text refuses mutation");input->SetSelectionRange(0,int(before.size()));context->ProcessKeyDown(Rml::Input::KI_C,Rml::Input::KM_CTRL);require(system.clipboard==before,"About full text selects and copies");input->SetSelectionRange(0,0);context->Update();for(const char* name:{"support_editor","slipstream_contributor_names","tpv_names","licenses_editor"}){auto* e=doc->GetElementById(name);if(e->GetScrollHeight()>e->GetClientHeight()+2*density)std::cerr<<"ABOUT "<<name<<" client="<<e->GetClientHeight()<<" scroll="<<e->GetScrollHeight()<<" parent="<<e->GetParentNode()->GetClientHeight()<<" measure="<<e->GetParentNode()->GetFirstChild()->GetClientHeight()<<"\n";require(e->GetScrollHeight()<=e->GetClientHeight()+2*density,"About content height, no inner scrolling");}}
    // Hold-back Graphics scenes: the banner stays above the tabs; the rows scroll to the first held setting
    // (as the banner's buttons do), so the inline notes are in view too.
    if(holdScene&&graphicsScene){context->Update();auto* rows=doc->GetElementById("prefsRows");Rml::Element* target=nullptr;for(size_t i=0;i<std::size(ssprefs::kPlacements)&&!target;++i)if(std::string_view(ssprefs::kPlacements[i].binding)=="RenderVKGI"||std::string_view(ssprefs::kPlacements[i].binding)=="RenderMaxTextureResolution")target=doc->GetElementById("feature-"+std::to_string(i))?doc->GetElementById("feature-"+std::to_string(i)):doc->GetElementById("pref-"+std::to_string(i));if(target&&target->GetAbsoluteTop()>rows->GetAbsoluteTop())rows->SetScrollTop(rows->GetScrollTop()+target->GetAbsoluteTop()-rows->GetAbsoluteTop()-40*density);context->Update();}
    // Background pause scenes: the rows scroll to the Frame pacing card (the checkbox beside the background FPS limit).
    if(pauseScene){context->Update();auto* rows=doc->GetElementById("prefsRows");Rml::Element* target=nullptr;for(size_t i=0;i<std::size(ssprefs::kPlacements)&&!target;++i)if(std::string_view(ssprefs::kPlacements[i].binding)=="RenderVSyncEnable"&&std::string_view(ssprefs::kPlacements[i].area)=="Graphics"&&!ssprefs::kPlacements[i].hidden)target=doc->GetElementById("pref-"+std::to_string(i));require(target,"Frame pacing rows rendered");if(target->GetAbsoluteTop()>rows->GetAbsoluteTop())rows->SetScrollTop(rows->GetScrollTop()+target->GetAbsoluteTop()-rows->GetAbsoluteTop()-60*density);context->Update();}
    if(tipScene)
    {
     context->Update();auto* rows=doc->GetElementById("prefsRows");int index=-1;
     for(size_t i=0;i<std::size(ssprefs::kPlacements)&&index<0;++i)if(std::string_view(ssprefs::kPlacements[i].binding)==tipKey&&std::string_view(ssprefs::kPlacements[i].area)=="Graphics"&&!ssprefs::kPlacements[i].hidden)index=int(i);
     require(index>=0,"tip row in the catalog");
     Rml::Element* row=doc->GetElementById("pref-"+std::to_string(index));if(!row)row=doc->GetElementById("feature-head-"+std::to_string(index));require(row,"tip row rendered");
     require(ssprefs::tipRow(row->GetId())==index,"the card finds its row by the row's id");
     if(tipAbove)rows->SetScrollTop(rows->GetScrollTop()+row->GetAbsoluteTop()+row->GetOffsetHeight()-rows->GetAbsoluteTop()-rows->GetClientHeight()+4*density);
     else if(row->GetAbsoluteTop()>rows->GetAbsoluteTop()+80*density)rows->SetScrollTop(rows->GetScrollTop()+row->GetAbsoluteTop()-rows->GetAbsoluteTop()-80*density);   // room under it
     context->Update();
     Rml::ElementList names;row->GetElementsByClassName(names,"sname");require(!names.empty(),"row name");
     const auto card=ssprefs::tipCard(ssprefs::kPlacements[index],ssprefs::State(),names.front()->GetInnerRML());require(!card.title.empty()&&!card.what.empty(),"tip text");
     auto* wrap=doc->GetElementById("prefsTip");require(wrap,"tip card element");
     std::string inner="<div class=\"tipcard\"><div class=\"tt\">"+card.title+"</div><div class=\"tw\">"+ssprefs::escape(card.what)+"</div>";
     if(!card.low.empty())inner+="<div class=\"ts\"><div class=\"lo\"><span class=\"chev left\"></span>"+ssprefs::escape(card.low)+"</div><div class=\"hi\">"+ssprefs::escape(card.high)+"<span class=\"chev right\"></span></div></div>";
     if(!card.cost.empty())inner+="<div class=\"tc\">"+ssprefs::escape(card.cost)+"</div>";
     wrap->SetInnerRML(inner+"</div>");
     for(int pass=0;pass<2;++pass)   // as the window does: laid out once, then placed with its height
     {
      context->Update();Rml::Element* parent=wrap->GetOffsetParent()?wrap->GetOffsetParent():doc;
      const float ox=parent->GetAbsoluteLeft(),oy=parent->GetAbsoluteTop();
      const auto place=ssprefs::tipPlace((row->GetAbsoluteLeft()-ox)/density,(row->GetAbsoluteTop()-oy)/density,row->GetOffsetWidth()/density,row->GetOffsetHeight()/density,
                                         parent->GetClientWidth()/density,std::min(parent->GetClientHeight(),rows->GetAbsoluteTop()+rows->GetClientHeight()-oy)/density,wrap->GetOffsetHeight()/density);
      wrap->SetProperty("width",std::to_string(int(place.width))+"dp");wrap->SetProperty("left",std::to_string(int(place.left))+"dp");wrap->SetProperty("top",std::to_string(int(place.top))+"dp");
     }
     wrap->SetClass("shown",true);context->Update();
     const float cardTop=wrap->GetAbsoluteTop(),cardBottom=cardTop+wrap->GetOffsetHeight(),rowTop=row->GetAbsoluteTop(),rowBottom=rowTop+row->GetOffsetHeight();
     require(cardBottom<=rowTop+1||cardTop>=rowBottom-1,"the card never covers its row");
     require(tipAbove?cardBottom<=rowTop+1:cardTop>=rowBottom-1,"under the row, over it at the page's end");
     require(cardBottom<=rows->GetAbsoluteTop()+rows->GetClientHeight()+1,"never over the footer's buttons");
     require(cardTop>=doc->GetAbsoluteTop()-1&&cardBottom<=doc->GetAbsoluteTop()+doc->GetOffsetHeight()+1,"inside the window");
    }
    std::map<std::string,sssettings::Scale> scales;const double retained=scene=="performance-filling"?14.:300.;
    if(perf&&scene!="performance-strategy-closed"&&scene!="performance-strategy-open"){memory(doc);holds(doc,holdScene);if(scene=="performance-paused")show(doc,"pauseAlert",true);context->Update();}
    if(scene=="performance-expanded"||scene=="performance-tree-deep"||scene=="performance-memory"||scene=="performance-holds-memory"){if(scene!="performance-memory"&&scene!="performance-holds-memory")tree(doc,scene=="performance-tree-deep"?4:2);graphs(doc,60,density,retained,scales);context->Update();auto* page=doc->GetElementById("prefsRows");auto* target=scene=="performance-memory"||scene=="performance-holds-memory"?doc->GetElementById("memoryBreakdown"):doc->GetElementById("activeGpuRows")->GetParentNode();page->SetScrollTop(page->GetScrollTop()+target->GetAbsoluteTop()-page->GetAbsoluteTop()-30*density);context->Update();}
    if(dropdown&&scene.find("bottom")!=std::string::npos){auto* e=doc->GetElementById("fixtureSelect2");e->SetProperty("position","fixed");e->SetProperty("bottom","80dp");e->SetProperty("width","280dp");e->SetProperty("left","300dp");context->Update();}
    const bool selectorOpen=scene.find("open")!=std::string::npos;
    const std::string selectorId=debug?"debugScope":perf?"tuneStrategy":scene.find("preset")!=std::string::npos?"fixturePreset":scene.find("scope")!=std::string::npos?"fixtureScope":scene.find("bottom")!=std::string::npos||scene.find("list")!=std::string::npos?"fixtureSelect2":scene.find("names")!=std::string::npos?"fixtureSelect3":scene.find("audio")!=std::string::npos?"fixtureSelect1":"fixtureSelect0";
    if((dropdown||debug||perf)&&selectorOpen){auto* select=dynamic_cast<Rml::ElementFormControlSelect*>(doc->GetElementById(selectorId));select->Focus();require(ssnewui::dropdownKey(context,KEY_RETURN,MASK_NONE),"keyboard opens select");require(select->IsSelectBoxVisible(),"actual native popup open");const int before=select->GetSelection();require(ssnewui::dropdownKey(context,KEY_DOWN,MASK_NONE)&&select->GetSelection()==before+1,"keyboard navigates select");context->Update();}
    const int frames=scene=="performance-rest"&&!light?3:1;Rml::Element* focus=doc->GetElementById("tuneTarget");if(focus){value(doc,"tuneTarget","60");if(!selectorOpen)focus->Focus();}std::array<float,4> bounds{};size_t baseline=0;
    for(int frame=0;frame<frames;++frame){system.at=60+frame;if(perf||monitor)graphs(doc,60+frame,density,retained,scales,frame==0,scene=="performance-paused");context->Update();glClearColor(.08f,.10f,.13f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);renderer.BeginFrame();context->Render();renderer.EndFrame();
     if(perf){auto* card=doc->GetElementById("family-frame");const std::array<float,4> now={card->GetAbsoluteLeft(),card->GetAbsoluteTop(),card->GetOffsetWidth(),card->GetOffsetHeight()};if(frame==0){bounds=now;baseline=renderer.smallCompiles;}else {require(bounds==now,"graph layout stable between 1 s frames");require(context->GetFocusElement()==focus,"graph updates preserve input focus");(void)baseline;}}
     const std::string stem=scene+"-"+(light?"light":"dark")+"-scale"+(density==1?"1":"1.5")+(frames>1?"-t"+std::to_string(frame):"");save(out/(stem+".png"),width,height);
     std::ofstream geometry(out/(stem+".json"));geometry<<"{\"regions\":{\"page\":[";auto* region=doc->GetElementById(monitor?"monitorContent":"prefsRows");geometry<<region->GetAbsoluteLeft()<<","<<region->GetAbsoluteTop()<<","<<region->GetClientWidth()<<","<<region->GetClientHeight()<<"]";Rml::ElementList editors;doc->GetElementsByClassName(editors,"debug-editor");if(!editors.empty()){auto* e=editors[0];geometry<<",\"editor\":["<<e->GetAbsoluteLeft()<<","<<e->GetAbsoluteTop()<<","<<e->GetClientWidth()<<","<<e->GetClientHeight()<<"]";}geometry<<"}}\n";
     std::cout<<stem<<" PASS\n";
    }
    if((dropdown||debug||perf)&&selectorOpen){auto* select=dynamic_cast<Rml::ElementFormControlSelect*>(context->GetFocusElement());require(select,"focused select");auto* popup=select->GetOption(0)->GetParentNode();require(popup->IsVisible(true)&&popup->GetOffsetWidth()+2*density>=select->GetOffsetWidth(),"popup visible and at least field width");require(popup->GetAbsoluteTop()>=-1&&popup->GetAbsoluteTop()+popup->GetOffsetHeight()<=height+1&&popup->GetAbsoluteLeft()>=-1&&popup->GetAbsoluteLeft()+popup->GetOffsetWidth()<=width+1,"popup inside viewport in both axes");context->ProcessMouseMove(int(popup->GetAbsoluteLeft()+20*density),int(popup->GetAbsoluteTop()+15*density),0);bool hit=false;for(auto* e=context->GetHoverElement();e;e=e->GetParentNode())if(e==popup)hit=true;require(hit,"popup hit-tests above sibling cards");const float scroll=popup->GetScrollTop();context->ProcessMouseWheel(3.f,0);context->Update();require(popup->GetScrollTop()>=scroll,"popup wheel scroll");require(select&&ssnewui::dropdownKey(context,KEY_ESCAPE,MASK_NONE)&&!select->IsSelectBoxVisible(),"Escape closes popup without closing Settings");}
    {Rml::ElementList selectors;doc->GetElementsByTagName(selectors,"select");for(auto* select:selectors)if(select->IsVisible(true)){Rml::Element *v=nullptr,*arrow=nullptr;for(int i=0;i<select->GetNumChildren(true);++i){auto* c=select->GetChild(i);if(c->GetTagName()=="selectvalue")v=c;if(c->GetTagName()=="selectarrow")arrow=c;}require(v&&arrow&&v->GetAbsoluteLeft()+v->GetBox().GetSize(Rml::BoxArea::Padding).x<=arrow->GetAbsoluteLeft()-2*density,"selected value leaves room for chevron");}}

    if(debug){Rml::ElementList rows;doc->GetElementsByClassName(rows,"debug-key");require(rows.size()==24,"fixed virtual row pool");for(auto* row:rows)require(row->GetOffsetHeight()<=26*density,"single-height Debug rows");}
    doc->RemoveEventListener("keydown",&readonly,true);doc->RemoveEventListener("textinput",&readonly,true);doc->Close();context->Update();
   }
#if __has_include("compact-states.inc")
   // CHECKBOX ROW EVENTS through the live window's path: the real compactBody markup (its data-event
   // attributes kept, unlike the screenshots), a "prefs" data model bound like PreferencesWindow's, and a
   // click on every check_box row's switch must call toggle(index) for THAT row (the background-pause
   // report: a switch that called nothing). Both placements of BackgroundPauseRendering are required.
   if(density==1.f&&!light){
    std::vector<int> toggles,features;int others=0;
    auto model=context->CreateDataModel("prefs");require(bool(model),"prefs model");
    model.BindEventCallback("toggle",[&](Rml::DataModelHandle,Rml::Event&,const Rml::VariantList& a){toggles.push_back(a.empty()?-1:a[0].Get<int>());});
    model.BindEventCallback("featureToggle",[&](Rml::DataModelHandle,Rml::Event&,const Rml::VariantList& a){features.push_back(a.empty()?-1:a[0].Get<int>());});
    for(const char* name:{"edit","reset","expand","action","prepare","invert","binding","listPage","avatarAction","presetAction","graphicsPreset","liveCosts"})
     model.BindEventCallback(name,[&](Rml::DataModelHandle,Rml::Event&,const Rml::VariantList&){++others;});
    size_t clicked=0;std::set<std::string> pauseAreas;
    for(const auto& [area,tab]:std::vector<std::pair<std::string,std::string>>{{"Graphics","Display"},{"Graphics","Rendering"},{"Graphics","Effects"},{"Graphics","World detail"},{"Graphics","Avatars"},{"Graphics","VR"},{"Performance","Controls"}}){
     std::string strip;const std::string body=graphicsTab(tab,1180,strip,area);
     auto* doc=context->LoadDocumentFromMemory("<rml><head><style>body{width:1200px;height:2000px;} button{display:inline-block;width:40px;height:20px;}</style></head><body data-model=\"prefs\">"+body+"</body></rml>","toggle-events");
     require(doc,"toggle event document");doc->Show();context->Update();
     Rml::ElementList buttons;doc->GetElementsByTagName(buttons,"button");
     for(auto* b:buttons){
      Rml::Element* row=b;while(row&&row->GetId().compare(0,5,"pref-")!=0)row=row->GetParentNode();
      if(!row||b->HasAttribute("disabled"))continue;
      const int id=std::stoi(row->GetId().substr(5));const auto& pl=ssprefs::kPlacements[size_t(id)];
      if(std::string_view(pl.kind)!="check_box"||!b->IsClassSet("pref-toggle"))continue;
      toggles.clear();features.clear();b->Click();
      if(row->IsClassSet("feature-head")||row->IsClassSet("feat")){   // a feature's own switch (its card head): featureToggle(row)
       require(features.size()==1&&features[0]==id&&toggles.empty(),std::string("feature switch of ")+pl.binding+" did not call featureToggle(own row)");
       ++clicked;continue;}
      require(toggles.size()==1,std::string("switch of ")+pl.area+" / "+pl.binding+" called toggle "+std::to_string(toggles.size())+" times");
      require(toggles[0]==id,std::string("switch of ")+pl.binding+" toggled row "+std::to_string(toggles[0])+", not its own "+std::to_string(id));
      ++clicked;if(std::string_view(pl.binding)=="BackgroundPauseRendering")pauseAreas.insert(pl.area);
     }
     doc->Close();context->Update();
    }
    require(clicked>10,"check_box switches found and clicked");
    require(pauseAreas.size()==2,"BackgroundPauseRendering's switch calls toggle in Graphics and in Performance quick settings");
    context->RemoveDataModel("prefs");
    std::cout<<"Checkbox switch events PASS: "<<clicked<<" switches each call toggle(own row); pause rendering in both placements\n";
   }
#endif
   {
    sssettings::CallbackGate gate;int commits=0;bool backendCheck=true;std::string backendSelect="1";auto model=context->CreateDataModel("settingsfeedback");require(bool(model),"feedback model");model.BindEventCallback("commit",gate.accept([&](Rml::DataModelHandle,Rml::Event& event,const Rml::VariantList&){auto* target=event.GetTargetElement();if(target->GetId()=="check"){const bool desired=target->HasAttribute("checked");if(desired==backendCheck)return;backendCheck=desired;}else{auto* control=dynamic_cast<Rml::ElementFormControl*>(target);if(control->GetValue()==backendSelect)return;backendSelect=control->GetValue();}++commits;}));Rml::ElementDocument* feedback=nullptr;
    {sssettings::CallbackGate::Update update(gate);feedback=context->LoadDocumentFromMemory("<rml><body data-model=\"settingsfeedback\"><input id=\"check\" type=\"checkbox\" data-event-change=\"commit()\"/><select id=\"select\" data-event-change=\"commit()\"><option value=\"0\">Zero</option><option value=\"1\">One</option></select></body></rml>");require(feedback,"feedback document");feedback->Show();context->Update();feedback->GetElementById("check")->SetAttribute("checked",true);auto* select=dynamic_cast<Rml::ElementFormControlSelect*>(feedback->GetElementById("select"));select->SetValue("1");}
    context->Update();require(commits==0,"backend form refresh causes no commits");feedback->GetElementById("check")->Click();require(commits==1,"user checkbox commits once");auto* select=dynamic_cast<Rml::ElementFormControlSelect*>(feedback->GetElementById("select"));select->SetSelection(0);require(commits==2,"user dropdown commits once");feedback->Close();context->Update();context->RemoveDataModel("settingsfeedback");std::cout<<"Native feedback gate PASS: backend 0 commits, user checkbox/select exactly once\n";
   }
   {auto* lifetime=context->LoadDocumentFromMemory("<rml><body><textarea readonly=\"readonly\"/></body></rml>");require(lifetime,"listener lifetime document");{sssettings::ReadonlyText guard;lifetime->AddEventListener("keydown",&guard,true);lifetime->AddEventListener("textinput",&guard,true);}lifetime->Close();context->Update();}
   Rml::RemoveContext("settings-round3");
  }Rml::Shutdown();}
 RmlGL3::Shutdown();eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);eglDestroyContext(display,gl);eglDestroySurface(display,surface);eglTerminate(display);return 0;
 }catch(const std::exception& error){std::cerr<<"FAIL "<<error.what()<<"\n";return 1;}}
