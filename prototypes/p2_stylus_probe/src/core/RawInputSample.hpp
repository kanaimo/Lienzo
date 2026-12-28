#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace p2 {

enum class InputRoute : std::uint8_t {
    Qt_WM_POINTER = 0,
    Qt_Wintab = 1,
    Win32_Raw_WM_POINTER = 2,
    Win32_Raw_Wintab = 3,
    Android_Qt = 4,
    Android_JNI_MotionEvent = 5
};

enum class ToolType : std::uint8_t {
    Unknown = 0,
    Stylus = 1,
    Eraser = 2,
    Mouse = 3,
    Touch = 4
};

enum class EventKind : std::uint8_t {
    HoverEnter = 0,
    HoverMove = 1,
    HoverExit = 2,
    Down = 3,
    Move = 4,
    Up = 5,
    Unknown = 6
};

struct CapabilitiesFlags {
    bool hasPressure = false;
    bool hasTiltX = false;
    bool hasTiltY = false;
    bool hasAzimuth = false;
    bool hasTwist = false;
    bool hasHoverDistance = false;
    bool hasTangentialPressure = false;
    bool hasButtons = false;

    std::uint32_t toMask() const noexcept {
        std::uint32_t m = 0;
        if (hasPressure) m |= (1u << 0);
        if (hasTiltX) m |= (1u << 1);
        if (hasTiltY) m |= (1u << 2);
        if (hasAzimuth) m |= (1u << 3);
        if (hasTwist) m |= (1u << 4);
        if (hasHoverDistance) m |= (1u << 5);
        if (hasTangentialPressure) m |= (1u << 6);
        if (hasButtons) m |= (1u << 7);
        return m;
    }
};

// Estructura normalizada de entrada (C++20 puro, sin Qt).
// Regla crítica: los ejes no disponibles usan std::nullopt, NUNCA 0.0.
struct RawInputSample {
    std::uint64_t sampleIndex = 0;
    InputRoute route = InputRoute::Qt_WM_POINTER;
    ToolType tool = ToolType::Unknown;
    EventKind kind = EventKind::Unknown;
    std::string testTag = "freehand";

    std::uint64_t deviceId = 0;
    std::string deviceName;
    CapabilitiesFlags caps{};

    double x = 0.0;
    double y = 0.0;
    std::optional<double> pressure;          // Normalizada [0.0, 1.0]
    std::optional<double> tiltXDeg;          // Grados [-90, 90]
    std::optional<double> tiltYDeg;          // Grados [-90, 90]
    std::optional<double> azimuthDeg;        // Grados [0, 360) derivada o nativa
    std::optional<double> twistDeg;          // Grados [0, 360)
    std::optional<double> hoverDistance;     // Normalizada o unidades nativas
    std::optional<double> tangentialPressure;
    std::uint32_t buttonsMask = 0;

    bool isHistorical = false;
    std::uint32_t coalescedCount = 1; // >1 si el evento agrupó varias muestras

    // Tiempos en microsegundos (reloj monotónico steady_clock) para desglose de latencia interna:
    std::int64_t eventTimestampUs = 0;        // Timestamp reportado por SO/Qt (0 si no disponible)
    std::int64_t receivedTimestampUs = 0;     // Al entrar al adaptador/filtro C++
    std::int64_t processedTimestampUs = 0;    // Al terminar normalización y registro
    std::int64_t renderQueuedTimestampUs = 0; // Al encolar actualización visual en QSG
    std::int64_t presentedTimestampUs = 0;    // Al recibir QQuickWindow::frameSwapped (latencia interna, NO física)
};

inline const char* toString(InputRoute r) noexcept {
    switch (r) {
        case InputRoute::Qt_WM_POINTER: return "Qt_WM_POINTER";
        case InputRoute::Qt_Wintab: return "Qt_Wintab";
        case InputRoute::Win32_Raw_WM_POINTER: return "Win32_Raw_WM_POINTER";
        case InputRoute::Win32_Raw_Wintab: return "Win32_Raw_Wintab";
        case InputRoute::Android_Qt: return "Android_Qt";
        case InputRoute::Android_JNI_MotionEvent: return "Android_JNI_MotionEvent";
    }
    return "Unknown";
}

inline const char* toString(ToolType t) noexcept {
    switch (t) {
        case ToolType::Stylus: return "Stylus";
        case ToolType::Eraser: return "Eraser";
        case ToolType::Mouse: return "Mouse";
        case ToolType::Touch: return "Touch";
        default: return "Unknown";
    }
}

inline const char* toString(EventKind k) noexcept {
    switch (k) {
        case EventKind::HoverEnter: return "HoverEnter";
        case EventKind::HoverMove: return "HoverMove";
        case EventKind::HoverExit: return "HoverExit";
        case EventKind::Down: return "Down";
        case EventKind::Move: return "Move";
        case EventKind::Up: return "Up";
        default: return "Unknown";
    }
}

} // namespace p2
