/**
 * @file llimagej2cpnj2k.cpp
 * @brief JPEG 2000 encode/decode implementation backed by pnj2k (ParanoidJ2K).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#include "linden_common.h"
#include "llimagej2cpnj2k.h"

#include "pnj2k.h"

#include <algorithm>
#include <cstring>
#include <mutex>

namespace
{

void verifyAbiOnce()
{
    static std::once_flag sOnce;
    std::call_once(sOnce, []() {
        const uint32_t lib_abi = pnj2k_abi_version();
        if (lib_abi != PNJ2K_ABI_VERSION)
        {
            LL_ERRS("Texture") << "pnj2k ABI mismatch: header=" << PNJ2K_ABI_VERSION
                               << " library=" << lib_abi << LL_ENDL;
        }
    });
}

// Per-thread decoder/encoder handles reuse pnj2k's internal scratch buffers across calls
// without locking (each handle is used exclusively on its owning worker thread).
struct ThreadDecoder
{
    pnj2k_decoder* dec = nullptr;

    ThreadDecoder()
    {
        verifyAbiOnce();
        dec = pnj2k_decoder_new(nullptr);
    }

    ~ThreadDecoder()
    {
        if (dec)
        {
            pnj2k_decoder_free(dec);
        }
    }

    ThreadDecoder(const ThreadDecoder&) = delete;
    ThreadDecoder& operator=(const ThreadDecoder&) = delete;
};

struct ThreadEncoder
{
    pnj2k_encoder* enc = nullptr;

    ThreadEncoder()
    {
        verifyAbiOnce();
        enc = pnj2k_encoder_new(nullptr);
    }

    ~ThreadEncoder()
    {
        if (enc)
        {
            pnj2k_encoder_free(enc);
        }
    }

    ThreadEncoder(const ThreadEncoder&) = delete;
    ThreadEncoder& operator=(const ThreadEncoder&) = delete;
};

pnj2k_decoder* getThreadDecoder()
{
    thread_local ThreadDecoder sDec;
    return sDec.dec;
}

pnj2k_encoder* getThreadEncoder()
{
    thread_local ThreadEncoder sEnc;
    return sEnc.enc;
}

struct CodestreamGuard
{
    pnj2k_codestream* cs = nullptr;
    ~CodestreamGuard()
    {
        if (cs)
        {
            pnj2k_codestream_free(cs);
        }
    }
};

struct BufferGuard
{
    pnj2k_buffer buf{};
    BufferGuard()
    {
        buf.struct_size = sizeof(buf);
    }
    ~BufferGuard()
    {
        pnj2k_buffer_free(&buf);
    }
};

pnj2k_parse_params makeParseParams()
{
    pnj2k_parse_params pp{};
    pp.struct_size = sizeof(pp);
    pp.mode = PNJ2K_MODE_LENIENT;
    pp.max_width = 16384u;
    pp.max_height = 16384u;
    pp.max_decoded_bytes = 256ull * 1024ull * 1024ull;
    return pp;
}

// Minimal SIZ header fallback for ultra-short prefixes (42+ bytes) that hold SIZ
// before COD arrives (pnj2k_probe reads up to COD).
bool probeSizFallback(const U8* buf, S32 len, S32& out_w, S32& out_h, S32& out_comps)
{
    constexpr S32 kMinHdrLen = 42;
    if (!buf || len < kMinHdrLen)
    {
        return false;
    }
    if (buf[0] != 0xFF || buf[1] != 0x4F || buf[2] != 0xFF || buf[3] != 0x51)
    {
        return false;
    }
    auto u32be = [&](int off) -> U32 {
        return (U32(buf[off]) << 24) | (U32(buf[off + 1]) << 16)
             | (U32(buf[off + 2]) << 8) | U32(buf[off + 3]);
    };
    const U32 x1 = u32be(8);
    const U32 y1 = u32be(12);
    const U32 x0 = u32be(16);
    const U32 y0 = u32be(20);
    const U32 comps = (U32(buf[40]) << 8) | U32(buf[41]);
    const S64 w = S64(x1) - S64(x0);
    const S64 h = S64(y1) - S64(y0);
    if (w <= 0 || h <= 0 || w > S32_MAX || h > S32_MAX || comps == 0 || comps > (U32)S32_MAX)
    {
        return false;
    }
    out_w = (S32)w;
    out_h = (S32)h;
    out_comps = (S32)comps;
    return true;
}

uint32_t pixelFormatForChannels(S32 channels)
{
    switch (channels)
    {
        case 1:  return PNJ2K_FORMAT_GRAY8;
        case 2:  return PNJ2K_FORMAT_GRAY_ALPHA8;
        case 3:  return PNJ2K_FORMAT_RGB8;
        case 4:  return PNJ2K_FORMAT_RGBA8;
        default: return PNJ2K_FORMAT_AUTO;
    }
}

bool isPowerOfTwo(int v)
{
    return v > 0 && (v & (v - 1)) == 0;
}

uint8_t log2FloorU32(uint32_t v)
{
    uint8_t e = 0;
    while ((v >> 1) != 0u)
    {
        v >>= 1;
        ++e;
    }
    return e;
}

} // namespace

// Factory function declared in llimagej2c.cpp.
LLImageJ2CImpl* fallbackCreateLLImageJ2CImpl()
{
    return new LLImageJ2CPNJ2K();
}

std::string LLImageJ2CPNJ2K::getEngineInfo() const
{
    verifyAbiOnce();
    const char* s = pnj2k_version_string();
    std::string out = (s && s[0]) ? std::string(s) : std::string("ParanoidJ2K");
    // LLTextureCache::sHeaderEncoderStringSize is 32 bytes including NUL.
    if (out.size() > 31)
    {
        out.resize(31);
    }
    return out;
}

bool LLImageJ2CPNJ2K::initDecode(LLImageJ2C& /*base*/, LLImageRaw& /*raw_image*/,
                                 int /*discard_level*/, int* /*region*/)
{
    return false;
}

bool LLImageJ2CPNJ2K::initEncode(LLImageJ2C& /*base*/, LLImageRaw& /*raw_image*/,
                                 int blocks_size, int precincts_size, int levels)
{
    mAdvancedEncode = true;
    mBlocksSize = blocks_size;
    mPrecinctsSize = precincts_size;
    mLevels = levels;
    return true;
}

bool LLImageJ2CPNJ2K::getMetadata(LLImageJ2C& base)
{
    verifyAbiOnce();
    base.updateRawDiscardLevel();

    const U8* data = base.getData();
    const S32 len = base.getDataSize();
    if (!data || len <= 0)
    {
        return false;
    }

    const pnj2k_parse_params pp = makeParseParams();
    pnj2k_info info{};
    info.struct_size = sizeof(info);
    const pnj2k_status st = pnj2k_probe_with_limits(data, (size_t)len, &pp, &info);
    if (st == PNJ2K_OK)
    {
        if (info.width == 0 || info.height == 0 || info.components == 0
            || info.width > (uint32_t)S32_MAX || info.height > (uint32_t)S32_MAX
            || info.components > (uint32_t)S32_MAX)
        {
            return false;
        }
        base.setSize((S32)info.width, (S32)info.height, (S32)info.components);
        return true;
    }

    if (st == PNJ2K_TRUNCATED)
    {
        S32 w = 0, h = 0, c = 0;
        if (probeSizFallback(data, len, w, h, c))
        {
            base.setSize(w, h, c);
            return true;
        }
    }

    return false;
}

bool LLImageJ2CPNJ2K::decodeImpl(LLImageJ2C& base, LLImageRaw& raw_image, F32 /*decode_time*/,
                                 S32 first_channel, S32 max_channel_count)
{
    const U8* data = base.getData();
    const S32 len = base.getDataSize();
    if (!data || len <= 0 || first_channel < 0 || max_channel_count <= 0)
    {
        base.decodeFailed();
        return true;
    }

    pnj2k_decoder* dec = getThreadDecoder();
    if (!dec)
    {
        base.setLastError("pnj2k decoder allocation failed");
        base.decodeFailed();
        return true;
    }

    const pnj2k_parse_params pp = makeParseParams();
    CodestreamGuard cs_guard;
    pnj2k_status st = pnj2k_codestream_parse(dec, data, (size_t)len, &pp, &cs_guard.cs);
    if (st != PNJ2K_OK || !cs_guard.cs)
    {
        const char* err = pnj2k_decoder_last_error(dec);
        if (err && err[0])
        {
            base.setLastError(err);
        }
        base.decodeFailed();
        return true;
    }

    pnj2k_info info{};
    info.struct_size = sizeof(info);
    st = pnj2k_codestream_info(cs_guard.cs, &info);
    if (st != PNJ2K_OK || info.components == 0)
    {
        base.decodeFailed();
        return true;
    }

    if ((S32)info.components <= first_channel)
    {
        LL_WARNS("Texture") << "trying to decode more channels than are present in image: numcomps: "
                            << info.components << " first_channel: " << first_channel << LL_ENDL;
        base.decodeFailed();
        return true;
    }

    const S32 channels = llmin(max_channel_count, (S32)info.components - first_channel);
    if (channels <= 0 || channels > 4)
    {
        base.decodeFailed();
        return true;
    }

    // Clamp requested discard level to the codestream's decomposition depth (pnj2k rejects
    // reduce > max_reduce with PNJ2K_INVALID_REQUEST, whereas OpenJPEG clamped silently).
    const uint32_t req_reduce = (uint32_t)llmax((S32)base.getRawDiscardLevel(), 0);
    const uint32_t reduce = (std::min)(req_reduce, info.max_reduce);

    pnj2k_decode_params dp{};
    dp.struct_size = sizeof(dp);
    dp.reduce = reduce;
    if (first_channel > 0 || (S32)info.components > max_channel_count)
    {
        dp.first_component = (uint32_t)first_channel;
        dp.component_count = (uint32_t)channels;
    }
    dp.format = pixelFormatForChannels(channels);
    dp.flags = PNJ2K_FLIP_ROWS;
    if (info.subsampled)
    {
        dp.flags |= PNJ2K_UPSAMPLE | PNJ2K_INTERPOLATE;
    }

    pnj2k_image img{};
    img.struct_size = sizeof(img);
    st = pnj2k_codestream_image_info(dec, cs_guard.cs, &dp, &img);
    if (st != PNJ2K_OK || img.width == 0 || img.height == 0
        || img.width > (uint32_t)MAX_IMAGE_SIZE || img.height > (uint32_t)MAX_IMAGE_SIZE)
    {
        LL_WARNS("Texture") << "J2C decode: rejecting image with invalid geometry ("
                            << img.width << "x" << img.height << ")" << LL_ENDL;
        base.decodeFailed();
        return true;
    }

    if (!raw_image.resize((U16)img.width, (U16)img.height, (S8)channels) || !raw_image.getData())
    {
        base.setLastError("Memory error");
        base.decodeFailed();
        return true;
    }

    img.pixels = raw_image.getData();
    img.size = (size_t)raw_image.getDataSize();
    img.stride = 0;

    st = pnj2k_codestream_decode(dec, cs_guard.cs, data, (size_t)len, &dp, &img);
    if (st != PNJ2K_OK)
    {
        const char* err = pnj2k_decoder_last_error(dec);
        if (err && err[0])
        {
            base.setLastError(err);
        }
        else
        {
            base.setLastError(pnj2k_status_message(st));
        }
        base.decodeFailed();
        return true;
    }

    return true;
}

bool LLImageJ2CPNJ2K::encodeImpl(LLImageJ2C& base, const LLImageRaw& raw_image,
                                 const char* comment_text, F32 /*encode_time*/, bool reversible)
{
    const U8* src_pixels = raw_image.getData();
    const S32 width = raw_image.getWidth();
    const S32 height = raw_image.getHeight();
    const S32 comps = raw_image.getComponents();
    if (!src_pixels || width <= 0 || height <= 0 || comps <= 0 || comps > 16)
    {
        base.setLastError("Invalid source image for JPEG2000 encode");
        return false;
    }

    pnj2k_encoder* enc = getThreadEncoder();
    if (!enc)
    {
        base.setLastError("pnj2k encoder allocation failed");
        return false;
    }

    pnj2k_source src{};
    src.struct_size = sizeof(src);
    src.pixels = src_pixels;
    src.size = (size_t)raw_image.getDataSize();
    src.stride = 0;
    src.width = (uint32_t)width;
    src.height = (uint32_t)height;
    src.channels = (uint32_t)comps;
    src.bits = 8;

    pnj2k_encode_params ep{};
    ep.struct_size = sizeof(ep);
    ep.preset = PNJ2K_PRESET_SECOND_LIFE;
    ep.flags = PNJ2K_ENCODE_FLIP_ROWS;
    if (reversible)
    {
        ep.flags |= PNJ2K_ENCODE_REVERSIBLE;
    }
    else if (base.mRate > 0.f && base.mRate <= 1.f && base.mRate != DEFAULT_COMPRESSION_RATE)
    {
        ep.rate = base.mRate;
    }
    if (comment_text && comment_text[0])
    {
        ep.comment = comment_text;
    }

    pnj2k_codestream_params csp{};
    uint8_t precinct_pair[2] = { 15, 15 };
    if (mAdvancedEncode)
    {
        csp.struct_size = sizeof(csp);
        csp.fields |= PNJ2K_CS_PROGRESSION;
        csp.progression = PNJ2K_PROGRESSION_RPCL;
        ep.flags |= PNJ2K_ENCODE_PACKET_LENGTHS;

        if (mBlocksSize >= 4 && mBlocksSize <= 64 && isPowerOfTwo(mBlocksSize))
        {
            csp.fields |= PNJ2K_CS_CODE_BLOCKS;
            csp.block_width = (uint32_t)mBlocksSize;
            csp.block_height = (uint32_t)mBlocksSize;
        }
        if (mPrecinctsSize >= 16 && mPrecinctsSize <= 32768 && isPowerOfTwo(mPrecinctsSize))
        {
            const uint8_t pexp = log2FloorU32((uint32_t)mPrecinctsSize);
            precinct_pair[0] = pexp;
            precinct_pair[1] = pexp;
            csp.fields |= PNJ2K_CS_PRECINCTS;
            csp.precincts = precinct_pair;
            csp.precinct_count = 1;
        }
        if (mLevels > 0 && mLevels <= 32)
        {
            csp.fields |= PNJ2K_CS_LEVELS;
            csp.levels = (uint32_t)mLevels;
        }
        ep.codestream = &csp;
    }

    BufferGuard out;
    pnj2k_status st = pnj2k_encode(enc, &src, &ep, &out.buf);
    // If a non-Latin-9 comment caused rejection, retry once without comment so uploads succeed.
    if ((st == PNJ2K_INVALID_REQUEST || st == PNJ2K_INVALID_ARGUMENT) && ep.comment != nullptr)
    {
        ep.comment = nullptr;
        st = pnj2k_encode(enc, &src, &ep, &out.buf);
    }

    if (st != PNJ2K_OK || !out.buf.data || out.buf.len == 0 || out.buf.len > (size_t)S32_MAX)
    {
        const char* err = pnj2k_encoder_last_error(enc);
        base.setLastError((err && err[0]) ? std::string(err) : std::string(pnj2k_status_message(st)));
        return false;
    }

    U8* dst = base.allocateData((S32)out.buf.len);
    if (!dst)
    {
        base.setLastError("Out of memory");
        return false;
    }
    std::memcpy(dst, out.buf.data, out.buf.len);
    base.updateData();
    return true;
}
