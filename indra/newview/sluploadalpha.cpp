/**
 * @file sluploadalpha.cpp
 * @brief Upload alpha rules: live mask threshold and the build tools' classified face default.
 */

#include "llviewerprecompiledheaders.h"

#include "sluploadalpha.h"

#include "llfloatertools.h"
#include "llimage.h"
#include "llmaterial.h"
#include "llmaterialmgr.h"
#include "llselectmgr.h"
#include "lltextureentry.h"
#include "llviewercontrol.h"
#include "llviewerobject.h"
#include "llviewerobjectlist.h"
#include "llviewertexture.h"

#include <map>
#include <memory>

namespace
{
    struct PendingFaces
    {
        LLUUID texture_id;
        SLUploadAlpha::face_list_t faces;
    };

    // Give the waiting faces the classified default (main thread, from the loaded callback).
    void apply_class(const PendingFaces& pending, LLImageAlpha::EClass cls, const LLImageAlpha::Stats& stats)
    {
        if (cls == LLImageAlpha::EClass::AC_NO_ALPHA || cls == LLImageAlpha::EClass::AC_UNKNOWN)
        {
            return;   // no alpha channel: the no-material default is already opaque
        }
        const U8 mode = SLUploadAlpha::legacyAlphaModeFor(cls);
        if (mode == LLMaterial::DIFFUSE_ALPHA_MODE_BLEND)
        {
            return;   // the no-material default already blends an RGBA texture
        }
        S32 changed = 0;
        S32 rigged_kept = 0;
        for (const SLUploadAlpha::face_t& f : pending.faces)
        {
            LLViewerObject* obj = gObjectList.findObject(f.first);
            if (!obj || obj->isDead() || !obj->permModify() || f.second < 0 || f.second >= obj->getNumTEs())
            {
                continue;
            }
            const LLTextureEntry* te = obj->getTE(f.second);
            // Only a face that still shows this texture and still has no material of any kind:
            // a mode the user set meanwhile, or another texture, is never overridden.
            if (!te || te->getID() != pending.texture_id || te->getMaterialParams().notNull()
                || obj->getRenderMaterialID(f.second).notNull())
            {
                continue;
            }
            // Transparency > 0 forces Blend (as the build panel enforces).
            if (te->getColor().mV[VALPHA] < 0.999f)
            {
                continue;
            }
            // Worn / animated / rigged content: only a strictly binary alpha becomes a mask (the
            // renderer never gradient-demotes rigged faces, #561: a hard cut-out of soft hair
            // edges would show in every viewer).
            if (mode == LLMaterial::DIFFUSE_ALPHA_MODE_MASK && !stats.llMask
                && (obj->isAttachment() || obj->isAnimatedObject() || obj->isRiggedMesh()))
            {
                ++rigged_kept;
                continue;
            }
            LLMaterialPtr mat = new LLMaterial();
            mat->setDiffuseAlphaMode(mode);
            if (mode == LLMaterial::DIFFUSE_ALPHA_MODE_MASK)
            {
                // The usual cutoff: half coverage (glTF's default 0.5; the classifier's hole
                // floor). LLMaterial's own default (0) would keep every texel but alpha 0.
                mat->setAlphaMaskCutoff(SLUploadAlpha::kMaskCutoff);
            }
            LLMaterialMgr::getInstance()->put(obj->getID(), (U8)f.second, *mat);
            obj->setTEMaterialParams(f.second, mat);
            ++changed;
        }
        LL_INFOS("UploadAlpha") << "texture " << pending.texture_id << " classified " << LLImageAlpha::className(cls)
                                << ": " << changed << " of " << pending.faces.size() << " face(s) set to alpha mode "
                                << (mode == LLMaterial::DIFFUSE_ALPHA_MODE_MASK ? "Mask" : "None")
                                << (rigged_kept ? llformat(" (%d worn/rigged face(s) kept: soft-edged mask)", rigged_kept) : std::string())
                                << LL_ENDL;
        if (changed && gFloaterTools)
        {
            gFloaterTools->dirty();
        }
    }

    // The texture's loaded callback: runs as the resolution improves; the final call (the full
    // resolution) or a failure ends it.
    void on_texture_loaded(bool success, LLViewerFetchedTexture* src_vi, LLImageRaw* src, LLImageRaw* aux_src,
                           S32 discard_level, bool final, void* userdata)
    {
        if (success && !final)
        {
            return;
        }
        std::unique_ptr<PendingFaces> pending(static_cast<PendingFaces*>(userdata));
        if (!success || !src || src->isBufferInvalid())
        {
            LL_INFOS("UploadAlpha") << "texture " << pending->texture_id
                                    << " did not decode: faces keep the default alpha mode" << LL_ENDL;
            return;
        }
        LLImageAlpha::Stats stats;
        const LLImageAlpha::EClass cls = src->classifyAlpha(SLUploadAlpha::maskMaxGradientPct(), &stats);
        apply_class(*pending, cls, stats);
    }
}

U32 SLUploadAlpha::maskMaxGradientPct()
{
    static LLCachedControl<F32> s_max_grad(gSavedSettings, "RenderCleanAutoMaskMaxGradient", 0.15f);
    return (U32)llclamp((F32)s_max_grad * 100.f, 0.f, 100.f);
}

U8 SLUploadAlpha::legacyAlphaModeFor(LLImageAlpha::EClass c)
{
    if (LLImageAlpha::isOpaqueClass(c))
    {
        return LLMaterial::DIFFUSE_ALPHA_MODE_NONE;
    }
    return c == LLImageAlpha::EClass::AC_MASK ? LLMaterial::DIFFUSE_ALPHA_MODE_MASK : LLMaterial::DIFFUSE_ALPHA_MODE_BLEND;
}

std::string SLUploadAlpha::importGltfAlphaMode(const std::string& file_mode, F32 base_color_factor_alpha,
                                               LLImageAlpha::EClass base_color_class)
{
    if (file_mode == "BLEND" && base_color_factor_alpha >= 0.999f)
    {
        // Opaque classes, and a base color whose fully opaque alpha was already removed (or
        // that never had one): nothing can blend. (No base color texture at all: AC_UNKNOWN,
        // left as the file says.)
        if (LLImageAlpha::isOpaqueClass(base_color_class))
        {
            return "OPAQUE";
        }
        if (base_color_class == LLImageAlpha::EClass::AC_MASK)
        {
            return "MASK";
        }
    }
    // Rule 1 for materials: a MASK whose base color has no alpha left (a fully opaque channel
    // is removed on import) cannot cut anything out: opaque.
    if (file_mode == "MASK" && base_color_factor_alpha >= 0.999f
        && (base_color_class == LLImageAlpha::EClass::AC_NO_ALPHA || base_color_class == LLImageAlpha::EClass::AC_OPAQUE_EXACT))
    {
        return "OPAQUE";
    }
    if (file_mode == "BLEND" || file_mode == "MASK")
    {
        return file_mode;
    }
    return "OPAQUE";   // glTF's default (an empty or unknown mode is OPAQUE)
}

SLUploadAlpha::face_list_t SLUploadAlpha::selectedFacesWithoutMaterial()
{
    struct Collect : public LLSelectedTEFunctor
    {
        face_list_t faces;
        bool apply(LLViewerObject* obj, S32 te_index) override
        {
            const LLTextureEntry* te = obj ? obj->getTE(te_index) : nullptr;
            if (te && obj->permModify() && te->getMaterialParams().isNull() && obj->getRenderMaterialID(te_index).isNull())
            {
                faces.emplace_back(obj->getID(), te_index);
            }
            return true;
        }
    } collect;
    LLSelectMgr::getInstance()->getSelection()->applyToTEs(&collect);
    return collect.faces;
}

void SLUploadAlpha::applyFaceDefaults(const LLUUID& texture_id, const face_list_t& faces)
{
    if (texture_id.isNull() || faces.empty())
    {
        return;
    }
    LLViewerFetchedTexture* tex = LLViewerTextureManager::getFetchedTexture(texture_id);
    if (!tex)
    {
        return;
    }
    // Known to have no alpha channel: nothing to classify (the default is already opaque).
    if (tex->getComponents() == 3)
    {
        return;
    }
    PendingFaces* pending = new PendingFaces{ texture_id, faces };
    tex->forceToSaveRawImage(0);   // the full resolution, re-fetched if the raw image was dropped
    tex->setLoadedCallback(on_texture_loaded, 0, true, false, pending, nullptr);
}

void SLUploadAlpha::applyFaceDefaultsForCurrentTextures(const face_list_t& faces)
{
    std::map<LLUUID, face_list_t> by_texture;
    for (const face_t& f : faces)
    {
        LLViewerObject* obj = gObjectList.findObject(f.first);
        const LLTextureEntry* te = obj ? obj->getTE(f.second) : nullptr;
        if (te && te->getID().notNull())
        {
            by_texture[te->getID()].push_back(f);
        }
    }
    for (const auto& entry : by_texture)
    {
        applyFaceDefaults(entry.first, entry.second);
    }
}
