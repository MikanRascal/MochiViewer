#pragma once
#include "ssnewuimetricsmodel.h"
#include "llkeyboard.h"
#include <RmlUi/Core/DataModelHandle.h>
#include <functional>
#include <map>
namespace Rml { class DataModelConstructor; class Event; }
class SSNewUIWindow;
// One explorer implementation serves Settings and independently live pinned monitors.
class SSNewUIMetricExplorer
{
public:
    bool bind(Rml::DataModelConstructor&, SSNewUIWindow*, std::function<void()> refresh);
    std::string render(double now);
    std::string navigation(const std::string& collection="Metrics") const;
    std::string page = "Overview", signal = "frame";
    bool treeMonitor = false, compact = false;
    void selectPlacement(const std::string& owner, const std::string& name);
    bool onKey(KEY key);
    void search(const std::string& query);
private:
    SSNewUIWindow* mWindow = nullptr;
    std::function<void()> mRefresh;
    std::string mQuery, mTreeGroup, mLastQuery;
    int mRange = 60, mCursor = -1;
    size_t mChoiceFirst = 0, mTreeFirst = 0;
    double mHeldAt = 0;
    bool mPaused = false;
    ssmetrics::Series mHeldHistory;
    ssmetrics::Reading mHeldReading;
    std::map<std::string, ssmetrics::Reading> mHeldGpu;
};
