/**
 * @file llcleanhorizonmesh.cpp
 * @brief Direct authored-mesh HLOD builder with per-region BC1 16x8 material tile atlas
 *        and clustered foliage impostors: welds GPU-baked real triangles per chunk, clears
 *        road triangles over terrain crests, simplifies border-locked per chunk via
 *        meshopt_simplifyWithAttributes, BC1-encodes 32x32 material tiles (4 mips),
 *        clusters foliage canopies, and serializes HorizonBlobV1.
 */
#include "linden_common.h"

#include "llcleanhorizonmesh.h"
#include "meshoptimizer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace
{
    inline void decodeOct8(uint16_t packed, float& nx, float& ny, float& nz) noexcept
    {
        const int ix = (int)(int8_t)(packed & 0xFFu);
        const int iy = (int)(int8_t)((packed >> 8u) & 0xFFu);
        float ex = std::clamp((float)ix / 127.f, -1.f, 1.f);
        float ey = std::clamp((float)iy / 127.f, -1.f, 1.f);
        float ez = 1.f - std::fabs(ex) - std::fabs(ey);
        if (ez < 0.f)
        {
            const float tx = (1.f - std::fabs(ey)) * (ex >= 0.f ? 1.f : -1.f);
            const float ty = (1.f - std::fabs(ex)) * (ey >= 0.f ? 1.f : -1.f);
            ex = tx;
            ey = ty;
        }
        const float inv = 1.f / (std::max)(std::sqrt(ex * ex + ey * ey + ez * ez), 1e-6f);
        nx = ex * inv; ny = ey * inv; nz = ez * inv;
    }

    inline void unpackRgbe(uint8_t er, uint8_t eg, uint8_t eb, uint8_t em,
                           float& r, float& g, float& b) noexcept
    {
        if (em == 0u) { r = g = b = 0.f; return; }
        const float scale = std::ldexp(1.f / 255.f, (int)em - 128);
        r = (float)er * scale;
        g = (float)eg * scale;
        b = (float)eb * scale;
    }

    inline uint64_t hashTilePixels(const uint32_t* pix, size_t count) noexcept
    {
        uint64_t h = 14695981039346656037ull;
        for (size_t i = 0; i < count; ++i)
        {
            h ^= (uint64_t)pix[i];
            h *= 1099511628211ull;
        }
        return (h == 0ull) ? 1ull : h;
    }

    inline uint16_t packRgb565(int r, int g, int b) noexcept
    {
        const uint16_t r5 = (uint16_t)std::clamp((r * 31 + 127) / 255, 0, 31);
        const uint16_t g6 = (uint16_t)std::clamp((g * 63 + 127) / 255, 0, 63);
        const uint16_t b5 = (uint16_t)std::clamp((b * 31 + 127) / 255, 0, 31);
        return (uint16_t)((r5 << 11u) | (g6 << 5u) | b5);
    }

    inline void unpackRgb565(uint16_t c, int& r, int& g, int& b) noexcept
    {
        const int r5 = (c >> 11u) & 31;
        const int g6 = (c >> 5u) & 63;
        const int b5 = c & 31;
        r = (r5 << 3) | (r5 >> 2);
        g = (g6 << 2) | (g6 >> 4);
        b = (b5 << 3) | (b5 >> 2);
    }

    // Fast bounding-box inset BC1 (DXT1) 4x4 block encoder (4-color opaque mode).
    void encodeBc1Block(const uint32_t block[16], uint8_t out[8]) noexcept
    {
        int minR = 255, minG = 255, minB = 255;
        int maxR = 0,   maxG = 0,   maxB = 0;
        int rgb[16][3];
        for (int i = 0; i < 16; ++i)
        {
            const uint32_t p = block[i];
            const int r = (int)(p & 0xFFu);
            const int g = (int)((p >> 8u) & 0xFFu);
            const int b = (int)((p >> 16u) & 0xFFu);
            rgb[i][0] = r; rgb[i][1] = g; rgb[i][2] = b;
            if (r < minR) minR = r;
            if (g < minG) minG = g;
            if (b < minB) minB = b;
            if (r > maxR) maxR = r;
            if (g > maxG) maxG = g;
            if (b > maxB) maxB = b;
        }

        // Slight bounding-box inset reduces outlier distortion on 4x4 texel tiles.
        const int insR = (maxR - minR) >> 4;
        const int insG = (maxG - minG) >> 4;
        const int insB = (maxB - minB) >> 4;
        minR = std::clamp(minR + insR, 0, 255);
        minG = std::clamp(minG + insG, 0, 255);
        minB = std::clamp(minB + insB, 0, 255);
        maxR = std::clamp(maxR - insR, 0, 255);
        maxG = std::clamp(maxG - insG, 0, 255);
        maxB = std::clamp(maxB - insB, 0, 255);

        uint16_t c0 = packRgb565(maxR, maxG, maxB);
        uint16_t c1 = packRgb565(minR, minG, minB);
        if (c0 < c1)
        {
            std::swap(c0, c1);
        }
        else if (c0 == c1)
        {
            out[0] = (uint8_t)(c0 & 0xFFu);
            out[1] = (uint8_t)(c0 >> 8u);
            out[2] = (uint8_t)(c1 & 0xFFu);
            out[3] = (uint8_t)(c1 >> 8u);
            out[4] = out[5] = out[6] = out[7] = 0u;
            return;
        }

        int pal[4][3];
        unpackRgb565(c0, pal[0][0], pal[0][1], pal[0][2]);
        unpackRgb565(c1, pal[1][0], pal[1][1], pal[1][2]);
        for (int k = 0; k < 3; ++k)
        {
            pal[2][k] = (2 * pal[0][k] + pal[1][k] + 1) / 3;
            pal[3][k] = (pal[0][k] + 2 * pal[1][k] + 1) / 3;
        }

        uint32_t indices = 0u;
        for (int i = 0; i < 16; ++i)
        {
            int bestIdx = 0;
            int bestErr = 1 << 30;
            for (int p = 0; p < 4; ++p)
            {
                const int dr = rgb[i][0] - pal[p][0];
                const int dg = rgb[i][1] - pal[p][1];
                const int db = rgb[i][2] - pal[p][2];
                const int err = dr * dr * 2 + dg * dg * 4 + db * db;
                if (err < bestErr)
                {
                    bestErr = err;
                    bestIdx = p;
                }
            }
            indices |= ((uint32_t)bestIdx << (uint32_t)(i * 2));
        }

        out[0] = (uint8_t)(c0 & 0xFFu);
        out[1] = (uint8_t)(c0 >> 8u);
        out[2] = (uint8_t)(c1 & 0xFFu);
        out[3] = (uint8_t)(c1 >> 8u);
        out[4] = (uint8_t)(indices & 0xFFu);
        out[5] = (uint8_t)((indices >> 8u) & 0xFFu);
        out[6] = (uint8_t)((indices >> 16u) & 0xFFu);
        out[7] = (uint8_t)((indices >> 24u) & 0xFFu);
    }

    // Box-downsample a 32x32 RGBA8 tile through 4 mips and write BC1 blocks into atlas_bc1.
    void writeTileToAtlasBc1(uint8_t* atlasBc1, uint32_t tileIdx, const uint32_t* pix32) noexcept
    {
        const uint32_t tx = tileIdx % LLHorizonFmt::kAtlasCols;
        const uint32_t ty = tileIdx / LLHorizonFmt::kAtlasCols;

        uint32_t mipBuf[2][32 * 32];
        std::memcpy(mipBuf[0], pix32, 32u * 32u * sizeof(uint32_t));

        size_t mipOff = 0u;
        for (uint32_t m = 0u; m < LLHorizonFmt::kAtlasMips; ++m)
        {
            const uint32_t tw = LLHorizonFmt::kAtlasTileRes >> m; // 32, 16, 8, 4
            const uint32_t aw = LLHorizonFmt::kAtlasW >> m;       // 512, 256, 128, 64
            const uint32_t ah = LLHorizonFmt::kAtlasH >> m;       // 256, 128, 64, 32
            const uint32_t bCols = aw / 4u;
            const uint32_t tb = tw / 4u;
            const uint32_t* src = mipBuf[m & 1u];

            for (uint32_t by = 0u; by < tb; ++by)
            {
                for (uint32_t bx = 0u; bx < tb; ++bx)
                {
                    uint32_t blk[16];
                    for (uint32_t y = 0u; y < 4u; ++y)
                        for (uint32_t x = 0u; x < 4u; ++x)
                            blk[y * 4u + x] = src[(by * 4u + y) * tw + (bx * 4u + x)];
                    const uint32_t gx = tx * tb + bx;
                    const uint32_t gy = ty * tb + by;
                    encodeBc1Block(blk, atlasBc1 + mipOff + ((size_t)gy * bCols + gx) * 8u);
                }
            }

            mipOff += (size_t)(aw / 4u) * (ah / 4u) * 8u;

            if (m + 1u < LLHorizonFmt::kAtlasMips)
            {
                const uint32_t nw = tw >> 1u;
                uint32_t* dst = mipBuf[(m + 1u) & 1u];
                for (uint32_t y = 0u; y < nw; ++y)
                {
                    for (uint32_t x = 0u; x < nw; ++x)
                    {
                        const uint32_t p00 = src[(y * 2u + 0u) * tw + (x * 2u + 0u)];
                        const uint32_t p10 = src[(y * 2u + 0u) * tw + (x * 2u + 1u)];
                        const uint32_t p01 = src[(y * 2u + 1u) * tw + (x * 2u + 0u)];
                        const uint32_t p11 = src[(y * 2u + 1u) * tw + (x * 2u + 1u)];
                        const uint32_t r = ((p00 & 0xFFu) + (p10 & 0xFFu) + (p01 & 0xFFu) + (p11 & 0xFFu) + 2u) >> 2u;
                        const uint32_t g = (((p00 >> 8u) & 0xFFu) + ((p10 >> 8u) & 0xFFu) + ((p01 >> 8u) & 0xFFu) + ((p11 >> 8u) & 0xFFu) + 2u) >> 2u;
                        const uint32_t b = (((p00 >> 16u) & 0xFFu) + ((p10 >> 16u) & 0xFFu) + ((p01 >> 16u) & 0xFFu) + ((p11 >> 16u) & 0xFFu) + 2u) >> 2u;
                        dst[y * nw + x] = r | (g << 8u) | (b << 16u) | 0xFF000000u;
                    }
                }
            }
        }
    }

    float sampleTerrainHeight(const std::vector<uint16_t>& h, float minZ, float maxZ, float rx, float ry) noexcept
    {
        if (h.size() < (size_t)LLHorizonFmt::kHeightRes * LLHorizonFmt::kHeightRes)
            return minZ;
        const float fx = std::clamp(rx * 0.5f, 0.f, (float)(LLHorizonFmt::kHeightRes - 1u));
        const float fy = std::clamp(ry * 0.5f, 0.f, (float)(LLHorizonFmt::kHeightRes - 1u));
        const int x0 = (int)std::floor(fx);
        const int y0 = (int)std::floor(fy);
        const int x1 = (std::min)(x0 + 1, (int)LLHorizonFmt::kHeightRes - 1);
        const int y1 = (std::min)(y0 + 1, (int)LLHorizonFmt::kHeightRes - 1);
        const float tx = fx - (float)x0;
        const float ty = fy - (float)y0;
        const size_t W = LLHorizonFmt::kHeightRes;
        const float h00 = (float)h[(size_t)y0 * W + (size_t)x0];
        const float h10 = (float)h[(size_t)y0 * W + (size_t)x1];
        const float h01 = (float)h[(size_t)y1 * W + (size_t)x0];
        const float h11 = (float)h[(size_t)y1 * W + (size_t)x1];
        const float h0  = h00 + (h10 - h00) * tx;
        const float h1  = h01 + (h11 - h01) * tx;
        const float t   = (h0 + (h1 - h0) * ty) * (1.f / 65535.f);
        return minZ + t * (maxZ - minZ);
    }

    // Voronoi closest point on 2D triangle (ax,ay)-(bx,by)-(cx,cy) to (px,py), returning
    // squared 2D distance and clamped-barycentric interpolated elevation outZ.
    inline void closestPointTri2D(float px, float py,
                                  float ax, float ay, float az,
                                  float bx, float by, float bz,
                                  float cx, float cy, float cz,
                                  float& outDist2, float& outZ) noexcept
    {
        const float abx = bx - ax, aby = by - ay;
        const float acx = cx - ax, acy = cy - ay;
        const float apx = px - ax, apy = py - ay;
        const float d1 = abx * apx + aby * apy;
        const float d2 = acx * apx + acy * apy;
        if (d1 <= 0.f && d2 <= 0.f)
        {
            outDist2 = apx * apx + apy * apy;
            outZ = az;
            return;
        }

        const float bpx = px - bx, bpy = py - by;
        const float d3 = abx * bpx + aby * bpy;
        const float d4 = acx * bpx + acy * bpy;
        if (d3 >= 0.f && d4 <= d3)
        {
            outDist2 = bpx * bpx + bpy * bpy;
            outZ = bz;
            return;
        }

        const float vc = d1 * d4 - d3 * d2;
        if (vc <= 0.f && d1 >= 0.f && d3 <= 0.f)
        {
            const float v = d1 / (std::max)(d1 - d3, 1e-8f);
            const float qx = ax + v * abx, qy = ay + v * aby;
            outDist2 = (px - qx) * (px - qx) + (py - qy) * (py - qy);
            outZ = az + v * (bz - az);
            return;
        }

        const float cpx = px - cx, cpy = py - cy;
        const float d5 = abx * cpx + aby * cpy;
        const float d6 = acx * cpx + acy * cpy;
        if (d6 >= 0.f && d5 <= d6)
        {
            outDist2 = cpx * cpx + cpy * cpy;
            outZ = cz;
            return;
        }

        const float vb = d5 * d2 - d1 * d6;
        if (vb <= 0.f && d2 >= 0.f && d6 <= 0.f)
        {
            const float w = d2 / (std::max)(d2 - d6, 1e-8f);
            const float qx = ax + w * acx, qy = ay + w * acy;
            outDist2 = (px - qx) * (px - qx) + (py - qy) * (py - qy);
            outZ = az + w * (cz - az);
            return;
        }

        const float va = d3 * d6 - d5 * d4;
        if (va <= 0.f && (d4 - d3) >= 0.f && (d5 - d6) >= 0.f)
        {
            const float w = (d4 - d3) / (std::max)((d4 - d3) + (d5 - d6), 1e-8f);
            const float qx = bx + w * (cx - bx), qy = by + w * (cy - by);
            outDist2 = (px - qx) * (px - qx) + (py - qy) * (py - qy);
            outZ = bz + w * (cz - bz);
            return;
        }

        const float denom = 1.f / (std::max)(va + vb + vc, 1e-8f);
        const float v = vb * denom;
        const float w = vc * denom;
        outDist2 = 0.f;
        outZ = az + v * (bz - az) + w * (cz - az);
    }

    struct WeldKey
    {
        uint16_t px, py, pz;
        uint16_t oct_normal;
        int16_t  uq, vq;
        uint8_t  tile_id;
        uint8_t  rq, gq, bq, eq;
        uint8_t  _pad;
    };

    void simplifyChunkLod(const std::vector<LLHorizonFmt::HorizonVertex>& uniqueVerts,
                          const std::vector<float>& posBuf,
                          const std::vector<float>& attrBuf,
                          const std::vector<uint32_t>& srcIdx,
                          uint32_t targetTris,
                          float targetErr,
                          std::vector<LLHorizonFmt::HorizonVertex>& outVerts,
                          std::vector<uint32_t>& outIdx)
    {
        outVerts.clear();
        outIdx.clear();
        if (uniqueVerts.empty() || srcIdx.size() < 3u)
            return;

        const size_t nv = uniqueVerts.size();
        const size_t srcTris = srcIdx.size() / 3u;
        std::vector<uint32_t> simp;

        if (srcTris <= targetTris)
        {
            simp = srcIdx;
        }
        else
        {
            constexpr size_t kAttrCount = 11u;
            constexpr float kAttrWeights[kAttrCount] = {
                0.6f, 0.6f, 0.6f, // normal (preserve sharp 90-deg creases)
                0.4f, 0.4f, 0.4f, // sRGB albedo fallback
                0.7f, 0.7f, 0.7f, // emissive
                0.35f, 0.35f      // tiled UVs
            };

            const unsigned int simpOpts = (unsigned int)meshopt_SimplifyLockBorder | (unsigned int)meshopt_SimplifyPrune;

            simp.resize(srcIdx.size());
            float err = 0.f;
            size_t n = meshopt_simplifyWithAttributes(
                simp.data(), srcIdx.data(), srcIdx.size(),
                posBuf.data(), nv, sizeof(float) * 3u,
                attrBuf.data(), sizeof(float) * kAttrCount,
                kAttrWeights, kAttrCount, nullptr,
                (size_t)targetTris * 3u, targetErr, simpOpts, &err);

            if (n >= 3u)
                simp.resize(n);
            else
                simp = srcIdx;

            if (simp.size() / 3u > targetTris)
            {
                std::vector<uint32_t> simp2(simp.size());
                const size_t n2 = meshopt_simplifyWithAttributes(
                    simp2.data(), simp.data(), simp.size(),
                    posBuf.data(), nv, sizeof(float) * 3u,
                    attrBuf.data(), sizeof(float) * kAttrCount,
                    kAttrWeights, kAttrCount, nullptr,
                    (size_t)targetTris * 3u, targetErr * 2.0f, simpOpts, &err);
                if (n2 >= 3u && n2 < simp.size())
                {
                    simp2.resize(n2);
                    simp.swap(simp2);
                }
            }

            // Budget cap: keep WHOLE 3D position-connected islands by total surface area.
            // If an individual dense island (e.g. sculpted road or ornate building) exceeds the
            // remaining budget, decimate that island alone relative to its own tight bounds so
            // roads and major structures shrink to fit instead of being dropped.
            const size_t curTris = simp.size() / 3u;
            if (curTris > targetTris)
            {
                std::unordered_map<uint64_t, uint32_t> posToId;
                posToId.reserve(nv);
                std::vector<uint32_t> vertPosId(nv, 0u);
                uint32_t nPos = 0u;
                for (size_t i = 0; i < nv; ++i)
                {
                    const auto& hv = uniqueVerts[i];
                    const uint64_t key = (uint64_t)hv.px
                                       | ((uint64_t)hv.py << 16u)
                                       | ((uint64_t)hv.pz << 32u);
                    auto ins = posToId.emplace(key, nPos);
                    if (ins.second)
                        ++nPos;
                    vertPosId[i] = ins.first->second;
                }

                std::vector<uint32_t> parent(nPos);
                for (uint32_t i = 0; i < nPos; ++i) parent[i] = i;
                auto findRoot = [&](uint32_t x) {
                    while (parent[x] != x) { parent[x] = parent[parent[x]]; x = parent[x]; }
                    return x;
                };
                auto unite = [&](uint32_t a, uint32_t b) {
                    a = findRoot(a); b = findRoot(b);
                    if (a != b) parent[b] = a;
                };

                std::vector<float> tArea(curTris, 0.f);
                for (size_t t = 0; t < curTris; ++t)
                {
                    const uint32_t i0 = simp[t * 3 + 0];
                    const uint32_t i1 = simp[t * 3 + 1];
                    const uint32_t i2 = simp[t * 3 + 2];
                    unite(vertPosId[i0], vertPosId[i1]);
                    unite(vertPosId[i1], vertPosId[i2]);
                    const float ax = posBuf[i1 * 3 + 0] - posBuf[i0 * 3 + 0];
                    const float ay = posBuf[i1 * 3 + 1] - posBuf[i0 * 3 + 1];
                    const float az = posBuf[i1 * 3 + 2] - posBuf[i0 * 3 + 2];
                    const float bx = posBuf[i2 * 3 + 0] - posBuf[i0 * 3 + 0];
                    const float by = posBuf[i2 * 3 + 1] - posBuf[i0 * 3 + 1];
                    const float bz = posBuf[i2 * 3 + 2] - posBuf[i0 * 3 + 2];
                    const float cx = ay * bz - az * by;
                    const float cy = az * bx - ax * bz;
                    const float cz = ax * by - ay * bx;
                    tArea[t] = 0.5f * std::sqrt(cx * cx + cy * cy + cz * cz);
                }

                struct Island
                {
                    float                 totalArea = 0.f;
                    float                 sortScore = 0.f;
                    float                 minX =  1e30f, minY =  1e30f, minZ =  1e30f;
                    float                 maxX = -1e30f, maxY = -1e30f, maxZ = -1e30f;
                    std::vector<uint32_t> tris;
                };
                std::unordered_map<uint32_t, uint32_t> rootToIsl;
                std::vector<Island> islands;
                for (size_t t = 0; t < curTris; ++t)
                {
                    const uint32_t r = findRoot(vertPosId[simp[t * 3 + 0]]);
                    auto ins = rootToIsl.emplace(r, (uint32_t)islands.size());
                    if (ins.second)
                        islands.emplace_back();
                    Island& isl = islands[ins.first->second];
                    isl.totalArea += tArea[t];
                    isl.tris.push_back((uint32_t)t);
                    for (int k = 0; k < 3; ++k)
                    {
                        const uint32_t vi = simp[t * 3 + (size_t)k];
                        const float vx = posBuf[vi * 3 + 0];
                        const float vy = posBuf[vi * 3 + 1];
                        const float vz = posBuf[vi * 3 + 2];
                        isl.minX = (std::min)(isl.minX, vx); isl.maxX = (std::max)(isl.maxX, vx);
                        isl.minY = (std::min)(isl.minY, vy); isl.maxY = (std::max)(isl.maxY, vy);
                        isl.minZ = (std::min)(isl.minZ, vz); isl.maxZ = (std::max)(isl.maxZ, vz);
                    }
                }
                for (auto& isl : islands)
                {
                    const float spanXY = std::hypot(isl.maxX - isl.minX, isl.maxY - isl.minY);
                    const float spanZ  = isl.maxZ - isl.minZ;
                    // Boost horizontal road segments, bridges, and court slabs so dense buildings
                    // never starve ground transport corridors of triangle budget.
                    const float boost = (spanXY >= 6.0f && spanZ <= 5.0f) ? 4.0f : 1.0f;
                    isl.sortScore = isl.totalArea * boost;
                }
                std::sort(islands.begin(), islands.end(),
                          [](const Island& a, const Island& b) { return a.sortScore > b.sortScore; });

                std::vector<uint32_t> pruned;
                pruned.reserve((size_t)targetTris * 3u);
                size_t keptTris = 0u;
                std::vector<uint32_t> islIdx;
                std::vector<uint32_t> islSimp;
                for (auto& isl : islands)
                {
                    const size_t rem = (targetTris > keptTris) ? (targetTris - keptTris) : 0u;
                    if (rem == 0u)
                        break;

                    if (isl.tris.size() <= rem)
                    {
                        for (uint32_t t : isl.tris)
                        {
                            pruned.push_back(simp[t * 3 + 0]);
                            pruned.push_back(simp[t * 3 + 1]);
                            pruned.push_back(simp[t * 3 + 2]);
                        }
                        keptTris += isl.tris.size();
                    }
                    else if (rem >= 24u && isl.tris.size() > 64u)
                    {
                        islIdx.clear();
                        islIdx.reserve(isl.tris.size() * 3u);
                        for (uint32_t t : isl.tris)
                        {
                            islIdx.push_back(simp[t * 3 + 0]);
                            islIdx.push_back(simp[t * 3 + 1]);
                            islIdx.push_back(simp[t * 3 + 2]);
                        }
                        islSimp.resize(islIdx.size());
                        const size_t wantT = (std::min)(rem, (std::max)((size_t)24u, isl.tris.size() / 4u));
                        float ierr = 0.f;
                        const size_t ni = meshopt_simplifyWithAttributes(
                            islSimp.data(), islIdx.data(), islIdx.size(),
                            posBuf.data(), nv, sizeof(float) * 3u,
                            attrBuf.data(), sizeof(float) * kAttrCount,
                            kAttrWeights, kAttrCount, nullptr,
                            wantT * 3u, (std::min)(targetErr * 3.0f, 0.05f),
                            (unsigned int)meshopt_SimplifyLockBorder, &ierr);
                        if (ni >= 3u && (ni / 3u) <= rem)
                        {
                            pruned.insert(pruned.end(), islSimp.begin(), islSimp.begin() + ni);
                            keptTris += ni / 3u;
                        }
                        else if (keptTris == 0u)
                        {
                            std::nth_element(isl.tris.begin(), isl.tris.begin() + rem, isl.tris.end(),
                                             [&](uint32_t a, uint32_t b) { return tArea[a] > tArea[b]; });
                            for (size_t k = 0; k < rem; ++k)
                            {
                                const uint32_t t = isl.tris[k];
                                pruned.push_back(simp[t * 3 + 0]);
                                pruned.push_back(simp[t * 3 + 1]);
                                pruned.push_back(simp[t * 3 + 2]);
                            }
                            keptTris += rem;
                            break;
                        }
                    }
                }
                simp.swap(pruned);
            }
        }

        // Compact referenced vertices into 32-bit index space (never truncate dense regions at 64K verts).
        std::vector<uint32_t> remap(nv, UINT32_MAX);
        outVerts.reserve((std::min)(nv, simp.size()));
        outIdx.reserve(simp.size());
        for (size_t i = 0; i + 2 < simp.size(); i += 3)
        {
            const uint32_t tri[3] = {simp[i], simp[i + 1], simp[i + 2]};
            if (tri[0] >= nv || tri[1] >= nv || tri[2] >= nv) continue;
            if (tri[0] == tri[1] || tri[1] == tri[2] || tri[2] == tri[0]) continue;
            for (int k = 0; k < 3; ++k)
            {
                if (remap[tri[k]] == UINT32_MAX)
                {
                    remap[tri[k]] = (uint32_t)outVerts.size();
                    outVerts.push_back(uniqueVerts[tri[k]]);
                }
                outIdx.push_back(remap[tri[k]]);
            }
        }
    }

    void mergeChunkIntoLod(const std::vector<LLHorizonFmt::HorizonVertex>& prevVerts,
                           const std::vector<uint32_t>& prevIdx,
                           const std::vector<LLHorizonFmt::HorizonVertex>& chunkVerts,
                           const std::vector<uint32_t>& chunkIdx,
                           uint32_t chunk_x,
                           uint32_t chunk_y,
                           std::vector<LLHorizonFmt::HorizonVertex>& outVerts,
                           std::vector<uint32_t>& outIdx)
    {
        outVerts.clear();
        outIdx.clear();

        const float cx0 = (float)chunk_x * 64.f;
        const float cx1 = cx0 + 64.f;
        const float cy0 = (float)chunk_y * 64.f;
        const float cy1 = cy0 + 64.f;
        const uint8_t targetChunk = (uint8_t)((chunk_y * LLHorizonFmt::kChunksPerSide + chunk_x) & 0x0Fu);

        if (!prevVerts.empty() && prevIdx.size() >= 3u)
        {
            std::vector<uint32_t> remap(prevVerts.size(), UINT32_MAX);
            for (size_t i = 0; i + 2 < prevIdx.size(); i += 3)
            {
                const uint32_t i0 = prevIdx[i], i1 = prevIdx[i + 1], i2 = prevIdx[i + 2];
                if (i0 >= prevVerts.size() || i1 >= prevVerts.size() || i2 >= prevVerts.size())
                    continue;
                if ((prevVerts[i0].flags & 0x80u) != 0u)
                {
                    // Drop only triangles owned by this chunk so cross-seam buildings are never sliced.
                    if ((prevVerts[i0].flags & 0x0Fu) == targetChunk)
                        continue;
                }
                else
                {
                    const float mx = ((float)prevVerts[i0].px + (float)prevVerts[i1].px + (float)prevVerts[i2].px) * (256.f / (3.f * 65535.f));
                    const float my = ((float)prevVerts[i0].py + (float)prevVerts[i1].py + (float)prevVerts[i2].py) * (256.f / (3.f * 65535.f));
                    if (mx >= cx0 && mx < cx1 && my >= cy0 && my < cy1)
                        continue;
                }

                const uint32_t ids[3] = {i0, i1, i2};
                for (int k = 0; k < 3; ++k)
                {
                    if (remap[ids[k]] == UINT32_MAX)
                    {
                        remap[ids[k]] = (uint32_t)outVerts.size();
                        outVerts.push_back(prevVerts[ids[k]]);
                    }
                    outIdx.push_back(remap[ids[k]]);
                }
            }
        }

        if (!chunkVerts.empty() && chunkIdx.size() >= 3u)
        {
            const uint32_t vbase = (uint32_t)outVerts.size();
            outVerts.insert(outVerts.end(), chunkVerts.begin(), chunkVerts.end());
            outIdx.reserve(outIdx.size() + chunkIdx.size());
            for (uint32_t idx : chunkIdx)
                outIdx.push_back(vbase + idx);
        }

        if (!outVerts.empty() && outIdx.size() >= 3u)
        {
            std::vector<uint32_t> opt(outIdx.size());
            meshopt_optimizeVertexCache(opt.data(), outIdx.data(), outIdx.size(), outVerts.size());
            outIdx.swap(opt);
        }
    }

    void mergeChunkFoliage(const std::vector<LLHorizonFmt::HorizonFoliageCard>& prevFoliage,
                           const std::vector<LLHorizonFmt::FoliageSample>& samples,
                           uint32_t chunk_x,
                           uint32_t chunk_y,
                           float mesh_z_base,
                           float z_span,
                           std::vector<LLHorizonFmt::HorizonFoliageCard>& outFoliage)
    {
        outFoliage.clear();
        const float cx0 = (float)chunk_x * 64.f;
        const float cx1 = cx0 + 64.f;
        const float cy0 = (float)chunk_y * 64.f;
        const float cy1 = cy0 + 64.f;

        // 1. Keep cards from previously baked chunks outside (chunk_x, chunk_y).
        for (const auto& c : prevFoliage)
        {
            const float x = (float)c.cx * (256.f / 65535.f);
            const float y = (float)c.cy * (256.f / 65535.f);
            if (x >= cx0 && x < cx1 && y >= cy0 && y < cy1)
                continue;
            outFoliage.push_back(c);
        }

        // 2. Cluster overlapping foliage samples within this chunk (multi-prim SL linkset trees).
        if (!samples.empty())
        {
            struct Cluster
            {
                float minX, minY, minZ;
                float maxX, maxY, maxZ;
                float colR, colG, colB;
                float weight;
                uint32_t kind;
            };
            std::vector<LLHorizonFmt::FoliageSample> sorted = samples;
            std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
                return (a.hx * a.hy * a.hz) > (b.hx * b.hy * b.hz);
            });

            std::vector<Cluster> clusters;
            for (const auto& s : sorted)
            {
                if (s.cx < cx0 - 4.f || s.cx > cx1 + 4.f || s.cy < cy0 - 4.f || s.cy > cy1 + 4.f)
                    continue;
                const float rS = (std::max)(s.hx, s.hy);
                const float vol = (std::max)(s.hx * s.hy * s.hz, 0.25f);
                const float sr = (float)(s.srgb_rgba8 & 0xFFu);
                const float sg = (float)((s.srgb_rgba8 >> 8u) & 0xFFu);
                const float sb = (float)((s.srgb_rgba8 >> 16u) & 0xFFu);

                bool merged = false;
                for (auto& cl : clusters)
                {
                    const float ccx = 0.5f * (cl.minX + cl.maxX);
                    const float ccy = 0.5f * (cl.minY + cl.maxY);
                    const float ccz = 0.5f * (cl.minZ + cl.maxZ);
                    const float cr  = 0.5f * (std::max)(cl.maxX - cl.minX, cl.maxY - cl.minY);
                    const float chz = 0.5f * (cl.maxZ - cl.minZ);
                    const float dx = s.cx - ccx;
                    const float dy = s.cy - ccy;
                    const float lim = 0.58f * (cr + rS);
                    if (dx * dx + dy * dy <= lim * lim && std::fabs(s.cz - ccz) <= 0.75f * (chz + s.hz))
                    {
                        cl.minX = (std::min)(cl.minX, s.cx - s.hx);
                        cl.maxX = (std::max)(cl.maxX, s.cx + s.hx);
                        cl.minY = (std::min)(cl.minY, s.cy - s.hy);
                        cl.maxY = (std::max)(cl.maxY, s.cy + s.hy);
                        cl.minZ = (std::min)(cl.minZ, s.cz - s.hz);
                        cl.maxZ = (std::max)(cl.maxZ, s.cz + s.hz);
                        cl.colR += sr * vol;
                        cl.colG += sg * vol;
                        cl.colB += sb * vol;
                        cl.weight += vol;
                        merged = true;
                        break;
                    }
                }
                if (!merged && clusters.size() < 48u)
                {
                    clusters.push_back({
                        s.cx - s.hx, s.cy - s.hy, s.cz - s.hz,
                        s.cx + s.hx, s.cy + s.hy, s.cz + s.hz,
                        sr * vol, sg * vol, sb * vol,
                        vol, s.kind
                    });
                }
            }

            for (const auto& cl : clusters)
            {
                const float cx = 0.5f * (cl.minX + cl.maxX);
                const float cy = 0.5f * (cl.minY + cl.maxY);
                const float cz = 0.5f * (cl.minZ + cl.maxZ);
                const float radXY = 0.5f * (std::max)(cl.maxX - cl.minX, cl.maxY - cl.minY);
                const float halfH = 0.5f * (cl.maxZ - cl.minZ);
                if (radXY < 0.75f || halfH < 0.75f)
                    continue;

                LLHorizonFmt::HorizonFoliageCard card{};
                card.cx = (uint16_t)std::clamp((int)std::lround((cx / 256.f) * 65535.f), 0, 65535);
                card.cy = (uint16_t)std::clamp((int)std::lround((cy / 256.f) * 65535.f), 0, 65535);
                card.cz = (uint16_t)std::clamp((int)std::lround(((cz - mesh_z_base) / z_span) * 65535.f), 0, 65535);
                const uint32_t rxQ = (uint32_t)std::clamp((int)std::lround(radXY * 8.f), 6, 255);
                const uint32_t hzQ = (uint32_t)std::clamp((int)std::lround(halfH * 8.f), 6, 255);
                card.rx_ry = (uint16_t)(rxQ | (hzQ << 8u));
                const float invW = 1.f / (std::max)(cl.weight, 1e-4f);
                card.r = (uint8_t)std::clamp((int)std::lround(cl.colR * invW), 0, 255);
                card.g = (uint8_t)std::clamp((int)std::lround(cl.colG * invW), 0, 255);
                card.b = (uint8_t)std::clamp((int)std::lround(cl.colB * invW), 0, 255);
                uint32_t kind = cl.kind & 3u;
                if (halfH > 1.45f * radXY)      kind = 1u; // conifer
                else if (halfH < 0.65f * radXY) kind = 2u; // bush
                card.kind = (uint8_t)kind;
                card.ao_lo = 135u;
                card.ao_hi = 255u;
                const uint32_t h = ((uint32_t)card.cx * 73856093u) ^ ((uint32_t)card.cy * 19349663u) ^ ((uint32_t)card.cz * 83492791u);
                card.seed = (uint16_t)(h & 0xFFFFu);
                outFoliage.push_back(card);
            }
        }

        // 3. Enforce per-region foliage cap (keep largest canopies).
        if (outFoliage.size() > LLHorizonFmt::kMaxFoliagePerRegion)
        {
            std::nth_element(outFoliage.begin(),
                             outFoliage.begin() + LLHorizonFmt::kMaxFoliagePerRegion,
                             outFoliage.end(),
                             [](const auto& a, const auto& b) {
                                 const uint32_t va = (uint32_t)(a.rx_ry & 0xFFu) * (a.rx_ry & 0xFFu) * (a.rx_ry >> 8u);
                                 const uint32_t vb = (uint32_t)(b.rx_ry & 0xFFu) * (b.rx_ry & 0xFFu) * (b.rx_ry >> 8u);
                                 return va > vb;
                             });
            outFoliage.resize(LLHorizonFmt::kMaxFoliagePerRegion);
        }
    }
}

namespace LLHorizonMesh
{
RegionMeshResult buildRegionMesh(const ChunkBuildInput& in)
{
    RegionMeshResult res;
    res.region_handle   = in.region_handle;
    res.content_hash    = in.content_hash;
    res.chunk_x         = in.chunk_x;
    res.chunk_y         = in.chunk_y;
    res.terrain_min_z   = in.terrain_min_z;
    res.terrain_max_z   = in.terrain_max_z;
    res.water_height    = in.water_height;
    res.mesh_z_base     = in.mesh_z_base;
    res.terrain_heights = in.terrain_heights;
    res.terrain_albedo  = in.terrain_albedo;
    const uint32_t cidx = in.chunk_y * LLHorizonFmt::kChunksPerSide + in.chunk_x;
    const uint32_t cbit = 1u << cidx;
    res.chunk_mask      = in.prev_chunk_mask | cbit;
    res.flags           = in.flags | LLHorizonFmt::kFlagZSpan512;
    constexpr float kZSpan = 512.f;

    // 0. Merge chunk 32x32 material tiles into the region's 128-tile BC1 atlas,
    //    prioritizing largest total surface area so roads, building facades, roofs,
    //    and billboards keep BC1 textures across all 16 chunks instead of tiny trim
    //    exhausting all 128 region slots in the first 2-3 chunks.
    res.atlas_bc1   = in.prev_atlas_bc1;
    res.tile_hashes = in.prev_tile_hashes;
    uint8_t chunkToRegionTile[LLHorizonFmt::kChunkMaxTiles];
    std::memset(chunkToRegionTile, 0xFF, sizeof(chunkToRegionTile));

    if (in.chunk_tiles.size() == LLHorizonFmt::kChunkMaxTiles &&
        in.chunk_tile_pixels.size() == (size_t)LLHorizonFmt::kChunkMaxTiles * 32u * 32u)
    {
        float tileArea[LLHorizonFmt::kChunkMaxTiles] = {};
        for (const auto& bt : in.baked_tris)
        {
            const uint8_t tid = bt.v[0].tile_id;
            if (tid >= LLHorizonFmt::kChunkMaxTiles) continue;
            const float x0 = (float)bt.v[0].px * (256.f / 65535.f);
            const float y0 = (float)bt.v[0].py * (256.f / 65535.f);
            const float z0 = (float)bt.v[0].pz * (kZSpan / 65535.f);
            const float ax = (float)bt.v[1].px * (256.f / 65535.f) - x0;
            const float ay = (float)bt.v[1].py * (256.f / 65535.f) - y0;
            const float az = (float)bt.v[1].pz * (kZSpan / 65535.f) - z0;
            const float bx = (float)bt.v[2].px * (256.f / 65535.f) - x0;
            const float by = (float)bt.v[2].py * (256.f / 65535.f) - y0;
            const float bz = (float)bt.v[2].pz * (kZSpan / 65535.f) - z0;
            const float cx = ay * bz - az * by;
            const float cy = az * bx - ax * bz;
            const float cz = ax * by - ay * bx;
            tileArea[tid] += 0.5f * std::sqrt(cx * cx + cy * cy + cz * cz);
        }

        uint32_t order[LLHorizonFmt::kChunkMaxTiles];
        uint32_t activeCnt = 0u;
        for (uint32_t cs = 0u; cs < LLHorizonFmt::kChunkMaxTiles; ++cs)
        {
            if (in.chunk_tiles[cs].key != 0u && tileArea[cs] > 0.f)
                order[activeCnt++] = cs;
        }
        std::sort(order, order + activeCnt, [&](uint32_t a, uint32_t b) { return tileArea[a] > tileArea[b]; });

        for (uint32_t oi = 0u; oi < activeCnt; ++oi)
        {
            const uint32_t cs = order[oi];
            const uint32_t* pix = in.chunk_tile_pixels.data() + (size_t)cs * 1024u;
            const uint64_t h = hashTilePixels(pix, 1024u);

            uint32_t rslot = UINT32_MAX;
            for (uint32_t i = 0u; i < (uint32_t)res.tile_hashes.size(); ++i)
            {
                if (res.tile_hashes[i] == h)
                {
                    rslot = i;
                    break;
                }
            }
            const float minNewArea = (res.tile_hashes.size() >= 80u) ? 6.0f : 1.5f;
            if (rslot == UINT32_MAX &&
                res.tile_hashes.size() < LLHorizonFmt::kAtlasMaxTiles &&
                tileArea[cs] >= minNewArea)
            {
                if (res.atlas_bc1.size() != LLHorizonFmt::kAtlasBc1Bytes)
                    res.atlas_bc1.assign(LLHorizonFmt::kAtlasBc1Bytes, 0u);
                rslot = (uint32_t)res.tile_hashes.size();
                res.tile_hashes.push_back(h);
                writeTileToAtlasBc1(res.atlas_bc1.data(), rslot, pix);
            }
            if (rslot < LLHorizonFmt::kAtlasMaxTiles)
                chunkToRegionTile[cs] = (uint8_t)rslot;
        }
    }

    std::vector<LLHorizonFmt::HorizonVertex> chunkVerts[LLHorizonFmt::kLodCount];
    std::vector<uint32_t>                    chunkIdx[LLHorizonFmt::kLodCount];

    if (!in.baked_tris.empty())
    {
        const size_t nTris = in.baked_tris.size();
        std::vector<LLHorizonFmt::HorizonVertex> rawVerts;
        std::vector<WeldKey> keys;
        rawVerts.reserve(nTris * 3u);
        keys.reserve(nTris * 3u);

        // 1. Drop downward-facing undersides of ground-hugging foundations/roads while keeping
        //    all authored vertex heights exact (never mutate per-triangle Z, which tears shared
        //    road vertices apart and flattens roadbed/asphalt layers into Z-fighting shingles).
        const uint8_t ownerTag = (uint8_t)(0x80u | ((in.chunk_y * LLHorizonFmt::kChunksPerSide + in.chunk_x) & 0x0Fu));
        for (size_t t = 0; t < nTris; ++t)
        {
            const LLHorizonFmt::BakedTri& bt = in.baked_tris[t];
            float p[3][3];
            float n[3][3];
            float tz[3];
            for (int k = 0; k < 3; ++k)
            {
                p[k][0] = (float)bt.v[k].px * (256.f / 65535.f);
                p[k][1] = (float)bt.v[k].py * (256.f / 65535.f);
                p[k][2] = in.mesh_z_base + (float)bt.v[k].pz * (kZSpan / 65535.f);
                decodeOct8(bt.v[k].oct_normal, n[k][0], n[k][1], n[k][2]);
                tz[k] = sampleTerrainHeight(in.terrain_heights, in.terrain_min_z, in.terrain_max_z, p[k][0], p[k][1]);
            }
            const float avgNz = (n[0][2] + n[1][2] + n[2][2]) * (1.f / 3.f);
            if (avgNz < -0.70f && p[0][2] <= tz[0] + 1.5f && p[1][2] <= tz[1] + 1.5f && p[2][2] <= tz[2] + 1.5f)
                continue;

            for (int k = 0; k < 3; ++k)
            {
                LLHorizonFmt::HorizonVertex hv = bt.v[k];
                hv.flags = ownerTag;
                if (hv.tile_id < LLHorizonFmt::kChunkMaxTiles)
                    hv.tile_id = chunkToRegionTile[hv.tile_id];
                else
                    hv.tile_id = 255u;

                rawVerts.push_back(hv);
                const bool hasTile = (hv.tile_id < LLHorizonFmt::kAtlasMaxTiles);
                keys.push_back({
                    hv.px, hv.py, hv.pz,
                    hv.oct_normal,
                    hasTile ? (int16_t)(hv.u >> 2) : (int16_t)0,
                    hasTile ? (int16_t)(hv.v >> 2) : (int16_t)0,
                    hv.tile_id,
                    hasTile ? (uint8_t)0u : (uint8_t)(hv.r >> 3u),
                    hasTile ? (uint8_t)0u : (uint8_t)(hv.g >> 3u),
                    hasTile ? (uint8_t)0u : (uint8_t)(hv.b >> 3u),
                    (uint8_t)(hv.em != 0u ? 1u : 0u),
                    0u
                });
            }
        }

        const size_t rawVertCount = rawVerts.size();
        if (rawVertCount >= 3u)
        {
            std::vector<uint32_t> remap(rawVertCount);
            const size_t nv = meshopt_generateVertexRemap(remap.data(), nullptr, rawVertCount,
                                                          keys.data(), rawVertCount, sizeof(WeldKey));

            std::vector<LLHorizonFmt::HorizonVertex> uniqueVerts(nv);
            meshopt_remapVertexBuffer(uniqueVerts.data(), rawVerts.data(), rawVertCount,
                                      sizeof(LLHorizonFmt::HorizonVertex), remap.data());

            std::vector<uint32_t> weldedIdx(rawVertCount);
            meshopt_remapIndexBuffer(weldedIdx.data(), nullptr, rawVertCount, remap.data());

            constexpr size_t kAttrCount = 11u;
            std::vector<float> posBuf(nv * 3u);
            std::vector<float> attrBuf(nv * kAttrCount);
            for (size_t i = 0; i < nv; ++i)
            {
                const LLHorizonFmt::HorizonVertex& hv = uniqueVerts[i];
                posBuf[i * 3 + 0] = (float)hv.px * (256.f / 65535.f);
                posBuf[i * 3 + 1] = (float)hv.py * (256.f / 65535.f);
                posBuf[i * 3 + 2] = in.mesh_z_base + (float)hv.pz * (kZSpan / 65535.f);
                float nx, ny, nz;
                decodeOct8(hv.oct_normal, nx, ny, nz);
                attrBuf[i * kAttrCount + 0] = nx;
                attrBuf[i * kAttrCount + 1] = ny;
                attrBuf[i * kAttrCount + 2] = nz;
                attrBuf[i * kAttrCount + 3] = (float)hv.r * (1.f / 255.f);
                attrBuf[i * kAttrCount + 4] = (float)hv.g * (1.f / 255.f);
                attrBuf[i * kAttrCount + 5] = (float)hv.b * (1.f / 255.f);
                float er, eg, eb;
                unpackRgbe(hv.er, hv.eg, hv.eb, hv.em, er, eg, eb);
                attrBuf[i * kAttrCount + 6] = std::clamp(er, 0.f, 4.f) * 0.25f;
                attrBuf[i * kAttrCount + 7] = std::clamp(eg, 0.f, 4.f) * 0.25f;
                attrBuf[i * kAttrCount + 8] = std::clamp(eb, 0.f, 4.f) * 0.25f;
                attrBuf[i * kAttrCount + 9]  = (float)hv.u * (1.f / 512.f);
                attrBuf[i * kAttrCount + 10] = (float)hv.v * (1.f / 512.f);
            }

            // Whole-component coplanar overlay separation: when an upward-facing surface (such as
            // an asphalt road strip over a grey concrete roadbed, or a tennis court over a flat roof)
            // sits 2 mm .. 35 cm directly above a wider upward-facing base slab, lift the overlay
            // component uniformly by +0.16 m so simplified chords on curved hills never interpenetrate.
            const size_t nWeldedTris = weldedIdx.size() / 3u;
            if (nWeldedTris >= 2u)
            {
                std::vector<uint32_t> compParent(nv);
                for (size_t i = 0; i < nv; ++i) compParent[i] = (uint32_t)i;
                auto findComp = [&](uint32_t x) {
                    while (compParent[x] != x) { compParent[x] = compParent[compParent[x]]; x = compParent[x]; }
                    return x;
                };
                auto uniteComp = [&](uint32_t a, uint32_t b) {
                    a = findComp(a); b = findComp(b);
                    if (a != b) compParent[b] = a;
                };
                for (size_t t = 0; t < nWeldedTris; ++t)
                {
                    uniteComp(weldedIdx[t * 3 + 0], weldedIdx[t * 3 + 1]);
                    uniteComp(weldedIdx[t * 3 + 1], weldedIdx[t * 3 + 2]);
                }

                std::unordered_map<uint32_t, uint32_t> rootToComp;
                    std::vector<uint32_t> vertComp(nv, 0u);
                    uint32_t nComps = 0u;
                    for (size_t i = 0; i < nv; ++i)
                    {
                        const uint32_t r = findComp((uint32_t)i);
                        auto ins = rootToComp.emplace(r, nComps);
                        if (ins.second) ++nComps;
                        vertComp[i] = ins.first->second;
                    }

                    // Carve the 129x129 3D terrain heightfield directly beneath ground-hugging
                    // upward road and plaza components (-0.80 m under the roadbed tapering across
                    // a 4.5 m shoulder apron) so coarse 4 m / 8 m Layer 1 terrain chords never
                    // poke through terraced hillside roads at shallow grazing camera angles.
                    if (res.terrain_heights.size() == (size_t)LLHorizonFmt::kHeightRes * LLHorizonFmt::kHeightRes &&
                        res.terrain_max_z > res.terrain_min_z + 1e-3f)
                    {
                        std::vector<float> cMinX(nComps,  1e30f), cMinY(nComps,  1e30f);
                        std::vector<float> cMaxX(nComps, -1e30f), cMaxY(nComps, -1e30f);
                        for (size_t i = 0; i < nv; ++i)
                        {
                            const uint32_t c = vertComp[i];
                            const float vx = posBuf[i * 3 + 0], vy = posBuf[i * 3 + 1];
                            cMinX[c] = (std::min)(cMinX[c], vx); cMaxX[c] = (std::max)(cMaxX[c], vx);
                            cMinY[c] = (std::min)(cMinY[c], vy); cMaxY[c] = (std::max)(cMaxY[c], vy);
                        }
                        std::vector<uint8_t> compCarves(nComps, 0u);
                        for (uint32_t c = 0; c < nComps; ++c)
                        {
                            if (std::hypot(cMaxX[c] - cMinX[c], cMaxY[c] - cMinY[c]) >= 4.5f)
                                compCarves[c] = 1u;
                        }

                        constexpr int kH = (int)LLHorizonFmt::kHeightRes; // 129
                        const float hSpan = res.terrain_max_z - res.terrain_min_z;
                        std::vector<float> origZ((size_t)kH * kH);
                        for (size_t idx = 0; idx < origZ.size(); ++idx)
                            origZ[idx] = res.terrain_min_z + ((float)res.terrain_heights[idx] * (1.f / 65535.f)) * hSpan;
                        std::vector<float> carvedZ = origZ;

                        constexpr float kApron = 4.5f;
                        bool anyCarved = false;
                        for (size_t t = 0; t < nWeldedTris; ++t)
                        {
                            const uint32_t i0 = weldedIdx[t * 3 + 0];
                            const uint32_t i1 = weldedIdx[t * 3 + 1];
                            const uint32_t i2 = weldedIdx[t * 3 + 2];
                            if (!compCarves[vertComp[i0]]) continue;
                            const float nzAvg = (attrBuf[i0 * kAttrCount + 2] + attrBuf[i1 * kAttrCount + 2] + attrBuf[i2 * kAttrCount + 2]) * (1.f / 3.f);
                            if (nzAvg < 0.55f) continue;

                            const float x0 = posBuf[i0 * 3 + 0], y0 = posBuf[i0 * 3 + 1], z0 = posBuf[i0 * 3 + 2];
                            const float x1 = posBuf[i1 * 3 + 0], y1 = posBuf[i1 * 3 + 1], z1 = posBuf[i1 * 3 + 2];
                            const float x2 = posBuf[i2 * 3 + 0], y2 = posBuf[i2 * 3 + 1], z2 = posBuf[i2 * 3 + 2];

                            const int ixLo = std::clamp((int)std::floor(((std::min)({x0, x1, x2}) - kApron) * 0.5f), 0, kH - 1);
                            const int ixHi = std::clamp((int)std::ceil (((std::max)({x0, x1, x2}) + kApron) * 0.5f), 0, kH - 1);
                            const int iyLo = std::clamp((int)std::floor(((std::min)({y0, y1, y2}) - kApron) * 0.5f), 0, kH - 1);
                            const int iyHi = std::clamp((int)std::ceil (((std::max)({y0, y1, y2}) + kApron) * 0.5f), 0, kH - 1);

                            for (int iy = iyLo; iy <= iyHi; ++iy)
                            {
                                const float wy = (float)iy * 2.f;
                                for (int ix = ixLo; ix <= ixHi; ++ix)
                                {
                                    const float wx = (float)ix * 2.f;
                                    const size_t hIdx = (size_t)iy * (size_t)kH + (size_t)ix;
                                    const float tz = origZ[hIdx];
                                    float d2 = 0.f, zRoad = z0;
                                    closestPointTri2D(wx, wy, x0, y0, z0, x1, y1, z1, x2, y2, z2, d2, zRoad);
                                    if (d2 > kApron * kApron) continue;
                                    // Skip deep underground tunnels; roofs/bridges > 0.8 m above tz
                                    // naturally produce zCap > tz so std::min is an exact no-op.
                                    if (zRoad < tz - 3.5f) continue;

                                    const float d = std::sqrt(d2);
                                    const float u = std::clamp((d - 1.2f) * (1.f / (kApron - 1.2f)), 0.f, 1.f);
                                    const float s = u * u * (3.f - 2.f * u);
                                    const float zCap = (zRoad - 0.80f) + s * 1.25f;
                                    if (zCap < carvedZ[hIdx])
                                    {
                                        carvedZ[hIdx] = zCap;
                                        anyCarved = true;
                                    }
                                }
                            }
                        }

                        if (anyCarved)
                        {
                            const float invSpan = 65535.f / hSpan;
                            for (size_t idx = 0; idx < carvedZ.size(); ++idx)
                            {
                                const float q = std::clamp((carvedZ[idx] - res.terrain_min_z) * invSpan, 0.f, 65535.f);
                                res.terrain_heights[idx] = (uint16_t)(q + 0.5f);
                            }
                        }
                    }

                if (nComps >= 2u)
                {
                    constexpr int kGridN = 192; // 96 m x 96 m (0.5 m cells) covering chunk + 16 m margin
                    const float gx0 = (float)in.chunk_x * 64.f - 16.f;
                    const float gy0 = (float)in.chunk_y * 64.f - 16.f;
                    struct CellLayer { uint32_t comp = UINT32_MAX; float z = -1e30f; };
                    struct CellPair  { CellLayer s[3]; };
                    std::vector<CellPair> grid((size_t)kGridN * kGridN);
                    std::vector<float> compUpArea(nComps, 0.f);

                    for (size_t t = 0; t < nWeldedTris; ++t)
                    {
                        const uint32_t i0 = weldedIdx[t * 3 + 0];
                        const uint32_t i1 = weldedIdx[t * 3 + 1];
                        const uint32_t i2 = weldedIdx[t * 3 + 2];
                        const float nzAvg = (attrBuf[i0 * kAttrCount + 2] + attrBuf[i1 * kAttrCount + 2] + attrBuf[i2 * kAttrCount + 2]) * (1.f / 3.f);
                        if (nzAvg < 0.60f) continue;

                        const float x0 = posBuf[i0 * 3 + 0], y0 = posBuf[i0 * 3 + 1], z0 = posBuf[i0 * 3 + 2];
                        const float x1 = posBuf[i1 * 3 + 0], y1 = posBuf[i1 * 3 + 1], z1 = posBuf[i1 * 3 + 2];
                        const float x2 = posBuf[i2 * 3 + 0], y2 = posBuf[i2 * 3 + 1], z2 = posBuf[i2 * 3 + 2];
                        const float det = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
                        const float area2D = 0.5f * std::fabs(det);
                        if (area2D < 0.01f) continue;

                        const uint32_t cid = vertComp[i0];
                        compUpArea[cid] += area2D;

                        const int ixLo = std::clamp((int)std::floor(((std::min)({x0, x1, x2}) - gx0) * 2.f), 0, kGridN - 1);
                        const int ixHi = std::clamp((int)std::floor(((std::max)({x0, x1, x2}) - gx0) * 2.f), 0, kGridN - 1);
                        const int iyLo = std::clamp((int)std::floor(((std::min)({y0, y1, y2}) - gy0) * 2.f), 0, kGridN - 1);
                        const int iyHi = std::clamp((int)std::floor(((std::max)({y0, y1, y2}) - gy0) * 2.f), 0, kGridN - 1);
                        const float invDet = 1.f / det;

                        for (int iy = iyLo; iy <= iyHi; ++iy)
                        {
                            const float py = gy0 + ((float)iy + 0.5f) * 0.5f;
                            for (int ix = ixLo; ix <= ixHi; ++ix)
                            {
                                const float px = gx0 + ((float)ix + 0.5f) * 0.5f;
                                const float w1 = ((px - x0) * (y2 - y0) - (x2 - x0) * (py - y0)) * invDet;
                                const float w2 = ((x1 - x0) * (py - y0) - (px - x0) * (y1 - y0)) * invDet;
                                const float w0 = 1.f - w1 - w2;
                                if (w0 < -0.05f || w1 < -0.05f || w2 < -0.05f) continue;
                                const float z = w0 * z0 + w1 * z1 + w2 * z2;

                                CellPair& cell = grid[(size_t)iy * kGridN + ix];
                                bool updated = false;
                                for (int k = 0; k < 3; ++k)
                                {
                                    if (cell.s[k].comp == cid)
                                    {
                                        cell.s[k].z = (std::max)(cell.s[k].z, z);
                                        updated = true;
                                        break;
                                    }
                                }
                                if (!updated)
                                {
                                    for (int k = 0; k < 3; ++k)
                                    {
                                        if (cell.s[k].comp == UINT32_MAX)
                                        {
                                            cell.s[k] = {cid, z};
                                            break;
                                        }
                                    }
                                }
                            }
                        }
                    }

                    std::vector<float> covArea(nComps, 0.f);
                    std::vector<uint32_t> baseComp(nComps, UINT32_MAX);
                    for (size_t t = 0; t < nWeldedTris; ++t)
                    {
                        const uint32_t i0 = weldedIdx[t * 3 + 0];
                        const uint32_t i1 = weldedIdx[t * 3 + 1];
                        const uint32_t i2 = weldedIdx[t * 3 + 2];
                        const float nzAvg = (attrBuf[i0 * kAttrCount + 2] + attrBuf[i1 * kAttrCount + 2] + attrBuf[i2 * kAttrCount + 2]) * (1.f / 3.f);
                        if (nzAvg < 0.60f) continue;

                        const float cx = (posBuf[i0 * 3 + 0] + posBuf[i1 * 3 + 0] + posBuf[i2 * 3 + 0]) * (1.f / 3.f);
                        const float cy = (posBuf[i0 * 3 + 1] + posBuf[i1 * 3 + 1] + posBuf[i2 * 3 + 1]) * (1.f / 3.f);
                        const float cz = (posBuf[i0 * 3 + 2] + posBuf[i1 * 3 + 2] + posBuf[i2 * 3 + 2]) * (1.f / 3.f);
                        const int ix = (int)std::floor((cx - gx0) * 2.f);
                        const int iy = (int)std::floor((cy - gy0) * 2.f);
                        if (ix < 0 || ix >= kGridN || iy < 0 || iy >= kGridN) continue;

                        const float det = (posBuf[i1 * 3 + 0] - posBuf[i0 * 3 + 0]) * (posBuf[i2 * 3 + 1] - posBuf[i0 * 3 + 1])
                                        - (posBuf[i2 * 3 + 0] - posBuf[i0 * 3 + 0]) * (posBuf[i1 * 3 + 1] - posBuf[i0 * 3 + 1]);
                        const float area2D = 0.5f * std::fabs(det);
                        const uint32_t cid = vertComp[i0];
                        const CellPair& cell = grid[(size_t)iy * kGridN + ix];
                        for (int k = 0; k < 3; ++k)
                        {
                            if (cell.s[k].comp == UINT32_MAX || cell.s[k].comp == cid) continue;
                            const float dz = cz - cell.s[k].z;
                            const bool clearlyAbove = (dz > 0.004f && dz <= 0.42f);
                            const bool coplanarContained = (dz >= -0.016f && dz <= 0.004f) &&
                                                           (compUpArea[cell.s[k].comp] > compUpArea[cid] * 1.18f);
                            if (clearlyAbove || coplanarContained)
                            {
                                covArea[cid] += area2D;
                                baseComp[cid] = cell.s[k].comp;
                                break;
                            }
                        }
                    }

                    std::vector<uint8_t> overlayTier(nComps, 0u);
                    bool anyOverlay = false;
                    for (uint32_t c = 0; c < nComps; ++c)
                    {
                        if (compUpArea[c] >= 1.5f && covArea[c] >= 0.35f * compUpArea[c])
                        {
                            overlayTier[c] = 1u;
                            anyOverlay = true;
                        }
                    }
                    if (anyOverlay)
                    {
                        for (uint32_t c = 0; c < nComps; ++c)
                        {
                            if (overlayTier[c] == 1u && baseComp[c] < nComps && overlayTier[baseComp[c]] >= 1u)
                                overlayTier[c] = 2u;
                        }
                        for (size_t i = 0; i < nv; ++i)
                        {
                            const uint8_t tier = overlayTier[vertComp[i]];
                            if (tier > 0u)
                            {
                                const float newZ = posBuf[i * 3 + 2] + 0.22f * (float)tier;
                                posBuf[i * 3 + 2] = newZ;
                                const float qz = std::clamp(((newZ - in.mesh_z_base) / kZSpan) * 65535.f, 0.f, 65535.f);
                                uniqueVerts[i].pz = (uint16_t)(qz + 0.5f);
                            }
                        }
                    }
                }
            }

            const uint32_t lod0Budget = std::clamp(in.lod0_tri_budget, 3000u, 16000u);
            const uint32_t lod1Budget = (std::max)(1000u, (lod0Budget * 32u) / 100u);
            const uint32_t lod2Budget = (std::max)( 350u, (lod0Budget * 10u) / 100u);
            simplifyChunkLod(uniqueVerts, posBuf, attrBuf, weldedIdx, lod0Budget, 0.0018f, chunkVerts[0], chunkIdx[0]);
            simplifyChunkLod(uniqueVerts, posBuf, attrBuf, weldedIdx, lod1Budget, 0.0080f, chunkVerts[1], chunkIdx[1]);
            simplifyChunkLod(uniqueVerts, posBuf, attrBuf, weldedIdx, lod2Budget, 0.0280f, chunkVerts[2], chunkIdx[2]);
        }
    }

    // 5. Merge chunk into each LOD without touching previously baked chunks.
    //    Monotonic quality guard: when upgrading an already-baked partial chunk, never overwrite
    //    existing chunk geometry with a sparser transient capture (< 75% of previous triangle count).
    const uint8_t targetChunk = (uint8_t)(cidx & 0x0Fu);
    size_t prevChunkTris = 0u;
    if ((in.prev_chunk_mask & cbit) != 0u && !in.prev_lod_verts[0].empty() && in.prev_lod_indices[0].size() >= 3u)
    {
        const float cx0 = (float)in.chunk_x * 64.f, cx1 = cx0 + 64.f;
        const float cy0 = (float)in.chunk_y * 64.f, cy1 = cy0 + 64.f;
        const auto& pv = in.prev_lod_verts[0];
        const auto& pi = in.prev_lod_indices[0];
        for (size_t i = 0; i + 2 < pi.size(); i += 3)
        {
            const uint32_t i0 = pi[i], i1 = pi[i + 1], i2 = pi[i + 2];
            if (i0 >= pv.size() || i1 >= pv.size() || i2 >= pv.size()) continue;
            if ((pv[i0].flags & 0x80u) != 0u)
            {
                if ((pv[i0].flags & 0x0Fu) == targetChunk) ++prevChunkTris;
            }
            else
            {
                const float mx = ((float)pv[i0].px + (float)pv[i1].px + (float)pv[i2].px) * (256.f / (3.f * 65535.f));
                const float my = ((float)pv[i0].py + (float)pv[i1].py + (float)pv[i2].py) * (256.f / (3.f * 65535.f));
                if (mx >= cx0 && mx < cx1 && my >= cy0 && my < cy1) ++prevChunkTris;
            }
        }
    }
    const size_t newChunkTris = chunkIdx[0].size() / 3u;
    const bool keepPrevMesh = !in.force_replace && (prevChunkTris > 0u) && (newChunkTris * 4u < prevChunkTris * 3u);
    res.chunk_kept_tris = (uint32_t)(keepPrevMesh ? prevChunkTris : newChunkTris);

    bool anyMesh = false;
    for (uint32_t l = 0; l < LLHorizonFmt::kLodCount; ++l)
    {
        if (keepPrevMesh)
        {
            res.lod_verts[l]   = in.prev_lod_verts[l];
            res.lod_indices[l] = in.prev_lod_indices[l];
        }
        else
        {
            mergeChunkIntoLod(in.prev_lod_verts[l], in.prev_lod_indices[l],
                              chunkVerts[l], chunkIdx[l],
                              in.chunk_x, in.chunk_y,
                              res.lod_verts[l], res.lod_indices[l]);
        }
        if (!res.lod_indices[l].empty())
            anyMesh = true;
    }
    if (anyMesh)
        res.flags |= LLHorizonFmt::kFlagHasMesh;
    if (res.atlas_bc1.size() == LLHorizonFmt::kAtlasBc1Bytes && !res.tile_hashes.empty())
        res.flags |= LLHorizonFmt::kFlagHasAtlas;

    // 6. Cluster and merge foliage impostor cards for this chunk.
    size_t prevChunkFol = 0u;
    if ((in.prev_chunk_mask & cbit) != 0u && !in.prev_foliage.empty())
    {
        const float cx0 = (float)in.chunk_x * 64.f, cx1 = cx0 + 64.f;
        const float cy0 = (float)in.chunk_y * 64.f, cy1 = cy0 + 64.f;
        for (const auto& c : in.prev_foliage)
        {
            const float x = (float)c.cx * (256.f / 65535.f);
            const float y = (float)c.cy * (256.f / 65535.f);
            if (x >= cx0 && x < cx1 && y >= cy0 && y < cy1) ++prevChunkFol;
        }
    }
    const bool keepPrevFol = !in.force_replace && (prevChunkFol > 0u) && in.foliage_samples.empty();
    if (keepPrevFol)
        res.foliage = in.prev_foliage;
    else
        mergeChunkFoliage(in.prev_foliage, in.foliage_samples, in.chunk_x, in.chunk_y, in.mesh_z_base, kZSpan, res.foliage);
    if (!res.foliage.empty())
        res.flags |= LLHorizonFmt::kFlagHasFoliage;

    if (in.full_coverage && !keepPrevMesh && !keepPrevFol)
        res.chunk_mask |= (cbit << 16u);

    // 7. Serialize complete HorizonBlobV1 (kVersion = 1, optional BC1 atlas + foliage tail).
    const size_t hBytes = (size_t)LLHorizonFmt::kHeightRes * LLHorizonFmt::kHeightRes * sizeof(uint16_t);
    const size_t aBytes = (size_t)LLHorizonFmt::kAlbedoRes * LLHorizonFmt::kAlbedoRes * 4u;
    if (res.terrain_heights.size() * sizeof(uint16_t) == hBytes && res.terrain_albedo.size() == aBytes)
    {
        LLHorizonFmt::BlobHeader hdr{};
        hdr.magic         = LLHorizonFmt::kMagic;
        hdr.version       = LLHorizonFmt::kVersion;
        hdr.region_handle = res.region_handle;
        hdr.content_hash  = res.content_hash;
        hdr.terrain_min_z = res.terrain_min_z;
        hdr.terrain_max_z = res.terrain_max_z;
        hdr.water_height  = res.water_height;
        hdr.mesh_z_base   = res.mesh_z_base;
        hdr.flags         = res.flags;
        hdr.chunk_mask    = res.chunk_mask;
        hdr.height_res    = LLHorizonFmt::kHeightRes;
        hdr.albedo_res    = LLHorizonFmt::kAlbedoRes;

        size_t meshBytes = 0u;
        for (uint32_t l = 0; l < LLHorizonFmt::kLodCount; ++l)
        {
            hdr.lod_vert_count[l] = (uint32_t)res.lod_verts[l].size();
            hdr.lod_idx_count[l]  = (uint32_t)res.lod_indices[l].size();
            meshBytes += res.lod_verts[l].size() * sizeof(LLHorizonFmt::HorizonVertex);
            meshBytes += res.lod_indices[l].size() * sizeof(uint32_t);
        }

        const size_t atlasBytes = ((res.flags & LLHorizonFmt::kFlagHasAtlas) != 0u) ? LLHorizonFmt::kAtlasBc1Bytes : 0u;
        const size_t folBytes   = res.foliage.size() * sizeof(LLHorizonFmt::HorizonFoliageCard);
        hdr.reserved[0] = (atlasBytes > 0u) ? (uint32_t)res.tile_hashes.size() : 0u;
        hdr.reserved[1] = (uint32_t)res.foliage.size();
        hdr.reserved[2] = (uint32_t)sizeof(LLHorizonFmt::HorizonVertex);
        hdr.reserved[3] = (uint32_t)sizeof(uint32_t);

        res.serialized_blob.resize(sizeof(hdr) + hBytes + aBytes + meshBytes + atlasBytes + folBytes);
        uint8_t* dst = res.serialized_blob.data();
        std::memcpy(dst, &hdr, sizeof(hdr));                         dst += sizeof(hdr);
        std::memcpy(dst, res.terrain_heights.data(), hBytes);        dst += hBytes;
        std::memcpy(dst, res.terrain_albedo.data(),  aBytes);        dst += aBytes;
        for (uint32_t l = 0; l < LLHorizonFmt::kLodCount; ++l)
        {
            const size_t vb = res.lod_verts[l].size() * sizeof(LLHorizonFmt::HorizonVertex);
            const size_t ib = res.lod_indices[l].size() * sizeof(uint32_t);
            if (vb) { std::memcpy(dst, res.lod_verts[l].data(), vb); dst += vb; }
            if (ib) { std::memcpy(dst, res.lod_indices[l].data(), ib); dst += ib; }
        }
        if (atlasBytes > 0u)
        {
            std::memcpy(dst, res.atlas_bc1.data(), atlasBytes);
            dst += atlasBytes;
        }
        if (folBytes > 0u)
        {
            std::memcpy(dst, res.foliage.data(), folBytes);
            dst += folBytes;
        }
    }

    return res;
}
} // namespace LLHorizonMesh
