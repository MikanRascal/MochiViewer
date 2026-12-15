/**
 * @file llimagej2cpnj2k.h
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

#ifndef LL_LLIMAGEJ2CPNJ2K_H
#define LL_LLIMAGEJ2CPNJ2K_H

#include "llimagej2c.h"

class LLImageJ2CPNJ2K final : public LLImageJ2CImpl
{
public:
    LLImageJ2CPNJ2K() = default;
    ~LLImageJ2CPNJ2K() override = default;

protected:
    bool getMetadata(LLImageJ2C& base) override;
    bool decodeImpl(LLImageJ2C& base, LLImageRaw& raw_image, F32 decode_time,
                    S32 first_channel, S32 max_channel_count) override;
    bool encodeImpl(LLImageJ2C& base, const LLImageRaw& raw_image, const char* comment_text,
                    F32 encode_time = 0.0f, bool reversible = false) override;
    bool initDecode(LLImageJ2C& base, LLImageRaw& raw_image,
                    int discard_level = -1, int* region = nullptr) override;
    bool initEncode(LLImageJ2C& base, LLImageRaw& raw_image,
                    int blocks_size = -1, int precincts_size = -1, int levels = 0) override;
    std::string getEngineInfo() const override;

private:
    bool mAdvancedEncode = false;
    int  mBlocksSize = -1;
    int  mPrecinctsSize = -1;
    int  mLevels = 0;
};

#endif
