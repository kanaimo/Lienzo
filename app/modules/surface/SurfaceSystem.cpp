#include "SurfaceSystem.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <unordered_map>

namespace studio {

namespace {

constexpr double kPi = 3.14159265358979323846;

inline float clamp01(float v) noexcept {
    return (v < 0.0f) ? 0.0f : ((v > 1.0f) ? 1.0f : v);
}

inline int wrapCoord(int v, int period) noexcept {
    const int r = v % period;
    return (r < 0) ? (r + period) : r;
}

// Envoltura en doble precisión previa a la conversión a int32: evita desbordamiento
// de entero y pérdida de continuidad en lienzos muy grandes o desplazamientos extremos.
inline void wrapPeriodicDouble(double sx, double sy, int w, int h, int& outX0, int& outY0, float& outFx, float& outFy) noexcept {
    const double wf = static_cast<double>(w);
    const double hf = static_cast<double>(h);
    double wx = std::fmod(sx, wf);
    if (wx < 0.0) wx += wf;
    if (wx >= wf) wx -= wf;
    double wy = std::fmod(sy, hf);
    if (wy < 0.0) wy += hf;
    if (wy >= hf) wy -= hf;

    const int x0 = std::clamp(static_cast<int>(std::floor(wx)), 0, w - 1);
    const int y0 = std::clamp(static_cast<int>(std::floor(wy)), 0, h - 1);
    outX0 = x0;
    outY0 = y0;
    outFx = clamp01(static_cast<float>(wx - static_cast<double>(x0)));
    outFy = clamp01(static_cast<float>(wy - static_cast<double>(y0)));
}

inline std::uint32_t periodicHash(int x, int y, int period) noexcept {
    const int px = wrapCoord(x, period);
    const int py = wrapCoord(y, period);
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

struct SharedMipLevel {
    int width = 0;
    int height = 0;
    std::vector<float> data;
};

struct SharedMipPyramid {
    std::vector<SharedMipLevel> levels;
};

struct BakedSurfaces {
    SharedMipPyramid bristol;
    SharedMipPyramid watercolor;
    SharedMipPyramid linen;
    SharedMipPyramid charcoal;
    SharedMipPyramid rough;
    std::size_t totalBytes = 0;
};

void buildSharedPyramid(const std::vector<float>& lvl0, int dim, SharedMipPyramid& out) {
    out.levels.clear();
    out.levels.push_back(SharedMipLevel{dim, dim, lvl0});
    while (out.levels.back().width > 8 && out.levels.back().height > 8) {
        const auto& prev = out.levels.back();
        const int nw = std::max(1, prev.width / 2);
        const int nh = std::max(1, prev.height / 2);
        SharedMipLevel next{nw, nh, std::vector<float>(static_cast<std::size_t>(nw * nh), 0.0f)};
        for (int y = 0; y < nh; ++y) {
            const int sy0 = y * 2;
            const int sy1 = (sy0 + 1) % prev.height;
            for (int x = 0; x < nw; ++x) {
                const int sx0 = x * 2;
                const int sx1 = (sx0 + 1) % prev.width;
                const float v00 = prev.data[static_cast<std::size_t>(sy0 * prev.width + sx0)];
                const float v10 = prev.data[static_cast<std::size_t>(sy0 * prev.width + sx1)];
                const float v01 = prev.data[static_cast<std::size_t>(sy1 * prev.width + sx0)];
                const float v11 = prev.data[static_cast<std::size_t>(sy1 * prev.width + sx1)];
                next.data[static_cast<std::size_t>(y * nw + x)] = 0.25f * (v00 + v10 + v01 + v11);
            }
        }
        out.levels.push_back(std::move(next));
    }
}

std::size_t pyramidBytes(const SharedMipPyramid& p) noexcept {
    std::size_t sum = 0;
    for (const auto& l : p.levels) {
        sum += l.data.size() * sizeof(float);
    }
    return sum;
}

const BakedSurfaces& sharedBakedSurfaces() {
    static const auto* const kInstance = []() -> BakedSurfaces* {
        auto* b = new BakedSurfaces();
        constexpr int kDim = SurfaceSystem::kTileDim;
        constexpr std::size_t kCount = static_cast<std::size_t>(kDim * kDim);
        std::vector<float> bristol(kCount), watercolor(kCount), linen(kCount), charcoal(kCount), rough(kCount);

        for (int y = 0; y < kDim; ++y) {
            const double ny = static_cast<double>(y) / static_cast<double>(kDim);
            for (int x = 0; x < kDim; ++x) {
                const double nx = static_cast<double>(x) / static_cast<double>(kDim);
                const std::size_t idx = static_cast<std::size_t>(y * kDim + x);

                // 1. Bristol grano fino: diente sutil de alta frecuencia + fibra suave
                const float f1 = periodicNoise(nx * 32.0, ny * 32.0, 32);
                const float f2 = periodicNoise(nx * 64.0, ny * 64.0, 64);
                const float fRaw = 0.60f * f1 + 0.40f * f2;
                bristol[idx] = clamp01((fRaw - 0.5f) * 2.1f + 0.55f);

                // 2. Acuarela prensado frío: colinas y valles algodonosos marcados
                const float w1 = periodicNoise(nx * 16.0, ny * 16.0, 16);
                const float w2 = periodicNoise(nx * 32.0, ny * 32.0, 32);
                const float w3 = periodicNoise(nx * 64.0, ny * 64.0, 64);
                const float wRaw = 0.52f * w1 + 0.30f * w2 + 0.18f * w3;
                watercolor[idx] = clamp01((wRaw - 0.49f) * 2.75f + 0.50f);

                // 3. Lienzo lino: urdimbre y trama ortogonal definida + fibra natural
                const float warp = 0.5f + 0.5f * static_cast<float>(std::sin(nx * 32.0 * 2.0 * kPi));
                const float weft = 0.5f + 0.5f * static_cast<float>(std::sin(ny * 32.0 * 2.0 * kPi));
                const float weave = 0.58f * std::max(warp, weft) + 0.42f * (warp * weft);
                const float linenNoise = periodicNoise(nx * 48.0, ny * 48.0, 48);
                const float lRaw = 0.78f * weave + 0.22f * linenNoise;
                linen[idx] = clamp01((lRaw - 0.52f) * 2.35f + 0.50f);

                // 4. Papel verjurado carboncillo: líneas paralelas marcadas + grano cruzado
                const float laidLines = 0.5f + 0.5f * static_cast<float>(std::sin(ny * 24.0 * 2.0 * kPi));
                const float chainLines = 0.5f + 0.5f * static_cast<float>(std::sin(nx * 6.0 * 2.0 * kPi));
                const float tooth = periodicNoise(nx * 40.0, ny * 40.0, 40);
                const float cRaw = 0.50f * laidLines + 0.12f * chainLines + 0.38f * tooth;
                charcoal[idx] = clamp01((cRaw - 0.50f) * 2.55f + 0.50f);

                // 5. Papel rugoso mineral (Plan C): crestas agudas, valles profundos, multi-octava
                const float r1 = periodicNoise(nx * 12.0, ny * 12.0, 12);
                const float r2 = periodicNoise(nx * 24.0, ny * 24.0, 24);
                const float r3 = periodicNoise(nx * 56.0, ny * 56.0, 56);
                const float r4 = periodicNoise(nx * 96.0, ny * 96.0, 96);
                const float rRaw = 0.34f * r1 + 0.30f * r2 + 0.22f * r3 + 0.14f * r4;
                rough[idx] = clamp01((rRaw - 0.50f) * 3.25f + 0.50f);
            }
        }

        buildSharedPyramid(bristol, kDim, b->bristol);
        buildSharedPyramid(watercolor, kDim, b->watercolor);
        buildSharedPyramid(linen, kDim, b->linen);
        buildSharedPyramid(charcoal, kDim, b->charcoal);
        buildSharedPyramid(rough, kDim, b->rough);
        b->totalBytes = pyramidBytes(b->bristol) + pyramidBytes(b->watercolor) +
                        pyramidBytes(b->linen) + pyramidBytes(b->charcoal) +
                        pyramidBytes(b->rough);
        return b;
    }();
    return *kInstance;
}

float sampleSharedLevel(const SharedMipLevel& lvl, double sx, double sy) noexcept {
    const int w = lvl.width;
    const int h = lvl.height;
    int x0 = 0, y0 = 0;
    float fx = 0.0f, fy = 0.0f;
    wrapPeriodicDouble(sx, sy, w, h, x0, y0, fx, fy);
    const int x1 = (x0 + 1) % w;
    const int y1 = (y0 + 1) % h;

    const float v00 = lvl.data[static_cast<std::size_t>(y0 * w + x0)];
    const float v10 = lvl.data[static_cast<std::size_t>(y0 * w + x1)];
    const float v01 = lvl.data[static_cast<std::size_t>(y1 * w + x0)];
    const float v11 = lvl.data[static_cast<std::size_t>(y1 * w + x1)];

    const float a = v00 + (v10 - v00) * fx;
    const float b = v01 + (v11 - v01) * fx;
    return a + (b - a) * fy;
}

float sampleSharedTrilinear(const SharedMipPyramid& pyr, double sx, double sy, float lod) noexcept {
    if (pyr.levels.empty()) return 1.0f;
    if (lod <= 0.001f || pyr.levels.size() == 1) {
        return sampleSharedLevel(pyr.levels[0], sx, sy);
    }
    const float maxLod = static_cast<float>(pyr.levels.size() - 1);
    const float clod = std::clamp(lod, 0.0f, maxLod);
    const int i0 = static_cast<int>(std::floor(clod));
    const int i1 = std::min(static_cast<int>(pyr.levels.size() - 1), i0 + 1);
    const float t = clod - static_cast<float>(i0);

    const double div0 = static_cast<double>(1 << i0);
    const float s0 = sampleSharedLevel(pyr.levels[static_cast<std::size_t>(i0)], sx / div0, sy / div0);
    if (i0 == i1 || t <= 1e-4f) return s0;
    const double div1 = static_cast<double>(1 << i1);
    const float s1 = sampleSharedLevel(pyr.levels[static_cast<std::size_t>(i1)], sx / div1, sy / div1);
    return s0 + (s1 - s0) * t;
}

const SharedMipPyramid& sharedPyramidFor(PaperSurfaceType type) noexcept {
    const auto& s = sharedBakedSurfaces();
    switch (type) {
        case PaperSurfaceType::ColdPressWatercolor: return s.watercolor;
        case PaperSurfaceType::LinenCanvas: return s.linen;
        case PaperSurfaceType::CharcoalLaid: return s.charcoal;
        case PaperSurfaceType::RoughPaper: return s.rough;
        case PaperSurfaceType::FineBristol:
        default:
            return s.bristol;
    }
}

} // namespace

SurfacePhysicalProps defaultPhysicalProps(PaperSurfaceType type) noexcept {
    switch (type) {
        case PaperSurfaceType::None:
            return SurfacePhysicalProps{0.10, 0.20, 0.04};
        case PaperSurfaceType::FineBristol:
            return SurfacePhysicalProps{0.32, 0.36, 0.28};
        case PaperSurfaceType::ColdPressWatercolor:
            return SurfacePhysicalProps{0.82, 0.92, 0.72};
        case PaperSurfaceType::LinenCanvas:
            return SurfacePhysicalProps{0.62, 0.58, 0.76};
        case PaperSurfaceType::CharcoalLaid:
            return SurfacePhysicalProps{0.78, 0.64, 0.84};
        case PaperSurfaceType::RoughPaper:
            return SurfacePhysicalProps{0.85, 0.76, 0.92};
        case PaperSurfaceType::CustomTexture:
        default:
            return SurfacePhysicalProps{0.55, 0.55, 0.60};
    }
}

SurfaceSystem::SurfaceSystem() {
    (void)sharedBakedSurfaces();
}

std::size_t SurfaceSystem::sharedBuiltInBytes() noexcept {
    return sharedBakedSurfaces().totalBytes;
}

std::vector<float> SurfaceSystem::synthesizeSeamlessPeriodic(int w, int h, const std::vector<float>& src) {
    // Mezcla periódica cosenoidal con versión desplazada medio periodo para eliminar costuras de borde.
    std::vector<float> out(static_cast<std::size_t>(w * h), 0.5f);
    const int hx = w / 2;
    const int hy = h / 2;
    for (int y = 0; y < h; ++y) {
        const float wy = 0.5f - 0.5f * static_cast<float>(std::cos(2.0 * kPi * (static_cast<double>(y) + 0.5) / static_cast<double>(h)));
        const int syShift = (y + hy) % h;
        for (int x = 0; x < w; ++x) {
            const float wx = 0.5f - 0.5f * static_cast<float>(std::cos(2.0 * kPi * (static_cast<double>(x) + 0.5) / static_cast<double>(w)));
            const float wCenter = wx * wy;
            const int sxShift = (x + hx) % w;
            const float a = src[static_cast<std::size_t>(y * w + x)];
            const float b = src[static_cast<std::size_t>(syShift * w + sxShift)];
            out[static_cast<std::size_t>(y * w + x)] = clamp01(a * wCenter + b * (1.0f - wCenter));
        }
    }
    return out;
}

void SurfaceSystem::buildMipPyramid(const float* src, int w, int h, MipPyramid& out) {
    out.levels.clear();
    if (!src || w <= 0 || h <= 0) return;

    MipLevel lvl0{};
    lvl0.width = w;
    lvl0.height = h;
    lvl0.data.assign(src, src + static_cast<std::size_t>(w * h));
    out.levels.push_back(std::move(lvl0));

    while (out.levels.back().width > 8 && out.levels.back().height > 8) {
        const auto& prev = out.levels.back();
        const int nw = std::max(1, prev.width / 2);
        const int nh = std::max(1, prev.height / 2);
        MipLevel next{};
        next.width = nw;
        next.height = nh;
        next.data.assign(static_cast<std::size_t>(nw * nh), 0.0f);
        for (int y = 0; y < nh; ++y) {
            const int sy0 = y * 2;
            const int sy1 = (sy0 + 1) % prev.height;
            for (int x = 0; x < nw; ++x) {
                const int sx0 = x * 2;
                const int sx1 = (sx0 + 1) % prev.width;
                const float v00 = prev.data[static_cast<std::size_t>(sy0 * prev.width + sx0)];
                const float v10 = prev.data[static_cast<std::size_t>(sy0 * prev.width + sx1)];
                const float v01 = prev.data[static_cast<std::size_t>(sy1 * prev.width + sx0)];
                const float v11 = prev.data[static_cast<std::size_t>(sy1 * prev.width + sx1)];
                next.data[static_cast<std::size_t>(y * nw + x)] = 0.25f * (v00 + v10 + v01 + v11);
            }
        }
        out.levels.push_back(std::move(next));
        if (nw <= 1 || nh <= 1) break;
    }
}

float SurfaceSystem::samplePyramidLevel(const MipLevel& lvl, double sx, double sy) noexcept {
    const int w = lvl.width;
    const int h = lvl.height;
    int x0 = 0, y0 = 0;
    float fx = 0.0f, fy = 0.0f;
    wrapPeriodicDouble(sx, sy, w, h, x0, y0, fx, fy);
    const int x1 = (x0 + 1) % w;
    const int y1 = (y0 + 1) % h;

    const float v00 = lvl.data[static_cast<std::size_t>(y0 * w + x0)];
    const float v10 = lvl.data[static_cast<std::size_t>(y0 * w + x1)];
    const float v01 = lvl.data[static_cast<std::size_t>(y1 * w + x0)];
    const float v11 = lvl.data[static_cast<std::size_t>(y1 * w + x1)];

    const float a = v00 + (v10 - v00) * fx;
    const float b = v01 + (v11 - v01) * fx;
    return a + (b - a) * fy;
}

float SurfaceSystem::samplePyramidTrilinear(const MipPyramid& pyr, double sx, double sy, float lod) noexcept {
    if (pyr.empty()) return 1.0f;
    if (lod <= 0.001f || pyr.levels.size() == 1) {
        return samplePyramidLevel(pyr.levels[0], sx, sy);
    }
    const float maxLod = static_cast<float>(pyr.levels.size() - 1);
    const float clod = std::clamp(lod, 0.0f, maxLod);
    const int i0 = static_cast<int>(std::floor(clod));
    const int i1 = std::min(static_cast<int>(pyr.levels.size() - 1), i0 + 1);
    const float t = clod - static_cast<float>(i0);

    const double div0 = static_cast<double>(1 << i0);
    const float s0 = samplePyramidLevel(pyr.levels[static_cast<std::size_t>(i0)], sx / div0, sy / div0);
    if (i0 == i1 || t <= 1e-4f) return s0;
    const double div1 = static_cast<double>(1 << i1);
    const float s1 = samplePyramidLevel(pyr.levels[static_cast<std::size_t>(i1)], sx / div1, sy / div1);
    return s0 + (s1 - s0) * t;
}

namespace {

struct CustomPyramidKey {
    std::uint64_t hash = 0;
    int width = 0;
    int height = 0;
    bool operator==(const CustomPyramidKey& o) const noexcept {
        return hash == o.hash && width == o.width && height == o.height;
    }
};

struct CustomPyramidKeyHash {
    std::size_t operator()(const CustomPyramidKey& k) const noexcept {
        std::uint64_t h = k.hash;
        h ^= static_cast<std::uint64_t>(k.width) * 2654435761ULL;
        h ^= static_cast<std::uint64_t>(k.height) * 2246822519ULL;
        return static_cast<std::size_t>(h);
    }
};

} // namespace

bool SurfaceSystem::setCustomTexture(int width,
                                     int height,
                                     const std::vector<float>& grayscale01,
                                     const std::string& name,
                                     bool makeSeamless,
                                     bool approximatedFromRgb) {
    if (width < 4 || height < 4 || width > 2048 || height > 2048) {
        return false;
    }
    const std::size_t expected = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (grayscale01.size() < expected) {
        return false;
    }

    std::vector<float> clamped(expected);
    for (std::size_t i = 0; i < expected; ++i) {
        clamped[i] = clamp01(grayscale01[i]);
    }
    if (makeSeamless) {
        clamped = synthesizeSeamlessPeriodic(width, height, clamped);
    }

    const std::uint64_t hash = fnv1a64(reinterpret_cast<const std::uint8_t*>(clamped.data()),
                                       expected * sizeof(float));
    const CustomPyramidKey cacheKey{hash, width, height};

    static std::mutex s_cacheMutex;
    static std::unordered_map<CustomPyramidKey, std::weak_ptr<const MipPyramid>, CustomPyramidKeyHash> s_cache;

    std::shared_ptr<const MipPyramid> sharedPyr;
    {
        std::lock_guard<std::mutex> lock(s_cacheMutex);
        auto it = s_cache.find(cacheKey);
        if (it != s_cache.end()) {
            sharedPyr = it->second.lock();
        }
        if (!sharedPyr) {
            auto created = std::make_shared<MipPyramid>();
            buildMipPyramid(clamped.data(), width, height, *created);
            sharedPyr = std::move(created);
            s_cache[cacheKey] = sharedPyr;
            // Limpieza oportunista de entradas expiradas
            for (auto cit = s_cache.begin(); cit != s_cache.end();) {
                if (cit->second.expired()) {
                    cit = s_cache.erase(cit);
                } else {
                    ++cit;
                }
            }
        }
    }

    m_customWidth = width;
    m_customHeight = height;
    m_customName = name.empty() ? "CustomSurface" : name;
    m_customApproximatedFromRgb = approximatedFromRgb;
    m_customPyramid = std::move(sharedPyr);
    return true;
}

bool SurfaceSystem::importCustomTextureFromRgba8(int width,
                                              int height,
                                              const std::uint8_t* rgba,
                                              const std::string& name,
                                              bool makeSeamless,
                                              bool* outApproximatedFromRgb) {
    if (!rgba || width < 4 || height < 4 || width > 2048 || height > 2048) {
        if (outApproximatedFromRgb) *outApproximatedFromRgb = false;
        return false;
    }

    const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    std::vector<float> gray(count, 0.5f);
    std::size_t chromaticPixels = 0;

    for (std::size_t i = 0; i < count; ++i) {
        const std::uint8_t r = rgba[i * 4ULL + 0];
        const std::uint8_t g = rgba[i * 4ULL + 1];
        const std::uint8_t b = rgba[i * 4ULL + 2];
        const float a = static_cast<float>(rgba[i * 4ULL + 3]) * (1.0f / 255.0f);

        const int maxDiff = std::max({std::abs(static_cast<int>(r) - static_cast<int>(g)),
                                      std::abs(static_cast<int>(g) - static_cast<int>(b)),
                                      std::abs(static_cast<int>(r) - static_cast<int>(b))});
        if (maxDiff > 4 && a > 0.05f) {
            ++chromaticPixels;
        }

        const float luma = (0.2126f * static_cast<float>(r) +
                            0.7152f * static_cast<float>(g) +
                            0.0722f * static_cast<float>(b)) * (1.0f / 255.0f);
        gray[i] = clamp01(0.5f * (1.0f - a) + luma * a);
    }

    const bool approxRgb = (chromaticPixels * 100ULL > count);
    if (outApproximatedFromRgb) {
        *outApproximatedFromRgb = approxRgb;
    }
    return setCustomTexture(width, height, gray, name, makeSeamless, approxRgb);
}

void SurfaceSystem::clearCustomTexture() noexcept {
    m_customWidth = 0;
    m_customHeight = 0;
    m_customName.clear();
    m_customApproximatedFromRgb = false;
    m_customPyramid.reset();
}

bool SurfaceSystem::hasCustomTexture() const noexcept {
    return m_customPyramid && !m_customPyramid->empty() && m_customWidth > 0 && m_customHeight > 0;
}

const std::vector<float>& SurfaceSystem::customTexturePixels() const noexcept {
    static const std::vector<float> kEmpty;
    if (!m_customPyramid || m_customPyramid->levels.empty()) {
        return kEmpty;
    }
    return m_customPyramid->levels[0].data;
}

std::size_t SurfaceSystem::allocatedCustomBytes() const noexcept {
    if (!m_customPyramid) return 0;
    std::size_t sum = 0;
    for (const auto& l : m_customPyramid->levels) {
        sum += l.data.size() * sizeof(float);
    }
    return sum;
}

const SurfaceSystem::MipPyramid* SurfaceSystem::pyramidFor(PaperSurfaceType type) const noexcept {
    if (type == PaperSurfaceType::CustomTexture && hasCustomTexture()) {
        return m_customPyramid.get();
    }
    return nullptr;
}

float SurfaceSystem::sampleHeight(PaperSurfaceType type, double docX, double docY, double scale) const noexcept {
    if (type == PaperSurfaceType::None) return 1.0f;
    SurfaceParams p{};
    p.type = type;
    p.scale = scale;
    return sampleHeight(p, docX, docY, 1.0, 1.0);
}

float SurfaceSystem::sampleHeight(const SurfaceParams& params,
                                  double docX,
                                  double docY,
                                  double extraScale,
                                  double viewZoom) const noexcept {
    if (params.type == PaperSurfaceType::None) return 1.0f;

    const double totalScale = std::clamp(params.scale * extraScale, 0.1, 8.0);
    const double invScale = 1.0 / totalScale;

    double lx = docX - params.offsetX;
    double ly = docY - params.offsetY;
    if (std::abs(params.rotationDeg) > 1e-4) {
        const double rad = -params.rotationDeg * kPi / 180.0;
        const double c = std::cos(rad);
        const double s = std::sin(rad);
        const double rx = lx * c - ly * s;
        const double ry = lx * s + ly * c;
        lx = rx;
        ly = ry;
    }

    const double sx = lx * invScale;
    const double sy = ly * invScale;

    // Selección de LOD cuando la textura se comprime (escala < 1 o zoom reducido): evita aliasing/moiré.
    const double effZoom = std::max(0.05, viewZoom);
    const double texelsPerScreenPx = invScale / effZoom;
    const float lod = (texelsPerScreenPx > 1.0)
        ? static_cast<float>(std::log2(texelsPerScreenPx))
        : 0.0f;

    float h = 1.0f;
    if (params.type == PaperSurfaceType::CustomTexture) {
        if (!hasCustomTexture()) {
            h = sampleSharedTrilinear(sharedPyramidFor(PaperSurfaceType::FineBristol), sx, sy, lod);
        } else {
            h = samplePyramidTrilinear(*m_customPyramid, sx, sy, lod);
        }
    } else {
        h = sampleSharedTrilinear(sharedPyramidFor(params.type), sx, sy, lod);
    }

    return params.invert ? (1.0f - h) : h;
}

float SurfaceSystem::sampleCalibratedHeight(const SurfaceParams& params,
                                            double docX,
                                            double docY,
                                            double extraScale,
                                            double viewZoom) const noexcept {
    if (params.type == PaperSurfaceType::None) return 1.0f;
    const float raw = sampleHeight(params, docX, docY, extraScale, viewZoom);
    return calibrateHeight(raw, params.contrast, params.brightness);
}

void SurfaceSystem::sampleGradient(const SurfaceParams& params,
                                   double docX,
                                   double docY,
                                   double extraScale,
                                   float& outGx,
                                   float& outGy,
                                   float& outSlope) const noexcept {
    if (params.type == PaperSurfaceType::None) {
        outGx = 0.0f;
        outGy = 0.0f;
        outSlope = 0.0f;
        return;
    }
    const double step = std::max(0.5, std::min(2.0, params.scale * extraScale));
    const float hL = sampleCalibratedHeight(params, docX - step, docY, extraScale, 1.0);
    const float hR = sampleCalibratedHeight(params, docX + step, docY, extraScale, 1.0);
    const float hU = sampleCalibratedHeight(params, docX, docY - step, extraScale, 1.0);
    const float hD = sampleCalibratedHeight(params, docX, docY + step, extraScale, 1.0);
    outGx = (hR - hL) * 0.5f;
    outGy = (hD - hU) * 0.5f;
    outSlope = std::hypot(outGx, outGy);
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
        const float granulation = clamp01((1.0f - height) * 0.45f + height * 0.75f);
        const float cutoff = (1.0f - rawMask) * 0.76f;
        const float edgeTooth = clamp01((height - cutoff) * 1.9f + rawMask * 0.25f);
        const float wetFactor = edgeTooth * (0.78f + 0.22f * granulation);
        const float leak = clamp01(1.0f - strength * 1.15f);
        return clamp01(rawMask * (leak + (1.0f - leak) * wetFactor));
    }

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
    SurfaceParams p{};
    p.type = type;
    p.scale = scale;
    p.contrast = contrast;
    p.brightness = brightness;
    return applySubtlePaperGrain(p, docX, docY, baseColor, visualStrength);
}

ColorRGBA8 SurfaceSystem::applySubtlePaperGrain(const SurfaceParams& params,
                                                int docX,
                                                int docY,
                                                ColorRGBA8 baseColor,
                                                double visualStrength) const noexcept {
    if (params.type == PaperSurfaceType::None || visualStrength <= 0.001) {
        return baseColor;
    }
    const float h = sampleCalibratedHeight(params, static_cast<double>(docX), static_cast<double>(docY));
    const double step = std::max(0.5, params.scale);
    const float hDiag = sampleCalibratedHeight(
        params, static_cast<double>(docX) - step, static_cast<double>(docY) - step);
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

ColorRGBA8 SurfaceSystem::applyVisualPaperTexture(const SurfaceParams& physicalParams,
                                                  const VisualPaperParams& visualParams,
                                                  int docX,
                                                  int docY,
                                                  ColorRGBA8 baseColor) const noexcept {
    if (!visualParams.enabled || visualParams.strength <= 0.001) {
        return baseColor;
    }
    SurfaceParams effective{};
    if (visualParams.usePhysicalPattern) {
        if (physicalParams.type == PaperSurfaceType::None) {
            return baseColor;
        }
        effective.type = physicalParams.type;
    } else {
        if (visualParams.type == PaperSurfaceType::None) {
            return baseColor;
        }
        effective.type = visualParams.type;
    }
    effective.scale = std::clamp(visualParams.scale, 0.1, 8.0);
    effective.rotationDeg = visualParams.rotationDeg;
    effective.offsetX = visualParams.offsetX;
    effective.offsetY = visualParams.offsetY;
    effective.contrast = std::clamp(visualParams.contrast, 0.25, 2.5);
    effective.brightness = std::clamp(visualParams.brightness, -0.5, 0.5);
    effective.invert = visualParams.invert;
    effective.strength = 1.0;

    return applySubtlePaperGrain(effective,
                                 docX,
                                 docY,
                                 baseColor,
                                 std::clamp(visualParams.strength, 0.0, 0.45));
}

} // namespace studio
