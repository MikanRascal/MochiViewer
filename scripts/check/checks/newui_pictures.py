"""Pictures waiting to reach the GPU stay bound every frame until they are ready (#703).

In-game the Chat panel's Contacts never showed a friend's picture. The Vulkan UI texture cache
moves an upload on only while the image is bound (prepare, record, publish) and retires prepared
work not bound in the last frame at its 1 Hz sweep (llrendervkbackend.cpp); Contacts asked for
its pictures once a second, so every upload was retired between two asks. Pictures asked four
times a second (the column, People) lost the race only some of the time.

Compiles scripts/check/test_newui_pictures.cpp with the host C++ compiler and runs it: a picture
asked for is visited at every frame (even when asked once a second), with the largest area asked;
one nobody asked for in 3 s is let go; forget() drops one that arrived; the list is bounded.

Source rules:
  ATLAS  ssrmluiatlas.cpp's viewerImageSource asks for a picture that is not on the GPU yet
         (sswaiting::Waiting) and forgets it once it is; syncViewerImages sweeps the waiting
         pictures every frame, adding their texture stats and binding them (bindViewerImage).
  RESOURCE every atlas bind asks for the pixels again when the UI had nothing to upload (#707: the
         CPU copy was dropped and its UI image evicted), as LLTexUnit::bind and LLUIImage do
         (takeVKUiNeedsCpu -> vkRequestCpuCopy): without it such a picture never arrived.
  ICONIDS the avatar icon ID cache (avatar_icons_cache.txt) is written at exit only after it was
         read at login: quitting from the login screen wrote it empty, so the next login asked
         for every picture's ID again (8 profile requests a second) and pictures arrived late.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-pictures"
STAGE = "source"
DESCRIPTION = "pictures waiting for the GPU are bound every frame until ready: waiting-list rules tested; atlas wired"
GUARDS = "Profile pictures that never arrive when a panel asks for them less often than every frame (the Contacts list), "\
         "that never come back once their copy was dropped, or that arrive late after a login-screen quit."

HEADER = "indra/newview/ssrmluiwaiting.h"
TEST = "scripts/check/test_newui_pictures.cpp"
ATLAS = "indra/newview/ssrmluiatlas.cpp"
ICONS = "indra/newview/llavatariconctrl.cpp"
ICONS_H = "indra/newview/llavatariconctrl.h"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _body(text, signature):
    start = text.find(signature)
    if start < 0:
        return ""
    end = text.find("\n}", start)
    return text[start:end] if end > 0 else ""


def source_rules(ctx):
    bad = []
    atlas = _read(ctx, ATLAS)
    if '#include "ssrmluiwaiting.h"' not in atlas:
        bad.append("ATLAS: %s must include ssrmluiwaiting.h" % ATLAS)
    source = _body(atlas, "std::string SSRmlUiAtlas::viewerImageSource(")
    if ".ask(" not in source:
        bad.append("ATLAS: viewerImageSource must ask for a picture that is not on the GPU yet")
    if ".forget(" not in source:
        bad.append("ATLAS: viewerImageSource must forget a waiting picture once it is on the GPU")
    sync = _body(atlas, "bool SSRmlUiAtlas::syncViewerImages(")
    sweep = sync.find(".sweep(")
    if sweep < 0:
        bad.append("ATLAS: syncViewerImages must sweep the waiting pictures every frame")
    else:
        visit = sync[sweep:sweep + 600]
        if "addTextureStats(" not in visit or "bindViewerImage(" not in visit:
            bad.append("ATLAS: syncViewerImages must add each waiting picture's texture stats and bind it (bindViewerImage)")
    # Every bind goes through the one helper that re-sources a dropped copy.
    bind = _body(atlas, "bool bindViewerImage(")
    if "slUIExternalImage(" not in bind or "takeVKUiNeedsCpu()" not in bind or "vkRequestCpuCopy(" not in bind:
        bad.append("RESOURCE: %s needs bindViewerImage(): slUIExternalImage, then takeVKUiNeedsCpu() -> vkRequestCpuCopy()" % ATLAS)
    if atlas.count("slUIExternalImage(") != 1:
        bad.append("RESOURCE: %s must bind viewer images only through bindViewerImage() (found %d slUIExternalImage calls)"
                   % (ATLAS, atlas.count("slUIExternalImage(")))
    icons = _read(ctx, ICONS)
    save = _body(icons, "void LLAvatarIconIDCache::save")
    load = _body(icons, "void LLAvatarIconIDCache::load")
    if "mLoaded" not in _read(ctx, ICONS_H) or "mLoaded = true" not in load or "if (!mLoaded)" not in save:
        bad.append("ICONIDS: LLAvatarIconIDCache::save must not write before load ran (mLoaded): a login-screen quit emptied the file")
    return bad


def run(ctx, result):
    for rel in (HEADER, TEST):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the waiting picture tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_pictures")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("waiting picture tests pass; " if tested else "") + \
            "the atlas binds waiting pictures every frame until they reach the GPU"
