#include "TiledSurface.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace p3 {

TiledSurface::TiledSurface() {
    resetCanvas({245, 242, 235, 255});
}

std::shared_ptr<std::array<std::uint8_t, kTileSize * kTileSize * 4>> TiledSurface::makeSolidTile(ColorRGBA8 c) const {
    auto buf = std::make_shared<std::array<std::uint8_t, kTileSize * kTileSize * 4>>();
    auto* p = buf->data();
    for (int i = 0; i < kTileSize * kTileSize; ++i) {
        p[i * 4 + 0] = c.r;
        p[i * 4 + 1] = c.g;
        p[i * 4 + 2] = c.b;
        p[i * 4 + 3] = c.a;
    }
    return buf;
}

void TiledSurface::resetCanvas(ColorRGBA8 bgColor) {
    m_bgColor = bgColor;
    // Todos los tiles comparten inicialmente el mismo bloque de fondo (Copy-on-Write DEC-04)
    auto solid = makeSolidTile(bgColor);
    m_sharedBgTile = solid;
    m_tiles.resize(static_cast<std::size_t>(kCanvasCols * kCanvasRows));
    for (auto& t : m_tiles) {
        t.pixels = solid;
        t.pendingDirty = DirtyRect{0, 0, kTileSize, kTileSize};
        t.hasPendingDirty = true;
    }
}

void TiledSurface::seedTestColorSwatches() {
    // Pinta 3 franjas de prueba discretas en la zona central para probar Smudge/Mezcla fácilmente
    struct Swatch { int x0, y0, x1, y1; ColorRGBA8 c; };
    const Swatch swatches[] = {
        {260, 200, 420, 380, {218, 68, 55, 255}},
        {420, 200, 580, 380, {45, 136, 214, 255}},
        {580, 200, 740, 380, {242, 190, 52, 255}},
    };

    for (const auto& s : swatches) {
        const int col0 = std::max(0, s.x0 / kTileSize);
        const int col1 = std::min(kCanvasCols - 1, (s.x1 - 1) / kTileSize);
        const int row0 = std::max(0, s.y0 / kTileSize);
        const int row1 = std::min(kCanvasRows - 1, (s.y1 - 1) / kTileSize);
        for (int r = row0; r <= row1; ++r) {
            for (int c = col0; c <= col1; ++c) {
                std::uint8_t* dst = mutableTilePixels(c, r);
                const int lx0 = std::max(0, s.x0 - c * kTileSize);
                const int lx1 = std::min(kTileSize, s.x1 - c * kTileSize);
                const int ly0 = std::max(0, s.y0 - r * kTileSize);
                const int ly1 = std::min(kTileSize, s.y1 - r * kTileSize);
                for (int y = ly0; y < ly1; ++y) {
                    for (int x = lx0; x < lx1; ++x) {
                        const std::size_t off = (static_cast<std::size_t>(y) * kTileSize + static_cast<std::size_t>(x)) * 4;
                        dst[off + 0] = s.c.r;
                        dst[off + 1] = s.c.g;
                        dst[off + 2] = s.c.b;
                        dst[off + 3] = s.c.a;
                    }
                }
                markTileDirty(c, r, DirtyRect{lx0, ly0, lx1 - lx0, ly1 - ly0});
            }
        }
    }
}

std::uint8_t* TiledSurface::mutableTilePixels(int col, int row) {
    if (col < 0 || col >= kCanvasCols || row < 0 || row >= kCanvasRows) {
        return nullptr;
    }
    auto& tile = m_tiles[static_cast<std::size_t>(tileIndex(col, row))];
    // Copy-on-Write: clona únicamente el tile si sigue compartido
    if (tile.pixels.use_count() > 1) {
        tile.pixels = std::make_shared<std::array<std::uint8_t, kTileSize * kTileSize * 4>>(*tile.pixels);
    }
    return tile.pixels->data();
}

const std::uint8_t* TiledSurface::tilePixels(int col, int row) const {
    if (col < 0 || col >= kCanvasCols || row < 0 || row >= kCanvasRows) {
        return nullptr;
    }
    return m_tiles[static_cast<std::size_t>(tileIndex(col, row))].pixels->data();
}

void TiledSurface::markTileDirty(int col, int row, const DirtyRect& rect) {
    if (col < 0 || col >= kCanvasCols || row < 0 || row >= kCanvasRows || !rect.valid()) {
        return;
    }
    const int rx0 = std::clamp(rect.x, 0, kTileSize);
    const int ry0 = std::clamp(rect.y, 0, kTileSize);
    const int rx1 = std::clamp(rect.x + rect.w, 0, kTileSize);
    const int ry1 = std::clamp(rect.y + rect.h, 0, kTileSize);
    if (rx1 <= rx0 || ry1 <= ry0) {
        return;
    }

    auto& tile = m_tiles[static_cast<std::size_t>(tileIndex(col, row))];
    if (!tile.hasPendingDirty) {
        tile.pendingDirty = DirtyRect{rx0, ry0, rx1 - rx0, ry1 - ry0};
        tile.hasPendingDirty = true;
    } else {
        const int ux0 = std::min(tile.pendingDirty.x, rx0);
        const int uy0 = std::min(tile.pendingDirty.y, ry0);
        const int ux1 = std::max(tile.pendingDirty.x + tile.pendingDirty.w, rx1);
        const int uy1 = std::max(tile.pendingDirty.y + tile.pendingDirty.h, ry1);
        tile.pendingDirty = DirtyRect{ux0, uy0, ux1 - ux0, uy1 - uy0};
    }
}

void TiledSurface::collectDirtyUploads(std::vector<TileDirtyUpload>& outUploads, bool clearFlags) {
    outUploads.clear();
    for (int r = 0; r < kCanvasRows; ++r) {
        for (int c = 0; c < kCanvasCols; ++c) {
            auto& tile = m_tiles[static_cast<std::size_t>(tileIndex(c, r))];
            if (tile.hasPendingDirty && tile.pendingDirty.valid()) {
                outUploads.push_back(TileDirtyUpload{c, r, tile.pendingDirty, tile.pixels->data()});
                if (clearFlags) {
                    tile.hasPendingDirty = false;
                    tile.pendingDirty = DirtyRect{};
                }
            }
        }
    }
}

void TiledSurface::markAllDirty() {
    for (auto& tile : m_tiles) {
        tile.pendingDirty = DirtyRect{0, 0, kTileSize, kTileSize};
        tile.hasPendingDirty = true;
    }
}

void TiledSurface::sampleAverageColor(double cx, double cy, double radiusPx,
                                      float& outR, float& outG, float& outB, float& outA) const {
    const int rad = std::max(1, static_cast<int>(std::ceil(radiusPx * 0.6)));
    const int icx = static_cast<int>(std::lround(cx));
    const int icy = static_cast<int>(std::lround(cy));

    // Muestreo en cruz de 5x5 puntos dentro del radio (muy rápido en CPU, evita leer todo el bbox)
    const int step = std::max(1, rad / 2);
    double sumR = 0.0, sumG = 0.0, sumB = 0.0, sumA = 0.0;
    int count = 0;

    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            const int px = std::clamp(icx + dx * step, 0, kCanvasWidth - 1);
            const int py = std::clamp(icy + dy * step, 0, kCanvasHeight - 1);
            const int col = px / kTileSize;
            const int row = py / kTileSize;
            const int lx = px % kTileSize;
            const int ly = py % kTileSize;
            const std::uint8_t* p = tilePixels(col, row);
            if (!p) continue;
            const std::size_t off = (static_cast<std::size_t>(ly) * kTileSize + static_cast<std::size_t>(lx)) * 4;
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
        outR = m_bgColor.r / 255.0f;
        outG = m_bgColor.g / 255.0f;
        outB = m_bgColor.b / 255.0f;
        outA = m_bgColor.a / 255.0f;
    }
}

std::uint64_t TiledSurface::computeContentHash() const {
    // FNV-1a 64-bit determinista sobre todo el lienzo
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

double TiledSurface::computeInkCoverageRatio(ColorRGBA8 bgColor) const {
    std::size_t modified = 0;
    const std::size_t total = static_cast<std::size_t>(kCanvasWidth) * static_cast<std::size_t>(kCanvasHeight);
    for (const auto& t : m_tiles) {
        if (t.pixels == m_sharedBgTile) {
            continue;
        }
        const auto* data = t.pixels->data();
        for (int i = 0; i < kTileSize * kTileSize; ++i) {
            const int o = i * 4;
            if (data[o] != bgColor.r || data[o + 1] != bgColor.g || data[o + 2] != bgColor.b) {
                ++modified;
            }
        }
    }
    return static_cast<double>(modified) / static_cast<double>(total);
}

std::size_t TiledSurface::allocatedTileCount() const {
    std::size_t unique = 0;
    for (const auto& t : m_tiles) {
        if (t.pixels != m_sharedBgTile) {
            ++unique;
        }
    }
    return unique + 1; // +1 por el bloque de fondo compartido
}

std::size_t TiledSurface::allocatedCpuBytes() const {
    return allocatedTileCount() * static_cast<std::size_t>(kTileSize * kTileSize * 4);
}

} // namespace p3
