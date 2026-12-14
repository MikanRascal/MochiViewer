// Main-thread, read-only numeric producers. No renderer work or setting writes.
#pragma once
#include "ssnewuimetricsmodel.h"
#include "ssnewuisettingsmodel.h"
#include "ssnewuiprefsfeatures.h"
#include <map>
#include <string>
#include <vector>
class SSNewUIMetrics
{
public:
    static SSNewUIMetrics& instance();
    // Each visible Settings explorer / pinned monitor renews demand independently.
    ssprefs::GpuCostSnapshot existingGpuCosts(bool enableExistingTimers = false);
    void request(const std::string& signal, double now);
    void requestFamilies(double now,const std::string& family="");
    std::vector<sssettings::ActivePass> activePasses();
    const std::vector<ssmetrics::Definition>& definitions() const { return mDefinitions; }
    const ssmetrics::Definition* definition(const std::string& id) const;
    const ssmetrics::Series& history(const std::string& id) const;
    ssmetrics::Reading reading(const std::string& id) const;
    // Memory breakdown inputs, refreshed at 1 Hz while the Memory family is on screen,
    // from figures the renderer / governor / caches already keep (no queries, no walks).
    const sssettings::VramInput& vram() const { return mVram; }
    const sssettings::RamInput& ram() const { return mRam; }
private:
    SSNewUIMetrics();
    void poll(double now);
    std::vector<ssmetrics::Definition> mDefinitions;
    std::map<std::string, ssmetrics::Series> mHistory;
    std::map<std::string, ssmetrics::Reading> mReadings;
    ssmetrics::Demand mDemand;
    sssettings::VramInput mVram;
    sssettings::RamInput mRam;
    double mNextPoll = 0, mNextSlow = 0, mLastWallAt = 0;
};
