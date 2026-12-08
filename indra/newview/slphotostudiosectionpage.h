/**
 * @file slphotostudiosectionpage.h
 * @brief Photo Studio (#1669): a panel showing sections of a page (Look, Lens, Scene, Sky, Cam) from the catalog
 *        (slphotostudiocatalog.h), as rows for the native window. The section logic (vector rows, the tone curve and
 *        split-tone graphs, the colour wheels, the tonemapper rows, the reference still and day cycle rows, the haze
 *        and god rays rows, the LUT list) was Alchemy Viewer's Lightbox floater, then Slipstream's classic
 *        SLPanelPhotoStudioSection; Rye Mutt's notice in slphotostudio.h covers it.
 *
 * Several of these may be alive for one page at once (two panels showing the same section): nothing is shared but
 * the settings and SLPhotoStudio, which every instance reads each time it is asked for its rows.
 */

#ifndef SL_PHOTOSTUDIOSECTIONPAGE_H
#define SL_PHOTOSTUDIOSECTIONPAGE_H

#include "slphotostudio.h"
#include "slphotostudiopage.h"

#include <map>
#include <string>
#include <utility>
#include <vector>

class SLPhotoStudioSectionPage final : public slps::Page
{
public:
    explicit SLPhotoStudioSectionPage(const SLPhotoStudio::SectionDef& def);
    ~SLPhotoStudioSectionPage() override;

    void rows(std::vector<slps::Row>& out) override;
    void act(const slps::Action& a) override;
    bool plot(int row, int widget, float wDp, float hDp, slps::Mesh& out) override;
    int reveal(const std::string& section, const std::string& key) override;
    void hidden() override;

private:
    struct RowRef
    {
        int section = -1; // index into slpscat::kSections
        int row = -1;     // index into slpscat::kRows; -1 for the section's header
    };
    // A widget of the last rows, by (row, widget): its catalog widget index, or -1.
    int catalogWidget(int row, int widget) const;
    bool sectionShown(int section) const;
    bool sectionOpen(int section) const;
    void fillWidget(int index, slps::Widget& w);
    void actOn(int index, const slps::Action& a);

    // Special rows (by the classic widget names).
    void resetSection(const std::string& name);
    void toggleBypass(const std::string& which);
    void onToneCurvePointer(const slps::Action& a);
    void onSplitTonePointer(const slps::Action& a);
    void onWheel(int index, const slps::Action& a);
    void commitHazeAutomatic(int which, bool automatic);
    void commitHazeValue(int which, double display);

    SLPhotoStudio::SectionDef mDef;
    std::vector<RowRef> mRefs;              // the last rows
    std::map<int, bool> mOpen;              // a section opened or closed by the person (else its catalog state)
    std::vector<std::pair<std::string, std::string>> mLuts; // the user's LUTs: name, file
    int mToneChannel = -1;                  // the tone curve's channel list: -1 Master, 0 R, 1 G, 2 B
    std::string mLitKey;                    // Find's target, lit for a moment
    double mLitUntil = 0.0;
    // A plot drag: the handle held and the grab offset (graph units), or -1.
    int mDragHandle = -1;
    int mDragWidget = -1;
    float mGrabX = 0.f, mGrabY = 0.f;
    // A wheel's puck held (its catalog widget), and each wheel's last hue (a puck through the centre keeps it).
    int mWheelDrag = -1;
    std::map<int, float> mWheelHue;
    bool mLensDirtHeld = false;
};

#endif // SL_PHOTOSTUDIOSECTIONPAGE_H
