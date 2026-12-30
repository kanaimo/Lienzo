#include "InputNormalizer.hpp"

#include <algorithm>
#include <cmath>

namespace studio {

namespace {
constexpr double kPi = 3.14159265358979323846;

inline double clamp01(double v) noexcept {
    return std::max(0.0, std::min(1.0, v));
}
} // namespace

double ResponseCurve::evaluate(double raw) const noexcept {
    if (!enabled) {
        return 1.0;
    }
    const double span = (maxIn - minIn);
    double t = (std::abs(span) > 1e-9) ? ((raw - minIn) / span) : 0.0;
    t = clamp01(t);
    if (invert) {
        t = 1.0 - t;
    }
    if (pointCount >= 2) {
        const int n = std::min(pointCount, 8);
        const float ft = static_cast<float>(t);
        if (ft <= ptsX[0]) {
            t = clamp01(static_cast<double>(ptsY[0]));
        } else if (ft >= ptsX[static_cast<std::size_t>(n - 1)]) {
            t = clamp01(static_cast<double>(ptsY[static_cast<std::size_t>(n - 1)]));
        } else {
            for (int i = 0; i < n - 1; ++i) {
                const float x0 = ptsX[static_cast<std::size_t>(i)];
                const float x1 = ptsX[static_cast<std::size_t>(i + 1)];
                if (ft <= x1) {
                    const float dx = x1 - x0;
                    const float localT = (dx > 1e-5f) ? ((ft - x0) / dx) : 0.0f;
                    const float y0 = ptsY[static_cast<std::size_t>(i)];
                    const float y1 = ptsY[static_cast<std::size_t>(i + 1)];
                    t = clamp01(static_cast<double>(y0 + (y1 - y0) * localT));
                    break;
                }
            }
        }
    }
    if (std::abs(gamma - 1.0) > 1e-6) {
        t = std::pow(t, gamma);
    }
    return minOut + (maxOut - minOut) * t;
}

void InputNormalizer::reset() noexcept {
    m_hasPrev = false;
    m_smoothedSpeed = 0.0;
}

NormalizedInputSample InputNormalizer::normalize(const RawInputSample& raw,
                                                 double docX,
                                                 double docY) noexcept {
    NormalizedInputSample out{};
    out.source = raw.source;
    out.phase = raw.phase;
    out.docX = docX;
    out.docY = docY;
    out.timestampUs = raw.eventTimestampUs;
    out.receivedTimestampUs = raw.receivedTimestampUs;
    out.isHistorical = raw.isHistorical;

    if (raw.pressure.has_value()) {
        out.pressure = clamp01(*raw.pressure);
    }
    if (raw.tiltXDeg.has_value()) {
        out.tiltXDeg = std::clamp(*raw.tiltXDeg, -90.0, 90.0);
    }
    if (raw.tiltYDeg.has_value()) {
        out.tiltYDeg = std::clamp(*raw.tiltYDeg, -90.0, 90.0);
    }
    if (raw.azimuthDeg.has_value()) {
        out.azimuthDeg = *raw.azimuthDeg;
    } else if (out.tiltXDeg.has_value() && out.tiltYDeg.has_value()) {
        const double az = std::atan2(*out.tiltXDeg, *out.tiltYDeg) * 180.0 / kPi;
        out.azimuthDeg = (az < 0.0) ? (az + 360.0) : az;
    }
    if (raw.twistDeg.has_value()) {
        out.twistDeg = *raw.twistDeg;
    }

    if (m_hasPrev && raw.phase == InputPhase::Move) {
        const double dx = docX - m_prevDocX;
        const double dy = docY - m_prevDocY;
        const double dist = std::hypot(dx, dy);
        const std::int64_t dtUs = std::max<std::int64_t>(250, raw.eventTimestampUs - m_prevTimestampUs);
        const double instSpeed = dist / (static_cast<double>(dtUs) * 1e-6);
        m_smoothedSpeed = m_smoothedSpeed * 0.78 + instSpeed * 0.22;
    } else {
        m_smoothedSpeed = 0.0;
    }

    out.speedPxPerSec = m_smoothedSpeed;
    m_prevDocX = docX;
    m_prevDocY = docY;
    m_prevTimestampUs = raw.eventTimestampUs;
    m_hasPrev = (raw.phase != InputPhase::Up);
    return out;
}

} // namespace studio
