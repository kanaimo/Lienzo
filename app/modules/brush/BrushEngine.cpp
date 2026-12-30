#include "BrushEngine.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace studio {

namespace {

constexpr double kPi = 3.14159265358979323846;

inline float clamp01(float v) noexcept {
    return std::max(0.0f, std::min(1.0f, v));
}

inline double clamp01(double v) noexcept {
    return std::max(0.0, std::min(1.0, v));
}

inline std::uint32_t hash2D(int x, int y) noexcept {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u +
                      static_cast<std::uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float valueNoise2D(float x, float y) noexcept {
    const int ix = static_cast<int>(std::floor(x));
    const int iy = static_cast<int>(std::floor(y));
    const float fx = x - static_cast<float>(ix);
    const float fy = y - static_cast<float>(iy);
    const float sx = fx * fx * (3.0f - 2.0f * fx);
    const float sy = fy * fy * (3.0f - 2.0f * fy);

    const float v00 = static_cast<float>(hash2D(ix, iy) & 0xFFFFu) / 65535.0f;
    const float v10 = static_cast<float>(hash2D(ix + 1, iy) & 0xFFFFu) / 65535.0f;
    const float v01 = static_cast<float>(hash2D(ix, iy + 1) & 0xFFFFu) / 65535.0f;
    const float v11 = static_cast<float>(hash2D(ix + 1, iy + 1) & 0xFFFFu) / 65535.0f;

    const float a = v00 + (v10 - v00) * sx;
    const float b = v01 + (v11 - v01) * sx;
    return a + (b - a) * sy;
}

inline double nowUs() noexcept {
    return static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count()) / 1000.0;
}

} // namespace

BrushEngine::BrushEngine() {
    bakeTipBitmaps();
    setPreset(defaultPresets().front());
}

void BrushEngine::bakeTipBitmaps() {
    for (int y = 0; y < kTipBitmapDim; ++y) {
        for (int x = 0; x < kTipBitmapDim; ++x) {
            const float nx = (static_cast<float>(x) + 0.5f) / static_cast<float>(kTipBitmapDim) * 2.0f - 1.0f;
            const float ny = (static_cast<float>(y) + 0.5f) / static_cast<float>(kTipBitmapDim) * 2.0f - 1.0f;
            const float r = std::hypot(nx, ny);
            const std::size_t idx = static_cast<std::size_t>(y * kTipBitmapDim + x);

            if (r >= 1.0f) {
                m_graphiteTip[idx] = 0.0f;
                m_bristleTip[idx] = 0.0f;
                m_charcoalTip[idx] = 0.0f;
                m_chalkTip[idx] = 0.0f;
                continue;
            }

            const float n1 = valueNoise2D(static_cast<float>(x) * 0.35f, static_cast<float>(y) * 0.35f);
            const float n2 = valueNoise2D(static_cast<float>(x) * 0.85f + 13.0f, static_cast<float>(y) * 0.85f + 7.0f);
            const float n3 = valueNoise2D(static_cast<float>(x) * 1.45f + 41.0f, static_cast<float>(y) * 1.45f + 29.0f);

            const float edge = clamp01((1.0f - r) * 2.2f);
            m_graphiteTip[idx] = clamp01(edge * (0.45f + 0.55f * (0.65f * n1 + 0.35f * n2)));

            // Cerdas múltiples estilo pincel plano óleo/acrílico
            const float angle = std::atan2(ny, nx);
            const float strandA = 0.5f + 0.5f * std::sin(ny * 14.0f + n1 * 4.0f);
            const float strandB = 0.5f + 0.5f * std::sin(angle * 9.0f + n2 * 3.5f);
            const float radial = clamp01(1.0f - r * r);
            m_bristleTip[idx] = clamp01(radial * (0.35f + 0.45f * strandA + 0.20f * strandB));

            // Carboncillo poroso con borde quebrado orgánico
            const float roughEdge = clamp01((1.0f - r) * 1.7f - (1.0f - n2) * 0.28f);
            const float pore = clamp01(0.25f + 0.50f * n2 + 0.35f * n3);
            m_charcoalTip[idx] = clamp01(roughEdge * pore);

            // Tiza / Crayón pastel: micro-grumos minerales marcados y borde seco quebradizo
            const float chalkBody = clamp01((1.0f - r * 0.92f) * 1.45f - (1.0f - n1) * 0.22f);
            const float chalkCrumb = clamp01((0.40f * n2 + 0.60f * n3 - 0.18f) * 1.55f);
            m_chalkTip[idx] = clamp01(chalkBody * chalkCrumb);
        }
    }
    buildMipPyramid(m_graphiteTip.data(), kTipBitmapDim, kTipBitmapDim, m_graphiteMips);
    buildMipPyramid(m_bristleTip.data(), kTipBitmapDim, kTipBitmapDim, m_bristleMips);
    buildMipPyramid(m_charcoalTip.data(), kTipBitmapDim, kTipBitmapDim, m_charcoalMips);
    buildMipPyramid(m_chalkTip.data(), kTipBitmapDim, kTipBitmapDim, m_chalkMips);
}

void BrushEngine::buildMipPyramid(const float* src, int w, int h, TipMipPyramid& out) {
    out.clear();
    if (!src || w <= 0 || h <= 0) return;

    TipMipLevel lvl0{};
    lvl0.width = w;
    lvl0.height = h;
    lvl0.alpha.assign(src, src + static_cast<std::size_t>(w * h));
    out.levels.push_back(std::move(lvl0));

    while (out.levels.back().width > 8 || out.levels.back().height > 8) {
        const auto& prev = out.levels.back();
        const int nw = std::max(1, prev.width / 2);
        const int nh = std::max(1, prev.height / 2);
        TipMipLevel next{};
        next.width = nw;
        next.height = nh;
        next.alpha.assign(static_cast<std::size_t>(nw * nh), 0.0f);

        for (int y = 0; y < nh; ++y) {
            const int sy0 = y * 2;
            const int sy1 = std::min(prev.height - 1, sy0 + 1);
            for (int x = 0; x < nw; ++x) {
                const int sx0 = x * 2;
                const int sx1 = std::min(prev.width - 1, sx0 + 1);
                const float v00 = prev.alpha[static_cast<std::size_t>(sy0 * prev.width + sx0)];
                const float v10 = prev.alpha[static_cast<std::size_t>(sy0 * prev.width + sx1)];
                const float v01 = prev.alpha[static_cast<std::size_t>(sy1 * prev.width + sx0)];
                const float v11 = prev.alpha[static_cast<std::size_t>(sy1 * prev.width + sx1)];
                next.alpha[static_cast<std::size_t>(y * nw + x)] = 0.25f * (v00 + v10 + v01 + v11);
            }
        }
        out.levels.push_back(std::move(next));
        if (nw <= 1 && nh <= 1) break;
    }
}

float BrushEngine::sampleMipPyramid(const TipMipPyramid& pyr,
                                    float u,
                                    float v,
                                    float renderWidthPx,
                                    float renderHeightPx,
                                    bool flipX,
                                    bool flipY) noexcept {
    if (pyr.empty()) return 0.0f;
    if (flipX) u = -u;
    if (flipY) v = -v;

    auto sampleLevel = [](const TipMipLevel& lvl, float lu, float lv) noexcept -> float {
        const int cw = lvl.width;
        const int ch = lvl.height;
        const float fx = (lu + 1.0f) * 0.5f * static_cast<float>(cw) - 0.5f;
        const float fy = (lv + 1.0f) * 0.5f * static_cast<float>(ch) - 0.5f;
        if (fx <= -1.0f || fy <= -1.0f || fx >= static_cast<float>(cw) || fy >= static_cast<float>(ch)) {
            return 0.0f;
        }
        const int x0 = static_cast<int>(std::floor(fx));
        const int y0 = static_cast<int>(std::floor(fy));
        const float tx = fx - static_cast<float>(x0);
        const float ty = fy - static_cast<float>(y0);
        auto fetch = [&](int x, int y) noexcept -> float {
            if (x < 0 || y < 0 || x >= cw || y >= ch) return 0.0f;
            return lvl.alpha[static_cast<std::size_t>(y * cw + x)];
        };
        const float v00 = fetch(x0, y0);
        const float v10 = fetch(x0 + 1, y0);
        const float v01 = fetch(x0, y0 + 1);
        const float v11 = fetch(x0 + 1, y0 + 1);
        const float a = v00 + (v10 - v00) * tx;
        const float b = v01 + (v11 - v01) * tx;
        return clamp01(a + (b - a) * ty);
    };

    if (pyr.levels.size() <= 1 || (renderWidthPx <= 0.0f && renderHeightPx <= 0.0f)) {
        return sampleLevel(pyr.levels[0], u, v);
    }

    const auto& base = pyr.levels[0];
    const float sx = (renderWidthPx > 0.0f) ? (static_cast<float>(base.width) / std::max(1.0f, renderWidthPx)) : 1.0f;
    const float sy = (renderHeightPx > 0.0f) ? (static_cast<float>(base.height) / std::max(1.0f, renderHeightPx)) : 1.0f;
    const float scale = std::max(sx, sy);
    if (scale <= 1.0f) {
        return sampleLevel(base, u, v);
    }

    const float maxLod = static_cast<float>(pyr.levels.size() - 1);
    const float lod = std::clamp(std::log2(scale), 0.0f, maxLod);
    const int i0 = static_cast<int>(std::floor(lod));
    const int i1 = std::min(static_cast<int>(pyr.levels.size() - 1), i0 + 1);
    const float t = lod - static_cast<float>(i0);
    const float s0 = sampleLevel(pyr.levels[static_cast<std::size_t>(i0)], u, v);
    if (i0 == i1 || t <= 1e-4f) return s0;
    const float s1 = sampleLevel(pyr.levels[static_cast<std::size_t>(i1)], u, v);
    return clamp01(s0 + (s1 - s0) * t);
}

void BrushEngine::rebuildCustomTipMips() {
    if (m_preset.customTipWidth > 0 &&
        m_preset.customTipHeight > 0 &&
        m_preset.customTipAlpha.size() >= static_cast<std::size_t>(m_preset.customTipWidth * m_preset.customTipHeight)) {
        buildMipPyramid(m_preset.customTipAlpha.data(),
                        m_preset.customTipWidth,
                        m_preset.customTipHeight,
                        m_customTipMips);
    } else {
        m_customTipMips.clear();
    }

    if (m_preset.dualTipWidth > 0 &&
        m_preset.dualTipHeight > 0 &&
        m_preset.dualTipAlpha.size() >= static_cast<std::size_t>(m_preset.dualTipWidth * m_preset.dualTipHeight)) {
        buildMipPyramid(m_preset.dualTipAlpha.data(),
                        m_preset.dualTipWidth,
                        m_preset.dualTipHeight,
                        m_dualTipMips);
    } else {
        m_dualTipMips.clear();
    }
}

void BrushEngine::rebuildRadialLut(float hardness) {
    const float h = clamp01(hardness);
    if (std::abs(h - m_lutHardness) < 1e-4f) {
        return;
    }
    m_lutHardness = h;
    for (int i = 0; i < kRadialLutSize; ++i) {
        const float rSq = static_cast<float>(i) / static_cast<float>(kRadialLutSize - 1);
        const float r = std::sqrt(rSq);
        if (r >= 1.0f) {
            m_radialLut[static_cast<std::size_t>(i)] = 0.0f;
        } else if (r <= h) {
            m_radialLut[static_cast<std::size_t>(i)] = 1.0f;
        } else {
            const float t = (1.0f - r) / std::max(1e-4f, 1.0f - h);
            m_radialLut[static_cast<std::size_t>(i)] = t * t * (3.0f - 2.0f * t);
        }
    }
}

std::vector<BrushPreset> BrushEngine::defaultPresets() {
    std::vector<BrushPreset> presets;

    // 1. Entintado G-Pen (nítido, sensible a presión, mínima absorción de papel)
    {
        BrushPreset p{};
        p.id = "inking_gpen";
        p.name = "Entintado G-Pen";
        p.category = "Entintado";
        p.family = BrushFamily::Inking;
        p.baseSizePx = 14.0;
        p.opacity = 1.0;
        p.flow = 1.0;
        p.spacingRatio = 0.07;
        p.hardness = 0.92;
        p.aspectRatio = 1.0;
        p.tipKind = TipKind::ProceduralCircle;
        p.hasPaperGrain = false;
        p.canvasAbsorption = 0.22;
        p.surfaceConfig.materialId = "ink";
        p.surfaceConfig.interactionMode = SurfaceInteractionMode::EdgesOnly;
        p.surfaceConfig.supportInfluence = 0.65;
        p.pressureToSize = {true, 0.0, 1.0, 1.40, 0.10, 1.0, false};
        p.pressureToOpacity = {false, 0.0, 1.0, 1.0, 1.0, 1.0, false};
        p.pressureToFlow = {false, 0.0, 1.0, 1.0, 1.0, 1.0, false};
        p.color = {20, 24, 32, 255};
        presets.push_back(p);
    }

    // 2. Lápiz Grafito 2B (textura propia de grafito + fuerte reacción al papel + tilt)
    {
        BrushPreset p{};
        p.id = "pencil_2b";
        p.name = "Lápiz Grafito 2B";
        p.category = "Secos";
        p.family = BrushFamily::TexturedPencil;
        p.baseSizePx = 18.0;
        p.opacity = 0.88;
        p.flow = 0.56;
        p.spacingRatio = 0.13;
        p.hardness = 0.58;
        p.aspectRatio = 0.88;
        p.tipKind = TipKind::BitmapGraphite;
        p.hasPaperGrain = true;
        p.canvasAbsorption = 1.08;
        p.grainScale = 0.70;
        p.grainStrength = 0.62;
        p.tipGrainStrength = 0.42;
        p.tipGrainScale = 0.75;
        p.tipGrainContrast = 1.25;
        p.scatterRatio = 0.03;
        p.rotationJitter = 0.12;
        p.tiltToAspect = 0.55;
        p.tiltToAngle = 0.85;
        p.pressureToSize = {true, 0.0, 1.0, 1.0, 0.42, 1.0, false};
        p.pressureToOpacity = {false, 0.0, 1.0, 1.0, 1.0, 1.0, false};
        p.pressureToFlow = {true, 0.0, 1.0, 1.15, 0.14, 1.0, false};
        p.tiltToSize = {true, 0.0, 65.0, 1.0, 1.0, 1.90, false};
        p.color = {42, 46, 54, 255};
        presets.push_back(p);
    }

    // 3. Tiza Pastel (textura mineral propia + absorción intensa de valles y crestas)
    {
        BrushPreset p{};
        p.id = "chalk_pastel";
        p.name = "Tiza Pastel";
        p.category = "Secos";
        p.family = BrushFamily::Charcoal;
        p.baseSizePx = 32.0;
        p.opacity = 0.92;
        p.flow = 0.52;
        p.spacingRatio = 0.15;
        p.hardness = 0.42;
        p.aspectRatio = 0.78;
        p.tipKind = TipKind::BitmapChalk;
        p.hasPaperGrain = true;
        p.canvasAbsorption = 1.22;
        p.grainScale = 0.95;
        p.grainStrength = 0.76;
        p.tipGrainStrength = 0.68;
        p.tipGrainScale = 0.90;
        p.tipGrainContrast = 1.40;
        p.scatterRatio = 0.07;
        p.rotationJitter = 0.35;
        p.sizeJitter = 0.08;
        p.tiltToAspect = 0.50;
        p.tiltToAngle = 0.70;
        p.pressureToSize = {true, 0.0, 1.0, 1.05, 0.45, 1.0, false};
        p.pressureToFlow = {true, 0.0, 1.0, 1.15, 0.22, 1.0, false};
        p.tiltToSize = {true, 0.0, 65.0, 1.0, 1.0, 1.70, false};
        p.color = {216, 108, 72, 255};
        presets.push_back(p);
    }

    // 4. Crayón Cera (cera granulada + resistencia en poros del lienzo)
    {
        BrushPreset p{};
        p.id = "wax_crayon";
        p.name = "Crayón Cera";
        p.category = "Secos";
        p.family = BrushFamily::TexturedPencil;
        p.baseSizePx = 24.0;
        p.opacity = 0.94;
        p.flow = 0.64;
        p.spacingRatio = 0.14;
        p.hardness = 0.65;
        p.aspectRatio = 0.86;
        p.tipKind = TipKind::BitmapChalk;
        p.hasPaperGrain = true;
        p.canvasAbsorption = 1.15;
        p.grainScale = 0.85;
        p.grainStrength = 0.72;
        p.tipGrainStrength = 0.62;
        p.tipGrainScale = 0.70;
        p.tipGrainContrast = 1.55;
        p.scatterRatio = 0.04;
        p.rotationJitter = 0.22;
        p.tiltToAspect = 0.45;
        p.tiltToAngle = 0.60;
        p.pressureToSize = {true, 0.0, 1.0, 0.95, 0.52, 1.0, false};
        p.pressureToFlow = {true, 0.0, 1.0, 1.10, 0.24, 1.0, false};
        p.color = {48, 92, 178, 255};
        presets.push_back(p);
    }

    // 5. Carboncillo con Grano (poroso, dispersión orgánica, fuerte lectura del papel)
    {
        BrushPreset p{};
        p.id = "charcoal_grain";
        p.name = "Carboncillo Grano";
        p.category = "Secos";
        p.family = BrushFamily::Charcoal;
        p.baseSizePx = 28.0;
        p.opacity = 0.90;
        p.flow = 0.48;
        p.spacingRatio = 0.16;
        p.hardness = 0.35;
        p.aspectRatio = 0.72;
        p.angleDeg = 18.0;
        p.tipKind = TipKind::BitmapCharcoal;
        p.hasPaperGrain = true;
        p.canvasAbsorption = 1.18;
        p.grainScale = 0.90;
        p.grainStrength = 0.78;
        p.tipGrainStrength = 0.54;
        p.tipGrainScale = 0.95;
        p.tipGrainContrast = 1.30;
        p.scatterRatio = 0.08;
        p.rotationJitter = 0.45;
        p.sizeJitter = 0.10;
        p.tiltToAspect = 0.45;
        p.tiltToAngle = 0.60;
        p.pressureToSize = {true, 0.0, 1.0, 1.0, 0.48, 1.0, false};
        p.pressureToFlow = {true, 0.0, 1.0, 1.2, 0.18, 1.0, false};
        p.tiltToSize = {true, 0.0, 65.0, 1.0, 1.0, 1.65, false};
        p.color = {32, 30, 34, 255};
        presets.push_back(p);
    }

    // 6. Pluma Caligráfica / Cincel (elipse rotada tipo caligrafía)
    {
        BrushPreset p{};
        p.id = "calligraphy_chisel";
        p.name = "Pluma Caligráfica";
        p.category = "Entintado";
        p.family = BrushFamily::Calligraphic;
        p.baseSizePx = 24.0;
        p.opacity = 1.0;
        p.flow = 0.95;
        p.spacingRatio = 0.06;
        p.hardness = 0.90;
        p.aspectRatio = 0.28;
        p.angleDeg = -32.0;
        p.followStrokeDirection = false;
        p.tipKind = TipKind::ProceduralEllipse;
        p.hasPaperGrain = false;
        p.canvasAbsorption = 0.24;
        p.surfaceConfig.materialId = "ink";
        p.surfaceConfig.interactionMode = SurfaceInteractionMode::EdgesOnly;
        p.surfaceConfig.supportInfluence = 0.60;
        p.pressureToSize = {true, 0.0, 1.0, 1.15, 0.35, 1.0, false};
        p.color = {24, 28, 36, 255};
        presets.push_back(p);
    }

    // 7. Aerógrafo Suave (LUT radial ultra limpio, ignora el soporte del papel por defecto)
    {
        BrushPreset p{};
        p.id = "airbrush_soft";
        p.name = "Aerógrafo Suave";
        p.category = "Húmedos";
        p.family = BrushFamily::Airbrush;
        p.baseSizePx = 76.0;
        p.opacity = 0.90;
        p.flow = 0.14;
        p.spacingRatio = 0.12;
        p.hardness = 0.05;
        p.aspectRatio = 1.0;
        p.tipKind = TipKind::ProceduralCircle;
        p.hasPaperGrain = false;
        p.canvasAbsorption = 0.0;
        p.surfaceConfig.documentSupport = DocumentSupportMode::IgnoreDocument;
        p.surfaceConfig.interactionMode = SurfaceInteractionMode::Ignore;
        p.surfaceConfig.supportInfluence = 0.0;
        p.wetDilution = 0.20;
        p.pressureToSize = {true, 0.0, 1.0, 1.0, 0.55, 1.0, false};
        p.pressureToOpacity = {false, 0.0, 1.0, 1.0, 1.0, 1.0, false};
        p.pressureToFlow = {true, 0.0, 1.0, 1.25, 0.10, 1.0, false};
        p.color = {35, 108, 200, 255};
        presets.push_back(p);
    }

    // 8. Pincel Óleo / Mezcla (cerdas + arrastre suave + deposición modulada por soporte)
    {
        BrushPreset p{};
        p.id = "smudge_blend";
        p.name = "Pincel Óleo Mezcla";
        p.category = "Húmedos";
        p.family = BrushFamily::SmudgeMix;
        p.baseSizePx = 42.0;
        p.opacity = 0.96;
        p.flow = 0.68;
        p.spacingRatio = 0.12;
        p.hardness = 0.50;
        p.aspectRatio = 0.78;
        p.followStrokeDirection = true;
        p.directionSmooth = 0.25;
        p.tipKind = TipKind::BitmapBristle;
        p.hasPaperGrain = true;
        p.canvasAbsorption = 0.78;
        p.surfaceConfig.materialId = "bristle";
        p.surfaceConfig.interactionMode = SurfaceInteractionMode::DepositionOnly;
        p.surfaceConfig.supportInfluence = 0.72;
        p.grainScale = 0.80;
        p.grainStrength = 0.30;
        p.tipGrainStrength = 0.15;
        p.smudgeLength = 0.76;
        p.colorRate = 0.22;
        p.wetDilution = 0.35;
        p.pressureToSize = {true, 0.0, 1.0, 1.0, 0.50, 1.0, false};
        p.pressureToFlow = {true, 0.0, 1.0, 1.0, 0.25, 1.0, false};
        p.color = {215, 76, 60, 255};
        presets.push_back(p);
    }

    return presets;
}

BackendCapabilities BrushEngine::nativeRasterCapabilities() noexcept {
    BackendCapabilities caps{};
    caps.backendId = "NativeRasterV3";
    caps.supportsCustomBitmapTip = true;
    caps.supportsProceduralTip = true;
    caps.supportsDualBrush = true;
    caps.supportsRgbaTips = false;
    caps.supportsTipSequences = false;
    caps.supportsSurfaceIgnorePolicy = true;
    caps.supportsStampAnchoredTexture = true;
    caps.supportsMaterialPhysics = true;

    const DynamicSensor supportedSensors[] = {
        DynamicSensor::Constant,
        DynamicSensor::Unavailable,
        DynamicSensor::Pressure,
        DynamicSensor::Velocity,
        DynamicSensor::StrokeDirection,
        DynamicSensor::TiltX,
        DynamicSensor::TiltY,
        DynamicSensor::TiltMagnitude,
        DynamicSensor::Azimuth,
        DynamicSensor::PenRotation,
        DynamicSensor::DistanceTraveled,
        DynamicSensor::ElapsedTime,
        DynamicSensor::Random,
        DynamicSensor::Fade
    };
    for (DynamicSensor s : supportedSensors) {
        caps.sensorMask |= (1u << static_cast<unsigned>(s));
    }

    const DynamicTarget supportedTargets[] = {
        DynamicTarget::Size,
        DynamicTarget::Opacity,
        DynamicTarget::Flow,
        DynamicTarget::Angle,
        DynamicTarget::Roundness,
        DynamicTarget::Spacing,
        DynamicTarget::Scatter,
        DynamicTarget::TextureStrength,
        DynamicTarget::TextureDepth
    };
    for (DynamicTarget t : supportedTargets) {
        caps.targetMask |= (1u << static_cast<unsigned>(t));
    }
    return caps;
}

PresetCompatibilityReport BrushEngine::buildCompatibilityReport(
    const BrushPreset& preset,
    const InputCapabilities& caps) {
    const BackendCapabilities backend = nativeRasterCapabilities();
    PresetCompatibilityReport r{};
    r.presetId = preset.id;
    r.presetName = preset.name;
    r.sourceFormat = preset.provenance.sourceFormat.empty() ? "Native" : preset.provenance.sourceFormat;
    r.backendType = backend.backendId;

    auto pushEntry = [&](const std::string& key,
                         ParamStatus status,
                         const std::string& rawVal,
                         const std::string& detail) {
        r.entries.push_back(ParamCompatibilityEntry{key, status, rawVal, detail});
        switch (status) {
            case ParamStatus::Exact:
            case ParamStatus::Transformed:
                r.conservedParams.push_back(key);
                break;
            case ParamStatus::Approximated:
                r.approximatedParams.push_back(key);
                break;
            case ParamStatus::Unsupported:
            case ParamStatus::Unidentified:
                r.unsupportedParams.push_back(key);
                break;
        }
    };

    if (!preset.paramAudit.empty()) {
        for (const auto& entry : preset.paramAudit) {
            pushEntry(entry.key, entry.status, entry.sourceRawValue, entry.detail);
        }
    } else {
        pushEntry("baseSizePx", ParamStatus::Exact, std::to_string(preset.baseSizePx), "Ejecutado por NativeRasterV3");
        pushEntry("opacity", ParamStatus::Exact, std::to_string(preset.opacity), "Ejecutado por NativeRasterV3");
        pushEntry("flow", ParamStatus::Exact, std::to_string(preset.flow), "Ejecutado por NativeRasterV3");
        pushEntry("spacingRatio", ParamStatus::Exact, std::to_string(preset.spacingRatio), "Ejecutado por NativeRasterV3");
        pushEntry("tipKind", ParamStatus::Exact, toString(preset.tipKind), "Ejecutado por NativeRasterV3");
        pushEntry("aspectRatio", ParamStatus::Exact, std::to_string(preset.aspectRatio), "Ejecutado por NativeRasterV3");
        pushEntry("seedDeterminism", ParamStatus::Exact, std::to_string(preset.seed), "RNG determinista por trazo");
        pushEntry("surfaceInteractionMode", ParamStatus::Exact, toString(preset.surfaceConfig.interactionMode), "Politica de interaccion pincel-soporte");
        if (preset.hasPaperGrain) {
            pushEntry("surfaceTexture", ParamStatus::Exact, toString(preset.surfaceConfig.materialAnchor), "Textura activa");
        }
        if (preset.family == BrushFamily::SmudgeMix) {
            pushEntry("smudgeLength", ParamStatus::Approximated, std::to_string(preset.smudgeLength), "Mezcla directa sRGB");
            pushEntry("colorRate", ParamStatus::Approximated, std::to_string(preset.colorRate), "Mezcla directa sRGB");
        }
        for (const auto& ap : preset.approximatedParams) {
            pushEntry(ap, ParamStatus::Approximated, "", "Reportado por importador/preset");
        }
        for (const auto& up : preset.unsupportedParams) {
            pushEntry(up, ParamStatus::Unsupported, "", "Reportado por importador/preset");
        }
    }

    // Evaluar honestamente cada enlace dinámico según las capacidades reales del backend
    for (const auto& b : preset.dynamicBindings) {
        if (!b.enabled) continue;
        const std::string tag = std::string(toString(b.sensor)) + "->" + toString(b.target);
        if (!backend.supportsTarget(b.target)) {
            pushEntry(tag, ParamStatus::Unsupported, b.sourceTag,
                      "Propiedad destino aún no ejecutada por " + backend.backendId);
        } else if (!backend.supportsSensor(b.sensor)) {
            pushEntry(tag, ParamStatus::Unsupported, b.sourceTag,
                      "Sensor no ejecutado por " + backend.backendId);
        } else if (b.sensor == DynamicSensor::Unavailable) {
            pushEntry(tag, ParamStatus::Unsupported, b.sourceTag,
                      "Sensor marcado como no disponible en origen");
        } else {
            pushEntry(tag, ParamStatus::Exact, b.sourceTag,
                      "Compilado y ejecutado por tabla dinámica");
        }
    }

    // Verificar si el recurso original conservado requiere conversión no ejecutada (ej. RGBA)
    if (preset.originalPrimaryTipResource &&
        (preset.originalPrimaryTipResource->format == ResourceFormat::Rgb8 ||
         preset.originalPrimaryTipResource->format == ResourceFormat::Rgba8 ||
         preset.originalPrimaryTipResource->format == ResourceFormat::Rgba16 ||
         preset.originalPrimaryTipResource->format == ResourceFormat::RgbaF32) &&
        !backend.supportsRgbaTips) {
        pushEntry("primaryTipColorChannels", ParamStatus::Unsupported,
                  toString(preset.originalPrimaryTipResource->format),
                  "El backend actual sólo rasteriza máscaras monocromas");
    }

    // Verificar ejes de hardware faltantes
    auto usesSensor = [&](DynamicSensor s) noexcept {
        for (const auto& b : preset.dynamicBindings) {
            if (b.enabled && b.sensor == s) return true;
        }
        return false;
    };
    if ((preset.tiltToSize.enabled || preset.tiltToAspect > 0.0 ||
         usesSensor(DynamicSensor::TiltX) || usesSensor(DynamicSensor::TiltY) ||
         usesSensor(DynamicSensor::TiltMagnitude) || usesSensor(DynamicSensor::Azimuth)) &&
        !(caps.hasTiltX || caps.hasTiltY)) {
        r.missingInputAxes.push_back("tiltX/tiltY");
    }
    if (!caps.hasTwist) {
        r.missingInputAxes.push_back("twist (ausente en hardware)");
    }
    if (!caps.hasPressure && (preset.pressureToSize.enabled || usesSensor(DynamicSensor::Pressure))) {
        r.missingInputAxes.push_back("pressure");
    }

    return r;
}

float BrushEngine::applyCombineOp(float baseVal, float mappedVal, DynamicCombineOp op, float strength) noexcept {
    const float w = clamp01(strength);
    float combined = mappedVal;
    switch (op) {
        case DynamicCombineOp::Multiply: combined = baseVal * mappedVal; break;
        case DynamicCombineOp::Add: combined = baseVal + mappedVal; break;
        case DynamicCombineOp::Subtract: combined = baseVal - mappedVal; break;
        case DynamicCombineOp::Min: combined = std::min(baseVal, mappedVal); break;
        case DynamicCombineOp::Max: combined = std::max(baseVal, mappedVal); break;
        case DynamicCombineOp::Replace: combined = mappedVal; break;
    }
    return baseVal + (combined - baseVal) * w;
}

void BrushEngine::compileDynamicTable() {
    m_compiledDynamics.clear();
    if (m_preset.dynamicBindings.empty()) {
        return;
    }

    const BackendCapabilities caps = nativeRasterCapabilities();
    const std::size_t targetCount = static_cast<std::size_t>(DynamicTarget::Count);
    std::array<std::vector<CompiledBinding>, targetCount> buckets{};

    for (const auto& b : m_preset.dynamicBindings) {
        if (!b.enabled) continue;
        if (!caps.supportsTarget(b.target) || !caps.supportsSensor(b.sensor)) continue;
        const std::size_t ti = static_cast<std::size_t>(b.target);
        if (ti >= targetCount) continue;

        CompiledBinding cb{};
        cb.sensor = b.sensor;
        cb.target = b.target;
        cb.combine = b.combine;
        cb.strength = static_cast<float>(std::max(0.0, b.strength));
        cb.constantValue = static_cast<float>(b.curve.constantValue);
        cb.hasUnavailableFallback = b.unavailableFallback;
        cb.unavailableFallback = static_cast<float>(b.fallbackValue);
        cb.lut.compile(b.curve, cb.unavailableFallback);
        buckets[ti].push_back(cb);
    }

    std::size_t offset = 0;
    for (std::size_t ti = 0; ti < targetCount; ++ti) {
        m_compiledDynamics.targetOffset[ti] = static_cast<std::uint16_t>(offset);
        m_compiledDynamics.targetCount[ti] = static_cast<std::uint16_t>(buckets[ti].size());
        for (const auto& cb : buckets[ti]) {
            m_compiledDynamics.bindings.push_back(cb);
        }
        offset += buckets[ti].size();
    }
    m_compiledDynamics.hasAnyBinding = !m_compiledDynamics.bindings.empty();
}

void BrushEngine::setPreset(const BrushPreset& preset) {
    m_preset = preset;
    rebuildRadialLut(static_cast<float>(m_preset.hardness));
    rebuildCustomTipMips();
    compileDynamicTable();
}

void BrushEngine::setPaperSurface(const SurfaceSystem* surface,
                                  PaperSurfaceType type,
                                  double docGrainScale,
                                  double docGrainStrength,
                                  double docContrast,
                                  double docBrightness) noexcept {
    SurfaceParams p{};
    p.type = type;
    p.scale = std::clamp(docGrainScale, 0.1, 8.0);
    p.strength = clamp01(docGrainStrength);
    p.contrast = std::clamp(docContrast, 0.25, 2.5);
    p.brightness = std::clamp(docBrightness, -0.5, 0.5);
    const SurfacePhysicalProps phys = defaultPhysicalProps(type);
    p.porosity = phys.porosity;
    p.absorption = phys.absorption;
    p.roughness = phys.roughness;
    setPaperSurfaceParams(surface, p);
}

void BrushEngine::setPaperSurfaceParams(const SurfaceSystem* surface,
                                        const SurfaceParams& params) noexcept {
    m_paperSurface = surface;
    m_paperParams = params;
    m_paperParams.scale = std::clamp(params.scale, 0.1, 8.0);
    m_paperParams.strength = clamp01(params.strength);
    m_paperParams.contrast = std::clamp(params.contrast, 0.25, 2.5);
    m_paperParams.brightness = std::clamp(params.brightness, -0.5, 0.5);
    m_paperParams.porosity = clamp01(params.porosity);
    m_paperParams.absorption = clamp01(params.absorption);
    m_paperParams.roughness = clamp01(params.roughness);
    m_paperType = m_paperParams.type;
    m_docGrainScale = m_paperParams.scale;
    m_docGrainStrength = m_paperParams.strength;
    m_docContrast = m_paperParams.contrast;
    m_docBrightness = m_paperParams.brightness;
}

MaterialKind BrushEngine::resolveMaterialKind() const noexcept {
    const MaterialKind explicitKind = materialKindFromId(m_preset.surfaceConfig.materialId);
    if (explicitKind != MaterialKind::Default) {
        return explicitKind;
    }
    switch (m_preset.tipKind) {
        case TipKind::BitmapGraphite: return MaterialKind::Graphite;
        case TipKind::BitmapCharcoal: return MaterialKind::Charcoal;
        case TipKind::BitmapChalk: return MaterialKind::ChalkPastel;
        case TipKind::BitmapBristle: return MaterialKind::Bristle;
        default: break;
    }
    switch (m_preset.family) {
        case BrushFamily::Inking:
        case BrushFamily::Calligraphic:
            return m_preset.hasPaperGrain ? MaterialKind::Default : MaterialKind::Ink;
        case BrushFamily::TexturedPencil:
            return MaterialKind::Graphite;
        case BrushFamily::Charcoal:
            return MaterialKind::Charcoal;
        default:
            return MaterialKind::Default;
    }
}

SurfaceInteractionMode BrushEngine::resolveInteractionMode() const noexcept {
    if (m_preset.surfaceConfig.interactionMode == SurfaceInteractionMode::Ignore ||
        m_preset.surfaceConfig.supportInfluence <= 0.001) {
        return SurfaceInteractionMode::Ignore;
    }
    if (m_preset.surfaceConfig.interactionMode != SurfaceInteractionMode::Auto) {
        return m_preset.surfaceConfig.interactionMode;
    }
    if (m_preset.surfaceConfig.documentSupport == DocumentSupportMode::IgnoreDocument) {
        return SurfaceInteractionMode::Ignore;
    }
    if (resolveMaterialKind() == MaterialKind::Ink) {
        return SurfaceInteractionMode::EdgesOnly;
    }
    if (m_preset.family == BrushFamily::Airbrush && !m_preset.hasPaperGrain) {
        return SurfaceInteractionMode::Ignore;
    }
    return SurfaceInteractionMode::EdgesAndDeposition;
}

bool BrushEngine::needsMaterialLoadBuffer() const noexcept {
    if (m_preset.isEraser || m_paperType == PaperSurfaceType::None) return false;
    const SurfaceInteractionMode iMode = resolveInteractionMode();
    if (iMode == SurfaceInteractionMode::Ignore || iMode == SurfaceInteractionMode::EdgesOnly) {
        return false;
    }
    if (m_preset.surfaceConfig.documentSupport == DocumentSupportMode::FollowDocument) {
        return false;
    }
    return materialNeedsLoadChannel(resolveMaterialKind());
}

std::uint64_t BrushEngine::nextRng() noexcept {
    m_rngState ^= (m_rngState >> 12);
    m_rngState ^= (m_rngState << 25);
    m_rngState ^= (m_rngState >> 27);
    return m_rngState * 0x2545F4914F6CDD1DULL;
}

double BrushEngine::nextUnitRand() noexcept {
    return static_cast<double>(nextRng() & 0xFFFFu) / 65535.0;
}

NormalizedInputSample BrushEngine::interpolateSample(const NormalizedInputSample& a,
                                                      const NormalizedInputSample& b,
                                                      double t) noexcept {
    const double u = clamp01(t);
    NormalizedInputSample out = b;
    out.docX = a.docX + (b.docX - a.docX) * u;
    out.docY = a.docY + (b.docY - a.docY) * u;
    out.speedPxPerSec = a.speedPxPerSec + (b.speedPxPerSec - a.speedPxPerSec) * u;
    out.timestampUs = a.timestampUs + static_cast<std::int64_t>((b.timestampUs - a.timestampUs) * u);

    if (a.pressure.has_value() && b.pressure.has_value()) {
        out.pressure = *a.pressure + (*b.pressure - *a.pressure) * u;
    } else if (b.pressure.has_value()) {
        out.pressure = b.pressure;
    } else {
        out.pressure = a.pressure;
    }
    if (a.tiltXDeg.has_value() && b.tiltXDeg.has_value()) {
        out.tiltXDeg = *a.tiltXDeg + (*b.tiltXDeg - *a.tiltXDeg) * u;
    }
    if (a.tiltYDeg.has_value() && b.tiltYDeg.has_value()) {
        out.tiltYDeg = *a.tiltYDeg + (*b.tiltYDeg - *a.tiltYDeg) * u;
    }
    if (a.twistDeg.has_value() && b.twistDeg.has_value()) {
        double dTw = std::fmod(*b.twistDeg - *a.twistDeg + 540.0, 360.0) - 180.0;
        out.twistDeg = *a.twistDeg + dTw * u;
    }
    return out;
}

bool BrushEngine::needsStrokeOpacityBuffer() const noexcept {
    const std::size_t opIdx = static_cast<std::size_t>(DynamicTarget::Opacity);
    return m_preset.dualBrushEnabled ||
           m_preset.pressureToOpacity.enabled ||
           m_preset.opacityJitter > 0.001 ||
           (m_compiledDynamics.hasAnyBinding && m_compiledDynamics.targetCount[opIdx] > 0);
}

void BrushEngine::advanceSmoothDir(StrokePathState& ps,
                                   double ux,
                                   double uy,
                                   double arcLenPx) const noexcept {
    if (arcLenPx <= 1e-6) return;
    // Suavizado invariante respecto a la frecuencia de muestreo (longitud de arco de referencia = 4 px)
    const double baseAlpha = std::clamp(m_preset.directionSmooth, 0.08, 1.0);
    const double alpha = (baseAlpha >= 0.999)
        ? 1.0
        : (1.0 - std::pow(1.0 - baseAlpha, arcLenPx / 4.0));
    ps.smoothDirX = ps.smoothDirX * (1.0 - alpha) + ux * alpha;
    ps.smoothDirY = ps.smoothDirY * (1.0 - alpha) + uy * alpha;
    const double sLen = std::hypot(ps.smoothDirX, ps.smoothDirY);
    if (sLen > 1e-5) {
        ps.smoothDirX /= sLen;
        ps.smoothDirY /= sLen;
        ps.lastDirAngleRad = std::atan2(ps.smoothDirY, ps.smoothDirX);
    } else {
        ps.lastDirAngleRad = std::atan2(uy, ux);
        ps.smoothDirX = ux;
        ps.smoothDirY = uy;
    }
}

double BrushEngine::estimateSpacingPx(const NormalizedInputSample& s,
                                      double dirAngleRad,
                                      double distanceTraveledPx,
                                      double elapsedTimeSec,
                                      int dabIndex) const noexcept {
    const double p = s.pressure.has_value() ? *s.pressure : 1.0;
    double sizeScale = m_preset.pressureToSize.evaluate(p);
    double tiltMag = 0.0;
    double tiltAzimuth = 0.0;
    const bool hasTilt = s.tiltXDeg.has_value() && s.tiltYDeg.has_value();
    if (hasTilt) {
        tiltMag = std::hypot(*s.tiltXDeg, *s.tiltYDeg);
        if (tiltMag > 1.0) {
            tiltAzimuth = std::atan2(*s.tiltYDeg, *s.tiltXDeg);
        }
        if (m_preset.tiltToSize.enabled) {
            sizeScale *= m_preset.tiltToSize.evaluate(tiltMag);
        }
    }
    if (m_preset.velocityToSize.enabled) {
        sizeScale *= m_preset.velocityToSize.evaluate(s.speedPxPerSec);
    }
    double spacingRatio = std::max(0.02, m_preset.spacingRatio);

    if (m_compiledDynamics.hasAnyBinding) {
        auto evalDet = [&](DynamicTarget target, float baseVal) noexcept -> float {
            const std::size_t ti = static_cast<std::size_t>(target);
            const std::uint16_t off = m_compiledDynamics.targetOffset[ti];
            const std::uint16_t cnt = m_compiledDynamics.targetCount[ti];
            float val = baseVal;
            for (std::uint16_t i = 0; i < cnt; ++i) {
                const auto& cb = m_compiledDynamics.bindings[static_cast<std::size_t>(off + i)];
                if (cb.sensor == DynamicSensor::Random) continue;
                bool available = true;
                double raw = 0.0;
                switch (cb.sensor) {
                    case DynamicSensor::Constant:
                        val = applyCombineOp(val, cb.constantValue, cb.combine, cb.strength);
                        continue;
                    case DynamicSensor::Unavailable:
                        if (!cb.hasUnavailableFallback) continue;
                        val = applyCombineOp(val, cb.unavailableFallback, cb.combine, cb.strength);
                        continue;
                    case DynamicSensor::Pressure:
                        available = s.pressure.has_value();
                        raw = s.pressure.value_or(1.0);
                        break;
                    case DynamicSensor::Velocity:
                        raw = s.speedPxPerSec;
                        break;
                    case DynamicSensor::StrokeDirection:
                        raw = dirAngleRad;
                        break;
                    case DynamicSensor::TiltX:
                        available = s.tiltXDeg.has_value();
                        raw = s.tiltXDeg.value_or(0.0);
                        break;
                    case DynamicSensor::TiltY:
                        available = s.tiltYDeg.has_value();
                        raw = s.tiltYDeg.value_or(0.0);
                        break;
                    case DynamicSensor::TiltMagnitude:
                        available = hasTilt;
                        raw = tiltMag;
                        break;
                    case DynamicSensor::Azimuth:
                        available = hasTilt || s.azimuthDeg.has_value();
                        raw = s.azimuthDeg.has_value() ? (*s.azimuthDeg * kPi / 180.0) : tiltAzimuth;
                        break;
                    case DynamicSensor::PenRotation:
                        available = s.twistDeg.has_value();
                        raw = s.twistDeg.value_or(0.0);
                        break;
                    case DynamicSensor::DistanceTraveled:
                        raw = distanceTraveledPx;
                        break;
                    case DynamicSensor::ElapsedTime:
                        raw = elapsedTimeSec;
                        break;
                    case DynamicSensor::Fade:
                        raw = static_cast<double>(dabIndex);
                        break;
                    default:
                        available = false;
                        break;
                }
                if (!available) {
                    if (cb.hasUnavailableFallback) {
                        val = applyCombineOp(val, cb.unavailableFallback, cb.combine, cb.strength);
                    }
                    continue;
                }
                val = applyCombineOp(val, cb.lut.sample(raw), cb.combine, cb.strength);
            }
            return val;
        };
        sizeScale = std::max(0.02, static_cast<double>(evalDet(DynamicTarget::Size, static_cast<float>(sizeScale))));
        spacingRatio = std::clamp(static_cast<double>(evalDet(DynamicTarget::Spacing, static_cast<float>(spacingRatio))), 0.02, 4.0);
    }

    const double diam = std::max(1.0, m_preset.baseSizePx * sizeScale);
    return std::max(0.5, diam * std::max(0.02, spacingRatio));
}

BrushEngine::EvalDabParams BrushEngine::evaluateSample(const NormalizedInputSample& s,
                                                        double dirAngleRad,
                                                        double distanceTraveledPx,
                                                        double elapsedTimeSec,
                                                        int dabIndex) {
    EvalDabParams out{};
    const double p = s.pressure.has_value() ? *s.pressure : 1.0;
    out.pressure01 = static_cast<float>(clamp01(p));

    double sizeScale = m_preset.pressureToSize.evaluate(p);
    double tiltMag = 0.0;
    double tiltAzimuth = 0.0;
    const bool hasTilt = s.tiltXDeg.has_value() && s.tiltYDeg.has_value();
    if (hasTilt) {
        tiltMag = std::hypot(*s.tiltXDeg, *s.tiltYDeg);
        if (tiltMag > 1.0) {
            tiltAzimuth = std::atan2(*s.tiltYDeg, *s.tiltXDeg);
        }
        if (m_preset.tiltToSize.enabled) {
            sizeScale *= m_preset.tiltToSize.evaluate(tiltMag);
        }
    }
    if (m_preset.velocityToSize.enabled) {
        sizeScale *= m_preset.velocityToSize.evaluate(s.speedPxPerSec);
    }
    if (m_preset.sizeJitter > 0.001) {
        const double r = nextUnitRand() * 2.0 - 1.0;
        sizeScale *= std::max(0.18, 1.0 + r * m_preset.sizeJitter);
    }

    // Aspecto elíptico: parte del preset base, con variación de redondez por huella y tilt
    double aspect = std::clamp(m_preset.aspectRatio, 0.12, 1.0);
    if (m_preset.roundnessJitter > 0.001) {
        const double minR = std::clamp(m_preset.minRoundness, 0.08, aspect);
        const double jr = nextUnitRand() * std::clamp(m_preset.roundnessJitter, 0.0, 1.0);
        aspect = aspect - (aspect - minR) * jr;
    }
    if (hasTilt && m_preset.tiltToAspect > 0.001) {
        const double tiltNorm = clamp01(tiltMag / 60.0);
        aspect = std::clamp(aspect * (1.0 - tiltNorm * m_preset.tiltToAspect * 0.65), 0.14, 1.0);
    }

    double opJitterMul = 1.0;
    if (m_preset.opacityJitter > 0.001) {
        opJitterMul = std::max(0.15, 1.0 - nextUnitRand() * m_preset.opacityJitter);
    }
    double opacity = clamp01(m_preset.opacity * m_preset.pressureToOpacity.evaluate(p) * opJitterMul);
    double flow = clamp01(m_preset.flow * m_preset.pressureToFlow.evaluate(p));
    double spacingRatio = std::max(0.02, m_preset.spacingRatio);
    double scatterRatio = std::max(0.0, m_preset.scatterRatio);
    float textureStrengthScale = 1.0f;
    float textureDepthScale = 1.0f;

    const double baseRad = m_preset.angleDeg * kPi / 180.0;
    double angleRad = baseRad;
    if (m_preset.followStrokeDirection) {
        angleRad = dirAngleRad + baseRad;
    } else if (hasTilt && tiltMag > 3.0 && m_preset.tiltToAngle > 0.05) {
        angleRad = baseRad + (tiltAzimuth - baseRad) * clamp01(m_preset.tiltToAngle);
    } else if (s.twistDeg.has_value()) {
        angleRad = (*s.twistDeg) * kPi / 180.0 + baseRad;
    }
    if (m_preset.rotationJitter > 0.001) {
        const double jr = (nextUnitRand() * 2.0 - 1.0) * kPi * m_preset.rotationJitter;
        angleRad += jr;
    }

    // Evaluación de la tabla dinámica precompilada (0 asignaciones por muestra)
    if (m_compiledDynamics.hasAnyBinding) {
        auto evalTarget = [&](DynamicTarget target, float baseVal) noexcept -> float {
            const std::size_t ti = static_cast<std::size_t>(target);
            const std::uint16_t off = m_compiledDynamics.targetOffset[ti];
            const std::uint16_t cnt = m_compiledDynamics.targetCount[ti];
            float val = baseVal;
            for (std::uint16_t i = 0; i < cnt; ++i) {
                const auto& cb = m_compiledDynamics.bindings[static_cast<std::size_t>(off + i)];
                bool available = true;
                double raw = 0.0;
                switch (cb.sensor) {
                    case DynamicSensor::Constant:
                        val = applyCombineOp(val, cb.constantValue, cb.combine, cb.strength);
                        continue;
                    case DynamicSensor::Unavailable:
                        if (!cb.hasUnavailableFallback) continue;
                        val = applyCombineOp(val, cb.unavailableFallback, cb.combine, cb.strength);
                        continue;
                    case DynamicSensor::Pressure:
                        available = s.pressure.has_value();
                        raw = s.pressure.value_or(1.0);
                        break;
                    case DynamicSensor::Velocity:
                        raw = s.speedPxPerSec;
                        break;
                    case DynamicSensor::StrokeDirection:
                        raw = dirAngleRad;
                        break;
                    case DynamicSensor::TiltX:
                        available = s.tiltXDeg.has_value();
                        raw = s.tiltXDeg.value_or(0.0);
                        break;
                    case DynamicSensor::TiltY:
                        available = s.tiltYDeg.has_value();
                        raw = s.tiltYDeg.value_or(0.0);
                        break;
                    case DynamicSensor::TiltMagnitude:
                        available = hasTilt;
                        raw = tiltMag;
                        break;
                    case DynamicSensor::Azimuth:
                        available = hasTilt || s.azimuthDeg.has_value();
                        raw = s.azimuthDeg.has_value() ? (*s.azimuthDeg * kPi / 180.0) : tiltAzimuth;
                        break;
                    case DynamicSensor::PenRotation:
                        available = s.twistDeg.has_value();
                        raw = s.twistDeg.value_or(0.0);
                        break;
                    case DynamicSensor::DistanceTraveled:
                        raw = distanceTraveledPx;
                        break;
                    case DynamicSensor::ElapsedTime:
                        raw = elapsedTimeSec;
                        break;
                    case DynamicSensor::Random:
                        raw = nextUnitRand();
                        break;
                    case DynamicSensor::Fade:
                        raw = static_cast<double>(dabIndex);
                        break;
                    default:
                        available = false;
                        break;
                }
                if (!available) {
                    if (cb.hasUnavailableFallback) {
                        val = applyCombineOp(val, cb.unavailableFallback, cb.combine, cb.strength);
                    }
                    continue;
                }
                const float mapped = cb.lut.sample(raw);
                val = applyCombineOp(val, mapped, cb.combine, cb.strength);
            }
            return val;
        };

        sizeScale = std::max(0.02, static_cast<double>(evalTarget(DynamicTarget::Size, static_cast<float>(sizeScale))));
        opacity = clamp01(static_cast<double>(evalTarget(DynamicTarget::Opacity, static_cast<float>(opacity))));
        flow = clamp01(static_cast<double>(evalTarget(DynamicTarget::Flow, static_cast<float>(flow))));
        angleRad = static_cast<double>(evalTarget(DynamicTarget::Angle, static_cast<float>(angleRad)));
        aspect = std::clamp(static_cast<double>(evalTarget(DynamicTarget::Roundness, static_cast<float>(aspect))), 0.12, 1.0);
        spacingRatio = std::clamp(static_cast<double>(evalTarget(DynamicTarget::Spacing, static_cast<float>(spacingRatio))), 0.02, 4.0);
        scatterRatio = std::clamp(static_cast<double>(evalTarget(DynamicTarget::Scatter, static_cast<float>(scatterRatio))), 0.0, 4.0);
        textureStrengthScale = std::clamp(evalTarget(DynamicTarget::TextureStrength, 1.0f), 0.0f, 4.0f);
        textureDepthScale = std::clamp(evalTarget(DynamicTarget::TextureDepth, 1.0f), 0.0f, 4.0f);
    }

    out.diameterPx = std::max(1.0, m_preset.baseSizePx * sizeScale);
    out.aspectRatio = std::clamp(aspect, 0.12, 1.0);
    out.opacity = opacity;
    out.flow = flow;
    out.spacingPx = std::max(0.5, out.diameterPx * std::max(0.02, spacingRatio));
    out.angleRad = angleRad;
    out.textureStrengthScale = textureStrengthScale;
    out.textureDepthScale = textureDepthScale;

    out.flipX = m_preset.tipFlipX ^ (m_preset.randomFlipX && nextUnitRand() < 0.5);
    out.flipY = m_preset.tipFlipY ^ (m_preset.randomFlipY && nextUnitRand() < 0.5);

    if (scatterRatio > 0.001) {
        const double maxOffset = out.diameterPx * scatterRatio;
        const double rPerp = (nextUnitRand() * 2.0 - 1.0) * maxOffset;
        const double dirSin = std::sin(dirAngleRad);
        const double dirCos = std::cos(dirAngleRad);
        if (m_preset.scatterBothAxes) {
            const double rPar = (nextUnitRand() * 2.0 - 1.0) * maxOffset;
            out.scatterOffsetX = rPar * dirCos - rPerp * dirSin;
            out.scatterOffsetY = rPar * dirSin + rPerp * dirCos;
        } else {
            out.scatterOffsetX = -rPerp * dirSin;
            out.scatterOffsetY = rPerp * dirCos;
        }
    }

    // GrainMode::Rolling ahora usa desplazamiento continuo integrado por longitud de arco en StrokePathState
    // (sin saltos aleatorios por huella).
    out.grainOffsetX = 0.0;
    out.grainOffsetY = 0.0;
    if (m_preset.textureDepthJitter > 0.001) {
        out.depthJitter01 = static_cast<float>(
            (nextUnitRand() * 2.0 - 1.0) * std::clamp(m_preset.textureDepthJitter, 0.0, 1.0));
    }
    return out;
}

float BrushEngine::sampleRadialLut(float rSq) const noexcept {
    if (rSq >= 1.0f) return 0.0f;
    if (rSq <= 0.0f) return m_radialLut[0];
    const float fIdx = rSq * static_cast<float>(kRadialLutSize - 1);
    const int i0 = static_cast<int>(fIdx);
    const int i1 = std::min(kRadialLutSize - 1, i0 + 1);
    const float t = fIdx - static_cast<float>(i0);
    return m_radialLut[static_cast<std::size_t>(i0)] +
           (m_radialLut[static_cast<std::size_t>(i1)] - m_radialLut[static_cast<std::size_t>(i0)]) * t;
}

float BrushEngine::sampleBitmapTip(TipKind kind,
                                   float u,
                                   float v,
                                   bool flipX,
                                   bool flipY,
                                   float renderWidthPx,
                                   float renderHeightPx) const noexcept {
    if (kind == TipKind::CustomBitmap) {
        if (!m_customTipMips.empty()) {
            return sampleMipPyramid(m_customTipMips, u, v, renderWidthPx, renderHeightPx, flipX, flipY);
        }
        return 0.0f;
    }

    const TipMipPyramid& pyr = (kind == TipKind::BitmapGraphite)
        ? m_graphiteMips
        : (kind == TipKind::BitmapCharcoal
               ? m_charcoalMips
               : (kind == TipKind::BitmapChalk ? m_chalkMips : m_bristleMips));
    return sampleMipPyramid(pyr, u, v, renderWidthPx, renderHeightPx, flipX, flipY);
}

float BrushEngine::sampleIntrinsicBrushGrain(double texX,
                                             double texY,
                                             float rawMask,
                                             float pressure01,
                                             float depthJitter01,
                                             float strengthScale,
                                             float depthScale) const noexcept {
    const float ownStr = clamp01(static_cast<float>(m_preset.tipGrainStrength) * strengthScale);
    const bool hasCustomTex = (m_preset.customGrainWidth > 0 &&
                               m_preset.customGrainHeight > 0 &&
                               m_preset.customGrainAlpha.size() >=
                                   static_cast<std::size_t>(m_preset.customGrainWidth * m_preset.customGrainHeight));
    if (ownStr <= 0.005f) {
        return rawMask;
    }

    const double ownScale = std::clamp(m_preset.tipGrainScale, 0.2, 4.0);
    float g = 1.0f;

    if (hasCustomTex) {
        const int gw = m_preset.customGrainWidth;
        const int gh = m_preset.customGrainHeight;
        const double sx = texX / ownScale;
        const double sy = texY / ownScale;
        auto wrap = [](int v, int mod) noexcept -> int {
            const int r = v % mod;
            return (r < 0) ? (r + mod) : r;
        };
        const int ix = static_cast<int>(std::floor(sx));
        const int iy = static_cast<int>(std::floor(sy));
        const float fx = static_cast<float>(sx - ix);
        const float fy = static_cast<float>(sy - iy);
        const int x0 = wrap(ix, gw);
        const int y0 = wrap(iy, gh);
        const int x1 = (x0 + 1) % gw;
        const int y1 = (y0 + 1) % gh;
        const float v00 = m_preset.customGrainAlpha[static_cast<std::size_t>(y0 * gw + x0)];
        const float v10 = m_preset.customGrainAlpha[static_cast<std::size_t>(y0 * gw + x1)];
        const float v01 = m_preset.customGrainAlpha[static_cast<std::size_t>(y1 * gw + x0)];
        const float v11 = m_preset.customGrainAlpha[static_cast<std::size_t>(y1 * gw + x1)];
        g = (v00 + (v10 - v00) * fx) * (1.0f - fy) + (v01 + (v11 - v01) * fx) * fy;
    } else {
        const float sx = static_cast<float>(texX / ownScale) * 0.65f;
        const float sy = static_cast<float>(texY / ownScale) * 0.65f;
        g = 0.58f * valueNoise2D(sx, sy) + 0.42f * valueNoise2D(sx * 2.4f + 31.0f, sy * 2.4f + 17.0f);
    }

    const float contrast = static_cast<float>(std::clamp(m_preset.tipGrainContrast, 0.25, 2.5));
    const float brightness = static_cast<float>(std::clamp(m_preset.tipGrainBrightness, -0.5, 0.5));
    const float gCal = clamp01((g - 0.5f) * contrast + 0.5f + brightness);

    const float baseDepth = clamp01(static_cast<float>(m_preset.textureDepth) * depthScale);
    const float minDepth = clamp01(static_cast<float>(m_preset.textureMinDepth) * depthScale);
    float effDepth = m_preset.texturePressureDepth
        ? (minDepth + (baseDepth - minDepth) * clamp01(pressure01))
        : baseDepth;
    effDepth = clamp01(effDepth + depthJitter01 * 0.5f);

    const bool soft = m_preset.softTexturing;
    const float pressFill = clamp01(0.25f + pressure01 * 0.45f);
    float texVal = rawMask;

    switch (m_preset.textureBlendMode) {
        case TextureBlendMode::Multiply: {
            const float factor = (1.0f - effDepth) + effDepth * gCal;
            texVal = rawMask * factor;
            break;
        }
        case TextureBlendMode::Subtract: {
            // Fórmula Photoshop/Krita Subtract: abre poros blancos puros según profundidad real
            const float edgeFade = soft ? (0.45f + 0.55f * rawMask) : 1.0f;
            texVal = clamp01(rawMask - (1.0f - gCal) * effDepth * edgeFade);
            break;
        }
        case TextureBlendMode::LinearHeight: {
            // Fórmula Photoshop/Krita Linear Height: conserva poros profundos incluso con trazo denso
            const float invScale = 1.0f / std::max(0.12f, 1.0f - effDepth * 0.50f);
            const float carve = (1.0f - gCal) * effDepth * (soft ? 0.85f : 1.0f);
            texVal = clamp01((rawMask - carve) * invScale);
            if (rawMask <= 0.001f) texVal = 0.0f;
            break;
        }
        case TextureBlendMode::Height: {
            // Fórmula Photoshop/Krita Height: rampa de umbral físico según altura de papel y presión
            const float denom = std::max(0.06f, soft ? 0.68f : 0.42f);
            const float cutoff = (1.0f - rawMask) * (1.0f - pressFill * 0.30f) + (1.0f - effDepth) * (-0.35f);
            const float tooth = clamp01((gCal - std::max(0.0f, cutoff)) / denom);
            texVal = clamp01(rawMask * ((1.0f - effDepth) + effDepth * tooth));
            break;
        }
        case TextureBlendMode::ColorBurn: {
            if (rawMask >= 0.9999f && !soft) {
                texVal = 1.0f;
            } else if (gCal <= 0.002f && !soft) {
                texVal = 0.0f;
            } else {
                const float denom = soft ? std::max(0.08f, gCal) : std::max(0.002f, gCal);
                texVal = clamp01(1.0f - (1.0f - rawMask) / denom);
            }
            texVal = rawMask + (texVal - rawMask) * effDepth;
            break;
        }
        case TextureBlendMode::Overlay: {
            const float ov = (rawMask < 0.5f)
                ? (2.0f * rawMask * gCal)
                : (1.0f - 2.0f * (1.0f - rawMask) * (1.0f - gCal));
            texVal = rawMask + (clamp01(ov) - rawMask) * effDepth;
            break;
        }
        case TextureBlendMode::ColorDodge: {
            const float invG = 1.0f - gCal;
            if (rawMask <= 0.0001f && !soft) {
                texVal = 0.0f;
            } else if (invG <= 0.002f && !soft) {
                texVal = 1.0f;
            } else {
                const float denom = soft ? std::max(0.08f, invG) : std::max(0.002f, invG);
                texVal = clamp01(rawMask / denom);
            }
            texVal = rawMask + (texVal - rawMask) * effDepth;
            break;
        }
    }

    return clamp01(rawMask + (texVal - rawMask) * ownStr);
}

float BrushEngine::sampleGrainAtDoc(double docX,
                                    double docY,
                                    double texX,
                                    double texY,
                                    float rawMask,
                                    float pressure01,
                                    float flow01,
                                    float accumDensity,
                                    double strokeDirX,
                                    double strokeDirY,
                                    int dabIndex,
                                    float depthJitter01,
                                    float* outToothCeiling,
                                    float* outLoadDelta,
                                    float strengthScale,
                                    float depthScale) const noexcept {
    if (outLoadDelta) *outLoadDelta = 0.0f;

    // Capa 1 (Textura propia del pincel): tiza, crayón, grafito o patrón embebido (.kpp/.abr/.tpl)
    float mask = sampleIntrinsicBrushGrain(texX, texY, rawMask, pressure01, depthJitter01, strengthScale, depthScale);

    // Capa 2 (Textura universal del lienzo): respeta los 4 modos de interacción explícitos
    const float effOwnStr = clamp01(static_cast<float>(m_preset.tipGrainStrength) * strengthScale);
    const DocumentSupportMode supportMode = m_preset.surfaceConfig.documentSupport;
    const SurfaceInteractionMode interactionMode = resolveInteractionMode();
    const double influenceMul = std::clamp(m_preset.surfaceConfig.supportInfluence, 0.0, 1.5);
    if (interactionMode == SurfaceInteractionMode::Ignore) {
        if (outToothCeiling) {
            if (effOwnStr > 0.005f && (m_preset.customGrainWidth > 0 || effOwnStr > 0.20f)) {
                *outToothCeiling = sampleIntrinsicBrushGrain(texX, texY, 1.0f, pressure01, depthJitter01, strengthScale, depthScale);
            } else {
                *outToothCeiling = 1.0f;
            }
        }
        return mask;
    }

    const PaperSurfaceType effectiveType = m_paperParams.type;
    const double absorption = std::clamp(m_preset.canvasAbsorption, 0.0, 1.5);
    const bool useProfile = (supportMode == DocumentSupportMode::ModulateByDocument) ||
                            (supportMode == DocumentSupportMode::Auto && resolveMaterialKind() != MaterialKind::Default);
    double effectiveStrength = 0.0;

    if (effectiveType != PaperSurfaceType::None && m_paperSurface != nullptr &&
        (absorption > 0.005 || useProfile || m_preset.surfaceConfig.interactionMode != SurfaceInteractionMode::Auto)) {
        const double baseFloor = m_preset.hasPaperGrain ? 0.68 : 0.48;
        const double effAbs = (m_preset.surfaceConfig.interactionMode != SurfaceInteractionMode::Auto)
            ? std::max(0.55, absorption)
            : absorption;
        const double presetStr = (useProfile && effAbs <= 0.005) ? 0.0 : std::max(m_preset.grainStrength, baseFloor);
        effectiveStrength = clamp01(presetStr * m_paperParams.strength *
                                    std::max(useProfile ? 0.55 : 0.0, effAbs) * influenceMul);
    }
    if (effectiveStrength <= 0.001) {
        if (outToothCeiling) {
            if (effOwnStr > 0.005f && (m_preset.customGrainWidth > 0 || effOwnStr > 0.20f)) {
                *outToothCeiling = sampleIntrinsicBrushGrain(texX, texY, 1.0f, pressure01, depthJitter01, strengthScale, depthScale);
            } else {
                *outToothCeiling = 1.0f;
            }
        }
        return mask;
    }

    const double extraScale = std::clamp(m_preset.grainScale, 0.2, 4.0);
    float intrinsicCeil = 1.0f;
    const bool isWet = (m_preset.family == BrushFamily::Airbrush ||
                        m_preset.family == BrushFamily::SmudgeMix ||
                        m_preset.wetDilution > 0.35);
    if (outToothCeiling && !isWet && effOwnStr > 0.005f && (m_preset.customGrainWidth > 0 || effOwnStr > 0.20f)) {
        intrinsicCeil = sampleIntrinsicBrushGrain(texX, texY, 1.0f, pressure01, depthJitter01, strengthScale, depthScale);
    }

    auto shapeByInteractionMode = [&](float geometricMask, float intrinsicMask, float candidateMod, float candidateCeil, float candidateLoad) noexcept -> float {
        float finalMod = candidateMod;
        float finalCeil = candidateCeil;
        float finalLoad = candidateLoad;
        if (interactionMode == SurfaceInteractionMode::EdgesOnly) {
            // Afecta únicamente los bordes/caída del trazo; el núcleo permanece sólido y limpio.
            const float edgeW = (geometricMask >= 0.72f) ? 0.0f : clamp01((0.72f - geometricMask) / 0.52f);
            finalMod = clamp01(intrinsicMask + (candidateMod - intrinsicMask) * edgeW);
            finalCeil = 1.0f;
            finalLoad = 0.0f;
        } else if (interactionMode == SurfaceInteractionMode::DepositionOnly) {
            // Afecta únicamente la deposición interior del material manteniendo el contorno externo suave.
            const float depW = clamp01((geometricMask - 0.16f) / 0.44f);
            finalMod = clamp01(intrinsicMask + (candidateMod - intrinsicMask) * depW);
            finalCeil = clamp01(1.0f - (1.0f - candidateCeil) * depW);
            finalLoad = candidateLoad * depW;
        }
        if (outToothCeiling) {
            *outToothCeiling = std::min(intrinsicCeil, finalCeil);
        }
        if (outLoadDelta) {
            *outLoadDelta = finalLoad;
        }
        return finalMod;
    };

    // Vía modular Plan C: perfil material-soporte (Graphite, Charcoal, ChalkPastel, Ink, Bristle)
    if (useProfile && m_paperParams.strength > 0.001 && effectiveStrength > 0.001) {
        const MaterialKind matKind = resolveMaterialKind();
        const IMaterialInteractionModel& model = MaterialInteractionRegistry::modelFor(matKind);

        const float h = m_paperSurface->sampleCalibratedHeight(m_paperParams, docX, docY, extraScale, 1.0);
        float gx = 0.0f, gy = 0.0f, slope = 0.0f;
        if (matKind == MaterialKind::Graphite || matKind == MaterialKind::Charcoal ||
            matKind == MaterialKind::Ink || matKind == MaterialKind::Bristle) {
            m_paperSurface->sampleGradient(m_paperParams, docX, docY, extraScale, gx, gy, slope);
        }

        MaterialSampleContext ctx{};
        ctx.rawMask = mask;
        ctx.pressure01 = clamp01(pressure01);
        ctx.flow01 = clamp01(flow01);
        ctx.accumDensity = clamp01(accumDensity);
        ctx.surfaceHeight = h;
        ctx.surfaceSlope = slope;
        ctx.gradX = gx;
        ctx.gradY = gy;
        ctx.strokeDirX = static_cast<float>(strokeDirX);
        ctx.strokeDirY = static_cast<float>(strokeDirY);
        ctx.surfaceRoughness = static_cast<float>(m_paperParams.roughness);
        ctx.surfacePorosity = static_cast<float>(m_paperParams.porosity);
        ctx.surfaceAbsorption = static_cast<float>(m_paperParams.absorption);
        ctx.interactionStrength = static_cast<float>(effectiveStrength);
        ctx.interactionDepth = static_cast<float>(clamp01(m_preset.textureDepth * depthScale));
        ctx.docX = static_cast<int>(std::floor(docX));
        ctx.docY = static_cast<int>(std::floor(docY));
        ctx.dabIndex = dabIndex;
        ctx.seed = static_cast<std::uint32_t>(m_preset.seed & 0xFFFFFFFFu);

        const MaterialSampleResult res = model.evaluate(ctx);
        float mod = res.depositAlpha;
        if (isWet && m_preset.wetDilution > 0.02) {
            const float dil = clamp01(static_cast<float>(m_preset.wetDilution));
            const float edgeHalo = (mask < 0.45f) ? (1.0f + dil * 0.16f) : (1.0f - dil * 0.08f);
            mod = clamp01(mod * edgeHalo);
        }
        return shapeByInteractionMode(rawMask, mask, mod, res.toothCeiling, res.loadDelta);
    }

    // Vía FollowDocument: respeta rotación/offset/inversión/textura custom de SurfaceParams
    const float height = m_paperSurface->sampleCalibratedHeight(m_paperParams, docX, docY, extraScale, 1.0);
    float mod = mask;
    const float strength = clamp01(static_cast<float>(effectiveStrength));
    const float press = clamp01(pressure01);
    if (isWet) {
        const float granulation = clamp01((1.0f - height) * 0.45f + height * 0.75f);
        const float cutoff = (1.0f - mask) * 0.76f;
        const float edgeTooth = clamp01((height - cutoff) * 1.9f + mask * 0.25f);
        const float wetFactor = edgeTooth * (0.78f + 0.22f * granulation);
        const float leak = clamp01(1.0f - strength * 1.15f);
        mod = clamp01(mask * (leak + (1.0f - leak) * wetFactor));
        if (m_preset.wetDilution > 0.02) {
            const float dil = clamp01(static_cast<float>(m_preset.wetDilution));
            const float edgeHalo = (mask < 0.45f) ? (1.0f + dil * 0.16f) : (1.0f - dil * 0.08f);
            mod = clamp01(mod * edgeHalo);
        }
    } else {
        const float cutoff = (1.0f - mask) * (1.05f - press * 0.30f);
        const float rawTooth = clamp01((height - cutoff) * 2.35f);
        const float valleyLeak = clamp01(1.0f - strength * 1.45f);
        const float effectiveTooth = valleyLeak + (1.0f - valleyLeak) * rawTooth;
        mod = clamp01(mask * effectiveTooth);
    }

    float paperCeil = 1.0f;
    if (!isWet && effectiveStrength >= 0.32) {
        const float ceilMin = clamp01(pressure01 * 0.14f);
        paperCeil = clamp01(ceilMin + (1.0f - ceilMin) * clamp01(height * 1.25f));
    }
    return shapeByInteractionMode(rawMask, mask, mod, paperCeil, 0.0f);
}

void BrushEngine::ensureTileScratch(TiledLayerSurface& surface,
                                    int tc,
                                    int tr,
                                    int tileIdx,
                                    StrokeTileScratch& scratch) {
    if (scratch.active) return;
    scratch.active = true;
    scratch.col = tc;
    scratch.row = tr;
    scratch.beforeSnapshot = surface.shareTileSnapshot(tc, tr);
    scratch.accumAlpha.fill(0.0f);
    if (m_preset.dualBrushEnabled) {
        if (scratch.dualMask.size() != kTilePixelCount) {
            scratch.dualMask.assign(kTilePixelCount, 0.0f);
        } else {
            std::fill(scratch.dualMask.begin(), scratch.dualMask.end(), 0.0f);
        }
    }
    if (needsStrokeOpacityBuffer()) {
        if (scratch.strokeOpacity.size() != kTilePixelCount) {
            scratch.strokeOpacity.assign(kTilePixelCount, 0.0f);
        } else {
            std::fill(scratch.strokeOpacity.begin(), scratch.strokeOpacity.end(), 0.0f);
        }
    }
    if (needsMaterialLoadBuffer()) {
        if (scratch.materialLoad.size() != kTilePixelCount) {
            scratch.materialLoad.assign(kTilePixelCount, 0.0f);
        } else {
            std::fill(scratch.materialLoad.begin(), scratch.materialLoad.end(), 0.0f);
        }
    }
    m_touchedTileIndices.push_back(tileIdx);
}

void BrushEngine::writeCompositedPixel(std::uint8_t* tilePixels,
                                       const std::uint8_t* base,
                                       int idx,
                                       float aSrc,
                                       float srcR,
                                       float srcG,
                                       float srcB,
                                       bool isEraser) noexcept {
    const std::size_t off = static_cast<std::size_t>(idx) * 4ULL;
    const float dstA = static_cast<float>(base[off + 3]) * (1.0f / 255.0f);
    const float a = clamp01(aSrc);

    if (isEraser) {
        const float outA = dstA * (1.0f - a);
        tilePixels[off + 0] = base[off + 0];
        tilePixels[off + 1] = base[off + 1];
        tilePixels[off + 2] = base[off + 2];
        tilePixels[off + 3] = static_cast<std::uint8_t>(std::lround(outA * 255.0f));
    } else if (dstA >= 0.999f) {
        const float invA = 1.0f - a;
        tilePixels[off + 0] = static_cast<std::uint8_t>(std::lround(base[off + 0] * invA + srcR * a));
        tilePixels[off + 1] = static_cast<std::uint8_t>(std::lround(base[off + 1] * invA + srcG * a));
        tilePixels[off + 2] = static_cast<std::uint8_t>(std::lround(base[off + 2] * invA + srcB * a));
        tilePixels[off + 3] = 255;
    } else if (dstA <= 0.001f) {
        tilePixels[off + 0] = static_cast<std::uint8_t>(std::lround(srcR));
        tilePixels[off + 1] = static_cast<std::uint8_t>(std::lround(srcG));
        tilePixels[off + 2] = static_cast<std::uint8_t>(std::lround(srcB));
        tilePixels[off + 3] = static_cast<std::uint8_t>(std::lround(a * 255.0f));
    } else {
        const float dstWeight = dstA * (1.0f - a);
        const float outA = a + dstWeight;
        const float invOut = (outA > 1e-5f) ? (1.0f / outA) : 0.0f;
        tilePixels[off + 0] = static_cast<std::uint8_t>(std::lround((srcR * a + base[off + 0] * dstWeight) * invOut));
        tilePixels[off + 1] = static_cast<std::uint8_t>(std::lround((srcG * a + base[off + 1] * dstWeight) * invOut));
        tilePixels[off + 2] = static_cast<std::uint8_t>(std::lround((srcB * a + base[off + 2] * dstWeight) * invOut));
        tilePixels[off + 3] = static_cast<std::uint8_t>(std::lround(clamp01(outA) * 255.0f));
    }
}

void BrushEngine::stampDualDabToMask(TiledLayerSurface& surface,
                                     double cx,
                                     double cy,
                                     double primaryDiameterPx,
                                     double dirAngleRad) {
    if (!m_preset.dualBrushEnabled) return;
    const double dualRatio = std::clamp(m_preset.dualSizeRatio, 0.15, 6.0);
    const double dualDiam = std::max(2.0, primaryDiameterPx * dualRatio);
    const double dualRadius = dualDiam * 0.5;
    const double dualAspect = std::clamp(m_preset.dualAspectRatio, 0.12, 1.0);
    const double dualRy = std::max(0.5, dualRadius * dualAspect);
    const double baseAngleRad = m_preset.dualAngleDeg * kPi / 180.0;
    const int count = std::clamp(m_preset.dualCount, 1, 6);
    const double maxScatter = dualDiam * std::clamp(m_preset.dualScatterRatio, 0.0, 2.0);
    const bool isDualCustom = (m_preset.dualTipKind == TipKind::CustomBitmap);
    const bool isEraser = m_preset.isEraser;
    const float fallbackOpF = static_cast<float>(clamp01(m_preset.opacity));
    const float srcR = static_cast<float>(m_preset.color.r);
    const float srcG = static_cast<float>(m_preset.color.g);
    const float srcB = static_cast<float>(m_preset.color.b);
    const int maxW = surface.widthPx() - 1;
    const int maxH = surface.heightPx() - 1;
    const double dirSin = std::sin(dirAngleRad);
    const double dirCos = std::cos(dirAngleRad);

    for (int i = 0; i < count; ++i) {
        double ox = 0.0;
        double oy = 0.0;
        if (maxScatter > 0.001) {
            const double rPerp = (nextUnitRand() * 2.0 - 1.0) * maxScatter;
            if (m_preset.dualBothAxes) {
                const double rPar = (nextUnitRand() * 2.0 - 1.0) * maxScatter;
                ox = rPar * dirCos - rPerp * dirSin;
                oy = rPar * dirSin + rPerp * dirCos;
            } else {
                ox = -rPerp * dirSin;
                oy = rPerp * dirCos;
            }
        }
        const double dcx = cx + ox;
        const double dcy = cy + oy;
        double angle = baseAngleRad;
        if (m_preset.dualAngleJitter > 0.001) {
            angle += (nextUnitRand() * 2.0 - 1.0) * kPi * std::clamp(m_preset.dualAngleJitter, 0.0, 1.0);
        }
        const float cosA = static_cast<float>(std::cos(-angle));
        const float sinA = static_cast<float>(std::sin(-angle));
        const float rxInv = 1.0f / static_cast<float>(dualRadius);
        const float ryInv = 1.0f / static_cast<float>(dualRy);
        const bool flipX = m_preset.dualFlipX ^ (m_preset.dualRandomFlipX && nextUnitRand() < 0.5);
        const bool flipY = m_preset.dualRandomFlipY && nextUnitRand() < 0.5;

        const double absC = std::abs(static_cast<double>(cosA));
        const double absS = std::abs(static_cast<double>(sinA));
        const double halfExtX = isDualCustom ? (absC * dualRadius + absS * dualRy) : dualRadius;
        const double halfExtY = isDualCustom ? (absS * dualRadius + absC * dualRy) : dualRadius;

        const int x0 = std::max(0, static_cast<int>(std::floor(dcx - halfExtX - 1.5)));
        const int y0 = std::max(0, static_cast<int>(std::floor(dcy - halfExtY - 1.5)));
        const int x1 = std::min(maxW, static_cast<int>(std::ceil(dcx + halfExtX + 1.5)));
        const int y1 = std::min(maxH, static_cast<int>(std::ceil(dcy + halfExtY + 1.5)));
        if (x1 < x0 || y1 < y0) continue;

        const int col0 = x0 / kTileSize;
        const int col1 = x1 / kTileSize;
        const int row0 = y0 / kTileSize;
        const int row1 = y1 / kTileSize;

        for (int tr = row0; tr <= row1; ++tr) {
            for (int tc = col0; tc <= col1; ++tc) {
                const int tileIdx = tr * m_surfaceCols + tc;
                auto& scratch = m_strokeTiles[static_cast<std::size_t>(tileIdx)];
                ensureTileScratch(surface, tc, tr, tileIdx, scratch);
                if (scratch.dualMask.size() != kTilePixelCount) continue;

                std::uint8_t* tilePixels = surface.mutableTilePixels(tc, tr);
                const auto* base = scratch.beforeSnapshot ? scratch.beforeSnapshot->data() : nullptr;

                const int tileOriginX = tc * kTileSize;
                const int tileOriginY = tr * kTileSize;
                const int lx0 = std::max(0, x0 - tileOriginX);
                const int lx1 = std::min(kTileSize - 1, x1 - tileOriginX);
                const int ly0 = std::max(0, y0 - tileOriginY);
                const int ly1 = std::min(kTileSize - 1, y1 - tileOriginY);

                const float fcx = static_cast<float>(dcx);
                const float fcy = static_cast<float>(dcy);
                bool anyComposited = false;

                for (int ly = ly0; ly <= ly1; ++ly) {
                    const int docY = tileOriginY + ly;
                    const float py = static_cast<float>(docY) - fcy;
                    const int rowBaseIdx = ly * kTileSize;
                    for (int lx = lx0; lx <= lx1; ++lx) {
                        const int docX = tileOriginX + lx;
                        const float px = static_cast<float>(docX) - fcx;
                        const float u = (px * cosA - py * sinA) * rxInv;
                        const float v = (px * sinA + py * cosA) * ryInv;
                        if (std::abs(u) > 1.08f || std::abs(v) > 1.08f) continue;
                        if (!isDualCustom && (u * u + v * v) >= 1.0f) continue;

                        const float d = sampleDualTipLocal(u,
                                                           v,
                                                           flipX,
                                                           flipY,
                                                           static_cast<float>(dualDiam),
                                                           static_cast<float>(dualRy * 2.0));
                        if (d <= 0.001f) continue;

                        const int idx = rowBaseIdx + lx;
                        const float prevD = scratch.dualMask[static_cast<std::size_t>(idx)];
                        const float nextD = clamp01(prevD + d * (1.0f - prevD));
                        if (nextD <= prevD + 1e-4f) continue;
                        scratch.dualMask[static_cast<std::size_t>(idx)] = nextD;

                        // Si el pincel principal ya depositó pigmento aquí, recomponer retroactivamente con la opacidad real de ese píxel
                        const float primAcc = scratch.accumAlpha[static_cast<std::size_t>(idx)];
                        if (primAcc > 1e-4f && tilePixels && base) {
                            const float pixOpF = (scratch.strokeOpacity.size() == kTilePixelCount &&
                                                  scratch.strokeOpacity[static_cast<std::size_t>(idx)] > 1e-4f)
                                ? scratch.strokeOpacity[static_cast<std::size_t>(idx)]
                                : fallbackOpF;
                            const float effAcc = combineDualMask(primAcc, nextD, m_preset.dualBrushMode);
                            writeCompositedPixel(tilePixels, base, idx, effAcc * pixOpF, srcR, srcG, srcB, isEraser);
                            anyComposited = true;
                        }
                    }
                }

                if (anyComposited) {
                    surface.markTileDirty(tc, tr, DirtyRect{lx0, ly0, lx1 - lx0 + 1, ly1 - ly0 + 1}, true);
                }
            }
        }
    }
}

float BrushEngine::sampleDualTipLocal(float u,
                                      float v,
                                      bool flipX,
                                      bool flipY,
                                      float renderWidthPx,
                                      float renderHeightPx) const noexcept {
    if (m_preset.dualTipKind == TipKind::CustomBitmap && !m_dualTipMips.empty()) {
        return sampleMipPyramid(m_dualTipMips, u, v, renderWidthPx, renderHeightPx, flipX, flipY);
    }

    if (flipX) u = -u;
    if (flipY) v = -v;

    if (m_preset.dualTipKind == TipKind::ProceduralCircle ||
        m_preset.dualTipKind == TipKind::ProceduralEllipse) {
        const float rSq = u * u + v * v;
        if (rSq >= 1.0f) return 0.0f;
        const float r = std::sqrt(rSq);
        const float h = clamp01(static_cast<float>(m_preset.dualHardness));
        if (r <= h) return 1.0f;
        const float t = (1.0f - r) / std::max(1e-4f, 1.0f - h);
        return t * t * (3.0f - 2.0f * t);
    }

    return sampleBitmapTip(m_preset.dualTipKind, u, v, false, false, renderWidthPx, renderHeightPx);
}

float BrushEngine::combineDualMask(float primaryMask, float dualMask, DualBrushMode mode) noexcept {
    const float p = clamp01(primaryMask);
    const float d = clamp01(dualMask);
    switch (mode) {
        case DualBrushMode::Multiply:
        case DualBrushMode::Mask:
            return p * d;
        case DualBrushMode::LinearBurn:
            // Fórmula exacta de Linear Burn en alfa: corta limpiamente a 0 cuando p + d <= 1
            return clamp01(p + d - 1.0f);
        case DualBrushMode::ColorBurn:
            // Fórmula W3C/PS: si p == 1 -> 1; si d == 0 -> 0; si no 1 - min(1, (1 - p) / d)
            if (p >= 0.9999f) return 1.0f;
            if (d <= 0.0001f) return 0.0f;
            return clamp01(1.0f - (1.0f - p) / d);
        case DualBrushMode::Darken:
            return std::min(p, d);
        case DualBrushMode::Subtract:
            return clamp01(p * (1.0f - d));
        default:
            return p * d;
    }
}

void BrushEngine::beginStroke(TiledLayerSurface& surface,
                              const NormalizedInputSample& firstSample,
                              const TiledLayerSurface* backdropSurface) {
    std::vector<ConstrainedPoint> single{{firstSample.docX, firstSample.docY}};
    beginStrokeMulti(surface, firstSample, single, backdropSurface);
}

void BrushEngine::continueStroke(TiledLayerSurface& surface,
                                 const NormalizedInputSample& sample,
                                 const TiledLayerSurface* backdropSurface) {
    std::vector<ConstrainedPoint> single{{sample.docX, sample.docY}};
    continueStrokeMulti(surface, sample, single, backdropSurface);
}

void BrushEngine::beginStrokeMulti(TiledLayerSurface& surface,
                                   const NormalizedInputSample& firstSample,
                                   const std::vector<ConstrainedPoint>& paths,
                                   const TiledLayerSurface* backdropSurface) {
    m_surfaceCols = surface.cols();
    m_surfaceRows = surface.rows();
    const std::size_t totalTiles = static_cast<std::size_t>(m_surfaceCols) * static_cast<std::size_t>(m_surfaceRows);
    if (m_strokeTiles.size() != totalTiles) {
        m_strokeTiles.resize(totalTiles);
    }
    for (int idx : m_touchedTileIndices) {
        auto& st = m_strokeTiles[static_cast<std::size_t>(idx)];
        st.active = false;
        st.beforeSnapshot.reset();
    }
    m_touchedTileIndices.clear();

    m_telemetry = StrokeTelemetry{};
    m_inStroke = true;
    m_rngState = (m_preset.seed != 0) ? m_preset.seed : 0x9E3779B97F4A7C15ULL;

    const std::size_t pathCount = std::max<std::size_t>(1, paths.size());
    m_paths.assign(pathCount, StrokePathState{});

    const double baseAngle = m_preset.angleDeg * kPi / 180.0;
    for (std::size_t i = 0; i < pathCount; ++i) {
        const double px = (i < paths.size()) ? paths[i].x : firstSample.docX;
        const double py = (i < paths.size()) ? paths[i].y : firstSample.docY;
        m_paths[i].lastX = px;
        m_paths[i].lastY = py;
        m_paths[i].lastDirAngleRad = baseAngle;
        m_paths[i].smoothDirX = std::cos(baseAngle);
        m_paths[i].smoothDirY = std::sin(baseAngle);
        m_paths[i].spacingPhase = 0.0;
        m_paths[i].distanceTraveledPx = 0.0;
        m_paths[i].rollingOffsetX = 0.0;
        m_paths[i].rollingOffsetY = 0.0;
        m_paths[i].startTimestampUs = firstSample.timestampUs;
        m_paths[i].elapsedTimeSec = 0.0;
        m_paths[i].dabIndex = 0;
        m_paths[i].dualSpacingPhase = 0.0;
        m_paths[i].dualDistanceSinceLastStampPx = 0.0;
        m_paths[i].lastDualDiamPx = 0.0;
        m_paths[i].hasDualAnchor = false;
        m_paths[i].hasMovedSinceDual = false;
        m_paths[i].hasLastSample = true;
        m_paths[i].lastSample = firstSample;
        m_paths[i].hasSmudgeColor = false;

        const int count = std::clamp(m_preset.scatterCount, 1, 8);
        for (int c = 0; c < count; ++c) {
            const double t0 = nowUs();
            const EvalDabParams params = evaluateSample(firstSample, m_paths[i].lastDirAngleRad, 0.0, 0.0, m_paths[i].dabIndex);
            const double t1 = nowUs();
            if (c == 0 && m_preset.dualBrushEnabled) {
                stampDualDabToMask(surface, px, py, params.diameterPx, m_paths[i].lastDirAngleRad);
                m_paths[i].lastDualDiamPx = params.diameterPx;
                m_paths[i].hasDualAnchor = true;
                m_paths[i].hasMovedSinceDual = false;
            }
            stampDab(surface,
                     m_paths[i],
                     px + params.scatterOffsetX,
                     py + params.scatterOffsetY,
                     params,
                     backdropSurface);
            const double t2 = nowUs();

            m_paths[i].dabIndex += 1;
            m_telemetry.dabsEmitted += 1;
            m_telemetry.totalBrushEvalUs += (t1 - t0);
            m_telemetry.totalRasterUs += (t2 - t1);
        }
    }
    m_telemetry.samplesProcessed += 1;
}

void BrushEngine::continueStrokeMulti(TiledLayerSurface& surface,
                                      const NormalizedInputSample& sample,
                                      const std::vector<ConstrainedPoint>& paths,
                                      const TiledLayerSurface* backdropSurface) {
    if (!m_inStroke || m_paths.empty()) {
        beginStrokeMulti(surface, sample, paths, backdropSurface);
        return;
    }

    const std::size_t pathCount = std::min(m_paths.size(), std::max<std::size_t>(1, paths.size()));
    int dabsThisSample = 0;

    for (std::size_t i = 0; i < pathCount; ++i) {
        auto& ps = m_paths[i];
        const double targetX = (i < paths.size()) ? paths[i].x : sample.docX;
        const double targetY = (i < paths.size()) ? paths[i].y : sample.docY;

        const double dx = targetX - ps.lastX;
        const double dy = targetY - ps.lastY;
        const double segLen = std::hypot(dx, dy);

        const double t0 = nowUs();
        const NormalizedInputSample prevSample = ps.hasLastSample ? ps.lastSample : sample;
        const int count = std::clamp(m_preset.scatterCount, 1, 8);
        double cursor = 0.0;
        double evalUs = 0.0;
        double rasterUs = 0.0;

        if (segLen > 1e-5) {
            const double ux = dx / segLen;
            const double uy = dy / segLen;
            constexpr int kSafetyMaxDabsPerSeg = 1000000;
            int dabsInSeg = 0;

            while (cursor < segLen && dabsInSeg < kSafetyMaxDabsPerSeg) {
                const double tCur = clamp01(cursor / segLen);
                const NormalizedInputSample curSample = interpolateSample(prevSample, sample, tCur);
                const double curElapsed = std::max(0.0, static_cast<double>(curSample.timestampUs - ps.startTimestampUs) * 1e-6);
                const double estStep0 = estimateSpacingPx(curSample, ps.lastDirAngleRad,
                                                          ps.distanceTraveledPx + cursor, curElapsed, ps.dabIndex);

                // Predictor de punto medio sin consumir RNG: evita huecos cuando el tamaño cae bruscamente
                const double remPhase = std::max(0.0, 1.0 - ps.spacingPhase);
                const double tMid = clamp01((cursor + remPhase * estStep0 * 0.5) / segLen);
                const NormalizedInputSample midSample = interpolateSample(prevSample, sample, tMid);
                const double midElapsed = std::max(0.0, static_cast<double>(midSample.timestampUs - ps.startTimestampUs) * 1e-6);
                const double estStepMid = estimateSpacingPx(midSample, ps.lastDirAngleRad,
                                                            ps.distanceTraveledPx + tMid * segLen, midElapsed, ps.dabIndex);
                const double localStep = std::max(0.5, (estStepMid < estStep0) ? estStepMid : 0.5 * (estStep0 + estStepMid));
                const double need = remPhase * localStep;

                if (cursor + need > segLen + 1e-9) {
                    const double remDist = segLen - cursor;
                    advanceSmoothDir(ps, ux, uy, remDist);
                    ps.spacingPhase = clamp01(ps.spacingPhase + remDist / localStep);
                    if (m_preset.dualBrushEnabled) {
                        const double dualDiam = std::max(2.0, ps.lastDualDiamPx * std::clamp(m_preset.dualSizeRatio, 0.15, 6.0));
                        const double dualStep = std::max(2.0, dualDiam * std::clamp(m_preset.dualSpacingRatio, 0.08, 2.0));
                        ps.dualSpacingPhase = clamp01(ps.dualSpacingPhase + remDist / dualStep);
                        ps.dualDistanceSinceLastStampPx += remDist;
                        if (remDist > 1e-4) ps.hasMovedSinceDual = true;
                    }
                    cursor = segLen;
                    break;
                }

                const double advanceDist = std::max(0.0, need);
                cursor += advanceDist;
                ps.spacingPhase = 0.0;
                ps.rollingOffsetX += ux * advanceDist;
                ps.rollingOffsetY += uy * advanceDist;
                advanceSmoothDir(ps, ux, uy, advanceDist);

                const double tSeg = clamp01(cursor / segLen);
                const NormalizedInputSample interp = interpolateSample(prevSample, sample, tSeg);
                const double anchorX = ps.lastX + ux * cursor;
                const double anchorY = ps.lastY + uy * cursor;
                const double dabDistPx = ps.distanceTraveledPx + cursor;
                const double dabElapsedSec = std::max(0.0, static_cast<double>(interp.timestampUs - ps.startTimestampUs) * 1e-6);

                for (int c = 0; c < count; ++c) {
                    const double e0 = nowUs();
                    // Evaluación independiente POR CADA HUELLA (elimina el efecto "oruga" / sellos clonados)
                    const EvalDabParams dabParams = evaluateSample(interp, ps.lastDirAngleRad, dabDistPx, dabElapsedSec, ps.dabIndex);
                    const double e1 = nowUs();
                    evalUs += (e1 - e0);

                    if (c == 0 && m_preset.dualBrushEnabled) {
                        const double refDiam = dabParams.diameterPx;
                        ps.lastDualDiamPx = refDiam;
                        const double dualStep = std::max(
                            2.0,
                            refDiam * std::clamp(m_preset.dualSizeRatio, 0.15, 6.0) *
                                std::clamp(m_preset.dualSpacingRatio, 0.08, 2.0));
                        ps.dualSpacingPhase += advanceDist / dualStep;
                        ps.dualDistanceSinceLastStampPx += advanceDist;
                        if (advanceDist > 1e-4) ps.hasMovedSinceDual = true;
                        if (!ps.hasDualAnchor || ps.dualSpacingPhase >= 1.0 - 1e-9) {
                            stampDualDabToMask(surface, anchorX, anchorY, refDiam, ps.lastDirAngleRad);
                            ps.hasDualAnchor = true;
                            ps.hasMovedSinceDual = false;
                            ps.dualDistanceSinceLastStampPx = 0.0;
                            ps.dualSpacingPhase = std::fmod(std::max(0.0, ps.dualSpacingPhase), 1.0);
                        }
                    }

                    const double px = anchorX + dabParams.scatterOffsetX;
                    const double py = anchorY + dabParams.scatterOffsetY;
                    stampDab(surface, ps, px, py, dabParams, backdropSurface);
                    const double r1 = nowUs();
                    rasterUs += (r1 - e1);
                    ps.dabIndex += 1;
                    ++dabsThisSample;
                }
                ++dabsInSeg;
            }
            ps.distanceTraveledPx += segLen;
        }

        ps.lastX = targetX;
        ps.lastY = targetY;
        ps.elapsedTimeSec = std::max(0.0, static_cast<double>(sample.timestampUs - ps.startTimestampUs) * 1e-6);
        ps.lastSample = sample;
        ps.hasLastSample = true;

        m_telemetry.totalBrushEvalUs += evalUs + (nowUs() - t0) * 0.0;
        m_telemetry.totalRasterUs += rasterUs;
    }

    m_telemetry.samplesProcessed += 1;
    m_telemetry.dabsEmitted += dabsThisSample;
}

StrokeTelemetry BrushEngine::endStroke(TiledLayerSurface& surface,
                                       std::uint64_t layerId,
                                       UndoStrokeEntry* outUndoEntry) {
    // Asegurar cobertura dual en la cola final solo cuando hubo desplazamiento significativo
    if (m_preset.dualBrushEnabled && m_inStroke) {
        for (const auto& ps : m_paths) {
            if (ps.hasMovedSinceDual && ps.lastDualDiamPx > 0.25) {
                const double dualStep = std::max(
                    2.0,
                    ps.lastDualDiamPx * std::clamp(m_preset.dualSizeRatio, 0.15, 6.0) *
                        std::clamp(m_preset.dualSpacingRatio, 0.08, 2.0));
                if (ps.dualDistanceSinceLastStampPx >= dualStep * 0.15) {
                    stampDualDabToMask(surface, ps.lastX, ps.lastY, ps.lastDualDiamPx, ps.lastDirAngleRad);
                }
            }
        }
    }

    if (outUndoEntry) {
        outUndoEntry->layerId = layerId;
        outUndoEntry->label = m_preset.isEraser ? "Borrador" : m_preset.name;
        outUndoEntry->deltas.clear();
        outUndoEntry->deltas.reserve(m_touchedTileIndices.size());
    }

    int touched = 0;
    for (int idx : m_touchedTileIndices) {
        auto& st = m_strokeTiles[static_cast<std::size_t>(idx)];
        if (st.active) {
            ++touched;
            if (outUndoEntry) {
                TileDelta d{};
                d.col = st.col;
                d.row = st.row;
                d.before = st.beforeSnapshot;
                d.after = surface.shareTileSnapshot(st.col, st.row);
                outUndoEntry->deltas.push_back(std::move(d));
            }
            st.active = false;
            st.beforeSnapshot.reset();
        }
    }
    m_touchedTileIndices.clear();
    m_paths.clear();
    m_inStroke = false;
    m_telemetry.dirtyTilesTouched = touched;
    return m_telemetry;
}

void BrushEngine::stampDab(TiledLayerSurface& surface,
                           StrokePathState& pathState,
                           double cx,
                           double cy,
                           const EvalDabParams& params,
                           const TiledLayerSurface* backdropSurface) {
    if (m_preset.family == BrushFamily::SmudgeMix && !m_preset.isEraser) {
        stampSmudgeDab(surface, pathState, cx, cy, params, backdropSurface);
    } else {
        stampColorDabIndirect(surface, pathState, cx, cy, params);
    }
}

void BrushEngine::stampColorDabIndirect(TiledLayerSurface& surface,
                                        const StrokePathState& pathState,
                                        double cx,
                                        double cy,
                                        const EvalDabParams& params) {
    (void)pathState;
    const double radius = params.diameterPx * 0.5;
    if (radius < 0.25) return;

    const double ry = std::max(0.35, radius * params.aspectRatio);
    const float cosA = static_cast<float>(std::cos(-params.angleRad));
    const float sinA = static_cast<float>(std::sin(-params.angleRad));
    const bool isCustomBitmap = (m_preset.tipKind == TipKind::CustomBitmap);
    // Para puntas rectangulares bitmap rotadas, expandir el bounding box para no recortar las 4 esquinas
    const double absC = std::abs(static_cast<double>(cosA));
    const double absS = std::abs(static_cast<double>(sinA));
    const double halfExtX = isCustomBitmap ? (absC * radius + absS * ry) : radius;
    const double halfExtY = isCustomBitmap ? (absS * radius + absC * ry) : radius;

    const int maxW = surface.widthPx() - 1;
    const int maxH = surface.heightPx() - 1;

    const int x0 = std::max(0, static_cast<int>(std::floor(cx - halfExtX - 1.5)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - halfExtY - 1.5)));
    const int x1 = std::min(maxW, static_cast<int>(std::ceil(cx + halfExtX + 1.5)));
    const int y1 = std::min(maxH, static_cast<int>(std::ceil(cy + halfExtY + 1.5)));
    if (x1 < x0 || y1 < y0) return;

    const float rxInv = 1.0f / static_cast<float>(radius);
    const float ryInv = 1.0f / static_cast<float>(ry);
    const float flowF = static_cast<float>(params.flow);
    const float strokeOpF = static_cast<float>(params.opacity);
    const bool isProcedural = (m_preset.tipKind == TipKind::ProceduralCircle ||
                               m_preset.tipKind == TipKind::ProceduralEllipse);
    const bool isCircularFast = (m_preset.tipKind == TipKind::ProceduralCircle && params.aspectRatio >= 0.99);
    const bool checkGrain = (m_preset.hasPaperGrain ||
                             m_preset.tipGrainStrength > 0.005 ||
                             m_preset.customGrainWidth > 0 ||
                             (m_paperType != PaperSurfaceType::None && m_preset.canvasAbsorption > 0.005));
    const bool isEraser = m_preset.isEraser;

    const float srcR = static_cast<float>(m_preset.color.r);
    const float srcG = static_cast<float>(m_preset.color.g);
    const float srcB = static_cast<float>(m_preset.color.b);

    const int col0 = x0 / kTileSize;
    const int col1 = x1 / kTileSize;
    const int row0 = y0 / kTileSize;
    const int row1 = y1 / kTileSize;

    for (int tr = row0; tr <= row1; ++tr) {
        for (int tc = col0; tc <= col1; ++tc) {
            const int tileIdx = tr * m_surfaceCols + tc;
            auto& scratch = m_strokeTiles[static_cast<std::size_t>(tileIdx)];
            ensureTileScratch(surface, tc, tr, tileIdx, scratch);

            std::uint8_t* tilePixels = surface.mutableTilePixels(tc, tr);
            if (!tilePixels || !scratch.beforeSnapshot) continue;
            const auto* base = scratch.beforeSnapshot->data();
            const float* dualBuf = (m_preset.dualBrushEnabled && scratch.dualMask.size() == kTilePixelCount)
                ? scratch.dualMask.data()
                : nullptr;

            const int tileOriginX = tc * kTileSize;
            const int tileOriginY = tr * kTileSize;
            const int lx0 = std::max(0, x0 - tileOriginX);
            const int lx1 = std::min(kTileSize - 1, x1 - tileOriginX);
            const int ly0 = std::max(0, y0 - tileOriginY);
            const int ly1 = std::min(kTileSize - 1, y1 - tileOriginY);

            const float fcx = static_cast<float>(cx);
            const float fcy = static_cast<float>(cy);

            for (int ly = ly0; ly <= ly1; ++ly) {
                const int docY = tileOriginY + ly;
                const float py = static_cast<float>(docY) - fcy;
                const int rowBaseIdx = ly * kTileSize;
                for (int lx = lx0; lx <= lx1; ++lx) {
                    const int docX = tileOriginX + lx;
                    const float px = static_cast<float>(docX) - fcx;
                    float mask = 0.0f;

                    float texU = 0.0f;
                    float texV = 0.0f;
                    if (isCircularFast) {
                        const float rSq = (px * px + py * py) * (rxInv * rxInv);
                        if (rSq >= 1.0f) continue;
                        texU = px * rxInv;
                        texV = py * ryInv;
                        mask = sampleRadialLut(rSq);
                    } else {
                        const float u = (px * cosA - py * sinA) * rxInv;
                        const float v = (px * sinA + py * cosA) * ryInv;
                        texU = u;
                        texV = v;
                        const float rSq = u * u + v * v;
                        if (isProcedural) {
                            if (rSq >= 1.0f) continue;
                            mask = sampleRadialLut(rSq);
                        } else {
                            if (m_preset.tipKind != TipKind::CustomBitmap && rSq >= 1.0f) continue;
                            if (std::abs(u) > 1.08f || std::abs(v) > 1.08f) continue;
                            mask = sampleBitmapTip(m_preset.tipKind,
                                                   u,
                                                   v,
                                                   params.flipX,
                                                   params.flipY,
                                                   static_cast<float>(params.diameterPx),
                                                   static_cast<float>(ry * 2.0));
                        }
                    }

                    if (mask <= 0.001f) continue;

                    const int idx = rowBaseIdx + lx;
                    float toothCeiling = 1.0f;
                    float loadDelta = 0.0f;
                    if (checkGrain && !isEraser) {
                        const SurfaceAnchorMode anchor = (m_preset.surfaceConfig.materialAnchor == SurfaceAnchorMode::Auto)
                            ? ((m_preset.grainMode == GrainMode::Rolling) ? SurfaceAnchorMode::Rolling : SurfaceAnchorMode::DocumentAnchored)
                            : m_preset.surfaceConfig.materialAnchor;
                        double texX = static_cast<double>(docX);
                        double texY = static_cast<double>(docY);
                        if (anchor == SurfaceAnchorMode::Rolling) {
                            const double gScale = std::clamp(m_preset.tipGrainScale, 0.2, 4.0);
                            const double spanX = static_cast<double>(
                                m_preset.customGrainWidth > 0 ? m_preset.customGrainWidth : 256) * gScale;
                            const double spanY = static_cast<double>(
                                m_preset.customGrainHeight > 0 ? m_preset.customGrainHeight : 256) * gScale;
                            const double rOffX = std::fmod(pathState.rollingOffsetX, std::max(1.0, spanX));
                            const double rOffY = std::fmod(pathState.rollingOffsetY, std::max(1.0, spanY));
                            // Restar el desplazamiento acumulado evita cancelar docX-cx (que convertiría Rolling en Texturized)
                            texX = static_cast<double>(texU) * radius - rOffX;
                            texY = static_cast<double>(texV) * ry - rOffY;
                        } else if (anchor == SurfaceAnchorMode::StampAnchored) {
                            texX = static_cast<double>(texU) * radius;
                            texY = static_cast<double>(texV) * ry;
                        }
                        const float priorLayerAlpha = static_cast<float>(base[static_cast<std::size_t>(idx) * 4ULL + 3]) * (1.0f / 255.0f);
                        const float strokeLoad = (scratch.materialLoad.size() == kTilePixelCount)
                            ? scratch.materialLoad[static_cast<std::size_t>(idx)]
                            : scratch.accumAlpha[static_cast<std::size_t>(idx)];
                        const float accumDensity = clamp01(priorLayerAlpha + strokeLoad * (1.0f - priorLayerAlpha));

                        mask = sampleGrainAtDoc(docX,
                                                docY,
                                                texX,
                                                texY,
                                                mask,
                                                params.pressure01,
                                                flowF,
                                                accumDensity,
                                                pathState.smoothDirX,
                                                pathState.smoothDirY,
                                                pathState.dabIndex,
                                                params.depthJitter01,
                                                &toothCeiling,
                                                &loadDelta,
                                                params.textureStrengthScale,
                                                params.textureDepthScale);
                        if (mask <= 0.001f) continue;
                    }

                    const float prevAcc = scratch.accumAlpha[static_cast<std::size_t>(idx)];
                    const float candidateAcc = clamp01(prevAcc + (mask * flowF) * (1.0f - prevAcc));
                    const float nextAcc = std::max(prevAcc, std::min(toothCeiling, candidateAcc));
                    if (nextAcc <= prevAcc + 1e-4f) continue;

                    scratch.accumAlpha[static_cast<std::size_t>(idx)] = nextAcc;
                    if (loadDelta > 0.0f && scratch.materialLoad.size() == kTilePixelCount) {
                        const float prevLoad = scratch.materialLoad[static_cast<std::size_t>(idx)];
                        scratch.materialLoad[static_cast<std::size_t>(idx)] = clamp01(prevLoad + loadDelta * (1.0f - prevLoad));
                    }
                    float effOpF = strokeOpF;
                    if (scratch.strokeOpacity.size() == kTilePixelCount && needsStrokeOpacityBuffer()) {
                        const float prevOp = scratch.strokeOpacity[static_cast<std::size_t>(idx)];
                        effOpF = std::max(prevOp, strokeOpF);
                        scratch.strokeOpacity[static_cast<std::size_t>(idx)] = effOpF;
                    }
                    const float effAcc = dualBuf
                        ? combineDualMask(nextAcc, dualBuf[static_cast<std::size_t>(idx)], m_preset.dualBrushMode)
                        : nextAcc;
                    writeCompositedPixel(tilePixels, base, idx, effAcc * effOpF, srcR, srcG, srcB, isEraser);
                }
            }

            surface.markTileDirty(tc, tr, DirtyRect{lx0, ly0, lx1 - lx0 + 1, ly1 - ly0 + 1}, true);
        }
    }
}

void BrushEngine::stampSmudgeDab(TiledLayerSurface& surface,
                                 StrokePathState& pathState,
                                 double cx,
                                 double cy,
                                 const EvalDabParams& params,
                                 const TiledLayerSurface* backdropSurface) {
    const double radius = params.diameterPx * 0.5;
    if (radius < 0.5) return;

    float underR = 0.0f, underG = 0.0f, underB = 0.0f, underA = 0.0f;
    surface.sampleAverageColor(cx, cy, radius, underR, underG, underB, underA);
    if (underA < 0.05f && backdropSurface != nullptr) {
        backdropSurface->sampleAverageColor(cx, cy, radius, underR, underG, underB, underA);
    }

    if (!pathState.hasSmudgeColor) {
        if (underA > 0.05f) {
            pathState.smudgeR = underR;
            pathState.smudgeG = underG;
            pathState.smudgeB = underB;
        } else {
            pathState.smudgeR = static_cast<float>(m_preset.color.r) / 255.0f;
            pathState.smudgeG = static_cast<float>(m_preset.color.g) / 255.0f;
            pathState.smudgeB = static_cast<float>(m_preset.color.b) / 255.0f;
        }
        pathState.hasSmudgeColor = true;
    } else if (underA > 0.05f) {
        const float carry = static_cast<float>(clamp01(m_preset.smudgeLength));
        pathState.smudgeR = pathState.smudgeR * carry + underR * (1.0f - carry);
        pathState.smudgeG = pathState.smudgeG * carry + underG * (1.0f - carry);
        pathState.smudgeB = pathState.smudgeB * carry + underB * (1.0f - carry);
    }

    const float cr = static_cast<float>(clamp01(m_preset.colorRate));
    const float fgR = static_cast<float>(m_preset.color.r) / 255.0f;
    const float fgG = static_cast<float>(m_preset.color.g) / 255.0f;
    const float fgB = static_cast<float>(m_preset.color.b) / 255.0f;

    const float paintR = (pathState.smudgeR * (1.0f - cr) + fgR * cr) * 255.0f;
    const float paintG = (pathState.smudgeG * (1.0f - cr) + fgG * cr) * 255.0f;
    const float paintB = (pathState.smudgeB * (1.0f - cr) + fgB * cr) * 255.0f;

    const double ry = std::max(0.35, radius * params.aspectRatio);
    const float cosA = static_cast<float>(std::cos(-params.angleRad));
    const float sinA = static_cast<float>(std::sin(-params.angleRad));
    const bool isCustomBitmap = (m_preset.tipKind == TipKind::CustomBitmap);
    const double absC = std::abs(static_cast<double>(cosA));
    const double absS = std::abs(static_cast<double>(sinA));
    const double halfExtX = isCustomBitmap ? (absC * radius + absS * ry) : radius;
    const double halfExtY = isCustomBitmap ? (absS * radius + absC * ry) : radius;

    const int maxW = surface.widthPx() - 1;
    const int maxH = surface.heightPx() - 1;
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - halfExtX - 1.5)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - halfExtY - 1.5)));
    const int x1 = std::min(maxW, static_cast<int>(std::ceil(cx + halfExtX + 1.5)));
    const int y1 = std::min(maxH, static_cast<int>(std::ceil(cy + halfExtY + 1.5)));
    if (x1 < x0 || y1 < y0) return;

    const float rxInv = 1.0f / static_cast<float>(radius);
    const float ryInv = 1.0f / static_cast<float>(ry);
    const float mixStrength = clamp01(static_cast<float>(params.flow * params.opacity));
    const bool checkGrain = (m_preset.hasPaperGrain ||
                             m_preset.tipGrainStrength > 0.005 ||
                             m_preset.customGrainWidth > 0 ||
                             (m_paperType != PaperSurfaceType::None && m_preset.canvasAbsorption > 0.005));

    const int col0 = x0 / kTileSize;
    const int col1 = x1 / kTileSize;
    const int row0 = y0 / kTileSize;
    const int row1 = y1 / kTileSize;

    for (int tr = row0; tr <= row1; ++tr) {
        for (int tc = col0; tc <= col1; ++tc) {
            const int tileIdx = tr * m_surfaceCols + tc;
            auto& scratch = m_strokeTiles[static_cast<std::size_t>(tileIdx)];
            ensureTileScratch(surface, tc, tr, tileIdx, scratch);

            std::uint8_t* tilePixels = surface.mutableTilePixels(tc, tr);
            if (!tilePixels) continue;
            const float* dualBuf = (m_preset.dualBrushEnabled && scratch.dualMask.size() == kTilePixelCount)
                ? scratch.dualMask.data()
                : nullptr;

            const int tileOriginX = tc * kTileSize;
            const int tileOriginY = tr * kTileSize;
            const int lx0 = std::max(0, x0 - tileOriginX);
            const int lx1 = std::min(kTileSize - 1, x1 - tileOriginX);
            const int ly0 = std::max(0, y0 - tileOriginY);
            const int ly1 = std::min(kTileSize - 1, y1 - tileOriginY);

            const float fcx = static_cast<float>(cx);
            const float fcy = static_cast<float>(cy);

            for (int ly = ly0; ly <= ly1; ++ly) {
                const int docY = tileOriginY + ly;
                const float py = static_cast<float>(docY) - fcy;
                const int rowBaseIdx = ly * kTileSize;
                for (int lx = lx0; lx <= lx1; ++lx) {
                    const int docX = tileOriginX + lx;
                    const float px = static_cast<float>(docX) - fcx;
                    const float u = (px * cosA - py * sinA) * rxInv;
                    const float v = (px * sinA + py * cosA) * ryInv;
                    if (!isCustomBitmap && (u * u + v * v) >= 1.0f) continue;
                    if (std::abs(u) > 1.08f || std::abs(v) > 1.08f) continue;

                    float mask = sampleBitmapTip(m_preset.tipKind,
                                                 u,
                                                 v,
                                                 params.flipX,
                                                 params.flipY,
                                                 static_cast<float>(params.diameterPx),
                                                 static_cast<float>(std::max(0.35, radius * params.aspectRatio) * 2.0));
                    if (dualBuf) {
                        mask = combineDualMask(mask, dualBuf[static_cast<std::size_t>(rowBaseIdx + lx)], m_preset.dualBrushMode);
                    }
                    if (checkGrain) {
                        const double sRy = std::max(0.35, radius * params.aspectRatio);
                        const SurfaceAnchorMode anchor = (m_preset.surfaceConfig.materialAnchor == SurfaceAnchorMode::Auto)
                            ? ((m_preset.grainMode == GrainMode::Rolling) ? SurfaceAnchorMode::Rolling : SurfaceAnchorMode::DocumentAnchored)
                            : m_preset.surfaceConfig.materialAnchor;
                        double texX = static_cast<double>(docX);
                        double texY = static_cast<double>(docY);
                        if (anchor == SurfaceAnchorMode::Rolling) {
                            const double gScale = std::clamp(m_preset.tipGrainScale, 0.2, 4.0);
                            const double spanX = static_cast<double>(
                                m_preset.customGrainWidth > 0 ? m_preset.customGrainWidth : 256) * gScale;
                            const double spanY = static_cast<double>(
                                m_preset.customGrainHeight > 0 ? m_preset.customGrainHeight : 256) * gScale;
                            const double rOffX = std::fmod(pathState.rollingOffsetX, std::max(1.0, spanX));
                            const double rOffY = std::fmod(pathState.rollingOffsetY, std::max(1.0, spanY));
                            texX = static_cast<double>(u) * radius - rOffX;
                            texY = static_cast<double>(v) * sRy - rOffY;
                        } else if (anchor == SurfaceAnchorMode::StampAnchored) {
                            texX = static_cast<double>(u) * radius;
                            texY = static_cast<double>(v) * sRy;
                        }
                        const int sIdx = rowBaseIdx + lx;
                        const float priorAlpha = static_cast<float>(tilePixels[static_cast<std::size_t>(sIdx) * 4ULL + 3]) * (1.0f / 255.0f);
                        float loadDelta = 0.0f;
                        mask = sampleGrainAtDoc(docX,
                                                docY,
                                                texX,
                                                texY,
                                                mask,
                                                params.pressure01,
                                                static_cast<float>(params.flow),
                                                priorAlpha,
                                                pathState.smoothDirX,
                                                pathState.smoothDirY,
                                                pathState.dabIndex,
                                                params.depthJitter01,
                                                nullptr,
                                                &loadDelta,
                                                params.textureStrengthScale,
                                                params.textureDepthScale);
                        if (loadDelta > 0.0f && scratch.materialLoad.size() == kTilePixelCount) {
                            const float prevLoad = scratch.materialLoad[static_cast<std::size_t>(sIdx)];
                            scratch.materialLoad[static_cast<std::size_t>(sIdx)] = clamp01(prevLoad + loadDelta * (1.0f - prevLoad));
                        }
                    }
                    const float alpha = clamp01(mask * mixStrength);
                    if (alpha <= 0.002f) continue;

                    const std::size_t off = (static_cast<std::size_t>(rowBaseIdx + lx)) * 4ULL;
                    const float dstA = static_cast<float>(tilePixels[off + 3]) * (1.0f / 255.0f);
                    if (dstA >= 0.999f) {
                        const float invA = 1.0f - alpha;
                        tilePixels[off + 0] = static_cast<std::uint8_t>(std::lround(tilePixels[off + 0] * invA + paintR * alpha));
                        tilePixels[off + 1] = static_cast<std::uint8_t>(std::lround(tilePixels[off + 1] * invA + paintG * alpha));
                        tilePixels[off + 2] = static_cast<std::uint8_t>(std::lround(tilePixels[off + 2] * invA + paintB * alpha));
                        tilePixels[off + 3] = 255;
                    } else if (dstA <= 0.001f) {
                        tilePixels[off + 0] = static_cast<std::uint8_t>(std::lround(paintR));
                        tilePixels[off + 1] = static_cast<std::uint8_t>(std::lround(paintG));
                        tilePixels[off + 2] = static_cast<std::uint8_t>(std::lround(paintB));
                        tilePixels[off + 3] = static_cast<std::uint8_t>(std::lround(alpha * 255.0f));
                    } else {
                        const float dstWeight = dstA * (1.0f - alpha);
                        const float outA = alpha + dstWeight;
                        const float invOut = (outA > 1e-5f) ? (1.0f / outA) : 0.0f;
                        tilePixels[off + 0] = static_cast<std::uint8_t>(std::lround((paintR * alpha + tilePixels[off + 0] * dstWeight) * invOut));
                        tilePixels[off + 1] = static_cast<std::uint8_t>(std::lround((paintG * alpha + tilePixels[off + 1] * dstWeight) * invOut));
                        tilePixels[off + 2] = static_cast<std::uint8_t>(std::lround((paintB * alpha + tilePixels[off + 2] * dstWeight) * invOut));
                        tilePixels[off + 3] = static_cast<std::uint8_t>(std::lround(clamp01(outA) * 255.0f));
                    }
                }
            }
            surface.markTileDirty(tc, tr, DirtyRect{lx0, ly0, lx1 - lx0 + 1, ly1 - ly0 + 1}, true);
        }
    }
}

} // namespace studio
