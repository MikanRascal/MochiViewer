// Real production form adapter, real LLNotificationForm, inert response endpoint.
// No viewer, account, inventory, payment, teleport or notification singleton.
#include "linden_common.h"
#include "llcontrol.h"
#include "llnotifications.h"
#include "ssnewuichatrequests.h"
#include <cstdlib>
#include <iostream>
class LLAvatarName;
const std::string& rlvGetAnonym(const LLAvatarName&) { static const std::string name="Anonymous"; return name; }
void require(bool condition,const char* message)
{ if(!condition) { std::cerr<<"FAIL: "<<message<<'\n'; std::exit(1); } }
struct Request
{
    LLNotificationFormPtr form;
    LLSD defaults=LLSD::emptyMap(), response=LLSD::emptyMap();
    bool responded=false,cancelled=false,expired=false,repost=false;
    int calls=0;
    std::string getMessage() const { return "Synthetic request"; }
    std::string getFooter() const { return "Security warning must remain visible"; }
    LLNotificationFormPtr getForm() const { return form; }
    bool isActive() const { return !responded && !cancelled && !expired; }
    bool isRespondedTo() const { return responded; }
    bool isCancelled() const { return cancelled; }
    const LLSD& getResponse() const { return response; }
    LLSD getResponseTemplate() const { return defaults; }
    void respond(const LLSD& value) { ++calls; response=value; responded=!repost; }
};
int main()
{
    require(ssnewui::nearbyRequestIndex(500,450,450)==500 && ssnewui::nearbyRequestIndex(600,450,350)==500,
        "request anchor stays chronological as Nearby ring rolls over");
    LLSD raw=LLSD::emptyArray();
    raw.append(LLSD().with("type","button").with("name","Accept").with("text","Accept").with("index",0));
    raw.append(LLSD().with("type","button").with("name","Show").with("text","Show").with("index",3));
    raw.append(LLSD().with("type","button").with("name","Discard").with("text","Discard").with("index",1));
    raw.append(LLSD().with("type","button").with("name","Mute").with("text","Block").with("index",2).with("enabled",false));
    raw.append(LLSD().with("type","button").with("name","!!llTextBox!!").with("text","not a button"));
    Request request; request.form=std::make_shared<LLNotificationForm>(raw);
    request.defaults["Accept"]=false; request.defaults["Show"]=false;
    request.defaults["Discard"]=false; request.defaults["Mute"]=false;
    request.defaults["payload-field"]="preserve default";
    auto view=ssnewui::chatRequestView(request,"OK");
    require(view.buttons.size()==4 && view.buttons[1].name=="Show" && view.buttons[1].label=="Show","form order/names, not ordinal indices");
    require(view.buttons[3].disabled && view.message.find("Security warning")!=std::string::npos,"live enable rule and footer retained");
    require(!ssnewui::respondChatRequest(request,"Mute") && !ssnewui::respondChatRequest(request,"unknown") && request.calls==0,"disabled/unknown choices never dispatch");
    require(ssnewui::respondChatRequest(request,"Show") && request.calls==1,"one explicit response");
    require(request.response["Show"].asBoolean() && !request.response["Accept"].asBoolean() && request.response["payload-field"].asString()=="preserve default","exact template plus selected button, no protocol reimplementation");
    require(!ssnewui::respondChatRequest(request,"Accept") && request.calls==1,"stale second click cannot accept after answer elsewhere");
    view=ssnewui::chatRequestView(request,"OK");
    require(view.status=="Answered: Show" && std::all_of(view.buttons.begin(),view.buttons.end(),[](const auto& b){return b.disabled;}),"answered outcome and disabled buttons");
    request.responded=false; request.cancelled=true;
    require(!ssnewui::respondChatRequest(request,"Accept") && ssnewui::chatRequestView(request,"OK").status=="Cancelled","cancel elsewhere is observed");
    request.cancelled=false; request.expired=true;
    require(!ssnewui::respondChatRequest(request,"Accept") && ssnewui::chatRequestView(request,"OK").status=="Expired","expiry cannot be answered");
    request.expired=false; request.repost=true; request.form->setElementEnabled("Show",false);
    require(!ssnewui::respondChatRequest(request,"Show"),"live changed form rejects stale enabled snapshot");
    require(ssnewui::respondChatRequest(request,"Discard") && request.isActive(),"backend repost may remain active with updated form");
    require(ssnewui::chatRequestView(request,"OK").status=="Last response: Discard","reposted form retains the chosen response without disabling follow-up actions");
    request.form=std::make_shared<LLNotificationForm>(LLSD::emptyArray());
    view=ssnewui::chatRequestView(request,"Okay");
    require(view.buttons.size()==1 && view.buttons[0].name.empty() && view.buttons[0].label=="Okay","classic empty-form OK label");
    require(ssnewui::respondChatRequest(request,""),"empty form responds with unchanged template");
    request.form.reset();
    require(ssnewui::chatRequestView(request,"OK").buttons.empty() && !ssnewui::respondChatRequest(request,""),"missing form fails closed");
    std::cout<<"PASS: live form labels/order/enable, template response, answer elsewhere, stale click, cancel/expiry, repost, default and missing forms\n";
}
