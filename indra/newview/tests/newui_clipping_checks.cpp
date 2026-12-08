// CPU-only real-RmlUi regression. No Vulkan, viewer, account or private chat.
// Covers upward history overflow (which does not grow scroll height) and shared
// People/Inventory viewport clipping/hit-testing. Run with the bundled Inter font.
#include "ssnewuikitstyle.h"
#include "ssnewuiimagegeometry.h"
#include "ssnewuichatrail.h"
#include "ssnewuichatpopup.h"
#include "llimtypingstate.h"
#include "rmluilab_newui.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <cstdlib>
#include <iostream>
#include <string>
#include <cmath>
#include <limits>
#include <filesystem>

namespace
{
double animationTime = 0;
struct Clock final : Rml::SystemInterface
{ double GetElapsedTime() override { return animationTime; } };
void settle(Rml::Context* context) { context->Update(); animationTime += .2; context->Update(); }
struct Sink final : Rml::RenderInterface
{
    bool allowImage = false, avatarMesh = false, photoMesh = false;
    int imageDraws = 0, untexturedDraws = 0;
    Rml::Vector2f quadSpan{}, uvLow{}, uvHigh{};
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices, Rml::Span<const int> indices) override
    {
        avatarMesh |= vertices.size() == 65 && indices.size() == 288;
        photoMesh |= vertices.size() == 4 && indices.size() == 6;
        if (vertices.size() == 4 && indices.size() == 6)
        {
            auto low = vertices[0].position, high = low;
            uvLow = uvHigh = vertices[0].tex_coord;
            for (const auto& vertex : vertices)
            {
                low.x = std::min(low.x, vertex.position.x); low.y = std::min(low.y, vertex.position.y);
                high.x = std::max(high.x, vertex.position.x); high.y = std::max(high.y, vertex.position.y);
                uvLow.x = std::min(uvLow.x, vertex.tex_coord.x); uvLow.y = std::min(uvLow.y, vertex.tex_coord.y);
                uvHigh.x = std::max(uvHigh.x, vertex.tex_coord.x); uvHigh.y = std::max(uvHigh.y, vertex.tex_coord.y);
            }
            quadSpan = high-low;
        }
        return 1;
    }
    void RenderGeometry(Rml::CompiledGeometryHandle, Rml::Vector2f, Rml::TextureHandle texture) override
    { if (texture) ++imageDraws; else ++untexturedDraws; }
    void ReleaseGeometry(Rml::CompiledGeometryHandle) override {}
    Rml::TextureHandle LoadTexture(Rml::Vector2i& size, const Rml::String& source) override
    { if (!allowImage || source.find("ready-") == std::string::npos) return 0; size = {40,20}; return 9; }
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>, Rml::Vector2i) override { return 1; }
    void ReleaseTexture(Rml::TextureHandle) override {}
    void EnableScissorRegion(bool) override {}
    void SetScissorRegion(Rml::Rectanglei) override {}
};
void require(bool ok, const char* message)
{
    if (!ok) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
void chatColorChecks()
{
    require(SSNewUIKit::chatColor({.2f,.4f,.6f,1.f},SSNewUIKit::Theme::Dark)=="#336699ff",
            "dark theme retains the configured classic chat color");
    const auto light = SSNewUIKit::chatColor({1.f,1.f,1.f,.5f},SSNewUIKit::Theme::Light);
    require(light.size()==9 && light.substr(7)=="80", "chat opacity is preserved");
    const float channel = float(std::stoul(light.substr(1,2),nullptr,16))/255.f;
    const float luminance = std::pow((channel+.055f)/1.055f,2.4f);
    require(luminance < .15f, "classic white stays readable on a native light surface");
    const auto colored = SSNewUIKit::chatColor({.4f,.8f,.2f,1.f},SSNewUIKit::Theme::Light);
    const float red = float(std::stoul(colored.substr(1,2),nullptr,16));
    const float green = float(std::stoul(colored.substr(3,2),nullptr,16));
    const float blue = float(std::stoul(colored.substr(5,2),nullptr,16));
    require(std::abs(green/red-2.f)<.05f && std::abs(green/blue-4.f)<.1f,
            "light-theme contrast adjustment preserves the configured hue");
    const auto invalid = SSNewUIKit::chatColor({std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity(),-1.f,2.f},SSNewUIKit::Theme::Light);
    require(invalid.size()==9 && invalid.substr(7)=="ff", "invalid color components cannot corrupt RCSS");
}
void nativeImageChecks(Sink& sink)
{
    ssnewui::registerNativeImageDecorators();
    auto* context = Rml::CreateContext("native-images", {64,64});
    require(context != nullptr, "create native image context");
    const auto document = [&](const char* decorator)
    {
        return context->LoadDocumentFromMemory(std::string("<rml><head><style>body{display:block;width:64px;height:64px;}div{display:block;width:24px;height:24px;decorator:") +
            decorator + ";}</style></head><body><div/></body></rml>");
    };
    sink.imageDraws = sink.untexturedDraws = 0;
    auto* missing = document("llavatar(missing-picture)"); require(missing, "missing image document");
    missing->Show(); context->Update(); context->Render();
    require(sink.imageDraws == 0 && sink.untexturedDraws == 0, "missing avatar never draws a white untextured quad");
    missing->Close(); context->Update();
    sink.allowImage = true; sink.avatarMesh = false;
    auto* avatar = document("llavatar(ready-picture)"); require(avatar, "ready avatar document");
    avatar->Show(); context->Update(); context->Render();
    require(sink.imageDraws > 0 && sink.avatarMesh, "ready avatar uses fixed 65-vertex circular geometry");
    sink.imageDraws = sink.untexturedDraws = 0; sink.allowImage = false;
    Rml::ReleaseTextures(); context->Update(); context->Render();
    require(sink.imageDraws == 0 && sink.untexturedDraws == 0, "invalidated resident image also cannot draw white");
    avatar->Close(); context->Update();
    sink.allowImage = true; sink.photoMesh = false;
    auto* photo = document("llphoto(ready-photo)"); require(photo, "ready photo document");
    photo->Show(); context->Update(); context->Render();
    require(sink.photoMesh, "rectangular native photo uses one quad");
    require(std::abs(sink.quadSpan.x-24.f)<.01f && std::abs(sink.quadSpan.y-12.f)<.01f,
            "two-to-one inline image is contained without stretching or clipping");
    require(sink.uvLow==Rml::Vector2f(0.f,0.f) && sink.uvHigh==Rml::Vector2f(1.f,1.f),
            "the whole inline image is sampled");
    photo->Close(); context->Update();
    sink.photoMesh = false;
    auto* padded = document("llphoto(ready-photo 1.333333)"); require(padded, "POT-stretched cache thumbnail document");
    padded->Show(); context->Update(); context->Render();
    require(sink.photoMesh && std::abs(sink.quadSpan.x-24.f)<.01f && std::abs(sink.quadSpan.y-18.f)<.01f,
            "original image aspect overrides power-of-two thumbnail dimensions");
    padded->Close(); context->Update();
    Rml::RemoveContext("native-images"); sink.allowImage = false;
}
bool inHead(Rml::Element* e)
{
    for (; e; e = e->GetParentNode()) if (e->GetId() == "whead") return true;
    return false;
}
void run(Rml::Context* context, bool fixed, bool bottom, float density, SSNewUIKit::Theme theme)
{
    context->SetDensityIndependentPixelRatio(density);
    std::string sheet = SSNewUIKit::stylesheet(SSNewUIKit::tokens(theme, false));
    if (!fixed)
    {
        const auto pos = sheet.find("clip: always;");
        require(pos != std::string::npos, "production viewport must force clipping");
        sheet.erase(pos, std::string("clip: always;").size());
    }
    std::string rml = "<rml><head><style>" + sheet + "</style></head>"
        "<body class='window' style='left:100dp;top:100dp;width:500dp;height:400dp'>"
        "<div class='wframe'><div id='whead' class='whead'><div class='wtitle'>Synthetic title</div></div>"
        "<div class='wbody'><div id='history' class='viewport'><div id='msgs' style='position:absolute;left:0;right:0;";
    rml += bottom ? "bottom:0'>" : "top:0'>";
    for (int i = 0; i < 500; ++i)
        rml += "<div id='row" + std::to_string(i) + "' style='height:22dp'>Synthetic message</div>";
    rml += "</div></div><div style='height:32dp;flex:0 0 32dp'>Compose</div></div></div></body></rml>";
    auto* doc = context->LoadDocumentFromMemory(rml);
    require(doc != nullptr, "load synthetic window with production kit");
    doc->Show(); context->Update();
    auto* history = doc->GetElementById("history");
    auto* messages = doc->GetElementById("msgs");
    Rml::Rectanglei clip;
    const bool clipped = Rml::ElementUtilities::GetClippingRegion(doc->GetElementById("row490"), clip);
    auto* titleHit = context->GetElementAtPoint({130.f * density, 115.f * density});
    if (!fixed && bottom)
    {
        require(messages->GetAbsoluteTop() < 0, "baseline really overflows upward");
        require(history->GetScrollHeight() == history->GetClientHeight(), "negative overflow does not grow scroll height");
        require(!clipped && !inHead(titleHit), "baseline reproduces missing clip and title theft");
    }
    else
    {
        require(clipped && clip.Top() >= history->GetAbsoluteTop() - 1.f, "clip begins at viewport, not window title");
        require(inHead(titleHit), "title bar remains hit-testable");
        require(clip.Bottom() <= history->GetAbsoluteTop() + history->GetClientHeight() + 1.f, "clip ends inside viewport");
        // Moving/resizing does not reopen the clip or make content steal the header.
        doc->SetProperty("left", "160dp"); doc->SetProperty("top", "140dp"); doc->SetProperty("height", "260dp");
        context->Update();
        require(inHead(context->GetElementAtPoint({190.f * density, 155.f * density})), "title remains hit-testable after move/resize");
    }
    doc->Close(); context->Update();
}
}
void safeRichText(Rml::Context* context)
{
    std::string secret="MUST_NOT_RENDER";
    const std::string raw="😀 {{secret}} <script>bad</script> & \"quoted\"";
    std::string rich=SSNewUIKit::escapeText(raw);
    auto model=context->CreateDataModel("safety"); require(bool(model),"safety model");
    require(model.Bind("secret",&secret) && model.Bind("rich",&rich),"safety variables");
    auto* doc=context->LoadDocumentFromMemory("<rml><head><style>body{font-family:Inter;font-size:14px;}</style></head>"
        "<body><div data-model='safety'><div id='payload' data-rml='rich'></div></div></body></rml>");
    require(doc,"safe rich-text document"); doc->Show(); context->Update();
    auto* payload=doc->GetElementById("payload"); require(payload && payload->GetNumChildren()==1,"untrusted text creates no elements");
    auto* text=rmlui_dynamic_cast<Rml::ElementText*>(payload->GetFirstChild());
    require(text && text->GetText()==raw,"untrusted binding syntax remains literal and emoji bytes survive");
    doc->Close(); context->Update(); context->RemoveDataModel("safety");
}
void reachableGrip(Rml::Context* context,float density,SSNewUIKit::Theme theme)
{
    context->SetDensityIndependentPixelRatio(density);
    const auto rml=SSNewUIKit::themed("<rml><head><style>body.window{left:100dp;top:100dp;width:400dp;height:300dp;}"
        "#cover{position:absolute;right:0;bottom:0;width:80dp;height:40dp;z-index:5;}</style></head>"
        "<body class='window'><div class='wframe'><div class='whead'>Synthetic title</div>"
        "<div class='wbody'><div id='cover'>Actions</div></div><wgrip/></div></body></rml>", SSNewUIKit::tokens(theme,false));
    auto* doc=context->LoadDocumentFromMemory(rml); require(doc,"resize document"); doc->Show(); context->Update();
    auto* hit=context->GetElementAtPoint({494.f*density,394.f*density});
    while(hit && hit->GetId()!="wgrip") hit=hit->GetParentNode();
    require(hit,"resize grip remains above bottom-row controls");
    doc->Close(); context->Update();
}

void realNearbyLayout(Rml::Context* context)
{
    const auto scenes=labNewUIScenes(context);
    for(const auto& scene:scenes)
    {
        if (scene.name.find("newui-picker-0-")==0)
        {
            context->SetDensityIndependentPixelRatio(1.f);
            auto* doc=context->LoadDocumentFromMemory(scene.rmls.front()); require(doc,"contacts document"); doc->Show();
            scene.prepare(context,{doc}); context->Update(); context->Update();
            auto* search=doc->GetElementById("conversationSearch");
            auto* row=doc->GetElementById("conversationOption-0");
            require(search && search->GetClientWidth()>250.f,"empty contacts search has usable full width");
            require(row && row->GetClientWidth()>350.f,"empty contacts row spans picker");
            struct ClickCounter : Rml::EventListener
            {
                int count=0;
                void ProcessEvent(Rml::Event&) override { ++count; }
            } clicks;
            row->AddEventListener("click",&clicks);
            Rml::ElementList rights; row->GetElementsByClassName(rights,"permission");
            require(rights.size()==6,"three outgoing and three incoming rights");
            for (auto* right:rights) right->Click();
            require(clicks.count==0,"permission clicks never select or open an IM");
            row->Click(); require(clicks.count==1,"ordinary contact-row click remains actionable");
            row->RemoveEventListener("click",&clicks);
            doc->Close(); context->Update();
            continue;
        }
        if (scene.name.find("newui-chat-request-")==0)
        {
            context->SetDensityIndependentPixelRatio(1.f);
            auto* doc=context->LoadDocumentFromMemory(scene.rmls.front()); require(doc,"inline request document"); doc->Show();
            scene.prepare(context,{doc}); context->Update(); context->Update();
            ssnewui::sizeConversationRequestButtons(doc); context->Update();
            Rml::ElementList controls; doc->GetElementsByClassName(controls,"request-actions");
            const bool answered=scene.name.find("-1-")!=std::string::npos;
            int buttons=0;
            for(auto* actions:controls) if(actions->IsVisible(true))
            {
                Rml::ElementList children; actions->GetElementsByTagName(children,"input");
                for(auto* button:children) if(button->IsVisible(true))
                {
                    ++buttons;
                    require(button->HasAttribute("disabled")==answered,"request buttons use conditional disabled attributes, including response elsewhere");
                    const auto label=button->GetAttribute<Rml::String>("value","");
                    require(!label.empty(),"every request button has its classic label");
                    require(Rml::ElementUtilities::GetStringWidth(button,label)<=button->GetClientWidth()+1.f,
                        "request label fits its text-sized native button");
                    auto* control=rmlui_dynamic_cast<Rml::ElementFormControl*>(button);
                    require(control && control->IsDisabled()==answered,"request actions are real disabled form controls");
                    struct Counter final : Rml::EventListener
                    { int count=0; void ProcessEvent(Rml::Event&) override { ++count; } } clicks;
                    button->AddEventListener("click",&clicks);
                    context->ProcessMouseMove(int(button->GetAbsoluteLeft()+button->GetOffsetWidth()*.5f),int(button->GetAbsoluteTop()+button->GetOffsetHeight()*.5f),0);
                    context->ProcessMouseButtonDown(0,0); context->ProcessMouseButtonUp(0,0);
                    require(clicks.count==(answered ? 0 : 1),"answered request controls reject actual pointer clicks");
                    button->RemoveEventListener("click",&clicks);
                }
            }
            require(buttons>=2 && buttons<=4,"all supplied request choices materialise");
            Rml::ElementList states; doc->GetElementsByClassName(states,"request-status");
            const bool visibleState=std::any_of(states.begin(),states.end(),[](auto* element){return element->IsVisible(true);});
            require(visibleState==answered,"answered request shows its outcome");
            doc->Close(); context->Update();
            continue;
        }
        if (scene.name.find("newui-chat-im-zoom-")==0)
        {
            context->SetDensityIndependentPixelRatio(1.f);
            auto* doc=context->LoadDocumentFromMemory(scene.rmls.front()); require(doc,"IM header document"); doc->Show();
            scene.prepare(context,{doc}); settle(context);
            auto* header=doc->GetElementById("chead"); require(header,"IM header controls");
            int zoomButtons=0;
            for(int index=0;index<header->GetNumChildren();++index)
            {
                auto* child=header->GetChild(index);
                if(child->IsVisible(true) && child->GetInnerRML()=="Zoom in") ++zoomButtons;
            }
            require(zoomButtons==(scene.name.find("newui-chat-im-zoom-0-")==0 ? 0 : 1),"Zoom button follows connected-resident availability");
            if(auto* picker=doc->GetElementById("conversationPicker");picker && picker->IsVisible(true))
            {
                ssnewui::positionConversationPicker(doc); context->Update();
                require(picker->GetAbsoluteTop()>=header->GetAbsoluteTop()+header->GetOffsetHeight(),"contacts remain below wrapping IM controls");
            }
            doc->Close(); context->Update();
            continue;
        }
        if(scene.name.starts_with("newui-menu-"))
        {
            // The Menu (board 3): under the top bar's left pill, inside the window, its left column
            // and bounded item columns inside it; opening it never moves the bar.
            context->SetDensityIndependentPixelRatio(1.5f);
            auto* bar=context->LoadDocumentFromMemory(scene.rmls.front());auto* doc=context->LoadDocumentFromMemory(scene.rmls.back());
            require(bar && doc,"Menu documents");bar->Show();doc->Show();scene.prepare(context,{bar,doc});context->Update();context->Update();
            auto* hamburger=bar->GetElementById("hamburger");auto* pill=bar->GetElementById("left");auto* menu=doc->GetElementById("menu");
            require(hamburger && pill && menu && menu->IsVisible(true),"icon Menu button and open Menu");
            Rml::ElementList icons;hamburger->GetElementsByClassName(icons,"tic");require(icons.size()==1,"the Menu button is its icon alone");
            require(hamburger->GetInnerRML().find("Menu")==std::string::npos,"no visible Menu text beside the icon");
            require(menu->GetAbsoluteTop()>=pill->GetAbsoluteTop()+pill->GetOffsetHeight(),"Menu begins below the settled bar");
            require(menu->GetAbsoluteLeft()>=0 && menu->GetAbsoluteLeft()+menu->GetOffsetWidth()<=1921 && menu->GetAbsoluteTop()+menu->GetOffsetHeight()<=1081,"Menu fits scaled viewport");
            Rml::ElementList rows;menu->GetElementsByClassName(rows,"opt");
            rows.erase(std::remove_if(rows.begin(),rows.end(),[](auto* e){return !e->IsVisible(true);}),rows.end());
            require(rows.size()>=10 && rows.size()<=11+4*30,"left column and bounded item columns");
            for(auto* row:rows) require(row->GetAbsoluteLeft()>=menu->GetAbsoluteLeft() && row->GetAbsoluteLeft()+row->GetOffsetWidth()<=menu->GetAbsoluteLeft()+menu->GetOffsetWidth()+1,"row stays inside Menu");
            const auto before=pill->GetAbsoluteOffset();
            const auto width=pill->GetOffsetWidth();doc->Hide();context->Update();doc->Show();context->Update();
            require(pill->GetAbsoluteOffset()==before && pill->GetOffsetWidth()==width,"opening Menu never reflows the bar");
            doc->Close();bar->Close();context->Update();continue;
        }
        if (scene.name.find("newui-chat-link-menu-")==0)
        {
            context->SetDensityIndependentPixelRatio(1.f);
            auto* doc=context->LoadDocumentFromMemory(scene.rmls.front()); require(doc,"message link menu document"); doc->Show();
            auto* menu=context->LoadDocumentFromMemory(scene.rmls.back()); require(menu,"message link popup document"); menu->Show();
            scene.prepare(context,{doc,menu}); context->Update();
            Rml::ElementList links; doc->GetElementById("msgs")->GetElementsByClassName(links,"chatlink");
            require(links.size()==1,"one embedded avatar name, not the object sender");
            auto* nested=links.front()->GetFirstChild();
            auto* row=links.front(); while(row && !row->IsClassSet("msg")) row=row->GetParentNode();
            require(nested && row && ssnewui::chatLinkAt(nested,row)=="secondlife:///app/agent/00000000-0000-0000-0000-000000000002/about",
                "nested body name resolves clicked avatar target even for an object sender");
            require(ssnewui::chatLinkAt(row,row).empty(),"ordinary message background does not borrow a link target");
            menu->Close(); doc->Close(); context->Update();
            continue;
        }
        if (scene.name.find("newui-chat-card-policy-0-")==0)
        {
            context->SetDensityIndependentPixelRatio(1.f);
            auto* doc=context->LoadDocumentFromMemory(scene.rmls.front()); require(doc,"card policy document"); doc->Show();
            scene.prepare(context,{doc}); context->Update(); context->Update();
            Rml::ElementList messages; doc->GetElementById("msgs")->GetElementsByClassName(messages,"msg");
            messages.erase(std::remove_if(messages.begin(),messages.end(),[](auto* e){return !e->IsVisible(true);}),messages.end());
            require(messages.size()==4,"system, object, person and follow-up messages");
            for (size_t index=0; index<messages.size(); ++index)
            {
                Rml::ElementList cards, headers, times;
                messages[index]->GetElementsByClassName(cards,"chatcard");
                const bool visibleCard=std::any_of(cards.begin(),cards.end(),[](auto* e){return e->IsVisible(true);});
                require(visibleCard==(index==2),"only person-posted avatar links print cards");
                messages[index]->GetElementsByClassName(headers,"grouphead");
                for(auto* header:headers) if(header->IsVisible(true))
                {
                    header->GetElementsByClassName(times,"time");
                    require(std::none_of(times.begin(),times.end(),[](auto* e){return e->IsVisible(true);}),"headers have no second right-hand timestamp");
                }
                Rml::ElementList links; messages[index]->GetElementsByClassName(links,"chatlink");
                require(links.size()==1,"avatar name remains an ordinary link");
                auto* link=links.front();
                context->ProcessMouseMove(int(link->GetAbsoluteLeft()+2),int(link->GetAbsoluteTop()+2),0);
                const auto url=ssnewui::avatarHoverLink(doc);
                require(url.empty()==(index==2),"only a matching printed card suppresses the hover card");
            }
            context->ProcessMouseMove(0,0,0);
            require(ssnewui::avatarHoverLink(doc).empty(),"leaving avatar link dismisses hover content");
            doc->Close(); context->Update();
            continue;
        }
        if (scene.name.find("newui-chat-rail-0-")==0)
        {
            for (float density : {1.f, 1.5f})
            {
                context->SetDensityIndependentPixelRatio(density);
                auto* doc=context->LoadDocumentFromMemory(scene.rmls.front()); require(doc,"rail document"); doc->Show();
                scene.prepare(context,{doc}); context->Update(); context->Update();
                auto* rail=doc->GetElementById("conversationRail");
                auto* pane=doc->GetElementById("chatPane");
                auto* bubble=doc->GetElementById("railConversation-1");
                require(rail && pane && bubble,"actual rail, pane and keyboard target");
                const auto paneLeft=pane->GetAbsoluteLeft(), paneWidth=pane->GetClientWidth();
                require(rail->GetClientWidth()<70.f*density,"collapsed rail is one bubble wide");
                Rml::ElementList indicators; rail->GetElementsByClassName(indicators,"typing-dots");
                require(std::any_of(indicators.begin(), indicators.end(), [](Rml::Element* e) { return e->IsVisible(true); }),"typing ellipsis is visible");
                const auto left=rail->GetAbsoluteLeft(), top=rail->GetAbsoluteTop();
                context->ProcessMouseMove(int(left+20.f*density),int(top+80.f*density),0);
                int beat=-1; ssnewui::updateConversationRail(rail,context,0.0,beat); context->Update();
                require(!rail->IsClassSet("expanded"),"pointer never expands rail");
                auto* toggle=doc->GetElementById("railToggle");
                require(toggle && toggle->Focus(true),"explicit rail toggle is keyboard focusable");
                ssnewui::updateConversationRail(rail,context,0.0,beat,true,true); context->Update();
                animationTime += .07; context->Update();
                require(rail->GetClientWidth()>70.f*density && rail->GetClientWidth()<245.f*density,"rail has a real intermediate animation frame");
                animationTime += .2; context->Update();
                require(rail->IsClassSet("expanded") && rail->GetClientWidth()>200.f*density,"explicit choice expands rail");
                require(pane->GetAbsoluteLeft()>paneLeft+100.f*density && pane->GetClientWidth()<paneWidth-100.f*density,"expanded choice reflows messages");
                ssnewui::updateConversationRail(rail,context,0.4,beat,true,true); context->Update();
                require(rail->IsClassSet("beat1") && !rail->IsClassSet("beat0"),"ellipsis advances without list rebuild");
                require(doc->GetElementById("railConversation-1")==bubble,"ellipsis retains rail DOM");
                context->ProcessMouseMove(0,0,0); doc->Focus();
                ssnewui::updateConversationRail(rail,context,0.8,beat); settle(context);
                require(!rail->IsClassSet("expanded"),"explicit collapse restores bubble width");
                context->ProcessMouseMove(int(left+8.f*density),int(top+400.f*density),0);
                ssnewui::updateConversationRail(rail,context,.9,beat); settle(context);
                require(!rail->IsClassSet("expanded"),"empty rail background never expands");
                require(bubble->Focus(false),"mouse focus can remain on a conversation");
                ssnewui::updateConversationRail(rail,context,.92,beat); settle(context);
                require(!rail->IsClassSet("expanded"),"mouse focus never pins the rail open over empty space");
                doc->Focus();
                auto* add=doc->GetElementById("conversationAdd");
                auto* first=doc->GetElementById("railConversation-0");
                const float gapStart=add->GetAbsoluteTop()+add->GetOffsetHeight();
                const float gapEnd=first->GetAbsoluteTop();
                require(gapEnd-gapStart>2.f*density,"bubble rows have real non-clickable spacing");
                context->ProcessMouseMove(int(left+20.f*density),int((gapStart+gapEnd)*.5f),0);
                ssnewui::updateConversationRail(rail,context,.95,beat); settle(context);
                require(!rail->IsClassSet("expanded"),"visual gaps between bubbles never expand");
                require(bubble->Focus(true),"keyboard can focus a conversation bubble");
                ssnewui::updateConversationRail(rail,context,1.0,beat); settle(context);
                require(!rail->IsClassSet("expanded"),"keyboard focus alone never expands rail");
                ssnewui::updateConversationRail(rail,context,1.0,beat,true,true); settle(context);
                require(rail->IsClassSet("expanded"),"persisted choice restores expansion");
                require(pane->GetAbsoluteLeft()>paneLeft+100.f*density && pane->GetClientWidth()<paneWidth-100.f*density,"keyboard reflows messages");
                auto* popup=ssnewui::avatarHoverCard(doc,"Synthetic person","Cached profile & caption","",0);
                context->Update();
                ssnewui::positionAvatarHoverCard(doc,popup,1918,1078); context->Update();
                std::cerr << "popup bounds density=" << density << " " << popup->GetAbsoluteLeft() << "," << popup->GetAbsoluteTop() << " " << popup->GetOffsetWidth() << "x" << popup->GetOffsetHeight() << " document=" << doc->GetAbsoluteLeft() << "," << doc->GetAbsoluteTop() << '\n';
                require(popup->GetAbsoluteLeft()>=-1 && popup->GetAbsoluteTop()>=-1 &&
                    popup->GetAbsoluteLeft()+popup->GetOffsetWidth()<=1921 &&
                    popup->GetAbsoluteTop()+popup->GetOffsetHeight()<=1081,"hover card stays on screen at pointer corner, including window offset");
                auto* summary=popup->GetChild(0);
                ssnewui::avatarHoverCard(doc,"Synthetic person","Cached profile & caption","",0);
                require(popup->GetChild(0)==summary,"cached hover card retains its DOM");
                doc->Close(); context->Update();
            }
            continue;
        }
        if (scene.name.find("newui-navigation-")==0 || scene.name.find("newui-chat-grouped-")==0)
        {
            context->SetDensityIndependentPixelRatio(1.f);
            std::vector<Rml::ElementDocument*> docs;
            for (const auto& text:scene.rmls) { auto* d=context->LoadDocumentFromMemory(text); require(d,"native extra document"); d->Show(); docs.push_back(d); }
            scene.prepare(context,docs); context->Update(); context->Update();
            if (scene.name.find("newui-navigation-")==0)
            {
                auto* hit=context->GetElementAtPoint({10.f,600.f});
                require(hit && hit->IsClassSet("scrim"),"navigation outside-click scrim spans the viewport");
                { auto* pop=docs.front()->GetElementById("navpop"); require(pop && pop->IsVisible(true),"navigation list visible"); } // (task 22: the address field left this list for the place field)
            }
            else
            {
                Rml::ElementList heads; docs.front()->GetElementsByClassName(heads,"grouphead");
                require(!heads.empty() && heads.front()->IsVisible(true),"grouped chat sender headers render");
                auto* messages=docs.front()->GetElementById("msgs");
                const auto firstRow=[](Rml::Element* container)->Rml::Element*
                {
                    Rml::ElementList rows; container->GetElementsByClassName(rows,"msg");
                    for (auto* candidate:rows) if (candidate->IsVisible(true)) return candidate;
                    return nullptr;
                };
                auto* row=firstRow(messages); require(row,"initial message row renders");
                Rml::ElementList payloads; row->GetElementsByClassName(payloads,"text");
                require(!payloads.empty() && payloads.front()->GetFirstChild(),"initial rich message renders");
                auto* textChild=payloads.front()->GetFirstChild();
                labAppendSyntheticChatMessage(); context->Update(); context->Update();
                require(firstRow(messages)==row,"append retains existing message row DOM");
                require(payloads.front()->GetFirstChild()==textChild,"append retains unchanged rich-text children");
            }
            for (auto* d:docs) d->Close();
            context->Update();
            continue;
        }
        if(scene.name.find("newui-nearby-")!=0) continue;
        for(float density:{1.f,1.1f,1.5f})
            for(const auto dims:{Rml::Vector2i{320,460},Rml::Vector2i{380,640}})
            {
                context->SetDensityIndependentPixelRatio(density);
                std::vector<Rml::ElementDocument*> docs;
                for(const auto& text:scene.rmls) { auto* doc=context->LoadDocumentFromMemory(text); require(doc,"production Nearby document"); doc->Show(); docs.push_back(doc); }
                scene.prepare(context,docs);
                auto* doc=docs.front(); doc->SetProperty("width",std::to_string(dims.x)+"dp"); doc->SetProperty("height",std::to_string(dims.y)+"dp");
                context->Update(); context->Update();
                auto* list=doc->GetElementById("list"); auto* range=doc->GetElementById("radarRange");
                require(list && list->GetClientHeight()>=23.f*density,"Nearby minimum leaves at least one full row");
                require(range && range->IsVisible() && range->GetAbsoluteTop()>=list->GetAbsoluteTop()+list->GetClientHeight()-1.f,"range stays below list");
                if(scene.name.find("newui-nearby-menu-")==0)
                {
                    auto* menu=doc->GetElementById("menu"); auto* body=doc->GetElementById("pbody");
                    require(menu && menu->IsVisible(true),"Nearby context menu renders");
                    require(menu->GetAbsoluteTop()+menu->GetOffsetHeight() <= body->GetAbsoluteTop()+body->GetClientHeight()+1.f,"full Nearby menu fits its body");
                    require(menu->GetScrollHeight() > menu->GetClientHeight(),"long Nearby menu scrolls instead of overflowing");
                }
                for(auto* d:docs) d->Close();
                context->Update();
            }
    }
}

int main(int argc, char** argv)
{
    chatColorChecks();
    require(ssnewui::inlineAvatarCardAllowed(true) && !ssnewui::inlineAvatarCardAllowed(false),"only a person posting a name gets an inline avatar card");
    sschat::RemoteTyping remote;
    require(!remote.active(100),"typing initially absent");
    remote.update(true,100); require(remote.active(108.9) && !remote.active(109),"incoming typing expires after nine seconds");
    remote.update(true,110); remote.update(false,111); require(!remote.active(111),"stop typing clears indicator");
    remote.update(true,112); remote.clear(); require(!remote.active(112),"incoming message clears typing");
    require(argc == 2, "pass bundled Inter-Regular.ttf path");
    Clock clock; Rml::SetSystemInterface(&clock); Sink sink; Rml::SetRenderInterface(&sink); require(Rml::Initialise(), "initialise RmlUi");
    ssnewui::registerNativeImageDecorators();
    require(Rml::LoadFontFace(argv[1]), "load bundled font");
    const auto fontDirectory = std::filesystem::path(argv[1]).parent_path().parent_path() / "fonts";
    for (const char* file : {"DejaVuSans.ttf", "DejaVuSansMono.ttf"})
        if (std::filesystem::is_regular_file(fontDirectory / file)) Rml::LoadFontFace((fontDirectory / file).string(), true);
    auto* context = Rml::CreateContext("clipping", {1920, 1080}); require(context != nullptr, "create CPU context");
    for (auto theme : {SSNewUIKit::Theme::Dark, SSNewUIKit::Theme::Light})
        for (float density : {1.f, 1.1f, 1.5f})
        {
            reachableGrip(context,density,theme);
            run(context, false, true, density, theme);
            run(context, true, true, density, theme); // Conversations + Nearby history
            run(context, true, false, density, theme); // positive-overflow People/Inventory rows
        }
    safeRichText(context);
    realNearbyLayout(context);
    nativeImageChecks(sink);
    Rml::RemoveContext("clipping"); Rml::Shutdown();
    std::cout << "PASS: baseline clipping reproduced; both themes, three scales, move/resize, raised grip and safe rich text\n";
}
