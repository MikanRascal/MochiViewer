"""Source guards: the upload alpha rules (indra/newview/sluploadalpha.h) stay wired end to end.

  ONE-CLASSIFIER  LLTextureData's two alpha analyses (analyzeAlpha and the worker's
                  vk_alpha_is_mask) call the shared LLImageAlpha::analyze; no second copy of the
                  histogram math lives in lltexturedata.cpp.
  STRIP-OPAQUE    Rule 1: convertToUploadFile removes a fully opaque alpha channel before it
                  scales; so do the direct encoders (snapshot to inventory, the bulk texture
                  path before its scale, region map upload, auction snapshot).
  PREVIEW         The image preview classifies the full-resolution source before it scales,
                  encodes stripAlphaOnUpload()'s choice, and its XUI has the alpha combo
                  (opaque / mask / blend), the class text, the Blend hint and every class string.
  MATERIAL        The material editor classifies the imported base color, applies
                  importGltfAlphaMode with a note, re-encodes the base color from the mode
                  before uploading (syncBaseColorAlphaEncode), and shows the Blend hint; the
                  bulk material upload uses the same importGltfAlphaMode.
  FACE-DEFAULT    Both texture panels (LLPanelFace, FSPanelFace) give faces without a material
                  the classified default on a texture pick, and the drag-and-drop texture drop
                  does too; the apply step re-checks the face has no material.
  HINT            Both texture panels show alpha_blend_hint while Blend is picked; the hint
                  text exists in panel_tools_texture.xml and panel_fs_tools_texture.xml.
"""
import re

NAME = "upload-alpha-rules"
STAGE = "source"
DESCRIPTION = "upload alpha rules: opaque alpha stripped, classified defaults, Blend hint (sluploadalpha.h)"
GUARDS = ("Fully opaque alpha uploaded again; uploads classified after scaling; a material's Blend kept for an "
          "opaque base color; the texture panels falling back to has-alpha -> Blend; the Blend hint lost.")

XUI = "indra/newview/skins/default/xui/en/"


def _read(ctx, rel):
    return open(ctx.path(rel), encoding="utf-8").read()


def _strip_comments(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def _function(text, signature):
    """The body of the function whose definition starts with `signature` (brace matched)."""
    i = text.find(signature)
    if i < 0:
        return ""
    j = text.find("{", i)
    depth = 0
    for k in range(j, len(text)):
        if text[k] == "{":
            depth += 1
        elif text[k] == "}":
            depth -= 1
            if depth == 0:
                return text[j:k + 1]
    return ""


def _before(body, first, second):
    a, b = body.find(first), body.find(second)
    return a >= 0 and b >= 0 and a < b


def run(ctx, result):
    bad = []

    # ONE-CLASSIFIER
    texdata = _strip_comments(_read(ctx, "indra/llrender/lltexturedata.cpp"))
    if "LLImageAlpha::analyze(" not in _function(texdata, "static bool vk_alpha_is_mask("):
        bad.append("ONE-CLASSIFIER: vk_alpha_is_mask does not call LLImageAlpha::analyze")
    if "LLImageAlpha::analyze(" not in _function(texdata, "void LLTextureData::analyzeAlpha("):
        bad.append("ONE-CLASSIFIER: LLTextureData::analyzeAlpha does not call LLImageAlpha::analyze")
    if "midrangetotal" in texdata:
        bad.append("ONE-CLASSIFIER: lltexturedata.cpp carries its own copy of the histogram math")
    header = _read(ctx, "indra/llimage/llimagealphaclass.h")
    for name in ("kNearOpaqueSoftPermille", "kNearOpaqueFloor", "kDefaultMaskMaxGradientPct", "AC_OPAQUE_NEAR"):
        if name not in header:
            bad.append("ONE-CLASSIFIER: llimagealphaclass.h lost %s" % name)

    # STRIP-OPAQUE
    tl = _strip_comments(_read(ctx, "indra/newview/llviewertexturelist.cpp"))
    conv = _function(tl, "LLPointer<LLImageJ2C> LLViewerTextureList::convertToUploadFile(")
    if not _before(conv, "optimizeAwayAlpha()", "biasedScaleToPowerOfTwo"):
        bad.append("STRIP-OPAQUE: convertToUploadFile must remove a fully opaque alpha channel before scaling")
    snap = _function(_strip_comments(_read(ctx, "indra/newview/llsnapshotlivepreview.cpp")),
                     "bool LLSnapshotLivePreview::uploadSnapshotTexture(")
    if not _before(snap, "optimizeAwayAlpha()", "->encode("):
        bad.append("STRIP-OPAQUE: snapshot to inventory encodes without removing a fully opaque alpha channel")
    bulk_tex = _strip_comments(_read(ctx, "indra/newview/llviewerassetupload.cpp"))
    if not _before(bulk_tex, "raw->optimizeAwayAlpha()", "bulkImageSize(raw->getWidth()"):
        bad.append("STRIP-OPAQUE: the bulk texture path must remove a fully opaque alpha channel before its scale")
    rmc = _strip_comments(_read(ctx, "indra/newview/llregionmapcapture.cpp"))
    if "raw->optimizeAwayAlpha();" not in rmc:
        bad.append("STRIP-OPAQUE: the region map upload does not remove a fully opaque alpha channel")
    mesh = _strip_comments(_read(ctx, "indra/newview/llmeshrepository.cpp"))
    if "convertToUploadFile(texture->getSavedRawImage())" in mesh:
        bad.append("STRIP-OPAQUE: the mesh upload must pass convertToUploadFile a copy, not the texture's saved image")
    auction = _strip_comments(_read(ctx, "indra/newview/llfloaterauction.cpp"))
    if not _before(auction, "raw->optimizeAwayAlpha()", "j2c->encode(raw"):
        bad.append("STRIP-OPAQUE: the auction snapshot encodes without removing a fully opaque alpha channel")

    # PREVIEW
    prev = _strip_comments(_read(ctx, "indra/newview/llfloaterimagepreview.cpp"))
    load = _function(prev, "bool LLFloaterImagePreview::loadImage(")
    if not _before(load, "classifyAlpha(", "raw_image->scale(") or not _before(load, "classifyAlpha(", "biasedScaleToPowerOfTwo"):
        bad.append("PREVIEW: loadImage must classify the full-resolution source before scaling it")
    ok = _function(prev, "void LLFloaterImagePreview::onBtnOK(")
    if not _before(ok, "stripAlphaOnUpload()", "formatted->encode(upload_raw"):
        bad.append("PREVIEW: onBtnOK must encode the user's alpha choice (stripAlphaOnUpload -> upload_raw)")
    pxml = _read(ctx, XUI + "floater_image_preview.xml")
    for name in ("alpha_mode_combo", "alpha_class_text", "alpha_blend_hint", 'value="opaque"', 'value="mask"',
                 'value="blend"'):
        if name not in pxml:
            bad.append("PREVIEW: floater_image_preview.xml lost %s" % name)
    for s in re.findall(r'getString\("([a-z_]+)"\)', _function(prev, "void LLFloaterImagePreview::refreshAlphaControls(")):
        if '<string name="%s">' % s not in pxml:
            bad.append("PREVIEW: string %s is not in floater_image_preview.xml" % s)

    # MATERIAL
    med = _strip_comments(_read(ctx, "indra/newview/llmaterialeditor.cpp"))
    lm = _function(med, "void LLMaterialEditor::loadMaterial(")
    if "classifyAlpha(" not in lm or "applyImportAlphaRules(" not in lm:
        bad.append("MATERIAL: loadMaterial must classify the base color and apply importGltfAlphaMode")
    if not _before(lm, "classifyAlpha(", "pack_textures("):
        bad.append("MATERIAL: the base color must be classified before it is encoded (scaled)")
    if "importGltfAlphaMode(" not in _function(med, "void LLMaterialEditor::applyImportAlphaRules("):
        bad.append("MATERIAL: applyImportAlphaRules does not use SLUploadAlpha::importGltfAlphaMode")
    if "syncBaseColorAlphaEncode();" not in _function(med, "S32 LLMaterialEditor::saveTextures("):
        bad.append("MATERIAL: saveTextures must re-encode the base color from the alpha mode before uploading")
    if "removeAlphaChannel()" not in _function(med, "void LLMaterialEditor::syncBaseColorAlphaEncode("):
        bad.append("MATERIAL: syncBaseColorAlphaEncode must remove the alpha channel for OPAQUE")
    mxml = _read(ctx, XUI + "floater_material_editor.xml")
    for s in set(re.findall(r'getString\("(alpha_[a-z_]+)"', _function(med, "void LLMaterialEditor::applyImportAlphaRules("))):
        if '<string name="%s">' % s not in mxml:
            bad.append("MATERIAL: string %s is not in floater_material_editor.xml" % s)
    gxml = _read(ctx, XUI + "panel_gltf_material.xml")
    for name in ('name="alpha_blend_hint"', 'name="alpha_import_note"'):
        if name not in gxml:
            bad.append("MATERIAL: panel_gltf_material.xml lost %s" % name)
    bulk = _strip_comments(_read(ctx, "indra/newview/llbulkupload.cpp"))
    if "SLUploadAlpha::importGltfAlphaMode(" not in bulk or "m.mAlphaMode = alpha_mode;" not in bulk:
        bad.append("MATERIAL: the bulk material upload must default its alpha mode with importGltfAlphaMode")

    # FACE-DEFAULT
    for rel, cls in (("indra/newview/llpanelface.cpp", "LLPanelFace"), ("indra/newview/fspanelface.cpp", "FSPanelFace")):
        src = _strip_comments(_read(ctx, rel))
        sel = _function(src, "void %s::onSelectTexture(" % cls)
        if not _before(sel, "selectedFacesWithoutMaterial()", "sendTexture();"):
            bad.append("FACE-DEFAULT: %s::onSelectTexture must collect faces without a material before sendTexture" % cls)
        if "applyFaceDefaultsForCurrentTextures(" not in sel:
            bad.append("FACE-DEFAULT: %s::onSelectTexture does not apply the classified default" % cls)
        if "mAlphaBlendHint" not in _function(src, "void %s::updateAlphaControls(" % cls):
            bad.append("HINT: %s::updateAlphaControls does not show the Blend hint" % cls)
    dnd = _function(_strip_comments(_read(ctx, "indra/newview/lltooldraganddrop.cpp")), "void LLToolDragAndDrop::dropTexture(")
    if "SLUploadAlpha::applyFaceDefaults(" not in dnd:
        bad.append("FACE-DEFAULT: a dropped texture does not get the classified default")
    sla = _strip_comments(_read(ctx, "indra/newview/sluploadalpha.cpp"))
    apply = _function(sla, "void apply_class(")
    for needle in ("getMaterialParams().notNull()", "getRenderMaterialID(", "te->getID() != pending.texture_id",
                   "stats.llMask"):
        if needle not in apply:
            bad.append("FACE-DEFAULT: the apply step must re-check %s (never override a set mode)" % needle)

    # HINT
    for rel in ("panel_tools_texture.xml", "panel_fs_tools_texture.xml"):
        if 'name="alpha_blend_hint"' not in _read(ctx, XUI + rel):
            bad.append("HINT: %s has no alpha_blend_hint" % rel)

    cmake = _read(ctx, "indra/newview/CMakeLists.txt")
    if "sluploadalpha.cpp" not in cmake:
        bad.append("BUILD: sluploadalpha.cpp is not in indra/newview/CMakeLists.txt")

    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("one classifier; opaque alpha stripped on every encode; preview + material editor + bulk "
                          "defaults; panels + drag-and-drop classified face default; Blend hint in 4 places")
