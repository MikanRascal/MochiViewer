// Serial CPU checks of the shipped compact layout, dependency and GPU-cost contract.
#include "ssnewuiprefslayout.h"
#include <cassert>
#include <iostream>
#include <regex>
#include <set>
using namespace ssprefs;
int main()
{
    std::vector<State> states(std::size(kPlacements));
    for(size_t i=0;i<states.size();++i){states[i].available=states[i].enabled=true;states[i].value="1";states[i].checked=true;states[i].label=kPlacements[i].label;}
    auto set=[&](const std::string& key,const std::string& value){for(size_t i=0;i<states.size();++i)if(settingId(kPlacements[i])==key){states[i].value=value;states[i].checked=numberValue(value)!=0;}};
    auto index=[&](const std::string& key){for(size_t i=0;i<states.size();++i)if(settingId(kPlacements[i])==key)return i;assert(false);return size_t(0);};
    set("RenderShadowDetail","2");set("RenderVKProjectorShadows","2");set("RenderVKRayTracing","1");set("MuteAudio","0");
    std::set<std::string> expanded;for(const auto& feature:kFeatures)expanded.insert(feature.id);
    std::set<size_t> reached;size_t tabCount=0;size_t pauseSwitches=0;
    const std::regex idPattern("id=\"(?:pref|act)-([0-9]+)\"");
    for(const auto* area:kAreas)
    {
        for(const auto& tab:tabs(kPlacements,states.size(),area))
        {
            ++tabCount;Filter filter;filter.area=area;filter.tab=tab;
            auto selected=select(kPlacements,states,filter);assert(!selected.empty());
            for(auto i:selected)assert(std::string_view(kPlacements[i].area)==area && std::string_view(kPlacements[i].tab)==tab);
            const auto units=layoutUnits(kPlacements,states,filter);
            for(size_t first=0;first<units.size();first+=64)
            {
                auto markup=compactBody(kPlacements,states,filter,first,64,expanded,2);
                if(std::string(area)=="Graphics")markup+=qualityArea(kPlacements,states,{},"Modified");
                assert(markup.find("Action / service")==std::string::npos && markup.find(">Run<")==std::string::npos && markup.find(">Global<")==std::string::npos);
                // A check_box row's switch toggles its OWN row (the background-pause report: a switch
                // that changed nothing). toggle(M) must sit inside id="pref-M", a check_box placement.
                {
                    const std::regex togglePattern("toggle\\(([0-9]+)\\)");
                    for(std::sregex_iterator it(markup.begin(),markup.end(),togglePattern),end;it!=end;++it)
                    {
                        const size_t m=size_t(std::stoul((*it)[1]));
                        const size_t at=size_t(it->position());
                        // (an action the switch owns stands before it, in its own pref-command box: skip those)
                        // (a switch shown for another tab's setting -- UI sounds' Alerts switches -- stands in its own act- box)
                        const size_t prefAt=markup.rfind("id=\"pref-",at),actAt=markup.rfind("id=\"act-",at);
                        const bool own=actAt==std::string::npos||(prefAt!=std::string::npos&&prefAt>actAt)||size_t(std::stoul(markup.substr(actAt+8)))!=m;
                        const size_t rowAt=own?prefAt:actAt;
                        const size_t row=rowAt==std::string::npos?size_t(-1):size_t(std::stoul(markup.substr(rowAt+(own?9:8))));
                        if(row!=m||std::string_view(kPlacements[m].kind)!="check_box")
                        {std::cerr<<"switch toggle("<<m<<") in row "<<row<<" ("<<kPlacements[m].binding<<", "<<kPlacements[m].kind<<") area "<<area<<" tab "<<tab<<"\n";return 1;}
                        if(std::string_view(kPlacements[m].binding)=="BackgroundPauseRendering")++pauseSwitches;
                    }
                }
                std::set<size_t> documentIds;
                for(std::sregex_iterator it(markup.begin(),markup.end(),idPattern),end;it!=end;++it)
                {const size_t row=size_t(std::stoul((*it)[1]));if(!documentIds.insert(row).second){std::cerr<<"duplicate "<<row<<" "<<kPlacements[row].name<<" area "<<area<<" tab "<<tab<<"\n";return 1;}reached.insert(row);}
            }
            const auto strip=tabStrip(tabs(kPlacements,states.size(),area),tab);
            assert(strip.find("role=\"tab\"")!=std::string::npos && strip.find("aria-selected=\"true\"")!=std::string::npos);
        }
    }
    if(pauseSwitches!=2){std::cerr<<"BackgroundPauseRendering switches: "<<pauseSwitches<<" (want Graphics + Performance)\n";return 1;}
    // Hidden placements (a setting's second placement in the same tab, or an invisible XUI value
    // holder) are never listed; their setting must stay reachable through a listed placement.
    size_t hidden=0;
    for(size_t i=0;i<states.size();++i)if(!isChrome(kPlacements[i]))
    {
        if(kPlacements[i].hidden)
        {
            ++hidden;
            if(reached.count(i)){std::cerr<<"hidden placement listed "<<kPlacements[i].name<<"\n";return 1;}
            bool covered=std::string_view(kPlacements[i].label)==kPlacements[i].binding; // value holder of another control
            for(size_t other:reached)covered=covered||(std::string_view(kPlacements[other].binding)==kPlacements[i].binding&&std::string_view(kPlacements[other].tab)==kPlacements[i].tab);
            if(!covered){std::cerr<<"hidden setting unreachable "<<kPlacements[i].binding<<"\n";return 1;}
            continue;
        }
        if(!reached.count(i)){std::cerr<<"unreachable "<<i<<" "<<kPlacements[i].name<<" "<<kPlacements[i].tab<<"\n";return 1;}
    }
    // One listed placement per setting in each Graphics tab (owner, 2026-11-24).
    for(size_t a=0;a<states.size();++a)for(size_t b=a+1;b<states.size();++b)
        if(reached.count(a)&&reached.count(b)&&*kPlacements[a].binding&&std::string_view(kPlacements[a].area)=="Graphics"&&std::string_view(kPlacements[a].area)==kPlacements[b].area&&std::string_view(kPlacements[a].tab)==kPlacements[b].tab&&std::string_view(kPlacements[a].binding)==kPlacements[b].binding)
        {std::cerr<<"setting listed twice in a Graphics tab "<<kPlacements[a].binding<<"\n";return 1;}
    assert(columnsFor(600)==1 && columnsFor(900)==2 && columnsFor(1200)==2 && columnsFor(3200)==3);
    Filter graphics;graphics.area="Graphics";graphics.tab="Rendering";
    Filter search=graphics;search.query="RenderVKFrameGen";
    assert(select(kPlacements,states,search).empty()); // hidden Effects collection
    search.tab.clear();const auto globalMatches=select(kPlacements,states,search);assert(!globalMatches.empty());
    search.area=kPlacements[globalMatches.front()].area;search.tab=kPlacements[globalMatches.front()].tab;
    assert(search.tab=="Display" && !select(kPlacements,states,search).empty());   // Resolution and upscaling (owner, 2026-11-29)
    const auto revealed=compactBody(kPlacements,states,search,0,64,{},2);
    assert(revealed.find("feature-config")!=std::string::npos && revealed.find("shead match")!=std::string::npos);
    const auto collapsed=compactBody(kPlacements,states,graphics,0,64,{},2);
    assert(collapsed.find("class=\"feature-config")==std::string::npos);
    set("RenderVKGI","0");
    auto gated=states;applyDependencies(kPlacements,gated);
    assert(!gated[index("RenderVKGIScale")].enabled && gated[index("RenderVKGI")].enabled);
    const auto off=compactBody(kPlacements,gated,graphics,0,64,{"gi"},2);
    assert(off.find("disabled-feature")!=std::string::npos && off.find("disabled=\"disabled\"")!=std::string::npos);
    set("RenderVKGI","1");gated=states;gated[index("RenderVKGIScale")].enabled=false;applyDependencies(kPlacements,gated);
    assert(!gated[index("RenderVKGIScale")].enabled); // original disallow is never overridden
    set("RenderVKRayTracing","0");gated=states;applyDependencies(kPlacements,gated);assert(!gated[index("RenderVKRTReflections")].enabled);
    // the mixer (the owner, 2026-12-01): no "Sound" row hiding it, All volume owns the mute switch as every channel owns
    // its own; muting leaves the sliders live (moving one unmutes, as classic's commit does)
    for(const auto& feature:kFeatures)assert(std::string_view(feature.id)!="audio-master");
    assert(std::string_view(kPlacements[index("MuteAudio")].actionOwner)=="System Volume" && !*kPlacements[index("MuteAudio")].feature);
    for(const char* level:{"AudioLevelMaster","MuteAudio","AudioLevelUI","AudioLevelVoice","MuteVoice","AudioFlyingWind"})assert(std::string_view(kPlacements[index(level)].group)=="Mixer");
    set("MuteAudio","1");gated=states;applyDependencies(kPlacements,gated);assert(gated[index("AudioLevelMaster")].enabled && gated[index("MuteAudio")].enabled);
    // a mixer switch is on while you hear it (a Mute* setting drawn inverted), like every other switch beside a level
    for(const char* channel:{"AudioLevelMaster","AudioLevelVoice"})
    {
        const std::string mute=std::string_view(channel)=="AudioLevelMaster"?"MuteAudio":"MuteVoice";
        const std::string act="id=\"act-"+std::to_string(index(mute))+"\"";
        set(mute,"1");std::string html=ownedActions(index(channel),kPlacements,states,false);
        assert(html.find(act)!=std::string::npos && html.find("aria-checked=\"false\"")!=std::string::npos);
        set(mute,"0");html=ownedActions(index(channel),kPlacements,states,false);
        assert(html.find("aria-checked=\"true\"")!=std::string::npos && html.find("title=\"Sound on\"")!=std::string::npos);
    }
    set("MuteAudio","0");
    {
        // #703 controls pass. A feature that is off greys its rows and says why; its level row lists only
        // the levels (its Off is the head's switch) under the level's own name.
        auto g=states;const size_t gi=index("RenderVKGI");
        g[gi].value="0";g[gi].choices={{"Off",true,true,-1,"0"},{"Low",true,false,-1,"1"},{"Medium",true,false,-1,"2"},{"High",true,false,-1,"3"}};
        applyDependencies(kPlacements,g);
        auto body=compactBody(kPlacements,g,graphics,0,64,{"gi"},2);
        assert(body.find("Needs global illumination")!=std::string::npos);
        g=states;g[gi].value="2";g[gi].choices={{"Off",true,false,-1,"0"},{"Low",true,false,-1,"1"},{"Medium",true,true,-1,"2"},{"High",true,false,-1,"3"}};
        applyDependencies(kPlacements,g);
        body=compactBody(kPlacements,g,graphics,0,64,{"gi"},2);
        const size_t at=body.find("id=\"pref-"+std::to_string(gi)+"\"");assert(at!=std::string::npos);
        const std::string level=body.substr(at,body.find("</div></div>",at)-at);
        assert(level.find(">Quality<")!=std::string::npos && level.find("type=\"range\"")!=std::string::npos && level.find("max=\"2\"")!=std::string::npos &&
               level.find("stop("+std::to_string(gi)+", ev.value, '1,2,3')")!=std::string::npos && level.find(">Medium<")!=std::string::npos);
        // A feature whose requirement is off says what it needs (projector shadows need sun, moon and lights).
        g=states;for(size_t i=0;i<g.size();++i)if(settingId(kPlacements[i])=="RenderShadowDetail")g[i].value="1";
        applyDependencies(kPlacements,g);
        body=compactBody(kPlacements,g,graphics,0,64,{},2);
        assert(body.find("Needs shadows from sun, moon and lights")!=std::string::npos);
        // An Automatic switch greys its slider with the reason.
        g=states;applyDependencies(kPlacements,g);
        assert(!g[index("RenderVKDisplayPaperWhiteNits")].enabled && g[index("RenderVKDisplayPaperWhiteNits")].disabledWhy=="Set automatically");
        // A sub-row that only matters while its switch is on is greyed, with why, while it is off.
        assert(g[index("SlipstreamMMBNavSensitivity")].enabled);
        g=states;g[index("SlipstreamMMBNav")].value="0";applyDependencies(kPlacements,g);
        assert(!g[index("SlipstreamMMBNavSensitivity")].enabled && g[index("SlipstreamMMBNavSensitivity")].disabledWhy=="Needs middle-mouse camera");
        // Upscaling leads Display (the owner could not find it under Effects); Reset to recommended settings
        // closes its card, after the settings it resets.
        Filter display;display.area="Graphics";display.tab="Display";
        const auto rows=select(kPlacements,states,display);
        assert(std::string_view(kPlacements[rows.front()].group)=="Resolution and upscaling" && std::string_view(kPlacements[index("RenderVKUpscaler")].tab)=="Display");
        size_t lastInCard=0;for(auto i:rows)if(std::string_view(kPlacements[i].group)=="Display and frame rate"&&!isChrome(kPlacements[i]))lastInCard=i;
        assert(std::string_view(kPlacements[lastInCard].name)=="Defaults" && destructive(kPlacements[lastInCard]));
        // ...and stands on the quality card above every Graphics tab, the same setting.
        const auto card=qualityArea(kPlacements,states,{},"Modified");
        assert(card.find("id=\"quality-upscaling\"")!=std::string::npos && card.find("edit("+std::to_string(index("RenderVKUpscaler"))+", ev.value)")!=std::string::npos);
    }
    assert(std::string(costColor(.099))=="blue" && std::string(costColor(.1))=="green" && std::string(costColor(.5))=="green" && std::string(costColor(.501))=="yellow" && std::string(costColor(2))=="yellow" && std::string(costColor(2.001))=="red");
    const auto& bloom=kPlacements[index("RenderGlow")];State badge;
    GpuCostSnapshot snapshot;snapshot.running=true;snapshot.harvestAge=.2;snapshot.passes={{"p_bloom",false,.08},{"p_bloom_cross",false,99}};
    applyCost(badge,bloom,snapshot,true);assert(badge.costColor=="blue" && badge.cost=="<0.1 ms"); // never adds a child/other phase
    snapshot.passes.push_back({"p_bloom",true,.4});applyCost(badge,bloom,snapshot,true);assert(badge.cost=="-"); // queues not collapsed into a critical-path number
    applyCost(badge,bloom,snapshot,false);assert(badge.cost=="off" && badge.costColor=="off");
    snapshot.running=false;applyCost(badge,bloom,snapshot,true);assert(badge.cost=="-");
    const auto sound=index("UISndClick");const auto actions=ownedActions(sound,kPlacements,states,false);
    assert(actions.find(">Play<")!=std::string::npos && actions.find(">Reset<")!=std::string::npos);
    // BOARD 10D: a UI sound is a row -- its name, the sound, Play, its switch -- and the UUID field only
    // when the sound's name is opened.
    {
        Filter ui;ui.area="Sound and voice";ui.tab="UI sounds";
        const auto closed=compactBody(kPlacements,states,ui,0,64,{},2);
        assert(closed.find("class=\"srow snd")!=std::string::npos && closed.find("class=\"btn play\"")!=std::string::npos && closed.find("featureToggle(")!=std::string::npos);
        assert(closed.find("id=\"value-"+std::to_string(sound)+"\"")==std::string::npos);
        const auto open=compactBody(kPlacements,states,ui,0,64,{"@"+std::string(kPlacements[sound].name)},2);
        assert(open.find("id=\"value-"+std::to_string(sound)+"\"")!=std::string::npos);
    }
    // BOARD 10E: Alerts' New messages is a table under the grid's headings, a row per conversation type.
    {
        Filter alerts;alerts.area="Chat and people";alerts.tab="Alerts";
        const auto markup=compactBody(kPlacements,states,alerts,0,64,{},2);
        for(const char* heading:{">Flash its tab<",">Flash taskbar<",">Sound<",">Show<",">IMs from friends<",">Other IMs<",">Group chat<",">Object messages<"})
            if(markup.find(heading)==std::string::npos){std::cerr<<"Alerts table lacks "<<heading<<"\n";return 1;}
        const auto flash=index("NotificationFriendIMFlashConversation");
        assert(markup.find("id=\"pref-"+std::to_string(flash)+"\"")!=std::string::npos && markup.find("IMs from friends \xc2\xb7")==std::string::npos);
        assert(markup.find("wide-first")!=std::string::npos);
    }
    // THE SIDE LIST: sections, a line, then the pages that are not settings.
    {
        const auto side=sidebar("Chat and people");
        assert(side.find("<div class=\"sdr\"></div><button class=\"btn sd\" data-event-click=\"area(11)\"><span class=\"sdi\" style=\"decorator: llimage(NewUI_Performance_Icon solid);\"></span><span class=\"sdn\">Performance<")!=std::string::npos);
        assert(side.find("btn sd on\" aria-current=\"page\" data-event-click=\"area(2)\"><span class=\"sdi\" style=\"decorator: llimage(NewUI_Chat_Icon solid);\"></span>")!=std::string::npos);
        // every section has its line icon (decision 8, 2026-11-29), one of the set
        for(const char* area:kAreas){const char* icon=areaIcon(area);if(!icon||std::string_view(icon).rfind("NewUI_",0)!=0){std::cerr<<"no icon for "<<area<<"\n";return 1;}}
        assert(std::string_view(areaIcon("Graphics"))=="NewUI_Graphics_Icon" && std::string_view(areaIcon("About Slipstream"))=="NewUI_Info_Icon");
        assert(areaIcon("No such section")==nullptr);
        assert(singleTab(kPlacements,states.size(),"Combat") && !singleTab(kPlacements,states.size(),"Graphics"));
    }
    // BOARD 10B: the quality card, seven stops with four named, the preset and the live costs switch.
    {
        const auto quality=qualityArea(kPlacements,states,{{"Evening"}},"",true);
        for(const char* part:{">Quality and speed<",">Low<",">Mid<",">High<",">Ultra<",">Preset<",">Live costs<","liveCosts()","class=\"chg\"","Save these settings as a preset"})
            if(quality.find(part)==std::string::npos){std::cerr<<"quality card lacks "<<part<<"\n";return 1;}
        // the seven stops' dots (board 10b), none under the thumb, dark ones up to it
        size_t dots=0;for(size_t at=quality.find("<span class=\"qt");at!=std::string::npos;at=quality.find("<span class=\"qt",at+1))++dots;
        if(dots!=6){std::cerr<<"quality card has "<<dots<<" stop dots (want 6: seven stops, the thumb's hidden)\n";return 1;}
        assert(quality.find("class=\"qticks\"")!=std::string::npos && quality.find("<div class=\"qtrack\">")!=std::string::npos);
    }
    const auto numeric=row(index("RenderQualityPerformance"),kPlacements[index("RenderQualityPerformance")],states[index("RenderQualityPerformance")],false);
    assert(numeric.find("type=\"range\"")!=std::string::npos && numeric.find("number-")!=std::string::npos && numeric.find("<select")==std::string::npos);
    std::cout<<"Compact Settings CPU: "<<reached.size()<<" placements reached across "<<tabCount<<" tabs ("<<hidden<<" hidden duplicates / value holders, each setting still reachable); feature gates, original disallow, sliders, inline sound actions, threshold boundaries and non-additive queue scopes PASS\n";
}
