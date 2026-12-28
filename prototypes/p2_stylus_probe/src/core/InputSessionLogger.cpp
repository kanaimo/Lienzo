#include "InputSessionLogger.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>

namespace p2 {

namespace {

std::string optToCsv(const std::optional<double>& v, int prec = 5) {
    if (!v.has_value()) {
        return "N/A";
    }
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(prec) << *v;
    return ss.str();
}

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            default: out += c; break;
        }
    }
    return out;
}

double percentileSorted(const std::vector<double>& sorted, double p) {
    if (sorted.empty()) return -1.0;
    const double idx = p * static_cast<double>(sorted.size() - 1);
    const std::size_t lo = static_cast<std::size_t>(std::floor(idx));
    const std::size_t hi = static_cast<std::size_t>(std::ceil(idx));
    const double frac = idx - static_cast<double>(lo);
    return sorted[lo] * (1.0 - frac) + sorted[hi] * frac;
}

} // namespace

InputSessionLogger::InputSessionLogger(std::size_t prealloc) {
    m_samples.reserve(prealloc);
}

void InputSessionLogger::clear() {
    std::lock_guard<std::mutex> lk(m_mutex);
    m_samples.clear();
    m_firstUnpresentedIdx = 0;
}

std::uint64_t InputSessionLogger::append(RawInputSample sample) {
    std::lock_guard<std::mutex> lk(m_mutex);
    sample.sampleIndex = m_samples.size() + 1;
    m_samples.push_back(std::move(sample));
    return m_samples.back().sampleIndex;
}

void InputSessionLogger::markPresentedForPending(std::int64_t presentedUs) {
    std::lock_guard<std::mutex> lk(m_mutex);
    for (std::size_t i = m_firstUnpresentedIdx; i < m_samples.size(); ++i) {
        auto& s = m_samples[i];
        if (s.renderQueuedTimestampUs > 0 && s.presentedTimestampUs == 0) {
            s.presentedTimestampUs = presentedUs;
        }
    }
    m_firstUnpresentedIdx = m_samples.size();
}

std::size_t InputSessionLogger::count() const {
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_samples.size();
}

bool InputSessionLogger::exportCsv(const std::string& path) const {
    std::vector<RawInputSample> copy;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        copy = m_samples;
    }

    std::ofstream out(path, std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    out << "sample_index,route,test_tag,tool,event_kind,device_id,device_name,caps_mask,"
           "x,y,pressure,tilt_x_deg,tilt_y_deg,azimuth_deg,twist_deg,hover_distance,tangential_pressure,"
           "buttons_mask,is_historical,coalesced_count,"
           "event_ts_us,received_ts_us,processed_ts_us,render_queued_ts_us,presented_ts_us,"
           "proc_us,queue_us,internal_present_ms\n";

    out << std::fixed << std::setprecision(4);
    for (const auto& s : copy) {
        const double procUs = (s.processedTimestampUs >= s.receivedTimestampUs && s.receivedTimestampUs > 0)
            ? static_cast<double>(s.processedTimestampUs - s.receivedTimestampUs) : -1.0;
        const double queueUs = (s.renderQueuedTimestampUs >= s.processedTimestampUs && s.processedTimestampUs > 0)
            ? static_cast<double>(s.renderQueuedTimestampUs - s.processedTimestampUs) : -1.0;
        const double presMs = (s.presentedTimestampUs >= s.receivedTimestampUs && s.presentedTimestampUs > 0 && s.receivedTimestampUs > 0)
            ? static_cast<double>(s.presentedTimestampUs - s.receivedTimestampUs) / 1000.0 : -1.0;

        out << s.sampleIndex << ","
            << toString(s.route) << ","
            << "\"" << s.testTag << "\","
            << toString(s.tool) << ","
            << toString(s.kind) << ","
            << s.deviceId << ","
            << "\"" << s.deviceName << "\","
            << s.caps.toMask() << ","
            << s.x << ","
            << s.y << ","
            << optToCsv(s.pressure) << ","
            << optToCsv(s.tiltXDeg, 3) << ","
            << optToCsv(s.tiltYDeg, 3) << ","
            << optToCsv(s.azimuthDeg, 3) << ","
            << optToCsv(s.twistDeg, 3) << ","
            << optToCsv(s.hoverDistance, 4) << ","
            << optToCsv(s.tangentialPressure, 4) << ","
            << s.buttonsMask << ","
            << (s.isHistorical ? 1 : 0) << ","
            << s.coalescedCount << ","
            << s.eventTimestampUs << ","
            << s.receivedTimestampUs << ","
            << s.processedTimestampUs << ","
            << s.renderQueuedTimestampUs << ","
            << s.presentedTimestampUs << ","
            << procUs << ","
            << queueUs << ","
            << presMs << "\n";
    }
    return true;
}

bool InputSessionLogger::exportSummaryJson(const std::string& path,
                                           const std::string& osInfo,
                                           const std::string& activeQtBackend) const {
    std::vector<RawInputSample> copy;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        copy = m_samples;
    }

    std::map<std::string, std::vector<const RawInputSample*>> byRoute;
    for (const auto& s : copy) {
        byRoute[toString(s.route)].push_back(&s);
    }

    std::ofstream out(path, std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    out << std::fixed << std::setprecision(4);
    out << "{\n"
        << "  \"os\": \"" << jsonEscape(osInfo) << "\",\n"
        << "  \"qt_active_backend\": \"" << jsonEscape(activeQtBackend) << "\",\n"
        << "  \"total_samples\": " << copy.size() << ",\n"
        << "  \"routes\": [\n";

    std::size_t idx = 0;
    for (const auto& [routeName, vec] : byRoute) {
        RouteSummary sum{};
        sum.routeName = routeName;
        sum.totalSamples = vec.size();

        std::vector<double> presentLatMs;
        double sumProc = 0.0;
        double sumQueue = 0.0;
        std::size_t procCount = 0;
        std::size_t queueCount = 0;
        std::int64_t minRx = 0;
        std::int64_t maxRx = 0;
        bool hasRxRange = false;
        bool firstPres = true;

        for (const auto* s : vec) {
            if (s->isHistorical) ++sum.historicalSamples;
            if (s->coalescedCount > 1) ++sum.coalescedEvents;

            if (s->caps.hasPressure || s->pressure.has_value()) {
                sum.seenPressure = true;
                if (s->pressure.has_value()) {
                    if (firstPres) {
                        sum.minPressure = *s->pressure;
                        sum.maxPressure = *s->pressure;
                        firstPres = false;
                    } else {
                        sum.minPressure = std::min(sum.minPressure, *s->pressure);
                        sum.maxPressure = std::max(sum.maxPressure, *s->pressure);
                    }
                }
            }
            if (s->caps.hasTiltX || s->caps.hasTiltY || s->tiltXDeg.has_value()) sum.seenTilt = true;
            if (s->caps.hasAzimuth || s->azimuthDeg.has_value()) sum.seenAzimuth = true;
            if (s->caps.hasTwist || s->twistDeg.has_value()) sum.seenTwist = true;
            if (s->caps.hasHoverDistance || s->kind == EventKind::HoverMove) sum.seenHover = true;
            if (s->caps.hasButtons || s->buttonsMask != 0) sum.seenButtons = true;

            if (s->receivedTimestampUs > 0) {
                if (!hasRxRange) {
                    minRx = maxRx = s->receivedTimestampUs;
                    hasRxRange = true;
                } else {
                    minRx = std::min(minRx, s->receivedTimestampUs);
                    maxRx = std::max(maxRx, s->receivedTimestampUs);
                }
            }
            if (s->processedTimestampUs >= s->receivedTimestampUs && s->receivedTimestampUs > 0) {
                sumProc += static_cast<double>(s->processedTimestampUs - s->receivedTimestampUs);
                ++procCount;
            }
            if (s->renderQueuedTimestampUs >= s->processedTimestampUs && s->processedTimestampUs > 0) {
                sumQueue += static_cast<double>(s->renderQueuedTimestampUs - s->processedTimestampUs);
                ++queueCount;
            }
            if (s->presentedTimestampUs >= s->receivedTimestampUs && s->presentedTimestampUs > 0 && s->receivedTimestampUs > 0) {
                presentLatMs.push_back(static_cast<double>(s->presentedTimestampUs - s->receivedTimestampUs) / 1000.0);
            }
        }

        if (hasRxRange && maxRx > minRx) {
            sum.durationSec = static_cast<double>(maxRx - minRx) / 1e6;
            sum.effectiveHz = static_cast<double>(sum.totalSamples) / sum.durationSec;
        }
        if (procCount > 0) sum.avgProcessUs = sumProc / static_cast<double>(procCount);
        if (queueCount > 0) sum.avgQueueUs = sumQueue / static_cast<double>(queueCount);
        if (!presentLatMs.empty()) {
            double totalP = 0.0;
            for (double v : presentLatMs) totalP += v;
            sum.avgInternalPresentMs = totalP / static_cast<double>(presentLatMs.size());
            std::sort(presentLatMs.begin(), presentLatMs.end());
            sum.p95InternalPresentMs = percentileSorted(presentLatMs, 0.95);
        }

        out << "    {\n"
            << "      \"route\": \"" << jsonEscape(sum.routeName) << "\",\n"
            << "      \"total_samples\": " << sum.totalSamples << ",\n"
            << "      \"historical_samples\": " << sum.historicalSamples << ",\n"
            << "      \"coalesced_events\": " << sum.coalescedEvents << ",\n"
            << "      \"duration_sec\": " << sum.durationSec << ",\n"
            << "      \"effective_hz\": " << sum.effectiveHz << ",\n"
            << "      \"seen_pressure\": " << (sum.seenPressure ? "true" : "false") << ",\n"
            << "      \"min_pressure\": " << sum.minPressure << ",\n"
            << "      \"max_pressure\": " << sum.maxPressure << ",\n"
            << "      \"seen_tilt\": " << (sum.seenTilt ? "true" : "false") << ",\n"
            << "      \"seen_azimuth\": " << (sum.seenAzimuth ? "true" : "false") << ",\n"
            << "      \"seen_twist\": " << (sum.seenTwist ? "true" : "false") << ",\n"
            << "      \"seen_hover\": " << (sum.seenHover ? "true" : "false") << ",\n"
            << "      \"seen_buttons\": " << (sum.seenButtons ? "true" : "false") << ",\n"
            << "      \"avg_process_us\": " << sum.avgProcessUs << ",\n"
            << "      \"avg_queue_us\": " << sum.avgQueueUs << ",\n"
            << "      \"avg_internal_present_ms\": " << sum.avgInternalPresentMs << ",\n"
            << "      \"p95_internal_present_ms\": " << sum.p95InternalPresentMs << "\n"
            << "    }" << (++idx < byRoute.size() ? "," : "") << "\n";
    }

    out << "  ]\n}\n";
    return true;
}

} // namespace p2
