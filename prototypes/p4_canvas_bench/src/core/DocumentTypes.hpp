#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace p4 {

inline constexpr int kCanvasSchemaVersion = 1;

enum class LayerKind {
    RasterStatic = 0,
    RasterAnimated = 1,
    Group = 2,
    Mask = 3
};

inline const char* toString(LayerKind k) noexcept {
    switch (k) {
        case LayerKind::RasterStatic: return "RasterStatic";
        case LayerKind::RasterAnimated: return "RasterAnimated";
        case LayerKind::Group: return "Group";
        case LayerKind::Mask: return "Mask";
        default: return "Unknown";
    }
}

enum class TilePixelFormat {
    RGBA8 = 0,
    RGBA16F = 1
};

inline const char* toString(TilePixelFormat fmt) noexcept {
    return (fmt == TilePixelFormat::RGBA16F) ? "RGBA16F" : "RGBA8";
}

struct DocumentMetadata {
    int schemaVersion = kCanvasSchemaVersion;
    std::string docUuid = "doc-p4-0001";
    std::string name = "P4_Test_Document";
    int logicalWidthPx = 8192;
    int logicalHeightPx = 8192;
    int tileSize = 256;
    TilePixelFormat pixelFormat = TilePixelFormat::RGBA8;
    std::string colorProfile = "sRGB-IEC61966-2.1";
    double fps = 24.0;
    int frameCount = 24;
};

struct LayerNode {
    std::uint64_t id = 0;
    std::uint64_t parentId = 0; // 0 = raíz; conserva grupos anidados sin aplanar
    int sortOrder = 0;
    std::string name;
    LayerKind kind = LayerKind::RasterStatic;
    bool visible = true;
    bool locked = false;
    double opacity = 1.0;
    std::string blendMode = "Normal";
};

struct FrameCel {
    std::uint64_t celId = 0;
    std::uint64_t layerId = 0;
    int frameStart = 0;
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
    int tileSize = 256;
    std::vector<std::uint8_t> rgba; // tileSize * tileSize * 4 bytes
};

std::uint64_t fnv1a64(const std::uint8_t* data, std::size_t len) noexcept;
std::vector<std::uint8_t> generateRealisticTile(int tileSize, int col, int row, std::uint64_t versionSeed);

} // namespace p4
