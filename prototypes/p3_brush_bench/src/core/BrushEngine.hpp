#pragma once

#include "BrushTypes.hpp"
#include "TiledSurface.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace p3 {

// Normalizador de entrada (02_TABLET_INPUT): transforma coordenadas, suaviza velocidad temporal
// sin destruir datos crudos ni inventar ejes ausentes.
class InputNormalizer {
public:
    void reset() noexcept;

    NormalizedInputSample normalize(const RawInputSample& raw,
                                    double docX,
                                    double docY) noexcept;

private:
    bool m_hasPrev = false;
    double m_prevDocX = 0.0;
    double m_prevDocY = 0.0;
    std::int64_t m_prevTimestampUs = 0;
    double m_smoothedSpeed = 0.0;
};

struct StrokeTelemetry {
    int samplesProcessed = 0;
    int dabsEmitted = 0;
    double totalInputNormUs = 0.0;
    double totalBrushEvalUs = 0.0;
    double totalRasterUs = 0.0;
    int dirtyTilesTouched = 0;
    std::size_t dirtyBytesEstimated = 0;
};

// Motor propio C++20 (clean-room): separa Preset -> Interpreter -> NativeRasterBackend -> TiledSurface.
// Toma referencia matemática de Krita (Opacidad vs Flujo, puntas bitmap + grano, smudge)
// y de libmypaint (acumulador exacto sub-píxel de distancia y suavizado de velocidad).
class NativeRasterBrushBackend {
public:
    NativeRasterBrushBackend();

    static std::vector<BrushPreset> defaultPresets();
    static PresetCompatibilityReport buildCompatibilityReport(const BrushPreset& preset,
                                                              const InputCapabilities& caps);

    void setPreset(const BrushPreset& preset);
    const BrushPreset& preset() const noexcept { return m_preset; }

    void beginStroke(TiledSurface& surface, const NormalizedInputSample& firstSample);
    void continueStroke(TiledSurface& surface, const NormalizedInputSample& sample);
    StrokeTelemetry endStroke(TiledSurface& surface);

    const StrokeTelemetry& activeTelemetry() const noexcept { return m_telemetry; }

private:
    static constexpr int kTipBitmapDim = 64;

    struct EvalDabParams {
        double diameterPx = 10.0;
        double opacity = 1.0;
        double flow = 1.0;
        double spacingPx = 1.0;
        double angleRad = 0.0;
        double scatterOffsetX = 0.0;
        double scatterOffsetY = 0.0;
    };

    struct StrokeTileScratch {
        bool active = false;
        std::array<std::uint8_t, kTileSize * kTileSize * 4> baseSnapshot{};
        std::array<float, kTileSize * kTileSize> accumAlpha{};
    };

    void bakeTipBitmaps();
    EvalDabParams evaluateSample(const NormalizedInputSample& sample);
    void stampDab(TiledSurface& surface, double cx, double cy, const EvalDabParams& params);
    void stampColorDabIndirect(TiledSurface& surface, double cx, double cy, const EvalDabParams& params);
    void stampSmudgeDab(TiledSurface& surface, double cx, double cy, const EvalDabParams& params);

    float sampleTipMask(TipKind kind, float u, float v, float hardness) const noexcept;
    static float samplePaperGrain(double docX, double docY, double scale) noexcept;
    std::uint64_t nextRng() noexcept;

    BrushPreset m_preset{};
    std::array<float, kTipBitmapDim * kTipBitmapDim> m_graphiteTip{};
    std::array<float, kTipBitmapDim * kTipBitmapDim> m_bristleTip{};

    bool m_inStroke = false;
    double m_lastX = 0.0;
    double m_lastY = 0.0;
    double m_lastDirAngleRad = 0.0;
    double m_distanceCarryPx = 0.0;
    std::uint64_t m_rngState = 0;

    // Estado de arrastre de color para familia SmudgeMix
    bool m_hasSmudgeColor = false;
    float m_smudgeR = 0.0f;
    float m_smudgeG = 0.0f;
    float m_smudgeB = 0.0f;

    // Buffers indirectos dispersos únicamente para los tiles tocados en el trazo actual
    std::vector<StrokeTileScratch> m_strokeTiles;
    StrokeTelemetry m_telemetry{};
};

} // namespace p3
