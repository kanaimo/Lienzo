#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace p1 {

constexpr int kTileSize = 256;
constexpr int kGridCols = 20;
constexpr int kGridRows = 10; // 20 x 10 = 200 tiles visibles en escenario A
constexpr int kTotalTiles = kGridCols * kGridRows;

enum class PixelFormat : std::uint8_t {
    RGBA8 = 0,
    RGBA16F = 1
};

inline constexpr std::size_t bytesPerPixel(PixelFormat fmt) noexcept {
    return fmt == PixelFormat::RGBA8 ? 4u : 8u;
}

inline constexpr std::size_t tileByteSize(PixelFormat fmt) noexcept {
    return static_cast<std::size_t>(kTileSize) * kTileSize * bytesPerPixel(fmt);
}

struct SubRect {
    int x = 0;
    int y = 0;
    int w = kTileSize;
    int h = kTileSize;
};

struct DirtyTileUpload {
    int tileIndex = 0;
    int col = 0;
    int row = 0;
    SubRect region{};
    bool isPartial = false;
    // Puntero directo al inicio del tile completo en CPU (sin copias intermedias)
    std::span<const std::byte> fullTileBytes;
};

} // namespace p1
