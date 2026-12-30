#include "SurfaceSystem.hpp"

#include <algorithm>
#include <cmath>

namespace studio {

namespace {

constexpr double kPi = 3.14159265358979323846;

inline float clamp01(float v) noexcept {
    return std::max(0.0f, std::min(1.0f, v));
}

inline std::uint32_t periodicHash(int x, int y, int period) noexcept {
    const int px = ((x % period) + period) % period;
    const int py = ((y % period) + period) % period;
    std::uint32_t h = static_cast<std::uint32_t>(px) * 374761393u +
                      static_cast<std::uint32_t>(py) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float periodicNoise(double x, double y, int period) noexcept {
    const int ix = static_cast<int>(std::floor(x));
    const int iy = static_cast<int>(std::floor(y));
    const float fx = static_cast<float>(x - ix);
    const float fy = static_cast<float>(y - iy);
    const float sx = fx * fx * (3.0f - 2.0f * fx);
    const float sy = fy * fy * (3.0f - 2.0f * fy);

    const float v00 = static_cast<float>(periodicHash(ix, iy, period) & 0xFFFFu) / 65535.0f;
    const float v10 = static_cast<float>(periodicHash(ix + 1, iy, period) & 0xFFFFu) / 65535.0f;
    const float v01 = static_cast<float>(periodicHash(ix, iy + 1, period) & 0xFFFFu) / 65535.0f;
    const float v11 = static_cast<float>(periodicHash(ix + 1, iy + 1, period) & 0xFFFFu) / 65535.0f;

    const float a = v00 + (v10 - v00) * sx;
    const float b = v01 + (v11 - v01) * sx;
    return a + (b - a) * sy;
}

struct BakedSurfaces {
    std::array<float, SurfaceSystem::kTileDim * SurfaceSystem::kTileDim> bristol{};
    std::array<float, SurfaceSystem::kTileDim * SurfaceSystem::kTileDim> watercolor{};
    std::array<float, SurfaceSystem::kTileDim * SurfaceSystem::kTileDim> linen{};
    std::array<float, SurfaceSystem::kTileDim * SurfaceSystem::kTileDim> charcoal{};
};

const BakedSurfaces& sharedBakedSurfaces() {
    static const auto* const kInstance = []() -> BakedSurfaces* {
        auto* b = new BakedSurfaces();
        constexpr int kDim = SurfaceSystem::kTileDim;
        for (int y = 0; y < kDim; ++y) {
            const double ny = static_cast<double>(y) / static_cast<double>(kDim);
            for (int x = 0; x < kDim; ++x) {
                const double nx = static_cast<double>(x) / static_cast<double>(kDim);
                const std::size_t idx = static_cast<std::size_t>(y * kDim + x);

                // 1. Bristol grano fino: diente sutil de alta frecuencia + fibra suave
                const float f1 = periodicNoise(nx * 32.0, ny * 32.0, 32);
                const float f2 = periodicNoise(nx * 64.0, ny * 64.0, 64);
                const float fRaw = 0.60f * f1 + 0.40f * f2;
                b->bristol[idx] = clamp01((fRaw - 0.5f) * 2.1f + 0.55f);

                // 2. Acuarela prensado frío: colinas y valles algodonosos marcados
                const float w1 = periodicNoise(nx * 16.0, ny * 16.0, 16);
                const float w2 = periodicNoise(nx * 32.0, ny * 32.0, 32);
                const float w3 = periodicNoise(nx * 64.0, ny * 64.0, 64);
                const float wRaw = 0.52f * w1 + 0.30f * w2 + 0.18f * w3;
                b->watercolor[idx] = clamp01((wRaw - 0.49f) * 2.75f + 0.50f);

                // 3. Lienzo lino: urdimbre y trama ortogonal definida + fibra natural
                const float warp = 0.5f + 0.5f * static_cast<float>(std::sin(nx * 32.0 * 2.0 * kPi));
                const float weft = 0.5f + 0.5f * static_cast<float>(std::sin(ny * 32.0 * 2.0 * kPi));
                const float weave = 0.58f * std::max(warp, weft) + 0.42f * (warp * weft);
                const float linenNoise = periodicNoise(nx * 48.0, ny * 48.0, 48);
                const float lRaw = 0.78f * weave + 0.22f * linenNoise;
                b->linen[idx] = clamp01((lRaw - 0.52f) * 2.35f + 0.50f);

                // 4. Papel verjurado carboncillo: líneas paralelas marcadas + grano cruzado
                const float laidLines = 0.5f + 0.5f * static_cast<float>(std::sin(ny * 24.0 * 2.0 * kPi));
                const float chainLines = 0.5f + 0.5f * static_cast<float>(std::sin(nx * 6.0 * 2.0 * kPi));
                const float tooth = periodicNoise(nx * 40.0, ny * 40.0, 40);
                const float cRaw = 0.50f * laidLines + 0.12f * chainLines + 0.38f * tooth;
                b->charcoal[idx] = clamp01((cRaw - 0.50f) * 2.55f + 0.50f);
            }
        }
        return b;
    }();
    return *kInstance;
}

} // namespace

SurfaceSystem::SurfaceSystem() {
    (void)sharedBakedSurfaces();
}

const std::array<float, SurfaceSystem::kTileDim * SurfaceSystem::kTileDim>&
SurfaceSystem::bufferFor(PaperSurfaceType type) const noexcept {
    const auto& s = sharedBakedSurfaces();
    switch (type) {
        case PaperSurfaceType::ColdPressWatercolor: return s.watercolor;
        case PaperSurfaceType::LinenCanvas: return s.linen;
        case PaperSurfaceType::CharcoalLaid: return s.charcoal;
        case PaperSurfaceType::FineBristol:
        default:
            return s.bristol;
    }
}

float SurfaceSystem::sampleHeight(PaperSurfaceType type, double docX, double docY, double scale) const noexcept {
    if (type == PaperSurfaceType::None) return 1.0f;

    const double safeSize = std::clamp(scale, 0.25, 4.0);
    const double invScale = 1.0 / safeSize;
    const double sx = docX * invScale;
    const double sy = docY * invScale;

    const int ix = static_cast<int>(std::floor(sx));
    const int iy = static_cast<int>(std::floor(sy));
    const float fx = static_cast<float>(sx - ix);
    const float fy = static_cast<float>(sy - iy);

    auto wrapIdx = [](int v) noexcept -> int {
        const int r = v % kTileDim;
        return (r < 0) ? (r + kTileDim) : r;
    };

    const int x0 = wrapIdx(ix);
    const int y0 = wrapIdx(iy);
    const int x1 = (x0 + 1) % kTileDim;
    const int y1 = (y0 + 1) % kTileDim;

    const auto& buf = bufferFor(type);
    const float v00 = buf[static_cast<std::size_t>(y0 * kTileDim + x0)];
    const float v10 = buf[static_cast<std::size_t>(y0 * kTileDim + x1)];
    const float v01 = buf[static_cast<std::size_t>(y1 * kTileDim + x0)];
    const float v11 = buf[static_cast<std::size_t>(y1 * kTileDim + x1)];

    const float a = v00 + (v10 - v00) * fx;
    const float b = v01 + (v11 - v01) * fx;
    return a + (b - a) * fy;
}

float SurfaceSystem::calibrateHeight(float rawHeight, double contrast, double brightness) noexcept {
    const float c = static_cast<float>(std::clamp(contrast, 0.25, 2.5));
    const float b = static_cast<float>(std::clamp(brightness, -0.5, 0.5));
    return clamp01((rawHeight - 0.5f) * c + 0.5f + b);
}

float SurfaceSystem::modulateMask(PaperSurfaceType type,
                                  double docX,
                                  double docY,
                                  double scale,
                                  float rawMask,
                                  double grainStrength) const noexcept {
    return modulateMask(type, docX, docY, scale, rawMask, grainStrength, 1.0, 0.0, false, 0.65f);
}

float SurfaceSystem::modulateMask(PaperSurfaceType type,
                                  double docX,
                                  double docY,
                                  double scale,
                                  float rawMask,
                                  double grainStrength,
                                  bool isWetMedium,
                                  float pressure01) const noexcept {
    return modulateMask(type, docX, docY, scale, rawMask, grainStrength, 1.0, 0.0, isWetMedium, pressure01);
}

float SurfaceSystem::modulateMask(PaperSurfaceType type,
                                  double docX,
                                  double docY,
                                  double scale,
                                  float rawMask,
                                  double grainStrength,
                                  double contrast,
                                  double brightness,
                                  bool isWetMedium,
                                  float pressure01) const noexcept {
    if (type == PaperSurfaceType::None || grainStrength <= 0.001) {
        return rawMask;
    }
    const float strength = clamp01(static_cast<float>(grainStrength));
    const float height = calibrateHeight(sampleHeight(type, docX, docY, scale), contrast, brightness);
    const float press = clamp01(pressure01);

    if (isWetMedium) {
        // Medios húmedos: borde orgánico + ligera granulación en valles del papel
        const float granulation = clamp01((1.0f - height) * 0.45f + height * 0.75f);
        const float cutoff = (1.0f - rawMask) * 0.76f;
        const float edgeTooth = clamp01((height - cutoff) * 1.9f + rawMask * 0.25f);
        const float wetFactor = edgeTooth * (0.78f + 0.22f * granulation);
        const float leak = clamp01(1.0f - strength * 1.15f);
        return clamp01(rawMask * (leak + (1.0f - leak) * wetFactor));
    }

    // Medios secos (grafito, carboncillo, tiza, crayón):
    // Mayor presión empuja el pigmento hacia los valles; poca presión y bordes suaves
    // quedan retenidos exclusivamente en las crestas del papel.
    const float cutoff = (1.0f - rawMask) * (1.05f - press * 0.30f);
    const float rawTooth = clamp01((height - cutoff) * 2.35f);
    const float valleyLeak = clamp01(1.0f - strength * 1.45f);
    const float effectiveTooth = valleyLeak + (1.0f - valleyLeak) * rawTooth;
    return clamp01(rawMask * effectiveTooth);
}

ColorRGBA8 SurfaceSystem::applySubtlePaperGrain(PaperSurfaceType type,
                                                int docX,
                                                int docY,
                                                ColorRGBA8 baseColor,
                                                double visualStrength,
                                                double scale,
                                                double contrast,
                                                double brightness) const noexcept {
    if (type == PaperSurfaceType::None || visualStrength <= 0.001) {
        return baseColor;
    }
    const float h = calibrateHeight(
        sampleHeight(type, static_cast<double>(docX), static_cast<double>(docY), scale),
        contrast, brightness);
    const float hDiag = calibrateHeight(
        sampleHeight(type, static_cast<double>(docX) - scale, static_cast<double>(docY) - scale, scale),
        contrast, brightness);
    const float relief = (h - 0.5f) * 1.15f + (h - hDiag) * 1.35f;
    const float offset = relief * static_cast<float>(visualStrength) * 255.0f;
    auto clampCh = [](float v) noexcept -> std::uint8_t {
        return static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(v)), 0, 255));
    };
    return ColorRGBA8{
        clampCh(static_cast<float>(baseColor.r) + offset),
        clampCh(static_cast<float>(baseColor.g) + offset * 0.98f),
        clampCh(static_cast<float>(baseColor.b) + offset * 0.94f),
        baseColor.a
    };
}

} // namespace studio
