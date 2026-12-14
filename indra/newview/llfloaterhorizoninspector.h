/**
 * @file llfloaterhorizoninspector.h
 * @brief Compact status bar and expandable pop-out inspector for distant horizon region proxies.
 */
#pragma once

#include "llfloater.h"

class LLButton;
class LLPanel;
class LLProgressBar;
class LLTextBox;

class LLFloaterHorizonInspector : public LLFloater
{
    friend class LLFloaterReg;

public:
    bool postBuild() override;
    void draw() override;
    void onClose(bool app_quitting) override;

private:
    explicit LLFloaterHorizonInspector(const LLSD& key);

    void onToggleExpanded();
    void onClearCache();
    void applyLayoutMode();
    void refreshTelemetry();

    bool           mExpanded     = false;
    double         mLastRefresh  = -1.0;

    LLTextBox*     mCompactText  = nullptr;
    LLButton*      mExpandBtn    = nullptr;
    LLPanel*       mDetailPanel  = nullptr;
    LLTextBox*     mRegionText   = nullptr;
    LLProgressBar* mChunkBar     = nullptr;
    LLTextBox*     mStatusText   = nullptr;
    LLTextBox*     mCoverageText = nullptr;
    LLTextBox*     mGeomText     = nullptr;
    LLTextBox*     mMemText      = nullptr;
    LLTextBox*     mVramUnitText = nullptr;
    LLButton*      mClearBtn     = nullptr;
};
