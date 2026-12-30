#pragma once

#include "../brush/BrushEngine.hpp"
#include "../core/Types.hpp"
#include "../geometry/RulerSystem.hpp"
#include "../surface/SurfaceSystem.hpp"
#include "../tiles/TiledLayerSurface.hpp"
#include "CanvasStore.hpp"
#include "DocumentModel.hpp"
#include "UndoHistory.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace studio {

struct LayerRuntime {
    LayerNode node{};
    FrameCel primaryCel{};
    std::unique_ptr<TiledLayerSurface> surface;
};

struct ImportedLayerData {
    std::string name;
    bool visible = true;
    bool clippingMask = false;
    double opacity = 1.0;
    BlendMode blendMode = BlendMode::Normal;
    int offsetX = 0;
    int offsetY = 0;
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;
};

// Modelo completo de documento (Fase 4):
// - Jerarquía de capas unificada con hojas de Flipbook (holdFrames + Onion Skin).
// - Sistema de superficies/papel anclado al documento (05_SURFACE_MATERIALS).
// - Reglas geométricas integradas, compositor incremental por tiles y guardado .canvas.
class CanvasDocument {
public:
    CanvasDocument(int widthPx = 2048, int heightPx = 1280, const std::string& name = "Ilustracion 1");

    void newDocument(int widthPx = 2048,
                     int heightPx = 1280,
                     const std::string& name = "Ilustracion 1",
                     ColorRGBA8 paperColor = ColorRGBA8{246, 244, 238, 255},
                     PaperSurfaceType initialSurface = PaperSurfaceType::None,
                     double initialScale = 1.0,
                     double initialStrength = 0.65);
    bool openCanvasFile(const std::string& path);
    bool saveIncremental(const std::string& pathIfUnsaved = "");
    bool saveAsAtomic(const std::string& exportPath);

    bool loadFromImportedLayers(int widthPx,
                                int heightPx,
                                const std::string& name,
                                const std::vector<ImportedLayerData>& importedLayers);

    const DocumentMetadata& metadata() const noexcept { return m_meta; }
    int cols() const noexcept { return m_cols; }
    int rows() const noexcept { return m_rows; }
    int widthPx() const noexcept { return m_cols * kTileSize; }
    int heightPx() const noexcept { return m_rows * kTileSize; }
    int logicalWidthPx() const noexcept { return m_meta.logicalWidthPx; }
    int logicalHeightPx() const noexcept { return m_meta.logicalHeightPx; }
    const std::string& currentFilePath() const noexcept { return m_currentFilePath; }
    bool hasUnsavedChanges() const noexcept { return m_hasUnsavedChanges; }

    // Superficie física global del documento (Doc 05 + Plan C Complemento)
    bool isPhysicalSupportLocked() const noexcept { return m_meta.supportPhysicalLocked; }
    bool hasAnyRasterContent() const noexcept;

    bool setPaperSurface(PaperSurfaceType type, double scale = 1.0, double strength = 0.65);
    bool setPaperCalibration(double scale, double strength, double contrast, double brightness);
    bool setPaperParams(const SurfaceParams& params);
    SurfaceParams paperParams() const noexcept;
    bool setCustomPaperTexture(int width,
                               int height,
                               const std::vector<float>& grayscale01,
                               const std::string& name = "CustomSurface",
                               bool makeSeamless = false,
                               bool approximatedFromRgb = false);
    bool importCustomPaperImageRgba(int width,
                                    int height,
                                    const std::uint8_t* rgba,
                                    const std::string& name = "CustomSurface",
                                    bool makeSeamless = true,
                                    bool* outApproximatedFromRgb = nullptr);
    bool clearCustomPaperTexture();
    void setWorkingColorSpace(WorkingColorSpace cs);
    WorkingColorSpace workingColorSpace() const noexcept { return workingColorSpaceFromString(m_meta.workingColorSpace); }
    PaperSurfaceType paperSurfaceType() const noexcept { return paperSurfaceFromString(m_meta.paperSurface); }
    double paperGrainScale() const noexcept { return m_meta.paperGrainScale; }
    double paperGrainStrength() const noexcept { return m_meta.paperGrainStrength; }
    double paperContrast() const noexcept { return m_meta.paperContrast; }
    double paperBrightness() const noexcept { return m_meta.paperBrightness; }
    bool isCustomSurfaceApproximatedFromRgb() const noexcept { return m_meta.customSurfaceApproximatedFromRgb; }
    const SurfaceSystem& surfaceSystem() const noexcept { return m_surfaceSystem; }

    // Apariencia visual del papel (separada e independiente de la física del soporte)
    VisualPaperParams visualPaperParams() const noexcept;
    void setVisualPaperParams(const VisualPaperParams& params);
    void setVisualPaperEnabled(bool enabled);
    void setVisualPaperSurface(const std::string& surfaceKey);
    void setVisualPaperCalibration(double scale, double strength, double contrast, double brightness);
    bool paperVisualEnabled() const noexcept { return m_meta.paperVisualEnabled; }
    const std::string& paperVisualSurfaceKey() const noexcept { return m_meta.paperVisualSurface; }
    double paperVisualScale() const noexcept { return m_meta.paperVisualScale; }
    double paperVisualStrength() const noexcept { return m_meta.paperVisualStrength; }
    double paperVisualContrast() const noexcept { return m_meta.paperVisualContrast; }
    double paperVisualBrightness() const noexcept { return m_meta.paperVisualBrightness; }

    bool isPaperVisible() const noexcept;
    bool setPaperVisible(bool visible);

    // Reglas y geometría (Documento 06)
    void setRulerSpec(const RulerSpec& spec) noexcept { m_ruler.setSpec(spec); }
    const RulerSpec& rulerSpec() const noexcept { return m_ruler.spec(); }
    const RulerSystem& rulerSystem() const noexcept { return m_ruler; }

    // Flipbook unificado sobre capas ("hojas de un bloc")
    bool flipbookMode() const noexcept { return m_flipbookMode; }
    void setFlipbookMode(bool enabled);
    bool onionSkin() const noexcept { return m_onionSkin; }
    void setOnionSkin(bool enabled);
    std::vector<std::uint64_t> flipbookSheetIds() const;
    std::uint64_t stepFlipbookLayer(int dir);

    // Gestión jerárquica de capas
    const std::vector<LayerRuntime>& layers() const noexcept { return m_layers; }
    std::uint64_t activeLayerId() const noexcept { return m_activeLayerId; }
    LayerRuntime* activeLayer() noexcept;
    const LayerRuntime* activeLayer() const noexcept;
    LayerRuntime* findLayer(std::uint64_t layerId) noexcept;
    const LayerRuntime* findLayer(std::uint64_t layerId) const noexcept;
    int layerDepth(std::uint64_t layerId) const noexcept;
    bool isLayerEffectivelyVisible(std::uint64_t layerId) const noexcept;
    double effectiveLayerOpacity(std::uint64_t layerId) const noexcept;
    static bool isBackgroundPaperLayer(const LayerRuntime& l) noexcept;

    bool selectLayer(std::uint64_t layerId);
    std::uint64_t addLayer(const std::string& name = "");
    std::uint64_t addGroup(const std::string& name = "");
    std::uint64_t addRasterLayerFromRGBA(const std::string& name, const std::uint8_t* rgba, int srcW, int srcH);
    std::uint64_t duplicateActiveLayer();
    bool removeLayer(std::uint64_t layerId);
    bool moveLayer(std::uint64_t layerId, int delta);
    bool setLayerVisible(std::uint64_t layerId, bool visible);
    bool setLayerLocked(std::uint64_t layerId, bool locked);
    bool setLayerClipping(std::uint64_t layerId, bool clipping);
    bool setLayerExpanded(std::uint64_t layerId, bool expanded);
    bool setLayerOpacity(std::uint64_t layerId, double opacity);
    bool setLayerBlendMode(std::uint64_t layerId, BlendMode mode);
    bool setLayerHoldFrames(std::uint64_t layerId, int holdFrames);
    bool renameLayer(std::uint64_t layerId, const std::string& name);

    // Dibujo, composición incremental y Undo/Redo
    bool beginStroke(BrushEngine& engine, const NormalizedInputSample& firstSample);
    bool continueStroke(BrushEngine& engine, const NormalizedInputSample& sample);
    StrokeTelemetry endStroke(BrushEngine& engine);
    bool clearActiveLayer();

    bool canUndo() const noexcept { return m_undo.canUndo(); }
    bool canRedo() const noexcept { return m_undo.canRedo(); }
    bool undo();
    bool redo();

    // Recompone únicamente los tiles sucios hacia m_composite y devuelve la lista para subir a GPU
    void syncComposite(std::vector<TileDirtyUpload>& outGpuUploads, bool clearGpuFlags = true);
    void markAllCompositeDirty();
    const TiledLayerSurface& compositeSurface() const noexcept { return m_composite; }

    // Lectura de imagen completa / por capa para intercambio PNG, JPEG, ORA y miniaturas
    std::vector<std::uint8_t> renderFlattenedRGBA();
    std::vector<std::uint8_t> extractLayerRGBA(std::uint64_t layerId, int outW, int outH) const;
    ColorRGBA8 sampleCompositePixel(int docX, int docY) const noexcept;

    const StoreStats& storeStats() const noexcept { return m_store.stats(); }
    std::size_t allocatedSurfaceBytes() const;

private:
    void markLayerTilesForRecomposite(const TiledLayerSurface& layerSurface);
    void recompositeTile(int col, int row, const DirtyRect& rect);
    void blendLayerIntoTile(std::uint8_t* dst,
                            const LayerRuntime& layer,
                            std::size_t layerIdx,
                            int col,
                            int row,
                            int rx0,
                            int ry0,
                            int rx1,
                            int ry1,
                            float opacityOverride,
                            bool tintGhost,
                            float ghostR,
                            float ghostG,
                            float ghostB);
    void normalizeSortOrder();
    bool flushDirtyTilesToStore();
    int findClippingBaseIndex(std::size_t layerIdx) const noexcept;

    DocumentMetadata m_meta{};
    int m_cols = 8;
    int m_rows = 5;
    std::uint64_t m_nextLayerId = 1;
    std::uint64_t m_nextCelId = 1;
    std::uint64_t m_activeLayerId = 0;

    std::vector<LayerRuntime> m_layers;
    TiledLayerSurface m_composite;
    std::vector<DirtyRect> m_compositeDirtyRects;
    std::vector<bool> m_compositeDirtyFlags;

    SurfaceSystem m_surfaceSystem;
    bool m_flipbookMode = false;
    bool m_onionSkin = true;

    RulerSystem m_ruler;
    std::vector<ConstrainedPoint> m_rulerPathsScratch;

    UndoHistory m_undo{64};
    CanvasStore m_store{32ULL * 1024ULL * 1024ULL};
    std::string m_currentFilePath;
    bool m_metadataDirty = true;
    bool m_customSurfaceDirty = false;
    bool m_hasUnsavedChanges = false;
    bool m_strokeInProgress = false;
    std::uint64_t m_strokeLayerId = 0;
};

} // namespace studio
