#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace p3 {

inline constexpr int kTileSize = 256;
inline constexpr int kCanvasCols = 8;  // 8 * 256 = 2048 px
inline constexpr int kCanvasRows = 5;  // 5 * 256 = 1280 px
inline constexpr int kCanvasWidth = kCanvasCols * kTileSize;
inline constexpr int kCanvasHeight = kCanvasRows * kTileSize;

enum class PixelFormat {
    RGBA8 = 0
};

struct DirtyRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    bool valid() const noexcept { return w > 0 && h > 0; }
};

struct TileDirtyUpload {
    int col = 0;
    int row = 0;
    DirtyRect region{};
    const std::uint8_t* fullTileRgba = nullptr; // Puntero estable dentro de TiledSurface durante sync/prepare
};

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

// Regla estricta (02_TABLET_INPUT): eje ausente = std::nullopt, NUNCA 0.0 silencioso.
struct RawInputSample {
    InputSource source = InputSource::Synthetic_Bench;
    InputPhase phase = InputPhase::Move;
    double x = 0.0; // Coordenadas de dispositivo/ítem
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

    std::optional<double> pressure;     // [0..1] si existe
    std::optional<double> tiltXDeg;     // [-90..90] si existe
    std::optional<double> tiltYDeg;     // [-90..90] si existe
    std::optional<double> azimuthDeg;   // [0..360) derivado si tiltX/Y existen
    std::optional<double> twistDeg;     // [0..360) si existe
    double speedPxPerSec = 0.0;         // Velocidad suavizada temporalmente
};

struct ResponseCurve {
    bool enabled = true;
    double minIn = 0.0;
    double maxIn = 1.0;
    double gamma = 1.0;
    double minOut = 0.0;
    double maxOut = 1.0;
    bool invert = false;

    double evaluate(double raw) const noexcept;
};

enum class BrushFamily {
    Inking = 0,
    TexturedPencil = 1,
    Airbrush = 2,
    SmudgeMix = 3
};

inline const char* toString(BrushFamily f) noexcept {
    switch (f) {
        case BrushFamily::Inking: return "Inking";
        case BrushFamily::TexturedPencil: return "TexturedPencil";
        case BrushFamily::Airbrush: return "Airbrush";
        case BrushFamily::SmudgeMix: return "SmudgeMix";
        default: return "Unknown";
    }
}

enum class TipKind {
    ProceduralCircle = 0,
    BitmapGraphite = 1,
    BitmapBristle = 2
};

inline const char* toString(TipKind t) noexcept {
    switch (t) {
        case TipKind::ProceduralCircle: return "ProceduralCircle";
        case TipKind::BitmapGraphite: return "BitmapGraphite";
        case TipKind::BitmapBristle: return "BitmapBristle";
        default: return "Unknown";
    }
}

struct ColorRGBA8 {
    std::uint8_t r = 24;
    std::uint8_t g = 28;
    std::uint8_t b = 36;
    std::uint8_t a = 255;
};

// Esquema v1 del formato interno de pincel (01_BRUSH_ENGINE §4)
struct BrushPreset {
    std::string id;
    int schemaVersion = 1;
    std::string name;
    std::string backendType = "NativeRasterV1";
    BrushFamily family = BrushFamily::Inking;

    double baseSizePx = 18.0;
    double opacity = 1.0;        // Techo máximo de opacidad del trazo (estilo Krita)
    double flow = 1.0;           // Densidad por marca individual (separado de Opacidad)
    double spacingRatio = 0.12;  // Fracción del diámetro
    double hardness = 0.85;      // [0..1] para punta procedural
    double angleDeg = 0.0;
    bool followStrokeDirection = false;

    TipKind tipKind = TipKind::ProceduralCircle;
    bool hasPaperGrain = false;
    double grainScale = 1.0;
    double grainStrength = 0.0;
    double scatterRatio = 0.0;

    // Mezcla (Smudge)
    double smudgeLength = 0.0;   // [0..1] cuánto arrastra del lienzo
    double colorRate = 1.0;      // [0..1] cuánto pigmento nuevo aporta

    std::uint64_t seed = 0x9E3779B97F4A7C15ULL;

    ResponseCurve pressureToSize{};
    ResponseCurve pressureToOpacity{};
    ResponseCurve pressureToFlow{};
    ResponseCurve tiltToSize{false, 0.0, 1.0, 1.0, 1.0, 1.0, false};
    ResponseCurve velocityToSize{false, 0.0, 2000.0, 1.0, 1.0, 0.7, false};

    ColorRGBA8 color{24, 28, 36, 255};

    // Parámetros solicitados/importados no soportados por este backend (nunca ignorar silenciosamente)
    std::vector<std::string> unsupportedParams;
};

struct PresetCompatibilityReport {
    std::string presetId;
    std::string backendType;
    std::vector<std::string> conservedParams;
    std::vector<std::string> approximatedParams;
    std::vector<std::string> unsupportedParams;
    std::vector<std::string> missingInputAxes;
};

} // namespace p3
