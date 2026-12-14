/**
 * @file llcleanhorizonvk.cpp
 * @brief Distant horizon region LODs and directional adaptive horizon fog.
 *
 * Phase 1: 32x32 live + horizon coverage mask and 64-bin azimuthal DDA fog.
 * Phase 2: SLCacheStore Kind::HORIZON persistence and Layer 1 terrain/water pass.
 * Phase 3: 64 m chunk GPU 3-axis raster voxelizer (0.5 m XY x 1.0 m Z, 6-face albedo).
 * Phase 4: Worker Surface Nets + sky AO + meshoptimizer 3-LOD pyramid + Layer 2 mesh
 *          arena rendering + amortized 2048x2048 D16 distant sun/moon shadow map.
 */
#include "linden_common.h"

#include "llcleanhorizonvk.h"
#include "vk_pipeline.h"
#include "vk_world_shaders_spv.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#if defined(LL_HAS_CLEAN_PIPELINE)
#  include "v4coloru.h"
#  include "llagent.h"
#  include "llcachestore.h"
#  include "llcleaningest.h"
#  include "llfloaterreg.h"
#  include "llframetimer.h"
#  include "llregionhandle.h"
#  include "llsurface.h"
#  include "llviewercamera.h"
#  include "llviewercontrol.h"
#  include "llviewernetwork.h"
#  include "llviewerregion.h"
#  include "llvocache.h"
#  include "llworld.h"
#  include "slbench.h"
#  include "slcachestore.h"
#endif

namespace
{
    constexpr float kRegionMeters      = 256.f;
    constexpr float kInvRegionMeters   = 1.f / kRegionMeters;
    constexpr float kPi                = 3.14159265359f;
    constexpr float kTwoPi             = 6.28318530718f;
    constexpr float kMinAdaptiveFloor  = 192.f;
    constexpr float kExposedEdgeWidthM = 40.f;

    constexpr size_t kHeightBytes  = (size_t)LLHorizonFmt::kHeightRes * LLHorizonFmt::kHeightRes * sizeof(uint16_t);
    constexpr size_t kAlbedoBytes  = (size_t)LLHorizonFmt::kAlbedoRes * LLHorizonFmt::kAlbedoRes * 4u;
    constexpr size_t kAtlasBytes   = (size_t)LLHorizonFmt::kAtlasBc1Bytes;
    constexpr size_t kUploadStride = ((kHeightBytes + kAlbedoBytes + kAtlasBytes + 255u) & ~size_t(255u));

    constexpr VkDeviceSize kTerrCmdsOff         = 0u;
    constexpr VkDeviceSize kTerrCmdsBytes       = (VkDeviceSize)LLHorizonFmt::kMaxRegions * 20u;
    constexpr VkDeviceSize kMeshCmdsOff         = (kTerrCmdsBytes + 15u) & ~VkDeviceSize(15u);
    constexpr VkDeviceSize kMeshCmdsBytes       = (VkDeviceSize)LLHorizonFmt::kMaxRegions * 20u;
    constexpr VkDeviceSize kFolCmdsOff          = (kMeshCmdsOff + kMeshCmdsBytes + 15u) & ~VkDeviceSize(15u);
    constexpr VkDeviceSize kFolCmdsBytes        = (VkDeviceSize)LLHorizonFmt::kMaxRegions * 16u;
    constexpr VkDeviceSize kIndirectCountersOff = (kFolCmdsOff + kFolCmdsBytes + 15u) & ~VkDeviceSize(15u);
    constexpr VkDeviceSize kIndirectTotalBytes  = kIndirectCountersOff + 16u;

    constexpr VkDeviceSize kVoxCmdsBytes        = (VkDeviceSize)LLHorizonFmt::kHarvestMaxJobs * sizeof(LLHorizonFmt::HarvestJob);
    constexpr VkDeviceSize kVoxCounterOff       = (kVoxCmdsBytes + 255u) & ~VkDeviceSize(255u);
    constexpr VkDeviceSize kVoxCmdBufBytes      = kVoxCounterOff + 32u;

    constexpr VkDeviceSize kVoxCompactDataBytes = (VkDeviceSize)LLHorizonFmt::kHarvestMaxTris * sizeof(LLHorizonFmt::BakedTri);
    constexpr VkDeviceSize kVoxCompactCntOff    = (kVoxCompactDataBytes + 255u) & ~VkDeviceSize(255u);
    constexpr VkDeviceSize kVoxTileEntriesOff   = (kVoxCompactCntOff + 256u);
    constexpr VkDeviceSize kVoxTileEntriesBytes = (VkDeviceSize)LLHorizonFmt::kChunkMaxTiles * sizeof(LLHorizonFmt::ChunkTileEntry);
    constexpr VkDeviceSize kVoxTilePixelsOff    = (kVoxTileEntriesOff + kVoxTileEntriesBytes + 255u) & ~VkDeviceSize(255u);
    constexpr VkDeviceSize kVoxTilePixelsBytes  = (VkDeviceSize)LLHorizonFmt::kChunkMaxTiles * 32u * 32u * sizeof(uint32_t);
    constexpr VkDeviceSize kVoxFoliageOff       = (kVoxTilePixelsOff + kVoxTilePixelsBytes + 255u) & ~VkDeviceSize(255u);
    constexpr VkDeviceSize kVoxFoliageBytes     = (VkDeviceSize)LLHorizonFmt::kHarvestMaxFoliage * sizeof(LLHorizonFmt::FoliageSample);
    constexpr VkDeviceSize kVoxCompactBufBytes  = kVoxFoliageOff + kVoxFoliageBytes;

    constexpr uint32_t kFolMaskMips = 4u;
    constexpr size_t   kFolMaskTotalBytes =
        (256u * 256u + 128u * 128u + 64u * 64u + 32u * 32u) * 2u; // R8G8_UNORM = 174080 B

    inline float hash2f(int x, int y, int seed) noexcept
    {
        uint32_t n = (uint32_t)(x * 374761393 + y * 668265263 + seed * 1442695041);
        n = (n ^ (n >> 13u)) * 1274126177u;
        return (float)((n ^ (n >> 16u)) & 0xFFFFu) * (1.f / 65535.f);
    }

    float valueNoise2(float x, float y, int seed) noexcept
    {
        const int ix = (int)std::floor(x);
        const int iy = (int)std::floor(y);
        const float fx = x - (float)ix;
        const float fy = y - (float)iy;
        const float ux = fx * fx * (3.f - 2.f * fx);
        const float uy = fy * fy * (3.f - 2.f * fy);
        const float a = hash2f(ix,     iy,     seed);
        const float b = hash2f(ix + 1, iy,     seed);
        const float c = hash2f(ix,     iy + 1, seed);
        const float d = hash2f(ix + 1, iy + 1, seed);
        return (a + (b - a) * ux) + ((c + (d - c) * ux) - (a + (b - a) * ux)) * uy;
    }

    float fbm2(float x, float y, int seed) noexcept
    {
        return valueNoise2(x, y, seed) * 0.52f
             + valueNoise2(x * 2.13f, y * 2.13f, seed + 17) * 0.30f
             + valueNoise2(x * 4.37f, y * 4.37f, seed + 41) * 0.18f;
    }

    // Generates the 256x256 R8G8_UNORM 2x2 shared foliage silhouette + clump-shading atlas (4 mips):
    //   (0,0) broadleaf crown, (1,0) conifer/spruce, (0,1) bush/hedge, (1,1) columnar cypress.
    void generateFoliageMaskRg8(uint8_t* dst)
    {
        std::vector<uint8_t> mip0(256u * 256u * 2u, 0u);
        for (int ty = 0; ty < 2; ++ty)
        {
            for (int tx = 0; tx < 2; ++tx)
            {
                const int kind = ty * 2 + tx;
                for (int y = 0; y < 128; ++y)
                {
                    for (int x = 0; x < 128; ++x)
                    {
                        const float u = ((float)x + 0.5f) / 128.f;
                        const float v = ((float)y + 0.5f) / 128.f; // 0 = top, 1 = bottom
                        const float nx = (u - 0.5f) * 2.f;
                        const float ny = (v - 0.5f) * 2.f;

                        const float nBig  = fbm2(u * 6.5f, v * 6.5f, 101 + kind * 37);
                        const float nFine = fbm2(u * 17.0f, v * 17.0f, 307 + kind * 53);
                        float density = 0.f;

                        if (kind == 0) // Broadleaf multi-lobe crown
                        {
                            const float lobes[5][3] = {
                                { 0.00f, -0.05f, 0.72f},
                                {-0.38f,  0.10f, 0.48f},
                                { 0.38f,  0.08f, 0.48f},
                                {-0.22f, -0.34f, 0.44f},
                                { 0.24f, -0.32f, 0.44f}
                            };
                            float dMin = 1e9f;
                            for (int k = 0; k < 5; ++k)
                            {
                                const float dx = nx - lobes[k][0];
                                const float dy = ny - lobes[k][1];
                                const float d = std::sqrt(dx * dx + dy * dy) / lobes[k][2];
                                if (d < dMin) dMin = d;
                            }
                            density = 1.18f - dMin + (nBig - 0.5f) * 0.42f + (nFine - 0.5f) * 0.30f;
                            if (v > 0.88f) density -= (v - 0.88f) * 5.0f;
                        }
                        else if (kind == 1) // Conifer / spruce tiered silhouette
                        {
                            const float tierWave = 0.14f * std::sin(v * 34.f) + 0.08f * std::cos(v * 68.f);
                            const float halfW = std::clamp(0.06f + v * 0.78f + tierWave * v, 0.04f, 0.92f);
                            const float ax = std::fabs(nx) / halfW;
                            density = 1.12f - ax + (nBig - 0.5f) * 0.36f + (nFine - 0.5f) * 0.34f;
                            if (v < 0.06f) density -= (0.06f - v) * 8.0f;
                            if (v > 0.92f) density -= (v - 0.92f) * 8.0f;
                        }
                        else if (kind == 2) // Low rounded bush / hedge
                        {
                            const float lobes[4][3] = {
                                {-0.42f, 0.18f, 0.50f},
                                { 0.00f, 0.05f, 0.62f},
                                { 0.42f, 0.18f, 0.50f},
                                { 0.00f, 0.25f, 0.72f}
                            };
                            float dMin = 1e9f;
                            for (int k = 0; k < 4; ++k)
                            {
                                const float dx = nx - lobes[k][0];
                                const float dy = (ny - lobes[k][1]) * 1.15f;
                                const float d = std::sqrt(dx * dx + dy * dy) / lobes[k][2];
                                if (d < dMin) dMin = d;
                            }
                            density = 1.16f - dMin + (nBig - 0.5f) * 0.40f + (nFine - 0.5f) * 0.32f;
                            if (v > 0.90f) density -= (v - 0.90f) * 6.0f;
                        }
                        else // Columnar cypress / tall narrow tree
                        {
                            const float halfW = 0.48f * std::sin(std::clamp(v, 0.f, 1.f) * kPi * 0.92f + 0.08f);
                            const float ax = std::fabs(nx) / (std::max)(halfW, 0.06f);
                            density = 1.14f - ax + (nBig - 0.5f) * 0.35f + (nFine - 0.5f) * 0.28f;
                        }

                        const float edge = (std::min)((std::min)(u, 1.f - u), (std::min)(v, 1.f - v));
                        if (edge < 0.04f) density *= edge / 0.04f;

                        const float alpha = std::clamp(density, 0.f, 1.f);
                        const float shade = std::clamp(0.35f + 0.45f * (1.f - v) + 0.40f * (nBig - 0.4f) + 0.20f * (nFine - 0.5f), 0.15f, 1.f);
                        const size_t idx = ((size_t)(ty * 128 + y) * 256u + (size_t)(tx * 128 + x)) * 2u;
                        mip0[idx + 0u] = (uint8_t)std::clamp((int)std::lround(alpha * 255.f), 0, 255);
                        mip0[idx + 1u] = (uint8_t)std::clamp((int)std::lround(shade * 255.f), 0, 255);
                    }
                }
            }
        }

        size_t off = 0u;
        std::memcpy(dst + off, mip0.data(), mip0.size());
        off += mip0.size();
        std::vector<uint8_t> cur = std::move(mip0);
        uint32_t w = 256u;
        for (uint32_t m = 1u; m < kFolMaskMips; ++m)
        {
            const uint32_t nw = w >> 1u;
            std::vector<uint8_t> nxt((size_t)nw * nw * 2u);
            for (uint32_t y = 0u; y < nw; ++y)
            {
                for (uint32_t x = 0u; x < nw; ++x)
                {
                    const size_t i00 = ((size_t)(y * 2u + 0u) * w + (x * 2u + 0u)) * 2u;
                    const size_t i10 = ((size_t)(y * 2u + 0u) * w + (x * 2u + 1u)) * 2u;
                    const size_t i01 = ((size_t)(y * 2u + 1u) * w + (x * 2u + 0u)) * 2u;
                    const size_t i11 = ((size_t)(y * 2u + 1u) * w + (x * 2u + 1u)) * 2u;
                    const uint32_t aSum = (uint32_t)cur[i00] + cur[i10] + cur[i01] + cur[i11];
                    const uint32_t gSum = (uint32_t)cur[i00 + 1] + cur[i10 + 1] + cur[i01 + 1] + cur[i11 + 1];
                    const uint32_t aOut = (std::min)(255u, (aSum * 11u + 20u) / 40u);
                    const uint32_t gOut = (gSum + 2u) >> 2u;
                    const size_t di = ((size_t)y * nw + x) * 2u;
                    nxt[di + 0u] = (uint8_t)aOut;
                    nxt[di + 1u] = (uint8_t)gOut;
                }
            }
            std::memcpy(dst + off, nxt.data(), nxt.size());
            off += nxt.size();
            cur.swap(nxt);
            w = nw;
        }
    }

    VkShaderModule horizonModule(VkDevice dev, const uint32_t* code, size_t bytes, const char* name)
    {
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize = bytes;
        ci.pCode    = code;
        VkShaderModule m = VK_NULL_HANDLE;
        if (vkCreateShaderModule(dev, &ci, nullptr, &m) != VK_SUCCESS)
            return VK_NULL_HANDLE;
        vkNoteShaderModule(m, code, bytes, name);
        return m;
    }

    inline bool gridGet(const uint32_t grid[8][4], int cx, int cy) noexcept
    {
        if (cx < 0 || cx >= (int)LLCleanHorizonVK::kGridDim ||
            cy < 0 || cy >= (int)LLCleanHorizonVK::kGridDim)
            return false;
        const uint32_t bit = (uint32_t)(cy * (int)LLCleanHorizonVK::kGridDim + cx);
        const uint32_t word = bit >> 5u;
        return (grid[word >> 2u][word & 3u] & (1u << (bit & 31u))) != 0u;
    }

    inline void gridSet(uint32_t grid[8][4], int cx, int cy) noexcept
    {
        if (cx < 0 || cx >= (int)LLCleanHorizonVK::kGridDim ||
            cy < 0 || cy >= (int)LLCleanHorizonVK::kGridDim)
            return;
        const uint32_t bit = (uint32_t)(cy * (int)LLCleanHorizonVK::kGridDim + cx);
        const uint32_t word = bit >> 5u;
        grid[word >> 2u][word & 3u] |= (1u << (bit & 31u));
    }

    float marchCoverageEdgeMeters(const uint32_t live_grid[8][4],
                                  const uint32_t horizon_grid[8][4],
                                  float gx, float gy,
                                  float dx, float dy,
                                  float render_far_m,
                                  float max_dist_m) noexcept
    {
        const float max_cells = max_dist_m * kInvRegionMeters;
        const float live_cells = render_far_m * kInvRegionMeters;
        int cx = (int)std::floor(gx);
        int cy = (int)std::floor(gy);
        if (!gridGet(live_grid, cx, cy) && !gridGet(horizon_grid, cx, cy))
            return 0.f;

        const int step_x = (dx >= 0.f) ? 1 : -1;
        const int step_y = (dy >= 0.f) ? 1 : -1;

        const float adx = std::fabs(dx);
        const float ady = std::fabs(dy);
        const float t_delta_x = (adx > 1e-6f) ? (1.f / adx) : 1e30f;
        const float t_delta_y = (ady > 1e-6f) ? (1.f / ady) : 1e30f;

        float t_max_x = (adx > 1e-6f)
            ? (((dx >= 0.f) ? ((float)(cx + 1) - gx) : (gx - (float)cx)) * t_delta_x)
            : 1e30f;
        float t_max_y = (ady > 1e-6f)
            ? (((dy >= 0.f) ? ((float)(cy + 1) - gy) : (gy - (float)cy)) * t_delta_y)
            : 1e30f;

        float t = 0.f;
        for (int iter = 0; iter < 64; ++iter)
        {
            const float t_next = (t_max_x < t_max_y) ? t_max_x : t_max_y;
            if (t < live_cells && t_next >= live_cells && !gridGet(horizon_grid, cx, cy))
                return render_far_m;

            if (t_max_x < t_max_y)
            {
                t = t_max_x;
                t_max_x += t_delta_x;
                cx += step_x;
            }
            else
            {
                t = t_max_y;
                t_max_y += t_delta_y;
                cy += step_y;
            }
            if (t >= max_cells)
                return max_dist_m;
            const bool covered = (t < live_cells)
                ? (gridGet(live_grid, cx, cy) || gridGet(horizon_grid, cx, cy))
                : gridGet(horizon_grid, cx, cy);
            if (!covered)
                return t * kRegionMeters;
        }
        return max_dist_m;
    }

    void appendGridIndices(std::vector<uint16_t>& out, uint32_t quads, uint32_t baseVert)
    {
        const uint32_t side = quads + 1u;
        for (uint32_t y = 0; y < quads; ++y)
        {
            for (uint32_t x = 0; x < quads; ++x)
            {
                const uint16_t v00 = (uint16_t)(baseVert + y * side + x);
                const uint16_t v10 = (uint16_t)(baseVert + y * side + x + 1u);
                const uint16_t v01 = (uint16_t)(baseVert + (y + 1u) * side + x);
                const uint16_t v11 = (uint16_t)(baseVert + (y + 1u) * side + x + 1u);
                out.push_back(v00); out.push_back(v10); out.push_back(v11);
                out.push_back(v00); out.push_back(v11); out.push_back(v01);
            }
        }
        // 4-edge outward-facing vertical perimeter skirts (seal sim-border cliffs & LOD transitions).
        const uint32_t skirtBase = baseVert + side * side;
        for (uint32_t k = 0; k < quads; ++k)
        {
            // South edge (y = 0, outward -Y)
            const uint16_t t0 = (uint16_t)(baseVert + k);
            const uint16_t t1 = (uint16_t)(baseVert + k + 1u);
            const uint16_t b0 = (uint16_t)(skirtBase + 0u * side + k);
            const uint16_t b1 = (uint16_t)(skirtBase + 0u * side + k + 1u);
            out.push_back(t0); out.push_back(b0); out.push_back(b1);
            out.push_back(t0); out.push_back(b1); out.push_back(t1);
        }
        for (uint32_t k = 0; k < quads; ++k)
        {
            // North edge (y = side - 1, outward +Y)
            const uint16_t t0 = (uint16_t)(baseVert + (side - 1u) * side + k);
            const uint16_t t1 = (uint16_t)(baseVert + (side - 1u) * side + k + 1u);
            const uint16_t b0 = (uint16_t)(skirtBase + 1u * side + k);
            const uint16_t b1 = (uint16_t)(skirtBase + 1u * side + k + 1u);
            out.push_back(t0); out.push_back(t1); out.push_back(b1);
            out.push_back(t0); out.push_back(b1); out.push_back(b0);
        }
        for (uint32_t k = 0; k < quads; ++k)
        {
            // West edge (x = 0, outward -X)
            const uint16_t t0 = (uint16_t)(baseVert + k * side);
            const uint16_t t1 = (uint16_t)(baseVert + (k + 1u) * side);
            const uint16_t b0 = (uint16_t)(skirtBase + 2u * side + k);
            const uint16_t b1 = (uint16_t)(skirtBase + 2u * side + k + 1u);
            out.push_back(t0); out.push_back(t1); out.push_back(b1);
            out.push_back(t0); out.push_back(b1); out.push_back(b0);
        }
        for (uint32_t k = 0; k < quads; ++k)
        {
            // East edge (x = side - 1, outward +X)
            const uint16_t t0 = (uint16_t)(baseVert + k * side + (side - 1u));
            const uint16_t t1 = (uint16_t)(baseVert + (k + 1u) * side + (side - 1u));
            const uint16_t b0 = (uint16_t)(skirtBase + 3u * side + k);
            const uint16_t b1 = (uint16_t)(skirtBase + 3u * side + k + 1u);
            out.push_back(t0); out.push_back(b0); out.push_back(b1);
            out.push_back(t0); out.push_back(b1); out.push_back(t1);
        }
    }

    // Build texel-snapped orthographic light view-projection covering span_m x span_m around center_xy.
    void buildOrthoShadowVP(const float sun_dir[3], const float center_xy[2], float span_m,
                            uint32_t res, float out_vp[16]) noexcept
    {
        float lx = sun_dir[0], ly = sun_dir[1], lz = sun_dir[2];
        const float llen = std::sqrt(lx * lx + ly * ly + lz * lz);
        if (llen > 1e-4f) { lx /= llen; ly /= llen; lz /= llen; }
        else { lx = 0.f; ly = 0.f; lz = 1.f; }
        if (lz < 0.08f)
        {
            lz = 0.08f;
            const float n = std::sqrt(lx * lx + ly * ly + lz * lz);
            lx /= n; ly /= n; lz /= n;
        }

        // Light forward = -sun_dir (looking from sun toward ground).
        const float fx = -lx, fy = -ly, fz = -lz;
        float upx = 0.f, upy = 0.f, upz = 1.f;
        if (std::fabs(fz) > 0.95f) { upx = 0.f; upy = 1.f; upz = 0.f; }

        // right = normalize(cross(fwd, up))
        float rx = fy * upz - fz * upy;
        float ry = fz * upx - fx * upz;
        float rz = fx * upy - fy * upx;
        const float rlen = std::sqrt(rx * rx + ry * ry + rz * rz);
        rx /= rlen; ry /= rlen; rz /= rlen;

        // true_up = cross(right, fwd)
        const float ux = ry * fz - rz * fy;
        const float uy = rz * fx - rx * fz;
        const float uz = rx * fy - ry * fx;

        // Snap center in light space to whole texel increments so shadows do not shimmer when moving.
        const float texel = span_m / (float)res;
        const float cx = center_xy[0], cy = center_xy[1], cz = 64.f;
        const float lx_c = std::floor((rx * cx + ry * cy + rz * cz) / texel) * texel;
        const float ly_c = std::floor((ux * cx + uy * cy + uz * cz) / texel) * texel;
        const float lz_c = fx * cx + fy * cy + fz * cz;

        const float invHalf = 2.f / span_m;
        constexpr float kDepthSpan = 2048.f;
        const float invDepth = 1.f / kDepthSpan;
        const float zNear = lz_c - kDepthSpan * 0.5f;

        // Column-major ortho VP mapping world -> Vulkan clip [-1,1]^2 x [0,1] (Y-flipped).
        out_vp[0]  =  rx * invHalf;
        out_vp[1]  = -ux * invHalf;
        out_vp[2]  =  fx * invDepth;
        out_vp[3]  =  0.f;

        out_vp[4]  =  ry * invHalf;
        out_vp[5]  = -uy * invHalf;
        out_vp[6]  =  fy * invDepth;
        out_vp[7]  =  0.f;

        out_vp[8]  =  rz * invHalf;
        out_vp[9]  = -uz * invHalf;
        out_vp[10] =  fz * invDepth;
        out_vp[11] =  0.f;

        out_vp[12] = -lx_c * invHalf;
        out_vp[13] =  ly_c * invHalf;
        out_vp[14] = -zNear * invDepth;
        out_vp[15] =  1.f;
    }

    void horizonMeshVI(GraphicsPipelineDesc& d, bool posOnly)
    {
        d.bindings.assign(1, VkVertexInputBindingDescription{0, sizeof(LLHorizonFmt::HorizonVertex), VK_VERTEX_INPUT_RATE_VERTEX});
        if (posOnly)
        {
            d.attributes = {{0, 0, VK_FORMAT_R16G16B16A16_UINT, 0u}};
        }
        else
        {
            d.attributes = {
                {0, 0, VK_FORMAT_R16G16B16A16_UINT, 0u},
                {1, 0, VK_FORMAT_R8G8B8A8_UNORM,    8u},
                {2, 0, VK_FORMAT_R8G8B8A8_UINT,    12u},
                {3, 0, VK_FORMAT_R16G16_SINT,      16u},
                {4, 0, VK_FORMAT_R8G8B8A8_UINT,    20u},
            };
        }
    }
}

void LLCleanHorizonVK::SpanAllocator::reset(uint32_t cap)
{
    capacity = cap;
    free_list.clear();
    if (cap > 0u)
        free_list.push_back({0u, cap});
}

bool LLCleanHorizonVK::SpanAllocator::alloc(uint32_t count, Span& out)
{
    out = {0u, 0u};
    if (count == 0u)
        return true;
    for (size_t i = 0; i < free_list.size(); ++i)
    {
        if (free_list[i].count >= count)
        {
            out = {free_list[i].offset, count};
            if (free_list[i].count == count)
                free_list.erase(free_list.begin() + (ptrdiff_t)i);
            else
            {
                free_list[i].offset += count;
                free_list[i].count  -= count;
            }
            return true;
        }
    }
    return false;
}

void LLCleanHorizonVK::SpanAllocator::free(Span s)
{
    if (s.count == 0u)
        return;
    free_list.push_back(s);
    std::sort(free_list.begin(), free_list.end(),
              [](const Span& a, const Span& b) { return a.offset < b.offset; });
    size_t w = 0;
    for (size_t i = 0; i < free_list.size(); ++i)
    {
        if (w > 0 && free_list[w - 1].offset + free_list[w - 1].count == free_list[i].offset)
            free_list[w - 1].count += free_list[i].count;
        else
            free_list[w++] = free_list[i];
    }
    free_list.resize(w);
}

void LLCleanHorizonVK::init(VkDeviceContext* ctx,
                            VkDescriptorSetLayout dslDraw0,
                            VkDescriptorSetLayout dslDraw1,
                            VkFormat hdrFmt,
                            VkFormat glowFmt,
                            VkFormat depthFmt,
                            VkFormat motionFmt,
                            bool fsrAttachment)
{
    mCtx           = ctx;
    mDslDraw0      = dslDraw0;
    mDslDraw1      = dslDraw1;
    mHdrFormat     = hdrFmt;
    mGlowFormat    = glowFmt;
    mDepthFormat   = depthFmt;
    mMotionFormat  = motionFmt;
    mFsrAttachment = fsrAttachment;
    mGpuFailed     = false;
}

void LLCleanHorizonVK::destroy()
{
    if (mMeshWorker.joinable())
        mMeshWorker.join();
    mMeshWorkerBusy.store(false);
    {
        std::lock_guard<std::mutex> lk(mMeshResultMtx);
        mMeshResultReady = false;
        mMeshResult = LLHorizonMesh::RegionMeshResult{};
    }
#if defined(LL_HAS_CLEAN_PIPELINE)
    for (auto& e : mAsyncReads)
    {
        delete static_cast<LLCache::Ticket<LLCache::ReadResult>*>(e.ticket);
    }
#endif
    mAsyncReads.clear();
    mInFlightReads.clear();
    mPendingUploads.clear();
    mCapPending = PendingCapture{};
    mVoxPending = PendingVoxelBake{};
    releaseVoxGpu();
    releaseGpu();
    mVertAlloc.reset(0u);
    mIdxAlloc.reset(0u);
    mFolAlloc.reset(0u);
    mDeferredSpans.clear();
    mHandleToSlot.clear();
    mBakedHash.clear();
    mBakedTime.clear();
    mLiveMirrors.clear();
    for (auto& s : mSlots) s = ResidentSlot{};
    mActiveCount = 0u;
    mFogInit = false;
}

void LLCleanHorizonVK::clearCache()
{
    if (mMeshWorker.joinable())
        mMeshWorker.join();
    mMeshWorkerBusy.store(false);
    {
        std::lock_guard<std::mutex> lk(mMeshResultMtx);
        mMeshResultReady = false;
        mMeshResult = LLHorizonMesh::RegionMeshResult{};
    }
#if defined(LL_HAS_CLEAN_PIPELINE)
    for (auto& e : mAsyncReads)
    {
        auto* t = static_cast<LLCache::Ticket<LLCache::ReadResult>*>(e.ticket);
        if (t) { t->cancel(); delete t; }
    }
    if (LLCache::Store* store = SLCacheStore::instance().store())
    {
        if (store->isOpen() && !store->readOnly())
            store->removeAll(LLCache::Kind::HORIZON);
    }
#endif
    mAsyncReads.clear();
    mInFlightReads.clear();
    mPendingUploads.clear();
    mCapPending = PendingCapture{};
    mVoxPending = PendingVoxelBake{};
    for (auto& s : mSlots) { freeSlotMeshSpans(s); s = ResidentSlot{}; }
    mHandleToSlot.clear();
    mBakedHash.clear();
    mBakedTime.clear();
    mLiveMirrors.clear();
    mActiveCount = 0u;
    mLastScanTime = -1.0;
    mLastVoxTime = -1.0;
    mShadowValid = false;
    mShadowDirty = true;
    mStatCapDone = 0u;
    mStatVoxDone = 0u;
    mStatVoxBakes = 0u;
    mStatCacheHit = 0u;
    mStatCacheWr = 0u;
    mStatTexDefers = 0u;
    mStatLoadDefers = 0u;
    mStatArenaDrops = 0u;
    mStatHarvestCaps = 0u;
    mLastChunkRawTris = 0u;
    mLastChunkKeptTris = 0u;
    mLastChunkTiles = 0u;
    mLastChunkFoliage = 0u;
    LL_INFOS("VKHorizon") << "Cleared Kind::HORIZON cache and reset resident horizon slots" << LL_ENDL;
}

uint32_t LLCleanHorizonVK::computeTargetMeshVramMB(uint32_t& outSettingMB) const
{
    outSettingMB = 0u;
#if defined(LL_HAS_CLEAN_PIPELINE)
    if (gSavedSettings.controlExists("RenderVKHorizonVramMB"))
        outSettingMB = gSavedSettings.getU32("RenderVKHorizonVramMB");
#endif
    if (outSettingMB > 0u)
        return std::clamp(outSettingMB, 32u, 1024u);

    const uint64_t devBudgetBytes = mCtx ? mCtx->deviceLocalBudgetBytes() : 0ull;
    const uint32_t devMB = (uint32_t)(devBudgetBytes >> 20u);
    uint32_t autoMB = 64u;
    if (devMB >= 14000u)      autoMB = 384u;
    else if (devMB >= 9000u)  autoMB = 256u;
    else if (devMB >= 6200u)  autoMB = 160u;
    else if (devMB >= 4200u)  autoMB = 96u;
    else                      autoMB = 48u;

    if (mCtx)
    {
        uint64_t usage = 0ull, budget = 0ull;
        if (mCtx->liveDeviceBudget(usage, budget) && budget > usage)
        {
            const uint32_t availMB = (uint32_t)((budget - usage) >> 20u) + (mGpuAllocReady ? mArenaBudgetMB : 0u);
            autoMB = (std::min)(autoMB, (std::max)(48u, availMB / 2u));
        }
    }
    return std::clamp(autoMB, 32u, 512u);
}

uint32_t LLCleanHorizonVK::currentChunkTriBudget() const noexcept
{
    if (mArenaBudgetMB >= 224u) return 9000u;
    if (mArenaBudgetMB >= 128u) return 7500u;
    if (mArenaBudgetMB >=  80u) return 6000u;
    return 4500u;
}

void LLCleanHorizonVK::getTelemetry(Telemetry& out) const
{
    out = Telemetry{};
    uint32_t settingMB = 0u;
    const uint32_t computedMB = computeTargetMeshVramMB(settingMB);
    out.vram_setting_mb       = settingMB;
    out.vram_effective_mb     = mGpuAllocReady ? mArenaBudgetMB : computedMB;
    out.vram_pressure_paused  = mVramHardPaused;
    out.render_far_m          = mLastRenderFar;

#if defined(LL_HAS_CLEAN_PIPELINE)
    static LLCachedControl<bool> s_horizonOn(gSavedSettings, "RenderVKHorizonLOD", false);
    static LLCachedControl<F32>  s_horizonDist(gSavedSettings, "RenderVKHorizonDistance", 2048.f);
    static LLCachedControl<bool> s_texturesOn(gSavedSettings, "RenderVKHorizonTextures", true);
    static LLCachedControl<bool> s_foliageOn(gSavedSettings, "RenderVKHorizonFoliage", true);
    static LLCachedControl<bool> s_adaptiveFog(gSavedSettings, "RenderVKHorizonAdaptiveFog", true);
    out.enabled         = (bool)s_horizonOn;
    out.horizon_dist_m  = std::clamp((float)s_horizonDist, 512.f, 4096.f);
    out.textures_on     = (bool)s_texturesOn;
    out.foliage_on      = (bool)s_foliageOn;
    out.adaptive_fog_on = (bool)s_adaptiveFog;

    LLWorld* world = LLWorld::getInstance();
    LLViewerRegion* curReg = gAgent.getRegion();
    const uint64_t curHandle = curReg ? curReg->getHandle() : 0ull;
    const double nowSec = LLFrameTimer::getElapsedSeconds();
#else
    const uint64_t curHandle = 0ull;
    const double nowSec = 0.0;
#endif
    out.gpu_ready             = mGpuReady;
    const bool workerBusy     = mMeshWorkerBusy.load();
    out.baking_active         = mVoxPending.active || workerBusy || mCapPending.active;
    out.active_regions        = mActiveCount;
    out.cache_hits            = mStatCacheHit;
    out.cache_writes          = mStatCacheWr;
    out.bakes_done            = mStatVoxDone;
    out.stat_tex_defers       = mStatTexDefers;
    out.stat_load_defers      = mStatLoadDefers;
    out.stat_arena_drops      = mStatArenaDrops;
    out.stat_harvest_caps     = mStatHarvestCaps;
    out.last_chunk_raw_tris   = mLastChunkRawTris;
    out.last_chunk_kept_tris  = mLastChunkKeptTris;
    out.last_chunk_tiles      = mLastChunkTiles;
    out.last_chunk_foliage    = mLastChunkFoliage;

#if defined(LL_HAS_CLEAN_PIPELINE)
    uint64_t activeHandle = 0ull;
    if (mVoxPending.active)
    {
        activeHandle       = mVoxPending.handle;
        out.active_chunk_x = mVoxPending.chunk_x;
        out.active_chunk_y = mVoxPending.chunk_y;
    }
    else if (workerBusy)
    {
        activeHandle       = mWorkerRegionHandle;
        out.active_chunk_x = mWorkerChunkX;
        out.active_chunk_y = mWorkerChunkY;
    }
    else if (mCapPending.active)
    {
        activeHandle = mCapPending.handle;
    }
    if (activeHandle != 0ull)
    {
        out.baking_cur_region = (curHandle != 0ull && activeHandle == curHandle);
        LLViewerRegion* areg = world ? world->getRegionFromHandle(activeHandle) : nullptr;
        if (areg && !areg->getName().empty())
        {
            std::snprintf(out.active_region_name, sizeof(out.active_region_name), "%s", areg->getName().c_str());
        }
        else
        {
            U32 rx = 0, ry = 0;
            from_region_handle(activeHandle, &rx, &ry);
            std::snprintf(out.active_region_name, sizeof(out.active_region_name), "(%u,%u)", rx / 256u, ry / 256u);
        }
    }

    if (world)
    {
        for (LLViewerRegion* reg : world->getRegionList())
        {
            if (!reg || !reg->isAlive() || reg->getWidth() > 257.f)
                continue;
            ++out.live_regions_total;
            auto sit = mHandleToSlot.find(reg->getHandle());
            if (sit != mHandleToSlot.end() && mSlots[sit->second].used)
            {
                const uint32_t cm = mSlots[sit->second].chunk_mask;
                if (((cm >> 16u) & 0xFFFFu) == 0xFFFFu)
                    ++out.live_regions_complete;
                uint32_t low = cm & 0xFFFFu;
                while (low) { out.live_chunks_baked += (low & 1u); low >>= 1u; }
            }
        }
    }
#endif

    uint32_t usedVerts = 0u, usedIdx = 0u;
    uint32_t curMask = 0u;
    bool curFound = false;
    for (uint32_t i = 0u; i < LLHorizonFmt::kMaxRegions; ++i)
    {
        const ResidentSlot& rs = mSlots[i];
        if (!rs.used)
            continue;
        ++out.resident_regions;
        if ((rs.flags & LLHorizonFmt::kFlagHasMesh) != 0u) ++out.mesh_regions;
        if ((rs.flags & LLHorizonFmt::kFlagHasAtlas) != 0u) ++out.atlas_regions;
        if ((rs.flags & LLHorizonFmt::kFlagHasFoliage) != 0u) ++out.foliage_regions;
        out.lod0_tris += rs.lod_ispan[0].count / 3u;
        out.foliage_cards += rs.fol_span.count;
        for (uint32_t l = 0u; l < LLHorizonFmt::kLodCount; ++l)
        {
            usedVerts += rs.lod_vspan[l].count;
            usedIdx   += rs.lod_ispan[l].count;
        }
        uint32_t m = rs.chunk_mask & 0xFFFFu;
        uint32_t c = 0u;
        while (m) { c += (m & 1u); m >>= 1u; }
        uint32_t fm = (rs.chunk_mask >> 16u) & 0xFFFFu;
        uint32_t fc = 0u;
        while (fm) { fc += (fm & 1u); fm >>= 1u; }
        out.total_chunks += c;
        out.total_full_chunks += fc;
        if (curHandle != 0ull && rs.handle == curHandle)
        {
            out.cur_region_chunks = c;
            out.cur_full_chunks   = fc;
            out.cur_partial_chunks = (c >= fc) ? (c - fc) : 0u;
            curMask = rs.chunk_mask;
            curFound = true;
        }
    }

    if (curHandle != 0ull)
    {
        auto mit = mLiveMirrors.find(curHandle);
        if (mit != mLiveMirrors.end())
        {
            const LiveRegionMirror& lm = mit->second;
            if (!curFound)
                curMask = lm.chunk_mask;
            for (uint32_t cidx = 0u; cidx < 16u; ++cidx)
            {
                const uint32_t fullBit = 1u << (cidx + 16u);
                if ((curMask & fullBit) != 0u)
                    continue;
                const bool deferring = (lm.chunk_retry_after[cidx] > nowSec) && (lm.chunk_defer_reason[cidx] != 0u);
                if (deferring && lm.chunk_defer_reason[cidx] == 1u)
                    ++out.cur_defer_tex_chunks;
                else if (deferring && lm.chunk_defer_reason[cidx] == 2u)
                    ++out.cur_defer_load_chunks;
                else if (lm.chunk_live_quads[cidx] > 0u)
                    ++out.cur_ready_chunks;
                else
                    ++out.cur_out_of_range_chunks;
            }
        }
        else if (out.enabled)
        {
            out.cur_ready_chunks = 16u - out.cur_full_chunks;
        }
    }

    const uint64_t usedBytes = (uint64_t)usedVerts * sizeof(LLHorizonFmt::HorizonVertex)
                             + (uint64_t)usedIdx * sizeof(uint32_t)
                             + (uint64_t)out.foliage_cards * sizeof(LLHorizonFmt::HorizonFoliageCard);
    const uint64_t capBytes  = mGpuAllocReady
        ? ((uint64_t)mMeshArenaMaxVerts * sizeof(LLHorizonFmt::HorizonVertex)
         + (uint64_t)mMeshArenaMaxIdx * sizeof(uint32_t)
         + (uint64_t)mFoliageArenaMaxCards * sizeof(LLHorizonFmt::HorizonFoliageCard))
        : ((uint64_t)out.vram_effective_mb << 20u);
    out.mesh_vram_used_kb = (uint32_t)(usedBytes >> 10u);
    out.mesh_vram_cap_kb  = (uint32_t)(capBytes >> 10u);
    out.atlas_vram_kb     = (uint32_t)(((uint64_t)LLHorizonFmt::kMaxRegions * LLHorizonFmt::kAtlasBc1Bytes) >> 10u);
    out.terrain_vram_kb   = (uint32_t)(((uint64_t)LLHorizonFmt::kMaxRegions * (kHeightBytes + kAlbedoBytes)
                                      + (uint64_t)LLHorizonFmt::kShadowRes * LLHorizonFmt::kShadowRes * 2ull) >> 10u);
}

namespace
{
    std::mutex                  gHorizonTelemetryMtx;
    LLCleanHorizonVK::Telemetry gHorizonTelemetry;
}

void LLCleanHorizonVK::getLatestTelemetry(Telemetry& out)
{
    std::lock_guard<std::mutex> lk(gHorizonTelemetryMtx);
    out = gHorizonTelemetry;
}

void LLCleanHorizonVK::freeSlotMeshSpans(ResidentSlot& rs)
{
    for (uint32_t l = 0; l < LLHorizonFmt::kLodCount; ++l)
    {
        if (rs.lod_vspan[l].count > 0u || rs.lod_ispan[l].count > 0u)
        {
            mDeferredSpans.push_back({rs.lod_vspan[l], rs.lod_ispan[l], {0u, 0u}, mFrameCount + kFrameSlots});
        }
        rs.lod_vspan[l] = {0u, 0u};
        rs.lod_ispan[l] = {0u, 0u};
    }
    if (rs.fol_span.count > 0u)
    {
        mDeferredSpans.push_back({{0u, 0u}, {0u, 0u}, rs.fol_span, mFrameCount + kFrameSlots});
        rs.fol_span = {0u, 0u};
    }
    rs.flags &= ~(LLHorizonFmt::kFlagHasMesh | LLHorizonFmt::kFlagHasFoliage);
}

void LLCleanHorizonVK::releaseVoxGpu()
{
    mVoxPipeJob.wait();
    if (!mCtx)
        return;
    VkDevice dev = mCtx->device();
    if (dev)
    {
        if (!mVoxCullPipe && mVoxPipeStage[0]) mVoxCullPipe = mVoxPipeStage[0];
        if (!mVoxTilePipe && mVoxPipeStage[1]) mVoxTilePipe = mVoxPipeStage[1];
        if (!mVoxCompPipe && mVoxPipeStage[2]) mVoxCompPipe = mVoxPipeStage[2];
        for (VkPipeline& p : mVoxPipeStage) p = VK_NULL_HANDLE;

        if (mVoxCullPipe)   { vkDestroyPipeline(dev, mVoxCullPipe, nullptr); mVoxCullPipe = VK_NULL_HANDLE; }
        if (mVoxTilePipe)   { vkDestroyPipeline(dev, mVoxTilePipe, nullptr); mVoxTilePipe = VK_NULL_HANDLE; }
        if (mVoxCompPipe)   { vkDestroyPipeline(dev, mVoxCompPipe, nullptr); mVoxCompPipe = VK_NULL_HANDLE; }
        if (mVoxCullLayout) { vkDestroyPipelineLayout(dev, mVoxCullLayout, nullptr); mVoxCullLayout = VK_NULL_HANDLE; }
        if (mVoxDrawLayout) { vkDestroyPipelineLayout(dev, mVoxDrawLayout, nullptr); mVoxDrawLayout = VK_NULL_HANDLE; }
        if (mVoxCompLayout) { vkDestroyPipelineLayout(dev, mVoxCompLayout, nullptr); mVoxCompLayout = VK_NULL_HANDLE; }
        if (mDslVoxCull)    { vkdDestroySetLayout(dev, mDslVoxCull);    mDslVoxCull = VK_NULL_HANDLE; }
        if (mDslVoxDraw)    { vkdDestroySetLayout(dev, mDslVoxDraw);    mDslVoxDraw = VK_NULL_HANDLE; }
        if (mDslVoxCompact) { vkdDestroySetLayout(dev, mDslVoxCompact); mDslVoxCompact = VK_NULL_HANDLE; }
        mVoxDescPool.destroy();
    }
    mCtx->destroyBuffer(mVoxCmdBuf);
    mCtx->destroyBuffer(mVoxHashKeys);
    mCtx->destroyBuffer(mVoxAccum);
    mCtx->destroyBuffer(mVoxCompactBuf);
    mDsVoxCull = mDsVoxDraw = mDsVoxCompact = VK_NULL_HANDLE;
    mVoxBoundInst = mVoxBoundSlot = mVoxBoundGroup = mVoxBoundIbo = VK_NULL_HANDLE;
    mVoxAllocReady = false;
    mVoxGpuReady = false;
    mVoxPending.active = false;
    mVoxPending.recorded = false;
}

void LLCleanHorizonVK::releaseGpu()
{
    releaseVoxGpu();
    mPipeJob.wait();
    if (!mCtx)
        return;
    VkDevice dev = mCtx->device();
    if (dev)
    {
        if (!mCullPipe          && mPipeStage[0]) mCullPipe          = mPipeStage[0];
        if (!mTerrPipe          && mPipeStage[1]) mTerrPipe          = mPipeStage[1];
        if (!mTerrMotionPipe    && mPipeStage[2]) mTerrMotionPipe    = mPipeStage[2];
        if (!mMeshPipe          && mPipeStage[3]) mMeshPipe          = mPipeStage[3];
        if (!mMeshMotionPipe    && mPipeStage[4]) mMeshMotionPipe    = mPipeStage[4];
        if (!mShadowTerrPipe    && mPipeStage[5]) mShadowTerrPipe    = mPipeStage[5];
        if (!mShadowMeshPipe    && mPipeStage[6]) mShadowMeshPipe    = mPipeStage[6];
        if (!mFoliagePipe       && mPipeStage[7]) mFoliagePipe       = mPipeStage[7];
        if (!mFoliageMotionPipe && mPipeStage[8]) mFoliageMotionPipe = mPipeStage[8];
        if (!mShadowFoliagePipe && mPipeStage[9]) mShadowFoliagePipe = mPipeStage[9];
        for (VkPipeline& p : mPipeStage) p = VK_NULL_HANDLE;

        if (mCullPipe)          { vkDestroyPipeline(dev, mCullPipe, nullptr); mCullPipe = VK_NULL_HANDLE; }
        if (mTerrPipe)          { vkForgetPipeline(mTerrPipe); vkDestroyPipeline(dev, mTerrPipe, nullptr); mTerrPipe = VK_NULL_HANDLE; }
        if (mTerrMotionPipe)    { vkForgetPipeline(mTerrMotionPipe); vkDestroyPipeline(dev, mTerrMotionPipe, nullptr); mTerrMotionPipe = VK_NULL_HANDLE; }
        if (mMeshPipe)          { vkForgetPipeline(mMeshPipe); vkDestroyPipeline(dev, mMeshPipe, nullptr); mMeshPipe = VK_NULL_HANDLE; }
        if (mMeshMotionPipe)    { vkForgetPipeline(mMeshMotionPipe); vkDestroyPipeline(dev, mMeshMotionPipe, nullptr); mMeshMotionPipe = VK_NULL_HANDLE; }
        if (mFoliagePipe)       { vkForgetPipeline(mFoliagePipe); vkDestroyPipeline(dev, mFoliagePipe, nullptr); mFoliagePipe = VK_NULL_HANDLE; }
        if (mFoliageMotionPipe) { vkForgetPipeline(mFoliageMotionPipe); vkDestroyPipeline(dev, mFoliageMotionPipe, nullptr); mFoliageMotionPipe = VK_NULL_HANDLE; }
        if (mShadowTerrPipe)    { vkForgetPipeline(mShadowTerrPipe); vkDestroyPipeline(dev, mShadowTerrPipe, nullptr); mShadowTerrPipe = VK_NULL_HANDLE; }
        if (mShadowMeshPipe)    { vkForgetPipeline(mShadowMeshPipe); vkDestroyPipeline(dev, mShadowMeshPipe, nullptr); mShadowMeshPipe = VK_NULL_HANDLE; }
        if (mShadowFoliagePipe) { vkForgetPipeline(mShadowFoliagePipe); vkDestroyPipeline(dev, mShadowFoliagePipe, nullptr); mShadowFoliagePipe = VK_NULL_HANDLE; }
        if (mCullLayout)     { vkDestroyPipelineLayout(dev, mCullLayout, nullptr);   mCullLayout = VK_NULL_HANDLE; }
        if (mDrawLayout)     { vkDestroyPipelineLayout(dev, mDrawLayout, nullptr);   mDrawLayout = VK_NULL_HANDLE; }
        if (mShadowLayout)   { vkDestroyPipelineLayout(dev, mShadowLayout, nullptr); mShadowLayout = VK_NULL_HANDLE; }
        if (mDslCull)        { vkdDestroySetLayout(dev, mDslCull);   mDslCull = VK_NULL_HANDLE; }
        if (mDslDraw)        { vkdDestroySetLayout(dev, mDslDraw);   mDslDraw = VK_NULL_HANDLE; }
        if (mDslShadow)      { vkdDestroySetLayout(dev, mDslShadow); mDslShadow = VK_NULL_HANDLE; }
        if (mTerrSampler)    { vkDestroySampler(dev, mTerrSampler, nullptr);   mTerrSampler = VK_NULL_HANDLE; }
        if (mAtlasSampler)   { vkDestroySampler(dev, mAtlasSampler, nullptr);  mAtlasSampler = VK_NULL_HANDLE; }
        if (mShadowSampler)  { vkDestroySampler(dev, mShadowSampler, nullptr); mShadowSampler = VK_NULL_HANDLE; }
        mDescPool.destroy();
    }
    mCtx->destroyImage(mHeightArr);
    mCtx->destroyImage(mAlbedoArr);
    mCtx->destroyImage(mAtlasArr);
    mCtx->destroyImage(mFoliageMaskImg);
    mCtx->destroyImage(mCapTmpImg);
    mCtx->destroyImage(mShadowImg);
    mCtx->destroyBuffer(mTerrainIbo);
    mCtx->destroyBuffer(mMeshVbo);
    mCtx->destroyBuffer(mMeshIbo);
    mCtx->destroyBuffer(mFoliageBuf);
    mCtx->destroyBuffer(mFoliageMaskStage);
    mCtx->destroyBuffer(mIndirectBuf);
    mCtx->destroyBuffer(mCapReadBuf);
    for (uint32_t i = 0; i < kFrameSlots; ++i)
    {
        mCtx->destroyBuffer(mRegionBuf[i]);
        mCtx->destroyBuffer(mShadowUbo[i]);
        mCtx->destroyBuffer(mUploadStage[i]);
        mCtx->destroyBuffer(mMeshUploadStage[i]);
        mDsCull[i] = VK_NULL_HANDLE;
        mDsDraw[i] = VK_NULL_HANDLE;
        mDsShadow[i] = VK_NULL_HANDLE;
    }
    mVertAlloc.reset(0u);
    mIdxAlloc.reset(0u);
    mFolAlloc.reset(0u);
    mDeferredSpans.clear();
    mGpuAllocReady = false;
    mGpuReady = false;
    mDrawReady = false;
    mArraysCleared = false;
    mShadowCleared = false;
    mShadowValid = false;
    mShadowDirty = true;
    mPendingUploads.clear();
    mCapPending.active = false;
    mCapPending.recorded = false;
}

bool LLCleanHorizonVK::allocateMeshArenaBuffers(uint32_t targetMB)
{
    if (!mCtx || !mCtx->device())
        return false;

    const bool prevSoft = mCtx->softAllocFail();
    mCtx->setSoftAllocFail(true);

    bool ok = false;
    uint32_t chosenMB = 0u;
    for (uint32_t mb = std::clamp(targetMB, 32u, 1024u); mb >= 32u; )
    {
        const uint64_t totalBytes = (uint64_t)mb << 20u;
        const uint32_t maxVerts = (uint32_t)((totalBytes * 64ull / 100ull) / sizeof(LLHorizonFmt::HorizonVertex));
        const uint32_t maxIdx   = (uint32_t)((totalBytes * 32ull / 100ull) / sizeof(uint32_t));
        const uint32_t maxFol   = (std::max)(32768u, (uint32_t)((totalBytes * 4ull / 100ull) / sizeof(LLHorizonFmt::HorizonFoliageCard)));
        const VkDeviceSize stageBytes = std::clamp<VkDeviceSize>((VkDeviceSize)(totalBytes / 8ull),
                                                                 12u * 1024u * 1024u,
                                                                 32u * 1024u * 1024u);

        GpuBuffer vbo{}, ibo{}, fol{};
        GpuBuffer stage[kFrameSlots]{};
        {
            VkMemScope geomScope(VKMEM_GEOMETRY);
            vbo = mCtx->createBuffer(
                (VkDeviceSize)maxVerts * sizeof(LLHorizonFmt::HorizonVertex),
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false, "horizon/meshVbo");
            ibo = mCtx->createBuffer(
                (VkDeviceSize)maxIdx * sizeof(uint32_t),
                VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false, "horizon/meshIbo32");
            fol = mCtx->createBuffer(
                (VkDeviceSize)maxFol * sizeof(LLHorizonFmt::HorizonFoliageCard),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false, "horizon/foliageCards");
        }
        bool stageOk = vbo.buffer && ibo.buffer && fol.buffer;
        if (stageOk)
        {
            VkMemScope stageScope(VKMEM_STAGING);
            for (uint32_t i = 0; i < kFrameSlots && stageOk; ++i)
            {
                stage[i] = mCtx->createBuffer(
                    stageBytes,
                    VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                    false, "horizon/meshStage");
                stageOk = stageOk && (stage[i].buffer != VK_NULL_HANDLE);
            }
        }
        if (stageOk)
        {
            mCtx->destroyBuffer(mMeshVbo);
            mCtx->destroyBuffer(mMeshIbo);
            mCtx->destroyBuffer(mFoliageBuf);
            for (uint32_t i = 0; i < kFrameSlots; ++i)
            {
                mCtx->destroyBuffer(mMeshUploadStage[i]);
                mMeshUploadStage[i] = stage[i];
            }
            mMeshVbo              = vbo;
            mMeshIbo              = ibo;
            mFoliageBuf           = fol;
            mArenaBudgetMB        = mb;
            mMeshArenaMaxVerts    = maxVerts;
            mMeshArenaMaxIdx      = maxIdx;
            mFoliageArenaMaxCards = maxFol;
            mMeshStageBytes       = stageBytes;
            mVertAlloc.reset(mMeshArenaMaxVerts);
            mIdxAlloc.reset(mMeshArenaMaxIdx);
            mFolAlloc.reset(mFoliageArenaMaxCards);
            mDeferredSpans.clear();
            chosenMB = mb;
            ok = true;
            break;
        }

        mCtx->destroyBuffer(vbo);
        mCtx->destroyBuffer(ibo);
        mCtx->destroyBuffer(fol);
        for (uint32_t i = 0; i < kFrameSlots; ++i)
            mCtx->destroyBuffer(stage[i]);

        if (mb == 32u)
            break;
        mb = (std::max)(32u, mb / 2u);
    }

    mCtx->setSoftAllocFail(prevSoft);
    (void)chosenMB;
    return ok;
}

void LLCleanHorizonVK::resizeMeshArenaIfNeeded(double now_sec)
{
    if (!mGpuReady || !mCtx || !mCtx->device())
        return;
    if (mPipeJob.pending() || mVoxPipeJob.pending() || mMeshWorkerBusy.load() ||
        mCapPending.recorded || mVoxPending.recorded)
        return;

    uint32_t settingMB = 0u;
    const uint32_t targetMB = computeTargetMeshVramMB(settingMB);
    if (settingMB != mLastVramSettingMB)
    {
        mLastVramSettingMB = settingMB;
        mVramChangeTime    = now_sec;
        return;
    }
    if (mVramChangeTime < 0.0 || (now_sec - mVramChangeTime) < 0.35)
        return;
    mVramChangeTime = -1.0;

    if (std::abs((int)targetMB - (int)mArenaBudgetMB) < 16)
        return;

    mCtx->waitIdleExceptPresentQueue();
    if (!allocateMeshArenaBuffers(targetMB))
        return;

    VkDevice dev = mCtx->device();
    for (uint32_t s = 0; s < kFrameSlots; ++s)
    {
        VkDescriptorBufferInfo folBi{mFoliageBuf.buffer, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet w[2]{};
        w[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[0].dstSet = mDsDraw[s];
        w[0].dstBinding = 6;
        w[0].descriptorCount = 1;
        w[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w[0].pBufferInfo = &folBi;

        w[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[1].dstSet = mDsShadow[s];
        w[1].dstBinding = 2;
        w[1].descriptorCount = 1;
        w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w[1].pBufferInfo = &folBi;
        vkUpdateDescriptorSets(dev, 2, w, 0, nullptr);
    }

    for (auto& sl : mSlots) sl = ResidentSlot{};
    mHandleToSlot.clear();
    mBakedHash.clear();
    mBakedTime.clear();
    mLiveMirrors.clear();
    mPendingUploads.clear();
    mCapPending = PendingCapture{};
    mVoxPending = PendingVoxelBake{};
    mActiveCount = 0u;
    mLastScanTime = -1.0;
    mShadowValid = false;
    mShadowDirty = true;

    LL_INFOS("VKHorizon") << "Resized Horizon proxy geometry arena to " << mArenaBudgetMB
                          << " MB (setting=" << settingMB << ")" << LL_ENDL;
}

bool LLCleanHorizonVK::ensureGpu()
{
    if (mGpuReady)
        return true;
    if (mGpuFailed || !mCtx || !mCtx->device() || !mDslDraw0 || !mDslDraw1)
        return false;

    if (mPipeJob.pending())
    {
        if (!mPipeJob.poll())
            return false; // still compiling on background worker
        mCullPipe          = mPipeStage[0];
        mTerrPipe          = mPipeStage[1];
        mTerrMotionPipe    = mPipeStage[2];
        mMeshPipe          = mPipeStage[3];
        mMeshMotionPipe    = mPipeStage[4];
        mShadowTerrPipe    = mPipeStage[5];
        mShadowMeshPipe    = mPipeStage[6];
        mFoliagePipe       = mPipeStage[7];
        mFoliageMotionPipe = mPipeStage[8];
        mShadowFoliagePipe = mPipeStage[9];
        for (VkPipeline& p : mPipeStage) p = VK_NULL_HANDLE;

        if (!mCullPipe || !mTerrPipe || !mMeshPipe || !mFoliagePipe ||
            !mShadowTerrPipe || !mShadowMeshPipe || !mShadowFoliagePipe)
        {
            LL_WARNS("VKHorizon") << "Horizon LOD pipeline compile failed: cull=" << (mCullPipe ? 1 : 0)
                                  << " terr=" << (mTerrPipe ? 1 : 0)
                                  << " mesh=" << (mMeshPipe ? 1 : 0)
                                  << " fol=" << (mFoliagePipe ? 1 : 0)
                                  << " shTerr=" << (mShadowTerrPipe ? 1 : 0)
                                  << " shMesh=" << (mShadowMeshPipe ? 1 : 0)
                                  << " shFol=" << (mShadowFoliagePipe ? 1 : 0) << LL_ENDL;
            releaseGpu();
            mGpuFailed = true;
            return false;
        }

        mGpuReady = true;
        mArraysCleared = false;
        mShadowCleared = false;
        mShadowValid = false;
        mShadowDirty = true;
        LL_INFOS("VKHorizon") << "Horizon LOD ready (motion=" << (mTerrMotionPipe && mMeshMotionPipe ? "on" : "off")
                              << ", maxRegions=" << LLHorizonFmt::kMaxRegions
                              << ", meshArena=" << mArenaBudgetMB
                              << " MB)" << LL_ENDL;
        return true;
    }

    if (mGpuAllocReady)
        return false;

    VkDevice dev = mCtx->device();

    mHeightArr = mCtx->createImageLayers(
        LLHorizonFmt::kHeightRes, LLHorizonFmt::kHeightRes, LLHorizonFmt::kMaxRegions, 1u,
        VK_FORMAT_R16_UNORM,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        VK_IMAGE_ASPECT_COLOR_BIT, false, VK_IMAGE_VIEW_TYPE_2D_ARRAY, "horizon/heightArr");
    mAlbedoArr = mCtx->createImageLayers(
        LLHorizonFmt::kAlbedoRes, LLHorizonFmt::kAlbedoRes, LLHorizonFmt::kMaxRegions, 1u,
        VK_FORMAT_R8G8B8A8_SRGB,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        VK_IMAGE_ASPECT_COLOR_BIT, false, VK_IMAGE_VIEW_TYPE_2D_ARRAY, "horizon/albedoArr");
    mAtlasArr = mCtx->createImageLayers(
        LLHorizonFmt::kAtlasW, LLHorizonFmt::kAtlasH, LLHorizonFmt::kMaxRegions, LLHorizonFmt::kAtlasMips,
        VK_FORMAT_BC1_RGB_SRGB_BLOCK,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        VK_IMAGE_ASPECT_COLOR_BIT, false, VK_IMAGE_VIEW_TYPE_2D_ARRAY, "horizon/atlasArrBc1");
    mFoliageMaskImg = mCtx->createImage2D(
        LLHorizonFmt::kFoliageMaskRes, LLHorizonFmt::kFoliageMaskRes,
        VK_FORMAT_R8G8_UNORM,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        VK_IMAGE_ASPECT_COLOR_BIT, kFolMaskMips, VK_FORMAT_UNDEFINED, "horizon/foliageMask");
    mCapTmpImg = mCtx->createImage2D(
        LLHorizonFmt::kAlbedoRes, LLHorizonFmt::kAlbedoRes,
        VK_FORMAT_R8G8B8A8_SRGB,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
        VK_IMAGE_ASPECT_COLOR_BIT, 1u, VK_FORMAT_UNDEFINED, "horizon/capTmp");
    mShadowImg = mCtx->createImage2D(
        LLHorizonFmt::kShadowRes, LLHorizonFmt::kShadowRes,
        VK_FORMAT_D16_UNORM,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        VK_IMAGE_ASPECT_DEPTH_BIT, 1u, VK_FORMAT_UNDEFINED, "horizon/shadowD16");

    if (!mHeightArr.image || !mAlbedoArr.image || !mAtlasArr.image ||
        !mFoliageMaskImg.image || !mCapTmpImg.image || !mShadowImg.image)
    {
        releaseGpu();
        return false;
    }

    std::vector<uint16_t> idx;
    idx.reserve(LLHorizonFmt::kTerrTotalIdxCount);
    appendGridIndices(idx, LLHorizonFmt::kTerrLod0Quads, LLHorizonFmt::kTerrLod0BaseVert);
    appendGridIndices(idx, LLHorizonFmt::kTerrLod1Quads, LLHorizonFmt::kTerrLod1BaseVert);
    appendGridIndices(idx, LLHorizonFmt::kTerrLod2Quads, LLHorizonFmt::kTerrLod2BaseVert);
    mTerrainIbo = mCtx->createDeviceLocalWithData(
        idx.data(), idx.size() * sizeof(uint16_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);

    uint32_t initSettingMB = 0u;
    const uint32_t initTargetMB = computeTargetMeshVramMB(initSettingMB);
    mLastVramSettingMB = initSettingMB;
    mVramChangeTime    = -1.0;
    const bool arenaOk = allocateMeshArenaBuffers(initTargetMB);

    mFoliageMaskStage = mCtx->createBuffer(
        kFolMaskTotalBytes,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        false, "horizon/folMaskStage");
    if (mFoliageMaskStage.mapped)
        generateFoliageMaskRg8(static_cast<uint8_t*>(mFoliageMaskStage.mapped));

    mIndirectBuf = mCtx->createBuffer(
        kIndirectTotalBytes,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false, "horizon/indirect");

    mCapReadBuf = mCtx->createBuffer(
        kAlbedoBytes,
        VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        false, "horizon/capRead");

    bool ok = arenaOk && mTerrainIbo.buffer && mMeshVbo.buffer && mMeshIbo.buffer &&
              mFoliageBuf.buffer && mFoliageMaskStage.buffer && mIndirectBuf.buffer && mCapReadBuf.buffer;
    for (uint32_t i = 0; i < kFrameSlots && ok; ++i)
    {
        mRegionBuf[i] = mCtx->createBuffer(
            (VkDeviceSize)LLHorizonFmt::kMaxRegions * sizeof(LLHorizonFmt::HorizonRegionGpu),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            false, "horizon/regions");
        mShadowUbo[i] = mCtx->createBuffer(
            sizeof(LLHorizonFmt::HorizonShadowUbo),
            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            false, "horizon/shadowUbo");
        mUploadStage[i] = mCtx->createBuffer(
            (VkDeviceSize)kMaxUploadsPerFrame * kUploadStride,
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            false, "horizon/uploadStage");
        ok = ok && mRegionBuf[i].buffer && mShadowUbo[i].buffer && mUploadStage[i].buffer && mMeshUploadStage[i].buffer;
    }
    if (!ok)
    {
        releaseGpu();
        return false;
    }

    // Samplers: terrain linear clamp, atlas/foliage trilinear (maxLod=3), shadow PCF.
    {
        VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sci.magFilter    = VK_FILTER_LINEAR;
        sci.minFilter    = VK_FILTER_LINEAR;
        sci.mipmapMode   = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        if (vkCreateSampler(dev, &sci, nullptr, &mTerrSampler) != VK_SUCCESS)
        {
            releaseGpu();
            mGpuFailed = true;
            return false;
        }

        VkSamplerCreateInfo aci = sci;
        aci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        aci.minLod     = 0.f;
        aci.maxLod     = 3.f;
        if (vkCreateSampler(dev, &aci, nullptr, &mAtlasSampler) != VK_SUCCESS)
        {
            releaseGpu();
            mGpuFailed = true;
            return false;
        }

        VkSamplerCreateInfo shci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        shci.magFilter     = VK_FILTER_LINEAR;
        shci.minFilter     = VK_FILTER_LINEAR;
        shci.mipmapMode    = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        shci.addressModeU  = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        shci.addressModeV  = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        shci.addressModeW  = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        shci.borderColor   = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
        shci.compareEnable = VK_TRUE;
        shci.compareOp     = VK_COMPARE_OP_LESS_OR_EQUAL;
        if (vkCreateSampler(dev, &shci, nullptr, &mShadowSampler) != VK_SUCCESS)
        {
            releaseGpu();
            mGpuFailed = true;
            return false;
        }
    }

    // Descriptor set layouts: cull (5 bindings), draw (8 bindings), shadow (4 bindings).
    {
        VkDescriptorSetLayoutBinding cb[5]{};
        for (uint32_t i = 0; i < 5; ++i)
            cb[i] = {i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        ci.bindingCount = 5; ci.pBindings = cb;
        if (vkdCreateSetLayout(dev, &ci, &mDslCull, "mDslHorizonCull") != VK_SUCCESS)
        {
            releaseGpu();
            mGpuFailed = true;
            return false;
        }

        VkDescriptorSetLayoutBinding db[8]{};
        db[0] = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        db[1] = {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        db[2] = {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        db[3] = {3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,         1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        db[4] = {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        db[5] = {5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        db[6] = {6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
        db[7] = {7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        ci.bindingCount = 8; ci.pBindings = db;
        if (vkdCreateSetLayout(dev, &ci, &mDslDraw, "mDslHorizonDraw") != VK_SUCCESS)
        {
            releaseGpu();
            mGpuFailed = true;
            return false;
        }

        VkDescriptorSetLayoutBinding sb[4]{};
        sb[0] = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
        sb[1] = {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
        sb[2] = {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,         1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
        sb[3] = {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        ci.bindingCount = 4; ci.pBindings = sb;
        if (vkdCreateSetLayout(dev, &ci, &mDslShadow, "mDslHorizonShadow") != VK_SUCCESS)
        {
            releaseGpu();
            mGpuFailed = true;
            return false;
        }
    }

    // Pipeline layouts.
    {
        VkPushConstantRange cpcr{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(LLHorizonFmt::HorizonCullPush)};
        VkPipelineLayoutCreateInfo cli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        cli.setLayoutCount = 1; cli.pSetLayouts = &mDslCull;
        cli.pushConstantRangeCount = 1; cli.pPushConstantRanges = &cpcr;
        if (vkdCreatePipelineLayout(dev, &cli, &mCullLayout, "mHorizonCullLayout") != VK_SUCCESS)
        {
            releaseGpu();
            mGpuFailed = true;
            return false;
        }

        VkPushConstantRange dpcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(LLHorizonFmt::HorizonDrawPush)};
        const VkDescriptorSetLayout dsets[3] = {mDslDraw0, mDslDraw1, mDslDraw};
        VkPipelineLayoutCreateInfo dli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        dli.setLayoutCount = 3; dli.pSetLayouts = dsets;
        dli.pushConstantRangeCount = 1; dli.pPushConstantRanges = &dpcr;
        if (vkdCreatePipelineLayout(dev, &dli, &mDrawLayout, "mHorizonDrawLayout") != VK_SUCCESS)
        {
            releaseGpu();
            mGpuFailed = true;
            return false;
        }

        VkPushConstantRange spcr{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(LLHorizonFmt::HorizonShadowPush)};
        VkPipelineLayoutCreateInfo sli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        sli.setLayoutCount = 1; sli.pSetLayouts = &mDslShadow;
        sli.pushConstantRangeCount = 1; sli.pPushConstantRanges = &spcr;
        if (vkdCreatePipelineLayout(dev, &sli, &mShadowLayout, "mHorizonShadowLayout") != VK_SUCCESS)
        {
            releaseGpu();
            mGpuFailed = true;
            return false;
        }
    }

    // Allocate & populate descriptor sets for each frame slot.
    {
        if (mDescPool.create(dev, "horizonDescPool",
                             {{mDslCull, kFrameSlots}, {mDslDraw, kFrameSlots}, {mDslShadow, kFrameSlots}}) != VK_SUCCESS)
        {
            releaseGpu();
            mGpuFailed = true;
            return false;
        }
        for (uint32_t s = 0; s < kFrameSlots; ++s)
        {
            if (mDescPool.allocate(mDslCull,   &mDsCull[s])   != VK_SUCCESS ||
                mDescPool.allocate(mDslDraw,   &mDsDraw[s])   != VK_SUCCESS ||
                mDescPool.allocate(mDslShadow, &mDsShadow[s]) != VK_SUCCESS)
            {
                releaseGpu();
                mGpuFailed = true;
                return false;
            }

            VkDescriptorBufferInfo regBi{mRegionBuf[s].buffer, 0, VK_WHOLE_SIZE};
            VkDescriptorBufferInfo tcmdBi{mIndirectBuf.buffer, kTerrCmdsOff, kTerrCmdsBytes};
            VkDescriptorBufferInfo mcmdBi{mIndirectBuf.buffer, kMeshCmdsOff, kMeshCmdsBytes};
            VkDescriptorBufferInfo fcmdBi{mIndirectBuf.buffer, kFolCmdsOff, kFolCmdsBytes};
            VkDescriptorBufferInfo cntBi{mIndirectBuf.buffer, kIndirectCountersOff, 16u};
            VkDescriptorBufferInfo shUboBi{mShadowUbo[s].buffer, 0, sizeof(LLHorizonFmt::HorizonShadowUbo)};
            VkDescriptorBufferInfo folBi{mFoliageBuf.buffer, 0, VK_WHOLE_SIZE};
            VkDescriptorImageInfo  hIi{mTerrSampler, mHeightArr.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo  aIi{mTerrSampler, mAlbedoArr.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo  atIi{mAtlasSampler, mAtlasArr.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo  fmIi{mAtlasSampler, mFoliageMaskImg.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo  shIi{mShadowSampler, mShadowImg.view, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL};

            VkWriteDescriptorSet w[17]{};
            for (int k = 0; k < 17; ++k) { w[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[k].descriptorCount = 1; }
            w[0].dstSet  = mDsCull[s];   w[0].dstBinding  = 0; w[0].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;         w[0].pBufferInfo  = &regBi;
            w[1].dstSet  = mDsCull[s];   w[1].dstBinding  = 1; w[1].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;         w[1].pBufferInfo  = &tcmdBi;
            w[2].dstSet  = mDsCull[s];   w[2].dstBinding  = 2; w[2].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;         w[2].pBufferInfo  = &cntBi;
            w[3].dstSet  = mDsCull[s];   w[3].dstBinding  = 3; w[3].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;         w[3].pBufferInfo  = &mcmdBi;
            w[4].dstSet  = mDsCull[s];   w[4].dstBinding  = 4; w[4].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;         w[4].pBufferInfo  = &fcmdBi;
            w[5].dstSet  = mDsDraw[s];   w[5].dstBinding  = 0; w[5].descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;         w[5].pBufferInfo  = &regBi;
            w[6].dstSet  = mDsDraw[s];   w[6].dstBinding  = 1; w[6].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[6].pImageInfo   = &hIi;
            w[7].dstSet  = mDsDraw[s];   w[7].dstBinding  = 2; w[7].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[7].pImageInfo   = &aIi;
            w[8].dstSet  = mDsDraw[s];   w[8].dstBinding  = 3; w[8].descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;         w[8].pBufferInfo  = &shUboBi;
            w[9].dstSet  = mDsDraw[s];   w[9].dstBinding  = 4; w[9].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[9].pImageInfo   = &shIi;
            w[10].dstSet = mDsDraw[s];   w[10].dstBinding = 5; w[10].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[10].pImageInfo  = &atIi;
            w[11].dstSet = mDsDraw[s];   w[11].dstBinding = 6; w[11].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;         w[11].pBufferInfo = &folBi;
            w[12].dstSet = mDsDraw[s];   w[12].dstBinding = 7; w[12].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[12].pImageInfo  = &fmIi;
            w[13].dstSet = mDsShadow[s]; w[13].dstBinding = 0; w[13].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;         w[13].pBufferInfo = &regBi;
            w[14].dstSet = mDsShadow[s]; w[14].dstBinding = 1; w[14].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[14].pImageInfo  = &hIi;
            w[15].dstSet = mDsShadow[s]; w[15].dstBinding = 2; w[15].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;         w[15].pBufferInfo = &folBi;
            w[16].dstSet = mDsShadow[s]; w[16].dstBinding = 3; w[16].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[16].pImageInfo  = &fmIi;
            vkUpdateDescriptorSets(dev, 17, w, 0, nullptr);
        }
    }

    // Queue compute cull, Layer 1 terrain, Layer 2 mesh, and distant shadow pipelines on the
    // governed async pipeline compiler (render-thread synchronous creates are refused by vk_pipeline).
    {
        for (VkPipeline& p : mPipeStage) p = VK_NULL_HANDLE;
        PipelineBatchScope batchScope(dev);

        VkShaderModule cs   = horizonModule(dev, kWorldHorizonCullSpv,             kWorldHorizonCullSpv_bytes,             "kWorldHorizonCullSpv");
        VkShaderModule tvs  = horizonModule(dev, kWorldHorizonTerrVertSpv,         kWorldHorizonTerrVertSpv_bytes,         "kWorldHorizonTerrVertSpv");
        VkShaderModule tfs  = horizonModule(dev, kWorldHorizonTerrFragSpv,         kWorldHorizonTerrFragSpv_bytes,         "kWorldHorizonTerrFragSpv");
        VkShaderModule tfsm = horizonModule(dev, kWorldHorizonTerrMotionFragSpv,   kWorldHorizonTerrMotionFragSpv_bytes,   "kWorldHorizonTerrMotionFragSpv");
        VkShaderModule mvs  = horizonModule(dev, kWorldHorizonMeshVertSpv,         kWorldHorizonMeshVertSpv_bytes,         "kWorldHorizonMeshVertSpv");
        VkShaderModule mfs  = horizonModule(dev, kWorldHorizonMeshFragSpv,         kWorldHorizonMeshFragSpv_bytes,         "kWorldHorizonMeshFragSpv");
        VkShaderModule mfsm = horizonModule(dev, kWorldHorizonMeshMotionFragSpv,   kWorldHorizonMeshMotionFragSpv_bytes,   "kWorldHorizonMeshMotionFragSpv");
        VkShaderModule fvs  = horizonModule(dev, kWorldHorizonFoliageVertSpv,      kWorldHorizonFoliageVertSpv_bytes,      "kWorldHorizonFoliageVertSpv");
        VkShaderModule ffs  = horizonModule(dev, kWorldHorizonFoliageFragSpv,      kWorldHorizonFoliageFragSpv_bytes,      "kWorldHorizonFoliageFragSpv");
        VkShaderModule ffsm = horizonModule(dev, kWorldHorizonFoliageMotionFragSpv,kWorldHorizonFoliageMotionFragSpv_bytes,"kWorldHorizonFoliageMotionFragSpv");
        VkShaderModule stvs = horizonModule(dev, kWorldHorizonShadowTerrVertSpv,   kWorldHorizonShadowTerrVertSpv_bytes,   "kWorldHorizonShadowTerrVertSpv");
        VkShaderModule smvs = horizonModule(dev, kWorldHorizonShadowMeshVertSpv,   kWorldHorizonShadowMeshVertSpv_bytes,   "kWorldHorizonShadowMeshVertSpv");
        VkShaderModule sfvs = horizonModule(dev, kWorldHorizonShadowFoliageVertSpv,kWorldHorizonShadowFoliageVertSpv_bytes,"kWorldHorizonShadowFoliageVertSpv");
        VkShaderModule sffs = horizonModule(dev, kWorldHorizonShadowFoliageFragSpv,kWorldHorizonShadowFoliageFragSpv_bytes,"kWorldHorizonShadowFoliageFragSpv");

        if (!cs || !tvs || !tfs || !tfsm || !mvs || !mfs || !mfsm || !fvs || !ffs || !ffsm || !stvs || !smvs || !sfvs || !sffs)
        {
            for (VkShaderModule m : {cs, tvs, tfs, tfsm, mvs, mfs, mfsm, fvs, ffs, ffsm, stvs, smvs, sfvs, sffs})
                if (m) destroyShaderModuleDeferred(dev, m, nullptr);
            LL_WARNS("VKHorizon") << "Horizon LOD shader module creation failed" << LL_ENDL;
            releaseGpu();
            mGpuFailed = true;
            return false;
        }

        createComputePipelineInto(dev, cs, mCullLayout, 0, nullptr, &mPipeStage[0], "horizon cull");

        GraphicsPipelineDesc gd;
        gd.vert              = tvs;
        gd.frag              = tfs;
        gd.layout            = mDrawLayout;
        gd.colorFormat       = mHdrFormat;
        gd.glowFormat        = mGlowFormat;
        gd.glowWrite         = true;
        gd.depthFormat       = mDepthFormat;
        gd.depthTest         = true;
        gd.depthWrite        = true;
        gd.reverseZ          = true;
        gd.depthCompare      = VK_COMPARE_OP_LESS;
        // Push Layer 1 terrain slightly further in reversed-Z so ground-hugging Layer 2 roads
        // and plazas win depth ties at all distances without clipping through hill crests.
        gd.depthBiasConstant = -6.0f;
        gd.depthBiasSlope    = -3.0f;
        gd.cullMode          = VK_CULL_MODE_BACK_BIT;
        gd.frontFace         = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        // Scope 2 (beginPass1 after deferred light) has no shading-rate attachment.
        gd.fsrAttachment     = false;
        createGraphicsPipelineInto(dev, gd, &mPipeStage[1], "horizon terrain");

        if (mMotionFormat != VK_FORMAT_UNDEFINED)
        {
            GraphicsPipelineDesc md = gd;
            md.frag          = tfsm;
            md.mrtCount      = 3;
            md.mrtFormats[0] = mHdrFormat;
            md.mrtFormats[1] = mGlowFormat;
            md.mrtFormats[2] = mMotionFormat;
            createGraphicsPipelineInto(dev, md, &mPipeStage[2], "horizon terrain motion");
        }

        GraphicsPipelineDesc mgd = gd;
        mgd.vert              = mvs;
        mgd.frag              = mfs;
        mgd.depthBiasConstant = 0.f;
        mgd.depthBiasSlope    = 0.f;
        // Match live opaque SL world winding (BACK_BIT + CCW); eliminates front/back
        // Z-fighting on thin billboards, signs, walls, and roads.
        mgd.cullMode          = VK_CULL_MODE_BACK_BIT;
        horizonMeshVI(mgd, false);
        createGraphicsPipelineInto(dev, mgd, &mPipeStage[3], "horizon mesh");

        if (mMotionFormat != VK_FORMAT_UNDEFINED)
        {
            GraphicsPipelineDesc mmd = mgd;
            mmd.frag          = mfsm;
            mmd.mrtCount      = 3;
            mmd.mrtFormats[0] = mHdrFormat;
            mmd.mrtFormats[1] = mGlowFormat;
            mmd.mrtFormats[2] = mMotionFormat;
            createGraphicsPipelineInto(dev, mmd, &mPipeStage[4], "horizon mesh motion");
        }

        GraphicsPipelineDesc fgd = gd;
        fgd.vert              = fvs;
        fgd.frag              = ffs;
        fgd.depthBiasConstant = 0.f;
        fgd.depthBiasSlope    = 0.f;
        fgd.cullMode          = VK_CULL_MODE_NONE;
        createGraphicsPipelineInto(dev, fgd, &mPipeStage[7], "horizon foliage");

        if (mMotionFormat != VK_FORMAT_UNDEFINED)
        {
            GraphicsPipelineDesc fmd = fgd;
            fmd.frag          = ffsm;
            fmd.mrtCount      = 3;
            fmd.mrtFormats[0] = mHdrFormat;
            fmd.mrtFormats[1] = mGlowFormat;
            fmd.mrtFormats[2] = mMotionFormat;
            createGraphicsPipelineInto(dev, fmd, &mPipeStage[8], "horizon foliage motion");
        }

        GraphicsPipelineDesc sd;
        sd.vert              = stvs;
        sd.frag              = VK_NULL_HANDLE;
        sd.layout            = mShadowLayout;
        sd.noColor           = true;
        sd.depthFormat       = VK_FORMAT_D16_UNORM;
        sd.depthTest         = true;
        sd.depthWrite        = true;
        sd.reverseZ          = false;
        sd.depthCompare      = VK_COMPARE_OP_LESS_OR_EQUAL;
        sd.depthBiasConstant = 1.5f;
        sd.depthBiasSlope    = 2.0f;
        sd.cullMode          = VK_CULL_MODE_NONE;
        createGraphicsPipelineInto(dev, sd, &mPipeStage[5], "horizon shadow terrain");

        GraphicsPipelineDesc smd = sd;
        smd.vert = smvs;
        horizonMeshVI(smd, true);
        createGraphicsPipelineInto(dev, smd, &mPipeStage[6], "horizon shadow mesh");

        GraphicsPipelineDesc sfd = sd;
        sfd.vert = sfvs;
        sfd.frag = sffs;
        createGraphicsPipelineInto(dev, sfd, &mPipeStage[9], "horizon shadow foliage");

        for (VkShaderModule m : {cs, tvs, tfs, tfsm, mvs, mfs, mfsm, fvs, ffs, ffsm, stvs, smvs, sfvs, sffs})
            destroyShaderModuleDeferred(dev, m, nullptr);

        PipelineJobOpts opts;
        opts.what = "horizon";
        opts.gate = false;
        mPipeJob.start(pipelineBatchFlushAsync(dev, opts));
    }

    mGpuAllocReady = true;
    LL_INFOS("VKHorizon") << "Horizon LOD pipelines queued for async compile" << LL_ENDL;
    return false;
}

bool LLCleanHorizonVK::ensureVoxGpu()
{
    if (mVoxGpuReady)
        return true;
    if (mVoxGpuFailed || !mGpuReady || !mCtx || !mCtx->device())
        return false;

    if (mVoxPipeJob.pending())
    {
        if (!mVoxPipeJob.poll())
            return false; // still compiling on background worker
        mVoxCullPipe = mVoxPipeStage[0];
        mVoxTilePipe = mVoxPipeStage[1];
        mVoxCompPipe = mVoxPipeStage[2];
        for (VkPipeline& p : mVoxPipeStage) p = VK_NULL_HANDLE;

        if (!mVoxCullPipe || !mVoxTilePipe || !mVoxCompPipe)
        {
            LL_WARNS("VKHorizon") << "Horizon mesh harvester pipeline compile failed: cull=" << (mVoxCullPipe ? 1 : 0)
                                  << " tile=" << (mVoxTilePipe ? 1 : 0)
                                  << " bake=" << (mVoxCompPipe ? 1 : 0) << LL_ENDL;
            releaseVoxGpu();
            mVoxGpuFailed = true;
            return false;
        }
        mVoxGpuReady = true;
        LL_INFOS("VKHorizon") << "Horizon Layer 2 GPU mesh harvester ready" << LL_ENDL;
        return true;
    }

    if (mVoxAllocReady)
        return false;

    VkDevice dev = mCtx->device();

    mVoxCmdBuf = mCtx->createBuffer(
        kVoxCmdBufBytes,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false, "horizon/harvestJobs");
    mVoxCompactBuf = mCtx->createBuffer(
        kVoxCompactBufBytes,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        false, "horizon/harvestTris");

    if (!mVoxCmdBuf.buffer || !mVoxCompactBuf.buffer)
    {
        releaseVoxGpu();
        return false;
    }

    {
        VkDescriptorSetLayoutBinding vc[5]{};
        for (uint32_t i = 0; i < 5; ++i)
            vc[i] = {i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        ci.bindingCount = 5; ci.pBindings = vc;
        if (vkdCreateSetLayout(dev, &ci, &mDslVoxCull, "mDslHorizonHarvestCull") != VK_SUCCESS)
        { releaseVoxGpu(); return false; }

        VkDescriptorSetLayoutBinding vcp[8]{};
        for (uint32_t i = 0; i < 8; ++i)
            vcp[i] = {i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        ci.bindingCount = 8; ci.pBindings = vcp;
        if (vkdCreateSetLayout(dev, &ci, &mDslVoxCompact, "mDslHorizonHarvestBake") != VK_SUCCESS)
        { releaseVoxGpu(); return false; }
    }

    {
        VkPushConstantRange pcrC{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(LLHorizonFmt::HorizonVoxCullPush)};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.setLayoutCount = 1; li.pSetLayouts = &mDslVoxCull;
        li.pushConstantRangeCount = 1; li.pPushConstantRanges = &pcrC;
        if (vkdCreatePipelineLayout(dev, &li, &mVoxCullLayout, "mHorizonHarvestCullLayout") != VK_SUCCESS)
        { releaseVoxGpu(); return false; }

        VkPushConstantRange pcrP{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(LLHorizonFmt::HorizonHarvestPush)};
        const VkDescriptorSetLayout bsets[3] = {mDslDraw0, mDslDraw1, mDslVoxCompact};
        li.setLayoutCount = 3; li.pSetLayouts = bsets;
        li.pushConstantRangeCount = 1; li.pPushConstantRanges = &pcrP;
        if (vkdCreatePipelineLayout(dev, &li, &mVoxCompLayout, "mHorizonHarvestBakeLayout") != VK_SUCCESS)
        { releaseVoxGpu(); return false; }
    }

    {
        if (mVoxDescPool.create(dev, "horizonHarvestPool",
                                {{mDslVoxCull, 1u}, {mDslVoxCompact, 1u}}) != VK_SUCCESS)
        { releaseVoxGpu(); return false; }
        if (mVoxDescPool.allocate(mDslVoxCull,    &mDsVoxCull)    != VK_SUCCESS ||
            mVoxDescPool.allocate(mDslVoxCompact, &mDsVoxCompact) != VK_SUCCESS)
        { releaseVoxGpu(); return false; }

        VkDescriptorBufferInfo jobBi{mVoxCmdBuf.buffer, 0, kVoxCmdsBytes};
        VkDescriptorBufferInfo cntBi{mVoxCmdBuf.buffer, kVoxCounterOff, 32u};
        VkDescriptorBufferInfo outBi{mVoxCompactBuf.buffer, 0, kVoxCompactDataBytes};
        VkDescriptorBufferInfo outCntBi{mVoxCompactBuf.buffer, kVoxCompactCntOff, 32u};
        VkDescriptorBufferInfo tileEntBi{mVoxCompactBuf.buffer, kVoxTileEntriesOff, kVoxTileEntriesBytes};
        VkDescriptorBufferInfo tilePixBi{mVoxCompactBuf.buffer, kVoxTilePixelsOff, kVoxTilePixelsBytes};
        VkDescriptorBufferInfo folSampBi{mVoxCompactBuf.buffer, kVoxFoliageOff, kVoxFoliageBytes};

        VkWriteDescriptorSet w[9]{};
        for (int k = 0; k < 9; ++k) { w[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[k].descriptorCount = 1; w[k].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; }
        w[0].dstSet = mDsVoxCull;    w[0].dstBinding = 3; w[0].pBufferInfo = &jobBi;
        w[1].dstSet = mDsVoxCull;    w[1].dstBinding = 4; w[1].pBufferInfo = &cntBi;
        w[2].dstSet = mDsVoxCompact; w[2].dstBinding = 0; w[2].pBufferInfo = &jobBi;
        w[3].dstSet = mDsVoxCompact; w[3].dstBinding = 1; w[3].pBufferInfo = &cntBi;
        w[4].dstSet = mDsVoxCompact; w[4].dstBinding = 3; w[4].pBufferInfo = &outBi;
        w[5].dstSet = mDsVoxCompact; w[5].dstBinding = 4; w[5].pBufferInfo = &outCntBi;
        w[6].dstSet = mDsVoxCompact; w[6].dstBinding = 5; w[6].pBufferInfo = &tileEntBi;
        w[7].dstSet = mDsVoxCompact; w[7].dstBinding = 6; w[7].pBufferInfo = &tilePixBi;
        w[8].dstSet = mDsVoxCompact; w[8].dstBinding = 7; w[8].pBufferInfo = &folSampBi;
        vkUpdateDescriptorSets(dev, 9, w, 0, nullptr);
    }

    {
        for (VkPipeline& p : mVoxPipeStage) p = VK_NULL_HANDLE;
        PipelineBatchScope batchScope(dev);

        VkShaderModule vcs = horizonModule(dev, kWorldHorizonVoxCullSpv,    kWorldHorizonVoxCullSpv_bytes,    "kWorldHorizonVoxCullSpv");
        VkShaderModule tcs = horizonModule(dev, kWorldHorizonTileBakeSpv,   kWorldHorizonTileBakeSpv_bytes,   "kWorldHorizonTileBakeSpv");
        VkShaderModule pcs = horizonModule(dev, kWorldHorizonVoxCompactSpv, kWorldHorizonVoxCompactSpv_bytes, "kWorldHorizonVoxCompactSpv");

        if (!vcs || !tcs || !pcs)
        {
            for (VkShaderModule m : {vcs, tcs, pcs})
                if (m) destroyShaderModuleDeferred(dev, m, nullptr);
            LL_WARNS("VKHorizon") << "Horizon mesh harvester shader module creation failed" << LL_ENDL;
            releaseVoxGpu();
            mVoxGpuFailed = true;
            return false;
        }

        createComputePipelineInto(dev, vcs, mVoxCullLayout, 0, nullptr, &mVoxPipeStage[0], "horizon harvest cull");
        createComputePipelineInto(dev, tcs, mVoxCompLayout, 0, nullptr, &mVoxPipeStage[1], "horizon tile bake");
        createComputePipelineInto(dev, pcs, mVoxCompLayout, 0, nullptr, &mVoxPipeStage[2], "horizon harvest bake");

        for (VkShaderModule m : {vcs, tcs, pcs})
            destroyShaderModuleDeferred(dev, m, nullptr);

        PipelineJobOpts opts;
        opts.what = "horizon harvest";
        opts.gate = false;
        mVoxPipeJob.start(pipelineBatchFlushAsync(dev, opts));
    }

    mVoxAllocReady = true;
    LL_INFOS("VKHorizon") << "Horizon Layer 2 GPU mesh harvester pipelines queued for async compile" << LL_ENDL;
    return false;
}

uint64_t LLCleanHorizonVK::currentGridHash() const
{
#if defined(LL_HAS_CLEAN_PIPELINE)
    const std::string gid = LLGridManager::getInstance()->getGridId();
    if (!gid.empty())
        return LLHorizonFmt::hashString64(gid.data(), gid.size());
#endif
    return 0x41474E49u;
}

uint32_t LLCleanHorizonVK::allocateSlotFor(uint64_t handle, float dist)
{
    auto it = mHandleToSlot.find(handle);
    if (it != mHandleToSlot.end())
        return it->second;

    for (uint32_t i = 0; i < LLHorizonFmt::kMaxRegions; ++i)
    {
        if (!mSlots[i].used)
        {
            mSlots[i].used = true;
            mSlots[i].handle = handle;
            mHandleToSlot[handle] = i;
            return i;
        }
    }

    uint32_t victim = UINT32_MAX;
    float worst = dist;
    for (uint32_t i = 0; i < LLHorizonFmt::kMaxRegions; ++i)
    {
        if (mSlots[i].last_dist > worst)
        {
            worst = mSlots[i].last_dist;
            victim = i;
        }
    }
    if (victim == UINT32_MAX)
        return UINT32_MAX;

    freeSlotMeshSpans(mSlots[victim]);
    mHandleToSlot.erase(mSlots[victim].handle);
    mSlots[victim] = ResidentSlot{};
    mSlots[victim].used = true;
    mSlots[victim].handle = handle;
    mHandleToSlot[handle] = victim;
    return victim;
}

void LLCleanHorizonVK::ingestDecodedBlob(uint64_t handle, const uint8_t* data, size_t size,
                                         double now_sec, bool keepLiveMirror)
{
    if (!data || size < sizeof(LLHorizonFmt::BlobHeader))
        return;
    LLHorizonFmt::BlobHeader hdr{};
    std::memcpy(&hdr, data, sizeof(hdr));
    if (hdr.magic != LLHorizonFmt::kMagic || hdr.version != LLHorizonFmt::kVersion ||
        hdr.height_res != LLHorizonFmt::kHeightRes || hdr.albedo_res != LLHorizonFmt::kAlbedoRes)
        return;
    if (size < sizeof(hdr) + kHeightBytes + kAlbedoBytes)
        return;

    const uint32_t slot = allocateSlotFor(handle, 0.f);
    if (slot == UINT32_MAX)
        return;

    ResidentSlot& rs = mSlots[slot];
    freeSlotMeshSpans(rs);
    rs.handle        = handle;
    rs.content_hash  = hdr.content_hash;
    rs.terrain_min_z = hdr.terrain_min_z;
    rs.terrain_max_z = (std::max)(hdr.terrain_max_z, hdr.terrain_min_z + 0.5f);
    rs.water_height  = hdr.water_height;
    rs.mesh_z_base   = hdr.mesh_z_base;
    rs.flags         = (hdr.flags & ~(LLHorizonFmt::kFlagHasMesh | LLHorizonFmt::kFlagHasAtlas | LLHorizonFmt::kFlagHasFoliage))
                     | LLHorizonFmt::kFlagZSpan512;
    rs.chunk_mask    = hdr.chunk_mask;
    rs.atlas_tiles   = 0u;
    rs.loaded_at     = now_sec;

    PendingUpload up;
    up.layer = slot;
    up.heights.resize(LLHorizonFmt::kHeightRes * LLHorizonFmt::kHeightRes);
    up.albedo.resize(kAlbedoBytes);
    std::memcpy(up.heights.data(), data + sizeof(hdr), kHeightBytes);
    std::memcpy(up.albedo.data(),  data + sizeof(hdr) + kHeightBytes, kAlbedoBytes);

    // Parse optional Layer 2 LOD0/1/2 meshes + BC1 tile atlas + foliage cards under kVersion = 1.
    // Supports both 32-bit (reserved[3] == 4) and legacy 16-bit (reserved[3] == 0 or 2) index streams,
    // and auto-normalizes legacy 256 m Z-span blobs to 512 m in memory so mixed-chunk merges match.
    const bool vertStrideOk = (hdr.reserved[2] == (uint32_t)sizeof(LLHorizonFmt::HorizonVertex));
    const uint32_t idxStride = (hdr.reserved[3] == 4u) ? 4u : 2u;
    const bool wasZ256 = ((hdr.flags & LLHorizonFmt::kFlagZSpan512) == 0u);
    size_t off = sizeof(hdr) + kHeightBytes + kAlbedoBytes;
    bool anyMesh = false;
    if (vertStrideOk)
    {
        for (uint32_t l = 0; l < LLHorizonFmt::kLodCount; ++l)
        {
            const size_t vb = (size_t)hdr.lod_vert_count[l] * sizeof(LLHorizonFmt::HorizonVertex);
            const size_t ib = (size_t)hdr.lod_idx_count[l]  * (size_t)idxStride;
            if (vb > 0u && hdr.lod_idx_count[l] >= 3u && off + vb + ib <= size)
            {
                up.lod_verts[l].resize(hdr.lod_vert_count[l]);
                up.lod_indices[l].resize(hdr.lod_idx_count[l]);
                std::memcpy(up.lod_verts[l].data(), data + off, vb);
                if (wasZ256)
                {
                    for (auto& hv : up.lod_verts[l])
                        hv.pz = (uint16_t)(((uint32_t)hv.pz + 1u) >> 1u);
                }
                if (idxStride == 4u)
                {
                    std::memcpy(up.lod_indices[l].data(), data + off + vb, ib);
                }
                else
                {
                    const uint8_t* src16 = data + off + vb;
                    for (uint32_t k = 0u; k < hdr.lod_idx_count[l]; ++k)
                    {
                        uint16_t v16 = 0u;
                        std::memcpy(&v16, src16 + (size_t)k * sizeof(uint16_t), sizeof(uint16_t));
                        up.lod_indices[l][k] = (uint32_t)v16;
                    }
                }
                anyMesh = true;
            }
            off += vb + ib;
        }
        const uint32_t atlasTiles = hdr.reserved[0];
        if (atlasTiles > 0u && atlasTiles <= LLHorizonFmt::kAtlasMaxTiles && off + kAtlasBytes <= size)
        {
            up.atlas_bc1.resize(kAtlasBytes);
            std::memcpy(up.atlas_bc1.data(), data + off, kAtlasBytes);
            up.has_atlas = true;
            rs.atlas_tiles = atlasTiles;
            off += kAtlasBytes;
        }
        const uint32_t folCount = hdr.reserved[1];
        const size_t folBytes = (size_t)folCount * sizeof(LLHorizonFmt::HorizonFoliageCard);
        if (folCount > 0u && folCount <= LLHorizonFmt::kMaxFoliagePerRegion && off + folBytes <= size)
        {
            up.foliage.resize(folCount);
            std::memcpy(up.foliage.data(), data + off, folBytes);
            if (wasZ256)
            {
                for (auto& fc : up.foliage)
                    fc.cz = (uint16_t)(((uint32_t)fc.cz + 1u) >> 1u);
            }
            up.has_foliage = true;
            off += folBytes;
        }
    }
    else
    {
        rs.chunk_mask = 0u;
    }
    up.has_mesh = anyMesh;

    if (keepLiveMirror)
    {
        const bool isNew = (mLiveMirrors.find(handle) == mLiveMirrors.end());
        LiveRegionMirror& lm = mLiveMirrors[handle];
        if (isNew)
            lm.first_seen = now_sec;
        lm.heights      = up.heights;
        lm.albedo       = up.albedo;
        for (uint32_t l = 0; l < LLHorizonFmt::kLodCount; ++l)
        {
            lm.lod_verts[l]   = up.lod_verts[l];
            lm.lod_indices[l] = up.lod_indices[l];
        }
        lm.atlas_bc1    = up.atlas_bc1;
        if (up.has_atlas && lm.tile_hashes.size() < rs.atlas_tiles)
        {
            // Preserve disk-loaded tile occupancy so newly baked chunks append to free slots.
            lm.tile_hashes.resize(rs.atlas_tiles);
            for (uint32_t ti = 0u; ti < rs.atlas_tiles; ++ti)
                if (lm.tile_hashes[ti] == 0ull)
                    lm.tile_hashes[ti] = 0x100000000ull + ti;
        }
        else if (!up.has_atlas)
        {
            lm.tile_hashes.clear();
        }
        lm.foliage      = up.foliage;
        lm.chunk_mask   = rs.chunk_mask;
    }

    // Replace any already-queued upload for this layer so rapid chunk + terrain updates
    // never double-allocate arena spans on the same resident slot.
    bool replaced = false;
    for (auto& existing : mPendingUploads)
    {
        if (existing.layer == up.layer)
        {
            existing = std::move(up);
            replaced = true;
            break;
        }
    }
    if (!replaced)
        mPendingUploads.push_back(std::move(up));
    mShadowDirty = true;
}

void LLCleanHorizonVK::drainAsyncReads(double now_sec)
{
#if defined(LL_HAS_CLEAN_PIPELINE)
    LLWorld* world = LLWorld::getInstance();
    size_t out = 0;
    for (size_t i = 0; i < mAsyncReads.size(); ++i)
    {
        auto* t = static_cast<LLCache::Ticket<LLCache::ReadResult>*>(mAsyncReads[i].ticket);
        if (t && t->isDone())
        {
            const uint64_t handle = mAsyncReads[i].handle;
            LLCache::ReadResult res = t->take();
            delete t;
            mInFlightReads.erase(handle);
            if (res.status == LLCache::Status::OK && !res.bytes.empty())
            {
                const bool isLive = world && world->getRegionFromHandle(handle) != nullptr;
                ingestDecodedBlob(handle, res.bytes.data(), res.bytes.size(), now_sec, isLive);
                ++mStatCacheHit;
            }
        }
        else
        {
            mAsyncReads[out++] = mAsyncReads[i];
        }
    }
    mAsyncReads.resize(out);
#else
    (void)now_sec;
#endif
}

void LLCleanHorizonVK::retireCapture(double now_sec)
{
#if defined(LL_HAS_CLEAN_PIPELINE)
    if (!mCapPending.active || !mCapPending.recorded || mFrameCount < mCapPending.retire_frame)
        return;

    if (mCapReadBuf.mapped && mCapPending.heights.size() == LLHorizonFmt::kHeightRes * LLHorizonFmt::kHeightRes)
    {
        LLHorizonFmt::BlobHeader hdr{};
        hdr.magic         = LLHorizonFmt::kMagic;
        hdr.version       = LLHorizonFmt::kVersion;
        hdr.region_handle = mCapPending.handle;
        hdr.content_hash  = mCapPending.content_hash;
        hdr.terrain_min_z = mCapPending.terrain_min_z;
        hdr.terrain_max_z = mCapPending.terrain_max_z;
        hdr.water_height  = mCapPending.water_height;
        hdr.mesh_z_base   = std::floor((std::min)(mCapPending.water_height, mCapPending.terrain_min_z) - 8.f);
        hdr.flags         = mCapPending.flags | LLHorizonFmt::kFlagZSpan512;
        hdr.chunk_mask    = 0u;
        hdr.height_res    = LLHorizonFmt::kHeightRes;
        hdr.albedo_res    = LLHorizonFmt::kAlbedoRes;

        // Preserve any already-baked Layer 2 chunks, BC1 atlas, and foliage when refreshing Layer 1
        // terrain albedo (after VKTerrBake upgrades from placeholder textures to real ground textures).
        const LiveRegionMirror* prevMirror = nullptr;
        size_t meshBytes = 0u;
        size_t atlasBytes = 0u;
        size_t folBytes = 0u;
        hdr.reserved[2] = (uint32_t)sizeof(LLHorizonFmt::HorizonVertex);
        hdr.reserved[3] = (uint32_t)sizeof(uint32_t);
        auto mit = mLiveMirrors.find(mCapPending.handle);
        if (mit != mLiveMirrors.end())
        {
            const LiveRegionMirror& lm = mit->second;
            bool hasPrevMesh = false;
            for (uint32_t l = 0; l < LLHorizonFmt::kLodCount; ++l)
            {
                if (!lm.lod_verts[l].empty() && lm.lod_indices[l].size() >= 3u)
                    hasPrevMesh = true;
            }
            const bool hasPrevAtlas = (lm.atlas_bc1.size() == kAtlasBytes && !lm.tile_hashes.empty());
            const bool hasPrevFol   = !lm.foliage.empty();
            if (lm.chunk_mask != 0u || hasPrevMesh || hasPrevAtlas || hasPrevFol)
            {
                prevMirror = &lm;
                hdr.chunk_mask = lm.chunk_mask;
                auto sit = mHandleToSlot.find(mCapPending.handle);
                if (sit != mHandleToSlot.end())
                    hdr.mesh_z_base = mSlots[sit->second].mesh_z_base;
                if (hasPrevMesh)
                {
                    hdr.flags |= LLHorizonFmt::kFlagHasMesh;
                    for (uint32_t l = 0; l < LLHorizonFmt::kLodCount; ++l)
                    {
                        hdr.lod_vert_count[l] = (uint32_t)lm.lod_verts[l].size();
                        hdr.lod_idx_count[l]  = (uint32_t)lm.lod_indices[l].size();
                        meshBytes += lm.lod_verts[l].size() * sizeof(LLHorizonFmt::HorizonVertex);
                        meshBytes += lm.lod_indices[l].size() * sizeof(uint32_t);
                    }
                }
                if (hasPrevAtlas)
                {
                    hdr.flags |= LLHorizonFmt::kFlagHasAtlas;
                    hdr.reserved[0] = (uint32_t)lm.tile_hashes.size();
                    atlasBytes = kAtlasBytes;
                }
                if (hasPrevFol)
                {
                    hdr.flags |= LLHorizonFmt::kFlagHasFoliage;
                    hdr.reserved[1] = (uint32_t)lm.foliage.size();
                    folBytes = lm.foliage.size() * sizeof(LLHorizonFmt::HorizonFoliageCard);
                }
            }
        }

        // If Layer 2 chunks already carved roadbeds into prevMirror->heights over the exact same
        // [terrain_min_z, terrain_max_z] range, preserve those depressions across albedo refreshes.
        std::vector<uint16_t> mergedHeights;
        const uint16_t* heightSrc = mCapPending.heights.data();
        if (prevMirror && (prevMirror->chunk_mask & 0xFFFFu) != 0u &&
            prevMirror->heights.size() == mCapPending.heights.size())
        {
            auto sit = mHandleToSlot.find(mCapPending.handle);
            if (sit != mHandleToSlot.end() &&
                std::fabs(mSlots[sit->second].terrain_min_z - mCapPending.terrain_min_z) < 0.05f &&
                std::fabs(mSlots[sit->second].terrain_max_z - mCapPending.terrain_max_z) < 0.05f)
            {
                mergedHeights.resize(mCapPending.heights.size());
                for (size_t i = 0; i < mergedHeights.size(); ++i)
                    mergedHeights[i] = (std::min)(mCapPending.heights[i], prevMirror->heights[i]);
                heightSrc = mergedHeights.data();
            }
        }

        std::vector<U8> blob(sizeof(hdr) + kHeightBytes + kAlbedoBytes + meshBytes + atlasBytes + folBytes);
        U8* dst = blob.data();
        std::memcpy(dst, &hdr, sizeof(hdr));                         dst += sizeof(hdr);
        std::memcpy(dst, heightSrc, kHeightBytes);                   dst += kHeightBytes;
        std::memcpy(dst, mCapReadBuf.mapped, kAlbedoBytes);          dst += kAlbedoBytes;
        if (prevMirror)
        {
            if (meshBytes > 0u)
            {
                for (uint32_t l = 0; l < LLHorizonFmt::kLodCount; ++l)
                {
                    const size_t vb = prevMirror->lod_verts[l].size() * sizeof(LLHorizonFmt::HorizonVertex);
                    const size_t ib = prevMirror->lod_indices[l].size() * sizeof(uint32_t);
                    if (vb) { std::memcpy(dst, prevMirror->lod_verts[l].data(), vb);   dst += vb; }
                    if (ib) { std::memcpy(dst, prevMirror->lod_indices[l].data(), ib); dst += ib; }
                }
            }
            if (atlasBytes > 0u)
            {
                std::memcpy(dst, prevMirror->atlas_bc1.data(), atlasBytes);
                dst += atlasBytes;
            }
            if (folBytes > 0u)
            {
                std::memcpy(dst, prevMirror->foliage.data(), folBytes);
                dst += folBytes;
            }
        }

        ingestDecodedBlob(mCapPending.handle, blob.data(), blob.size(), now_sec, true);
        mBakedHash[mCapPending.handle] = mCapPending.content_hash;
        mBakedTime[mCapPending.handle] = now_sec;
        ++mStatCapDone;
        if (mStatCapDone == 1u)
        {
            U32 rx = 0, ry = 0;
            from_region_handle(mCapPending.handle, &rx, &ry);
            LL_INFOS("VKHorizon") << "First Layer 1 region captured (" << (rx / 256u) << "," << (ry / 256u)
                                  << ") z=[" << mCapPending.terrain_min_z << "," << mCapPending.terrain_max_z
                                  << "] water=" << mCapPending.water_height << LL_ENDL;
        }

        if (LLCache::Store* store = SLCacheStore::instance().store())
        {
            if (store->isOpen() && !store->readOnly())
            {
                const LLUUID keyId = LLHorizonFmt::makeRegionKey(mLastGridHash, mCapPending.handle);
                LLHorizonFmt::CacheMeta meta{hdr.content_hash, hdr.flags, hdr.chunk_mask};
                LLCache::WriteOptions wopt;
                wopt.priority = LLCache::Priority::LOW;
                wopt.meta     = reinterpret_cast<const U8*>(&meta);
                wopt.meta_len = (U8)sizeof(meta);
                store->write(LLCache::Key(keyId, LLCache::Kind::HORIZON, 0),
                             LLCache::WriteSource::take(std::move(blob)), wopt);
                ++mStatCacheWr;
            }
        }
    }
    mCapPending = PendingCapture{};
#else
    (void)now_sec;
#endif
}

void LLCleanHorizonVK::retireVoxelBake(double now_sec)
{
    if (!mVoxPending.active || !mVoxPending.recorded || mFrameCount < mVoxPending.retire_frame)
        return;

    const PendingVoxelBake done = mVoxPending;
    mVoxPending = PendingVoxelBake{};

    if (!mVoxCompactBuf.mapped || mMeshWorkerBusy.load())
        return;

    const auto* base = static_cast<const uint8_t*>(mVoxCompactBuf.mapped);
    uint32_t counts[5] = {};
    std::memcpy(counts, base + kVoxCompactCntOff, sizeof(counts));
    const uint32_t rawTriCount   = counts[0];
    const uint32_t whiteTriCount = counts[1];
    const uint32_t tileCount     = counts[2];
    const uint32_t rawFolCount   = counts[3];
    const uint32_t rawJobCount   = counts[4];
    const uint32_t triCount = (std::min)(rawTriCount, LLHorizonFmt::kHarvestMaxTris);
    const uint32_t folCount = (std::min)(rawFolCount, LLHorizonFmt::kHarvestMaxFoliage);

    if (rawJobCount > LLHorizonFmt::kHarvestMaxJobs || rawTriCount > LLHorizonFmt::kHarvestMaxTris)
    {
        ++mStatHarvestCaps;
        if (mStatHarvestCaps <= 8u)
        {
            U32 rx = 0, ry = 0;
            from_region_handle(done.handle, &rx, &ry);
            LL_WARNS("VKHorizon") << "Chunk harvest hit per-chunk cap (" << (rx / 256u) << "," << (ry / 256u)
                                  << ") chunk=(" << done.chunk_x << "," << done.chunk_y
                                  << ") jobs=" << rawJobCount << "/" << LLHorizonFmt::kHarvestMaxJobs
                                  << " rawTris=" << rawTriCount << "/" << LLHorizonFmt::kHarvestMaxTris << LL_ENDL;
        }
    }

    auto sit = mHandleToSlot.find(done.handle);
    auto mit = mLiveMirrors.find(done.handle);
    if (sit == mHandleToSlot.end() || mit == mLiveMirrors.end())
        return;

    const uint32_t cidx = done.chunk_y * LLHorizonFmt::kChunksPerSide + done.chunk_x;
    LiveRegionMirror& lm = mit->second;
    const bool sweepIdle = LLCleanIngest::instance().isSweepIdle();

    if (!done.full_coverage && rawTriCount == 0u && folCount == 0u)
    {
        if (cidx < 16u)
        {
            lm.chunk_defer_reason[cidx] = sweepIdle ? 0u : 2u;
            lm.chunk_retry_after[cidx]  = now_sec + 4.0;
        }
        return;
    }
    const bool whiteDeferred = (rawTriCount >= 32u && whiteTriCount * 4u > rawTriCount) ||
                               (rawTriCount < 32u && whiteTriCount >= 12u);
    const bool emptyDeferred = (rawTriCount == 0u && folCount == 0u) &&
                               (!sweepIdle || (now_sec - lm.first_seen) < 12.0);
    if (whiteDeferred && cidx < 16u && lm.chunk_retries[cidx] < 5u)
    {
        ++lm.chunk_retries[cidx];
        ++mStatTexDefers;
        lm.chunk_defer_reason[cidx] = 1u;
        lm.chunk_retry_after[cidx]  = now_sec + 4.0;
        return;
    }
    if (emptyDeferred && cidx < 16u && lm.chunk_retries[cidx] < 3u)
    {
        ++lm.chunk_retries[cidx];
        ++mStatLoadDefers;
        lm.chunk_defer_reason[cidx] = 2u;
        lm.chunk_retry_after[cidx]  = now_sec + 4.5;
        return;
    }

    // Never latch permanent full_coverage while >25% of harvested triangles are still on 1x1
    // streaming texture placeholders; bake a preliminary proxy now and re-harvest once loaded.
    const bool effectiveFull = done.full_coverage && !whiteDeferred;

    mLastChunkRawTris = triCount;
    mLastChunkTiles   = tileCount;
    mLastChunkFoliage = folCount;
    ++mStatVoxBakes;
    if (mStatVoxBakes <= 12u)
    {
        U32 rx = 0, ry = 0;
        from_region_handle(done.handle, &rx, &ry);
        LL_INFOS("VKHorizon") << "Chunk harvested (" << (rx / 256u) << "," << (ry / 256u)
                              << ") chunk=(" << done.chunk_x << "," << done.chunk_y
                              << ") full=" << (effectiveFull ? 1 : 0)
                              << " jobs=" << rawJobCount
                              << " rawTris=" << triCount << " white=" << whiteTriCount
                              << " tiles=" << tileCount << " foliage=" << folCount << LL_ENDL;
    }
    bool forceReplace = false;
    if (cidx < 16u)
    {
        lm.chunk_defer_reason[cidx]  = whiteDeferred ? 1u : 0u;
        lm.chunk_needs_recheck[cidx] = (effectiveFull && (!sweepIdle || whiteTriCount > 0u)) ? 1u : 0u;
        lm.chunk_retry_after[cidx]   = now_sec + (whiteDeferred ? 7.0 : (effectiveFull ? 9.0 : 3.5));
        if (effectiveFull && (lm.chunk_mask & (1u << cidx)) != 0u)
        {
            ++lm.chunk_upgrade_tries[cidx];
            forceReplace = (lm.chunk_upgrade_tries[cidx] >= 2u);
        }
    }

    const ResidentSlot& rs = mSlots[sit->second];

    LLHorizonMesh::ChunkBuildInput input;
    input.region_handle    = done.handle;
    input.content_hash     = done.content_hash;
    input.chunk_x          = done.chunk_x;
    input.chunk_y          = done.chunk_y;
    input.terrain_min_z    = rs.terrain_min_z;
    input.terrain_max_z    = rs.terrain_max_z;
    input.water_height     = rs.water_height;
    input.mesh_z_base      = rs.mesh_z_base;
    input.flags            = rs.flags;
    input.prev_chunk_mask  = lm.chunk_mask;
    input.lod0_tri_budget  = currentChunkTriBudget();
    input.full_coverage    = effectiveFull;
    input.force_replace    = forceReplace;
    input.terrain_heights  = lm.heights;
    input.terrain_albedo   = lm.albedo;
    input.prev_atlas_bc1   = lm.atlas_bc1;
    input.prev_tile_hashes = lm.tile_hashes;
    input.prev_foliage     = lm.foliage;
    for (uint32_t l = 0; l < LLHorizonFmt::kLodCount; ++l)
    {
        input.prev_lod_verts[l]   = lm.lod_verts[l];
        input.prev_lod_indices[l] = lm.lod_indices[l];
    }
    input.baked_tris.resize(triCount);
    if (triCount > 0u)
    {
        std::memcpy(input.baked_tris.data(), base, (size_t)triCount * sizeof(LLHorizonFmt::BakedTri));
    }
    if (tileCount > 0u)
    {
        input.chunk_tiles.resize(LLHorizonFmt::kChunkMaxTiles);
        std::memcpy(input.chunk_tiles.data(), base + kVoxTileEntriesOff, kVoxTileEntriesBytes);
        input.chunk_tile_pixels.resize((size_t)LLHorizonFmt::kChunkMaxTiles * 32u * 32u);
        std::memcpy(input.chunk_tile_pixels.data(), base + kVoxTilePixelsOff, kVoxTilePixelsBytes);
    }
    if (folCount > 0u)
    {
        input.foliage_samples.resize(folCount);
        std::memcpy(input.foliage_samples.data(), base + kVoxFoliageOff, (size_t)folCount * sizeof(LLHorizonFmt::FoliageSample));
    }

    if (mMeshWorker.joinable())
        mMeshWorker.join();
    mWorkerRegionHandle = done.handle;
    mWorkerChunkX       = done.chunk_x;
    mWorkerChunkY       = done.chunk_y;
    mMeshWorkerBusy.store(true);
    mMeshWorker = std::thread([this, in = std::move(input)]() mutable {
        LLHorizonMesh::RegionMeshResult out = LLHorizonMesh::buildRegionMesh(in);
        {
            std::lock_guard<std::mutex> lk(mMeshResultMtx);
            mMeshResult = std::move(out);
            mMeshResultReady = true;
        }
        mMeshWorkerBusy.store(false);
    });
}

void LLCleanHorizonVK::drainMeshWorker(double now_sec)
{
#if defined(LL_HAS_CLEAN_PIPELINE)
    LLHorizonMesh::RegionMeshResult res;
    {
        std::lock_guard<std::mutex> lk(mMeshResultMtx);
        if (!mMeshResultReady)
            return;
        res = std::move(mMeshResult);
        mMeshResultReady = false;
    }

    if (!res.serialized_blob.empty())
    {
        LLWorld* world = LLWorld::getInstance();
        const bool isLive = world && world->getRegionFromHandle(res.region_handle) != nullptr;
        ingestDecodedBlob(res.region_handle, res.serialized_blob.data(), res.serialized_blob.size(), now_sec, isLive);
        if (isLive)
        {
            auto mit = mLiveMirrors.find(res.region_handle);
            if (mit != mLiveMirrors.end())
                mit->second.tile_hashes = res.tile_hashes;
        }
        ++mStatVoxDone;
        mLastChunkKeptTris = res.chunk_kept_tris;
        if (mStatVoxDone == 1u)
        {
            U32 rx = 0, ry = 0;
            from_region_handle(res.region_handle, &rx, &ry);
            LL_INFOS("VKHorizon") << "First Layer 2 chunk mesh built (" << (rx / 256u) << "," << (ry / 256u)
                                  << ") chunk_mask=0x" << std::hex << res.chunk_mask << std::dec
                                  << " tris=" << (res.lod_indices[0].size() / 3u) << "/"
                                  << (res.lod_indices[1].size() / 3u) << "/"
                                  << (res.lod_indices[2].size() / 3u)
                                  << " tiles=" << res.tile_hashes.size()
                                  << " foliage=" << res.foliage.size() << LL_ENDL;
        }

        if (LLCache::Store* store = SLCacheStore::instance().store())
        {
            if (store->isOpen() && !store->readOnly())
            {
                const LLUUID keyId = LLHorizonFmt::makeRegionKey(mLastGridHash, res.region_handle);
                LLHorizonFmt::CacheMeta meta{res.content_hash, res.flags, res.chunk_mask};
                LLCache::WriteOptions wopt;
                wopt.priority = LLCache::Priority::LOW;
                wopt.meta     = reinterpret_cast<const U8*>(&meta);
                wopt.meta_len = (U8)sizeof(meta);
                store->write(LLCache::Key(keyId, LLCache::Kind::HORIZON, 0),
                             LLCache::WriteSource::take(std::move(res.serialized_blob)), wopt);
                ++mStatCacheWr;
            }
        }
    }
#else
    (void)now_sec;
#endif
}

void LLCleanHorizonVK::tick(const std::vector<TerrBakeSource>& terrSources,
                            const float cam_origin[3],
                            float render_far,
                            bool suppress,
                            bool vram_hard_pressure,
                            double now_sec)
{
#if !defined(LL_HAS_CLEAN_PIPELINE)
    (void)terrSources; (void)cam_origin; (void)render_far; (void)suppress; (void)vram_hard_pressure; (void)now_sec;
    return;
#else
    static LLCachedControl<bool> s_horizonOn(gSavedSettings, "RenderVKHorizonLOD", false);
    static LLCachedControl<F32>  s_horizonDist(gSavedSettings, "RenderVKHorizonDistance", 2048.f);
    static LLCachedControl<bool> s_clearCache(gSavedSettings, "RenderVKHorizonClearCache", false);
    static LLCachedControl<bool> s_statusHud(gSavedSettings, "RenderVKHorizonStatusHud", false);
    static bool s_lastStatusHud = false;

    mLastRenderFar  = render_far;
    mVramHardPaused = vram_hard_pressure;

    const bool wantHud = (bool)s_statusHud;
    if (wantHud != s_lastStatusHud)
    {
        s_lastStatusHud = wantHud;
        if (wantHud)
            LLFloaterReg::showInstance("horizon_inspector");
        else
            LLFloaterReg::hideInstance("horizon_inspector");
    }

    if (s_clearCache)
    {
        gSavedSettings.setBOOL("RenderVKHorizonClearCache", FALSE);
        clearCache();
    }

    auto publishTelemetry = [&]() {
        Telemetry snap{};
        getTelemetry(snap);
        std::lock_guard<std::mutex> lk(gHorizonTelemetryMtx);
        gHorizonTelemetry = snap;
    };

    if (!s_horizonOn || vram_hard_pressure)
    {
        if (mGpuAllocReady || mGpuReady || mPipeJob.pending())
            releaseGpu();
        mDrawReady = false;
        publishTelemetry();
        return;
    }

    if (suppress)
        return;

    // Recycle deferred Layer 2 mesh arena spans once in-flight frames have retired.
    if (!mDeferredSpans.empty())
    {
        size_t w = 0;
        for (size_t i = 0; i < mDeferredSpans.size(); ++i)
        {
            if (mFrameCount >= mDeferredSpans[i].retire_frame)
            {
                mVertAlloc.free(mDeferredSpans[i].vspan);
                mIdxAlloc.free(mDeferredSpans[i].ispan);
                mFolAlloc.free(mDeferredSpans[i].fspan);
            }
            else
            {
                mDeferredSpans[w++] = mDeferredSpans[i];
            }
        }
        mDeferredSpans.resize(w);
    }

    if (!ensureGpu())
        return;

    resizeMeshArenaIfNeeded(now_sec);

    // Cancel any unrecorded capture if its TerrBake source image rotated before recording.
    if (mCapPending.active && !mCapPending.recorded)
    {
        bool stillValid = false;
        for (const auto& ts : terrSources)
        {
            if (ts.handle == mCapPending.handle && ts.albedo_img == mCapPending.src_img && ts.albedo_res == mCapPending.src_res)
            {
                stillValid = true;
                break;
            }
        }
        if (!stillValid)
            mCapPending = PendingCapture{};
    }

    const uint64_t ghash = currentGridHash();
    if (ghash != mLastGridHash)
    {
        mLastGridHash = ghash;
        for (auto& s : mSlots) { freeSlotMeshSpans(s); s = ResidentSlot{}; }
        mHandleToSlot.clear();
        mBakedHash.clear();
        mBakedTime.clear();
        mLiveMirrors.clear();
        mPendingUploads.clear();
        mLastScanTime = -1.0;
        mShadowDirty = true;
    }

    drainAsyncReads(now_sec);
    retireCapture(now_sec);
    retireVoxelBake(now_sec);
    drainMeshWorker(now_sec);

    LLWorld* world = LLWorld::getInstance();
    LLViewerRegion* curReg = gAgent.getRegion();
    if (!world || !curReg)
        return;

    // Prune live mirrors for regions that left LLWorld to keep CPU RAM bounded.
    for (auto it = mLiveMirrors.begin(); it != mLiveMirrors.end();)
    {
        if (!world->getRegionFromHandle(it->first))
            it = mLiveMirrors.erase(it);
        else
            ++it;
    }

    LLCache::Store* store = SLCacheStore::instance().store();

    // Re-hydrate live mirrors for live regions whose resident slot still has unbaked chunks
    // or whose live terrain albedo hash changed after returning from outside LLWorld.
    for (LLViewerRegion* reg : world->getRegionList())
    {
        if (!reg || !reg->isAlive() || reg->getWidth() > 257.f)
            continue;
        const uint64_t handle = reg->getHandle();
        if (mLiveMirrors.count(handle) || mInFlightReads.count(handle))
            continue;
        auto sit = mHandleToSlot.find(handle);
        if (sit == mHandleToSlot.end())
            continue;
        bool terrDirty = false;
        for (const auto& ts : terrSources)
        {
            if (ts.handle == handle && ts.content != 0u && ts.content != mSlots[sit->second].content_hash)
            {
                terrDirty = true;
                break;
            }
        }
        if ((mSlots[sit->second].chunk_mask >> 16u) == 0xFFFFu && !terrDirty)
            continue;
        if (store && store->isOpen() && store->ready())
        {
            const LLUUID keyId = LLHorizonFmt::makeRegionKey(mLastGridHash, handle);
            if (store->exists(LLCache::Key(keyId, LLCache::Kind::HORIZON, 0)))
            {
                if (mAsyncReads.size() < 4u)
                {
                    auto* ticket = new LLCache::Ticket<LLCache::ReadResult>(
                        store->read(LLCache::Key(keyId, LLCache::Kind::HORIZON, 0), LLCache::Priority::NORMAL));
                    mAsyncReads.push_back({handle, ticket});
                    mInFlightReads.insert(handle);
                }
                continue;
            }
        }
        // Not in store yet: allow Step 2 to recapture Layer 1 and populate mLiveMirrors.
        mBakedHash.erase(handle);
        mBakedTime.erase(handle);
    }

    const float horizon_dist = std::clamp((float)s_horizonDist, 512.f, 4096.f);
    const LLVector3d cam_global = gAgent.getPosGlobalFromAgent(LLVector3(cam_origin[0], cam_origin[1], cam_origin[2]));
    const int64_t cam_gx = (int64_t)std::floor(cam_global.mdV[VX] / 256.0);
    const int64_t cam_gy = (int64_t)std::floor(cam_global.mdV[VY] / 256.0);

    const float evict_r = horizon_dist + 512.f;
    for (uint32_t i = 0; i < LLHorizonFmt::kMaxRegions; ++i)
    {
        if (!mSlots[i].used) continue;
        U32 rx_m = 0, ry_m = 0;
        from_region_handle(mSlots[i].handle, &rx_m, &ry_m);
        const float dx = (float)((double)rx_m + 128.0 - cam_global.mdV[VX]);
        const float dy = (float)((double)ry_m + 128.0 - cam_global.mdV[VY]);
        const float d = std::sqrt(dx * dx + dy * dy);
        mSlots[i].last_dist = d;
        if (d > evict_r)
        {
            freeSlotMeshSpans(mSlots[i]);
            mHandleToSlot.erase(mSlots[i].handle);
            mSlots[i] = ResidentSlot{};
            mShadowDirty = true;
        }
    }

    // 1. Scan nearby grid cells against SLCacheStore index (zero disk I/O for unvisited cells).
    if (store && store->isOpen() && store->ready() &&
        (mLastScanTime < 0.0 || now_sec - mLastScanTime >= 0.5) &&
        mAsyncReads.size() < 4u)
    {
        mLastScanTime = now_sec;
        const int radius_cells = (std::min)(16, (int)std::ceil((horizon_dist + 256.f) / 256.f));
        struct Candidate { uint64_t handle; float dist2; };
        std::vector<Candidate> cands;
        for (int dy = -radius_cells; dy <= radius_cells; ++dy)
        {
            for (int dx = -radius_cells; dx <= radius_cells; ++dx)
            {
                const int64_t gx = cam_gx + dx;
                const int64_t gy = cam_gy + dy;
                if (gx < 0 || gy < 0) continue;
                const uint64_t handle = to_region_handle((U32)(gx * 256), (U32)(gy * 256));
                if (mHandleToSlot.count(handle) || mInFlightReads.count(handle))
                    continue;
                const float cx = (float)(dx * 256);
                const float cy = (float)(dy * 256);
                const float d2 = cx * cx + cy * cy;
                if (d2 > (horizon_dist + 384.f) * (horizon_dist + 384.f))
                    continue;
                const LLUUID keyId = LLHorizonFmt::makeRegionKey(mLastGridHash, handle);
                if (store->exists(LLCache::Key(keyId, LLCache::Kind::HORIZON, 0)))
                    cands.push_back({handle, d2});
            }
        }
        std::sort(cands.begin(), cands.end(), [](const Candidate& a, const Candidate& b) { return a.dist2 < b.dist2; });
        for (const auto& c : cands)
        {
            if (mAsyncReads.size() >= 4u)
                break;
            const LLUUID keyId = LLHorizonFmt::makeRegionKey(mLastGridHash, c.handle);
            auto* ticket = new LLCache::Ticket<LLCache::ReadResult>(
                store->read(LLCache::Key(keyId, LLCache::Kind::HORIZON, 0), LLCache::Priority::LOW));
            mAsyncReads.push_back({c.handle, ticket});
            mInFlightReads.insert(c.handle);
        }
    }

    // 2. Schedule Layer 1 terrain+water capture for uncached live regions, and refresh Layer 1
    //    when VKTerrBake upgrades from unloaded placeholder textures to real ground textures
    //    (rate-limited >= 3 s; retireCapture preserves any existing Layer 2 chunk meshes).
    if (!mCapPending.active && !SLBench::replayDrivesWorld() && !terrSources.empty())
    {
        for (const auto& ts : terrSources)
        {
            if (!ts.albedo_img || ts.albedo_res == 0u || ts.content == 0u)
                continue;
            if (mInFlightReads.count(ts.handle))
                continue;
            auto bhit = mBakedHash.find(ts.handle);
            if (bhit != mBakedHash.end() && bhit->second == ts.content)
                continue;

            auto sit = mHandleToSlot.find(ts.handle);
            if (sit == mHandleToSlot.end())
            {
                // If already on disk, let Step 1 load it first so we never clobber cached Layer 2 meshes.
                if (store && store->isOpen() && store->ready())
                {
                    const LLUUID keyId = LLHorizonFmt::makeRegionKey(mLastGridHash, ts.handle);
                    if (store->exists(LLCache::Key(keyId, LLCache::Kind::HORIZON, 0)))
                        continue;
                }
            }
            else
            {
                if (mSlots[sit->second].content_hash == ts.content)
                {
                    mBakedHash[ts.handle] = ts.content;
                    continue;
                }
                // Wait for live mirror re-hydration if this slot already has baked Layer 2 chunks,
                // so retireCapture can preserve them when writing the refreshed terrain albedo.
                if ((mSlots[sit->second].chunk_mask & 0xFFFFu) != 0u && !mLiveMirrors.count(ts.handle))
                    continue;
                auto btit = mBakedTime.find(ts.handle);
                if (btit != mBakedTime.end() && (now_sec - btit->second) < 3.0)
                    continue;
            }

            LLViewerRegion* reg = world->getRegionFromHandle(ts.handle);
            if (!reg || !reg->isAlive() || reg->getWidth() > 257.f)
                continue;
            LLSurface& land = reg->getLand();
            if (land.getGridsPerEdge() <= 0)
                continue;

            constexpr uint32_t kN = LLHorizonFmt::kHeightRes;
            std::vector<float> rawH((size_t)kN * kN);
            U32 rx_m = 0, ry_m = 0;
            from_region_handle(ts.handle, &rx_m, &ry_m);
            float minZ = 1e9f, maxZ = -1e9f;
            for (uint32_t iy = 0; iy < kN; ++iy)
            {
                const float y = (iy == kN - 1u) ? 256.f : (float)iy * 2.f;
                for (uint32_t ix = 0; ix < kN; ++ix)
                {
                    const float x = (ix == kN - 1u) ? 256.f : (float)ix * 2.f;
                    float z = 0.f;
                    if (ix == kN - 1u || iy == kN - 1u)
                    {
                        const float gz = world->resolveLandHeightGlobal(LLVector3d((double)rx_m + x, (double)ry_m + y, 0.0));
                        z = (gz > 0.f && std::isfinite(gz))
                          ? gz
                          : land.resolveHeightRegion((std::min)(x, 255.99f), (std::min)(y, 255.99f));
                    }
                    else
                    {
                        z = land.resolveHeightRegion(x, y);
                    }
                    rawH[(size_t)iy * kN + ix] = z;
                    if (z < minZ) minZ = z;
                    if (z > maxZ) maxZ = z;
                }
            }
            if (!(maxZ >= minZ) || !std::isfinite(minZ) || !std::isfinite(maxZ))
                continue;
            // Reserve 1.5 m below the lowest terrain sample so Layer 2 roadbed heightfield carving
            // never saturates uint16_t = 0 on roads sitting near the region's minimum elevation.
            minZ -= 1.5f;
            if (maxZ - minZ < 0.5f) maxZ = minZ + 0.5f;

            const float invSpan = 65535.f / (maxZ - minZ);
            mCapPending.heights.resize((size_t)kN * kN);
            for (size_t i = 0; i < rawH.size(); ++i)
            {
                const float q = std::clamp((rawH[i] - minZ) * invSpan, 0.f, 65535.f);
                mCapPending.heights[i] = (uint16_t)(q + 0.5f);
            }

            const float waterZ = land.getWaterHeight();
            mCapPending.active        = true;
            mCapPending.recorded      = false;
            mCapPending.handle        = ts.handle;
            mCapPending.content_hash  = ts.content;
            mCapPending.src_img       = ts.albedo_img;
            mCapPending.src_res       = ts.albedo_res;
            mCapPending.terrain_min_z = minZ;
            mCapPending.terrain_max_z = maxZ;
            mCapPending.water_height  = waterZ;
            mCapPending.flags         = LLHorizonFmt::kFlagHasTerrain
                                      | ((minZ < waterZ + 0.5f) ? LLHorizonFmt::kFlagHasWater : 0u);
            mBakedTime[ts.handle]     = now_sec;
            break;
        }
    }

    // 3. Schedule one Phase 3 64 m chunk harvest for a nearby live region.
    //    Test each chunk's 4 quadrants (32x32 m) in 3D against LLVOCache's rear 360-degree sphere
    //    AND front frustum within RenderFarClip over the full 512 m vertical column.
    const bool sweepIdle = LLCleanIngest::instance().isSweepIdle();
    const double voxInterval = sweepIdle ? 0.05 : 0.20;
    {
        LLViewerCamera* vcam   = LLViewerCamera::getInstance();
        const float rearR      = (std::max)(LLVOCacheEntry::sRearFarRadius - 1.f, 18.f);
        const float rearR2     = rearR * rearR;
        const float frontLoadR = (std::max)(render_far + 6.f, 64.f);
        const float frontLoadR2= frontLoadR * frontLoadR;

        for (auto& kv : mLiveMirrors)
        {
            const uint64_t handle = kv.first;
            LiveRegionMirror& lm = kv.second;
            auto sit = mHandleToSlot.find(handle);
            if (sit == mHandleToSlot.end())
                continue;
            LLViewerRegion* reg = world->getRegionFromHandle(handle);
            if (!reg || !reg->isAlive() || reg->getWidth() > 257.f)
                continue;

            const ResidentSlot& rs = mSlots[sit->second];
            const LLVector3 regOrig = reg->getOriginAgent();
            const float colMidZ  = rs.mesh_z_base + 256.f;
            const float colHalfZ = 256.f;
            const float sampleZ  = std::clamp(cam_origin[2],
                                              rs.terrain_min_z,
                                              (std::max)(rs.terrain_max_z + 18.f, rs.water_height + 6.f));
            const float dz = sampleZ - cam_origin[2];
            const float dz2 = dz * dz;

            for (uint32_t cy = 0; cy < LLHorizonFmt::kChunksPerSide; ++cy)
            {
                for (uint32_t cx = 0; cx < LLHorizonFmt::kChunksPerSide; ++cx)
                {
                    const uint32_t cidx = cy * LLHorizonFmt::kChunksPerSide + cx;
                    if (((lm.chunk_mask >> 16u) & (1u << cidx)) != 0u && lm.chunk_needs_recheck[cidx] == 0u)
                    {
                        lm.chunk_live_quads[cidx] = 4u;
                        continue;
                    }

                    const float cminX = regOrig.mV[VX] + (float)cx * 64.f;
                    const float cminY = regOrig.mV[VY] + (float)cy * 64.f;

                    uint32_t liveQuads = 0u;
                    LLVector4a qRad4a;
                    qRad4a.set(18.f, 18.f, colHalfZ);
                    for (uint32_t qy = 0u; qy < 2u; ++qy)
                    {
                        for (uint32_t qx = 0u; qx < 2u; ++qx)
                        {
                            const float px = cminX + 16.f + (float)qx * 32.f;
                            const float py = cminY + 16.f + (float)qy * 32.f;
                            const float qDx = px - cam_origin[0];
                            const float qDy = py - cam_origin[1];
                            const float qCenterD2 = qDx * qDx + qDy * qDy + dz2;
                            const float qFarDx = (std::max)(std::fabs(px - 12.f - cam_origin[0]), std::fabs(px + 12.f - cam_origin[0]));
                            const float qFarDy = (std::max)(std::fabs(py - 12.f - cam_origin[1]), std::fabs(py + 12.f - cam_origin[1]));
                            const float qFarD2 = qFarDx * qFarDx + qFarDy * qFarDy + dz2;

                            LLVector4a qCen4a;
                            qCen4a.set(px, py, colMidZ);
                            const bool qInRear  = (qFarD2 <= rearR2);
                            const bool qInFront = (qCenterD2 <= frontLoadR2) &&
                                                  (!vcam || vcam->AABBInFrustumNoFarClip(qCen4a, qRad4a) > 0);
                            if (qInRear || qInFront)
                                ++liveQuads;
                        }
                    }

                    lm.chunk_live_quads[cidx] = (uint8_t)liveQuads;
                    const bool allCornersActive = (liveQuads == 4u);
                    const bool anyActive        = (liveQuads >= 1u);

                    if (allCornersActive)
                    {
                        if (lm.chunk_full_since[cidx] <= 0.0)
                            lm.chunk_full_since[cidx] = now_sec;
                    }
                    else
                    {
                        lm.chunk_full_since[cidx] = 0.0;
                    }

                    if (anyActive)
                    {
                        if (lm.chunk_any_since[cidx] <= 0.0)
                            lm.chunk_any_since[cidx] = now_sec;
                    }
                    else
                    {
                        lm.chunk_any_since[cidx] = 0.0;
                    }
                }
            }
        }
    }

    if (!mVoxPending.active && !mMeshWorkerBusy.load() && !SLBench::replayDrivesWorld() &&
        (mLastVoxTime < 0.0 || now_sec - mLastVoxTime >= voxInterval))
    {
        const double needDwell = sweepIdle ? 0.30 : 0.85;
        int bestTier = 99;
        float bestD2 = 1e30f;
        bool found = false;
        PendingVoxelBake pick{};

        for (const auto& kv : mLiveMirrors)
        {
            const uint64_t handle = kv.first;
            const LiveRegionMirror& lm = kv.second;
            if (!sweepIdle && (now_sec - lm.first_seen) < 1.2)
                continue;
            auto sit = mHandleToSlot.find(handle);
            if (sit == mHandleToSlot.end())
                continue;
            LLViewerRegion* reg = world->getRegionFromHandle(handle);
            if (!reg || !reg->isAlive() || reg->getWidth() > 257.f)
                continue;

            const ResidentSlot& rs = mSlots[sit->second];
            const LLVector3 regOrig = reg->getOriginAgent();
            for (uint32_t cy = 0; cy < LLHorizonFmt::kChunksPerSide; ++cy)
            {
                for (uint32_t cx = 0; cx < LLHorizonFmt::kChunksPerSide; ++cx)
                {
                    const uint32_t cidx = cy * LLHorizonFmt::kChunksPerSide + cx;
                    const uint32_t bit = 1u << cidx;
                    const uint32_t fullBit = bit << 16u;
                    const bool isFull = ((lm.chunk_mask & fullBit) != 0u);
                    if (isFull && lm.chunk_needs_recheck[cidx] == 0u)
                        continue;
                    if (lm.chunk_retry_after[cidx] > now_sec)
                        continue;

                    const bool isBaked   = ((lm.chunk_mask & bit) != 0u);
                    const bool fullReady = (lm.chunk_full_since[cidx] > 0.0) && ((now_sec - lm.chunk_full_since[cidx]) >= needDwell);
                    const bool anyReady  = (lm.chunk_any_since[cidx]  > 0.0) && ((now_sec - lm.chunk_any_since[cidx])  >= needDwell);

                    int tier = 99;
                    bool fullCov = false;
                    if (!isBaked && fullReady)                                    { tier = 0; fullCov = true; }
                    else if (isBaked && !isFull && fullReady)                     { tier = 1; fullCov = true; }
                    else if (!isBaked && anyReady)                                { tier = 2; fullCov = false; }
                    else if (isBaked && !isFull && anyReady && lm.chunk_live_quads[cidx] >= 2u) { tier = 3; fullCov = false; }
                    else if (isFull && lm.chunk_needs_recheck[cidx] != 0u && fullReady && sweepIdle) { tier = 4; fullCov = true; }
                    else continue;

                    const float cminX = regOrig.mV[VX] + (float)cx * 64.f;
                    const float cminY = regOrig.mV[VY] + (float)cy * 64.f;
                    const float dx = (cminX + 32.f) - cam_origin[0];
                    const float dy = (cminY + 32.f) - cam_origin[1];
                    const float d2 = dx * dx + dy * dy;
                    if (tier < bestTier || (tier == bestTier && d2 < bestD2))
                    {
                        bestTier = tier;
                        bestD2   = d2;
                        found    = true;
                        pick.active        = true;
                        pick.recorded      = false;
                        pick.full_coverage = fullCov;
                        pick.handle        = handle;
                        pick.content_hash  = rs.content_hash;
                        pick.chunk_x       = cx;
                        pick.chunk_y       = cy;
                        pick.chunk_min[0]  = cminX;
                        pick.chunk_min[1]  = cminY;
                        pick.chunk_min[2]  = rs.mesh_z_base;
                        pick.chunk_max[0]  = cminX + 64.f;
                        pick.chunk_max[1]  = cminY + 64.f;
                        pick.chunk_max[2]  = rs.mesh_z_base + 512.f;
                    }
                }
            }
        }
        if (found && ensureVoxGpu())
        {
            if (bestTier == 4)
            {
                auto mit = mLiveMirrors.find(pick.handle);
                if (mit != mLiveMirrors.end())
                    mit->second.chunk_needs_recheck[pick.chunk_y * LLHorizonFmt::kChunksPerSide + pick.chunk_x] = 0u;
            }
            mVoxPending = pick;
            mLastVoxTime = now_sec;
        }
    }

    if (mLastLogTime < 0.0 || now_sec - mLastLogTime >= 30.0)
    {
        mLastLogTime = now_sec;
        uint32_t usedSlots = 0u, meshSlots = 0u, totalChunks = 0u, fullChunks = 0u;
        for (uint32_t i = 0; i < LLHorizonFmt::kMaxRegions; ++i)
        {
            if (!mSlots[i].used) continue;
            ++usedSlots;
            if ((mSlots[i].flags & LLHorizonFmt::kFlagHasMesh) != 0u) ++meshSlots;
            uint32_t m = mSlots[i].chunk_mask & 0xFFFFu;
            while (m) { totalChunks += (m & 1u); m >>= 1u; }
            uint32_t fm = (mSlots[i].chunk_mask >> 16u) & 0xFFFFu;
            while (fm) { fullChunks += (fm & 1u); fm >>= 1u; }
        }
        LL_INFOS("VKHorizon") << "VKHorizon: resident=" << usedSlots << " (mesh=" << meshSlots
                              << ", chunks=" << totalChunks << ", full=" << fullChunks << ") active=" << mActiveCount
                              << " arenaMB=" << mArenaBudgetMB
                              << " liveMirrors=" << mLiveMirrors.size()
                              << " terrSrc=" << terrSources.size()
                              << " cap=" << mStatCapDone << " voxBakes=" << mStatVoxBakes
                              << " voxMesh=" << mStatVoxDone
                              << " defers=" << mStatTexDefers << "/" << mStatLoadDefers
                              << " drops=" << mStatArenaDrops << "/" << mStatHarvestCaps
                              << " cacheHit=" << mStatCacheHit << " cacheWr=" << mStatCacheWr
                              << " sweepIdle=" << (sweepIdle ? 1 : 0) << LL_ENDL;
    }
    publishTelemetry();
#endif
}

void LLCleanHorizonVK::fillAdaptiveFog(float    out_far[16][4],
                                       uint32_t out_grid[8][4],
                                       float    out_params[4],
                                       const float cam_origin[3],
                                       float    render_far,
                                       bool     suppress,
                                       double   now_sec)
{
    std::memset(out_far, 0, sizeof(float) * 64);
    std::memset(out_grid, 0, sizeof(uint32_t) * 32);
    out_params[0] = 0.f;
    out_params[1] = 0.f;
    out_params[2] = 0.f;
    out_params[3] = 0.f;

#if !defined(LL_HAS_CLEAN_PIPELINE)
    (void)cam_origin; (void)render_far; (void)suppress; (void)now_sec;
    return;
#else
    if (suppress || !(render_far > 1.f))
    {
        mFogInit = false;
        return;
    }

    static LLCachedControl<bool> s_adaptiveFog(gSavedSettings, "RenderVKHorizonAdaptiveFog", true);
    static LLCachedControl<bool> s_horizonOn(gSavedSettings, "RenderVKHorizonLOD", false);
    static LLCachedControl<F32>  s_horizonDist(gSavedSettings, "RenderVKHorizonDistance", 2048.f);

    if (!s_adaptiveFog)
    {
        mFogInit = false;
        return;
    }

    LLWorld* world = LLWorld::getInstance();
    if (!world)
    {
        mFogInit = false;
        return;
    }

    const int half_grid = (int)(kGridDim / 2u);
    const int cam_rx = (int)std::floor(cam_origin[0] * kInvRegionMeters);
    const int cam_ry = (int)std::floor(cam_origin[1] * kInvRegionMeters);
    const int grid_rx0 = cam_rx - half_grid;
    const int grid_ry0 = cam_ry - half_grid;

    uint32_t live_grid[8][4] = {};
    uint32_t horizon_grid[8][4] = {};

    for (LLViewerRegion* reg : world->getRegionList())
    {
        if (!reg || !reg->isAlive())
            continue;
        const LLVector3 orig = reg->getOriginAgent();
        const int rx = (int)std::lround(orig.mV[VX] * kInvRegionMeters);
        const int ry = (int)std::lround(orig.mV[VY] * kInvRegionMeters);
        const int cells = (std::max)(1, (int)std::ceil((std::max)(reg->getWidth(), 1.f) * kInvRegionMeters));
        for (int dy = 0; dy < cells; ++dy)
            for (int dx = 0; dx < cells; ++dx)
                gridSet(live_grid, (rx + dx) - grid_rx0, (ry + dy) - grid_ry0);
    }

    if (s_horizonOn && mGpuReady)
    {
        for (uint32_t i = 0; i < LLHorizonFmt::kMaxRegions; ++i)
        {
            if (!mSlots[i].used) continue;
            U32 rx_m = 0, ry_m = 0;
            from_region_handle(mSlots[i].handle, &rx_m, &ry_m);
            const LLVector3 orig = gAgent.getPosAgentFromGlobal(LLVector3d((F64)rx_m, (F64)ry_m, 0.0));
            const int rx = (int)std::lround(orig.mV[VX] * kInvRegionMeters);
            const int ry = (int)std::lround(orig.mV[VY] * kInvRegionMeters);
            gridSet(horizon_grid, rx - grid_rx0, ry - grid_ry0);
        }
    }

    for (int w = 0; w < 8; ++w)
        for (int c = 0; c < 4; ++c)
            out_grid[w][c] = live_grid[w][c] | horizon_grid[w][c];

    if (!gridGet(out_grid, half_grid, half_grid))
    {
        mFogInit = false;
        return;
    }

    const float horizon_dist = std::clamp((float)s_horizonDist, 512.f, 4096.f);
    const float max_far = (s_horizonOn && mGpuReady) ? (std::max)(render_far, horizon_dist) : render_far;
    const float min_far = (std::min)(render_far, kMinAdaptiveFloor);

    const float grid_origin_x = (float)grid_rx0 * kRegionMeters;
    const float grid_origin_y = (float)grid_ry0 * kRegionMeters;
    const float gx = (cam_origin[0] - grid_origin_x) * kInvRegionMeters;
    const float gy = (cam_origin[1] - grid_origin_y) * kInvRegionMeters;

    float raw_dist[kAzimuthBins];
    for (uint32_t k = 0; k < kAzimuthBins; ++k)
    {
        const float theta = -kPi + ((float)k + 0.5f) * (kTwoPi / (float)kAzimuthBins);
        const float hit_m = marchCoverageEdgeMeters(live_grid, horizon_grid, gx, gy,
                                                    std::cos(theta), std::sin(theta),
                                                    render_far, max_far);
        raw_dist[k] = std::clamp(hit_m, min_far, max_far);
    }

    float target_dist[kAzimuthBins];
    constexpr float kW0 = 0.36f, kW1 = 0.22f, kW2 = 0.10f;
    for (uint32_t k = 0; k < kAzimuthBins; ++k)
    {
        const uint32_t km2 = (k + kAzimuthBins - 2u) & (kAzimuthBins - 1u);
        const uint32_t km1 = (k + kAzimuthBins - 1u) & (kAzimuthBins - 1u);
        const uint32_t kp1 = (k + 1u) & (kAzimuthBins - 1u);
        const uint32_t kp2 = (k + 2u) & (kAzimuthBins - 1u);
        const float smoothed = kW2 * raw_dist[km2] + kW1 * raw_dist[km1] + kW0 * raw_dist[k]
                             + kW1 * raw_dist[kp1] + kW2 * raw_dist[kp2];
        target_dist[k] = (std::min)(smoothed, raw_dist[k]);
    }

    const double dt = (mFogInit && mLastTime >= 0.0) ? (now_sec - mLastTime) : -1.0;
    const float cam_dx = cam_origin[0] - mLastCamXY[0];
    const float cam_dy = cam_origin[1] - mLastCamXY[1];
    const bool snap = !mFogInit || !(dt > 0.0 && dt < 1.0) || (cam_dx * cam_dx + cam_dy * cam_dy > 64.f * 64.f);

    if (snap)
    {
        std::memcpy(mCurFar, target_dist, sizeof(mCurFar));
        mFogInit = true;
    }
    else
    {
        const float alpha_grow   = 1.f - std::exp((float)(-dt / 1.25));
        const float alpha_shrink = 1.f - std::exp((float)(-dt / 0.20));
        for (uint32_t k = 0; k < kAzimuthBins; ++k)
        {
            const float tgt = target_dist[k];
            const float cur = mCurFar[k];
            if (tgt >= cur)
                mCurFar[k] = cur + (tgt - cur) * alpha_grow;
            else
                mCurFar[k] = (std::min)(cur + (tgt - cur) * alpha_shrink, raw_dist[k]);
        }
    }

    mLastTime = now_sec;
    mLastCamXY[0] = cam_origin[0];
    mLastCamXY[1] = cam_origin[1];

    for (uint32_t k = 0; k < kAzimuthBins; ++k)
        out_far[k >> 2u][k & 3u] = mCurFar[k];

    out_params[0] = grid_origin_x;
    out_params[1] = grid_origin_y;
    out_params[2] = kExposedEdgeWidthM;
    out_params[3] = 1.f;
#endif
}

void LLCleanHorizonVK::recordVoxelBake(VkCommandBuffer cmd, const VoxSceneInputs& vox)
{
    if (!mVoxPending.active || mVoxPending.recorded || !mVoxGpuReady)
        return;
    if (!vox.vbo || !vox.ibo || !vox.inst_ssbo || !vox.slot_ssbo || !vox.group_ssbo ||
        !vox.dset_draw0 || !vox.dset_draw1 || vox.inst_count == 0u ||
        vox.vbo_words == 0u || vox.ibo_words == 0u)
        return;

    // Rebind source scene SSBOs only if the renderer reallocated any of them.
    if (vox.inst_ssbo != mVoxBoundInst || vox.slot_ssbo != mVoxBoundSlot || vox.group_ssbo != mVoxBoundGroup)
    {
        VkDescriptorBufferInfo b0{vox.inst_ssbo,  0, VK_WHOLE_SIZE};
        VkDescriptorBufferInfo b1{vox.slot_ssbo,  0, VK_WHOLE_SIZE};
        VkDescriptorBufferInfo b2{vox.group_ssbo, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet w[3]{};
        for (int k = 0; k < 3; ++k)
        {
            w[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[k].dstSet = mDsVoxCull;
            w[k].dstBinding = (uint32_t)k;
            w[k].descriptorCount = 1;
            w[k].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        }
        w[0].pBufferInfo = &b0;
        w[1].pBufferInfo = &b1;
        w[2].pBufferInfo = &b2;
        vkUpdateDescriptorSets(mCtx->device(), 3, w, 0, nullptr);
        mVoxBoundInst  = vox.inst_ssbo;
        mVoxBoundSlot  = vox.slot_ssbo;
        mVoxBoundGroup = vox.group_ssbo;
    }
    if (vox.ibo != mVoxBoundIbo)
    {
        VkDescriptorBufferInfo ibi{vox.ibo, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet wi{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        wi.dstSet = mDsVoxCompact;
        wi.dstBinding = 2;
        wi.descriptorCount = 1;
        wi.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        wi.pBufferInfo = &ibi;
        vkUpdateDescriptorSets(mCtx->device(), 1, &wi, 0, nullptr);
        mVoxBoundIbo = vox.ibo;
    }

    // 1. Clear job counter, output counters, and 64-entry chunk material palette.
    vkCmdFillBuffer(cmd, mVoxCmdBuf.buffer,     kVoxCounterOff,     32u, 0u);
    vkCmdFillBuffer(cmd, mVoxCompactBuf.buffer, kVoxCompactCntOff,  32u, 0u);
    vkCmdFillBuffer(cmd, mVoxCompactBuf.buffer, kVoxTileEntriesOff, kVoxTileEntriesBytes, 0u);

    {
        VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        mb.srcStageMask  = VK_PIPELINE_STAGE_2_CLEAR_BIT;
        mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        mb.dstStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        mb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.memoryBarrierCount = 1; dep.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cmd, &dep);
    }

    // 2. Pass 1: filter large static objects (>= 2.0 m) centered in this 64 m chunk.
    LLHorizonFmt::HorizonVoxCullPush cpc{};
    std::memcpy(cpc.chunk_min, mVoxPending.chunk_min, sizeof(float) * 3u);
    std::memcpy(&cpc.chunk_min[3], &vox.inst_count, sizeof(uint32_t));
    std::memcpy(cpc.chunk_max, mVoxPending.chunk_max, sizeof(float) * 3u);
    const uint32_t maxJobs = LLHorizonFmt::kHarvestMaxJobs;
    std::memcpy(&cpc.chunk_max[3], &maxJobs, sizeof(uint32_t));
    cpc.flags[0] = vox.max_slots;
    cpc.flags[1] = vox.max_groups;
    cpc.flags[2] = 2000u; // 2.0 m minimum object extent

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mVoxCullPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mVoxCullLayout, 0, 1, &mDsVoxCull, 0, nullptr);
    vkCmdPushConstants(cmd, mVoxCullLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(cpc), &cpc);
    vkCmdDispatch(cmd, (vox.inst_count + 63u) / 64u, 1u, 1u);

    {
        VkBufferMemoryBarrier2 bb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
        bb.srcStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        bb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        bb.dstStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        bb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
        bb.buffer = mVoxCmdBuf.buffer; bb.offset = 0; bb.size = VK_WHOLE_SIZE;
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.bufferMemoryBarrierCount = 1; dep.pBufferMemoryBarriers = &bb;
        vkCmdPipelineBarrier2(cmd, &dep);
    }

    // 3. Pass 2: decode real authored triangles + sample live bindless textures into BakedTri[].
    LLHorizonFmt::HorizonHarvestPush hpc{};
    hpc.region_origin_zbase[0] = mVoxPending.chunk_min[0] - (float)mVoxPending.chunk_x * 64.f;
    hpc.region_origin_zbase[1] = mVoxPending.chunk_min[1] - (float)mVoxPending.chunk_y * 64.f;
    hpc.region_origin_zbase[2] = mVoxPending.chunk_min[2];
    const uint32_t maxTris = LLHorizonFmt::kHarvestMaxTris;
    std::memcpy(&hpc.region_origin_zbase[3], &maxTris, sizeof(uint32_t));
    hpc.chunk_bounds[0] = mVoxPending.chunk_min[0];
    hpc.chunk_bounds[1] = mVoxPending.chunk_min[1];
    hpc.chunk_bounds[2] = mVoxPending.chunk_max[0];
    hpc.chunk_bounds[3] = mVoxPending.chunk_max[1];
    hpc.params[0] = LLHorizonFmt::kHarvestMaxJobs;
    hpc.params[1] = vox.ibo_words;
    hpc.params[2] = vox.vbo_words;
    hpc.params[3] = 512u;

    const VkDescriptorSet bsets[3] = {vox.dset_draw0, vox.dset_draw1, mDsVoxCompact};
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mVoxCompPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mVoxCompLayout, 0, 3, bsets, 0, nullptr);
    vkCmdPushConstants(cmd, mVoxCompLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(hpc), &hpc);
    vkCmdDispatch(cmd, LLHorizonFmt::kHarvestMaxJobs, 1u, 1u);

    // 4. Pass 3: bake claimed chunk material tiles (<= 64 x 32x32 sRGB) from live uTextures[].
    {
        VkBufferMemoryBarrier2 bb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
        bb.srcStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        bb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        bb.dstStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        bb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        bb.buffer = mVoxCompactBuf.buffer; bb.offset = 0; bb.size = VK_WHOLE_SIZE;
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.bufferMemoryBarrierCount = 1; dep.pBufferMemoryBarriers = &bb;
        vkCmdPipelineBarrier2(cmd, &dep);
    }

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mVoxTilePipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mVoxCompLayout, 0, 3, bsets, 0, nullptr);
    vkCmdDispatch(cmd, LLHorizonFmt::kChunkMaxTiles, 1u, 1u);

    {
        VkBufferMemoryBarrier2 bb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
        bb.srcStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        bb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        bb.dstStageMask  = VK_PIPELINE_STAGE_2_HOST_BIT;
        bb.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        bb.buffer = mVoxCompactBuf.buffer; bb.offset = 0; bb.size = VK_WHOLE_SIZE;
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.bufferMemoryBarrierCount = 1; dep.pBufferMemoryBarriers = &bb;
        vkCmdPipelineBarrier2(cmd, &dep);
    }

    mVoxPending.recorded = true;
    mVoxPending.retire_frame = mFrameCount + kFrameSlots;
}

void LLCleanHorizonVK::recordShadowMap(VkCommandBuffer cmd, uint32_t s, const FrameDrawParams& params)
{
    // First-use transition of mShadowImg to DEPTH_READ_ONLY_OPTIMAL so descriptors are always valid.
    if (!mShadowCleared)
    {
        VkImageMemoryBarrier2 ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        ib.srcStageMask = VK_PIPELINE_STAGE_2_NONE;
        ib.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        ib.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        ib.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        ib.newLayout = VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL;
        ib.image = mShadowImg.image;
        ib.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.imageMemoryBarrierCount = 1; dep.pImageMemoryBarriers = &ib;
        vkCmdPipelineBarrier2(cmd, &dep);
        mShadowCleared = true;
    }

    // Check if distant shadow map needs re-rendering (sun/moon angle changed > 0.25 deg,
    // camera moved > 64 m, or a region loaded/updated). Steady frames = 0.00 ms!
    float sx = params.sun_dir[0], sy = params.sun_dir[1], sz = params.sun_dir[2];
    const float slen = std::sqrt(sx * sx + sy * sy + sz * sz);
    if (slen > 1e-4f) { sx /= slen; sy /= slen; sz /= slen; }
    else { sx = 0.f; sy = 0.f; sz = 1.f; }

    const float dotSun = sx * mShadowSunDir[0] + sy * mShadowSunDir[1] + sz * mShadowSunDir[2];
    const float dx = params.cam_origin[0] - mShadowOriginXY[0];
    const float dy = params.cam_origin[1] - mShadowOriginXY[1];
    const bool needUpdate = mActiveCount > 0u &&
        (!mShadowValid || mShadowDirty || dotSun < 0.99999f || (dx * dx + dy * dy > 64.f * 64.f));

    if (needUpdate)
    {
        const float sunNorm[3] = {sx, sy, sz};
        buildOrthoShadowVP(sunNorm, params.cam_origin, LLHorizonFmt::kShadowSpanM, LLHorizonFmt::kShadowRes, mShadowVP);
        mShadowSunDir[0] = sx; mShadowSunDir[1] = sy; mShadowSunDir[2] = sz;
        mShadowOriginXY[0] = params.cam_origin[0];
        mShadowOriginXY[1] = params.cam_origin[1];

        VkImageMemoryBarrier2 ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        ib.srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        ib.srcAccessMask = 0;
        ib.dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        ib.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        ib.oldLayout = VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL;
        ib.newLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        ib.image = mShadowImg.image;
        ib.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.imageMemoryBarrierCount = 1; dep.pImageMemoryBarriers = &ib;
        vkCmdPipelineBarrier2(cmd, &dep);

        VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        da.imageView = mShadowImg.view;
        da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        da.clearValue.depthStencil = {1.0f, 0};
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, {LLHorizonFmt::kShadowRes, LLHorizonFmt::kShadowRes}};
        ri.layerCount = 1;
        ri.pDepthAttachment = &da;
        vkCmdBeginRendering(cmd, &ri);

        VkViewport vp{0.f, 0.f, (float)LLHorizonFmt::kShadowRes, (float)LLHorizonFmt::kShadowRes, 0.f, 1.f};
        VkRect2D   sc{{0, 0}, {LLHorizonFmt::kShadowRes, LLHorizonFmt::kShadowRes}};
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);

        LLHorizonFmt::HorizonShadowPush spc{};
        std::memcpy(spc.shadow_vp, mShadowVP, sizeof(spc.shadow_vp));
        spc.origin_pad[0] = params.cam_origin[0];
        spc.origin_pad[1] = params.cam_origin[1];
        spc.origin_pad[2] = params.cam_origin[2];

        // Draw Layer 1 terrain LOD2 (16x16 grid per region) into distant shadow map.
        bindGraphicsPipeline(cmd, mShadowTerrPipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mShadowLayout, 0, 1, &mDsShadow[s], 0, nullptr);
        vkCmdPushConstants(cmd, mShadowLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(spc), &spc);
        vkCmdBindIndexBuffer(cmd, mTerrainIbo.buffer, 0, VK_INDEX_TYPE_UINT16);
        vkCmdDrawIndexed(cmd, LLHorizonFmt::kTerrLod2IdxCount, mActiveCount,
                         LLHorizonFmt::kTerrLod2FirstIdx, 0, 0);

        // Draw Layer 2 structure LOD2 (or best available LOD) into distant shadow map.
        if (mRegionBuf[s].mapped)
        {
            const auto* gpuRegs = static_cast<const LLHorizonFmt::HorizonRegionGpu*>(mRegionBuf[s].mapped);
            bindGraphicsPipeline(cmd, mShadowMeshPipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mShadowLayout, 0, 1, &mDsShadow[s], 0, nullptr);
            vkCmdPushConstants(cmd, mShadowLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(spc), &spc);
            const VkDeviceSize voff = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &mMeshVbo.buffer, &voff);
            vkCmdBindIndexBuffer(cmd, mMeshIbo.buffer, 0, VK_INDEX_TYPE_UINT32);
            for (uint32_t i = 0; i < mActiveCount; ++i)
            {
                if ((gpuRegs[i].flags & LLHorizonFmt::kFlagHasMesh) == 0u)
                    continue;
                uint32_t lod = 2u;
                if (gpuRegs[i].lod_idx_count[lod] == 0u)
                    lod = (gpuRegs[i].lod_idx_count[1] > 0u) ? 1u : 0u;
                const uint32_t ic = gpuRegs[i].lod_idx_count[lod];
                if (ic > 0u)
                {
                    vkCmdDrawIndexed(cmd, ic, 1u, gpuRegs[i].lod_idx_first[lod],
                                     (int32_t)gpuRegs[i].lod_vert_base[lod], i);
                }
            }

            // Draw Layer 2 foliage impostors into distant shadow map (alpha-tested crossed quads).
            if (mShadowFoliagePipe)
            {
                bindGraphicsPipeline(cmd, mShadowFoliagePipe);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mShadowLayout, 0, 1, &mDsShadow[s], 0, nullptr);
                vkCmdPushConstants(cmd, mShadowLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(spc), &spc);
                for (uint32_t i = 0; i < mActiveCount; ++i)
                {
                    if ((gpuRegs[i].flags & LLHorizonFmt::kFlagHasFoliage) == 0u || gpuRegs[i].lod_idx_count[3] == 0u)
                        continue;
                    vkCmdDraw(cmd, gpuRegs[i].lod_idx_count[3] * 18u, 1u, 0u, i);
                }
            }
        }

        vkCmdEndRendering(cmd);

        ib.srcStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        ib.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        ib.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        ib.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        ib.oldLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        ib.newLayout = VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL;
        vkCmdPipelineBarrier2(cmd, &dep);

        mShadowValid = true;
        mShadowDirty = false;
    }

    // Update this slot's shadow UBO.
    if (mShadowUbo[s].mapped)
    {
        LLHorizonFmt::HorizonShadowUbo ubo{};
        std::memcpy(ubo.shadow_vp, mShadowVP, sizeof(ubo.shadow_vp));
        ubo.shadow_params[0] = 1.f / (float)LLHorizonFmt::kShadowRes;
        ubo.shadow_params[1] = 2.5f;   // 2.5 m normal offset bias for 2 m shadow texels
        ubo.shadow_params[2] = mShadowValid ? 1.f : 0.f;
        ubo.shadow_params[3] = 0.f;
        std::memcpy(mShadowUbo[s].mapped, &ubo, sizeof(ubo));
    }
}

void LLCleanHorizonVK::recordTransfersAndCull(VkCommandBuffer cmd,
                                              uint32_t frameSlot,
                                              const FrameDrawParams& params,
                                              const VoxSceneInputs& voxInputs)
{
    mDrawReady = false;
    mActiveCount = 0u;
    ++mFrameCount;

#if !defined(LL_HAS_CLEAN_PIPELINE)
    (void)cmd; (void)frameSlot; (void)params; (void)voxInputs;
    return;
#else
    if (!mGpuReady || params.offscreen || params.vram_hard_pressure || params.view_count > 1u)
        return;

    const uint32_t s = frameSlot % kFrameSlots;

    // 0. First-use transitions of mHeightArr, mAlbedoArr, mAtlasArr + upload shared foliage mask.
    if (!mArraysCleared)
    {
        VkImageMemoryBarrier2 ib[4]{};
        for (int k = 0; k < 4; ++k)
        {
            ib[k].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            ib[k].srcStageMask = VK_PIPELINE_STAGE_2_NONE;
            ib[k].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        }
        ib[0].dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        ib[0].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        ib[0].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        ib[0].image = mHeightArr.image;
        ib[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, LLHorizonFmt::kMaxRegions};

        ib[1].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        ib[1].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        ib[1].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        ib[1].image = mAlbedoArr.image;
        ib[1].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, LLHorizonFmt::kMaxRegions};

        ib[2].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        ib[2].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        ib[2].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        ib[2].image = mAtlasArr.image;
        ib[2].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, LLHorizonFmt::kAtlasMips, 0, LLHorizonFmt::kMaxRegions};

        ib[3].dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        ib[3].dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        ib[3].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        ib[3].image = mFoliageMaskImg.image;
        ib[3].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, kFolMaskMips, 0, 1};

        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.imageMemoryBarrierCount = 4; dep.pImageMemoryBarriers = ib;
        vkCmdPipelineBarrier2(cmd, &dep);

        VkBufferImageCopy fcp[kFolMaskMips]{};
        VkDeviceSize foff = 0u;
        for (uint32_t m = 0u; m < kFolMaskMips; ++m)
        {
            const uint32_t dim = LLHorizonFmt::kFoliageMaskRes >> m;
            fcp[m].bufferOffset = foff;
            fcp[m].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0, 1};
            fcp[m].imageExtent = {dim, dim, 1};
            foff += (VkDeviceSize)dim * dim * 2u;
        }
        vkCmdCopyBufferToImage(cmd, mFoliageMaskStage.buffer, mFoliageMaskImg.image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, kFolMaskMips, fcp);

        VkImageMemoryBarrier2 fp{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        fp.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        fp.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        fp.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        fp.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        fp.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        fp.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        fp.image = mFoliageMaskImg.image;
        fp.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, kFolMaskMips, 0, 1};
        VkDependencyInfo dfol{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dfol.imageMemoryBarrierCount = 1; dfol.pImageMemoryBarriers = &fp;
        vkCmdPipelineBarrier2(cmd, &dfol);

        mArraysCleared = true;
    }

    // 1. Upload Layer 1 terrain arrays + BC1 tile atlases + Layer 2 mesh/foliage arena slices.
    const uint32_t nUp = (std::min)((uint32_t)mPendingUploads.size(), kMaxUploadsPerFrame);
    bool uploadedMesh = false;
    bool uploadedFoliage = false;
    bool anyAtlasUpload = false;
    for (uint32_t i = 0; i < nUp; ++i)
        if (mPendingUploads[i].has_atlas && mPendingUploads[i].atlas_bc1.size() == kAtlasBytes)
            anyAtlasUpload = true;

    if (nUp > 0u && mUploadStage[s].mapped)
    {
        VkImageMemoryBarrier2 pre[3]{};
        for (int k = 0; k < 3; ++k)
        {
            pre[k].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            pre[k].srcStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            pre[k].dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
            pre[k].dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            pre[k].oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            pre[k].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        }
        pre[0].image = mHeightArr.image; pre[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, LLHorizonFmt::kMaxRegions};
        pre[1].image = mAlbedoArr.image; pre[1].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, LLHorizonFmt::kMaxRegions};
        pre[2].image = mAtlasArr.image;  pre[2].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, LLHorizonFmt::kAtlasMips, 0, LLHorizonFmt::kMaxRegions};
        VkDependencyInfo dpre{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dpre.imageMemoryBarrierCount = anyAtlasUpload ? 3u : 2u; dpre.pImageMemoryBarriers = pre;
        vkCmdPipelineBarrier2(cmd, &dpre);

        uint8_t* stageBase = static_cast<uint8_t*>(mUploadStage[s].mapped);
        uint8_t* meshBase  = static_cast<uint8_t*>(mMeshUploadStage[s].mapped);
        VkDeviceSize meshStageCursor = 0u;
        uint32_t processedUp = 0u;

        for (uint32_t i = 0; i < nUp; ++i)
        {
            const PendingUpload& up = mPendingUploads[i];

            VkDeviceSize needMeshStage = 0u;
            if (up.has_mesh)
            {
                for (uint32_t l = 0; l < LLHorizonFmt::kLodCount; ++l)
                {
                    const uint32_t vc = (uint32_t)up.lod_verts[l].size();
                    const uint32_t ic = (uint32_t)up.lod_indices[l].size();
                    if (vc > 0u && ic >= 3u)
                    {
                        needMeshStage = (needMeshStage + 15u) & ~VkDeviceSize(15u);
                        needMeshStage += (VkDeviceSize)vc * sizeof(LLHorizonFmt::HorizonVertex)
                                       + (VkDeviceSize)ic * sizeof(uint32_t);
                    }
                }
            }
            if (up.has_foliage && !up.foliage.empty())
            {
                needMeshStage = (needMeshStage + 15u) & ~VkDeviceSize(15u);
                needMeshStage += (VkDeviceSize)up.foliage.size() * sizeof(LLHorizonFmt::HorizonFoliageCard);
            }
            const VkDeviceSize startAligned = (meshStageCursor + 15u) & ~VkDeviceSize(15u);
            if (i > 0u && startAligned + needMeshStage > mMeshStageBytes)
            {
                // Defer remaining uploads to the next frame instead of erasing them without geometry.
                break;
            }
            ++processedUp;

            const VkDeviceSize offH     = (VkDeviceSize)i * kUploadStride;
            const VkDeviceSize offA     = offH + kHeightBytes;
            const VkDeviceSize offAtlas = offA + kAlbedoBytes;
            std::memcpy(stageBase + offH, up.heights.data(), kHeightBytes);
            std::memcpy(stageBase + offA, up.albedo.data(),  kAlbedoBytes);

            VkBufferImageCopy ch{};
            ch.bufferOffset = offH;
            ch.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, up.layer, 1};
            ch.imageExtent = {LLHorizonFmt::kHeightRes, LLHorizonFmt::kHeightRes, 1};
            vkCmdCopyBufferToImage(cmd, mUploadStage[s].buffer, mHeightArr.image,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &ch);

            VkBufferImageCopy ca{};
            ca.bufferOffset = offA;
            ca.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, up.layer, 1};
            ca.imageExtent = {LLHorizonFmt::kAlbedoRes, LLHorizonFmt::kAlbedoRes, 1};
            vkCmdCopyBufferToImage(cmd, mUploadStage[s].buffer, mAlbedoArr.image,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &ca);

            if (up.has_atlas && up.atlas_bc1.size() == kAtlasBytes && up.layer < LLHorizonFmt::kMaxRegions && mSlots[up.layer].used)
            {
                std::memcpy(stageBase + offAtlas, up.atlas_bc1.data(), kAtlasBytes);
                VkBufferImageCopy acp[LLHorizonFmt::kAtlasMips]{};
                const VkDeviceSize mipOffs[4] = {
                    0u,
                    LLHorizonFmt::kAtlasMip0Bytes,
                    LLHorizonFmt::kAtlasMip0Bytes + LLHorizonFmt::kAtlasMip1Bytes,
                    LLHorizonFmt::kAtlasMip0Bytes + LLHorizonFmt::kAtlasMip1Bytes + LLHorizonFmt::kAtlasMip2Bytes
                };
                for (uint32_t m = 0u; m < LLHorizonFmt::kAtlasMips; ++m)
                {
                    acp[m].bufferOffset = offAtlas + mipOffs[m];
                    acp[m].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, up.layer, 1};
                    acp[m].imageExtent = {LLHorizonFmt::kAtlasW >> m, LLHorizonFmt::kAtlasH >> m, 1};
                }
                vkCmdCopyBufferToImage(cmd, mUploadStage[s].buffer, mAtlasArr.image,
                                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, LLHorizonFmt::kAtlasMips, acp);
                mSlots[up.layer].flags |= LLHorizonFmt::kFlagHasAtlas;
            }

            // Stage Layer 2 LOD0/1/2 mesh buffers into device-local mMeshVbo / mMeshIbo.
            if (up.has_mesh && meshBase && up.layer < LLHorizonFmt::kMaxRegions && mSlots[up.layer].used)
            {
                ResidentSlot& rs = mSlots[up.layer];
                bool anyLodUploaded = false;
                for (uint32_t l = 0; l < LLHorizonFmt::kLodCount; ++l)
                {
                    const uint32_t vc = (uint32_t)up.lod_verts[l].size();
                    const uint32_t ic = (uint32_t)up.lod_indices[l].size();
                    if (vc == 0u || ic < 3u) continue;
                    const VkDeviceSize vb = (VkDeviceSize)vc * sizeof(LLHorizonFmt::HorizonVertex);
                    const VkDeviceSize ib = (VkDeviceSize)ic * sizeof(uint32_t);
                    const VkDeviceSize alignedCursor = (meshStageCursor + 15u) & ~VkDeviceSize(15u);
                    if (alignedCursor + vb + ib > mMeshStageBytes)
                    {
                        ++mStatArenaDrops;
                        continue;
                    }

                    Span vs{}, is{};
                    if (!mVertAlloc.alloc(vc, vs))
                    {
                        ++mStatArenaDrops;
                        if (mStatArenaDrops <= 8u)
                            LL_WARNS("VKHorizon") << "Horizon vertex arena full (" << mArenaBudgetMB << " MB budget)" << LL_ENDL;
                        continue;
                    }
                    if (!mIdxAlloc.alloc(ic, is))
                    {
                        mVertAlloc.free(vs);
                        ++mStatArenaDrops;
                        if (mStatArenaDrops <= 8u)
                            LL_WARNS("VKHorizon") << "Horizon index arena full (" << mArenaBudgetMB << " MB budget)" << LL_ENDL;
                        continue;
                    }

                    std::memcpy(meshBase + alignedCursor,      up.lod_verts[l].data(),   vb);
                    std::memcpy(meshBase + alignedCursor + vb, up.lod_indices[l].data(), ib);

                    VkBufferCopy cv{alignedCursor, (VkDeviceSize)vs.offset * sizeof(LLHorizonFmt::HorizonVertex), vb};
                    vkCmdCopyBuffer(cmd, mMeshUploadStage[s].buffer, mMeshVbo.buffer, 1, &cv);
                    VkBufferCopy ci{alignedCursor + vb, (VkDeviceSize)is.offset * sizeof(uint32_t), ib};
                    vkCmdCopyBuffer(cmd, mMeshUploadStage[s].buffer, mMeshIbo.buffer, 1, &ci);

                    rs.lod_vspan[l] = vs;
                    rs.lod_ispan[l] = is;
                    meshStageCursor = alignedCursor + vb + ib;
                    anyLodUploaded = true;
                    uploadedMesh = true;
                }
                if (anyLodUploaded)
                {
                    rs.flags |= LLHorizonFmt::kFlagHasMesh;
                    mShadowDirty = true;
                }
            }

            // Stage clustered foliage impostor cards into device-local mFoliageBuf.
            if (up.has_foliage && meshBase && up.layer < LLHorizonFmt::kMaxRegions && mSlots[up.layer].used)
            {
                const uint32_t fc = (uint32_t)up.foliage.size();
                const VkDeviceSize fb = (VkDeviceSize)fc * sizeof(LLHorizonFmt::HorizonFoliageCard);
                const VkDeviceSize alignedCursor = (meshStageCursor + 15u) & ~VkDeviceSize(15u);
                Span fs{};
                if (fc > 0u && alignedCursor + fb <= mMeshStageBytes && mFolAlloc.alloc(fc, fs))
                {
                    std::memcpy(meshBase + alignedCursor, up.foliage.data(), fb);
                    VkBufferCopy cf{alignedCursor, (VkDeviceSize)fs.offset * sizeof(LLHorizonFmt::HorizonFoliageCard), fb};
                    vkCmdCopyBuffer(cmd, mMeshUploadStage[s].buffer, mFoliageBuf.buffer, 1, &cf);
                    mSlots[up.layer].fol_span = fs;
                    mSlots[up.layer].flags |= LLHorizonFmt::kFlagHasFoliage;
                    meshStageCursor = alignedCursor + fb;
                    uploadedFoliage = true;
                    mShadowDirty = true;
                }
                else if (fc > 0u)
                {
                    ++mStatArenaDrops;
                }
            }
        }
        if (processedUp > 0u)
            mPendingUploads.erase(mPendingUploads.begin(), mPendingUploads.begin() + processedUp);

        VkImageMemoryBarrier2 post[3]{};
        for (int k = 0; k < 3; ++k)
        {
            post[k].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            post[k].srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
            post[k].srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            post[k].dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            post[k].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
            post[k].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            post[k].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
        post[0].image = mHeightArr.image; post[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, LLHorizonFmt::kMaxRegions};
        post[1].image = mAlbedoArr.image; post[1].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, LLHorizonFmt::kMaxRegions};
        post[2].image = mAtlasArr.image;  post[2].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, LLHorizonFmt::kAtlasMips, 0, LLHorizonFmt::kMaxRegions};
        VkDependencyInfo dpost{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dpost.imageMemoryBarrierCount = anyAtlasUpload ? 3u : 2u; dpost.pImageMemoryBarriers = post;
        vkCmdPipelineBarrier2(cmd, &dpost);

        if (uploadedMesh || uploadedFoliage)
        {
            VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
            mb.srcStageMask  = VK_PIPELINE_STAGE_2_COPY_BIT;
            mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            mb.dstStageMask  = VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
            mb.dstAccessMask = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
            VkDependencyInfo dm{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            dm.memoryBarrierCount = 1; dm.pMemoryBarriers = &mb;
            vkCmdPipelineBarrier2(cmd, &dm);
        }
    }

    // 2. Record pending Layer 1 albedo blit + readback copy.
    if (mCapPending.active && !mCapPending.recorded && mCapPending.src_img && mCapPending.src_res > 0u)
    {
        VkImageMemoryBarrier2 b[2]{};
        b[0].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        b[0].srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        b[0].dstStageMask = VK_PIPELINE_STAGE_2_BLIT_BIT;
        b[0].dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        b[0].oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b[0].image = mCapPending.src_img;
        b[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

        b[1].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        b[1].srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        b[1].dstStageMask = VK_PIPELINE_STAGE_2_BLIT_BIT;
        b[1].dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        b[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        b[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b[1].image = mCapTmpImg.image;
        b[1].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

        VkDependencyInfo d1{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        d1.imageMemoryBarrierCount = 2; d1.pImageMemoryBarriers = b;
        vkCmdPipelineBarrier2(cmd, &d1);

        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[1]  = {(int32_t)mCapPending.src_res, (int32_t)mCapPending.src_res, 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[1]  = {(int32_t)LLHorizonFmt::kAlbedoRes, (int32_t)LLHorizonFmt::kAlbedoRes, 1};
        vkCmdBlitImage(cmd, mCapPending.src_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       mCapTmpImg.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);

        b[0].srcStageMask = VK_PIPELINE_STAGE_2_BLIT_BIT;
        b[0].srcAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        b[0].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        b[0].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        b[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b[0].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        b[1].srcStageMask = VK_PIPELINE_STAGE_2_BLIT_BIT;
        b[1].srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        b[1].dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        b[1].dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        b[1].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        vkCmdPipelineBarrier2(cmd, &d1);

        VkBufferImageCopy cp{};
        cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        cp.imageExtent = {LLHorizonFmt::kAlbedoRes, LLHorizonFmt::kAlbedoRes, 1};
        vkCmdCopyImageToBuffer(cmd, mCapTmpImg.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               mCapReadBuf.buffer, 1, &cp);

        {
            VkBufferMemoryBarrier2 hb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
            hb.srcStageMask  = VK_PIPELINE_STAGE_2_COPY_BIT;
            hb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            hb.dstStageMask  = VK_PIPELINE_STAGE_2_HOST_BIT;
            hb.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
            hb.buffer = mCapReadBuf.buffer; hb.offset = 0; hb.size = VK_WHOLE_SIZE;
            VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            dep.bufferMemoryBarrierCount = 1; dep.pBufferMemoryBarriers = &hb;
            vkCmdPipelineBarrier2(cmd, &dep);
        }

        mCapPending.recorded = true;
        mCapPending.retire_frame = mFrameCount + kFrameSlots;
    }

    // 3. Record pending Phase 3 64 m chunk GPU 3-axis voxelization + compaction.
    recordVoxelBake(cmd, voxInputs);

    // 4. Populate per-slot HorizonRegionGpu table in agent space.
    if (!mRegionBuf[s].mapped)
        return;
    static LLCachedControl<bool> s_foliageOn(gSavedSettings, "RenderVKHorizonFoliage", true);
    auto* gpuRegs = static_cast<LLHorizonFmt::HorizonRegionGpu*>(mRegionBuf[s].mapped);
    uint32_t active = 0u;
    for (uint32_t i = 0; i < LLHorizonFmt::kMaxRegions; ++i)
    {
        const ResidentSlot& rs = mSlots[i];
        if (!rs.used || (rs.flags & LLHorizonFmt::kFlagHasTerrain) == 0u)
            continue;
        U32 rx_m = 0, ry_m = 0;
        from_region_handle(rs.handle, &rx_m, &ry_m);
        const LLVector3 orig = gAgent.getPosAgentFromGlobal(LLVector3d((F64)rx_m, (F64)ry_m, 0.0));

        LLHorizonFmt::HorizonRegionGpu g{};
        g.origin_xy[0]  = orig.mV[VX];
        g.origin_xy[1]  = orig.mV[VY];
        g.terrain_min_z = rs.terrain_min_z;
        g.terrain_max_z = rs.terrain_max_z;
        g.water_height  = rs.water_height;
        g.mesh_z_base   = rs.mesh_z_base;
        g.layer_index   = i;
        g.flags         = s_foliageOn ? rs.flags : (rs.flags & ~LLHorizonFmt::kFlagHasFoliage);
        const float zLo = (std::min)(rs.terrain_min_z, rs.water_height);
        const float zSpan = ((rs.flags & LLHorizonFmt::kFlagZSpan512) != 0u) ? 512.f : 256.f;
        const float zHi = ((rs.flags & (LLHorizonFmt::kFlagHasMesh | LLHorizonFmt::kFlagHasFoliage)) != 0u)
            ? (std::max)(rs.mesh_z_base + zSpan, (std::max)(rs.terrain_max_z, rs.water_height) + 1.f)
            : ((std::max)(rs.terrain_max_z, rs.water_height) + 1.f);
        g.aabb_min[0] = orig.mV[VX];         g.aabb_min[1] = orig.mV[VY];         g.aabb_min[2] = zLo; g.aabb_min[3] = zHi;
        g.aabb_max[0] = orig.mV[VX] + 256.f; g.aabb_max[1] = orig.mV[VY] + 256.f; g.aabb_max[2] = zHi; g.aabb_max[3] = 1.f;
        for (uint32_t l = 0; l < LLHorizonFmt::kLodCount; ++l)
        {
            g.lod_vert_base[l] = rs.lod_vspan[l].offset;
            g.lod_idx_first[l] = rs.lod_ispan[l].offset;
            g.lod_idx_count[l] = rs.lod_ispan[l].count;
        }
        g.lod_vert_base[3] = rs.fol_span.offset;
        g.lod_idx_first[3] = 0u;
        g.lod_idx_count[3] = rs.fol_span.count;
        gpuRegs[active++] = g;
    }
    mActiveCount = active;

    // 5. Update amortized 2048x2048 D16 distant sun/moon shadow map (0.00 ms on steady frames).
    recordShadowMap(cmd, s, params);

    if (mActiveCount == 0u)
        return;

    // 6. Zero indirect counters and dispatch clean_horizon_cull.comp (terrain + Layer 2 meshes).
    {
        VkBufferMemoryBarrier2 cb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
        cb.srcStageMask = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        cb.dstStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT;
        cb.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        cb.buffer = mIndirectBuf.buffer; cb.offset = kIndirectCountersOff; cb.size = 16u;
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.bufferMemoryBarrierCount = 1; dep.pBufferMemoryBarriers = &cb;
        vkCmdPipelineBarrier2(cmd, &dep);

        vkCmdFillBuffer(cmd, mIndirectBuf.buffer, kIndirectCountersOff, 16u, 0u);

        cb.srcStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT;
        cb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        cb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        cb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        vkCmdPipelineBarrier2(cmd, &dep);
    }

    static LLCachedControl<F32> s_horizonDist(gSavedSettings, "RenderVKHorizonDistance", 2048.f);
    const float horizon_far = std::clamp((float)s_horizonDist, 512.f, 4096.f);

    LLHorizonFmt::HorizonCullPush pc{};
    std::memcpy(pc.planes, params.frustum_planes, sizeof(pc.planes));
    pc.planes[5][0] = -params.cam_fwd[0];
    pc.planes[5][1] = -params.cam_fwd[1];
    pc.planes[5][2] = -params.cam_fwd[2];
    pc.planes[5][3] = params.cam_fwd[0] * params.cam_origin[0]
                    + params.cam_fwd[1] * params.cam_origin[1]
                    + params.cam_fwd[2] * params.cam_origin[2] + horizon_far;
    pc.cam_origin_cnt[0] = params.cam_origin[0];
    pc.cam_origin_cnt[1] = params.cam_origin[1];
    pc.cam_origin_cnt[2] = params.cam_origin[2];
    std::memcpy(&pc.cam_origin_cnt[3], &mActiveCount, sizeof(uint32_t));
    pc.dist_params[0] = params.render_far;
    pc.dist_params[1] = horizon_far;
    pc.dist_params[2] = 768.f;
    pc.dist_params[3] = 1792.f;

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mCullPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mCullLayout, 0, 1, &mDsCull[s], 0, nullptr);
    vkCmdPushConstants(cmd, mCullLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, 1u, 1u, 1u);

    {
        VkBufferMemoryBarrier2 ib{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
        ib.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        ib.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        ib.dstStageMask = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT;
        ib.dstAccessMask = VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT;
        ib.buffer = mIndirectBuf.buffer; ib.offset = 0; ib.size = VK_WHOLE_SIZE;
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.bufferMemoryBarrierCount = 1; dep.pBufferMemoryBarriers = &ib;
        vkCmdPipelineBarrier2(cmd, &dep);
    }

    mDrawReady = true;
#endif
}

void LLCleanHorizonVK::recordDraw(VkCommandBuffer cmd,
                                  VkDescriptorSet dsetDraw0,
                                  VkDescriptorSet dsetDraw1,
                                  uint32_t frameSlot,
                                  bool withMotion,
                                  const FrameDrawParams& params)
{
    if (!hasDraws())
        return;

    const uint32_t s = frameSlot % kFrameSlots;

#if defined(LL_HAS_CLEAN_PIPELINE)
    static LLCachedControl<F32>  s_horizonDist(gSavedSettings, "RenderVKHorizonDistance", 2048.f);
    static LLCachedControl<U32>  s_debug(gSavedSettings, "RenderVKHorizonDebug", 0);
    static LLCachedControl<bool> s_texturesOn(gSavedSettings, "RenderVKHorizonTextures", true);
    static LLCachedControl<bool> s_foliageOn(gSavedSettings, "RenderVKHorizonFoliage", true);
    const float horizon_far = std::clamp((float)s_horizonDist, 512.f, 4096.f);
    const float debug_mode  = (float)(U32)s_debug;
    const float textures_on = s_texturesOn ? 1.f : 0.f;
    const bool  foliage_on  = (bool)s_foliageOn;
#else
    const float horizon_far = 2048.f;
    const float debug_mode  = 0.f;
    const float textures_on = 1.f;
    const bool  foliage_on  = true;
#endif

    LLHorizonFmt::HorizonDrawPush pc{};
    std::memcpy(pc.view_proj_rel, params.view_proj_rel, sizeof(pc.view_proj_rel));
    pc.cam_origin_far[0] = params.cam_origin[0];
    pc.cam_origin_far[1] = params.cam_origin[1];
    pc.cam_origin_far[2] = params.cam_origin[2];
    pc.cam_origin_far[3] = params.render_far;
    pc.cam_fwd_hfar[0]   = params.cam_fwd[0];
    pc.cam_fwd_hfar[1]   = params.cam_fwd[1];
    pc.cam_fwd_hfar[2]   = params.cam_fwd[2];
    pc.cam_fwd_hfar[3]   = horizon_far;
    pc.misc[0]           = debug_mode;
    pc.misc[1]           = std::clamp(params.render_far * 0.08f, 5.f, 14.f);
    pc.misc[2]           = 1.5f;
    pc.misc[3]           = textures_on;

    const VkDescriptorSet sets[3] = {dsetDraw0, dsetDraw1, mDsDraw[s]};

    // Draw 1: Layer 1 distant terrain (single GPU-driven indirect draw call).
    VkPipeline tpipe = (withMotion && mTerrMotionPipe) ? mTerrMotionPipe : mTerrPipe;
    if (tpipe)
    {
        bindGraphicsPipeline(cmd, tpipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mDrawLayout, 0, 3, sets, 0, nullptr);
        vkCmdPushConstants(cmd, mDrawLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
        vkCmdBindIndexBuffer(cmd, mTerrainIbo.buffer, 0, VK_INDEX_TYPE_UINT16);
        vkCmdDrawIndexedIndirectCount(cmd, mIndirectBuf.buffer, kTerrCmdsOff,
                                      mIndirectBuf.buffer, kIndirectCountersOff,
                                      LLHorizonFmt::kMaxRegions, 20u);
    }

    // Draw 2: Layer 2 static architecture proxy meshes (single GPU-driven indirect draw call).
    VkPipeline mpipe = (withMotion && mMeshMotionPipe) ? mMeshMotionPipe : mMeshPipe;
    if (mpipe && mMeshVbo.buffer && mMeshIbo.buffer)
    {
        bindGraphicsPipeline(cmd, mpipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mDrawLayout, 0, 3, sets, 0, nullptr);
        vkCmdPushConstants(cmd, mDrawLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
        const VkDeviceSize voff = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &mMeshVbo.buffer, &voff);
        vkCmdBindIndexBuffer(cmd, mMeshIbo.buffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexedIndirectCount(cmd, mIndirectBuf.buffer, kMeshCmdsOff,
                                      mIndirectBuf.buffer, kIndirectCountersOff + sizeof(uint32_t),
                                      LLHorizonFmt::kMaxRegions, 20u);
    }

    // Draw 3: Layer 2 shared-mask foliage impostors (single GPU-driven indirect draw call).
    VkPipeline fpipe = (withMotion && mFoliageMotionPipe) ? mFoliageMotionPipe : mFoliagePipe;
    if (foliage_on && fpipe && mFoliageBuf.buffer)
    {
        bindGraphicsPipeline(cmd, fpipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mDrawLayout, 0, 3, sets, 0, nullptr);
        vkCmdPushConstants(cmd, mDrawLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
        vkCmdDrawIndirectCount(cmd, mIndirectBuf.buffer, kFolCmdsOff,
                               mIndirectBuf.buffer, kIndirectCountersOff + 2u * sizeof(uint32_t),
                               LLHorizonFmt::kMaxRegions, 16u);
    }
}
