#include "llnetworkmetrics.h"
extern "C" LLNetworkMetrics::Registry* networkMetricsPeerRegistry() noexcept
{ return &LLNetworkMetrics::registry(); }
