// Compact, reachable Settings collections. Shared by the native window and CPU fixtures.
#pragma once
#include "ssnewuiprefscatalog.h"
#include "ssnewuiprefsfeatures.h"
#include "ssnewuiprefsview.h"
namespace ssprefs {
struct LayoutUnit { size_t row=0; std::string feature; };
inline bool qualityPlacement(const Placement& p)
{
    return std::string_view(p.area)=="Graphics" && (std::string_view(p.name)=="QualityPerformanceSelection" || std::string_view(p.name)=="PrefLoadButton" || std::string_view(p.name)=="PrefSaveButton" || std::string_view(p.name)=="PrefDeleteButton");
}
inline size_t actionOwner(const Placement* placements,size_t count,size_t index)
{
    const auto& p=placements[index];if(!*p.actionOwner)return index;
    for(size_t i=0;i<count;++i)if(std::string_view(p.file)==placements[i].file && std::string_view(p.owner)==placements[i].owner && std::string_view(p.actionOwner)==placements[i].name)return i;
    return index;
}
inline std::vector<LayoutUnit> layoutUnits(const Placement* placements,const std::vector<State>& states,const Filter& filter)
{
    std::vector<LayoutUnit> units;std::set<std::string> seen;
    for(auto i:select(placements,states,filter))
    {
        if(isChrome(placements[i]) || qualityPlacement(placements[i]))continue;
        i=actionOwner(placements,states.size(),i);const auto& p=placements[i];
        const std::string key=*p.feature?std::string("f:")+p.feature:"r:"+std::to_string(i);
        if(!seen.insert(key).second)continue;
        units.push_back({i,p.feature});
    }
    return units;
}
// The actions a control owns (the sound's Play and Reset, Browse beside a folder), as buttons in its row.
inline std::string ownedActions(size_t ownerIndex,const Placement* placements,const std::vector<State>& states,bool disabled)
{
    std::string out;const auto& p=placements[ownerIndex];if(!*p.name)return out;
    for(size_t i=0;i<states.size();++i)
        if(*placements[i].actionOwner && std::string_view(placements[i].file)==p.file && std::string_view(placements[i].owner)==p.owner && std::string_view(placements[i].actionOwner)==p.name)
        {
            const auto& action=placements[i];const State& state=states[i];
            if(*action.binding)
            {
                // a mixer channel's Mute* button: on while you hear it, like every switch beside a level (the click toggles the mute)
                const bool mute=std::string_view(action.binding).rfind("Mute",0)==0;
                out+="<span id=\"act-"+std::to_string(i)+"\">"+(mute?toggleSwitch(!state.checked,"action("+std::to_string(i)+")",state.available&&state.enabled&&!disabled,"Sound on","Muted")
                                                                   :toggleSwitch(state.checked,"action("+std::to_string(i)+")",state.available&&state.enabled&&!disabled))+"</span>";
                continue;
            }
            out+="<button id=\"act-"+std::to_string(i)+"\" class=\"btn tb"+std::string(destructive(action)?" bad":"")+"\""+(state.available&&state.enabled&&!disabled?"":" disabled=\"disabled\"")+
                 " title=\""+escape(state.tooltip.empty()?action.tooltip:state.tooltip)+"\" data-event-click=\"action("+std::to_string(i)+")\"><span>"+escape(actionText(rowLabel(action,state)))+"</span></button>";
        }
    return out;
}
// A card's height in rows, for balancing lanes (live values/off captions do not reorder groups).
inline size_t cardHeight(const std::string& markup)
{
    size_t height=2;
    for(const char* marker:{"class=\"srow","class=\"strow","class=\"snote","class=\"sfootnote"})
        for(size_t at=0;(at=markup.find(marker,at))!=std::string::npos;at+=std::char_traits<char>::length(marker))++height;
    return height;
}
// Cards into 1-3 lanes, each card into the currently shortest lane, in order (the search results page).
inline std::string packLanes(const std::vector<std::string>& cards,const std::vector<size_t>& heights,int columns)
{
    columns=std::min(int(cards.size()),std::clamp(columns,1,3));
    if(columns<1)columns=1;
    std::vector<std::string> lanes(size_t(columns),"");std::vector<size_t> weights(size_t(columns),0);
    for(size_t i=0;i<cards.size();++i)
    {
        const size_t lane=size_t(std::min_element(weights.begin(),weights.end())-weights.begin());
        weights[lane]+=i<heights.size()?heights[i]:2;
        lanes[lane]+=cards[i];
    }
    std::string out="<div class=\"prefs-grid columns-"+std::to_string(columns)+"\">";
    for(const auto& lane:lanes)out+="<div class=\"prefs-column\">"+lane+"</div>";
    return out+"</div>";
}
// Each section's line icon in the side list (decision 8, the design owner's of 2026-11-29; boards 10 to 10f),
// from the kit's one set (ssnewuiicons.h). Null for a name that is not a section.
inline const char* areaIcon(std::string_view area)
{
    static constexpr std::pair<const char*,const char*> kIcons[]={
        {"Graphics","NewUI_Graphics_Icon"},{"Sound and voice","NewUI_Volume_Icon"},{"Chat and people","NewUI_Chat_Icon"},
        {"Camera and movement","NewUI_Movement_Icon"},{"Controls","NewUI_Controls_Icon"},{"Combat","NewUI_Combat_Icon"},{"VR","NewUI_VR_Icon"},
        {"Privacy and safety","NewUI_Privacy_Icon"},{"Building and uploads","NewUI_Building_Icon"},{"Interface","NewUI_Interface_Icon"},
        {"Network and updates","NewUI_Network_Icon"},{"Performance","NewUI_Performance_Icon"},{"Debug settings","NewUI_Debug_Icon"},
        {"Report a problem","NewUI_Report_Icon"},{"About Slipstream","NewUI_Info_Icon"}};
    for(const auto& [name,icon]:kIcons)if(area==name)return icon;
    return nullptr;
}
// The side list (decision 8, board 10): the eleven sections, a line, then the four pages that are not settings,
// each with its 16 dp icon before its name.
inline std::string sidebar(const std::string& active)
{
    std::string out;
    for(size_t i=0;i<std::size(kAreas);++i)
    {
        if(std::string_view(kAreas[i])=="Performance")out+="<div class=\"sdr\"></div>";
        const char* icon=areaIcon(kAreas[i]);
        out+="<button class=\"btn sd"+std::string(active==kAreas[i]?" on":"")+"\""+(active==kAreas[i]?" aria-current=\"page\"":"")+" data-event-click=\"area("+std::to_string(i)+")\">"+
             (icon?"<span class=\"sdi\" style=\"decorator: llimage("+std::string(icon)+" solid);\"></span>":std::string())+"<span class=\"sdn\">"+escape(kAreas[i])+"</span></button>";
    }
    return out;
}
// A section of one tab shows no tab strip: its heading names it (Combat, VR, Privacy and safety).
inline bool singleTab(const Placement* placements,size_t count,const std::string& area)
{
    return tabs(placements,count,area).size()<=1;
}
// A UI sound (board 10d): its name, the sound it plays, Play and its switch; the sound's name opens the
// field that takes another sound's UUID. `play` is the switch's row (a sound with none is switched in
// Alerts), `uuid` the sound's own; Play and Reset are the classic buttons.
inline bool soundSetting(const Placement& p){return std::string_view(p.binding).compare(0,5,"UISnd")==0 && std::string_view(p.kind)=="line_editor";}
// A message sound with no switch of its own is switched in Alerts (its Sound column, Other
// notifications): its row shows that switch (board 10d draws one on every sound). -1 when none.
inline int soundSwitch(const Placement* placements,size_t count,const Placement& sound)
{
    static const std::pair<const char*,const char*> pairs[]={{"UISndNewIncomingIMSession","PlaySoundNewConversation"},{"UISndNewIncomingGroupIMSession","PlaySoundGroupChatIM"},
        {"UISndNewIncomingConfIMSession","PlaySoundConferenceIM"},{"UISndNearbyChat","PlaySoundNearbyChatIM"},{"UISndObjectIM","PlaySoundObjectIM"},{"UISndChatMention","PlaySoundChatMention"},
        {"UISndIncomingVoiceCall","PlaySoundIncomingVoiceCall"},{"UISndTeleportOffer","PlaySoundTeleportOffer"},{"UISndInventoryOffer","PlaySoundInventoryOffer"}};
    for(const auto& [uisnd,play]:pairs)
        if(std::string_view(sound.binding)==uisnd)
            for(size_t i=0;i<count;++i)if(std::string_view(placements[i].binding)==play&&!placements[i].hidden&&std::string_view(placements[i].kind)=="check_box")return int(i);
    return -1;
}
inline std::string soundRow(const Placement* placements,const std::vector<State>& states,int play,size_t uuid,bool open,bool on,int highlighted)
{
    const auto& p=placements[uuid];const State& sound=states[uuid];
    int preview=-1,reset=-1;
    for(size_t i=0;i<states.size();++i)
        if(std::string_view(placements[i].actionOwner)==p.name && std::string_view(placements[i].file)==p.file)
            (std::string_view(placements[i].name).find("_preview")!=std::string_view::npos?preview:reset)=int(i);
    const std::string head=play>=0?std::to_string(play):std::to_string(uuid);
    const State& name=play>=0?states[size_t(play)]:sound;
    const bool usable=name.available&&name.enabled;
    const bool modified=sound.resettable&&sound.modified;
    std::string out="<div class=\"srow snd"+std::string(int(uuid)==highlighted||(play>=0&&play==highlighted)?" match":"")+(on?"":" quiet")+"\" id=\"pref-"+head+"\">";   // its tip: the card (tipCard)
    if(modified)out+="<span class=\"chg\"></span><button class=\"btn rst\" title=\"Reset to the default sound\" data-event-click=\""+(reset>=0?"action("+std::to_string(reset)+")":"reset("+std::to_string(uuid)+")")+"\"><span>\xe2\x86\xba</span></button>";
    out+="<div class=\"slab\"><span class=\"sname\">"+escape(rowLabel(placements[uuid],sound))+"</span></div><div class=\"sctl\">";
    out+="<button class=\"btn sndname"+std::string(open?" open":"")+"\" title=\""+escape(sound.value.empty()?"Choose another sound":sound.value)+"\" data-event-click=\"expand("+std::to_string(uuid)+")\"><span>"+(modified?"Custom":"Default")+"</span></button>";
    if(preview>=0)out+="<button id=\"act-"+std::to_string(preview)+"\" class=\"btn play\" title=\"Play\" data-event-click=\"action("+std::to_string(preview)+")\""+(states[size_t(preview)].available&&states[size_t(preview)].enabled?"":" disabled=\"disabled\"")+"><span class=\"tri\"></span></button>";
    if(play>=0)out+=toggleSwitch(on,"featureToggle("+std::to_string(play)+")",usable);
    else if(const int alert=soundSwitch(placements,states.size(),p);alert>=0)   // board 10d: Alerts' switch for this sound
    {
        std::string toggle=toggleSwitch(states[size_t(alert)].checked,"toggle("+std::to_string(alert)+")",states[size_t(alert)].available&&states[size_t(alert)].enabled);
        toggle.insert(std::string("<button").size()," id=\"act-"+std::to_string(alert)+"\"");
        out+=toggle;
    }
    else out+="<span class=\"noswitch\"></span>";
    out+="</div></div>";
    if(open)
    {
        Placement shown=p;shown.label="Sound UUID";State field=sound;field.label.clear();field.modified=false;
        out+="<div id=\"feature-config-"+std::to_string(uuid)+"\" class=\"feature-config\">"+row(uuid,shown,field,int(uuid)==highlighted,reset>=0?"<button id=\"act-"+std::to_string(reset)+"\" class=\"btn tb\" data-event-click=\"action("+std::to_string(reset)+")\"><span>Default sound</span></button>":"","","","sub")+"</div>";
    }
    else if(reset>=0)out+="<span id=\"act-"+std::to_string(reset)+"\"></span>";
    return out;
}
// Alerts' New messages (board 10e): a classic grid stays a grid, a row per conversation type under the
// grid's headings, never a column of nameless switches. Returns the placements it drew.
inline std::string alertsTable(const Placement* placements,const std::vector<State>& states,const std::vector<size_t>& card,std::set<size_t>& drawn,int highlighted)
{
    static const std::pair<const char*,const char*> kinds[]={{"FriendIM","IMs from friends"},{"NonFriendIM","Other IMs"},{"ConferenceIM","Conference chat"},{"GroupChat","Group chat"},{"NearbyChat","Nearby chat"},{"ObjectIM","Object messages"}};
    const auto find=[&](const std::string& binding)->int{for(size_t i:card)if(binding==placements[i].binding)return int(i);return -1;};
    std::string out="<div class=\"stable\"><div class=\"strow th\"><span class=\"tn\"></span><span class=\"tc\"><span>Flash its tab</span></span><span class=\"tc\"><span>Flash taskbar</span></span><span class=\"tc ts\"><span>Sound</span></span><span class=\"tc tl\"><span>Show</span></span></div>";
    for(const auto& [key,name]:kinds)
    {
        const std::string k=key;
        const int cells[]={find("Notification"+k+"FlashConversation"),find("Notification"+k+"FlashTaskbar"),find("PlaySound"+k)>=0?find("PlaySound"+k):find("PlaySound"+k+"IM"),find("Notification"+k+"Options")};
        std::string resets;bool match=false;
        for(int c:cells)if(c>=0){drawn.insert(size_t(c));if(states[size_t(c)].resettable&&states[size_t(c)].modified)resets+=std::string(resets.empty()?"":"; ")+"reset("+std::to_string(c)+")";match=match||c==highlighted;}
        out+="<div class=\"strow"+std::string(match?" match":"")+"\">";
        if(!resets.empty())out+="<span class=\"chg\"></span><button class=\"btn rst\" title=\"Reset this row to the defaults\" data-event-click=\""+resets+"\"><span>\xe2\x86\xba</span></button>";
        out+="<span class=\"tn\">"+escape(name)+"</span>";
        for(int n=0;n<3;++n)
        {
            const int c=cells[n];
            out+=std::string("<span class=\"tc")+(n==2?" ts":"")+"\""+(c>=0?" id=\"pref-"+std::to_string(c)+"\"":"")+">";
            out+=c>=0?toggleSwitch(states[size_t(c)].checked,"toggle("+std::to_string(c)+")",states[size_t(c)].available&&states[size_t(c)].enabled):std::string("<span class=\"na\">\xe2\x80\x94</span>");
            out+="</span>";
        }
        out+="<span class=\"tc tl\""+(cells[3]>=0?" id=\"pref-"+std::to_string(cells[3])+"\"":std::string())+">";
        if(cells[3]>=0)
        {
            const State& show=states[size_t(cells[3])];
            out+="<select class=\"field pref-choice\""+std::string(show.available&&show.enabled?"":" disabled=\"disabled\"")+" data-event-change=\"edit("+std::to_string(cells[3])+", ev.value)\">";
            for(size_t i=0;i<show.choices.size();++i)out+="<option value=\""+std::to_string(i)+"\""+(show.choices[i].selected?" selected=\"selected\"":"")+">"+escape(show.choices[i].label)+"</option>";
            if(show.choices.empty())out+="<option value=\"-1\">No choices available</option>";
            out+="</select>";
        }
        out+="</span></div>";
    }
    return out+"</div>";
}
// Card footnotes: at most one, under the rows (board 10e, 10f).
// A feature's words (settings_layout.py LEVEL_LABELS, REQUIRES_WHY): its level row's name, and why its
// switch is greyed when what it needs is off.
inline const FeatureWords* featureWords(const FeatureDefinition& f)
{
    for(const auto& w:kFeatureWords)if(std::string_view(w.feature)==f.id)return &w;
    return nullptr;
}
// The level row of a feature whose list is also its switch (board 10b: Shadows -> "Shadows from"): the
// table's name, else its own label unless that repeats the feature's ("Level" then).
inline std::string levelLabel(const FeatureDefinition& f,const Placement& p)
{
    if(const auto* w=featureWords(f);w&&*w->level)return w->level;
    return std::string_view(p.label)==f.label?std::string("Level"):std::string(p.label);
}
// Why a greyed row of a feature is greyed (a greyed row says why): the feature is off, or what it needs is.
inline std::string featureOffWhy(const FeatureDefinition& f,bool switchedOn)
{
    if(!switchedOn)
    {
        // "Needs volumetric clouds", "Needs HDR display": the feature's name in the sentence (an acronym stays).
        std::string name=f.label;
        if(name.size()>1&&std::isupper(static_cast<unsigned char>(name[0]))&&std::islower(static_cast<unsigned char>(name[1])))name[0]=char(std::tolower(static_cast<unsigned char>(name[0])));
        return "Needs "+name;
    }
    if(const auto* w=featureWords(f);w&&*w->requiresWhy)return w->requiresWhy;
    return "Not available with the settings above";
}
inline std::string cardNote(const std::string& area,const std::string& title)
{
    if(area=="Chat and people"&&title=="New messages")return "Flash its tab marks the conversation in Chat. Show is what opens when a message arrives.";
    if(area=="Graphics"&&title=="Reflections")return "Live costs are GPU time on this computer over the last second. A feature that is off costs nothing.";
    if(area=="Camera and movement"&&title=="Clicking in the world")return "Search finds these by \xe2\x80\x9c" "click\xe2\x80\x9d, \xe2\x80\x9cwalk\xe2\x80\x9d or \xe2\x80\x9cteleport\xe2\x80\x9d.";
    return "";
}
inline std::string compactBody(const Placement* placements,const std::vector<State>& states,const Filter& filter,
                               size_t first,size_t pageSize,const std::set<std::string>& expanded,int columns,int highlighted=-1)
{
    const auto units=layoutUnits(placements,states,filter);
    const auto values=settingValues(placements,states);
    struct Card {std::string key,title,markup;size_t first=0;std::vector<size_t> rows;size_t height=2;bool table=false;};std::vector<Card> cards;
    for(size_t position=first;position<std::min(first+pageSize,units.size());++position)
    {
        const auto& unit=units[position];const auto& p=placements[unit.row];
        const std::string key=std::string(p.area)+"/"+p.group;
        auto card=std::find_if(cards.begin(),cards.end(),[&](const Card& c){return c.key==key;});
        if(card==cards.end()){cards.push_back({key,p.group,"",unit.row});card=cards.end()-1;}
        card->rows.push_back(unit.row);
    }
    for(auto& card:cards)
    {
        std::set<size_t> drawn;
        const auto& head=placements[card.first];
        if(std::string_view(head.area)=="Chat and people"&&card.title=="New messages"&&filter.query.empty()&&!filter.changedOnly)
        {
            std::vector<size_t> all;for(size_t i=0;i<states.size();++i)if(std::string_view(placements[i].area)==head.area&&std::string_view(placements[i].group)==card.title&&!placements[i].hidden)all.push_back(i);
            card.markup+=alertsTable(placements,states,all,drawn,highlighted);card.table=true;card.height+=7;
        }
        for(size_t unitRow:card.rows)
        {
            if(drawn.count(unitRow))continue;
            const auto& p=placements[unitRow];
            const auto* feature=featureFor(p);
            const std::string openKey=feature?std::string(feature->id):"@"+std::string(p.name);
            const bool open=expanded.count(openKey)>0 || !filter.query.empty() || filter.changedOnly;
            ++card.height;
            if(!feature && soundSetting(p) && std::string_view(p.tab)=="UI sounds")
            {card.markup+=soundRow(placements,states,-1,unitRow,open,true,highlighted);continue;}
            if(!feature){card.markup+=row(unitRow,p,states[unitRow],int(unitRow)==highlighted||!filter.query.empty(),ownedActions(unitRow,placements,states,!states[unitRow].enabled));continue;}
            size_t parent=unitRow;
            for(size_t i=0;i<states.size();++i)if(std::string_view(placements[i].area)==p.area && std::string_view(placements[i].feature)==feature->id && settingId(placements[i])==feature->parent){parent=i;break;}
            const auto read=[&](const std::string& keyName){return readNumber(values,keyName);};
            const bool switchedOn=featureOn(*feature,read),met=requirements(feature->requirements,read);
            const bool on=switchedOn&&met;
            const auto& state=states[parent];
            if(std::string_view(feature->id).compare(0,6,"sound-")==0)
            {
                int uuid=-1;for(size_t i=0;i<states.size();++i)if(std::string_view(placements[i].feature)==feature->id&&soundSetting(placements[i])){uuid=int(i);break;}
                if(uuid>=0){card.markup+=soundRow(placements,states,int(parent),size_t(uuid),open||expanded.count("@"+std::string(placements[uuid].name))>0,on,highlighted);continue;}
            }
            // A feature heads the rows it governs (board 10b): name, cost, a chevron that shows its rows, switch.
            const std::string id=std::to_string(parent);
            const bool switchRow=std::string_view(placements[parent].kind)=="check_box"||std::string_view(placements[parent].kind)=="button";
            const bool usable=state.available&&state.enabled;
            std::string notes=state.held.empty()?std::string(std::string_view(placements[parent].scope)=="account"?"This account only":""):"<span class=\"held-mark\">"+escape(state.held)+"</span>";
            // A feature whose requirement is not met is greyed: its head says what it needs.
            if(!met&&state.held.empty())notes=escape(featureOffWhy(*feature,true));
            card.markup+="<div class=\"pref-feature"+std::string(on?"":" feature-off")+"\" id=\"feature-"+id+"\"><div class=\"srow feat"+std::string(notes.empty()?"":" two")+(state.held.empty()?"":" held")+(int(parent)==highlighted?" match":"")+"\" id=\""+(switchRow?"pref-":"feature-head-")+id+"\">";
            card.markup+=resetMark(parent,placements[parent],state,usable);
            card.markup+="<div class=\"slab\"><span class=\"sname\">"+escape(feature->label)+"</span>"+(notes.empty()?"":"<span class=\"sloc"+std::string(state.held.empty()?"":" warn")+"\">"+notes+"</span>")+"</div>";
            if(!state.cost.empty())card.markup+="<span id=\"feature-cost-"+id+"\" class=\"pref-cost cost-"+escape(state.costColor)+"\" title=\""+escape(state.costTooltip)+"\">"+escape(state.cost)+"</span>";
            if(!state.restart.empty() || *placements[parent].restart)
                card.markup+="<span class=\"srestart\" title=\""+escape(state.restart.empty()?placements[parent].restart:state.restart)+"\">"+(state.pendingRestart?"Restart pending":"Restart")+"</span>";
            card.markup+="<div class=\"sctl\">"+ownedActions(parent,placements,states,!on||!state.enabled);
            card.markup+="<button class=\"btn sexp"+std::string(open?" open":"")+"\" aria-expanded=\""+(open?"true":"false")+"\" aria-controls=\"feature-config-"+id+"\" title=\""+(open?"Hide ":"Show ")+escape(feature->label)+"\xe2\x80\x99s settings\" data-event-click=\"expand("+id+")\"><span class=\"chev "+(open?"down":"right")+"\"></span></button>";
            card.markup+=toggleSwitch(on,"featureToggle("+id+")",usable)+"</div></div>";
            if(open)
            {
                card.markup+="<div id=\"feature-config-"+id+"\" class=\"feature-config"+std::string(on?"":" disabled-feature")+"\">";
                for(size_t i=0;i<states.size();++i)
                {
                    const auto& child=placements[i];
                    if(std::string_view(child.area)!=p.area || std::string_view(child.feature)!=feature->id || *child.actionOwner)continue;
                    if(i==parent && switchRow)continue;
                    State value=states[i];
                    // Off, the feature's rows are greyed and say why (its level too: the head's switch turns it on).
                    if(!on){value.enabled=false;value.disabledWhy=featureOffWhy(*feature,switchedOn);}   // the feature is the first reason
                    // A level setting that is also the feature's switch: the head already names it, and its
                    // Off is the head's switch, so the row lists only the levels.
                    std::string levelName;
                    if(i==parent){levelName=levelLabel(*feature,child);value.label.clear();value.held.clear();value.choices=levelChoices(value.choices);}   // the head carries its note
                    Placement shown=child;if(i==parent)shown.label=levelName.c_str();
                    card.markup+=row(i,shown,value,int(i)==highlighted||(!filter.query.empty()&&matches(child,value,filter.query)),ownedActions(i,placements,states,!value.enabled),"","",i==parent?"sub level":"sub");
                    ++card.height;
                }
                card.markup+="</div>";
            }
            card.markup+="</div>";
        }
        const std::string note=cardNote(head.area,card.title);
        if(!note.empty()){card.markup+="<div class=\"sfootnote\">"+escape(note)+"</div>";++card.height;}
    }
    if(cards.empty())return "<div class=\"pref-empty caption\">No matching settings in this tab.</div>";
    // Columns fill one after the other, in the cards' order (settings_sections.py CARDS), each to about
    // its share of the height: the first column is not left short by a balancing that reorders.
    columns=std::min(int(cards.size()),std::clamp(columns,1,3));std::vector<std::string> lanes(size_t(columns),"");
    size_t total=0;for(const auto& card:cards)total+=card.height;
    // A page whose next column starts at a named card (settings_sections.py CARDS) breaks there; the
    // others by height.
    const auto startsColumn=[&](const Card& card){for(const auto& c:kColumnStarts)if(std::string_view(c.area)==placements[card.first].area&&std::string_view(c.tab)==placements[card.first].tab&&card.title==c.card)return true;return false;};
    bool named=false;for(const auto& card:cards)named=named||startsColumn(card);
    size_t lane=0,filled=0;
    for(size_t i=0;i<cards.size();++i)
    {
        const auto& card=cards[i];
        const size_t share=(total+size_t(columns)-1)/size_t(columns);
        if(lane+1<size_t(columns) && filled>0 && (named?startsColumn(card):filled+card.height/2>share)){++lane;filled=0;}
        filled+=card.height;
        const bool match=!filter.query.empty() || (highlighted>=0 && size_t(highlighted)<states.size() && std::string_view(placements[highlighted].area)==placements[card.first].area && std::string_view(placements[highlighted].group)==card.title);
        lanes[lane]+="<div class=\"scard"+std::string(card.table?" table":"")+"\"><div class=\"shead"+std::string(match?" match":"")+"\" id=\"group-"+std::to_string(card.first)+"\">"+escape(card.title)+"</div><div class=\"pref-card-body\">"+card.markup+"</div></div>";
    }
    const bool wideFirst=cards.front().table && columns>1;
    std::string out="<div class=\"prefs-grid columns-"+std::to_string(columns)+(wideFirst?" wide-first":"")+"\">";
    for(const auto& l:lanes)out+="<div class=\"prefs-column\">"+l+"</div>";
    return out+"</div>";
}
// Graphics' quality card (board 10b), above its tabs: Quality and speed (seven stops, four named), the
// preset and the live costs switch.
inline std::string qualityArea(const Placement* placements,const std::vector<State>& states,const std::vector<Choice>& presets,const std::string& active,bool liveCosts=false)
{
    std::string out="<div class=\"scard qcard\"><div class=\"qr\">";
    for(size_t i=0;i<states.size();++i)
    {
        if(std::string_view(placements[i].name)!="QualityPerformanceSelection")continue;
        const State& state=states[i];double value=0;try{value=std::stod(state.value);}catch(...){}
        const int stop=std::clamp(int(std::lround(value)),0,6);
        out+="<div class=\"ql\" id=\"pref-"+std::to_string(i)+"\">"+resetMark(i,placements[i],state,state.enabled)+"<span>Quality and speed</span></div>";
        out+="<div class=\"qtrack\"><input type=\"range\" class=\"range qslider\" id=\"value-"+std::to_string(i)+"\" min=\"0\" max=\"6\" step=\"1\" value=\""+std::to_string(stop)+"\""+(state.enabled&&state.available?"":" disabled=\"disabled\"")+" data-event-change=\"edit("+std::to_string(i)+", ev.value)\"/>";
        // a dot at each stop (board 10b), dark on the filled track, none under the thumb
        out+="<div class=\"qticks\">";
        for(int at=0;at<=6;++at)if(at!=stop)out+="<span class=\"qt"+std::string(at<stop?" f":"")+"\" style=\"left: "+std::to_string(at*100/6)+"."+std::to_string((at*1000/6)%10)+"%;\"></span>";
        out+="</div></div>";
        out+="<div class=\"qstops\">";
        const std::pair<int,const char*> names[]={{0,"Low"},{2,"Mid"},{4,"High"},{6,"Ultra"}};
        for(const auto& [at,name]:names)out+="<span class=\"qs q"+std::to_string(at)+(at==stop?" on":"")+"\">"+name+"</span>";
        out+="</div>";
    }
    out+="</div><div class=\"qside\"><div class=\"srow\">";
    const bool modified=active.empty()||active=="Modified";
    if(modified)out+="<span class=\"chg\" title=\"Changed since a preset was loaded\"></span>";
    out+="<div class=\"slab\"><span class=\"sname\">Preset</span></div><div class=\"sctl\"><select class=\"field pref-choice\" data-event-change=\"graphicsPreset(ev.value)\">";
    out+="<option value=\"-1\" selected=\"selected\">"+escape(modified?"Modified":active)+"</option>";
    for(size_t i=0;i<presets.size();++i)out+="<option value=\""+std::to_string(i)+"\">"+escape(presets[i].label)+"</option>";
    for(size_t i=0;i<states.size();++i)
    {
        const auto& p=placements[i];if(!qualityPlacement(p)||std::string_view(p.name)=="QualityPerformanceSelection")continue;
        const std::string name(p.name);
        const std::string code=name=="PrefSaveButton"?"-2":name=="PrefLoadButton"?"-3":"-4";
        const std::string label=name=="PrefSaveButton"?"Save these settings as a preset\xe2\x80\xa6":name=="PrefLoadButton"?"Load a preset\xe2\x80\xa6":"Delete a preset\xe2\x80\xa6";
        out+="<option id=\"pref-"+std::to_string(i)+"\" value=\""+code+"\""+(states[i].enabled?"":" disabled=\"disabled\"")+">"+label+"</option>";
    }
    out+="</select></div></div>";
    // Upscaling, where every Graphics tab shows it (the owner could not find it under Effects, 2026-11-29):
    // the same setting as Display's Resolution and upscaling card, its whole list with Off first.
    for(size_t i=0;i<states.size();++i)
    {
        const auto& p=placements[i];
        if(std::string_view(p.area)!="Graphics"||std::string_view(p.binding)!="RenderVKUpscaler"||p.hidden)continue;
        const State& state=states[i];const bool usable=state.available&&state.enabled;
        out+="<div class=\"srow\" id=\"quality-upscaling\">"+resetMark(i,p,state,usable)+
             "<div class=\"slab\"><span class=\"sname\">Upscaling</span></div><div class=\"sctl\"><select class=\"field pref-choice\""+(usable?"":" disabled=\"disabled\"")+
             " data-event-change=\"edit("+std::to_string(i)+", ev.value)\">";
        for(const auto& c:presentChoices(p,state))
            out+="<option value=\""+std::to_string(c.token)+"\""+(c.selected?" selected=\"selected\"":"")+(c.enabled?"":" disabled=\"disabled\"")+">"+escape(c.label)+"</option>";
        out+="</select></div></div>";
        break;
    }
    out+="<div class=\"srow\"><div class=\"slab\"><span class=\"sname\">Live costs</span></div><div class=\"sctl\">"+toggleSwitch(liveCosts,"liveCosts()",true)+"</div></div></div></div>";
    return out;
}
} // namespace ssprefs
