#pragma once

#include "BrushTypes.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace p3 {

// Tile de 256x256 RGBA8 preparado para Copy-on-Write (DEC-04) y dirty rects (P1).
struct CanvasTile {
    std::shared_ptr<std::array<std::uint8_t, kTileSize * kTileSize * 4>> pixels;
    DirtyRect pendingDirty{};
    bool hasPendingDirty = false;
};

// Superficie modular de tiles 256x256 (8x5 = 2048x1280 px = ~10 MB en RGBA8).
class TiledSurface {
public:
    TiledSurface();

    void resetCanvas(ColorRGBA8 bgColor = {245, 242, 235, 255});
    void seedTestColorSwatches(); // Bandas de color suaves para probar el pincel de mezcla (Smudge)

    std::uint8_t* mutableTilePixels(int col, int row);
    const std::uint8_t* tilePixels(int col, int row) const;

    void markTileDirty(int col, int row, const DirtyRect& rect);
    void collectDirtyUploads(std::vector<TileDirtyUpload>& outUploads, bool clearFlags = true);
    void markAllDirty();

    // Lectura/muestreo rápido sin copia de todo el lienzo
    void sampleAverageColor(double cx, double cy, double radiusPx, float& outR, float& outG, float& outB, float& outA) const;

    // Métricas deterministas para laboratorio P3 (§7 y §8)
    std::uint64_t computeContentHash() const;
    double computeInkCoverageRatio(ColorRGBA8 bgColor = {245, 242, 235, 255}) const;
    std::size_t allocatedTileCount() const;
    std::size_t allocatedCpuBytes() const;

    ColorRGBA8 backgroundColor() const noexcept { return m_bgColor; }

private:
    static int tileIndex(int col, int row) noexcept { return row * kCanvasCols + col; }
    std::shared_ptr<std::array<std::uint8_t, kTileSize * kTileSize * 4>> makeSolidTile(ColorRGBA8 c) const;

    ColorRGBA8 m_bgColor{245, 242, 235, 255};
    std::shared_ptr<const std::array<std::uint8_t, kTileSize * kTileSize * 4>> m_sharedBgTile;
    std::vector<CanvasTile> m_tiles;
};

} // namespace p3
