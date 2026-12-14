/**
 * @file sluploadalpha.h
 * @brief Upload alpha rules: the newview side of the shared alpha classifier
 *        (indra/llimage/llimagealphaclass.h) -- the live mask threshold, and the alpha mode a
 *        face gets when the build tools apply a texture to it.
 *
 * Rules (owner, 2026-11):
 *  1. A fully opaque alpha channel (all 255) is never uploaded (LLViewerTextureList::
 *     convertToUploadFile and every direct encoder strip it).
 *  2. Alpha the classifier calls a mask defaults to Mask; the user can pick Blend.
 *  3. Near-opaque alpha defaults to opaque and is stripped where the user sees the choice
 *     (image preview, material editor); picking Blend (or Mask) keeps it.
 *  4. Picking Blend shows a hint: blending costs performance; use it only when needed.
 *
 * A texture asset carries no alpha mode, so the upload's choice is not remembered: when a
 * texture is applied to a face that has no material, the face's default comes from the
 * classifier run on the texture's decoded pixels (applyFaceDefaults).
 */

#ifndef SL_SLUPLOADALPHA_H
#define SL_SLUPLOADALPHA_H

#include "lluuid.h"
#include "llimagealphaclass.h"

#include <string>
#include <utility>
#include <vector>

namespace SLUploadAlpha
{
    // The mask / blend gradient threshold, in percent: the renderer's auto-mask demotion
    // setting (RenderCleanAutoMaskMaxGradient, a 0..1 fraction), so an upload's default and
    // what the renderer would do with the same texture agree.
    U32 maskMaxGradientPct();

    // The cutoff a classified Mask default gets (0..255): half coverage, as glTF's default
    // alphaCutoff 0.5 and the classifier's hole floor (LLImageAlpha::kNearOpaqueFloor).
    constexpr U8 kMaskCutoff = 128;

    // The legacy (Blinn-Phong) diffuse alpha mode for a class: None for the opaque classes,
    // Mask for a mask, Blend for a blend (LLMaterial::DIFFUSE_ALPHA_MODE_*).
    U8 legacyAlphaModeFor(LLImageAlpha::EClass c);

    // glTF material import (material editor, bulk material upload): the alpha mode the
    // material starts with, from the file's mode, the base color factor's alpha and the base
    // color texture's class. A file BLEND whose base color is effectively opaque (or has no
    // alpha channel left: a fully opaque one is removed on import) becomes OPAQUE, a cut-out
    // becomes MASK (only when the factor's alpha is 1: a translucent factor
    // is real blending). Everything else keeps the file's mode. The base color keeps its alpha
    // channel exactly when the mode is not OPAQUE (keepsAlpha).
    std::string importGltfAlphaMode(const std::string& file_mode, F32 base_color_factor_alpha,
                                    LLImageAlpha::EClass base_color_class);
    inline bool keepsAlpha(const std::string& gltf_alpha_mode)
    {
        return gltf_alpha_mode == "MASK" || gltf_alpha_mode == "BLEND";
    }

    typedef std::pair<LLUUID, S32> face_t;   // object id, TE index
    typedef std::vector<face_t> face_list_t;

    // Faces of the current selection with no legacy material and no PBR material: the faces a
    // texture pick may give a classified default (faces with a material keep their mode).
    face_list_t selectedFacesWithoutMaterial();

    // A texture was just applied to these faces (which had no material). The texture is
    // decoded (full resolution) and classified; each face that still shows this texture, still
    // has no material and no transparency then gets the classified default: an opaque class
    // -> a material with alpha mode None, a mask -> Mask (default cutoff), a blend -> nothing
    // (no material already blends an RGBA texture). Runs once per call; bounded (the request
    // ends with the texture's final decode or its failure).
    void applyFaceDefaults(const LLUUID& texture_id, const face_list_t& faces);

    // applyFaceDefaults for every distinct diffuse texture now on these faces.
    void applyFaceDefaultsForCurrentTextures(const face_list_t& faces);
}

#endif // SL_SLUPLOADALPHA_H
