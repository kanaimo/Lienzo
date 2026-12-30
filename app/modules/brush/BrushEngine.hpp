#pragma once

#include "../document/UndoHistory.hpp"
#include "../geometry/RulerSystem.hpp"
#include "../surface/MaterialInteraction.hpp"
#include "../surface/SurfaceSystem.hpp"
#include "../tiles/TiledLayerSurface.hpp"
#include "BrushPreset.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace studio {

struct StrokeTelemetry {
    int samplesProcessed = 0;
    int dabsEmitted = 0;
    double totalBrushEvalUs = 0.0;
    double totalRasterUs = 0.0;
    int dirtyTilesTouched = 0;
};

// Motor propio C++20 v2 (inspirado en arquitectura de libmypaint + Krita, 0 código GPL):
// - Acumulador de dabs con dirección suavizada (evita vibración al girar con cerdas/cincel).
// - Puntas procedurales (círculo LUT / elipse caligráfica) + bitmaps (grafito, carboncillo, cerdas, .gbr importado).
// - Dinámica de inclinación (tilt -> tamaño, aspecto y ángulo) y dispersión determinista por semilla.
// - Modulación por SurfaceSystem anclado al documento (05_SURFACE_MATERIALS).
class BrushEngine {
public:
    BrushEngine();

    static std::vector<BrushPreset> defaultPresets();
    static BackendCapabilities nativeRasterCapabilities() noexcept;
    static PresetCompatibilityReport buildCompatibilityReport(const BrushPreset& preset,
                                                              const InputCapabilities& caps);

    void setPreset(const BrushPreset& preset);
    const BrushPreset& preset() const noexcept { return m_preset; }

    void setPaperSurface(const SurfaceSystem* surface,
                         PaperSurfaceType type,
                         double docGrainScale = 1.0,
                         double docGrainStrength = 1.0,
                         double docContrast = 1.0,
                         double docBrightness = 0.0) noexcept;
    void setPaperSurfaceParams(const SurfaceSystem* surface,
                               const SurfaceParams& params) noexcept;
    MaterialKind resolveMaterialKind() const noexcept;
    SurfaceInteractionMode resolveInteractionMode() const noexcept;

    void beginStroke(TiledLayerSurface& surface,
                     const NormalizedInputSample& firstSample,
                     const TiledLayerSurface* backdropSurface = nullptr);
    void continueStroke(TiledLayerSurface& surface,
                        const NormalizedInputSample& sample,
                        const TiledLayerSurface* backdropSurface = nullptr);

    void beginStrokeMulti(TiledLayerSurface& surface,
                          const NormalizedInputSample& firstSample,
                          const std::vector<ConstrainedPoint>& paths,
                          const TiledLayerSurface* backdropSurface = nullptr);
    void continueStrokeMulti(TiledLayerSurface& surface,
                             const NormalizedInputSample& sample,
                             const std::vector<ConstrainedPoint>& paths,
                             const TiledLayerSurface* backdropSurface = nullptr);

    StrokeTelemetry endStroke(TiledLayerSurface& surface,
                              std::uint64_t layerId,
                              UndoStrokeEntry* outUndoEntry = nullptr);

    const StrokeTelemetry& activeTelemetry() const noexcept { return m_telemetry; }

private:
    static constexpr int kTipBitmapDim = 64;
    static constexpr int kRadialLutSize = 1024;

    struct EvalDabParams {
        double diameterPx = 10.0;
        double aspectRatio = 1.0;
        double opacity = 1.0;
        double flow = 1.0;
        double spacingPx = 1.0;
        double angleRad = 0.0;
        double scatterOffsetX = 0.0;
        double scatterOffsetY = 0.0;
        double grainOffsetX = 0.0;
        double grainOffsetY = 0.0;
        float depthJitter01 = 0.0f;
        float textureStrengthScale = 1.0f;
        float textureDepthScale = 1.0f;
        float pressure01 = 0.75f;
        bool flipX = false;
        bool flipY = false;
    };

    struct CompiledBinding {
        DynamicSensor sensor = DynamicSensor::Constant;
        DynamicTarget target = DynamicTarget::Size;
        DynamicCombineOp combine = DynamicCombineOp::Multiply;
        float strength = 1.0f;
        float constantValue = 1.0f;
        float unavailableFallback = 1.0f;
        bool hasUnavailableFallback = false;
        CompiledCurveLut lut{};
    };

    struct CompiledDynamicTable {
        std::vector<CompiledBinding> bindings;
        std::array<std::uint16_t, static_cast<std::size_t>(DynamicTarget::Count)> targetOffset{};
        std::array<std::uint16_t, static_cast<std::size_t>(DynamicTarget::Count)> targetCount{};
        bool hasAnyBinding = false;

        void clear() noexcept {
            bindings.clear();
            targetOffset.fill(0);
            targetCount.fill(0);
            hasAnyBinding = false;
        }
    };

    struct TipMipLevel {
        int width = 0;
        int height = 0;
        std::vector<float> alpha;
    };

    struct TipMipPyramid {
        std::vector<TipMipLevel> levels;
        void clear() noexcept { levels.clear(); }
        bool empty() const noexcept { return levels.empty(); }
    };

    struct StrokePathState {
        double lastX = 0.0;
        double lastY = 0.0;
        double smoothDirX = 1.0;
        double smoothDirY = 0.0;
        double lastDirAngleRad = 0.0;
        double spacingPhase = 0.0;
        double distanceTraveledPx = 0.0;
        double rollingOffsetX = 0.0;
        double rollingOffsetY = 0.0;
        std::int64_t startTimestampUs = 0;
        double elapsedTimeSec = 0.0;
        int dabIndex = 0;
        double dualSpacingPhase = 0.0;
        double dualDistanceSinceLastStampPx = 0.0;
        double lastDualDiamPx = 0.0;
        bool hasDualAnchor = false;
        bool hasMovedSinceDual = false;
        bool hasLastSample = false;
        NormalizedInputSample lastSample{};
        bool hasSmudgeColor = false;
        float smudgeR = 0.0f;
        float smudgeG = 0.0f;
        float smudgeB = 0.0f;
    };

    struct StrokeTileScratch {
        bool active = false;
        int col = 0;
        int row = 0;
        ConstTilePtr beforeSnapshot;
        std::array<float, kTilePixelCount> accumAlpha{};
        std::vector<float> dualMask;      // Asignado perezosamente solo cuando dualBrushEnabled == true
        std::vector<float> strokeOpacity; // Opacidad real por píxel (evita saltos al recomponer con pincel dual)
        std::vector<float> materialLoad;  // Canal opcional perezoso de deposición de material (Plan C)
    };

    static void buildMipPyramid(const float* src, int w, int h, TipMipPyramid& out);
    static float sampleMipPyramid(const TipMipPyramid& pyr,
                                  float u,
                                  float v,
                                  float renderWidthPx,
                                  float renderHeightPx,
                                  bool flipX,
                                  bool flipY) noexcept;

    void bakeTipBitmaps();
    void rebuildCustomTipMips();
    void rebuildRadialLut(float hardness);
    static NormalizedInputSample interpolateSample(const NormalizedInputSample& a,
                                                   const NormalizedInputSample& b,
                                                   double t) noexcept;
    void compileDynamicTable();
    static float applyCombineOp(float baseVal, float mappedVal, DynamicCombineOp op, float strength) noexcept;
    bool needsStrokeOpacityBuffer() const noexcept;
    bool needsMaterialLoadBuffer() const noexcept;
    void advanceSmoothDir(StrokePathState& ps, double ux, double uy, double arcLenPx) const noexcept;
    double estimateSpacingPx(const NormalizedInputSample& sample,
                             double dirAngleRad,
                             double distanceTraveledPx,
                             double elapsedTimeSec,
                             int dabIndex) const noexcept;
    EvalDabParams evaluateSample(const NormalizedInputSample& sample,
                                 double dirAngleRad,
                                 double distanceTraveledPx = 0.0,
                                 double elapsedTimeSec = 0.0,
                                 int dabIndex = 0);
    void ensureTileScratch(TiledLayerSurface& surface, int tc, int tr, int tileIdx, StrokeTileScratch& scratch);
    static void writeCompositedPixel(std::uint8_t* tilePixels,
                                     const std::uint8_t* base,
                                     int idx,
                                     float aSrc,
                                     float srcR,
                                     float srcG,
                                     float srcB,
                                     bool isEraser) noexcept;
    void stampDualDabToMask(TiledLayerSurface& surface,
                            double cx,
                            double cy,
                            double primaryDiameterPx,
                            double dirAngleRad);
    float sampleDualTipLocal(float u,
                             float v,
                             bool flipX = false,
                             bool flipY = false,
                             float renderWidthPx = 0.0f,
                             float renderHeightPx = 0.0f) const noexcept;
    static float combineDualMask(float primaryMask, float dualMask, DualBrushMode mode) noexcept;

    void stampDab(TiledLayerSurface& surface,
                  StrokePathState& pathState,
                  double cx,
                  double cy,
                  const EvalDabParams& params,
                  const TiledLayerSurface* backdropSurface);
    void stampColorDabIndirect(TiledLayerSurface& surface,
                               const StrokePathState& pathState,
                               double cx,
                               double cy,
                               const EvalDabParams& params);
    void stampSmudgeDab(TiledLayerSurface& surface,
                        StrokePathState& pathState,
                        double cx,
                        double cy,
                        const EvalDabParams& params,
                        const TiledLayerSurface* backdropSurface);

    float sampleRadialLut(float rSq) const noexcept;
    float sampleBitmapTip(TipKind kind,
                          float u,
                          float v,
                          bool flipX = false,
                          bool flipY = false,
                          float renderWidthPx = 0.0f,
                          float renderHeightPx = 0.0f) const noexcept;
    float sampleIntrinsicBrushGrain(double texX,
                                    double texY,
                                    float rawMask,
                                    float pressure01,
                                    float depthJitter01 = 0.0f,
                                    float strengthScale = 1.0f,
                                    float depthScale = 1.0f) const noexcept;
    float sampleGrainAtDoc(double docX,
                           double docY,
                           double texX,
                           double texY,
                           float rawMask,
                           float pressure01,
                           float flow01 = 1.0f,
                           float accumDensity = 0.0f,
                           double strokeDirX = 1.0,
                           double strokeDirY = 0.0,
                           int dabIndex = 0,
                           float depthJitter01 = 0.0f,
                           float* outToothCeiling = nullptr,
                           float* outLoadDelta = nullptr,
                           float strengthScale = 1.0f,
                           float depthScale = 1.0f) const noexcept;
    std::uint64_t nextRng() noexcept;
    double nextUnitRand() noexcept;

    BrushPreset m_preset{};
    CompiledDynamicTable m_compiledDynamics{};
    const SurfaceSystem* m_paperSurface = nullptr;
    PaperSurfaceType m_paperType = PaperSurfaceType::None;
    SurfaceParams m_paperParams{};
    double m_docGrainScale = 1.0;
    double m_docGrainStrength = 1.0;
    double m_docContrast = 1.0;
    double m_docBrightness = 0.0;

    float m_lutHardness = -1.0f;
    std::array<float, kRadialLutSize> m_radialLut{};
    std::array<float, kTipBitmapDim * kTipBitmapDim> m_graphiteTip{};
    std::array<float, kTipBitmapDim * kTipBitmapDim> m_bristleTip{};
    std::array<float, kTipBitmapDim * kTipBitmapDim> m_charcoalTip{};
    std::array<float, kTipBitmapDim * kTipBitmapDim> m_chalkTip{};
    TipMipPyramid m_graphiteMips{};
    TipMipPyramid m_bristleMips{};
    TipMipPyramid m_charcoalMips{};
    TipMipPyramid m_chalkMips{};
    TipMipPyramid m_customTipMips{};
    TipMipPyramid m_dualTipMips{};

    bool m_inStroke = false;
    int m_surfaceCols = 0;
    int m_surfaceRows = 0;
    std::uint64_t m_rngState = 0;
    std::vector<StrokePathState> m_paths;

    std::vector<StrokeTileScratch> m_strokeTiles;
    std::vector<int> m_touchedTileIndices;
    StrokeTelemetry m_telemetry{};
};

} // namespace studio
