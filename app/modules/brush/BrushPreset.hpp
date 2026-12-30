#pragma once

#include "../core/Types.hpp"
#include "../input/InputTypes.hpp"
#include "BrushModel.hpp"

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
    CustomBitmap = 5,
    BitmapChalk = 6
};

inline const char* toString(TipKind t) noexcept {
    switch (t) {
        case TipKind::ProceduralCircle: return "ProceduralCircle";
        case TipKind::BitmapGraphite: return "BitmapGraphite";
        case TipKind::BitmapBristle: return "BitmapBristle";
        case TipKind::ProceduralEllipse: return "ProceduralEllipse";
        case TipKind::BitmapCharcoal: return "BitmapCharcoal";
        case TipKind::CustomBitmap: return "CustomBitmap";
        case TipKind::BitmapChalk: return "BitmapChalk";
        default: return "Unknown";
    }
}

enum class DualBrushMode {
    Multiply = 0,
    LinearBurn = 1,
    ColorBurn = 2,
    Darken = 3,
    Subtract = 4,
    Mask = 5
};

inline const char* toString(DualBrushMode m) noexcept {
    switch (m) {
        case DualBrushMode::Multiply: return "Multiply";
        case DualBrushMode::LinearBurn: return "LinearBurn";
        case DualBrushMode::ColorBurn: return "ColorBurn";
        case DualBrushMode::Darken: return "Darken";
        case DualBrushMode::Subtract: return "Subtract";
        case DualBrushMode::Mask: return "Mask";
        default: return "Multiply";
    }
}

enum class TextureBlendMode {
    Multiply = 0,
    Subtract = 1,
    LinearHeight = 2,
    Height = 3,
    ColorBurn = 4,
    Overlay = 5,
    ColorDodge = 6
};

inline const char* toString(TextureBlendMode m) noexcept {
    switch (m) {
        case TextureBlendMode::Multiply: return "Multiply";
        case TextureBlendMode::Subtract: return "Subtract";
        case TextureBlendMode::LinearHeight: return "LinearHeight";
        case TextureBlendMode::Height: return "Height";
        case TextureBlendMode::ColorBurn: return "ColorBurn";
        case TextureBlendMode::Overlay: return "Overlay";
        case TextureBlendMode::ColorDodge: return "ColorDodge";
        default: return "LinearHeight";
    }
}

enum class GrainMode {
    Texturized = 0, // Anclado al documento (como papel real)
    Rolling = 1     // Avanza/rueda con cada huella del pincel (TxtC en .tpl)
};

inline const char* toString(GrainMode m) noexcept {
    switch (m) {
        case GrainMode::Texturized: return "Texturized";
        case GrainMode::Rolling: return "Rolling";
        default: return "Texturized";
    }
}

struct BrushPreset {
    std::string id;
    int schemaVersion = 3;
    std::string name;
    std::string category = "Dibujo";
    std::string backendType = "NativeRasterV3";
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
    bool tipFlipX = false;
    bool tipFlipY = false;
    bool randomFlipX = false;
    bool randomFlipY = false;

    // Pincel Dual: segunda punta móvil que recorta/esculpe dinámicamente la máscara principal
    bool dualBrushEnabled = false;
    DualBrushMode dualBrushMode = DualBrushMode::Multiply;
    TipKind dualTipKind = TipKind::ProceduralCircle;
    double dualSizeRatio = 1.0;        // Escala respecto a baseSizePx (ej. 1.46 = 146%)
    double dualHardness = 0.25;
    double dualSpacingRatio = 0.80;
    double dualScatterRatio = 0.0;
    double dualAngleDeg = 0.0;
    double dualAngleJitter = 0.0;
    double dualAspectRatio = 1.0;
    bool dualFlipX = false;
    bool dualRandomFlipX = false;
    bool dualRandomFlipY = false;
    bool dualBothAxes = true;
    int dualCount = 1;
    int dualTipWidth = 0;
    int dualTipHeight = 0;
    std::vector<float> dualTipAlpha;

    // Textura Dual: absorción universal del lienzo + textura propia del material del pincel
    bool hasPaperGrain = false;
    double canvasAbsorption = 1.0;     // 0..1.5: peso de absorción del soporte del lienzo global
    double grainScale = 1.0;           // Escala del grano del pincel
    double grainStrength = 0.0;        // Fuerza de grano legado / acoplamiento
    double tipGrainStrength = 0.0;     // 0..1: textura propia del material (tiza/crayón/grafito/patrón)
    double tipGrainScale = 1.0;        // 0.25..4.0: escala de la textura propia del pincel
    double tipGrainContrast = 1.0;     // 0.25..2.5: contraste interno del grano del pincel
    double tipGrainBrightness = 0.0;   // -0.5..0.5: brillo de la textura propia (textureBrightness)
    TextureBlendMode textureBlendMode = TextureBlendMode::LinearHeight;
    GrainMode grainMode = GrainMode::Texturized;
    bool softTexturing = true;         // Transición suave estilo Krita 5.3 / Photoshop
    double textureDepth = 1.0;         // 0..1: profundidad de tallado de la textura
    double textureMinDepth = 0.0;      // 0..1: profundidad mínima por dinámica de presión
    double textureDepthJitter = 0.0;   // 0..1: variación de profundidad por huella
    bool texturePressureDepth = false; // true cuando textureDepthDynamics bVTy == 2
    bool protectTexture = false;       // Flag de protección de escala/textura (.tpl)
    int customGrainWidth = 0;          // Patrón/textura bitmap embebido (.kpp / .abr patt / .tpl tppa)
    int customGrainHeight = 0;
    std::vector<float> customGrainAlpha;

    double scatterRatio = 0.0;
    int scatterCount = 1;              // 1..8 huellas por intervalo (Cnt en .tpl/.abr)
    bool scatterBothAxes = true;       // true = X e Y; false = solo perpendicular al trazo
    double rotationJitter = 0.0;
    double sizeJitter = 0.0;
    double opacityJitter = 0.0;
    double minRoundness = 0.08;        // 0.08..1.0 límite inferior para dinámica de redondez
    double roundnessJitter = 0.0;      // 0..1 variación aleatoria de achatamiento por huella

    // Dinámicas expresivas estilo Krita + libmypaint
    double tiltToAspect = 0.0;         // 0..1: inclinar el lápiz aplana el dab para sombrear de lado
    double tiltToAngle = 0.0;          // 0..1: orienta la punta al azimut de inclinación del stylus

    double smudgeLength = 0.0;
    double colorRate = 1.0;
    double wetDilution = 0.0;          // 0..1: dilución húmeda y halo/granulación en bordes

    std::uint64_t seed = 0x9E3779B97F4A7C15ULL;

    ResponseCurve pressureToSize{};
    ResponseCurve pressureToOpacity{};
    ResponseCurve pressureToFlow{};
    ResponseCurve tiltToSize{false, 0.0, 1.0, 1.0, 1.0, 1.0, false};
    ResponseCurve velocityToSize{false, 0.0, 2000.0, 1.0, 1.0, 0.7, false};

    ColorRGBA8 color{24, 28, 36, 255};
    bool hasPresetColor = false;
    std::vector<std::string> unsupportedParams;
    std::vector<std::string> approximatedParams;

    // Plan A: fundamentos extensibles y retrocompatibles
    BrushProvenance provenance{};
    BrushSurfaceConfig surfaceConfig{};
    std::shared_ptr<const BrushResourceBlob> originalPrimaryTipResource;
    std::shared_ptr<const BrushResourceBlob> originalDualTipResource;
    std::shared_ptr<const BrushResourceBlob> originalGrainResource;
    std::vector<DynamicBinding> dynamicBindings;
    std::vector<RawParamRecord> rawSourceParams;
    std::vector<ParamCompatibilityEntry> paramAudit;
    std::shared_ptr<const BrushPreset> importedDefaults;
};

inline void captureBrushDefaults(BrushPreset& p) {
    auto snap = std::make_shared<BrushPreset>(p);
    snap->customTipAlpha.clear();
    snap->dualTipAlpha.clear();
    snap->customGrainAlpha.clear();
    snap->originalPrimaryTipResource.reset();
    snap->originalDualTipResource.reset();
    snap->originalGrainResource.reset();
    snap->rawSourceParams.clear();
    snap->paramAudit.clear();
    snap->importedDefaults.reset();
    p.importedDefaults = std::move(snap);
}

inline bool restoreBrushDefaults(BrushPreset& p) {
    if (!p.importedDefaults) {
        return false;
    }
    const std::string keepId = p.id;
    const std::string keepName = p.name;
    const std::string keepCategory = p.category;
    const int keepCustomTipW = p.customTipWidth;
    const int keepCustomTipH = p.customTipHeight;
    auto keepCustomTipAlpha = std::move(p.customTipAlpha);
    const int keepDualTipW = p.dualTipWidth;
    const int keepDualTipH = p.dualTipHeight;
    auto keepDualTipAlpha = std::move(p.dualTipAlpha);
    const int keepCustomGrainW = p.customGrainWidth;
    const int keepCustomGrainH = p.customGrainHeight;
    auto keepCustomGrainAlpha = std::move(p.customGrainAlpha);
    auto keepOrigPrimary = std::move(p.originalPrimaryTipResource);
    auto keepOrigDual = std::move(p.originalDualTipResource);
    auto keepOrigGrain = std::move(p.originalGrainResource);
    auto keepProvenance = std::move(p.provenance);
    auto keepRawSource = std::move(p.rawSourceParams);
    auto keepAudit = std::move(p.paramAudit);
    auto keepDefaults = p.importedDefaults;

    p = *keepDefaults;
    p.id = keepId;
    p.name = keepName;
    p.category = keepCategory;
    p.customTipWidth = keepCustomTipW;
    p.customTipHeight = keepCustomTipH;
    p.customTipAlpha = std::move(keepCustomTipAlpha);
    p.dualTipWidth = keepDualTipW;
    p.dualTipHeight = keepDualTipH;
    p.dualTipAlpha = std::move(keepDualTipAlpha);
    p.customGrainWidth = keepCustomGrainW;
    p.customGrainHeight = keepCustomGrainH;
    p.customGrainAlpha = std::move(keepCustomGrainAlpha);
    p.originalPrimaryTipResource = std::move(keepOrigPrimary);
    p.originalDualTipResource = std::move(keepOrigDual);
    p.originalGrainResource = std::move(keepOrigGrain);
    p.provenance = std::move(keepProvenance);
    p.rawSourceParams = std::move(keepRawSource);
    p.paramAudit = std::move(keepAudit);
    p.importedDefaults = std::move(keepDefaults);
    return true;
}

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
    std::vector<ParamCompatibilityEntry> entries;
};

} // namespace studio
