/**
 * @file llfloaterhorizoninspector.cpp
 * @brief Compact status bar and expandable pop-out inspector for distant horizon region proxies.
 */
#include "llviewerprecompiledheaders.h"

#include "llfloaterhorizoninspector.h"

#include "llagent.h"
#include "llbutton.h"
#include "llframetimer.h"
#include "llpanel.h"
#include "llprogressbar.h"
#include "lltextbox.h"
#include "llviewercontrol.h"
#include "llviewerregion.h"
#include "vkgfx/llcleanhorizonvk.h"

#include <cstdio>

namespace
{
    constexpr S32 kCompactWidth  = 340;
    constexpr S32 kCompactHeight = 56;
    constexpr S32 kDetailWidth   = 404;
    constexpr S32 kDetailHeight  = 332;
}

LLFloaterHorizonInspector::LLFloaterHorizonInspector(const LLSD& key)
    : LLFloater(key)
{
}

bool LLFloaterHorizonInspector::postBuild()
{
    mCompactText  = findChild<LLTextBox>("horizon_compact_text");
    mExpandBtn    = findChild<LLButton>("horizon_expand_btn");
    mDetailPanel  = findChild<LLPanel>("horizon_detail_panel");
    mRegionText   = findChild<LLTextBox>("horizon_region_text");
    mChunkBar     = findChild<LLProgressBar>("horizon_chunk_bar");
    mStatusText   = findChild<LLTextBox>("horizon_status_text");
    mCoverageText = findChild<LLTextBox>("horizon_coverage_text");
    mGeomText     = findChild<LLTextBox>("horizon_geom_text");
    mMemText      = findChild<LLTextBox>("horizon_mem_text");
    mVramUnitText = findChild<LLTextBox>("horizon_vram_unit");
    mClearBtn     = findChild<LLButton>("horizon_clear_btn");

    if (mExpandBtn)
        mExpandBtn->setCommitCallback([this](LLUICtrl*, const LLSD&) { onToggleExpanded(); });
    if (mClearBtn)
        mClearBtn->setCommitCallback([this](LLUICtrl*, const LLSD&) { onClearCache(); });

    applyLayoutMode();
    refreshTelemetry();
    return true;
}

void LLFloaterHorizonInspector::onClose(bool app_quitting)
{
    if (!app_quitting && gSavedSettings.controlExists("RenderVKHorizonStatusHud"))
        gSavedSettings.setBOOL("RenderVKHorizonStatusHud", FALSE);
    LLFloater::onClose(app_quitting);
}

void LLFloaterHorizonInspector::onToggleExpanded()
{
    mExpanded = !mExpanded;
    applyLayoutMode();
    refreshTelemetry();
}

void LLFloaterHorizonInspector::onClearCache()
{
    if (gSavedSettings.controlExists("RenderVKHorizonClearCache"))
        gSavedSettings.setBOOL("RenderVKHorizonClearCache", TRUE);
    mLastRefresh = -1.0;
}

void LLFloaterHorizonInspector::applyLayoutMode()
{
    if (mDetailPanel)
        mDetailPanel->setVisible(mExpanded);
    if (mExpandBtn)
        mExpandBtn->setLabel(mExpanded ? "Compact" : "Details");

    const LLRect cur = getRect();
    const S32 w = mExpanded ? kDetailWidth : kCompactWidth;
    const S32 h = mExpanded ? kDetailHeight : kCompactHeight;
    LLRect next(cur.mLeft, cur.mTop, cur.mLeft + w, cur.mTop - h);
    setShape(next, true);
}

void LLFloaterHorizonInspector::draw()
{
    const double now = LLFrameTimer::getElapsedSeconds();
    if (mLastRefresh < 0.0 || (now - mLastRefresh) >= 0.25)
    {
        mLastRefresh = now;
        refreshTelemetry();
    }
    LLFloater::draw();
}

void LLFloaterHorizonInspector::refreshTelemetry()
{
    LLCleanHorizonVK::Telemetry t{};
    LLCleanHorizonVK::getLatestTelemetry(t);

    std::string regionName = "No region";
    if (LLViewerRegion* reg = gAgent.getRegion())
        regionName = reg->getName();

    char buf[256];
    const bool arenaFull = (t.stat_arena_drops > 0u) && (t.mesh_vram_cap_kb > 0u) &&
                           ((uint64_t)t.mesh_vram_used_kb * 100ull >= (uint64_t)t.mesh_vram_cap_kb * 90ull);
    const uint32_t totalDrops = t.stat_arena_drops + t.stat_harvest_caps;

    if (mCompactText)
    {
        if (!t.enabled)
        {
            std::snprintf(buf, sizeof(buf), "Horizon off");
        }
        else if (t.vram_pressure_paused)
        {
            std::snprintf(buf, sizeof(buf), "Paused (GPU VRAM pressure)");
        }
        else if (arenaFull)
        {
            std::snprintf(buf, sizeof(buf), "VRAM budget full (%u MB) - raise limit", t.vram_effective_mb);
        }
        else if (t.baking_active)
        {
            const char* activeName = (t.active_region_name[0] != '\0') ? t.active_region_name : regionName.c_str();
            std::snprintf(buf, sizeof(buf), "Baking %s (%u,%u) | %u/16 | %u sims",
                          activeName, t.active_chunk_x, t.active_chunk_y,
                          t.cur_region_chunks, t.resident_regions);
        }
        else if (t.cur_full_chunks >= 16u)
        {
            std::snprintf(buf, sizeof(buf), "%s: 16/16 complete | %u sims",
                          regionName.c_str(), t.resident_regions);
        }
        else if (t.cur_defer_tex_chunks > 0u || t.cur_defer_load_chunks > 0u)
        {
            std::snprintf(buf, sizeof(buf), "%s: %u/16 (wait %u tex, %u load) | %u sims",
                          regionName.c_str(), t.cur_region_chunks,
                          t.cur_defer_tex_chunks, t.cur_defer_load_chunks, t.resident_regions);
        }
        else if (t.cur_out_of_range_chunks > 0u)
        {
            std::snprintf(buf, sizeof(buf), "%s: %u/16 (%u outside %.0fm) | %u sims",
                          regionName.c_str(), t.cur_region_chunks,
                          t.cur_out_of_range_chunks, t.render_far_m, t.resident_regions);
        }
        else if (t.cur_region_chunks >= 16u)
        {
            std::snprintf(buf, sizeof(buf), "%s: 16/16 (%u full, %u edge) | %u sims",
                          regionName.c_str(), t.cur_full_chunks, t.cur_partial_chunks, t.resident_regions);
        }
        else
        {
            std::snprintf(buf, sizeof(buf), "%s: %u/16 (%u queued) | %u sims",
                          regionName.c_str(), t.cur_region_chunks, t.cur_ready_chunks, t.resident_regions);
        }
        mCompactText->setValue(buf);
    }

    if (!mExpanded)
        return;

    if (mVramUnitText)
    {
        mVramUnitText->setValue(t.vram_setting_mb == 0u ? "Auto" : "MB");
    }

    if (mRegionText)
    {
        if (!t.enabled)
        {
            std::snprintf(buf, sizeof(buf), "Region: %s (proxies disabled)", regionName.c_str());
        }
        else if (t.cur_full_chunks >= 16u)
        {
            std::snprintf(buf, sizeof(buf), "Region: %s - Complete (16/16 full)", regionName.c_str());
        }
        else
        {
            std::snprintf(buf, sizeof(buf), "Region: %s - %u/16 baked (%u full, %u edge, %u out of %.0fm)",
                          regionName.c_str(), t.cur_region_chunks,
                          t.cur_full_chunks, t.cur_partial_chunks,
                          t.cur_out_of_range_chunks, t.render_far_m);
        }
        mRegionText->setValue(buf);
    }
    if (mChunkBar)
    {
        const F32 pct = ((F32)t.cur_full_chunks + 0.5f * (F32)t.cur_partial_chunks) * (100.f / 16.f);
        mChunkBar->setValue(llclamp(pct, 0.f, 100.f));
    }
    if (mStatusText)
    {
        if (t.vram_pressure_paused)
        {
            std::snprintf(buf, sizeof(buf), "Status: Paused due to GPU video memory pressure");
        }
        else if (arenaFull)
        {
            std::snprintf(buf, sizeof(buf), "Status: Geometry budget full (%u drops) - raise Proxy VRAM",
                          t.stat_arena_drops);
        }
        else if (t.baking_active)
        {
            const char* activeName = (t.active_region_name[0] != '\0') ? t.active_region_name : regionName.c_str();
            std::snprintf(buf, sizeof(buf), "Baking: %s chunk (%u,%u) | Connected sims: %u/%u complete",
                          activeName, t.active_chunk_x, t.active_chunk_y,
                          t.live_regions_complete, t.live_regions_total);
        }
        else if (t.cur_defer_tex_chunks > 0u || t.cur_defer_load_chunks > 0u)
        {
            std::snprintf(buf, sizeof(buf), "Waiting: %u streaming textures, %u loading scene | Sims: %u/%u done",
                          t.cur_defer_tex_chunks, t.cur_defer_load_chunks,
                          t.live_regions_complete, t.live_regions_total);
        }
        else if (t.cur_out_of_range_chunks > 0u)
        {
            std::snprintf(buf, sizeof(buf), "Waiting: %u chunks outside %.0fm draw range | Sims: %u/%u done",
                          t.cur_out_of_range_chunks, t.render_far_m,
                          t.live_regions_complete, t.live_regions_total);
        }
        else
        {
            std::snprintf(buf, sizeof(buf), "Connected sims: %u/%u done (%u/%u chunks) | Last: %u tris, %u tiles",
                          t.live_regions_complete, t.live_regions_total,
                          t.live_chunks_baked, t.live_regions_total * 16u,
                          t.last_chunk_kept_tris, t.last_chunk_tiles);
        }
        mStatusText->setValue(buf);
    }
    if (mCoverageText)
    {
        std::snprintf(buf, sizeof(buf), "Resident: %u/%u | Drawn: %u | Textured: %u | Defers: %uT/%uL | Drops: %u",
                      t.resident_regions, t.max_regions, t.active_regions, t.atlas_regions,
                      t.stat_tex_defers, t.stat_load_defers, totalDrops);
        mCoverageText->setValue(buf);
    }
    if (mGeomText)
    {
        std::snprintf(buf, sizeof(buf), "LOD0 Triangles: %u | Foliage: %u | Chunks: %u (%u full)",
                      t.lod0_tris, t.foliage_cards, t.total_chunks, t.total_full_chunks);
        mGeomText->setValue(buf);
    }
    if (mMemText)
    {
        const double meshUsedMB = (double)t.mesh_vram_used_kb / 1024.0;
        const double meshCapMB  = (double)t.mesh_vram_cap_kb / 1024.0;
        const double atlasMB    = (double)t.atlas_vram_kb / 1024.0;
        std::snprintf(buf, sizeof(buf), "VRAM: %.1f/%.0f MB mesh%s, %.1f MB atlas | Cache: %uH/%uW",
                      meshUsedMB, meshCapMB,
                      (t.vram_setting_mb == 0u) ? " (Auto)" : "",
                      atlasMB, t.cache_hits, t.cache_writes);
        mMemText->setValue(buf);
    }
}
