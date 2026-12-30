#pragma once

#include "../input/InputTypes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace studio {

// =========================================================================
// 1. TAXONOMÍA DE RECURSOS GRÁFICOS ORIGINALES (inmutables y compartidos)
// =========================================================================
enum class ResourceFormat {
    Unknown = 0,
    AlphaMask8 = 1,
    AlphaMask16 = 2,
    AlphaMaskF32 = 3,
    Grayscale8 = 4,
    Grayscale16 = 5,
    GrayscaleF32 = 6,
    Rgb8 = 7,
    Rgba8 = 8,
    Rgba16 = 9,
    RgbaF32 = 10,
    Procedural = 11
};

inline const char* toString(ResourceFormat f) noexcept {
    switch (f) {
        case ResourceFormat::AlphaMask8: return "AlphaMask8";
        case ResourceFormat::AlphaMask16: return "AlphaMask16";
        case ResourceFormat::AlphaMaskF32: return "AlphaMaskF32";
        case ResourceFormat::Grayscale8: return "Grayscale8";
        case ResourceFormat::Grayscale16: return "Grayscale16";
        case ResourceFormat::GrayscaleF32: return "GrayscaleF32";
        case ResourceFormat::Rgb8: return "Rgb8";
        case ResourceFormat::Rgba8: return "Rgba8";
        case ResourceFormat::Rgba16: return "Rgba16";
        case ResourceFormat::RgbaF32: return "RgbaF32";
        case ResourceFormat::Procedural: return "Procedural";
        default: return "Unknown";
    }
}

enum class BrushResourceKind {
    PrimaryTip = 0,
    SecondaryTip = 1,
    TipTexture = 2,
    MaterialTexture = 3,
    TipSequence = 4,
    CompositeTip = 5
};

inline const char* toString(BrushResourceKind k) noexcept {
    switch (k) {
        case BrushResourceKind::PrimaryTip: return "PrimaryTip";
        case BrushResourceKind::SecondaryTip: return "SecondaryTip";
        case BrushResourceKind::TipTexture: return "TipTexture";
        case BrushResourceKind::MaterialTexture: return "MaterialTexture";
        case BrushResourceKind::TipSequence: return "TipSequence";
        case BrushResourceKind::CompositeTip: return "CompositeTip";
        default: return "PrimaryTip";
    }
}

// Recurso gráfico inmutable compartido entre preset, caché y backends.
// Conserva metadatos originales (formato, dimensiones reales, canales, frames)
// incluso cuando el backend actual sólo consume una vista monocroma float.
struct BrushResourceBlob {
    std::string id;
    std::string name;
    std::string sourceFormat;
    BrushResourceKind kind = BrushResourceKind::PrimaryTip;
    ResourceFormat format = ResourceFormat::AlphaMaskF32;
    int width = 0;
    int height = 0;
    int originalWidth = 0;
    int originalHeight = 0;
    int channelCount = 1;
    int bitDepth = 8;
    int frameCount = 1;
    bool downsampled = false;
    bool convertedToGrayscale = false;
    std::vector<std::uint8_t> rawBytes; // Opcional: payload original sin pérdida cuando está disponible
};

// =========================================================================
// 2. COMPATIBILIDAD, PROCEDENCIA Y AUDITORÍA DE 5 ESTADOS
// =========================================================================
enum class ParamStatus {
    Exact = 0,         // Conservada exactamente y ejecutada por el backend
    Transformed = 1,   // Conservada con transformación (clamp, escala, conversión de canal)
    Approximated = 2,  // Aproximada con fórmula o modelo distinto al original
    Unsupported = 3,   // Reconocida en el formato de origen, no ejecutada por el backend
    Unidentified = 4   // Clave/bloque no identificado en el formato de origen
};

inline const char* toString(ParamStatus s) noexcept {
    switch (s) {
        case ParamStatus::Exact: return "Exact";
        case ParamStatus::Transformed: return "Transformed";
        case ParamStatus::Approximated: return "Approximated";
        case ParamStatus::Unsupported: return "Unsupported";
        case ParamStatus::Unidentified: return "Unidentified";
        default: return "Unidentified";
    }
}

struct ParamCompatibilityEntry {
    std::string key;
    ParamStatus status = ParamStatus::Unidentified;
    std::string sourceRawValue;
    std::string detail;
};

struct RawParamRecord {
    std::string scope;
    std::string key;
    std::string rawType;
    std::string rawValue;
};

struct BrushProvenance {
    std::string sourceFormat = "Native";
    std::string sourceName;
    std::string sourceUuid;
    std::string sourceToolClass;
};

// =========================================================================
// 3. SISTEMA GENERAL DE SENSORES, OPERADORES, CURVAS Y PRECOMPILACIÓN
// =========================================================================
enum class DynamicSensor : std::uint8_t {
    Constant = 0,
    Unavailable = 1,
    Pressure = 2,
    Velocity = 3,
    StrokeDirection = 4,
    TiltX = 5,
    TiltY = 6,
    TiltMagnitude = 7,
    Azimuth = 8,
    PenRotation = 9,
    DistanceTraveled = 10,
    ElapsedTime = 11,
    Random = 12,
    Fade = 13,
    Count = 14
};

inline const char* toString(DynamicSensor s) noexcept {
    switch (s) {
        case DynamicSensor::Constant: return "Constant";
        case DynamicSensor::Unavailable: return "Unavailable";
        case DynamicSensor::Pressure: return "Pressure";
        case DynamicSensor::Velocity: return "Velocity";
        case DynamicSensor::StrokeDirection: return "StrokeDirection";
        case DynamicSensor::TiltX: return "TiltX";
        case DynamicSensor::TiltY: return "TiltY";
        case DynamicSensor::TiltMagnitude: return "TiltMagnitude";
        case DynamicSensor::Azimuth: return "Azimuth";
        case DynamicSensor::PenRotation: return "PenRotation";
        case DynamicSensor::DistanceTraveled: return "DistanceTraveled";
        case DynamicSensor::ElapsedTime: return "ElapsedTime";
        case DynamicSensor::Random: return "Random";
        case DynamicSensor::Fade: return "Fade";
        default: return "Unavailable";
    }
}

enum class DynamicTarget : std::uint8_t {
    Size = 0,
    Opacity = 1,
    Flow = 2,
    Angle = 3,
    Roundness = 4,
    Spacing = 5,
    Scatter = 6,
    TextureStrength = 7,
    TextureDepth = 8,
    Color = 9,
    Mix = 10,
    Count = 11
};

inline const char* toString(DynamicTarget t) noexcept {
    switch (t) {
        case DynamicTarget::Size: return "Size";
        case DynamicTarget::Opacity: return "Opacity";
        case DynamicTarget::Flow: return "Flow";
        case DynamicTarget::Angle: return "Angle";
        case DynamicTarget::Roundness: return "Roundness";
        case DynamicTarget::Spacing: return "Spacing";
        case DynamicTarget::Scatter: return "Scatter";
        case DynamicTarget::TextureStrength: return "TextureStrength";
        case DynamicTarget::TextureDepth: return "TextureDepth";
        case DynamicTarget::Color: return "Color";
        case DynamicTarget::Mix: return "Mix";
        default: return "Size";
    }
}

enum class DynamicCombineOp : std::uint8_t {
    Multiply = 0,
    Add = 1,
    Subtract = 2,
    Min = 3,
    Max = 4,
    Replace = 5
};

inline const char* toString(DynamicCombineOp op) noexcept {
    switch (op) {
        case DynamicCombineOp::Multiply: return "Multiply";
        case DynamicCombineOp::Add: return "Add";
        case DynamicCombineOp::Subtract: return "Subtract";
        case DynamicCombineOp::Min: return "Min";
        case DynamicCombineOp::Max: return "Max";
        case DynamicCombineOp::Replace: return "Replace";
        default: return "Multiply";
    }
}

struct DynamicCurve {
    double minIn = 0.0;
    double maxIn = 1.0;
    double gamma = 1.0;
    double minOut = 0.0;
    double maxOut = 1.0;
    bool invert = false;
    double constantValue = 1.0; // Usado cuando sensor == Constant o como fallback si Unavailable

    int pointCount = 0;
    std::array<float, 8> ptsX{0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    std::array<float, 8> ptsY{0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};

    static DynamicCurve fromResponseCurve(const ResponseCurve& rc) noexcept {
        DynamicCurve out{};
        out.minIn = rc.minIn;
        out.maxIn = rc.maxIn;
        out.gamma = rc.gamma;
        out.minOut = rc.minOut;
        out.maxOut = rc.maxOut;
        out.invert = rc.invert;
        out.pointCount = rc.pointCount;
        out.ptsX = rc.ptsX;
        out.ptsY = rc.ptsY;
        return out;
    }

    double evaluateUncompiled(double raw) const noexcept {
        const double span = (maxIn - minIn);
        double t = (std::abs(span) > 1e-9) ? std::clamp((raw - minIn) / span, 0.0, 1.0) : 0.0;
        if (pointCount >= 2) {
            const int n = std::min(pointCount, 8);
            if (t <= static_cast<double>(ptsX[0])) {
                t = static_cast<double>(ptsY[0]);
            } else if (t >= static_cast<double>(ptsX[static_cast<std::size_t>(n - 1)])) {
                t = static_cast<double>(ptsY[static_cast<std::size_t>(n - 1)]);
            } else {
                for (int i = 0; i + 1 < n; ++i) {
                    const double x0 = static_cast<double>(ptsX[static_cast<std::size_t>(i)]);
                    const double x1 = static_cast<double>(ptsX[static_cast<std::size_t>(i + 1)]);
                    if (t >= x0 && t <= x1) {
                        const double y0 = static_cast<double>(ptsY[static_cast<std::size_t>(i)]);
                        const double y1 = static_cast<double>(ptsY[static_cast<std::size_t>(i + 1)]);
                        const double seg = (x1 - x0) > 1e-6 ? (t - x0) / (x1 - x0) : 0.0;
                        t = y0 + (y1 - y0) * seg;
                        break;
                    }
                }
            }
            t = std::clamp(t, 0.0, 1.0);
        } else {
            const double g = std::max(0.05, gamma);
            t = std::pow(t, g);
        }
        if (invert) t = 1.0 - t;
        return minOut + (maxOut - minOut) * t;
    }
};

// Enlace componible Sensor -> Operador -> Propiedad destino.
// Permite representar dinámicas aunque el backend actual no las ejecute aún.
struct DynamicBinding {
    bool enabled = true;
    DynamicSensor sensor = DynamicSensor::Pressure;
    DynamicTarget target = DynamicTarget::Size;
    DynamicCombineOp combine = DynamicCombineOp::Multiply;
    DynamicCurve curve{};
    double strength = 1.0;        // Escala de contribución (0..1+)
    bool unavailableFallback = false;
    double fallbackValue = 1.0;
    std::string sourceTag;        // Trazabilidad opcional hacia el formato origen (ej. "szVr.bVTy=2")
};

// LUT precompilada (256 entradas float = 1 KB inline): 0 asignaciones por muestra del lápiz.
struct CompiledCurveLut {
    static constexpr int kSize = 256;
    float minIn = 0.0f;
    float invSpan = 1.0f;
    float fallback = 1.0f;
    std::array<float, kSize> samples{};

    void compile(const DynamicCurve& c, float fallbackVal = 1.0f) noexcept {
        minIn = static_cast<float>(c.minIn);
        const double span = c.maxIn - c.minIn;
        invSpan = (std::abs(span) > 1e-9) ? static_cast<float>(1.0 / span) : 0.0f;
        fallback = fallbackVal;
        for (int i = 0; i < kSize; ++i) {
            const double t = static_cast<double>(i) / static_cast<double>(kSize - 1);
            const double raw = c.minIn + span * t;
            samples[static_cast<std::size_t>(i)] = static_cast<float>(c.evaluateUncompiled(raw));
        }
    }

    float sample(double raw) const noexcept {
        const float t = std::clamp((static_cast<float>(raw) - minIn) * invSpan, 0.0f, 1.0f);
        const float pos = t * static_cast<float>(kSize - 1);
        const int i0 = static_cast<int>(pos);
        const int i1 = std::min(i0 + 1, kSize - 1);
        const float frac = pos - static_cast<float>(i0);
        return samples[static_cast<std::size_t>(i0)] +
               (samples[static_cast<std::size_t>(i1)] - samples[static_cast<std::size_t>(i0)]) * frac;
    }
};

// =========================================================================
// 4. RELACIÓN CON LA SUPERFICIE DEL DOCUMENTO (sin simulación física aún)
// =========================================================================
enum class SurfaceAnchorMode : std::uint8_t {
    Auto = 0,             // Deriva de grainMode legado (Texturized / Rolling)
    DocumentAnchored = 1, // Textura fija al espacio del documento
    StampAnchored = 2,    // Textura centrada/anclada en cada huella del pincel
    Rolling = 3           // Textura que avanza/rueda con cada huella
};

inline const char* toString(SurfaceAnchorMode m) noexcept {
    switch (m) {
        case SurfaceAnchorMode::Auto: return "Auto";
        case SurfaceAnchorMode::DocumentAnchored: return "DocumentAnchored";
        case SurfaceAnchorMode::StampAnchored: return "StampAnchored";
        case SurfaceAnchorMode::Rolling: return "Rolling";
        default: return "Auto";
    }
}

enum class DocumentSupportMode : std::uint8_t {
    Auto = 0,               // Respeta lógica compatible con presets legados
    IgnoreDocument = 1,     // El soporte del documento NO altera el depósito de este pincel
    FollowDocument = 2,     // Modula según el papel activo del documento
    ModulateByDocument = 3  // Reservado para interacción material<->soporte avanzada
};

inline const char* toString(DocumentSupportMode m) noexcept {
    switch (m) {
        case DocumentSupportMode::Auto: return "Auto";
        case DocumentSupportMode::IgnoreDocument: return "IgnoreDocument";
        case DocumentSupportMode::FollowDocument: return "FollowDocument";
        case DocumentSupportMode::ModulateByDocument: return "ModulateByDocument";
        default: return "Auto";
    }
}

enum class SurfaceInteractionMode : std::uint8_t {
    Auto = 0,               // Resuelve automáticamente según familia/material
    Ignore = 1,             // 1. Ignorar soporte del documento
    EdgesOnly = 2,          // 2. Modificar únicamente bordes / absorción capilar
    DepositionOnly = 3,     // 3. Modificar únicamente deposición interior de material
    EdgesAndDeposition = 4  // 4. Modificar bordes y deposición
};

inline const char* toString(SurfaceInteractionMode m) noexcept {
    switch (m) {
        case SurfaceInteractionMode::Auto: return "Auto";
        case SurfaceInteractionMode::Ignore: return "Ignore";
        case SurfaceInteractionMode::EdgesOnly: return "EdgesOnly";
        case SurfaceInteractionMode::DepositionOnly: return "DepositionOnly";
        case SurfaceInteractionMode::EdgesAndDeposition: return "EdgesAndDeposition";
        default: return "Auto";
    }
}

struct BrushSurfaceConfig {
    SurfaceAnchorMode tipTextureAnchor = SurfaceAnchorMode::StampAnchored;
    SurfaceAnchorMode materialAnchor = SurfaceAnchorMode::Auto;
    DocumentSupportMode documentSupport = DocumentSupportMode::Auto;
    SurfaceInteractionMode interactionMode = SurfaceInteractionMode::Auto;
    double supportInfluence = 1.0; // [0..1.5] influencia configurable sobre el soporte
    std::string materialId; // Identificador lógico para futuros modelos de material
};

// =========================================================================
// 5. CAPACIDADES DECLARADAS POR CADA BACKEND DE EJECUCIÓN
// =========================================================================
struct BackendCapabilities {
    std::string backendId = "NativeRasterV3";
    bool supportsCustomBitmapTip = true;
    bool supportsProceduralTip = true;
    bool supportsDualBrush = true;
    bool supportsRgbaTips = false;
    bool supportsTipSequences = false;
    bool supportsSurfaceIgnorePolicy = true;
    bool supportsStampAnchoredTexture = true;
    bool supportsMaterialPhysics = false;

    std::uint32_t sensorMask = 0; // Bit (1u << DynamicSensor)
    std::uint32_t targetMask = 0; // Bit (1u << DynamicTarget)

    bool supportsSensor(DynamicSensor s) const noexcept {
        return (sensorMask & (1u << static_cast<unsigned>(s))) != 0;
    }
    bool supportsTarget(DynamicTarget t) const noexcept {
        return (targetMask & (1u << static_cast<unsigned>(t))) != 0;
    }
};

} // namespace studio
