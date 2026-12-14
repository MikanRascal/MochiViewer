/**
 * @file slphotostudioscopespage.h
 * @brief Photo Studio's Scopes page (#1669): the histogram, waveform, parade and vectorscope of the frame the
 *        viewer is presenting, as rows and plot meshes for the native window (slphotostudiopage.h). Shown in a
 *        Photo Studio panel (section "Scopes") and alone in the standalone Scopes window. No UI toolkit: the
 *        view presents the rows and draws the meshes.
 *
 * The logic is the classic SLPanelPhotoStudioScopes' (slphotostudioscopes.cpp, originally alfloaterscopes.cpp
 * from Alchemy Viewer's Lightbox, upstream Alchemy, credited): the same layouts and pane settings
 * (SLPhotoStudioScopeLayout, SLPhotoStudioScopePane0..3, SLPhotoStudioScopeLogScale), the same plots, the same
 * clipping readout and the same capture gate on LLPipeline::sScopeCapture.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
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

#ifndef SL_PHOTOSTUDIOSCOPESPAGE_H
#define SL_PHOTOSTUDIOSCOPESPAGE_H

#include "slphotostudiopage.h"

#include <cstdint>
#include <string>
#include <vector>

/**
 * The Scopes page. Every instance shares the layout and pane settings, so two Scopes panels show the same
 * thing. While at least one instance exists the renderer samples the presented frame
 * (LLPipeline::sScopeCapture); the last one destroyed stops it.
 *
 * Rows: row 0 is the controls (Layout caption, layout combo, a spacer, Log scale). Then the panes: one plot
 * row per pane row of the layout, each preceded by a caption row naming its panes' scopes when the layout
 * shows more than one pane (as the classic drew its corner labels only then). The last row is the clipping
 * readout. Right-click a plot to choose which scope it shows.
 */
class SLPhotoStudioScopesPage final : public slps::Page
{
public:
    SLPhotoStudioScopesPage();
    ~SLPhotoStudioScopesPage() override;
    SLPhotoStudioScopesPage(const SLPhotoStudioScopesPage&) = delete;
    SLPhotoStudioScopesPage& operator=(const SLPhotoStudioScopesPage&) = delete;

    void rows(std::vector<slps::Row>& out) override;
    void act(const slps::Action& a) override;
    bool plot(int row, int widget, float wDp, float hDp, slps::Mesh& out) override;
    bool plotsChanged() override;
    bool contextMenu(Menu& out) override;

    /// Four is a ceiling, not spare capacity: a parade pane is ~200x a histogram's drawing.
    static constexpr int MAX_PANES = 4;

private:
    /// Where a pane's plot sits in the rows last built.
    struct PlotSlot
    {
        int row = -1;
        int widget = -1;
        int pane = -1;
    };

    /// The plot slots for a layout, in the row order rows() emits them. Rows and slots come from one place.
    void buildRows(int layout, std::vector<slps::Row>* out, std::vector<PlotSlot>& slots) const;
    /// The pane shown by the plot at (row, widget) of the last rows, or -1.
    int paneFor(int row, int widget) const;
    /// The clipping readout's text as it is now.
    std::string readoutText() const;
    /// A cheap fingerprint of the scope sample and of the settings the plots draw from.
    std::uint64_t fingerprint() const;

    std::vector<PlotSlot> mSlots;
    /// The pane the open context menu acts on; -1 when none.
    int mMenuPane = -1;
    std::uint64_t mLastPrint = 0;
    bool mHavePrint = false;
};

#endif // SL_PHOTOSTUDIOSCOPESPAGE_H
