// Pure Settings dependency/cost logic. Canonical data: scripts/ui/settings_layout.py.
#pragma once
#include "ssnewuiprefsmodel.h"
#include "ssnewuiprefslayoutdata.h"
#include <cmath>
#include <map>
#include <set>
#include <sstream>
namespace ssprefs {
inline std::string settingId(const Placement& p) { return *p.binding ? p.binding : "@" + std::string(p.name); }
inline double numberValue(const std::string& value)
{
    if (value == "true" || value == "on") return 1;
    try { return std::stod(value); } catch (...) { return 0; }
}
inline const FeatureDefinition* featureFor(const Placement& p)
{
    for (const auto& f : kFeatures) if (std::string_view(p.feature) == f.id) return &f;
    return nullptr;
}
template<class Read> bool requirements(const char* rules, Read read)
{
    std::istringstream stream(rules); std::string condition;
    while (std::getline(stream, condition, ';'))
    {
        const auto split = condition.find('>');
        if (split != std::string::npos && !(read(condition.substr(0,split)) > numberValue(condition.substr(split+1)))) return false;
    }
    return true;
}
template<class Read> bool featureOn(const FeatureDefinition& f, Read read)
{
    const bool value = read(f.parent) != 0;
    return f.inverted ? !value : value;
}
// A DISABLED_BY entry greys its row while its controller is on, or ('!' before it) while it is off.
template<class Read> bool disabledBy(const DisabledBy& d, Read read)
{
    const bool whenOff = *d.controller == '!';
    const double value = read(std::string(whenOff ? d.controller + 1 : d.controller));
    return whenOff ? value == 0 : value != 0;
}
template<class Read> bool dependencyAllowed(const Placement& p, Read read)
{
    // A plain setting another one switches off (settings_layout.py DISABLED_BY): greyed while it is on.
    for (const auto& d : kDisabledBy)
        if (settingId(p) == d.setting && disabledBy(d, read)) return false;
    const auto* f = featureFor(p);
    if (!f) return true;
    return requirements(f->requirements, read) && (settingId(p) == f->parent || featureOn(*f, read));
}
inline double readNumber(const Placement* placements, const std::vector<State>& states, const std::string& key)
{
    for (size_t i=0;i<states.size();++i) if (settingId(placements[i]) == key && states[i].available) return numberValue(states[i].value);
    return 0;
}
inline std::map<std::string,double> settingValues(const Placement* placements,const std::vector<State>& states)
{
    std::map<std::string,double> result;
    for(size_t i=0;i<states.size();++i)if(states[i].available)result.emplace(settingId(placements[i]),numberValue(states[i].value));
    return result;
}
inline double readNumber(const std::map<std::string,double>& values,const std::string& key)
{
    const auto found=values.find(key);return found==values.end()?0:found->second;
}
inline void applyDependencies(const Placement* placements, std::vector<State>& states)
{
    const auto values=settingValues(placements,states);
    const auto read=[&](const std::string& key){return readNumber(values,key);};
    for(size_t i=0;i<states.size();++i)
    {
        states[i].enabled = states[i].enabled && dependencyAllowed(placements[i],read);
        states[i].disabledWhy.clear();
        for(const auto& d:kDisabledBy)if(settingId(placements[i])==d.setting&&disabledBy(d,read))states[i].disabledWhy=d.reason;
    }
}
struct GpuCostSample { std::string pass; bool async = false; double milliseconds = 0; };
struct GpuCostSnapshot { bool running = false; double harvestAge = -1, graphicsSpan = 0; std::vector<GpuCostSample> passes; };
inline const CostDefinition* costDefinition(const Placement& p)
{
    const auto* f=featureFor(p); const std::string key=f ? f->parent : settingId(p);
    for(const auto& c:kCosts)if(settingId(p)==c.setting)return &c;
    for(const auto& c:kCosts)if(key==c.setting)return &c;
    return nullptr;
}
inline const char* costColor(double ms)
{
    for(size_t i=0;i<std::size(kCostThresholds);++i)
        if(i==0 ? ms<kCostThresholds[i].upper : ms<=kCostThresholds[i].upper) return kCostThresholds[i].color;
    return "red";
}
inline void applyCost(State& state,const Placement& p,const GpuCostSnapshot& snapshot,bool on)
{
    const auto* mapping=costDefinition(p); if(!mapping)return;
    state.costColor="unavailable";
    state.costTooltip=std::string(mapping->coverage)+". Existing rolling GPU observation, not marginal setting cost or critical-path frame impact. Mapped scopes: "+(*mapping->passes?mapping->passes:"none exported")+". Exactly one scope is used; alternatives, inclusive children and async queues are never added.";
    if(!on){state.cost="off";state.costColor="off";state.costTooltip+=" Feature is disabled.";return;}
    state.cost="-";
    if(!snapshot.running || snapshot.harvestAge<0 || snapshot.harvestAge>3){state.costTooltip+=" No fresh existing timer snapshot. Enable Live costs or open a performance monitor.";return;}
    double ms=0;std::string selected;
    if(std::string_view(mapping->passes)=="$graphics-span"){ms=snapshot.graphicsSpan;selected="graphics recording span";}
    else
    {
        std::istringstream stream(mapping->passes);std::string pass;
        while(std::getline(stream,pass,'|'))
        {
            const GpuCostSample* sample=nullptr;bool ambiguous=false;
            for(const auto& candidate:snapshot.passes)if(candidate.pass==pass){if(sample)ambiguous=true;sample=&candidate;}
            if(ambiguous){state.costTooltip+=" Same scope appears on multiple runtime queues; no comparable aggregate is available.";return;}
            if(sample){ms=sample->milliseconds;selected=pass+(sample->async?" [async queue]":" [graphics queue]");break;}
        }
    }
    if(selected.empty() || !std::isfinite(ms) || ms<0)return;
    state.cost=costText(ms);state.costColor=costColor(ms);   // board 10b: "2.1 ms", "<0.1 ms"
    state.costTooltip+=" Used: "+selected+". Per-pass recording frame/completeness/age are not retained by this legacy snapshot; value is a partial work observation. Latest graphics harvest age "+std::to_string(snapshot.harvestAge)+" s.";
}
inline void applyCosts(const Placement* placements,std::vector<State>& states,const GpuCostSnapshot& snapshot)
{
    const auto values=settingValues(placements,states);
    const auto read=[&](const std::string& key){return readNumber(values,key);};
    for(size_t i=0;i<states.size();++i)
    {
        bool on=true;
        if(const auto* f=featureFor(placements[i]))on=featureOn(*f,read)&&requirements(f->requirements,read);
        else if(std::string_view(placements[i].kind)=="check_box")on=states[i].checked;
        else for(const auto& choice:states[i].choices)if(choice.selected)
        {
            const auto label=fold(choice.label);
            if(label=="off"||label=="none"||label=="disabled"||label=="no shadows")on=false;
        }
        applyCost(states[i],placements[i],snapshot,on);
    }
}
// A card of rows needs ~370 dp to keep its labels whole beside their controls.
inline int columnsFor(float width) { return width>=1500 ? 3 : width>=760 ? 2 : 1; }   // board 10: two columns from ~900 dp
inline std::vector<std::string> tabs(const Placement* placements,size_t count,const std::string& area)
{
    std::vector<std::string> result;
    for(size_t i=0;i<count;++i)if(area==placements[i].area&&!isChrome(placements[i])&&*placements[i].tab&&std::find(result.begin(),result.end(),placements[i].tab)==result.end())result.emplace_back(placements[i].tab);
    // Tabs stand in the catalog's order (settings_sections.py TABS).
    return result;
}
inline std::string tabStrip(const std::vector<std::string>& names,const std::string& active)
{
    std::string out;
    for(size_t i=0;i<names.size();++i)out+="<button id=\"settings-tab-"+std::to_string(i)+"\" role=\"tab\" aria-selected=\""+(active==names[i]?"true":"false")+"\" aria-controls=\"prefsRows\" tabindex=\""+(active==names[i]?"0":"-1")+"\" class=\"btn pref-tab "+(active==names[i]?"on":"")+"\" data-event-click=\"tab("+std::to_string(i)+")\"><span>"+escape(names[i])+"</span></button>";
    return out;
}
} // namespace ssprefs
