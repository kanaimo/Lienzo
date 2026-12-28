#include "TiledLayerSurface.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_set>

namespace studio {

TiledLayerSurface::TiledLayerSurface(int cols, int rows, ColorRGBA8 fillColor)
    : m_cols(std::max(1, cols))
    , m_rows(std::max(1, rows)) {
    reset(fillColor);
}

MutableTilePtr TiledLayerSurface::makeSolidTile(ColorRGBA8 c) {
    auto buf = std::make_shared<TileArray>();
    auto* p = buf->data();
    if (c.r == 0 && c.g == 0 && c.b == 0 && c.a == 0) {
        std::memset(p, 0, buf->size());
    } else {
        for (std::size_t i = 0; i < kTilePixelCount; ++i) {
            p[i * 4 + 0] = c.r;
            p[i * 4 + 1] = c.g;
            p[i * 4 + 2] = c.b;
            p[i * 4 + 3] = c.a;
        }
    }
    return buf;
}

void TiledLayerSurface::reset(ColorRGBA8 fillColor) {
    m_defaultColor = fillColor;
    m_defaultTile = makeSolidTile(fillColor);
    m_tiles.resize(static_cast<std::size_t>(m_cols) * static_cast<std::size_t>(m_rows));
    for (auto& slot : m_tiles) {
        slot.pixels = m_defaultTile;
        slot.pendingDirty = DirtyRect{0, 0, kTileSize, kTileSize};
        slot.hasPendingDirty = true;
        slot.persistedDirty = false;
    }
}

std::uint8_t* TiledLayerSurface::mutableTilePixels(int col, int row) {
    if (col < 0 || col >= m_cols || row < 0 || row >= m_rows) {
        return nullptr;
    }
    auto& slot = m_tiles[static_cast<std::size_t>(tileIndex(col, row))];
    if (slot.pixels.use_count() > 1) {
        slot.pixels = std::make_shared<TileArray>(*slot.pixels);
    }
    return slot.pixels->data();
}

const std::uint8_t* TiledLayerSurface::tilePixels(int col, int row) const noexcept {
    if (col < 0 || col >= m_cols || row < 0 || row >= m_rows) {
        return nullptr;
    }
    return m_tiles[static_cast<std::size_t>(tileIndex(col, row))].pixels->data();
}

ConstTilePtr TiledLayerSurface::shareTileSnapshot(int col, int row) const noexcept {
    if (col < 0 || col >= m_cols || row < 0 || row >= m_rows) {
        return nullptr;
    }
    return m_tiles[static_cast<std::size_t>(tileIndex(col, row))].pixels;
}

void TiledLayerSurface::restoreTileSnapshot(int col, int row, const ConstTilePtr& snapshot) {
    if (col < 0 || col >= m_cols || row < 0 || row >= m_rows) {
        return;
    }
    auto& slot = m_tiles[static_cast<std::size_t>(tileIndex(col, row))];
    if (snapshot) {
        // Clona solo si es necesario al editar más tarde; por ahora comparte en CoW
        slot.pixels = std::make_shared<TileArray>(*snapshot);
    } else {
        slot.pixels = m_defaultTile;
    }
    slot.pendingDirty = DirtyRect{0, 0, kTileSize, kTileSize};
    slot.hasPendingDirty = true;
    slot.persistedDirty = true;
}

bool TiledLayerSurface::isDefaultTile(int col, int row) const noexcept {
    if (col < 0 || col >= m_cols || row < 0 || row >= m_rows) {
        return true;
    }
    return m_tiles[static_cast<std::size_t>(tileIndex(col, row))].pixels == m_defaultTile;
}

void TiledLayerSurface::markTileDirty(int col, int row, const DirtyRect& rect, bool markPersisted) {
    if (col < 0 || col >= m_cols || row < 0 || row >= m_rows || !rect.valid()) {
        return;
    }
    const int rx0 = std::clamp(rect.x, 0, kTileSize);
    const int ry0 = std::clamp(rect.y, 0, kTileSize);
    const int rx1 = std::clamp(rect.x + rect.w, 0, kTileSize);
    const int ry1 = std::clamp(rect.y + rect.h, 0, kTileSize);
    if (rx1 <= rx0 || ry1 <= ry0) {
        return;
    }

    auto& slot = m_tiles[static_cast<std::size_t>(tileIndex(col, row))];
    if (!slot.hasPendingDirty) {
        slot.pendingDirty = DirtyRect{rx0, ry0, rx1 - rx0, ry1 - ry0};
        slot.hasPendingDirty = true;
    } else {
        const int ux0 = std::min(slot.pendingDirty.x, rx0);
        const int uy0 = std::min(slot.pendingDirty.y, ry0);
        const int ux1 = std::max(slot.pendingDirty.x + slot.pendingDirty.w, rx1);
        const int uy1 = std::max(slot.pendingDirty.y + slot.pendingDirty.h, ry1);
        slot.pendingDirty = DirtyRect{ux0, uy0, ux1 - ux0, uy1 - uy0};
    }
    if (markPersisted) {
        slot.persistedDirty = true;
    }
}

void TiledLayerSurface::markAllDirty(bool markPersisted) {
    for (auto& slot : m_tiles) {
        slot.pendingDirty = DirtyRect{0, 0, kTileSize, kTileSize};
        slot.hasPendingDirty = true;
        if (markPersisted) {
            slot.persistedDirty = true;
        }
    }
}

void TiledLayerSurface::collectDirtyUploads(std::vector<TileDirtyUpload>& outUploads, bool clearGpuFlags) {
    outUploads.clear();
    for (int r = 0; r < m_rows; ++r) {
        for (int c = 0; c < m_cols; ++c) {
            auto& slot = m_tiles[static_cast<std::size_t>(tileIndex(c, r))];
            if (slot.hasPendingDirty && slot.pendingDirty.valid()) {
                outUploads.push_back(TileDirtyUpload{c, r, slot.pendingDirty, slot.pixels->data()});
                if (clearGpuFlags) {
                    slot.hasPendingDirty = false;
                    slot.pendingDirty = DirtyRect{};
                }
            }
        }
    }
}

std::vector<TileCoord> TiledLayerSurface::consumePersistedDirtyTiles() {
    std::vector<TileCoord> coords;
    for (int r = 0; r < m_rows; ++r) {
        for (int c = 0; c < m_cols; ++c) {
            auto& slot = m_tiles[static_cast<std::size_t>(tileIndex(c, r))];
            if (slot.persistedDirty) {
                coords.push_back(TileCoord{c, r});
                slot.persistedDirty = false;
            }
        }
    }
    return coords;
}

std::vector<TileCoord> TiledLayerSurface::nonDefaultTileCoords() const {
    std::vector<TileCoord> coords;
    for (int r = 0; r < m_rows; ++r) {
        for (int c = 0; c < m_cols; ++c) {
            if (!isDefaultTile(c, r)) {
                coords.push_back(TileCoord{c, r});
            }
        }
    }
    return coords;
}

void TiledLayerSurface::sampleAverageColor(double cx, double cy, double radiusPx,
                                             float& outR, float& outG, float& outB, float& outA) const {
    const int rad = std::max(1, static_cast<int>(std::ceil(radiusPx * 0.6)));
    const int icx = static_cast<int>(std::lround(cx));
    const int icy = static_cast<int>(std::lround(cy));
    const int step = std::max(1, rad / 2);

    const int maxW = widthPx() - 1;
    const int maxH = heightPx() - 1;

    double sumR = 0.0, sumG = 0.0, sumB = 0.0, sumA = 0.0;
    int count = 0;

    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            const int px = std::clamp(icx + dx * step, 0, maxW);
            const int py = std::clamp(icy + dy * step, 0, maxH);
            const int col = px / kTileSize;
            const int row = py / kTileSize;
            const int lx = px % kTileSize;
            const int ly = py % kTileSize;
            const std::uint8_t* p = tilePixels(col, row);
            if (!p) continue;
            const std::size_t off = (static_cast<std::size_t>(ly) * kTileSize + static_cast<std::size_t>(lx)) * 4ULL;
            sumR += p[off + 0];
            sumG += p[off + 1];
            sumB += p[off + 2];
            sumA += p[off + 3];
            ++count;
        }
    }

    if (count > 0) {
        const double inv = 1.0 / (255.0 * static_cast<double>(count));
        outR = static_cast<float>(sumR * inv);
        outG = static_cast<float>(sumG * inv);
        outB = static_cast<float>(sumB * inv);
        outA = static_cast<float>(sumA * inv);
    } else {
        outR = m_defaultColor.r / 255.0f;
        outG = m_defaultColor.g / 255.0f;
        outB = m_defaultColor.b / 255.0f;
        outA = m_defaultColor.a / 255.0f;
    }
}

std::uint64_t TiledLayerSurface::computeContentHash() const {
    std::uint64_t h = 14695981039346656037ULL;
    for (const auto& t : m_tiles) {
        const auto* data = t.pixels->data();
        const std::size_t n = t.pixels->size();
        for (std::size_t i = 0; i < n; i += 4) {
            const std::uint32_t word = static_cast<std::uint32_t>(data[i]) |
                                       (static_cast<std::uint32_t>(data[i + 1]) << 8) |
                                       (static_cast<std::uint32_t>(data[i + 2]) << 16) |
                                       (static_cast<std::uint32_t>(data[i + 3]) << 24);
            h ^= word;
            h *= 1099511628211ULL;
        }
    }
    return h;
}

std::size_t TiledLayerSurface::allocatedUniqueTileCount() const {
    std::unordered_set<const TileArray*> ptrs;
    ptrs.reserve(m_tiles.size());
    for (const auto& slot : m_tiles) {
        ptrs.insert(slot.pixels.get());
    }
    return ptrs.size();
}

std::size_t TiledLayerSurface::allocatedCpuBytes() const {
    return allocatedUniqueTileCount() * kTileByteSize;
}

} // namespace studio
