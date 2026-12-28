#pragma once

#include "RawInputSample.hpp"

#include <cstddef>
#include <mutex>
#include <string>
#include <vector>

namespace p2 {

struct RouteSummary {
    std::string routeName;
    std::size_t totalSamples = 0;
    std::size_t historicalSamples = 0;
    std::size_t coalescedEvents = 0;
    double durationSec = 0.0;
    double effectiveHz = 0.0;

    bool seenPressure = false;
    bool seenTilt = false;
    bool seenAzimuth = false;
    bool seenTwist = false;
    bool seenHover = false;
    bool seenButtons = false;

    double minPressure = 0.0;
    double maxPressure = 0.0;
    double avgProcessUs = 0.0;
    double avgQueueUs = 0.0;
    double avgInternalPresentMs = -1.0; // -1 si no hay frameSwapped asociado
    double p95InternalPresentMs = -1.0;
};

class InputSessionLogger {
public:
    explicit InputSessionLogger(std::size_t prealloc = 65536);

    void clear();
    std::uint64_t append(RawInputSample sample);
    void markPresentedForPending(std::int64_t presentedUs);
    std::size_t count() const;

    bool exportCsv(const std::string& path) const;
    bool exportSummaryJson(const std::string& path,
                           const std::string& osInfo,
                           const std::string& activeQtBackend) const;

private:
    mutable std::mutex m_mutex;
    std::vector<RawInputSample> m_samples;
    std::size_t m_firstUnpresentedIdx = 0;
};

} // namespace p2
