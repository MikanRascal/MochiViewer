"""Native-only windows out in an OS window of their own (#1013 on the #1669 windows; decision 3's "Own window").

The classic pop-out machinery carries them: LLFloaterPopout's SDL window, Vulkan swapchain, input routing and
saved NativeFloaterWindows state, with a chrome-less carrier floater for the window and the document drawn by an
RmlUi context of its own (ssrmluihost.cpp) through LLVulkanContext::renderUIWindow's recorder. This check guards
the wiring that cannot be rendered or run without a viewer:

  SEAM     llfloaterpopout: the content hooks (sContentUpdate at the end of update(), sContentRender before
           the LLView draw), popOut(), a public placement(key), unnamed floaters saved under their string key.
  HOST     ssrmluihost: the pop-out contexts are removed before Rml::Shutdown and their backends dropped after
           it; poison() forgets them without RmlUi calls; a pop-out capture never poisons from inside a native
           window's UI scope (deferred to the tick); a slot keeps its backend until the session ends (no ReleaseRenderManagers); the render recorder
           path, not the LLView one.
  ATLAS    the skin atlas is mirrored into each pop-out backend (attachMirror) and every packed region follows.
  WINDOWS  ssnativewindows: the carrier floater, its own input view, the menu's Own window row, documents()
           and the viewer's layer leave a window that is out alone, the window comes back on dock.
  DOCS     Weather and Pose Studio show their "where it lives" button; the kit frames a popped window without
           border, rounding or grip.
  EXCLUDED Snapshot and Simple Snapshot stay docked (can_pop_out="false": main capture geometry, see
           doc/testplans/native-floater-windows.md); Photo Studio's panes stay windows of its one document.
"""
import re

NAME = "native-popout"
STAGE = "source"
DESCRIPTION = "native-only windows pop out through LLFloaterPopout: content seam, aux RmlUi contexts, atlas mirror, menu row"
GUARDS = "A pop-out that bypasses the classic machinery, an aux backend outliving RmlUi, a poison inside a native window's scope."

NV = "indra/newview/"


def read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return None


def body(src, signature):
    """The body of the first function whose definition starts with `signature` (brace matched)."""
    at = src.find(signature)
    if at < 0:
        return ""
    start = src.find("{", at)
    depth = 0
    for i in range(start, len(src)):
        if src[i] == "{":
            depth += 1
        elif src[i] == "}":
            depth -= 1
            if depth == 0:
                return src[start:i + 1]
    return ""


def run(ctx, result):
    files = {}
    for rel in ("llfloaterpopout.h", "llfloaterpopout.cpp", "ssrmluihost.h", "ssrmluihost.cpp", "ssrmluiatlas.cpp",
                "ssrmluiatlas.h", "ssnativewindows.cpp", "ssnativewindows.h", "slweatherdoc.h", "slposestudiodocs.h",
                "ssnewuikitstyle.cpp", "ssnewuiwindowwhere.h", "vkgfx/vk_ui_texture_host.h", "vkgfx/ssrmluibindlessvk.cpp",
                "skins/default/xui/en/floater_snapshot.xml", "skins/default/xui/en/floater_simple_snapshot.xml"):
        files[rel] = read(ctx, NV + rel)
        if files[rel] is None:
            result.fail("cannot read %s%s" % (NV, rel))
            return
    bad = []

    def need(rel, needle, why):
        if needle not in files[rel]:
            bad.append("%s%s: %s (%s)" % (NV, rel, why, needle))

    # ---- SEAM ----
    for needle in ("static std::function<bool(bool quitting)> sContentUpdate;", "static std::function<int(LLFloater*, U64 surface, F32 scale)> sContentRender;",
                   "static bool popOut(LLFloater* floater, bool restore);", "static LLSD placement(const std::string& key);",
                   "static void requestWork()"):
        need("llfloaterpopout.h", needle, "the content seam is gone")
    popout = files["llfloaterpopout.cpp"]
    update = body(popout, "void LLFloaterPopout::update()")
    if "sContentUpdate(false)" not in update or update.find("sContentUpdate(false)") < update.find("dock(w, !w.closing"):
        bad.append("llfloaterpopout.cpp: update() must run sContentUpdate after it docked closed / failed windows")
    quit = body(popout, "bool LLFloaterPopout::prepareForQuit()")
    if "(void)sContentUpdate(true);" not in quit or quit.find("sContentUpdate(true)") < quit.find("dock(**it, true)"):
        bad.append("llfloaterpopout.cpp: prepareForQuit() must bring the content of the windows it docked back (no update() may follow)")
    if "|| contentWork" not in update:
        bad.append("llfloaterpopout.cpp: update() must keep running while sContentUpdate has work")
    render = body(popout, "void LLFloaterPopout::render(U64 frameBeforeMain)")
    if "sContentRender(floater, w.renderHandle, scale)" not in render or "custom >= 0 ? custom > 0 : renderer.renderUIWindow" not in render:
        bad.append("llfloaterpopout.cpp: render() must give a content floater its own recorder draw before the LLView draw")
    if "if (custom < 0) advanced = true;" not in render:
        bad.append("llfloaterpopout.cpp: a recorder draw must not advance the LLView frame stream")
    key = body(popout, "static std::string placementKey(LLFloater* floater)")
    if 'getInstanceName().empty() && floater->getKey().isString()' not in key:
        bad.append("llfloaterpopout.cpp: an unnamed content floater must be saved under its string key (its window's name)")
    if "return detach(floater, restore);" not in body(popout, "bool LLFloaterPopout::popOut("):
        bad.append("llfloaterpopout.cpp: popOut() must be the classic detach")

    # ---- HOST ----
    host = files["ssrmluihost.cpp"]
    close = body(host, "    void close() noexcept")
    for a, b, why in (("auxRemoveContexts();", 'Rml::RemoveContext("vk-rml-main")', "the pop-out contexts go before the main one"),
                      ("Rml::Shutdown();", "auxDrop(true);", "the pop-out backends are dropped only after Rml::Shutdown")):
        if a not in close or b not in close or close.find(a) > close.find(b):
            bad.append("ssrmluihost.cpp: close(): %s" % why)
    if "auxDrop(false);" not in body(host, "    void poison(const char* reason) noexcept"):
        bad.append("ssrmluihost.cpp: poison() must forget the pop-out backends without an RmlUi call")
    aux_render = body(host, "    bool auxRender(")
    if "provider.renderUIWindow(" not in aux_render or "a.renderer->record(target)" not in aux_render:
        bad.append("ssrmluihost.cpp: auxRender must record through renderUIWindow's target recorder")
    for fn in ("    bool auxRender(", "    Rml::Context* auxContext("):
        if re.search(r"\bpoison\(", body(host, fn)):
            bad.append("ssrmluihost.cpp: %s must not poison (it runs inside a native window's UI scope): set auxPoison" % fn.strip())
    tick = body(host, "void ssRmlUiTick() noexcept")
    if "demo.auxPoison" not in tick or "demo.auxCollect(completed);" not in tick:
        bad.append("ssrmluihost.cpp: the tick must apply a deferred pop-out poison and retire pop-out backends")
    collect = body(host, "    void auxCollect(uint64_t completed) noexcept")
    if "Rml::ReleaseRenderManagers()" in host:
        bad.append("ssrmluihost.cpp: no Rml::ReleaseRenderManagers (it invalidates the main context's font faces; <slgraph> keeps meshes on them)")
    if "lastSerial() <= completed" not in collect:
        bad.append("ssrmluihost.cpp: a pop-out backend is destroyed only after its last GPU use")
    if "a.renderer->hide()" in body(host, "    void auxRelease(uint32_t slot) noexcept"):
        bad.append("ssrmluihost.cpp: auxRelease must not hide() a backend kept for reuse (its textures would end)")
    for needle in ("Rml::Context* ssRmlUiAuxContext(uint32_t slot) noexcept;", "bool ssRmlUiAuxRender(uint32_t slot, uint64_t surface, float density, bool changed) noexcept;",
                   "void ssRmlUiAuxRelease(uint32_t slot) noexcept;"):
        need("ssrmluihost.h", needle, "the pop-out context API")
    need("vkgfx/vk_ui_texture_host.h", "slAuxUITextureHost(", "a pop-out backend needs its own target allowance")
    need("vkgfx/ssrmluibindlessvk.cpp", "setUIAuxTargetBytes(", "a pop-out backend must not replace the main window's target allowance")

    # ---- ATLAS ----
    atlas = files["ssrmluiatlas.cpp"]
    if "mirrorRegion(ax, ay, pw, ph, px.data(), pw * 4);" not in body(atlas, "bool SSRmlUiAtlas::place("):
        bad.append("ssrmluiatlas.cpp: a packed region must reach every pop-out backend's copy of the atlas")
    if "atlasPixels(" not in body(atlas, "bool SSRmlUiAtlas::attachMirror("):
        bad.append("ssrmluiatlas.cpp: attachMirror must start from the main page's pixels")
    if "mMirrors.clear();" not in body(atlas, "void SSRmlUiAtlas::reset()"):
        bad.append("ssrmluiatlas.cpp: reset() must forget the mirrors")
    if "ssRmlUiAuxContext" in files["ssnativewindows.cpp"] and "attachMirror(*a.renderer)" not in body(host, "    Rml::Context* auxContext("):
        bad.append("ssrmluihost.cpp: a pop-out backend must get its copy of the skin atlas")

    # ---- WINDOWS ----
    nw = files["ssnativewindows.cpp"]
    for needle, why in (("class Carrier final : public LLFloater", "the carrier floater LLFloaterPopout moves"),
                        ("void draw() override {}", "the carrier draws nothing (its document draws itself)"),
                        ("if (!app_quitting) SSNativeWindows::close(mName);", "Ctrl+W / Close All in its window close the native window"),
                        ("LLFloaterPopout::popOut(c, e.restore)", "the window goes out through the classic detach"),
                        ("LLFloaterPopout::sContentUpdate = &contentUpdate;", "the update hook"),
                        ("LLFloaterPopout::sContentRender = &contentRender;", "the render hook"),
                        ("ssRmlUiAuxRender(e->slot, surface, scale, changed)", "the document is drawn in its own context"),
                        ("ssRmlUiAuxRelease(slot)", "back in the viewer, its context goes"),
                        ("c.canOwnWindow = canPopOut();", "the menu offers Own window where it works"),
                        ("LLFloaterPopout::placement(name)[\"popped\"]", "a window closed while out opens out again"),
                        ("new (std::nothrow) InputView(ip, &e)", "its OS window has an input view of its own")):
        if needle not in nw:
            bad.append("ssnativewindows.cpp: %s (%s)" % (why, needle))
    docs = body(nw, "void SSNativeWindows::documents(Rml::Context* context)")
    if "if (e.pop != Entry::Pop::None) continue;" not in docs:
        bad.append("ssnativewindows.cpp: documents() must leave a window that is out (or going) to its own context")
    if "!isOut(e)" not in body(nw, "bool anyShown()"):
        bad.append("ssnativewindows.cpp: the viewer's layer must not count a document drawn in its own window")
    update = body(nw, "bool contentUpdate(bool quitting)")
    if "back(e);" not in update or "!c->isNativePopout()" not in update:
        bad.append("ssnativewindows.cpp: a carrier docked by LLFloaterPopout must bring its window back")
    if "if (root != gState.mainRoot)" not in body(nw, "void saveRect(Entry& e)"):
        bad.append("ssnativewindows.cpp: saveRect must not save inside a pop-out window's UI scope (its root is that window's)")
    if "e.resetPlace = true;" not in body(nw, "void runWhere(Entry& e, sswhere::Choice choice)"):
        bad.append("ssnativewindows.cpp: Back to its first place while out is worked out on its return, in the viewer's scope")
    if "if (quitting) continue;" not in update:
        bad.append("ssnativewindows.cpp: contentUpdate(quitting) takes windows back and sends none out")
    back = body(nw, "void back(Entry& e)")
    if back.find("create(e)") < 0 or back.find("ssRmlUiAuxRelease(slot)") < back.find("create(e)"):
        bad.append("ssnativewindows.cpp: back(): the viewer's document is made before the old one goes (a new address)")
    for rel in ("slweatherdoc.h", "slposestudiodocs.h"):
        if re.search(r"#wwhere[^{]*\{\s*display:\s*none", files[rel]):
            bad.append("%s%s: hides #wwhere (the menu with Own window)" % (NV, rel))
    kit = files["ssnewuikitstyle.cpp"]
    if "body.window.popped { border-width: 0; border-radius: 0; }" not in kit or "body.window.popped .wgrip { display: none; }" not in kit:
        bad.append("ssnewuikitstyle.cpp: a popped window fills its OS window without border, rounding or grip")
    need("ssnewuiwindowwhere.h", '{ Choice::OwnWindow, "Own window", true, own, false, false }', "the Own window row")

    # ---- EXCLUDED ----
    for rel in ("skins/default/xui/en/floater_snapshot.xml", "skins/default/xui/en/floater_simple_snapshot.xml"):
        if 'can_pop_out="false"' not in files[rel]:
            bad.append("%s%s: Snapshot must stay docked (main capture geometry; doc/testplans/native-floater-windows.md)" % (NV, rel))

    for b in bad:
        result.fail(b)
