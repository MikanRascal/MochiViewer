"""Regression guard: nothing the viewer registers with RmlUi outlives an RmlUi session.

A GPU-loss recovery (#1547) shuts the UI layer down (ssrmluihost.cpp Demo::shutdown -> close ->
Rml::Shutdown) and starts it again on the new device (Rml::Initialise). A DecoratorInstancer built
once per process (a function-local static) kept PropertyDefinitions holding raw pointers to the
first session's property parsers, which Rml::Shutdown deletes: the new interface's first document
("decorator: llimage(...)" in the bar) crashed in PropertyDefinition::ParseValue two seconds after a
successful recovery (mega-1106 d0c2c519d9, 2026-11-22). Rules:

  SESSION  instancers are registered only through ssrmlui::registerSessionDecorator (ssrmluisession.h):
           built after the Rml::Initialise it registers into, owned by an RmlUi plugin that frees them in
           that session's Rml::Shutdown. No Rml::Factory::Register*Instancer call elsewhere, and no static
           (function-local or namespace) instancer object or pointer, in indra/newview or indra/rmluilab.
  OWNER    the plugin's OnShutdown clears the current-session pointer and deletes itself; registration
           registers the plugin and keeps a same-session instancer (stylesheets point at it).
  HOST     create() registers the atlas decorators after Rml::Initialise; close() resets the atlas (its
           viewer images hold Vulkan handles of the device) before Rml::Shutdown; shutdown() (the device
           teardown hook) drops the atlas's Vulkan handles even when RmlUi is poisoned (forgetDevice).
A line that genuinely needs an exception can carry the comment  // rmlui-session-ok  with the reason.
The behaviour (three sessions, decorators parsed in each) is newui_session_checks
(ninja -C build-linux-x86_64 newui_session_checks && build-linux-x86_64/newview/newui_session_checks).
"""
import os
import re

NAME = "rmlui-session"
STAGE = "source"
DESCRIPTION = "RmlUi decorator instancers live for one RmlUi session (Initialise..Shutdown), never the process"
GUARDS = ("a process-lifetime RmlUi instancer parsing the next session's styles through freed property parsers "
          "(the crash after a GPU-loss recovery), or the UI layer keeping a retired device's Vulkan handles")

SESSION_H = "indra/newview/ssrmluisession.h"
HOST = "indra/newview/ssrmluihost.cpp"
ATLAS = "indra/newview/ssrmluiatlas.cpp"
SCAN = ("indra/newview", "indra/rmluilab")
SKIP_DIRS = ("third_party", "app_settings", "skins", "character", "fonts", "icons")
DIRECT = re.compile(r"\bRml::Factory::Register\w*Instancer\s*\(")
STATIC_INSTANCER = re.compile(r"\bstatic\s+(?:const\s+)?(?:[\w:]+::)?\w*Instancer\b\s*[\*&]?\s*\w")
OPT_OUT = "rmlui-session-ok"


def read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


def body(src, signature):
    """The brace-balanced body of the first definition containing `signature`, or None."""
    i = src.find(signature)
    if i < 0:
        return None
    j = src.find("{", i)
    depth = 0
    for k in range(j, len(src)):
        depth += {"{": 1, "}": -1}.get(src[k], 0)
        if depth == 0:
            return src[j:k + 1]
    return None


def before(text, first, second):
    a, b = text.find(first), text.find(second)
    return a >= 0 and b >= 0 and a < b


def run(ctx, result):
    scanned = 0
    session_h = os.path.normpath(ctx.path(SESSION_H))
    for top in SCAN:
        for base, dirs, files in os.walk(ctx.path(top)):
            dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
            for f in files:
                if not f.endswith((".cpp", ".h", ".inl")):
                    continue
                path = os.path.join(base, f)
                if os.path.normpath(path) == session_h:
                    continue
                scanned += 1
                with open(path, encoding="utf-8", errors="replace") as fh:
                    lines = fh.read().splitlines()
                for n, line in enumerate(lines, 1):
                    code = line.split("//", 1)[0]
                    if OPT_OUT in line:
                        continue
                    if DIRECT.search(code):
                        result.fail("%s:%d registers an RmlUi instancer directly; use ssrmlui::registerSessionDecorator "
                                    "(ssrmluisession.h): it must not outlive Rml::Shutdown" % (ctx.relative(path), n))
                    if STATIC_INSTANCER.search(code):
                        result.fail("%s:%d a static RmlUi instancer lives for the process; Rml::Shutdown frees the "
                                    "parsers it holds (register it per session: ssrmluisession.h)" % (ctx.relative(path), n))

    if not os.path.exists(ctx.path(SESSION_H)):
        result.fail("%s is missing" % SESSION_H)
        return
    sess = read(ctx, SESSION_H)
    shut = body(sess, "void OnShutdown() override") or ""
    if "current() = nullptr" not in shut or "delete this" not in shut:
        result.fail("OWNER: SessionDecorators::OnShutdown must clear current() and delete the session's instancers")
    reg = body(sess, "bool registerSessionDecorator(") or ""
    if "Rml::RegisterPlugin(" not in reg or "session->find(name)" not in reg or \
            not before(reg, "session->find(name)", "Rml::Factory::RegisterDecoratorInstancer("):
        result.fail("OWNER: registerSessionDecorator must register its plugin and keep a same-session instancer")
    if "EVT_BASIC" not in sess:
        result.fail("OWNER: the session plugin must ask for the basic events (OnShutdown)")

    host = read(ctx, HOST)
    create = body(host, "bool create(VkDeviceContext& device") or ""
    if not before(create, "Rml::Initialise()", "registerDecorator()"):
        result.fail("HOST: create() must register the atlas decorators after Rml::Initialise")
    close = body(host, "void close() noexcept") or ""
    if not before(close, "SSRmlUiAtlas::instance().reset()", "Rml::Shutdown()"):
        result.fail("HOST: close() must reset the atlas (viewer images: Vulkan handles) before Rml::Shutdown")
    shutdown = body(host, "void shutdown(uint64_t completed) noexcept") or ""
    if not before(shutdown, "close()", "SSRmlUiAtlas::instance().forgetDevice()"):
        result.fail("HOST: shutdown() (device teardown) must drop the atlas's Vulkan handles (forgetDevice) after close()")
    atlas = read(ctx, ATLAS)
    forget = body(atlas, "void SSRmlUiAtlas::forgetDevice()") or ""
    if "mViewerImages.reset()" not in forget or "Rml::" in forget:
        result.fail("HOST: SSRmlUiAtlas::forgetDevice must drop the viewer images without any RmlUi call")
    result.summary = "%d files scanned; session-owned instancers, host order" % scanned
