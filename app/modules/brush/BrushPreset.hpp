#pragma once

#include "../core/Types.hpp"
#include "../input/InputTypes.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace studio {

enum class BrushFamily {
    Inking = 0,
    TexturedPencil = 1,
    Airbrush = 2,
    SmudgeMix = 3,
    Calligraphic = 4,
    Charcoal = 5
};

inline const char* toString(BrushFamily f) noexcept {
    switch (f) {
        case BrushFamily::Inking: return "Inking";
        case BrushFamily::TexturedPencil: return "TexturedPencil";
        case BrushFamily::Airbrush: return "Airbrush";
        case BrushFamily::SmudgeMix: return "SmudgeMix";
        case BrushFamily::Calligraphic: return "Calligraphic";
        case BrushFamily::Charcoal: return "Charcoal";
        default: return "Unknown";
    }
}

enum class TipKind {
    ProceduralCircle = 0,
    BitmapGraphite = 1,
    BitmapBristle = 2,
    ProceduralEllipse = 3,
    BitmapCharcoal = 4,
    CustomBitmap = 5
};

inline const char* toString(TipKind t) noexcept {
    switch (t) {
        case TipKind::ProceduralCircle: return "ProceduralCircle";
        case TipKind::BitmapGraphite: return "BitmapGraphite";
        case TipKind::BitmapBristle: return "BitmapBristle";
        case TipKind::ProceduralEllipse: return "ProceduralEllipse";
        case TipKind::BitmapCharcoal: return "BitmapCharcoal";
        case TipKind::CustomBitmap: return "CustomBitmap";
        default: return "Unknown";
    }
}

struct BrushPreset {
    std::string id;
    int schemaVersion = 2;
    std::string name;
    std::string backendType = "NativeRasterV2";
    BrushFamily family = BrushFamily::Inking;

    double baseSizePx = 18.0;
    double opacity = 1.0;
    double flow = 1.0;
    double spacingRatio = 0.12;
    double hardness = 0.85;
    double angleDeg = 0.0;
    double aspectRatio = 1.0;          // 1.0 = circular, < 1.0 = elipse / cincel caligráfico
    bool followStrokeDirection = false;
    double directionSmooth = 0.35;     // Filtro suave tipo libmypaint sobre ángulo de trazo
    bool isEraser = false;

    TipKind tipKind = TipKind::ProceduralCircle;
    int customTipWidth = 0;
    int customTipHeight = 0;
    std::vector<float> customTipAlpha;

    bool hasPaperGrain = false;
    double grainScale = 1.0;
    double grainStrength = 0.0;
    double scatterRatio = 0.0;
    double rotationJitter = 0.0;
    double sizeJitter = 0.0;
    double opacityJitter = 0.0;

    // Dinámicas expresivas estilo Krita + libmypaint
    double tiltToAspect = 0.0;         // 0..1: inclinar el lápiz aplana el dab para sombrear de lado
    double tiltToAngle = 0.0;          // 0..1: orienta la punta al azimut de inclinación del stylus

    double smudgeLength = 0.0;
    double colorRate = 1.0;

    std::uint64_t seed = 0x9E3779B97F4A7C15ULL;

    ResponseCurve pressureToSize{};
    ResponseCurve pressureToOpacity{};
    ResponseCurve pressureToFlow{};
    ResponseCurve tiltToSize{false, 0.0, 1.0, 1.0, 1.0, 1.0, false};
    ResponseCurve velocityToSize{false, 0.0, 2000.0, 1.0, 1.0, 0.7, false};

    ColorRGBA8 color{24, 28, 36, 255};
    std::vector<std::string> unsupportedParams;
    std::vector<std::string> approximatedParams;
};

struct PresetCompatibilityReport {
    bool success = true;
    std::string presetId;
    std::string presetName;
    std::string sourceFormat = "Native";
    std::string backendType;
    std::string errorMessage;
    std::vector<std::string> conservedParams;
    std::vector<std::string> approximatedParams;
    std::vector<std::string> unsupportedParams;
    std::vector<std::string> missingInputAxes;
};

} // namespace studio
