"""The compact glow format is a hard device requirement (no RGBA16F fallback, no 'world not drawn' branch)."""
import re

NAME = "glow-format-required"
STAGE = "source"
DESCRIPTION = "shaderStorageImageExtendedFormats + B10G11R11_UFLOAT (attachment, blend, sampled, storage) are required at device selection"
GUARDS = ("a GPU that cannot store / blend B10G11R11 reaching the renderer and drawing nothing; the glow target "
          "silently falling back to RGBA16F after its shaders became r11f_g11f_b10f only")


def run(ctx, result):
    req = open(ctx.path("indra/newview/vkgfx/vk_requirements.cpp")).read()
    if not re.search(r'need\(f2\.features\.shaderStorageImageExtendedFormats, "shaderStorageImageExtendedFormats"\)', req):
        result.fail("vk_requirements.cpp must require shaderStorageImageExtendedFormats")
    m = re.search(r"VK_FORMAT_B10G11R11_UFLOAT_PACK32.*?g\.missing\.push_back", req, re.S)
    if not m:
        result.fail("vk_requirements.cpp must require the B10G11R11_UFLOAT format features")
    else:
        for flag in ("COLOR_ATTACHMENT_BIT", "COLOR_ATTACHMENT_BLEND_BIT", "SAMPLED_IMAGE_BIT",
                     "SAMPLED_IMAGE_FILTER_LINEAR_BIT", "STORAGE_IMAGE_BIT"):
            if "VK_FORMAT_FEATURE_" + flag not in m.group(0):
                result.fail("vk_requirements.cpp: the B10G11R11 requirement lacks " + flag)
    dev = open(ctx.path("indra/newview/vkgfx/vk_device.cpp")).read()
    if "f2.features.shaderStorageImageExtendedFormats = VK_TRUE;" not in dev:
        result.fail("vk_device.cpp must enable shaderStorageImageExtendedFormats unconditionally")
    cpp = open(ctx.path("indra/newview/vkgfx/llcleanrenderervk.cpp")).read()
    hdr = open(ctx.path("indra/newview/vkgfx/llcleanrenderervk.h")).read()
    if "mGlowFormatOk" in cpp or "mGlowFormatOk" in hdr:
        result.fail("the glow-format 'world not drawn' gate (mGlowFormatOk) is back: it is a device requirement now")
    if re.search(r"mGlowFormat\s*=\s*VK_FORMAT_R16G16B16A16_SFLOAT", cpp):
        result.fail("llcleanrenderervk.cpp assigns an RGBA16F glow format: there is no fallback")
    if "mGlowFormat = VK_FORMAT_B10G11R11_UFLOAT_PACK32;" not in cpp:
        result.fail("llcleanrenderervk.cpp must set mGlowFormat to B10G11R11_UFLOAT")
    result.summary = "device requirements + no fallback"
