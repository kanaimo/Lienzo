#include "SyntheticTileGrid.hpp"

#include <algorithm>
#include <cstring>

namespace p1 {

namespace {

// Conversión IEEE-754 float32 -> float16 (half-float) portable sin depender de intrínsecos de CPU
std::uint16_t floatToHalf(float value) noexcept {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));

    const std::uint32_t sign = (bits >> 16) & 0x8000u;
    std::uint32_t mantissa = bits & 0x007FFFFFu;
    std::int32_t exp = static_cast<std::int32_t>((bits >> 23) & 0xFFu) - 127 + 15;

    if (exp <= 0) {
        if (exp < -10) {
            return static_cast<std::uint16_t>(sign);
        }
        mantissa |= 0x00800000u;
        const std::uint32_t shift = static_cast<std::uint32_t>(14 - exp);
        return static_cast<std::uint16_t>(sign | (mantissa >> shift));
    }
    if (exp >= 31) {
        return static_cast<std::uint16_t>(sign | 0x7C00u);
    }
    return static_cast<std::uint16_t>(sign | (static_cast<std::uint32_t>(exp) << 10) | (mantissa >> 13));
}

} // namespace

SyntheticTileGrid::SyntheticTileGrid(PixelFormat format)
    : m_format(format), m_strideBytes(tileByteSize(format)) {
    m_storage.resize(static_cast<std::size_t>(kTotalTiles) * m_strideBytes);
    resetPattern();
}

void SyntheticTileGrid::setFormat(PixelFormat format) {
    if (m_format == format && !m_storage.empty()) {
        return;
    }
    m_format = format;
    m_strideBytes = tileByteSize(format);
    m_storage.resize(static_cast<std::size_t>(kTotalTiles) * m_strideBytes);
    resetPattern();
}

std::span<const std::byte> SyntheticTileGrid::tileBytes(int tileIndex) const noexcept {
    if (tileIndex < 0 || tileIndex >= kTotalTiles) {
        return {};
    }
    const std::size_t offset = static_cast<std::size_t>(tileIndex) * m_strideBytes;
    return std::span<const std::byte>(m_storage.data() + offset, m_strideBytes);
}

void SyntheticTileGrid::resetPattern() {
    const SubRect full{0, 0, kTileSize, kTileSize};
    for (int row = 0; row < kGridRows; ++row) {
        for (int col = 0; col < kGridCols; ++col) {
            fillTile(col, row, 0u, full);
        }
    }
}

void SyntheticTileGrid::stepUpdate(int count, bool partialRegion, std::uint64_t frameSeq,
                                   std::vector<DirtyTileUpload>& outDirty) {
    outDirty.clear();
    const int clamped = std::clamp(count, 0, kTotalTiles);
    if (clamped == 0) {
        return;
    }

    const int startIdx = static_cast<int>((frameSeq * 13ull) % static_cast<std::uint64_t>(kTotalTiles));
    const int regionOffset = partialRegion ? static_cast<int>((frameSeq * 37ull) % 192ull) : 0;
    const SubRect region = partialRegion
        ? SubRect{regionOffset, (regionOffset * 3) % 192, 64, 64}
        : SubRect{0, 0, kTileSize, kTileSize};

    for (int i = 0; i < clamped; ++i) {
        const int idx = (startIdx + i) % kTotalTiles;
        const int col = idx % kGridCols;
        const int row = idx / kGridCols;
        fillTile(col, row, static_cast<std::uint32_t>(frameSeq + 1ull), region);

        outDirty.push_back(DirtyTileUpload{
            idx,
            col,
            row,
            region,
            partialRegion,
            tileBytes(idx)
        });
    }
}

void SyntheticTileGrid::fillTile(int col, int row, std::uint32_t seed, const SubRect& region) {
    const int idx = row * kGridCols + col;
    std::byte* base = m_storage.data() + static_cast<std::size_t>(idx) * m_strideBytes;
    const std::size_t bpp = bytesPerPixel(m_format);

    const float baseHue = static_cast<float>((col * 17 + row * 31) % 255) / 255.0f;
    const float pulse = static_cast<float>((seed * 19u) % 255u) / 255.0f;

    const int yEnd = std::min(kTileSize, region.y + region.h);
    const int xEnd = std::min(kTileSize, region.x + region.w);

    for (int y = region.y; y < yEnd; ++y) {
        for (int x = region.x; x < xEnd; ++x) {
            const bool isBorder = (x < 2 || y < 2 || x >= kTileSize - 2 || y >= kTileSize - 2);
            const bool checker = (((x / 32) + (y / 32)) & 1) == 0;

            float r = static_cast<float>(x) / 255.0f;
            float g = static_cast<float>(y) / 255.0f;
            float b = 0.25f + 0.55f * baseHue + 0.20f * pulse;
            if (checker) {
                r *= 0.85f;
                g *= 0.85f;
            }
            if (isBorder) {
                r = 0.95f;
                g = 0.45f;
                b = 0.15f;
            }
            if (seed > 0 && !isBorder && x >= region.x && x < region.x + 6 && y >= region.y && y < region.y + 6) {
                r = 0.15f;
                g = 0.95f;
                b = 0.85f;
            }

            std::byte* px = base + (static_cast<std::size_t>(y) * kTileSize + static_cast<std::size_t>(x)) * bpp;
            if (m_format == PixelFormat::RGBA8) {
                px[0] = static_cast<std::byte>(std::clamp(static_cast<int>(r * 255.0f), 0, 255));
                px[1] = static_cast<std::byte>(std::clamp(static_cast<int>(g * 255.0f), 0, 255));
                px[2] = static_cast<std::byte>(std::clamp(static_cast<int>(b * 255.0f), 0, 255));
                px[3] = static_cast<std::byte>(255);
            } else {
                const std::uint16_t vals[4] = {
                    floatToHalf(r),
                    floatToHalf(g),
                    floatToHalf(b),
                    floatToHalf(1.0f)
                };
                std::memcpy(px, vals, sizeof(vals));
            }
        }
    }
}

} // namespace p1
