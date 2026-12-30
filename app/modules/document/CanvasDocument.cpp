#include "CanvasDocument.hpp"
#include "../core/ColorSpace.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>

namespace studio {

namespace {
inline float clamp01(float v) noexcept {
    return std::max(0.0f, std::min(1.0f, v));
}
} // namespace

CanvasDocument::CanvasDocument(int widthPx, int heightPx, const std::string& name)
    : m_composite(std::max(1, (widthPx + kTileSize - 1) / kTileSize),
                  std::max(1, (heightPx + kTileSize - 1) / kTileSize),
                  ColorRGBA8{246, 244, 238, 255}) {
    newDocument(widthPx, heightPx, name);
}

void CanvasDocument::newDocument(int widthPx,
                                 int heightPx,
                                 const std::string& name,
                                 ColorRGBA8 paperColor,
                                 PaperSurfaceType initialSurface,
                                 double initialScale,
                                 double initialStrength) {
    m_store.close();
    m_currentFilePath.clear();
    m_undo.clear();
    m_strokeInProgress = false;

    const int safeW = std::max(64, widthPx);
    const int safeH = std::max(64, heightPx);
    m_cols = std::max(1, (safeW + kTileSize - 1) / kTileSize);
    m_rows = std::max(1, (safeH + kTileSize - 1) / kTileSize);

    m_meta = DocumentMetadata{};
    m_meta.name = name;
    m_meta.logicalWidthPx = safeW;
    m_meta.logicalHeightPx = safeH;
    m_meta.tileSize = kTileSize;
    m_meta.supportPhysicalLocked = false;
    if (initialSurface != PaperSurfaceType::None && initialSurface != PaperSurfaceType::CustomTexture) {
        const SurfacePhysicalProps phys = defaultPhysicalProps(initialSurface);
        m_meta.paperSurface = toString(initialSurface);
        m_meta.paperGrainScale = std::clamp(initialScale, 0.1, 8.0);
        m_meta.paperGrainStrength = std::clamp(initialStrength, 0.0, 1.0);
        m_meta.paperPorosity = phys.porosity;
        m_meta.paperAbsorption = phys.absorption;
        m_meta.paperRoughness = phys.roughness;
    }
    m_surfaceSystem.clearCustomTexture();
    m_customSurfaceDirty = false;

    m_composite = TiledLayerSurface(m_cols, m_rows, paperColor);
    const std::size_t totalTiles = static_cast<std::size_t>(m_cols) * static_cast<std::size_t>(m_rows);
    m_compositeDirtyRects.assign(totalTiles, DirtyRect{0, 0, kTileSize, kTileSize});
    m_compositeDirtyFlags.assign(totalTiles, true);

    m_layers.clear();
    m_nextLayerId = 1;
    m_nextCelId = 1;

    // Capa base de papel
    {
        LayerRuntime bg{};
        bg.node.id = m_nextLayerId++;
        bg.node.sortOrder = 0;
        bg.node.name = "Papel";
        bg.node.kind = LayerKind::RasterStatic;
        bg.node.visible = true;
        bg.node.locked = false;
        bg.node.opacity = 1.0;
        bg.node.blendMode = BlendMode::Normal;
        bg.primaryCel = FrameCel{m_nextCelId++, bg.node.id, 1, 1, "Base"};
        bg.surface = std::make_unique<TiledLayerSurface>(m_cols, m_rows, paperColor);
        bg.surface->markAllDirty(true);
        m_layers.push_back(std::move(bg));
    }

    // Capa de dibujo activa transparente
    {
        LayerRuntime drawLayer{};
        drawLayer.node.id = m_nextLayerId++;
        drawLayer.node.sortOrder = 1;
        drawLayer.node.name = "Capa 1";
        drawLayer.node.kind = LayerKind::RasterStatic;
        drawLayer.node.visible = true;
        drawLayer.node.locked = false;
        drawLayer.node.opacity = 1.0;
        drawLayer.node.blendMode = BlendMode::Normal;
        drawLayer.primaryCel = FrameCel{m_nextCelId++, drawLayer.node.id, 1, 1, "Cel 1"};
        drawLayer.surface = std::make_unique<TiledLayerSurface>(m_cols, m_rows, ColorRGBA8{0, 0, 0, 0});
        m_activeLayerId = drawLayer.node.id;
        m_layers.push_back(std::move(drawLayer));
    }

    m_metadataDirty = true;
    m_hasUnsavedChanges = false;
    markAllCompositeDirty();
}

bool CanvasDocument::openCanvasFile(const std::string& path) {
    CanvasStore probeStore(32ULL * 1024ULL * 1024ULL);
    if (!probeStore.openOrCreate(path, true)) {
        return false;
    }

    DocumentMetadata meta{};
    if (!probeStore.readMetadata(meta)) {
        return false;
    }

    std::vector<LayerNode> loadedLayers;
    std::vector<FrameCel> loadedCels;
    if (!probeStore.loadLayerTreeAndCels(loadedLayers, loadedCels) || loadedLayers.empty()) {
        return false;
    }
    probeStore.close();

    if (!m_store.openOrCreate(path, true)) {
        return false;
    }

    m_currentFilePath = path;
    m_undo.clear();
    m_strokeInProgress = false;
    m_meta = meta;
    m_cols = std::max(1, (meta.logicalWidthPx + kTileSize - 1) / kTileSize);
    m_rows = std::max(1, (meta.logicalHeightPx + kTileSize - 1) / kTileSize);

    m_surfaceSystem.clearCustomTexture();
    {
        int cw = 0, ch = 0;
        std::string cname;
        std::vector<float> cpix;
        if (m_store.loadCustomSurface(cw, ch, cname, cpix)) {
            m_surfaceSystem.setCustomTexture(
                cw, ch, cpix, cname, false, m_meta.customSurfaceApproximatedFromRgb);
            m_meta.customSurfaceWidth = cw;
            m_meta.customSurfaceHeight = ch;
            m_meta.customSurfaceName = cname;
        }
    }
    m_customSurfaceDirty = false;

    m_composite = TiledLayerSurface(m_cols, m_rows, ColorRGBA8{246, 244, 238, 255});
    const std::size_t totalTiles = static_cast<std::size_t>(m_cols) * static_cast<std::size_t>(m_rows);
    m_compositeDirtyRects.assign(totalTiles, DirtyRect{0, 0, kTileSize, kTileSize});
    m_compositeDirtyFlags.assign(totalTiles, true);

    m_layers.clear();
    m_nextLayerId = 1;
    m_nextCelId = 1;

    for (std::size_t i = 0; i < loadedLayers.size(); ++i) {
        const auto& ln = loadedLayers[i];
        LayerRuntime rt{};
        rt.node = ln;
        m_nextLayerId = std::max(m_nextLayerId, ln.id + 1);

        bool foundCel = false;
        for (const auto& c : loadedCels) {
            if (c.layerId == ln.id) {
                rt.primaryCel = c;
                m_nextCelId = std::max(m_nextCelId, c.celId + 1);
                foundCel = true;
                break;
            }
        }
        if (!foundCel) {
            rt.primaryCel = FrameCel{m_nextCelId++, ln.id, 1, 1, "Cel"};
        }

        if (rt.node.kind == LayerKind::Group) {
            rt.surface.reset();
        } else {
            const ColorRGBA8 defaultFill = (i == 0 && ln.name == "Papel")
                ? ColorRGBA8{246, 244, 238, 255}
                : ColorRGBA8{0, 0, 0, 0};
            rt.surface = std::make_unique<TiledLayerSurface>(m_cols, m_rows, defaultFill);

            if (rt.node.kind == LayerKind::RasterStatic || rt.node.kind == LayerKind::RasterAnimated) {
                m_store.loadCelIntoSurface(rt.primaryCel.celId, *rt.surface);
            }
        }
        m_layers.push_back(std::move(rt));
    }

    normalizeSortOrder();
    if (!m_meta.supportPhysicalLocked && hasAnyRasterContent()) {
        m_meta.supportPhysicalLocked = true;
    }
    m_activeLayerId = m_layers.back().node.id;
    for (int i = static_cast<int>(m_layers.size()) - 1; i >= 0; --i) {
        if (m_layers[static_cast<std::size_t>(i)].node.kind != LayerKind::Group) {
            m_activeLayerId = m_layers[static_cast<std::size_t>(i)].node.id;
            break;
        }
    }
    m_metadataDirty = false;
    m_hasUnsavedChanges = false;
    markAllCompositeDirty();
    return true;
}

bool CanvasDocument::loadFromImportedLayers(int widthPx,
                                            int heightPx,
                                            const std::string& name,
                                            const std::vector<ImportedLayerData>& importedLayers) {
    if (widthPx <= 0 || heightPx <= 0 || importedLayers.empty()) {
        return false;
    }

    m_store.close();
    m_currentFilePath.clear();
    m_undo.clear();
    m_strokeInProgress = false;

    m_cols = std::max(1, (widthPx + kTileSize - 1) / kTileSize);
    m_rows = std::max(1, (heightPx + kTileSize - 1) / kTileSize);

    m_meta = DocumentMetadata{};
    m_meta.name = name.empty() ? "Importado" : name;
    m_meta.logicalWidthPx = widthPx;
    m_meta.logicalHeightPx = heightPx;
    m_meta.tileSize = kTileSize;

    m_composite = TiledLayerSurface(m_cols, m_rows, ColorRGBA8{246, 244, 238, 255});
    const std::size_t totalTiles = static_cast<std::size_t>(m_cols) * static_cast<std::size_t>(m_rows);
    m_compositeDirtyRects.assign(totalTiles, DirtyRect{0, 0, kTileSize, kTileSize});
    m_compositeDirtyFlags.assign(totalTiles, true);

    m_layers.clear();
    m_nextLayerId = 1;
    m_nextCelId = 1;

    for (const auto& imp : importedLayers) {
        LayerRuntime rt{};
        rt.node.id = m_nextLayerId++;
        rt.node.name = imp.name.empty() ? ("Capa " + std::to_string(m_layers.size() + 1)) : imp.name;
        rt.node.kind = LayerKind::RasterStatic;
        rt.node.visible = imp.visible;
        rt.node.clippingMask = imp.clippingMask;
        rt.node.opacity = std::clamp(imp.opacity, 0.0, 1.0);
        rt.node.blendMode = imp.blendMode;
        rt.primaryCel = FrameCel{m_nextCelId++, rt.node.id, 1, 1, "Import"};
        rt.surface = std::make_unique<TiledLayerSurface>(m_cols, m_rows, ColorRGBA8{0, 0, 0, 0});

        if (imp.width > 0 && imp.height > 0 &&
            imp.rgba.size() >= static_cast<std::size_t>(imp.width) * static_cast<std::size_t>(imp.height) * 4ULL) {
            const int maxDocW = m_cols * kTileSize;
            const int maxDocH = m_rows * kTileSize;
            for (int sy = 0; sy < imp.height; ++sy) {
                const int dy = imp.offsetY + sy;
                if (dy < 0 || dy >= maxDocH) continue;
                const int tr = dy / kTileSize;
                const int ly = dy % kTileSize;
                for (int sx = 0; sx < imp.width; ++sx) {
                    const int dx = imp.offsetX + sx;
                    if (dx < 0 || dx >= maxDocW) continue;
                    const std::size_t sOff = (static_cast<std::size_t>(sy) * static_cast<std::size_t>(imp.width) + static_cast<std::size_t>(sx)) * 4ULL;
                    if (imp.rgba[sOff + 3] == 0) continue;
                    const int tc = dx / kTileSize;
                    const int lx = dx % kTileSize;
                    std::uint8_t* tilePx = rt.surface->mutableTilePixels(tc, tr);
                    if (!tilePx) continue;
                    const std::size_t dOff = (static_cast<std::size_t>(ly) * kTileSize + static_cast<std::size_t>(lx)) * 4ULL;
                    std::memcpy(tilePx + dOff, &imp.rgba[sOff], 4);
                }
            }
        }
        m_layers.push_back(std::move(rt));
    }

    normalizeSortOrder();
    m_meta.supportPhysicalLocked = hasAnyRasterContent();
    m_activeLayerId = m_layers.back().node.id;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
    return true;
}

bool CanvasDocument::flushDirtyTilesToStore() {
    if (!m_store.isOpen()) {
        return false;
    }

    if (m_metadataDirty) {
        if (!m_store.writeMetadata(m_meta)) {
            return false;
        }
        std::vector<LayerNode> nodes;
        std::vector<FrameCel> cels;
        nodes.reserve(m_layers.size());
        cels.reserve(m_layers.size());
        for (const auto& l : m_layers) {
            nodes.push_back(l.node);
            cels.push_back(l.primaryCel);
        }
        if (!m_store.saveLayerTreeAndCels(nodes, cels)) {
            return false;
        }
        m_metadataDirty = false;
    }

    if (m_customSurfaceDirty) {
        if (m_surfaceSystem.hasCustomTexture()) {
            if (!m_store.saveCustomSurface(m_surfaceSystem.customTextureWidth(),
                                           m_surfaceSystem.customTextureHeight(),
                                           m_surfaceSystem.customTextureName(),
                                           m_surfaceSystem.customTexturePixels())) {
                return false;
            }
        } else {
            m_store.clearCustomSurface();
        }
        m_customSurfaceDirty = false;
    }

    std::vector<TilePayload> batch;
    for (auto& l : m_layers) {
        if (!l.surface) continue;
        const auto dirtyCoords = l.surface->consumePersistedDirtyTiles();
        for (const auto& coord : dirtyCoords) {
            const std::uint8_t* ptr = l.surface->tilePixels(coord.col, coord.row);
            if (!ptr) continue;
            TilePayload payload{};
            payload.key = TileKey{l.primaryCel.celId, coord.col, coord.row, 0};
            payload.tileSize = kTileSize;
            payload.rgba.assign(ptr, ptr + kTileByteSize);
            batch.push_back(std::move(payload));
        }
    }

    if (!batch.empty()) {
        if (!m_store.beginTransaction()) return false;
        if (!m_store.putTilesBatch(batch, true)) {
            m_store.rollbackTransaction();
            return false;
        }
        if (!m_store.commitTransaction()) {
            m_store.rollbackTransaction();
            return false;
        }
    }

    m_hasUnsavedChanges = false;
    return true;
}

bool CanvasDocument::saveIncremental(const std::string& pathIfUnsaved) {
    if (!m_store.isOpen()) {
        const std::string targetPath = !pathIfUnsaved.empty() ? pathIfUnsaved : m_currentFilePath;
        if (targetPath.empty()) {
            return false;
        }
        if (!m_store.openOrCreate(targetPath, true)) {
            return false;
        }
        m_currentFilePath = targetPath;
        m_metadataDirty = true;
        for (auto& l : m_layers) {
            if (!l.surface) continue;
            const auto nonDefaults = l.surface->nonDefaultTileCoords();
            for (const auto& coord : nonDefaults) {
                l.surface->markTileDirty(coord.col, coord.row, DirtyRect{0, 0, kTileSize, kTileSize}, true);
            }
            if (l.node.sortOrder == 0) {
                l.surface->markAllDirty(true);
            }
        }
    }
    return flushDirtyTilesToStore();
}

bool CanvasDocument::saveAsAtomic(const std::string& exportPath) {
    if (exportPath.empty()) return false;

    if (!m_store.isOpen()) {
        if (!saveIncremental(exportPath)) {
            return false;
        }
        return true;
    }

    if (!flushDirtyTilesToStore()) {
        return false;
    }

    std::error_code ec;
    if (std::filesystem::weakly_canonical(exportPath, ec) ==
        std::filesystem::weakly_canonical(m_currentFilePath, ec)) {
        const std::string tmpPath = exportPath + ".tmp_vacuum";
        if (!m_store.exportAtomicVacuumInto(tmpPath)) {
            return false;
        }
        m_store.close();
        std::filesystem::remove(exportPath, ec);
        std::filesystem::rename(tmpPath, exportPath, ec);
        if (ec) {
            return false;
        }
        return m_store.openOrCreate(exportPath, true);
    }

    return m_store.exportAtomicVacuumInto(exportPath);
}

LayerRuntime* CanvasDocument::activeLayer() noexcept {
    return findLayer(m_activeLayerId);
}

const LayerRuntime* CanvasDocument::activeLayer() const noexcept {
    return findLayer(m_activeLayerId);
}

LayerRuntime* CanvasDocument::findLayer(std::uint64_t layerId) noexcept {
    for (auto& l : m_layers) {
        if (l.node.id == layerId) return &l;
    }
    return nullptr;
}

const LayerRuntime* CanvasDocument::findLayer(std::uint64_t layerId) const noexcept {
    for (const auto& l : m_layers) {
        if (l.node.id == layerId) return &l;
    }
    return nullptr;
}

void CanvasDocument::normalizeSortOrder() {
    for (std::size_t i = 0; i < m_layers.size(); ++i) {
        m_layers[i].node.sortOrder = static_cast<int>(i);
    }
}

int CanvasDocument::layerDepth(std::uint64_t layerId) const noexcept {
    int depth = 0;
    std::uint64_t cur = layerId;
    for (int guard = 0; guard < 16; ++guard) {
        const auto* l = findLayer(cur);
        if (!l || l->node.parentId == 0) break;
        ++depth;
        cur = l->node.parentId;
    }
    return depth;
}

bool CanvasDocument::isLayerEffectivelyVisible(std::uint64_t layerId) const noexcept {
    std::uint64_t cur = layerId;
    for (int guard = 0; guard < 16; ++guard) {
        const auto* l = findLayer(cur);
        if (!l) return false;
        if (!l->node.visible) return false;
        if (l->node.parentId == 0) break;
        cur = l->node.parentId;
    }
    return true;
}

double CanvasDocument::effectiveLayerOpacity(std::uint64_t layerId) const noexcept {
    double op = 1.0;
    std::uint64_t cur = layerId;
    for (int guard = 0; guard < 16; ++guard) {
        const auto* l = findLayer(cur);
        if (!l) return 0.0;
        op *= std::clamp(l->node.opacity, 0.0, 1.0);
        if (l->node.parentId == 0) break;
        cur = l->node.parentId;
    }
    return op;
}

bool CanvasDocument::isBackgroundPaperLayer(const LayerRuntime& l) noexcept {
    return l.node.sortOrder == 0 && l.node.name == "Papel";
}

bool CanvasDocument::isPaperVisible() const noexcept {
    for (const auto& l : m_layers) {
        if (isBackgroundPaperLayer(l)) {
            return l.node.visible;
        }
    }
    return false;
}

bool CanvasDocument::setPaperVisible(bool visible) {
    for (auto& l : m_layers) {
        if (isBackgroundPaperLayer(l)) {
            return setLayerVisible(l.node.id, visible);
        }
    }
    return false;
}

bool CanvasDocument::hasAnyRasterContent() const noexcept {
    for (const auto& l : m_layers) {
        if (l.node.kind == LayerKind::Group || !l.surface) continue;
        if (isBackgroundPaperLayer(l)) continue;
        if (!l.surface->nonDefaultTileCoords().empty()) {
            return true;
        }
    }
    return false;
}

bool CanvasDocument::setPaperSurface(PaperSurfaceType type, double scale, double strength) {
    if (isPhysicalSupportLocked()) {
        return false;
    }
    const std::string nextType = toString(type);
    const double nextScale = std::clamp(scale, 0.1, 8.0);
    const double nextStrength = std::clamp(strength, 0.0, 1.0);
    const SurfacePhysicalProps phys = defaultPhysicalProps(type);
    if (m_meta.paperSurface == nextType &&
        std::abs(m_meta.paperGrainScale - nextScale) < 1e-4 &&
        std::abs(m_meta.paperGrainStrength - nextStrength) < 1e-4 &&
        std::abs(m_meta.paperPorosity - phys.porosity) < 1e-4 &&
        std::abs(m_meta.paperAbsorption - phys.absorption) < 1e-4 &&
        std::abs(m_meta.paperRoughness - phys.roughness) < 1e-4) {
        return true;
    }
    m_meta.paperSurface = nextType;
    m_meta.paperGrainScale = nextScale;
    m_meta.paperGrainStrength = nextStrength;
    m_meta.paperPorosity = phys.porosity;
    m_meta.paperAbsorption = phys.absorption;
    m_meta.paperRoughness = phys.roughness;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
    return true;
}

bool CanvasDocument::setPaperCalibration(double scale, double strength, double contrast, double brightness) {
    if (isPhysicalSupportLocked()) {
        return false;
    }
    const double nextScale = std::clamp(scale, 0.1, 8.0);
    const double nextStrength = std::clamp(strength, 0.0, 1.0);
    const double nextContrast = std::clamp(contrast, 0.25, 2.5);
    const double nextBrightness = std::clamp(brightness, -0.5, 0.5);
    if (std::abs(m_meta.paperGrainScale - nextScale) < 1e-4 &&
        std::abs(m_meta.paperGrainStrength - nextStrength) < 1e-4 &&
        std::abs(m_meta.paperContrast - nextContrast) < 1e-4 &&
        std::abs(m_meta.paperBrightness - nextBrightness) < 1e-4) {
        return true;
    }
    m_meta.paperGrainScale = nextScale;
    m_meta.paperGrainStrength = nextStrength;
    m_meta.paperContrast = nextContrast;
    m_meta.paperBrightness = nextBrightness;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
    return true;
}

bool CanvasDocument::setPaperParams(const SurfaceParams& params) {
    if (isPhysicalSupportLocked()) {
        return false;
    }
    m_meta.paperSurface = toString(params.type);
    m_meta.paperGrainScale = std::clamp(params.scale, 0.1, 8.0);
    m_meta.paperGrainStrength = std::clamp(params.strength, 0.0, 1.0);
    m_meta.paperContrast = std::clamp(params.contrast, 0.25, 2.5);
    m_meta.paperBrightness = std::clamp(params.brightness, -0.5, 0.5);
    m_meta.paperRotationDeg = params.rotationDeg;
    m_meta.paperOffsetX = params.offsetX;
    m_meta.paperOffsetY = params.offsetY;
    m_meta.paperInvert = params.invert;
    m_meta.paperPorosity = std::clamp(params.porosity, 0.0, 1.0);
    m_meta.paperAbsorption = std::clamp(params.absorption, 0.0, 1.0);
    m_meta.paperRoughness = std::clamp(params.roughness, 0.0, 1.0);
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
    return true;
}

SurfaceParams CanvasDocument::paperParams() const noexcept {
    SurfaceParams p{};
    p.type = paperSurfaceFromString(m_meta.paperSurface);
    p.scale = m_meta.paperGrainScale;
    p.rotationDeg = m_meta.paperRotationDeg;
    p.offsetX = m_meta.paperOffsetX;
    p.offsetY = m_meta.paperOffsetY;
    p.strength = m_meta.paperGrainStrength;
    p.contrast = m_meta.paperContrast;
    p.brightness = m_meta.paperBrightness;
    p.invert = m_meta.paperInvert;
    p.porosity = m_meta.paperPorosity;
    p.absorption = m_meta.paperAbsorption;
    p.roughness = m_meta.paperRoughness;
    return p;
}

bool CanvasDocument::setCustomPaperTexture(int width,
                                           int height,
                                           const std::vector<float>& grayscale01,
                                           const std::string& name,
                                           bool makeSeamless,
                                           bool approximatedFromRgb) {
    if (isPhysicalSupportLocked()) {
        return false;
    }
    if (!m_surfaceSystem.setCustomTexture(width, height, grayscale01, name, makeSeamless, approximatedFromRgb)) {
        return false;
    }
    m_meta.paperSurface = toString(PaperSurfaceType::CustomTexture);
    m_meta.customSurfaceWidth = m_surfaceSystem.customTextureWidth();
    m_meta.customSurfaceHeight = m_surfaceSystem.customTextureHeight();
    m_meta.customSurfaceName = m_surfaceSystem.customTextureName();
    m_meta.customSurfaceApproximatedFromRgb = m_surfaceSystem.isCustomTextureApproximatedFromRgb();
    m_customSurfaceDirty = true;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
    return true;
}

bool CanvasDocument::importCustomPaperImageRgba(int width,
                                                int height,
                                                const std::uint8_t* rgba,
                                                const std::string& name,
                                                bool makeSeamless,
                                                bool* outApproximatedFromRgb) {
    if (outApproximatedFromRgb) *outApproximatedFromRgb = false;
    if (isPhysicalSupportLocked()) {
        return false;
    }
    bool approx = false;
    if (!m_surfaceSystem.importCustomTextureFromRgba8(width, height, rgba, name, makeSeamless, &approx)) {
        return false;
    }
    if (outApproximatedFromRgb) *outApproximatedFromRgb = approx;
    m_meta.paperSurface = toString(PaperSurfaceType::CustomTexture);
    m_meta.customSurfaceWidth = m_surfaceSystem.customTextureWidth();
    m_meta.customSurfaceHeight = m_surfaceSystem.customTextureHeight();
    m_meta.customSurfaceName = m_surfaceSystem.customTextureName();
    m_meta.customSurfaceApproximatedFromRgb = m_surfaceSystem.isCustomTextureApproximatedFromRgb();
    m_customSurfaceDirty = true;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
    return true;
}

bool CanvasDocument::clearCustomPaperTexture() {
    if (isPhysicalSupportLocked()) {
        return false;
    }
    m_surfaceSystem.clearCustomTexture();
    m_meta.customSurfaceWidth = 0;
    m_meta.customSurfaceHeight = 0;
    m_meta.customSurfaceName.clear();
    m_meta.customSurfaceApproximatedFromRgb = false;
    if (paperSurfaceType() == PaperSurfaceType::CustomTexture) {
        m_meta.paperSurface = toString(PaperSurfaceType::None);
    }
    m_customSurfaceDirty = true;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
    return true;
}

VisualPaperParams CanvasDocument::visualPaperParams() const noexcept {
    VisualPaperParams v{};
    v.enabled = m_meta.paperVisualEnabled;
    v.usePhysicalPattern = (m_meta.paperVisualSurface.empty() || m_meta.paperVisualSurface == "SameAsPhysical");
    v.type = v.usePhysicalPattern
        ? paperSurfaceFromString(m_meta.paperSurface)
        : paperSurfaceFromString(m_meta.paperVisualSurface);
    v.scale = m_meta.paperVisualScale;
    v.rotationDeg = m_meta.paperVisualRotationDeg;
    v.offsetX = m_meta.paperVisualOffsetX;
    v.offsetY = m_meta.paperVisualOffsetY;
    v.strength = m_meta.paperVisualStrength;
    v.contrast = m_meta.paperVisualContrast;
    v.brightness = m_meta.paperVisualBrightness;
    v.invert = m_meta.paperVisualInvert;
    return v;
}

void CanvasDocument::setVisualPaperParams(const VisualPaperParams& params) {
    m_meta.paperVisualEnabled = params.enabled;
    m_meta.paperVisualSurface = params.usePhysicalPattern
        ? std::string("SameAsPhysical")
        : std::string(toString(params.type));
    m_meta.paperVisualScale = std::clamp(params.scale, 0.1, 8.0);
    m_meta.paperVisualStrength = std::clamp(params.strength, 0.0, 0.65);
    m_meta.paperVisualContrast = std::clamp(params.contrast, 0.25, 2.5);
    m_meta.paperVisualBrightness = std::clamp(params.brightness, -0.5, 0.5);
    m_meta.paperVisualRotationDeg = params.rotationDeg;
    m_meta.paperVisualOffsetX = params.offsetX;
    m_meta.paperVisualOffsetY = params.offsetY;
    m_meta.paperVisualInvert = params.invert;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
}

void CanvasDocument::setVisualPaperEnabled(bool enabled) {
    if (m_meta.paperVisualEnabled == enabled) return;
    m_meta.paperVisualEnabled = enabled;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
}

void CanvasDocument::setVisualPaperSurface(const std::string& surfaceKey) {
    const std::string nextKey = surfaceKey.empty() ? std::string("SameAsPhysical") : surfaceKey;
    if (m_meta.paperVisualSurface == nextKey) return;
    m_meta.paperVisualSurface = nextKey;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
}

void CanvasDocument::setVisualPaperCalibration(double scale, double strength, double contrast, double brightness) {
    const double nextScale = std::clamp(scale, 0.1, 8.0);
    const double nextStrength = std::clamp(strength, 0.0, 0.65);
    const double nextContrast = std::clamp(contrast, 0.25, 2.5);
    const double nextBrightness = std::clamp(brightness, -0.5, 0.5);
    if (std::abs(m_meta.paperVisualScale - nextScale) < 1e-4 &&
        std::abs(m_meta.paperVisualStrength - nextStrength) < 1e-4 &&
        std::abs(m_meta.paperVisualContrast - nextContrast) < 1e-4 &&
        std::abs(m_meta.paperVisualBrightness - nextBrightness) < 1e-4) {
        return;
    }
    m_meta.paperVisualScale = nextScale;
    m_meta.paperVisualStrength = nextStrength;
    m_meta.paperVisualContrast = nextContrast;
    m_meta.paperVisualBrightness = nextBrightness;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
}

void CanvasDocument::setWorkingColorSpace(WorkingColorSpace cs) {
    const std::string next = toString(cs);
    if (m_meta.workingColorSpace == next) return;
    m_meta.workingColorSpace = next;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
}

void CanvasDocument::setFlipbookMode(bool enabled) {
    if (m_flipbookMode == enabled) return;
    m_flipbookMode = enabled;
    if (m_flipbookMode) {
        const auto sheets = flipbookSheetIds();
        if (!sheets.empty()) {
            const bool activeIsSheet = std::find(sheets.begin(), sheets.end(), m_activeLayerId) != sheets.end();
            if (!activeIsSheet) {
                m_activeLayerId = sheets.front();
            }
        }
    }
    markAllCompositeDirty();
}

void CanvasDocument::setOnionSkin(bool enabled) {
    if (m_onionSkin == enabled) return;
    m_onionSkin = enabled;
    if (m_flipbookMode) {
        markAllCompositeDirty();
    }
}

std::vector<std::uint64_t> CanvasDocument::flipbookSheetIds() const {
    std::vector<std::uint64_t> ids;
    for (const auto& l : m_layers) {
        if (l.node.kind == LayerKind::Group || !l.surface) continue;
        if (isBackgroundPaperLayer(l)) continue;
        ids.push_back(l.node.id);
    }
    if (ids.empty()) {
        for (const auto& l : m_layers) {
            if (l.node.kind != LayerKind::Group && l.surface) {
                ids.push_back(l.node.id);
            }
        }
    }
    return ids;
}

std::uint64_t CanvasDocument::stepFlipbookLayer(int dir) {
    const auto sheets = flipbookSheetIds();
    if (sheets.empty()) return m_activeLayerId;
    int curIdx = 0;
    for (int i = 0; i < static_cast<int>(sheets.size()); ++i) {
        if (sheets[static_cast<std::size_t>(i)] == m_activeLayerId) {
            curIdx = i;
            break;
        }
    }
    const int n = static_cast<int>(sheets.size());
    const int nextIdx = ((curIdx + dir) % n + n) % n;
    m_activeLayerId = sheets[static_cast<std::size_t>(nextIdx)];
    if (m_flipbookMode) {
        markAllCompositeDirty();
    }
    return m_activeLayerId;
}

bool CanvasDocument::selectLayer(std::uint64_t layerId) {
    if (!findLayer(layerId)) return false;
    if (m_activeLayerId == layerId) return true;
    m_activeLayerId = layerId;
    if (m_flipbookMode) {
        markAllCompositeDirty();
    }
    return true;
}

std::uint64_t CanvasDocument::addLayer(const std::string& name) {
    std::uint64_t targetParent = 0;
    std::size_t insertPos = m_layers.size();

    if (const auto* active = activeLayer()) {
        if (active->node.kind == LayerKind::Group) {
            targetParent = active->node.id;
            for (std::size_t i = 0; i < m_layers.size(); ++i) {
                if (m_layers[i].node.id == active->node.id) {
                    insertPos = i; // En orden inferior->superior, justo debajo del nodo de grupo
                    break;
                }
            }
        } else {
            targetParent = active->node.parentId;
            for (std::size_t i = 0; i < m_layers.size(); ++i) {
                if (m_layers[i].node.id == active->node.id) {
                    insertPos = i + 1;
                    break;
                }
            }
        }
    }

    LayerRuntime nl{};
    nl.node.id = m_nextLayerId++;
    nl.node.parentId = targetParent;
    nl.node.name = name.empty() ? ("Capa " + std::to_string(m_layers.size())) : name;
    nl.node.kind = LayerKind::RasterStatic;
    nl.node.visible = true;
    nl.node.locked = false;
    nl.node.opacity = 1.0;
    nl.node.blendMode = BlendMode::Normal;
    nl.primaryCel = FrameCel{m_nextCelId++, nl.node.id, 1, 1, "Cel"};
    nl.surface = std::make_unique<TiledLayerSurface>(m_cols, m_rows, ColorRGBA8{0, 0, 0, 0});

    m_layers.insert(m_layers.begin() + static_cast<std::ptrdiff_t>(insertPos), std::move(nl));
    normalizeSortOrder();
    m_activeLayerId = m_layers[insertPos].node.id;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    return m_activeLayerId;
}

std::uint64_t CanvasDocument::addGroup(const std::string& name) {
    std::uint64_t targetParent = 0;
    std::size_t insertPos = m_layers.size();
    if (const auto* active = activeLayer()) {
        targetParent = (active->node.kind == LayerKind::Group) ? active->node.parentId : active->node.parentId;
        for (std::size_t i = 0; i < m_layers.size(); ++i) {
            if (m_layers[i].node.id == active->node.id) {
                insertPos = i + 1;
                break;
            }
        }
    }

    LayerRuntime grp{};
    grp.node.id = m_nextLayerId++;
    grp.node.parentId = targetParent;
    grp.node.name = name.empty() ? ("Grupo " + std::to_string(m_layers.size())) : name;
    grp.node.kind = LayerKind::Group;
    grp.node.visible = true;
    grp.node.expanded = true;
    grp.node.opacity = 1.0;
    grp.node.blendMode = BlendMode::Normal;
    grp.primaryCel = FrameCel{m_nextCelId++, grp.node.id, 1, 1, "Group"};
    grp.surface.reset();

    m_layers.insert(m_layers.begin() + static_cast<std::ptrdiff_t>(insertPos), std::move(grp));
    normalizeSortOrder();
    const std::uint64_t grpId = m_layers[insertPos].node.id;
    m_activeLayerId = grpId;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    return grpId;
}

std::uint64_t CanvasDocument::addRasterLayerFromRGBA(const std::string& name, const std::uint8_t* rgba, int srcW, int srcH) {
    const std::uint64_t newId = addLayer(name);
    auto* layer = findLayer(newId);
    if (!layer || !layer->surface || !rgba || srcW <= 0 || srcH <= 0) {
        return newId;
    }

    const int copyW = std::min(srcW, widthPx());
    const int copyH = std::min(srcH, heightPx());
    bool copiedAnyPixel = false;
    for (int y = 0; y < copyH; ++y) {
        const int tr = y / kTileSize;
        const int ly = y % kTileSize;
        for (int x = 0; x < copyW; ++x) {
            const std::size_t sOff = (static_cast<std::size_t>(y) * static_cast<std::size_t>(srcW) + static_cast<std::size_t>(x)) * 4ULL;
            if (rgba[sOff + 3] == 0) continue;
            const int tc = x / kTileSize;
            const int lx = x % kTileSize;
            std::uint8_t* tilePx = layer->surface->mutableTilePixels(tc, tr);
            if (!tilePx) continue;
            const std::size_t dOff = (static_cast<std::size_t>(ly) * kTileSize + static_cast<std::size_t>(lx)) * 4ULL;
            std::memcpy(tilePx + dOff, rgba + sOff, 4);
            copiedAnyPixel = true;
        }
    }
    if (copiedAnyPixel) {
        m_meta.supportPhysicalLocked = true;
        m_metadataDirty = true;
    }
    markAllCompositeDirty();
    return newId;
}

std::uint64_t CanvasDocument::duplicateActiveLayer() {
    const LayerRuntime* src = activeLayer();
    if (!src || !src->surface) return 0;

    LayerRuntime dup{};
    dup.node = src->node;
    dup.node.id = m_nextLayerId++;
    dup.node.name = src->node.name + " (copia)";
    dup.node.locked = false;
    dup.primaryCel = FrameCel{m_nextCelId++, dup.node.id, 1, 1, "Copia"};
    dup.surface = std::make_unique<TiledLayerSurface>(m_cols, m_rows, src->surface->defaultColor());

    for (int r = 0; r < m_rows; ++r) {
        for (int c = 0; c < m_cols; ++c) {
            if (!src->surface->isDefaultTile(c, r)) {
                dup.surface->restoreTileSnapshot(c, r, src->surface->shareTileSnapshot(c, r));
            }
        }
    }

    std::size_t insertPos = m_layers.size();
    for (std::size_t i = 0; i < m_layers.size(); ++i) {
        if (m_layers[i].node.id == m_activeLayerId) {
            insertPos = i + 1;
            break;
        }
    }
    m_layers.insert(m_layers.begin() + static_cast<std::ptrdiff_t>(insertPos), std::move(dup));
    normalizeSortOrder();
    m_activeLayerId = m_layers[insertPos].node.id;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
    return m_activeLayerId;
}

bool CanvasDocument::removeLayer(std::uint64_t layerId) {
    if (m_layers.size() <= 1) return false;
    for (std::size_t i = 0; i < m_layers.size(); ++i) {
        if (m_layers[i].node.id == layerId) {
            const std::uint64_t removedParent = m_layers[i].node.parentId;
            if (m_store.isOpen()) {
                m_store.deleteCelTiles(m_layers[i].primaryCel.celId);
            }
            m_layers.erase(m_layers.begin() + static_cast<std::ptrdiff_t>(i));
            for (auto& child : m_layers) {
                if (child.node.parentId == layerId) {
                    child.node.parentId = removedParent;
                }
            }
            normalizeSortOrder();
            if (m_activeLayerId == layerId) {
                const std::size_t nextIdx = std::min(i, m_layers.size() - 1);
                m_activeLayerId = m_layers[nextIdx].node.id;
            }
            m_metadataDirty = true;
            m_hasUnsavedChanges = true;
            markAllCompositeDirty();
            return true;
        }
    }
    return false;
}

bool CanvasDocument::moveLayer(std::uint64_t layerId, int delta) {
    if (delta == 0) return false;
    for (std::size_t i = 0; i < m_layers.size(); ++i) {
        if (m_layers[i].node.id == layerId) {
            const int targetIdx = static_cast<int>(i) + delta;
            if (targetIdx < 0 || targetIdx >= static_cast<int>(m_layers.size())) {
                return false;
            }
            std::swap(m_layers[i], m_layers[static_cast<std::size_t>(targetIdx)]);
            normalizeSortOrder();
            m_metadataDirty = true;
            m_hasUnsavedChanges = true;
            markAllCompositeDirty();
            return true;
        }
    }
    return false;
}

bool CanvasDocument::setLayerVisible(std::uint64_t layerId, bool visible) {
    auto* l = findLayer(layerId);
    if (!l || l->node.visible == visible) return false;
    l->node.visible = visible;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
    return true;
}

bool CanvasDocument::setLayerLocked(std::uint64_t layerId, bool locked) {
    auto* l = findLayer(layerId);
    if (!l || l->node.locked == locked) return false;
    l->node.locked = locked;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    return true;
}

bool CanvasDocument::setLayerClipping(std::uint64_t layerId, bool clipping) {
    auto* l = findLayer(layerId);
    if (!l || l->node.kind == LayerKind::Group || l->node.clippingMask == clipping) return false;
    l->node.clippingMask = clipping;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
    return true;
}

bool CanvasDocument::setLayerExpanded(std::uint64_t layerId, bool expanded) {
    auto* l = findLayer(layerId);
    if (!l || l->node.kind != LayerKind::Group || l->node.expanded == expanded) return false;
    l->node.expanded = expanded;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    return true;
}

bool CanvasDocument::setLayerOpacity(std::uint64_t layerId, double opacity) {
    auto* l = findLayer(layerId);
    const double clamped = std::clamp(opacity, 0.0, 1.0);
    if (!l || std::abs(l->node.opacity - clamped) < 1e-4) return false;
    l->node.opacity = clamped;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
    return true;
}

bool CanvasDocument::setLayerBlendMode(std::uint64_t layerId, BlendMode mode) {
    auto* l = findLayer(layerId);
    if (!l || l->node.blendMode == mode) return false;
    l->node.blendMode = mode;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    markAllCompositeDirty();
    return true;
}

bool CanvasDocument::setLayerHoldFrames(std::uint64_t layerId, int holdFrames) {
    auto* l = findLayer(layerId);
    const int clamped = std::clamp(holdFrames, 1, 32);
    if (!l || l->node.holdFrames == clamped) return false;
    l->node.holdFrames = clamped;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    return true;
}

bool CanvasDocument::renameLayer(std::uint64_t layerId, const std::string& name) {
    auto* l = findLayer(layerId);
    if (!l || name.empty() || l->node.name == name) return false;
    l->node.name = name;
    m_metadataDirty = true;
    m_hasUnsavedChanges = true;
    return true;
}

bool CanvasDocument::beginStroke(BrushEngine& engine, const NormalizedInputSample& firstSample) {
    auto* layer = activeLayer();
    if (!layer || !layer->surface || layer->node.kind == LayerKind::Group ||
        layer->node.locked || !isLayerEffectivelyVisible(layer->node.id)) {
        m_strokeInProgress = false;
        return false;
    }
    engine.setPaperSurfaceParams(&m_surfaceSystem, paperParams());
    m_strokeInProgress = true;
    m_strokeLayerId = layer->node.id;
    m_ruler.beginStroke(firstSample.docX, firstSample.docY, m_rulerPathsScratch);
    engine.beginStrokeMulti(*layer->surface, firstSample, m_rulerPathsScratch, &m_composite);
    markLayerTilesForRecomposite(*layer->surface);
    return true;
}

bool CanvasDocument::continueStroke(BrushEngine& engine, const NormalizedInputSample& sample) {
    if (!m_strokeInProgress) {
        return beginStroke(engine, sample);
    }
    auto* layer = findLayer(m_strokeLayerId);
    if (!layer || !layer->surface) return false;
    engine.setPaperSurfaceParams(&m_surfaceSystem, paperParams());
    m_ruler.mapStrokePoint(sample.docX, sample.docY, m_rulerPathsScratch);
    engine.continueStrokeMulti(*layer->surface, sample, m_rulerPathsScratch, &m_composite);
    markLayerTilesForRecomposite(*layer->surface);
    return true;
}

StrokeTelemetry CanvasDocument::endStroke(BrushEngine& engine) {
    if (!m_strokeInProgress) {
        return StrokeTelemetry{};
    }
    m_strokeInProgress = false;
    auto* layer = findLayer(m_strokeLayerId);
    if (!layer || !layer->surface) {
        return StrokeTelemetry{};
    }
    UndoStrokeEntry entry{};
    const StrokeTelemetry st = engine.endStroke(*layer->surface, layer->node.id, &entry);
    if (!entry.deltas.empty()) {
        m_undo.pushStroke(std::move(entry));
        if (!m_meta.supportPhysicalLocked) {
            m_meta.supportPhysicalLocked = true;
            m_metadataDirty = true;
        }
        m_hasUnsavedChanges = true;
    }
    markLayerTilesForRecomposite(*layer->surface);
    return st;
}

bool CanvasDocument::clearActiveLayer() {
    auto* layer = activeLayer();
    if (!layer || !layer->surface || layer->node.locked) return false;

    UndoStrokeEntry entry{};
    entry.layerId = layer->node.id;
    entry.label = "Limpiar capa";

    const ColorRGBA8 resetColor = (layer->node.sortOrder == 0 && layer->node.name == "Papel")
        ? ColorRGBA8{246, 244, 238, 255}
        : ColorRGBA8{0, 0, 0, 0};

    for (int r = 0; r < m_rows; ++r) {
        for (int c = 0; c < m_cols; ++c) {
            if (!layer->surface->isDefaultTile(c, r)) {
                TileDelta d{};
                d.col = c;
                d.row = r;
                d.before = layer->surface->shareTileSnapshot(c, r);
                entry.deltas.push_back(std::move(d));
            }
        }
    }

    layer->surface->reset(resetColor);
    for (auto& d : entry.deltas) {
        d.after = layer->surface->shareTileSnapshot(d.col, d.row);
        layer->surface->markTileDirty(d.col, d.row, DirtyRect{0, 0, kTileSize, kTileSize}, true);
    }

    if (!entry.deltas.empty()) {
        m_undo.pushStroke(std::move(entry));
        m_hasUnsavedChanges = true;
    }
    markAllCompositeDirty();
    return true;
}

bool CanvasDocument::undo() {
    UndoStrokeEntry entry{};
    if (!m_undo.popUndo(entry)) return false;
    auto* layer = findLayer(entry.layerId);
    if (!layer || !layer->surface) return false;

    for (const auto& d : entry.deltas) {
        layer->surface->restoreTileSnapshot(d.col, d.row, d.before);
        const std::size_t idx = static_cast<std::size_t>(d.row * m_cols + d.col);
        m_compositeDirtyFlags[idx] = true;
        m_compositeDirtyRects[idx] = DirtyRect{0, 0, kTileSize, kTileSize};
    }
    m_undo.pushRedoAfterUndo(std::move(entry));
    m_hasUnsavedChanges = true;
    return true;
}

bool CanvasDocument::redo() {
    UndoStrokeEntry entry{};
    if (!m_undo.popRedo(entry)) return false;
    auto* layer = findLayer(entry.layerId);
    if (!layer || !layer->surface) return false;

    for (const auto& d : entry.deltas) {
        layer->surface->restoreTileSnapshot(d.col, d.row, d.after);
        const std::size_t idx = static_cast<std::size_t>(d.row * m_cols + d.col);
        m_compositeDirtyFlags[idx] = true;
        m_compositeDirtyRects[idx] = DirtyRect{0, 0, kTileSize, kTileSize};
    }
    m_undo.pushUndoAfterRedo(std::move(entry));
    m_hasUnsavedChanges = true;
    return true;
}

void CanvasDocument::markLayerTilesForRecomposite(const TiledLayerSurface& layerSurface) {
    // Lee solo los rects sucios de GPU recién pintados por la brocha sin borrar todavía la marca hasta componer
    auto& mutableSurface = const_cast<TiledLayerSurface&>(layerSurface);
    std::vector<TileDirtyUpload> touched;
    mutableSurface.collectDirtyUploads(touched, true);
    for (const auto& t : touched) {
        const std::size_t idx = static_cast<std::size_t>(t.row * m_cols + t.col);
        if (!m_compositeDirtyFlags[idx]) {
            m_compositeDirtyFlags[idx] = true;
            m_compositeDirtyRects[idx] = t.region;
        } else {
            const auto& prev = m_compositeDirtyRects[idx];
            const int x0 = std::min(prev.x, t.region.x);
            const int y0 = std::min(prev.y, t.region.y);
            const int x1 = std::max(prev.x + prev.w, t.region.x + t.region.w);
            const int y1 = std::max(prev.y + prev.h, t.region.y + t.region.h);
            m_compositeDirtyRects[idx] = DirtyRect{x0, y0, x1 - x0, y1 - y0};
        }
    }
}

void CanvasDocument::markAllCompositeDirty() {
    std::fill(m_compositeDirtyFlags.begin(), m_compositeDirtyFlags.end(), true);
    std::fill(m_compositeDirtyRects.begin(), m_compositeDirtyRects.end(), DirtyRect{0, 0, kTileSize, kTileSize});
}

int CanvasDocument::findClippingBaseIndex(std::size_t layerIdx) const noexcept {
    if (layerIdx >= m_layers.size()) return -1;
    const std::uint64_t parentId = m_layers[layerIdx].node.parentId;
    for (int j = static_cast<int>(layerIdx) - 1; j >= 0; --j) {
        const auto& cand = m_layers[static_cast<std::size_t>(j)];
        if (cand.node.parentId != parentId) continue;
        if (cand.node.kind == LayerKind::Group) continue;
        if (!cand.node.clippingMask) {
            return j;
        }
    }
    return -1;
}

void CanvasDocument::blendLayerIntoTile(std::uint8_t* dst,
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
                                        float ghostB) {
    if (!dst || layer.node.kind == LayerKind::Group || !layer.surface) return;
    if (opacityOverride <= 0.001f) return;

    if (layer.surface->isDefaultTile(col, row) && layer.surface->defaultColor().a == 0) {
        return;
    }

    const std::uint8_t* clipSrc = nullptr;
    float clipBaseOp = 1.0f;
    if (!tintGhost && layer.node.clippingMask) {
        const int baseIdx = findClippingBaseIndex(layerIdx);
        if (baseIdx < 0) return;
        const auto& baseLayer = m_layers[static_cast<std::size_t>(baseIdx)];
        if (!baseLayer.surface || !isLayerEffectivelyVisible(baseLayer.node.id)) return;
        if (baseLayer.surface->isDefaultTile(col, row) && baseLayer.surface->defaultColor().a == 0) {
            return;
        }
        clipSrc = baseLayer.surface->tilePixels(col, row);
        clipBaseOp = static_cast<float>(effectiveLayerOpacity(baseLayer.node.id));
        if (!clipSrc || clipBaseOp <= 0.001f) return;
    }

    const std::uint8_t* src = layer.surface->tilePixels(col, row);
    if (!src) return;

    const BlendMode bm = tintGhost ? BlendMode::Normal : layer.node.blendMode;
    const SurfaceParams curPaperParams = paperParams();
    const VisualPaperParams curVisualParams = visualPaperParams();
    const PaperSurfaceType effectiveVisualType = curVisualParams.usePhysicalPattern
        ? curPaperParams.type
        : curVisualParams.type;
    const bool applyPaperToothOnBg = (!tintGhost && isBackgroundPaperLayer(layer) &&
                                      curVisualParams.enabled && curVisualParams.strength > 0.001 &&
                                      effectiveVisualType != PaperSurfaceType::None);

    // Vía rápida si es capa inferior opaca normal al 100% sin textura de papel ni máscara
    if (!clipSrc && !tintGhost && !applyPaperToothOnBg && bm == BlendMode::Normal && opacityOverride >= 0.999f &&
        layer.surface->defaultColor().a == 255 && layer.node.sortOrder == 0) {
        for (int y = ry0; y < ry1; ++y) {
            const std::size_t off = (static_cast<std::size_t>(y) * kTileSize + static_cast<std::size_t>(rx0)) * 4ULL;
            std::memcpy(dst + off, src + off, static_cast<std::size_t>(rx1 - rx0) * 4ULL);
        }
        return;
    }

    const int tileOriginX = col * kTileSize;
    const int tileOriginY = row * kTileSize;
    const bool linearWorking = (m_meta.pixelFormat == PixelFormat::RGBA16F ||
                                workingColorSpace() == WorkingColorSpace::Linear);

    for (int y = ry0; y < ry1; ++y) {
        const std::size_t rowOff = static_cast<std::size_t>(y) * kTileSize;
        const int docY = tileOriginY + y;
        for (int x = rx0; x < rx1; ++x) {
            const std::size_t off = (rowOff + static_cast<std::size_t>(x)) * 4ULL;
            const std::uint8_t sa8 = src[off + 3];
            if (sa8 == 0) continue;

            float aSrc = (static_cast<float>(sa8) * (1.0f / 255.0f)) * opacityOverride;
            if (clipSrc) {
                const float clipAlpha = (static_cast<float>(clipSrc[off + 3]) * (1.0f / 255.0f)) * clipBaseOp;
                if (clipAlpha <= 0.001f) continue;
                aSrc *= clipAlpha;
            }

            float sr = static_cast<float>(src[off + 0]);
            float sg = static_cast<float>(src[off + 1]);
            float sb = static_cast<float>(src[off + 2]);

            if (tintGhost) {
                sr = sr * 0.35f + ghostR * 0.65f;
                sg = sg * 0.35f + ghostG * 0.65f;
                sb = sb * 0.35f + ghostB * 0.65f;
            } else if (applyPaperToothOnBg) {
                const ColorRGBA8 shaded = m_surfaceSystem.applyVisualPaperTexture(
                    curPaperParams,
                    curVisualParams,
                    tileOriginX + x,
                    docY,
                    ColorRGBA8{src[off + 0], src[off + 1], src[off + 2], src[off + 3]});
                sr = static_cast<float>(shaded.r);
                sg = static_cast<float>(shaded.g);
                sb = static_cast<float>(shaded.b);
            }

            color::compositeLayerRgba8(bm, dst + off, sr, sg, sb, aSrc, linearWorking);
        }
    }
}

void CanvasDocument::recompositeTile(int col, int row, const DirtyRect& rect) {
    std::uint8_t* dst = m_composite.mutableTilePixels(col, row);
    if (!dst || !rect.valid()) return;

    const int rx0 = std::clamp(rect.x, 0, kTileSize);
    const int ry0 = std::clamp(rect.y, 0, kTileSize);
    const int rx1 = std::clamp(rect.x + rect.w, 0, kTileSize);
    const int ry1 = std::clamp(rect.y + rect.h, 0, kTileSize);
    if (rx1 <= rx0 || ry1 <= ry0) return;

    // Fondo neutro tipo tablero claro si ninguna capa inferior es opaca
    for (int y = ry0; y < ry1; ++y) {
        const std::size_t rowOff = static_cast<std::size_t>(y) * kTileSize;
        for (int x = rx0; x < rx1; ++x) {
            const std::size_t off = (rowOff + static_cast<std::size_t>(x)) * 4ULL;
            const std::uint8_t checker = (((x >> 4) ^ (y >> 4)) & 1) ? 236 : 248;
            dst[off + 0] = checker;
            dst[off + 1] = checker;
            dst[off + 2] = checker;
            dst[off + 3] = 255;
        }
    }

    if (m_flipbookMode) {
        // 1. Si existe fondo Papel y está visible, dibujarlo como hoja base del bloc
        for (std::size_t idx = 0; idx < m_layers.size(); ++idx) {
            if (isBackgroundPaperLayer(m_layers[idx]) && isLayerEffectivelyVisible(m_layers[idx].node.id)) {
                blendLayerIntoTile(dst, m_layers[idx], idx, col, row, rx0, ry0, rx1, ry1,
                                   static_cast<float>(effectiveLayerOpacity(m_layers[idx].node.id)),
                                   false, 0.0f, 0.0f, 0.0f);
                break;
            }
        }

        // 2. Recoger hojas del Flipbook (en orden de aparición)
        std::vector<std::size_t> sheetIndices;
        for (std::size_t idx = 0; idx < m_layers.size(); ++idx) {
            const auto& l = m_layers[idx];
            if (l.node.kind == LayerKind::Group || !l.surface || isBackgroundPaperLayer(l)) continue;
            sheetIndices.push_back(idx);
        }
        if (!sheetIndices.empty()) {
            int curPos = 0;
            for (int k = 0; k < static_cast<int>(sheetIndices.size()); ++k) {
                if (m_layers[sheetIndices[static_cast<std::size_t>(k)]].node.id == m_activeLayerId) {
                    curPos = k;
                    break;
                }
            }
            if (m_onionSkin && curPos > 0) {
                const std::size_t prevIdx = sheetIndices[static_cast<std::size_t>(curPos - 1)];
                blendLayerIntoTile(dst, m_layers[prevIdx], prevIdx, col, row, rx0, ry0, rx1, ry1,
                                   0.24f, true, 220.0f, 70.0f, 70.0f);
            }
            if (m_onionSkin && curPos + 1 < static_cast<int>(sheetIndices.size())) {
                const std::size_t nextIdx = sheetIndices[static_cast<std::size_t>(curPos + 1)];
                blendLayerIntoTile(dst, m_layers[nextIdx], nextIdx, col, row, rx0, ry0, rx1, ry1,
                                   0.18f, true, 40.0f, 130.0f, 235.0f);
            }
            const std::size_t curIdx = sheetIndices[static_cast<std::size_t>(curPos)];
            if (m_layers[curIdx].node.visible) {
                blendLayerIntoTile(dst, m_layers[curIdx], curIdx, col, row, rx0, ry0, rx1, ry1,
                                   static_cast<float>(std::clamp(m_layers[curIdx].node.opacity, 0.0, 1.0)),
                                   false, 0.0f, 0.0f, 0.0f);
            }
        }
    } else {
        for (std::size_t layerIdx = 0; layerIdx < m_layers.size(); ++layerIdx) {
            const auto& layer = m_layers[layerIdx];
            if (layer.node.kind == LayerKind::Group || !layer.surface) continue;
            if (!isLayerEffectivelyVisible(layer.node.id)) continue;

            const float layerOp = static_cast<float>(effectiveLayerOpacity(layer.node.id));
            blendLayerIntoTile(dst, layer, layerIdx, col, row, rx0, ry0, rx1, ry1,
                               layerOp, false, 0.0f, 0.0f, 0.0f);
        }
    }

    m_composite.markTileDirty(col, row, DirtyRect{rx0, ry0, rx1 - rx0, ry1 - ry0}, false);
}

void CanvasDocument::syncComposite(std::vector<TileDirtyUpload>& outGpuUploads, bool clearGpuFlags) {
    for (int r = 0; r < m_rows; ++r) {
        for (int c = 0; c < m_cols; ++c) {
            const std::size_t idx = static_cast<std::size_t>(r * m_cols + c);
            if (m_compositeDirtyFlags[idx]) {
                recompositeTile(c, r, m_compositeDirtyRects[idx]);
                m_compositeDirtyFlags[idx] = false;
                m_compositeDirtyRects[idx] = DirtyRect{};
            }
        }
    }
    m_composite.collectDirtyUploads(outGpuUploads, clearGpuFlags);
}

std::vector<std::uint8_t> CanvasDocument::renderFlattenedRGBA() {
    std::vector<TileDirtyUpload> unused;
    syncComposite(unused, false);

    const int outW = std::clamp(m_meta.logicalWidthPx, 1, widthPx());
    const int outH = std::clamp(m_meta.logicalHeightPx, 1, heightPx());
    std::vector<std::uint8_t> out(static_cast<std::size_t>(outW) * static_cast<std::size_t>(outH) * 4ULL, 255);

    for (int y = 0; y < outH; ++y) {
        const int tr = y / kTileSize;
        const int ly = y % kTileSize;
        for (int c = 0; c < m_cols; ++c) {
            const int dstX0 = c * kTileSize;
            if (dstX0 >= outW) break;
            const int copyPx = std::min(kTileSize, outW - dstX0);
            const std::uint8_t* src = m_composite.tilePixels(c, tr);
            if (!src) continue;
            const std::size_t srcOff = (static_cast<std::size_t>(ly) * kTileSize) * 4ULL;
            const std::size_t dstOff = (static_cast<std::size_t>(y) * static_cast<std::size_t>(outW) + static_cast<std::size_t>(dstX0)) * 4ULL;
            std::memcpy(out.data() + dstOff, src + srcOff, static_cast<std::size_t>(copyPx) * 4ULL);
        }
    }
    return out;
}

std::vector<std::uint8_t> CanvasDocument::extractLayerRGBA(std::uint64_t layerId, int outW, int outH) const {
    const auto* layer = findLayer(layerId);
    const int targetW = std::max(1, outW);
    const int targetH = std::max(1, outH);
    std::vector<std::uint8_t> out(static_cast<std::size_t>(targetW) * static_cast<std::size_t>(targetH) * 4ULL, 0);
    if (!layer || !layer->surface) return out;

    const int srcW = std::clamp(m_meta.logicalWidthPx, 1, widthPx());
    const int srcH = std::clamp(m_meta.logicalHeightPx, 1, heightPx());

    if (targetW == srcW && targetH == srcH) {
        for (int y = 0; y < srcH; ++y) {
            const int tr = y / kTileSize;
            const int ly = y % kTileSize;
            for (int c = 0; c < m_cols; ++c) {
                const int dstX0 = c * kTileSize;
                if (dstX0 >= srcW) break;
                const int copyPx = std::min(kTileSize, srcW - dstX0);
                const std::uint8_t* src = layer->surface->tilePixels(c, tr);
                if (!src) continue;
                const std::size_t srcOff = (static_cast<std::size_t>(ly) * kTileSize) * 4ULL;
                const std::size_t dstOff = (static_cast<std::size_t>(y) * static_cast<std::size_t>(srcW) + static_cast<std::size_t>(dstX0)) * 4ULL;
                std::memcpy(out.data() + dstOff, src + srcOff, static_cast<std::size_t>(copyPx) * 4ULL);
            }
        }
        return out;
    }

    // Muestreo rápido para miniaturas de pestañas/árbol de capas
    for (int ty = 0; ty < targetH; ++ty) {
        const int sy = std::min(srcH - 1, (ty * srcH) / targetH);
        const int tr = sy / kTileSize;
        const int ly = sy % kTileSize;
        for (int tx = 0; tx < targetW; ++tx) {
            const int sx = std::min(srcW - 1, (tx * srcW) / targetW);
            const int tc = sx / kTileSize;
            const int lx = sx % kTileSize;
            const std::uint8_t* src = layer->surface->tilePixels(tc, tr);
            if (!src) continue;
            const std::size_t sOff = (static_cast<std::size_t>(ly) * kTileSize + static_cast<std::size_t>(lx)) * 4ULL;
            const std::size_t dOff = (static_cast<std::size_t>(ty) * static_cast<std::size_t>(targetW) + static_cast<std::size_t>(tx)) * 4ULL;
            std::memcpy(out.data() + dOff, src + sOff, 4);
        }
    }
    return out;
}

ColorRGBA8 CanvasDocument::sampleCompositePixel(int docX, int docY) const noexcept {
    const int cx = std::clamp(docX, 0, widthPx() - 1);
    const int cy = std::clamp(docY, 0, heightPx() - 1);
    const int tc = cx / kTileSize;
    const int tr = cy / kTileSize;
    const int lx = cx % kTileSize;
    const int ly = cy % kTileSize;
    const std::uint8_t* tile = m_composite.tilePixels(tc, tr);
    if (!tile) return ColorRGBA8{246, 244, 238, 255};
    const std::size_t off = (static_cast<std::size_t>(ly) * kTileSize + static_cast<std::size_t>(lx)) * 4ULL;
    return ColorRGBA8{tile[off + 0], tile[off + 1], tile[off + 2], tile[off + 3]};
}

std::size_t CanvasDocument::allocatedSurfaceBytes() const {
    std::size_t total = m_composite.allocatedCpuBytes();
    for (const auto& l : m_layers) {
        if (l.surface) {
            total += l.surface->allocatedCpuBytes();
        }
    }
    return total;
}

} // namespace studio
