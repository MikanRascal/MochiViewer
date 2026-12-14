// CPU-only: the viewer's RmlUi decorator instancers survive no Rml::Shutdown (ssrmluisession.h).
// A GPU-loss recovery (#1547) shuts RmlUi down and initialises it again; the second session's first
// "decorator: llavatar(...)" was parsed through the first session's freed property parsers (a
// SIGSEGV in PropertyDefinition::ParseValue). This runs three sessions, the shape of two recoveries.
#include "ssnewuiimagegeometry.h"
#include "ssrmluisession.h"

#include <RmlUi/Core.h>
#include <cstdlib>
#include <iostream>

namespace
{
struct Sink final : Rml::RenderInterface
{
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>, Rml::Span<const int>) override { return 1; }
    void RenderGeometry(Rml::CompiledGeometryHandle, Rml::Vector2f, Rml::TextureHandle) override {}
    void ReleaseGeometry(Rml::CompiledGeometryHandle) override {}
    Rml::TextureHandle LoadTexture(Rml::Vector2i& size, const Rml::String&) override { size = { 4, 4 }; return 1; }
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>, Rml::Vector2i) override { return 1; }
    void ReleaseTexture(Rml::TextureHandle) override {}
    void EnableScissorRegion(bool) override {}
    void SetScissorRegion(Rml::Rectanglei) override {}
};
// A third instancer type, as ssrmluiatlas registers "llimage" next to the native image ones.
struct Probe final : Rml::DecoratorInstancer
{
    static inline int alive = 0;
    Probe()
    {
        RegisterProperty("name", "").AddParser("string");
        RegisterProperty("mode", "scale").AddParser("keyword", "scale, solid");
        RegisterShorthand("decorator", "name, mode", Rml::ShorthandType::FallThrough);
        ++alive;
    }
    ~Probe() override { --alive; }
    Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String&, const Rml::PropertyDictionary&,
                                                     const Rml::DecoratorInstancerInterface&) override
    {
        return nullptr;
    }
};
void require(bool ok, const char* message)
{
    if (!ok)
    {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}
} // namespace

int main()
{
    for (int session = 0; session < 3; ++session)
    {
        Sink sink;
        Rml::SetRenderInterface(&sink);
        require(Rml::Initialise(), "RmlUi initialise");
        require(ssrmlui::SessionDecorators::current() == nullptr, "a new session starts without the last one's instancers");
        ssnewui::registerNativeImageDecorators();
        require(ssrmlui::registerSessionDecorator<Probe>("llprobe"), "register the probe instancer");
        auto* avatar = Rml::Factory::GetDecoratorInstancer("llavatar");
        auto* probe  = Rml::Factory::GetDecoratorInstancer("llprobe");
        require(avatar && probe && Probe::alive == 1, "instancers registered for this session");
        // Deterministic (no allocator luck): the factory's instancers are the ones this session owns,
        // never a process-lifetime object built in an earlier session.
        auto* owner = ssrmlui::SessionDecorators::current();
        require(owner && owner->find("llavatar") == avatar && owner->find("llphoto") == Rml::Factory::GetDecoratorInstancer("llphoto") &&
                    owner->find("llprobe") == probe,
                "every registered instancer is owned by the current RmlUi session");
        // A second registration in the same session keeps the first: parsed stylesheets point at it.
        ssnewui::registerNativeImageDecorators();
        require(ssrmlui::registerSessionDecorator<Probe>("llprobe"), "re-register the probe instancer");
        require(Rml::Factory::GetDecoratorInstancer("llavatar") == avatar && Rml::Factory::GetDecoratorInstancer("llprobe") == probe &&
                    Probe::alive == 1,
                "a same-session registration keeps the instancer");

        auto* context = Rml::CreateContext("session", { 256, 256 });
        require(context != nullptr, "context");
        // Parsing these runs every registered property's parsers: the crash site after a recovery.
        auto* doc = context->LoadDocumentFromMemory(
            "<rml><head><style>body{display:block;width:256px;height:256px;}"
            ".a{display:block;width:32px;height:32px;decorator:llavatar(missing-picture 1.5);}"
            ".p{display:block;width:32px;height:32px;decorator:llphoto('also-missing');}"
            ".q{display:block;width:32px;height:32px;decorator:llprobe(Home_Off solid);}"
            "</style></head><body><div class='a'/><div class='p'/><div class='q'/></body></rml>");
        require(doc != nullptr, "document with every session decorator");
        doc->Show();
        context->Update();
        context->Render();
        Rml::RemoveContext("session");
        Rml::Shutdown();
        require(ssrmlui::SessionDecorators::current() == nullptr && Probe::alive == 0,
                "Rml::Shutdown frees the session's instancers");
    }
    std::cout << "PASS: 3 RmlUi sessions, each parsing its decorators through its own instancers; "
                 "same-session re-registration kept; none survives Rml::Shutdown\n";
}
