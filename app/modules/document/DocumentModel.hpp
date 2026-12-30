#pragma once

#include "../core/Types.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace studio {

enum class LayerKind {
    Group = 0,
    RasterStatic = 1,
    RasterAnimated = 2,
    Mask = 3
};

struct DocumentMetadata {
    int schemaVersion = 3;
    std::string docUuid = "studio-doc-v1";
    std::string name = "Sin titulo";
    int logicalWidthPx = 2048;
    int logicalHeightPx = 1280;
    int tileSize = kTileSize;
    PixelFormat pixelFormat = PixelFormat::RGBA8;
    std::string colorProfile = "sRGB";
    std::string workingColorSpace = "sRGB";
    double fps = 12.0;
    int frameCount = 1;
    std::string paperSurface = "None";
    double paperGrainScale = 1.0;
    double paperGrainStrength = 0.65;
    double paperContrast = 1.0;
    double paperBrightness = 0.0;
    double paperRotationDeg = 0.0;
    double paperOffsetX = 0.0;
    double paperOffsetY = 0.0;
    bool paperInvert = false;
    double paperPorosity = 0.5;
    double paperAbsorption = 0.5;
    double paperRoughness = 0.5;
    int customSurfaceWidth = 0;
    int customSurfaceHeight = 0;
    std::string customSurfaceName;
    bool supportPhysicalLocked = false;
    bool customSurfaceApproximatedFromRgb = false;
    bool paperVisualEnabled = true;
    std::string paperVisualSurface = "SameAsPhysical";
    double paperVisualScale = 1.0;
    double paperVisualStrength = 0.08;
    double paperVisualContrast = 1.0;
    double paperVisualBrightness = 0.0;
    double paperVisualRotationDeg = 0.0;
    double paperVisualOffsetX = 0.0;
    double paperVisualOffsetY = 0.0;
    bool paperVisualInvert = false;
};

struct LayerNode {
    std::uint64_t id = 0;
    std::uint64_t parentId = 0; // 0 = raíz
    int sortOrder = 0;          // 0 = inferior (fondo), mayor = superior
    std::string name;
    LayerKind kind = LayerKind::RasterStatic;
    bool visible = true;
    bool locked = false;
    bool clippingMask = false;
    bool expanded = true;
    double opacity = 1.0;
    BlendMode blendMode = BlendMode::Normal;
    int holdFrames = 1;         // Duración en frames al usar las capas como hojas de Flipbook
};

struct FrameCel {
    std::uint64_t celId = 0;
    std::uint64_t layerId = 0;
    int frameStart = 1;
    int exposureFrames = 1;
    std::string label;
};

struct TileKey {
    std::uint64_t celId = 0;
    int col = 0;
    int row = 0;
    int mipLevel = 0;
};

struct TilePayload {
    TileKey key{};
    int tileSize = kTileSize;
    std::vector<std::uint8_t> rgba;
};

} // namespace studio
