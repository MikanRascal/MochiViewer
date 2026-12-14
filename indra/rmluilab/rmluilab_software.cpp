#include "ssnewuichatpopup.h"
#include "ssnewuikitstyle.h"
#include "sscamerabarlayout.h"
#include "sscamerahelplayer.h"
#include "ssnewuiwindowlayout.h" // #1669 the pose windows' fixtures: placed as the viewer clamps them
#include <fstream>
// Actual RmlUi/official GL3 rasterization using Mesa llvmpipe only. No viewer/GPU.
#include "rmluilab_newui.h"
#include "RmlUi_Renderer_GL3.h"
#include "ssnewuiselect.h"
#include <map>
#include "llfontfreetypesvg.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
// EGL must establish Khronos calling conventions before GLAD's embedded subset.
#include "RmlUi_Include_GL3.h"
#include <png.h>
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>
extern "C" bool slRmlSetSvgHooks(void* hooks);
namespace
{
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
class Renderer final : public RenderInterface_GL3
{
public:
    std::filesystem::path iconDirectory;
private:
    Rml::CompiledShaderHandle CompileShader(const Rml::String& name,const Rml::Dictionary& parameters) override
    {
        if(std::getenv("SL_REFUSE_RADIAL_GRADIENTS") && name=="radial-gradient") return {};
        return RenderInterface_GL3::CompileShader(name,parameters);
    }
    Rml::TextureHandle LoadTexture(Rml::Vector2i& size, const Rml::String& source) override
    {
        png_image image{}; image.version = PNG_IMAGE_VERSION;
        // RmlUi resolves in-memory document URLs and can discard leading ../ segments.
        // This lab maps the exported skin image name into its explicit asset root.
        const auto file = iconDirectory / std::filesystem::path(source).filename();
        if (!png_image_begin_read_from_file(&image, file.c_str()))
            throw std::runtime_error("Missing exported UI asset: " + source);
        image.format = PNG_FORMAT_RGBA;
        std::vector<unsigned char> bytes(PNG_IMAGE_SIZE(image));
        if (!png_image_finish_read(&image, nullptr, bytes.data(), 0, nullptr)) { png_image_free(&image); return 0; }
        size = {int(image.width), int(image.height)};
        png_image_free(&image);
        for (size_t i=0; i<bytes.size(); i+=4)
            for (size_t channel=0; channel<3; ++channel) bytes[i+channel] = static_cast<unsigned char>((unsigned(bytes[i+channel])*bytes[i+3]+127)/255);
        return GenerateTexture(bytes, size);
    }
};
class System final : public Rml::SystemInterface
{
public:
    double time = 0;
    double GetElapsedTime() override { return time; }
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override
    { std::cerr << int(type) << ": " << message << '\n'; return true; }
};
void audit(Rml::ElementDocument* doc)
{
    // A button inside a field (.fbtn in an .infield; in-world 2026-11-29 the confirm card's Copy stuck out above and
    // below its squeezed address): inside the field, vertically centred, at least 2 dp in from its top, bottom and
    // right edges, a control high in a row-high field.
    {
        Rml::ElementList buttons; doc->GetElementsByClassName(buttons,"fbtn");
        const float r=doc->GetContext()? doc->GetContext()->GetDensityIndependentPixelRatio():1.f;
        for(auto* b:buttons)
        {
            if(!b->IsVisible(true)) continue;
            auto* f=b->GetParentNode();
            require(f && f->IsClassSet("infield"),"a field's button sits in an .infield");
            const float ft=f->GetAbsoluteTop(), fb=ft+f->GetOffsetHeight(), fr=f->GetAbsoluteLeft()+f->GetOffsetWidth();
            const float bt=b->GetAbsoluteTop(), bb=bt+b->GetOffsetHeight(), br=b->GetAbsoluteLeft()+b->GetOffsetWidth();
            if(bt-ft<2.f*r-.5f || fb-bb<2.f*r-.5f || std::abs((bt-ft)-(fb-bb))>1.f || fr-br<2.f*r-.5f)
                std::cerr<<"field button "<<b->GetInnerRML()<<": field "<<ft<<".."<<fb<<" right "<<fr<<", button "<<bt<<".."<<bb<<" right "<<br<<'\n';
            require(bt-ft>=2.f*r-.5f && fb-bb>=2.f*r-.5f,"a field's button is inset from the field's top and bottom");
            require(std::abs((bt-ft)-(fb-bb))<=1.f,"a field's button is vertically centred in the field");
            require(fr-br>=2.f*r-.5f,"a field's button is inset from the field's right edge");
        }
    }
    // The confirm card (ssnewuiconfirmdocs.h; in-world 2026-11-30 the quit question showed a scrollbar beside its one
    // line, and its foot sat off the message's edge and the card's padding):
    // - no part of the card is squeezed: each sits under the one before it, and a part that scrolls (the message, the
    //   list) scrolls only when its content is taller than its max-height;
    // - the card's padding is even on all four sides and in steps of 4 dp (rule 5.2);
    // - the foot is one row: the toggle's left edge on the message's text edge, the toggle, its label and the buttons
    //   on one centre line, the last button's right edge on the card's content edge.
    if(auto* card=doc->GetElementById("cfm"); card && card->IsVisible(true))
    {
        const float r=doc->GetContext()? doc->GetContext()->GetDensityIndependentPixelRatio():1.f;
        const auto cpos=card->GetAbsoluteOffset(Rml::BoxArea::Content), bpos=card->GetAbsoluteOffset(Rml::BoxArea::Border);
        const auto csize=card->GetBox().GetSize(Rml::BoxArea::Content), bsize=card->GetBox().GetSize(Rml::BoxArea::Border);
        const float cl=cpos.x, ct=cpos.y, cr=cl+csize.x, cb=ct+csize.y;
        const float bl=bpos.x, bt=bpos.y, br=bl+bsize.x, bb=bt+bsize.y;
        // the inset from the card's outer (border) edge to the content edge, as one sees it
        const float inL=(cl-bl)/r, inR=(br-cr)/r, inT=(ct-bt)/r, inB=(bb-cb)/r;
        std::vector<Rml::Element*> parts;
        for(int i=0;i<card->GetNumChildren();++i) if(auto* k=card->GetChild(i); k->IsVisible(true) && k->GetOffsetHeight()>0.f) parts.push_back(k);
        require(!parts.empty(),"the confirm card has parts");
        const float firstTop=parts.front()->GetAbsoluteTop(), lastBottom=parts.back()->GetAbsoluteTop()+parts.back()->GetOffsetHeight();
        std::cout<<"confirm card: inset l "<<inL<<" r "<<inR<<" t "<<inT<<" b "<<inB<<" dp; content above first part "
                 <<(firstTop-ct)/r<<", below last "<<(cb-lastBottom)/r<<" dp\n";
        float prevBottom=ct;
        for(auto* k:parts)
        {
            const float top=k->GetAbsoluteTop();
            std::cout<<"  ."<<k->GetClassNames()<<" top "<<(top-ct)/r<<" h "<<k->GetOffsetHeight()/r<<" gap "<<(top-prevBottom)/r
                     <<" scroll "<<k->GetScrollHeight()/r<<"/"<<k->GetClientHeight()/r<<" dp\n";
            require(top>=prevBottom-.5f,"a part of the confirm card sits under the one before it (none squeezed)");
            prevBottom=top+k->GetOffsetHeight();
            if(k->GetScrollHeight()>k->GetClientHeight()+.5f)
            {
                const float maxH=k->GetComputedValues().max_height().value; // (px)
                std::cerr<<"confirm card: ."<<k->GetClassNames()<<" scrolls: content "<<k->GetScrollHeight()<<" px in "<<k->GetClientHeight()
                         <<" px, max-height "<<maxH<<" px\n";
                require(k->GetComputedValues().overflow_y()==Rml::Style::Overflow::Auto || k->GetComputedValues().overflow_y()==Rml::Style::Overflow::Scroll,
                        "only a scrolling part of the confirm card holds more than it shows");
                require(k->GetBox().GetSize(Rml::BoxArea::Border).y>=maxH-1.f,"a confirm card part scrolls only once its content is taller than its max-height (no stray scrollbar)");
            }
        }
        require(std::abs(inL-inR)<.51f && std::abs(inT-inB)<.51f && std::abs(inL-inT)<.51f,"the confirm card's padding is even on all four sides");
        require(std::abs(firstTop-ct)<.51f && std::abs(cb-lastBottom)<.51f,"the confirm card's first and last parts sit on its content edges");
        if(auto* foot=parts.back(); foot->IsClassSet("foot"))
        {
            Rml::ElementList all, buttons; foot->GetElementsByClassName(all,"nbtn");
            for(auto* e:all) if(e->IsVisible(true)) buttons.push_back(e); // (not data-for's hidden template)
            require(!buttons.empty(),"the confirm card's foot has buttons");
            const auto mid=[](Rml::Element* e){ return e->GetAbsoluteTop()+e->GetOffsetHeight()*.5f; };
            const float line=mid(buttons.front());
            for(auto* b:buttons) require(std::abs(mid(b)-line)<=.51f,"the confirm card's buttons share one centre line");
            float tallest=0.f; for(auto* b:buttons) tallest=std::max(tallest,float(b->GetOffsetHeight()));
            require(foot->GetOffsetHeight()<=tallest+.51f,"the confirm card's foot is one row, as tall as its buttons");
            auto* last=buttons.back();
            const float lastRight=last->GetAbsoluteLeft()+last->GetOffsetWidth();
            std::cout<<"  foot: last button right "<<(cr-lastRight)/r<<" dp in from the content edge\n";
            require(std::abs(lastRight-cr)<=.51f,"the confirm card's last button's right edge is on the content edge");
            Rml::ElementList toggles; foot->GetElementsByClassName(toggles,"toggle");
            for(auto* t:toggles)
            {
                if(!t->IsVisible(true)) continue;
                Rml::ElementList labels; t->GetParentNode()->GetElementsByTagName(labels,"span");
                // the message's text edge: its first line's left (a paragraph, the question, the title, else the content edge)
                float textLeft=cl;
                for(auto* k:parts) if(k!=foot) { textLeft=k->GetAbsoluteOffset(Rml::BoxArea::Content).x; break; }
                std::cout<<"  foot: toggle left "<<(t->GetAbsoluteLeft()-textLeft)/r<<" dp from the text edge, centre "<<(mid(t)-line)/r
                         <<" dp from the buttons'";
                for(auto* s:labels) std::cout<<", label centre "<<(mid(s)-line)/r<<" dp, size "<<s->GetComputedValues().font_size()/r
                                             <<", text "<<s->GetScrollWidth()/r<<" dp in "<<s->GetClientWidth()/r;
                std::cout<<'\n';
                require(std::abs(t->GetAbsoluteLeft()-textLeft)<=.51f && std::abs(t->GetAbsoluteLeft()-cl)<=.51f,
                        "the confirm card's toggle shares the message's left edge");
                require(std::abs(mid(t)-line)<=.51f,"the confirm card's toggle is on the buttons' centre line");
                for(auto* s:labels) require(std::abs(mid(s)-line)<=1.f,"the confirm card's toggle label is on the buttons' centre line");
                for(auto* s:labels) require(s->GetScrollWidth()<=s->GetClientWidth()+.51f,"the confirm card's toggle label fits beside the buttons");
            }
        }
    }
    // (the top bar's document; the pin bars' own #bar is the bottom pin bar, not audited here)
    if(auto* bar=doc->GetElementById("bar"); bar && !doc->GetElementById("bar-l"))
    {
        auto* place=doc->GetElementById("location"); auto* search=doc->GetElementById("command");
        require(place && search && place->GetOffsetWidth()>20.f && search->GetOffsetWidth()>20.f,"bar fields have width");
        require(std::abs(place->GetAbsoluteTop()-search->GetAbsoluteTop())<8.f,"top bar stays in one row");
        require(search->GetAbsoluteLeft()+search->GetOffsetWidth()<=bar->GetAbsoluteLeft()+bar->GetOffsetWidth()+2.f,"bar children fit");
        float previous=bar->GetAbsoluteLeft();
        for(int i=0;i<bar->GetNumChildren();++i)
        {
            auto* child=bar->GetChild(i);
            if(!child->IsVisible(true)) continue;
            require(child->GetAbsoluteLeft()>=previous-1.f,"bar children keep horizontal order");
            require(child->GetAbsoluteTop()>=bar->GetAbsoluteTop()-1.f && child->GetAbsoluteTop()+child->GetOffsetHeight()<=bar->GetAbsoluteTop()+bar->GetOffsetHeight()+1.f,"bar children stay in its row");
            previous=child->GetAbsoluteLeft()+child->GetOffsetWidth();
        }
    }
    if(auto* picker=doc->GetElementById("conversationPicker"); picker && picker->IsVisible(true))
    {
        auto* search=doc->GetElementById("conversationSearch"); auto* head=doc->GetElementById("chead");
        if (search && search->GetOffsetWidth()<=180.f)
            for(auto* ancestor=search;ancestor;ancestor=ancestor->GetParentNode())
                std::cerr << "picker layout " << ancestor->GetTagName() << '#' << ancestor->GetId()
                          << " width=" << ancestor->GetOffsetWidth() << " client=" << ancestor->GetClientWidth() << '\n';
        require(search && search->GetOffsetWidth()>180.f,"picker search is full width");
        require(head && picker->GetAbsoluteTop()>=head->GetAbsoluteTop()+head->GetOffsetHeight()-1.f,"picker does not hide window controls");
        Rml::ElementList rows; picker->GetElementsByClassName(rows,"opt");
        for(auto* row:rows)
        {
            require(row->GetId().starts_with("conversationOption-"),"picker keyboard targets resolve");
            require(row->GetOffsetWidth() > picker->GetClientWidth() * .8f,"picker highlight spans the row");
            Rml::ElementList labels; row->GetElementsByClassName(labels,"label");
            require(labels.size()==1 && labels[0]->GetOffsetWidth()>80.f,"picker reserves room for the name");
            require(!labels[0]->GetInnerRML().empty(),"picker name is present, including empty query");
            Rml::ElementList directions; row->GetElementsByClassName(directions,"direction");
            for (auto* direction : directions)
                if (direction->IsVisible(true))
                    require(Rml::ElementUtilities::GetStringWidth(direction,direction->GetInnerRML()) <= direction->GetClientWidth()+1.f,
                            "permission direction label fits without overlapping icons");
            Rml::ElementList groups; row->GetElementsByClassName(groups,"permissions");
            for (auto* group : groups)
            {
                float previous=group->GetAbsoluteLeft();
                for (int i=0;i<group->GetNumChildren();++i)
                {
                    auto* cell=group->GetChild(i); if (!cell->IsVisible(true)) continue;
                    require(cell->GetAbsoluteLeft() >= previous-1.f,"permission cells remain separate");
                    previous=cell->GetAbsoluteLeft()+cell->GetOffsetWidth();
                    require(previous <= group->GetAbsoluteLeft()+group->GetClientWidth()+1.f,"permissions fit the contact row");
                }
            }
        }
    }
    Rml::ElementList cards; doc->GetElementsByClassName(cards,"chatcard");
    for (auto* card : cards)
    {
        if (!card->IsVisible(true)) continue;
        auto* parent = card->GetParentNode();
        require(card->GetOffsetWidth() <= parent->GetClientWidth()+1.f,"chat card fits its message");
        Rml::ElementList photos; card->GetElementsByClassName(photos,"photo");
        for (auto* photo : photos)
            if (photo->IsVisible(true))
                require(photo->GetAbsoluteLeft()>=card->GetAbsoluteLeft()-1.f &&
                    photo->GetAbsoluteLeft()+photo->GetOffsetWidth()<=card->GetAbsoluteLeft()+card->GetOffsetWidth()+1.f,
                    "inline photo stays inside its card");
    }
    if(auto* header=doc->GetElementById("chead"))
        for(int index=0;index<header->GetNumChildren();++index)
        {
            auto* child=header->GetChild(index);
            if(!child->IsVisible(true)) continue;
            require(child->GetAbsoluteLeft()>=header->GetAbsoluteLeft()-1.f &&
                child->GetAbsoluteLeft()+child->GetOffsetWidth()<=header->GetAbsoluteLeft()+header->GetOffsetWidth()+1.f &&
                child->GetAbsoluteTop()+child->GetOffsetHeight()<=header->GetAbsoluteTop()+header->GetOffsetHeight()+1.f,
                "IM header actions fit, including Zoom and expanded rail");
        }
    Rml::ElementList requests; doc->GetElementsByClassName(requests,"request-actions");
    for(auto* actions:requests) if(actions->IsVisible(true))
        for(int index=0;index<actions->GetNumChildren();++index)
        {
            auto* button=actions->GetChild(index); if(!button->IsVisible(true)) continue;
            require(button->GetAbsoluteLeft()>=actions->GetAbsoluteLeft()-1.f &&
                button->GetAbsoluteLeft()+button->GetOffsetWidth()<=actions->GetAbsoluteLeft()+actions->GetOffsetWidth()+1.f,
                "inline request buttons wrap inside the message column");
            require(Rml::ElementUtilities::GetStringWidth(button,button->GetAttribute<Rml::String>("value",""))<=button->GetClientWidth()+1.f,
                "request button labels fit the measured control width");
        }
    Rml::ElementList distances; doc->GetElementsByClassName(distances,"distance");
    float edge=-1.f;
    for(auto* distance:distances)
    {
        if(!distance->IsVisible(true) || distance->GetOffsetWidth()<=0) continue;
        const float x=distance->GetAbsoluteLeft()+distance->GetOffsetWidth();
        if(edge>=0) require(std::abs(edge-x)<1.f,"Nearby distance columns align");
        edge=x;
    }
}
// Settings pages (settings_logs_render.py): boxes laid on top of each other inside #prefsRows. Two
// visible in-flow siblings whose boxes intersect (a row over the next, a button over text), or a box
// whose content spills out of it unclipped (multi-line text running over the next row), printed as
// "OVERLAP <scene>: ..." lines for the render log. Clipped / scrolling boxes may hold more than they show.
void auditSettingsOverlaps(const std::string& scene,Rml::Element* root)
{
    const auto name=[](Rml::Element* e){ return "#"+e->GetId()+" ."+e->GetClassNames()+" <"+e->GetTagName()+">"; };
    const auto inFlow=[](Rml::Element* e)
    {
        return e->IsVisible(true) && e->GetOffsetWidth()>0.5f && e->GetOffsetHeight()>0.5f && e->GetTagName()!="#text"
            && e->GetComputedValues().position()!=Rml::Style::Position::Absolute && e->GetComputedValues().position()!=Rml::Style::Position::Fixed;
    };
    std::vector<Rml::Element*> stack{root};
    while(!stack.empty())
    {
        Rml::Element* e=stack.back(); stack.pop_back();
        if(!e->IsVisible(true) || e->GetTagName()=="select" || e->GetTagName()=="selectbox") continue;
        std::vector<Rml::Element*> kids;
        for(int i=0;i<e->GetNumChildren();++i) if(inFlow(e->GetChild(i))) kids.push_back(e->GetChild(i));
        for(size_t a=0;a<kids.size();++a)
            for(size_t b=a+1;b<kids.size();++b)
            {
                const float ax=kids[a]->GetAbsoluteLeft(),ay=kids[a]->GetAbsoluteTop(),bx=kids[b]->GetAbsoluteLeft(),by=kids[b]->GetAbsoluteTop();
                const float w=std::min(ax+kids[a]->GetOffsetWidth(),bx+kids[b]->GetOffsetWidth())-std::max(ax,bx);
                const float h=std::min(ay+kids[a]->GetOffsetHeight(),by+kids[b]->GetOffsetHeight())-std::max(ay,by);
                if(w>1.5f && h>1.5f)
                    std::cout<<"OVERLAP "<<scene<<": "<<name(kids[a])<<" and "<<name(kids[b])<<" ("<<w<<"x"<<h<<" px) in "<<name(e)<<'\n';
            }
        if(e!=root && e->GetComputedValues().overflow_y()==Rml::Style::Overflow::Visible && e->GetOffsetHeight()>0.5f && e->GetScrollHeight()>e->GetClientHeight()+1.5f)
            std::cout<<"OVERLAP "<<scene<<": "<<name(e)<<" content "<<e->GetScrollHeight()<<" px spills out of its "<<e->GetClientHeight()<<" px box\n";
        if(e!=root && e->GetComputedValues().overflow_x()==Rml::Style::Overflow::Visible && e->GetOffsetWidth()>0.5f && e->GetScrollWidth()>e->GetClientWidth()+1.5f)
            std::cout<<"OVERLAP "<<scene<<": "<<name(e)<<" content "<<e->GetScrollWidth()<<" px runs out of its "<<e->GetClientWidth()<<" px width\n";
        for(auto* k:kids) stack.push_back(k);
    }
}
void save(const std::filesystem::path& path,int width,int height)
{
    std::vector<unsigned char> raw(size_t(width)*size_t(height)*4), top(raw.size());
    glReadPixels(0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,raw.data());
    const size_t stride=size_t(width)*4;
    for (int y=0;y<height;++y) std::copy_n(raw.data()+size_t(height-1-y)*stride,stride,top.data()+size_t(y)*stride);
    png_image image{}; image.version=PNG_IMAGE_VERSION; image.width=unsigned(width); image.height=unsigned(height); image.format=PNG_FORMAT_RGBA;
    require(png_image_write_to_file(&image,path.c_str(),0,top.data(),0,nullptr)!=0,"write PNG");
}
}
int main(int argc,char** argv)
{
    try
    {
        require(argc==6,"source-root icons output width height");
        require(std::getenv("LIBGL_ALWAYS_SOFTWARE") && std::string(std::getenv("LIBGL_ALWAYS_SOFTWARE"))=="1","software-only environment required");
        const int width=std::stoi(argv[4]),height=std::stoi(argv[5]);
        require(width>0 && width<=3840 && height>0 && height<=2160,"bounded render dimensions");
        auto display=eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA,EGL_DEFAULT_DISPLAY,nullptr);
        require(display!=EGL_NO_DISPLAY && eglInitialize(display,nullptr,nullptr),"Mesa EGL initialise");
        require(eglBindAPI(EGL_OPENGL_API),"OpenGL API");
        const EGLint attributes[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_DEPTH_SIZE,24,EGL_STENCIL_SIZE,8,EGL_NONE};
        EGLConfig config{}; EGLint count=0; require(eglChooseConfig(display,attributes,&config,1,&count) && count==1,"EGL config");
        const EGLint surfaceAttributes[]={EGL_WIDTH,width,EGL_HEIGHT,height,EGL_NONE};
        auto surface=eglCreatePbufferSurface(display,config,surfaceAttributes);
        const EGLint contextAttributes[]={EGL_CONTEXT_MAJOR_VERSION,3,EGL_CONTEXT_MINOR_VERSION,3,EGL_CONTEXT_OPENGL_PROFILE_MASK,EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,EGL_NONE};
        auto glContext=eglCreateContext(display,config,EGL_NO_CONTEXT,contextAttributes);
        require(eglMakeCurrent(display,surface,surface,glContext),"EGL current");
        require(RmlGL3::Initialize(),"GL3 initialize");
        const std::string device=reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        require(device.find("llvmpipe")!=std::string::npos || device.find("softpipe")!=std::string::npos,"refusing hardware renderer");
        std::cout << "CPU rasterizer: " << device << '\n';
        {
            Renderer renderer; renderer.iconDirectory=argv[2]; require(bool(renderer),"official renderer"); renderer.SetViewport(width,height);
            System system; Rml::SetSystemInterface(&system); Rml::SetRenderInterface(&renderer); require(Rml::Initialise(),"RmlUi init"); ssnewui::registerFittedSelect();
            SVG_RendererHooks hooks={LLFontFreeTypeSvgRenderer::OnInit,LLFontFreeTypeSvgRenderer::OnFree,LLFontFreeTypeSvgRenderer::OnRender,LLFontFreeTypeSvgRenderer::OnPresetGlypthSlot};
            require(slRmlSetSvgHooks(&hooks),"classic emoji rasterizer");
            const std::filesystem::path root=argv[1];
            for (const char* file:{"Inter-Regular.ttf","Inter-Medium.ttf","Inter-SemiBold.ttf","Inter-Bold.ttf"})
                require(Rml::LoadFontFace((root/"indra/newview/fontsets"/file).string()),"Inter font");
            // Fonts are supplied by the same package and system, never substituted bitmap text.
            for (const auto& dir:{root/"build-linux-x86_64/newview/packaged/fonts",root/"indra/newview/fonts",std::filesystem::path("/usr/share/fonts/truetype/dejavu")})
                for (const char* file:{"TwemojiSVG.ttf","DejaVuSans.ttf","DejaVuSansMono.ttf"})
                    if (std::filesystem::is_regular_file(dir/file)) Rml::LoadFontFace((dir/file).string(),true);
            // The broad-script fixture needs only these system faces, not every installed font.
            for (const char* file:{"/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
                "/usr/share/fonts/noto/NotoSans-Regular.ttf", "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc"})
                if(std::filesystem::is_regular_file(file)) Rml::LoadFontFace(file,true);
            labRegisterImageDecorator(argv[2]);
            std::filesystem::create_directories(argv[3]);
            // SL_DENSITIES=1,1.25,1.75: other UI scales (the files say which); default 1 and 1.5
            std::vector<float> densities{1.f,1.5f};
            if(const char* list=std::getenv("SL_DENSITIES"))
            {
                densities.clear();
                for(std::string rest=list;!rest.empty();)
                {
                    const size_t comma=rest.find(',');
                    densities.push_back(std::stof(rest.substr(0,comma)));
                    rest=comma==std::string::npos?std::string():rest.substr(comma+1);
                }
            }
            for (float density:densities)
            {
                auto* context=Rml::CreateContext("software",{width,height}); require(context,"context");
                context->SetDensityIndependentPixelRatio(density);
                auto scenes=labNewUIScenes(context);
                if(const char* fixtures=std::getenv("SL_CAMERA_FIXTURES"))
                {
                    scenes.clear();
                    for(const auto& file:std::filesystem::directory_iterator(fixtures))
                    {
                        if(file.path().extension()!=".rml") continue;
                        std::ifstream stream(file.path());
                        const std::string raw((std::istreambuf_iterator<char>(stream)),{});
                        const std::string name=file.path().stem().string();
                        scenes.push_back({name,"dark",{SSNewUIKit::themed(raw.c_str(),SSNewUIKit::tokens(name.find("light")!=std::string::npos?SSNewUIKit::Theme::Light:SSNewUIKit::Theme::Dark,true))},
                          [name](Rml::Context* c,const std::vector<Rml::ElementDocument*>& docs)
                          {
                            auto* d=docs.front();const float dp=c->GetDensityIndependentPixelRatio();
                            if(name.starts_with("settings-"))
                            {
                                // An inert Settings search / Ctrl+K snapshot (scripts/ui/settings_search_render.py). The Settings
                                // window takes the viewer's default place (ssNewUIRegisterPreferences: 1280 x 860 dp at (60, 56),
                                // 3200 x 1560 dp at most from 2800 dp wide), clamped onto the screen as the window framework does.
                                const float vw=float(c->GetDimensions().x)/dp,vh=float(c->GetDimensions().y)/dp;
                                if(auto* rows=d->GetElementById("prefsRows"))
                                {
                                    float x=60.f,y=56.f,w=1280.f,h=860.f;
                                    if(vw>=2800.f){w=std::min(3200.f,vw-120.f);h=std::min(1560.f,vh-120.f);}
                                    w=std::min(w,vw);h=std::min(h,vh);x=std::min(x,vw-w);y=std::min(y,vh-h);
                                    d->SetProperty("left",std::to_string(x)+"dp");d->SetProperty("top",std::to_string(y)+"dp");
                                    d->SetProperty("width",std::to_string(w)+"dp");d->SetProperty("height",std::to_string(h)+"dp");
                                    c->Update();
                                    // settings-page="k" (settings_logs_render.py): the page scrolled down by k viewports, so a long
                                    // page is seen whole (clamped at its end).
                                    if(const float page=d->GetAttribute<float>("settings-page",0.f);page>0.f)
                                    {
                                        rows->SetScrollTop(std::min(page*rows->GetClientHeight()*0.9f,std::max(0.f,rows->GetScrollHeight()-rows->GetClientHeight())));
                                        c->Update();
                                    }
                                    require(d->GetAbsoluteLeft()>=0 && d->GetAbsoluteTop()>=0 && d->GetAbsoluteLeft()+d->GetOffsetWidth()<=c->GetDimensions().x+1 && d->GetAbsoluteTop()+d->GetOffsetHeight()<=c->GetDimensions().y+1,"settings window fits viewport");
                                    // Cards stay inside the results column (no horizontal overflow at any scale).
                                    Rml::ElementList cards,scards;d->GetElementsByClassName(cards,"pref-card");d->GetElementsByClassName(scards,"scard");
                                    cards.insert(cards.end(),scards.begin(),scards.end());
                                    const float right=rows->GetAbsoluteLeft()+rows->GetOffsetWidth();
                                    for(auto* card:cards)require(card->GetAbsoluteLeft()+card->GetOffsetWidth()<=right+1.f,"result card inside the results column");
                                    const std::string stem=name+"_"+std::to_string(c->GetDimensions().x)+"x"+std::to_string(c->GetDimensions().y)+"_"+(dp==1.f?"1":"1.5");
                                    // (the pixel width is what the viewer's ssprefs::columnsFor reads: settings_logs_render.py keeps
                                    // the column variant it gives)
                                    std::cout<<stem<<": results column "<<rows->GetClientWidth()/dp<<" dp, "<<rows->GetClientWidth()<<" px, "<<cards.size()<<" cards\n";
                                    auditSettingsOverlaps(stem,rows);
                                }
                                else
                                {
                                    c->Update();auto* surface=d->GetElementById("surface");
                                    require(surface && surface->GetAbsoluteLeft()>=0 && surface->GetAbsoluteLeft()+surface->GetOffsetWidth()<=c->GetDimensions().x,"palette fits viewport");
                                }
                                return;
                            }
                            if(name.starts_with("modal-"))
                            {
                                // an inert snapshot of the modal surface (scripts/ui/newui_modal_render.py): no camera layout, the card fits
                                c->Update();auto* card=d->GetElementById("cfm");
                                require(card && card->GetAbsoluteLeft()>=0 && card->GetAbsoluteTop()>=0 && card->GetAbsoluteLeft()+card->GetOffsetWidth()<=c->GetDimensions().x && card->GetAbsoluteTop()+card->GetOffsetHeight()<=c->GetDimensions().y,"modal card fits viewport");
                                return;
                            }
                            if(name.starts_with("pose-"))
                            {
                                // #1669 an inert snapshot of a Pose Studio window (scripts/ui/pose_studio_render.py): placed and
                                // clamped to the screen as the viewer places it (sswin), its body scrolled as asked, and every
                                // visible control inside the window's width
                                sswin::Screen s; s.right=float(c->GetDimensions().x)/dp; s.bottom=float(c->GetDimensions().y)/dp;
                                sswin::Rect r{d->GetAttribute<float>("pose-x",40.f),d->GetAttribute<float>("pose-y",40.f),d->GetAttribute<float>("pose-w",600.f),d->GetAttribute<float>("pose-h",600.f)};
                                r=sswin::clampToScreen(r,d->GetAttribute<float>("pose-minw",300.f),d->GetAttribute<float>("pose-minh",240.f),s);
                                d->SetProperty("left",std::to_string(r.x)+"dp");d->SetProperty("top",std::to_string(r.y)+"dp");
                                d->SetProperty("width",std::to_string(r.w)+"dp");d->SetProperty("height",std::to_string(r.h)+"dp");
                                c->Update();
                                if(auto* body=d->GetElementById("body"); body && d->GetAttribute<Rml::String>("pose-scroll","")=="bottom")
                                { body->SetScrollTop(body->GetScrollHeight()); c->Update(); }
                                const float left=d->GetAbsoluteLeft(), right=left+d->GetOffsetWidth();
                                require(left>=0 && right<=c->GetDimensions().x+1 && d->GetAbsoluteTop()>=0 && d->GetAbsoluteTop()+d->GetOffsetHeight()<=c->GetDimensions().y+1,"pose window fits viewport");
                                std::vector<Rml::Element*> stack{d};
                                bool fits=true;
                                while(!stack.empty())
                                {
                                    Rml::Element* e=stack.back(); stack.pop_back();
                                    if(!e->IsVisible(true) || e->GetTagName()=="selectbox") continue;
                                    if(e!=d && e->GetOffsetWidth()>0 && (e->GetAbsoluteLeft()<left-1.f || e->GetAbsoluteLeft()+e->GetOffsetWidth()>right+1.f))
                                    { std::cerr << name << ": #" << e->GetId() << " ." << e->GetClassNames() << " (" << e->GetTagName() << ") overflows the window\n"; fits=false; }
                                    // a control row: its controls inside it (a column of the window's two)
                                    if(e->IsClassSet("psr"))
                                        for(int i=0;i<e->GetNumChildren();++i)
                                            if(auto* k=e->GetChild(i); k->IsVisible(true) && k->GetOffsetWidth()>0 &&
                                               k->GetAbsoluteLeft()+k->GetOffsetWidth()>e->GetAbsoluteLeft()+e->GetOffsetWidth()+1.f)
                                            { std::cerr << name << ": #" << k->GetId() << " ." << k->GetClassNames() << " overflows its row\n"; fits=false; }
                                    for(int i=0;i<e->GetNumChildren();++i) stack.push_back(e->GetChild(i));
                                }
                                require(fits || std::getenv("SL_POSE_FIT_WARN"),"pose window controls fit its width");
                                return;
                            }
                            if(name.starts_with("outfits-"))
                            {
                                // #703 decision 22: an inert snapshot of the outfit chooser or Edit outfit (scripts/ui/outfits_render.py),
                                // placed as the window framework places it: floating, clamped onto the screen (sswin); docked at the
                                // right edge, flush with it under the bar at its own size. Every visible element stays inside the
                                // window's width, and every row inside its list.
                                sswin::Screen s; s.right=float(c->GetDimensions().x)/dp; s.bottom=float(c->GetDimensions().y)/dp;
                                sswin::Rect r{d->GetAttribute<float>("outfits-x",16.f),d->GetAttribute<float>("outfits-y",56.f),d->GetAttribute<float>("outfits-w",320.f),d->GetAttribute<float>("outfits-h",480.f)};
                                if(r.x<0.f) r.x=s.right+r.x-r.w; // (negative: from the right, as the kinds' default places)
                                if(d->GetAttribute<Rml::String>("outfits-dock","")=="right") { r.h=std::min(r.h,s.bottom-r.y-8.f); r.x=s.right-r.w; }
                                else r=sswin::clampToScreen(r,d->GetAttribute<float>("outfits-minw",280.f),d->GetAttribute<float>("outfits-minh",260.f),s);
                                d->SetProperty("left",std::to_string(r.x)+"dp");d->SetProperty("top",std::to_string(r.y)+"dp");
                                d->SetProperty("width",std::to_string(r.w)+"dp");d->SetProperty("height",std::to_string(r.h)+"dp");
                                c->Update();
                                const float left=d->GetAbsoluteLeft(), right=left+d->GetOffsetWidth();
                                require(left>=0 && right<=c->GetDimensions().x+1 && d->GetAbsoluteTop()>=0 && d->GetAbsoluteTop()+d->GetOffsetHeight()<=c->GetDimensions().y+1,"outfit window fits viewport");
                                std::vector<Rml::Element*> stack{d};
                                bool fits=true;
                                while(!stack.empty())
                                {
                                    Rml::Element* e=stack.back(); stack.pop_back();
                                    if(!e->IsVisible(true) || e->GetTagName()=="selectbox") continue;
                                    if(e!=d && e->GetOffsetWidth()>0 && (e->GetAbsoluteLeft()<left-1.f || e->GetAbsoluteLeft()+e->GetOffsetWidth()>right+1.f))
                                    { std::cerr << name << ": #" << e->GetId() << " ." << e->GetClassNames() << " (" << e->GetTagName() << ") overflows the window\n"; fits=false; }
                                    for(int i=0;i<e->GetNumChildren();++i) stack.push_back(e->GetChild(i));
                                }
                                std::cout<<name<<": "<<r.x<<","<<r.y<<" "<<r.w<<"x"<<r.h<<" dp\n";
                                require(fits || std::getenv("SL_OUTFITS_FIT_WARN"),"outfit window's elements fit its width");
                                return;
                            }
                            if(name.starts_with("weather-"))
                            {
                                // an inert snapshot of the Weather window (#1669, scripts/ui/weather_render.py): placed as the
                                // native windows place it by default (top right of the floater area, kept on screen), every row fits
                                const float vw=float(c->GetDimensions().x)/dp,vh=float(c->GetDimensions().y)/dp;
                                const float w=380.f,h=std::min(720.f,vh-48.f);
                                // #1013 out in an OS window of its own ("-popped"): it fills that window (here its client
                                // area, at the top left: 380 x h dp), as ssnativewindows.cpp apply() lays it out
                                const bool popped=name.find("-popped")!=std::string::npos;
                                if(popped) require(d->IsClassSet("popped"),"popped weather scene has body.popped");
                                d->SetProperty("left",popped?std::string("0dp"):std::to_string(vw-8.f-w)+"dp");d->SetProperty("top",popped?"0dp":"40dp");
                                d->SetProperty("width",std::to_string(w)+"dp");d->SetProperty("height",std::to_string(h)+"dp");
                                c->Update();
                                require(d->GetAbsoluteLeft()>=0 && d->GetAbsoluteTop()+d->GetOffsetHeight()<=c->GetDimensions().y+1,"weather window fits viewport");
                                if(name.find("-end-")!=std::string::npos)
                                    if(auto* scroll=d->GetElementById("wxscroll")) { scroll->SetScrollTop(scroll->GetScrollHeight()); c->Update(); }
                                Rml::ElementList rows; d->GetElementsByClassName(rows,"rrow");
                                for(auto* row:rows)
                                    for(int i=0;i<row->GetNumChildren();++i)
                                    {
                                        auto* child=row->GetChild(i); if(!child->IsVisible(true)) continue;
                                        require(child->GetAbsoluteLeft()+child->GetOffsetWidth()<=row->GetAbsoluteLeft()+row->GetOffsetWidth()+1.f,"weather row's controls fit the row");
                                    }
                                // #1013 the "where it lives" menu: inside the window, under its more button, right edges aligned
                                if(auto* m=d->GetElementById("wmenu"))
                                {
                                    auto* more=d->GetElementById("wwhere");
                                    require(more && more->IsVisible(true),"weather more button shows");
                                    require(m->GetAbsoluteLeft()>=d->GetAbsoluteLeft() && m->GetAbsoluteLeft()+m->GetOffsetWidth()<=d->GetAbsoluteLeft()+d->GetOffsetWidth()+1.f,"where-it-lives menu inside the window");
                                    std::cout<<name<<": menu "<<(m->GetAbsoluteLeft()-d->GetAbsoluteLeft())/dp<<".."<<(m->GetAbsoluteLeft()+m->GetOffsetWidth()-d->GetAbsoluteLeft())/dp
                                             <<" dp, more button "<<(more->GetAbsoluteLeft()-d->GetAbsoluteLeft())/dp<<".."<<(more->GetAbsoluteLeft()+more->GetOffsetWidth()-d->GetAbsoluteLeft())/dp<<" dp\n";
                                    require(m->GetAbsoluteTop()>=more->GetAbsoluteTop()+more->GetOffsetHeight(),"where-it-lives menu under the more button");
                                    require(std::abs(m->GetAbsoluteLeft()+m->GetOffsetWidth()-(more->GetAbsoluteLeft()+more->GetOffsetWidth()))<=2.f*dp,"menu's right edge on the more button's");
                                }
                                return;
                            }
                            const auto bar=sscambar::layoutBar(float(c->GetDimensions().x)/dp,1.f);
                            const auto box=[d](const char* id,float x,float w){if(auto* e=d->GetElementById(id)){e->SetProperty("left",std::to_string(x)+"dp");e->SetProperty("width",std::to_string(w)+"dp");}};
                            box("bar",bar.left,bar.width);const float origin=bar.left+1;
                            box("leave",bar.leave.x-origin,bar.leave.w);box("saveto",bar.saveTo.x-origin,bar.saveTo.w);
                            box("avatars",bar.avatars.x-origin,bar.avatars.w);box("layer",bar.layer.x-origin,bar.layer.w);
                            box("shutter",bar.shutter.x-origin,bar.shutter.w);box("size",bar.size.x-origin,bar.size.w);box("controls",bar.controls.x-origin,bar.controls.w);
                            // The popovers stand over their buttons (sscambar::popoverLeft, as the viewer's layout()).
                            const float windowDp=float(c->GetDimensions().x)/dp;
                            const auto over=[&](const char* id,const sscambar::Box& button,float width){box(id,sscambar::popoverLeft(button.x+button.w*0.5f,width,windowDp,1.f),width);};
                            over("savepop",bar.saveTo,320.f);over("diskpop",bar.saveTo,330.f);over("sizepop",bar.size,330.f);over("optpop",bar.size,330.f);
                            over("layerpop",bar.layer,300.f);over("avpop",bar.avatars,340.f);
                            c->Update();
                            sscamera::fitHelpLayer(d,float(c->GetDimensions().x)/dp,float(c->GetDimensions().y)/dp,dp);c->Update();
                            auto* shutter=d->GetElementById("shutter");
                            require(shutter && shutter->GetOffsetWidth()>=45*dp && shutter->GetOffsetHeight()>=45*dp,"camera shutter has full geometry");
                            if(name.find("camera-hover-")==0)
                            {
                                c->ProcessMouseMove(int(shutter->GetAbsoluteLeft()+shutter->GetOffsetWidth()/2),int(shutter->GetAbsoluteTop()+shutter->GetOffsetHeight()/2),0);
                                c->Update();require(shutter->IsPseudoClassSet("hover"),"actual pointer reaches shutter hover state");
                            }
                            for(const char* id:{"tipwrap","help"}) if(auto* e=d->GetElementById(id);e && e->IsVisible(true))
                                require(e->GetAbsoluteLeft()>=0 && e->GetAbsoluteTop()>=0 && e->GetAbsoluteLeft()+e->GetOffsetWidth()<=c->GetDimensions().x+1 && e->GetAbsoluteTop()+e->GetOffsetHeight()<=c->GetDimensions().y+1,"camera help fits viewport");
                          }});
                    }
                }
                // SL_NEWUI_RENDER_CLEAR=0: a transparent background (premultiplied), to lay the UI over a picture of the world.
                const float clearAlpha=std::getenv("SL_NEWUI_RENDER_CLEAR") && std::string(std::getenv("SL_NEWUI_RENDER_CLEAR"))=="0" ? 0.f : 1.f;
                for (auto& scene:scenes)
                {
                    const bool wanted=scene.name.starts_with("camera-") || scene.name.starts_with("newui-menu-") || scene.name.starts_with("newui-display-names-") || scene.name.starts_with("newui-main-") || scene.name.starts_with("newui-stand-") || scene.name.starts_with("newui-nearby-") || scene.name.starts_with("newui-chat-") || scene.name.starts_with("newui-chat-grouped-") || scene.name.starts_with("newui-picker-") || scene.name.starts_with("newui-icon-kit-") || scene.name.starts_with("newui-friends-");
                    // SL_NEWUI_RENDER_ALL=1: every lab scene (status, tools, windows, palette too);
                    // SL_NEWUI_RENDER_ONLY=a,b: only the scenes whose names start with one of these.
                    const char* only=std::getenv("SL_NEWUI_RENDER_ONLY");
                    const bool all=(std::getenv("SL_NEWUI_RENDER_ALL") && std::string(std::getenv("SL_NEWUI_RENDER_ALL"))=="1") || (only && *only);
                    if(!all && (!wanted || scene.name.starts_with("newui-nearby-menu-"))) continue;
                    if(only && *only)
                    {
                        bool listed=false; std::string rest=only;
                        for(size_t at=0;at<=rest.size();)
                        {
                            const size_t end=std::min(rest.find(',',at),rest.size());
                            if(end>at && scene.name.starts_with(rest.substr(at,end-at))) listed=true;
                            at=end+1;
                        }
                        if(!listed) continue;
                    }
                    std::vector<Rml::ElementDocument*> docs;
                    // SL_NEWUI_RENDER_GLASS=1: the documents carry .glass, as on a target that runs the kit's blur.
                    const bool glass=std::getenv("SL_NEWUI_RENDER_GLASS") && std::string(std::getenv("SL_NEWUI_RENDER_GLASS"))=="1";
                    for (auto& markup:scene.rmls) { auto* doc=context->LoadDocumentFromMemory(markup); require(doc,"document"); doc->SetClass("glass",glass); docs.push_back(doc); doc->Show(); }
                    if(scene.prepare) scene.prepare(context,docs);
                    for(int frame=0;frame<3;++frame) { context->Update();
                        if (frame==0) { system.time += scene.name.starts_with("newui-chat-rail-3-") ? .07 : .25; context->Update(); }
                        for(auto* document:docs) { const bool pickerChanged=ssnewui::positionConversationPicker(document); const bool buttonsChanged=ssnewui::sizeConversationRequestButtons(document); if(pickerChanged || buttonsChanged) context->Update(); }
 glClearColor(0.08f*clearAlpha,0.1f*clearAlpha,0.13f*clearAlpha,clearAlpha); glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT); renderer.BeginFrame(); context->Render(); renderer.EndFrame(); }
                    auto name=scene.name+"_"+std::to_string(width)+"x"+std::to_string(height)+"_"+(density==1.f?std::string("1"):density==1.5f?std::string("1.5"):std::to_string(density).substr(0,4))+".png";
                    save(std::filesystem::path(argv[3])/name,width,height); std::cout << name << '\n';
                    for(auto* doc:docs) if(!scene.name.starts_with("camera-")) audit(doc);
                    for(auto* doc:docs) doc->Close();
                    context->Update();
                }
                Rml::RemoveContext("software");
            }
            Rml::Shutdown();
        }
        RmlGL3::Shutdown(); eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT); eglDestroyContext(display,glContext); eglDestroySurface(display,surface); eglTerminate(display);
        return 0;
    }
    catch(const std::exception& error) { std::cerr << "FAIL: " << error.what() << '\n'; return 1; }
}
