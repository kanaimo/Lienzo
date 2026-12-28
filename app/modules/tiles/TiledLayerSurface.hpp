#pragma once

#include "../core/Types.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace studio {

using TileArray = std::array<std::uint8_t, kTileByteSize>;
using ConstTilePtr = std::shared_ptr<const TileArray>;
using MutableTilePtr = std::shared_ptr<TileArray>;

struct SurfaceTileSlot {
    MutableTilePtr pixels;
    DirtyRect pendingDirty{};
    bool hasPendingDirty = false;
    bool persistedDirty = false;
};

// Superficie de tiles dispersos 256x256 RGBA8 con Copy-on-Write real.
// Los tiles vacíos/uniformes comparten un único bloque inmutable en memoria.
class TiledLayerSurface {
public:
    TiledLayerSurface(int cols, int rows, ColorRGBA8 fillColor = {0, 0, 0, 0});

    int cols() const noexcept { return m_cols; }
    int rows() const noexcept { return m_rows; }
    int widthPx() const noexcept { return m_cols * kTileSize; }
    int heightPx() const noexcept { return m_rows * kTileSize; }

    void reset(ColorRGBA8 fillColor);

    std::uint8_t* mutableTilePixels(int col, int row);
    const std::uint8_t* tilePixels(int col, int row) const noexcept;
    ConstTilePtr shareTileSnapshot(int col, int row) const noexcept;
    void restoreTileSnapshot(int col, int row, const ConstTilePtr& snapshot);

    bool isDefaultTile(int col, int row) const noexcept;
    ColorRGBA8 defaultColor() const noexcept { return m_defaultColor; }

    void markTileDirty(int col, int row, const DirtyRect& rect, bool markPersisted = true);
    void markAllDirty(bool markPersisted = false);
    void collectDirtyUploads(std::vector<TileDirtyUpload>& outUploads, bool clearGpuFlags = true);

    std::vector<TileCoord> consumePersistedDirtyTiles();
    std::vector<TileCoord> nonDefaultTileCoords() const;

    void sampleAverageColor(double cx, double cy, double radiusPx,
                            float& outR, float& outG, float& outB, float& outA) const;

    std::uint64_t computeContentHash() const;
    std::size_t allocatedUniqueTileCount() const;
    std::size_t allocatedCpuBytes() const;

private:
    int tileIndex(int col, int row) const noexcept { return row * m_cols + col; }
    static MutableTilePtr makeSolidTile(ColorRGBA8 c);

    int m_cols = 0;
    int m_rows = 0;
    ColorRGBA8 m_defaultColor{0, 0, 0, 0};
    MutableTilePtr m_defaultTile;
    std::vector<SurfaceTileSlot> m_tiles;
};

} // namespace studio
