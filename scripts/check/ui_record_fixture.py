"""Compile production UI pool/list/snapshot methods against CPU Vulkan sinks.

Only the device/texture host and RmlUi value types are substituted. State, handle
validation, pool allocation, capture, retention, snapshot and collection come from
ssrmluivk.cpp, including their failure paths. No GPU library/device or viewer build.
"""
from pathlib import Path


def fixture(root, source=None):
    if source is None:
        source = (Path(root) / "indra/newview/vkgfx/ssrmluivk.cpp").read_text()
    state = source[source.index("struct SSRmlUiVK::State\n"):source.index("\nSSRmlUiVK::State::~State()")]
    state = state.replace("std::array<Texture, kTextures>", "CountingArray<Texture, kTextures>")
    chunks = [source[source.index("constexpr uint32_t kGeometry"):source.index("// Stage and access scope")]]
    for first, last in [
        ("uint32_t SSRmlUiVK::State::allocate(", "bool SSRmlUiVK::State::pipelines("),
        ("void SSRmlUiVK::collect(", "Rml::TextureHandle SSRmlUiVK::GenerateTexture("),
        ("Rml::TextureHandle SSRmlUiVK::externalTexture(", "void SSRmlUiVK::setNamedTextureSource("),
        ("Rml::TextureHandle SSRmlUiVK::createAtlas(", "Rml::TextureHandle SSRmlUiVK::LoadTexture("),
        ("void SSRmlUiVK::ReleaseTexture(", "Rml::LayerHandle SSRmlUiVK::PushLayer("),
    ]:
        chunks.append(source[source.index(first):source.index(last)])
    # The first range includes snapshot's function-try-block and immutable descriptor writes.
    stub = (Path(root) / "scripts/check/ui_record_fixture.cpp.in").read_text()
    return stub.replace("// PRODUCTION_CONSTANTS", chunks[0]).replace("// PRODUCTION_STATE", state).replace(
        "// PRODUCTION_METHODS", "\n".join(chunks[1:]))
