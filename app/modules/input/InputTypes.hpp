#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace studio {

enum class InputSource {
    Win32_WM_POINTER_History = 0,
    Qt_TabletEvent = 1,
    Synthetic_Bench = 2
};

inline const char* toString(InputSource s) noexcept {
    switch (s) {
        case InputSource::Win32_WM_POINTER_History: return "Win32_WM_POINTER_History";
        case InputSource::Qt_TabletEvent: return "Qt_TabletEvent";
        case InputSource::Synthetic_Bench: return "Synthetic_Bench";
        default: return "Unknown";
    }
}

enum class InputPhase {
    Down = 0,
    Move = 1,
    Up = 2
};

struct InputCapabilities {
    bool hasPressure = false;
    bool hasTiltX = false;
    bool hasTiltY = false;
    bool hasAzimuth = false;
    bool hasTwist = false;
    bool hasHover = false;
};

// Contrato estricto (02_TABLET_INPUT): eje ausente = std::nullopt, NUNCA 0.0 silencioso.
struct RawInputSample {
    InputSource source = InputSource::Synthetic_Bench;
    InputPhase phase = InputPhase::Move;
    double x = 0.0;
    double y = 0.0;
    std::int64_t eventTimestampUs = 0;
    std::int64_t receivedTimestampUs = 0;
    bool isHistorical = false;

    std::optional<double> pressure;
    std::optional<double> tiltXDeg;
    std::optional<double> tiltYDeg;
    std::optional<double> azimuthDeg;
    std::optional<double> twistDeg;
    std::optional<double> hoverDistance;

    InputCapabilities caps{};
};

struct NormalizedInputSample {
    InputSource source = InputSource::Synthetic_Bench;
    InputPhase phase = InputPhase::Move;
    double docX = 0.0;
    double docY = 0.0;
    std::int64_t timestampUs = 0;
    std::int64_t receivedTimestampUs = 0;
    bool isHistorical = false;

    std::optional<double> pressure;
    std::optional<double> tiltXDeg;
    std::optional<double> tiltYDeg;
    std::optional<double> azimuthDeg;
    std::optional<double> twistDeg;
    double speedPxPerSec = 0.0;
};

struct ResponseCurve {
    bool enabled = true;
    double minIn = 0.0;
    double maxIn = 1.0;
    double gamma = 1.0;
    double minOut = 0.0;
    double maxOut = 1.0;
    bool invert = false;

    int pointCount = 0;
    std::array<float, 8> ptsX{0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    std::array<float, 8> ptsY{0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};

    double evaluate(double raw) const noexcept;
};

} // namespace studio
