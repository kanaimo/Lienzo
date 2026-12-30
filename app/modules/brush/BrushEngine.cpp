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
        p.canvasAbsorption = 0.18;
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
        p.canvasAbsorption = 0.22;
        p.pressureToSize = {true, 0.0, 1.0, 1.15, 0.35, 1.0, false};
        p.color = {24, 28, 36, 255};
        presets.push_back(p);
    }

    // 7. Aerógrafo Suave (LUT radial ultra limpio, acumulación gradual)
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
        p.canvasAbsorption = 0.32;
        p.wetDilution = 0.20;
        p.pressureToSize = {true, 0.0, 1.0, 1.0, 0.55, 1.0, false};
        p.pressureToOpacity = {false, 0.0, 1.0, 1.0, 1.0, 1.0, false};
        p.pressureToFlow = {true, 0.0, 1.0, 1.25, 0.10, 1.0, false};
        p.color = {35, 108, 200, 255};
        presets.push_back(p);
    }

    // 8. Pincel Óleo / Mezcla (cerdas + arrastre suave + absorción húmeda del papel)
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

PresetCompatibilityReport BrushEngine::buildCompatibilityReport(
    const BrushPreset& preset,
    const InputCapabilities& caps) {
    PresetCompatibilityReport r{};
    r.presetId = preset.id;
    r.presetName = preset.name;
    r.backendType = preset.backendType;

    r.conservedParams = {
        "baseSizePx", "opacity", "flow", "spacingRatio",
        "tipKind", "aspectRatio", "pressureCurves", "seedDeterminism"
    };
    if (preset.hasPaperGrain) {
        r.conservedParams.push_back("paperGrainSpaceAnchored");
    }
    if (preset.family == BrushFamily::SmudgeMix) {
        r.conservedParams.push_back("smudgeLength");
        r.conservedParams.push_back("colorRate");
    }
    if (preset.tiltToSize.enabled || preset.tiltToAspect > 0.0) {
        if (caps.hasTiltX || caps.hasTiltY) {
            r.conservedParams.push_back("tiltDynamics");
        } else {
            r.missingInputAxes.push_back("tiltX/tiltY");
        }
    }
    if (!caps.hasTwist) {
        r.missingInputAxes.push_back("twist (ausente en hardware)");
    }
    if (!caps.hasPressure && preset.pressureToSize.enabled) {
        r.missingInputAxes.push_back("pressure");
    }

    r.approximatedParams = preset.approximatedParams;
    r.unsupportedParams = preset.unsupportedParams;
    return r;
}

void BrushEngine::setPreset(const BrushPreset& preset) {
    m_preset = preset;
    rebuildRadialLut(static_cast<float>(m_preset.hardness));
}

void BrushEngine::setPaperSurface(const SurfaceSystem* surface,
                                  PaperSurfaceType type,
                                  double docGrainScale,
                                  double docGrainStrength,
                                  double docContrast,
                                  double docBrightness) noexcept {
    m_paperSurface = surface;
    m_paperType = type;
    m_docGrainScale = std::clamp(docGrainScale, 0.2, 4.0);
    m_docGrainStrength = clamp01(docGrainStrength);
    m_docContrast = std::clamp(docContrast, 0.25, 2.5);
    m_docBrightness = std::clamp(docBrightness, -0.5, 0.5);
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

BrushEngine::EvalDabParams BrushEngine::evaluateSample(const NormalizedInputSample& s, double dirAngleRad) {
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
        sizeScale *= std::max(0.25, 1.0 + r * m_preset.sizeJitter);
    }

    out.diameterPx = std::max(1.0, m_preset.baseSizePx * sizeScale);

    // Aspecto elíptico: parte del preset base y puede aplanarse con tilt
    double aspect = std::clamp(m_preset.aspectRatio, 0.12, 1.0);
    if (hasTilt && m_preset.tiltToAspect > 0.001) {
        const double tiltNorm = clamp01(tiltMag / 60.0);
        aspect = std::clamp(aspect * (1.0 - tiltNorm * m_preset.tiltToAspect * 0.65), 0.18, 1.0);
    }
    out.aspectRatio = aspect;

    double opJitterMul = 1.0;
    if (m_preset.opacityJitter > 0.001) {
        opJitterMul = std::max(0.2, 1.0 - nextUnitRand() * m_preset.opacityJitter);
    }
    out.opacity = clamp01(m_preset.opacity * m_preset.pressureToOpacity.evaluate(p) * opJitterMul);
    out.flow = clamp01(m_preset.flow * m_preset.pressureToFlow.evaluate(p));
    out.spacingPx = std::max(0.5, out.diameterPx * std::max(0.03, m_preset.spacingRatio));

    if (m_preset.followStrokeDirection) {
        out.angleRad = dirAngleRad;
    } else if (hasTilt && tiltMag > 3.0 && m_preset.tiltToAngle > 0.05) {
        const double baseRad = m_preset.angleDeg * kPi / 180.0;
        out.angleRad = baseRad + (tiltAzimuth - baseRad) * clamp01(m_preset.tiltToAngle);
    } else if (s.twistDeg.has_value()) {
        out.angleRad = (*s.twistDeg) * kPi / 180.0;
    } else {
        out.angleRad = m_preset.angleDeg * kPi / 180.0;
    }

    if (m_preset.rotationJitter > 0.001) {
        const double jr = (nextUnitRand() * 2.0 - 1.0) * kPi * m_preset.rotationJitter;
        out.angleRad += jr;
    }

    if (m_preset.scatterRatio > 0.0) {
        const double r1 = nextUnitRand() * 2.0 - 1.0;
        const double r2 = nextUnitRand() * 2.0 - 1.0;
        const double maxOffset = out.diameterPx * m_preset.scatterRatio;
        out.scatterOffsetX = r1 * maxOffset;
        out.scatterOffsetY = r2 * maxOffset;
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

float BrushEngine::sampleBitmapTip(TipKind kind, float u, float v) const noexcept {
    if (kind == TipKind::CustomBitmap &&
        m_preset.customTipWidth > 0 &&
        m_preset.customTipHeight > 0 &&
        m_preset.customTipAlpha.size() >= static_cast<std::size_t>(m_preset.customTipWidth * m_preset.customTipHeight)) {
        const int cw = m_preset.customTipWidth;
        const int ch = m_preset.customTipHeight;
        const float fx = clamp01((u + 1.0f) * 0.5f) * static_cast<float>(cw - 1);
        const float fy = clamp01((v + 1.0f) * 0.5f) * static_cast<float>(ch - 1);
        const int x0 = static_cast<int>(fx);
        const int y0 = static_cast<int>(fy);
        const int x1 = std::min(cw - 1, x0 + 1);
        const int y1 = std::min(ch - 1, y0 + 1);
        const float tx = fx - static_cast<float>(x0);
        const float ty = fy - static_cast<float>(y0);
        const float v00 = m_preset.customTipAlpha[static_cast<std::size_t>(y0 * cw + x0)];
        const float v10 = m_preset.customTipAlpha[static_cast<std::size_t>(y0 * cw + x1)];
        const float v01 = m_preset.customTipAlpha[static_cast<std::size_t>(y1 * cw + x0)];
        const float v11 = m_preset.customTipAlpha[static_cast<std::size_t>(y1 * cw + x1)];
        const float a = v00 + (v10 - v00) * tx;
        const float b = v01 + (v11 - v01) * tx;
        return a + (b - a) * ty;
    }

    const float fx = clamp01((u + 1.0f) * 0.5f) * static_cast<float>(kTipBitmapDim - 1);
    const float fy = clamp01((v + 1.0f) * 0.5f) * static_cast<float>(kTipBitmapDim - 1);
    const int x0 = static_cast<int>(fx);
    const int y0 = static_cast<int>(fy);
    const int x1 = std::min(kTipBitmapDim - 1, x0 + 1);
    const int y1 = std::min(kTipBitmapDim - 1, y0 + 1);
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);

    const auto& buf = (kind == TipKind::BitmapGraphite)
        ? m_graphiteTip
        : (kind == TipKind::BitmapCharcoal
               ? m_charcoalTip
               : (kind == TipKind::BitmapChalk ? m_chalkTip : m_bristleTip));
    const float v00 = buf[static_cast<std::size_t>(y0 * kTipBitmapDim + x0)];
    const float v10 = buf[static_cast<std::size_t>(y0 * kTipBitmapDim + x1)];
    const float v01 = buf[static_cast<std::size_t>(y1 * kTipBitmapDim + x0)];
    const float v11 = buf[static_cast<std::size_t>(y1 * kTipBitmapDim + x1)];
    const float a = v00 + (v10 - v00) * tx;
    const float b = v01 + (v11 - v01) * tx;
    return a + (b - a) * ty;
}

float BrushEngine::sampleIntrinsicBrushGrain(double docX,
                                             double docY,
                                             float rawMask,
                                             float pressure01) const noexcept {
    const float ownStr = clamp01(static_cast<float>(m_preset.tipGrainStrength));
    const bool hasCustomTex = (m_preset.customGrainWidth > 0 &&
                               m_preset.customGrainHeight > 0 &&
                               m_preset.customGrainAlpha.size() >=
                                   static_cast<std::size_t>(m_preset.customGrainWidth * m_preset.customGrainHeight));
    if (ownStr <= 0.005f && !hasCustomTex) {
        return rawMask;
    }

    const double ownScale = std::clamp(m_preset.tipGrainScale, 0.2, 4.0);
    float g = 1.0f;

    if (hasCustomTex) {
        const int gw = m_preset.customGrainWidth;
        const int gh = m_preset.customGrainHeight;
        const double sx = docX / ownScale;
        const double sy = docY / ownScale;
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
        const float sx = static_cast<float>(docX / ownScale) * 0.65f;
        const float sy = static_cast<float>(docY / ownScale) * 0.65f;
        g = 0.58f * valueNoise2D(sx, sy) + 0.42f * valueNoise2D(sx * 2.4f + 31.0f, sy * 2.4f + 17.0f);
    }

    const float contrast = static_cast<float>(std::clamp(m_preset.tipGrainContrast, 0.25, 2.5));
    const float gCal = clamp01((g - 0.5f) * contrast + 0.5f);
    const float pressFill = clamp01(0.25f + pressure01 * 0.45f);
    const float cutoff = (1.0f - rawMask) * (1.0f - pressFill * 0.35f);
    const float tooth = clamp01((gCal - cutoff) * 2.15f);
    const float effStr = hasCustomTex ? std::max(ownStr, 0.45f) : ownStr;
    return clamp01(rawMask * ((1.0f - effStr) + effStr * tooth));
}

float BrushEngine::sampleGrainAtDoc(double docX,
                                    double docY,
                                    float rawMask,
                                    float pressure01,
                                    float* outToothCeiling) const noexcept {
    // Capa 1 (Textura propia del pincel): tiza, crayón, grafito o patrón embebido (.kpp/.abr)
    float mask = sampleIntrinsicBrushGrain(docX, docY, rawMask, pressure01);

    // Capa 2 (Textura universal del lienzo): se combina orgánicamente según canvasAbsorption
    PaperSurfaceType effectiveType = m_paperType;
    const double absorption = std::clamp(m_preset.canvasAbsorption, 0.0, 1.5);
    double effectiveStrength = 0.0;

    if (effectiveType != PaperSurfaceType::None && absorption > 0.005) {
        const double baseFloor = m_preset.hasPaperGrain ? 0.68 : 0.48;
        effectiveStrength = clamp01(std::max(m_preset.grainStrength, baseFloor) * m_docGrainStrength * absorption);
    } else if (m_preset.hasPaperGrain && m_preset.tipGrainStrength <= 0.01 && absorption > 0.01) {
        // Fallback suave cuando un pincel texturizado clásico se usa sobre lienzo liso
        effectiveType = PaperSurfaceType::FineBristol;
        effectiveStrength = clamp01(m_preset.grainStrength * 0.55 * absorption);
    } else {
        if (outToothCeiling) {
            if (m_preset.tipGrainStrength > 0.30) {
                const float gMask = sampleIntrinsicBrushGrain(docX, docY, 0.72f, pressure01);
                *outToothCeiling = clamp01(0.32f + gMask * 0.72f);
            } else {
                *outToothCeiling = 1.0f;
            }
        }
        return mask;
    }

    const bool isWet = (m_preset.family == BrushFamily::Airbrush ||
                        m_preset.family == BrushFamily::SmudgeMix ||
                        m_preset.wetDilution > 0.35);
    const double effectiveScale = std::clamp(m_preset.grainScale * m_docGrainScale, 0.25, 4.0);

    if (m_paperSurface != nullptr) {
        float mod = m_paperSurface->modulateMask(
            effectiveType,
            docX,
            docY,
            effectiveScale,
            mask,
            effectiveStrength,
            m_docContrast,
            m_docBrightness,
            isWet,
            pressure01);

        if (isWet && m_preset.wetDilution > 0.02) {
            const float dil = clamp01(static_cast<float>(m_preset.wetDilution));
            const float edgeHalo = (mask < 0.45f) ? (1.0f + dil * 0.16f) : (1.0f - dil * 0.08f);
            mod = clamp01(mod * edgeHalo);
        }

        if (outToothCeiling) {
            if (!isWet && m_paperType != PaperSurfaceType::None && effectiveStrength >= 0.38) {
                const float hRaw = m_paperSurface->sampleHeight(effectiveType, docX, docY, effectiveScale);
                const float h = SurfaceSystem::calibrateHeight(hRaw, m_docContrast, m_docBrightness);
                const float ceilMin = clamp01(0.16f + pressure01 * 0.42f);
                *outToothCeiling = clamp01(ceilMin + (1.0f - ceilMin) * clamp01(h * 1.25f));
            } else {
                *outToothCeiling = 1.0f;
            }
        }
        return mod;
    }

    if (outToothCeiling) *outToothCeiling = 1.0f;
    return mask;
}

void BrushEngine::spawnDualStamp(StrokePathState& pathState,
                                 double cx,
                                 double cy,
                                 double primaryDiameterPx) {
    if (!m_preset.dualBrushEnabled) return;
    const double dualRatio = std::clamp(m_preset.dualSizeRatio, 0.15, 6.0);
    const double dualDiam = std::max(2.0, primaryDiameterPx * dualRatio);
    const double dualRadius = dualDiam * 0.5;
    const double dualAspect = std::clamp(m_preset.dualAspectRatio, 0.12, 1.0);
    const double baseAngleRad = m_preset.dualAngleDeg * kPi / 180.0;
    const int count = std::clamp(m_preset.dualCount, 1, 6);
    const double maxScatter = dualDiam * std::clamp(m_preset.dualScatterRatio, 0.0, 2.0);

    for (int i = 0; i < count; ++i) {
        DualStamp ds{};
        const double ox = (maxScatter > 0.001) ? ((nextUnitRand() * 2.0 - 1.0) * maxScatter) : 0.0;
        const double oy = (maxScatter > 0.001) ? ((nextUnitRand() * 2.0 - 1.0) * maxScatter) : 0.0;
        ds.cx = cx + ox;
        ds.cy = cy + oy;
        ds.rxInv = 1.0f / static_cast<float>(dualRadius);
        ds.ryInv = 1.0f / static_cast<float>(std::max(0.5, dualRadius * dualAspect));
        const double angle = baseAngleRad + ((m_preset.dualScatterRatio > 0.01) ? (nextUnitRand() * 2.0 - 1.0) * 0.35 : 0.0);
        ds.cosA = static_cast<float>(std::cos(-angle));
        ds.sinA = static_cast<float>(std::sin(-angle));
        ds.flipX = m_preset.dualFlipX;

        if (pathState.dualStamps.size() >= 8) {
            pathState.dualStamps.erase(pathState.dualStamps.begin());
        }
        pathState.dualStamps.push_back(ds);
    }
    pathState.hasDualAnchor = true;
}

float BrushEngine::sampleDualTipLocal(float u, float v) const noexcept {
    if (m_preset.dualTipKind == TipKind::CustomBitmap &&
        m_preset.dualTipWidth > 0 &&
        m_preset.dualTipHeight > 0 &&
        m_preset.dualTipAlpha.size() >=
            static_cast<std::size_t>(m_preset.dualTipWidth * m_preset.dualTipHeight)) {
        const int cw = m_preset.dualTipWidth;
        const int ch = m_preset.dualTipHeight;
        const float fx = clamp01((u + 1.0f) * 0.5f) * static_cast<float>(cw - 1);
        const float fy = clamp01((v + 1.0f) * 0.5f) * static_cast<float>(ch - 1);
        const int x0 = static_cast<int>(fx);
        const int y0 = static_cast<int>(fy);
        const int x1 = std::min(cw - 1, x0 + 1);
        const int y1 = std::min(ch - 1, y0 + 1);
        const float tx = fx - static_cast<float>(x0);
        const float ty = fy - static_cast<float>(y0);
        const float v00 = m_preset.dualTipAlpha[static_cast<std::size_t>(y0 * cw + x0)];
        const float v10 = m_preset.dualTipAlpha[static_cast<std::size_t>(y0 * cw + x1)];
        const float v01 = m_preset.dualTipAlpha[static_cast<std::size_t>(y1 * cw + x0)];
        const float v11 = m_preset.dualTipAlpha[static_cast<std::size_t>(y1 * cw + x1)];
        const float a = v00 + (v10 - v00) * tx;
        const float b = v01 + (v11 - v01) * tx;
        return clamp01(a + (b - a) * ty);
    }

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

    return sampleBitmapTip(m_preset.dualTipKind, u, v);
}

float BrushEngine::sampleDualMaskAtDoc(const StrokePathState& pathState,
                                       double docX,
                                       double docY) const noexcept {
    if (!m_preset.dualBrushEnabled || pathState.dualStamps.empty()) {
        return 1.0f;
    }
    float combined = 0.0f;
    for (const auto& ds : pathState.dualStamps) {
        const float px = static_cast<float>(docX - ds.cx);
        const float py = static_cast<float>(docY - ds.cy);
        float u = (px * ds.cosA - py * ds.sinA) * ds.rxInv;
        const float v = (px * ds.sinA + py * ds.cosA) * ds.ryInv;
        if (ds.flipX) u = -u;
        if (std::abs(u) > 1.0f || std::abs(v) > 1.0f) continue;
        if (m_preset.dualTipKind != TipKind::CustomBitmap && (u * u + v * v) >= 1.0f) continue;
        const float s = sampleDualTipLocal(u, v);
        if (s > combined) combined = s;
        if (combined >= 0.999f) break;
    }
    return combined;
}

float BrushEngine::combineDualMask(float primaryMask, float dualMask, DualBrushMode mode) noexcept {
    const float p = clamp01(primaryMask);
    const float d = clamp01(dualMask);
    switch (mode) {
        case DualBrushMode::Multiply:
        case DualBrushMode::Mask:
            return p * d;
        case DualBrushMode::LinearBurn: {
            // Linear Burn en alfa realza cortes secos de tiza cuando hay poros en la segunda punta
            const float lb = clamp01(p + d - 1.0f);
            return std::max(lb, p * d * 0.45f);
        }
        case DualBrushMode::ColorBurn: {
            if (d <= 0.002f) return 0.0f;
            return clamp01(1.0f - (1.0f - p) / d);
        }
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
        m_paths[i].distanceCarryPx = 0.0;
        m_paths[i].dualDistanceCarryPx = 0.0;
        m_paths[i].hasDualAnchor = false;
        m_paths[i].dualStamps.clear();
        m_paths[i].hasSmudgeColor = false;

        const double t0 = nowUs();
        const EvalDabParams params = evaluateSample(firstSample, m_paths[i].lastDirAngleRad);
        const double t1 = nowUs();
        if (m_preset.dualBrushEnabled) {
            spawnDualStamp(m_paths[i], px, py, params.diameterPx);
        }
        stampDab(surface,
                 m_paths[i],
                 px + params.scatterOffsetX,
                 py + params.scatterOffsetY,
                 params,
                 backdropSurface);
        const double t2 = nowUs();

        m_telemetry.dabsEmitted += 1;
        m_telemetry.totalBrushEvalUs += (t1 - t0);
        m_telemetry.totalRasterUs += (t2 - t1);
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
        if (segLen > 1e-4) {
            const double ux = dx / segLen;
            const double uy = dy / segLen;
            const double alpha = std::clamp(m_preset.directionSmooth, 0.08, 1.0);
            ps.smoothDirX = ps.smoothDirX * (1.0 - alpha) + ux * alpha;
            ps.smoothDirY = ps.smoothDirY * (1.0 - alpha) + uy * alpha;
            const double sLen = std::hypot(ps.smoothDirX, ps.smoothDirY);
            if (sLen > 1e-5) {
                ps.smoothDirX /= sLen;
                ps.smoothDirY /= sLen;
                ps.lastDirAngleRad = std::atan2(ps.smoothDirY, ps.smoothDirX);
            } else {
                ps.lastDirAngleRad = std::atan2(dy, dx);
            }
        }

        const double t0 = nowUs();
        const EvalDabParams params = evaluateSample(sample, ps.lastDirAngleRad);
        const double t1 = nowUs();

        const double step = params.spacingPx;
        double traveled = ps.distanceCarryPx;

        if (segLen > 1e-5) {
            const double ux = dx / segLen;
            const double uy = dy / segLen;
            const double dualStep = m_preset.dualBrushEnabled
                ? std::max(2.0, params.diameterPx * std::clamp(m_preset.dualSizeRatio, 0.15, 6.0) *
                                    std::clamp(m_preset.dualSpacingRatio, 0.08, 2.0))
                : 0.0;
            int dabsInSeg = 0;
            while (traveled + step <= segLen && dabsInSeg < 512) {
                traveled += step;
                if (m_preset.dualBrushEnabled) {
                    ps.dualDistanceCarryPx += step;
                    if (!ps.hasDualAnchor || ps.dualDistanceCarryPx >= dualStep) {
                        const double dpx = ps.lastX + ux * traveled;
                        const double dpy = ps.lastY + uy * traveled;
                        spawnDualStamp(ps, dpx, dpy, params.diameterPx);
                        ps.dualDistanceCarryPx = std::fmod(ps.dualDistanceCarryPx, dualStep);
                    }
                }
                const double px = ps.lastX + ux * traveled + params.scatterOffsetX;
                const double py = ps.lastY + uy * traveled + params.scatterOffsetY;
                stampDab(surface, ps, px, py, params, backdropSurface);
                ++dabsThisSample;
                ++dabsInSeg;
            }
            ps.distanceCarryPx = (dabsInSeg >= 512) ? 0.0 : (traveled - segLen);
        }

        const double t2 = nowUs();
        ps.lastX = targetX;
        ps.lastY = targetY;

        m_telemetry.totalBrushEvalUs += (t1 - t0);
        m_telemetry.totalRasterUs += (t2 - t1);
    }

    m_telemetry.samplesProcessed += 1;
    m_telemetry.dabsEmitted += dabsThisSample;
}

StrokeTelemetry BrushEngine::endStroke(TiledLayerSurface& surface,
                                       std::uint64_t layerId,
                                       UndoStrokeEntry* outUndoEntry) {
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
    const double radius = params.diameterPx * 0.5;
    if (radius < 0.25) return;

    const int maxW = surface.widthPx() - 1;
    const int maxH = surface.heightPx() - 1;

    const int x0 = std::max(0, static_cast<int>(std::floor(cx - radius - 1.0)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - radius - 1.0)));
    const int x1 = std::min(maxW, static_cast<int>(std::ceil(cx + radius + 1.0)));
    const int y1 = std::min(maxH, static_cast<int>(std::ceil(cy + radius + 1.0)));
    if (x1 < x0 || y1 < y0) return;

    const float rxInv = 1.0f / static_cast<float>(radius);
    const float ryInv = 1.0f / static_cast<float>(std::max(0.35, radius * params.aspectRatio));
    const float cosA = static_cast<float>(std::cos(-params.angleRad));
    const float sinA = static_cast<float>(std::sin(-params.angleRad));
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
            if (!scratch.active) {
                scratch.active = true;
                scratch.col = tc;
                scratch.row = tr;
                scratch.beforeSnapshot = surface.shareTileSnapshot(tc, tr);
                scratch.accumAlpha.fill(0.0f);
                m_touchedTileIndices.push_back(tileIdx);
            }

            std::uint8_t* tilePixels = surface.mutableTilePixels(tc, tr);
            if (!tilePixels || !scratch.beforeSnapshot) continue;
            const auto* base = scratch.beforeSnapshot->data();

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

                    if (isCircularFast) {
                        const float rSq = (px * px + py * py) * (rxInv * rxInv);
                        if (rSq >= 1.0f) continue;
                        mask = sampleRadialLut(rSq);
                    } else {
                        const float u = (px * cosA - py * sinA) * rxInv;
                        const float v = (px * sinA + py * cosA) * ryInv;
                        const float rSq = u * u + v * v;
                        if (isProcedural) {
                            if (rSq >= 1.0f) continue;
                            mask = sampleRadialLut(rSq);
                        } else {
                            if (m_preset.tipKind != TipKind::CustomBitmap && rSq >= 1.0f) continue;
                            if (std::abs(u) > 1.0f || std::abs(v) > 1.0f) continue;
                            mask = sampleBitmapTip(m_preset.tipKind, u, v);
                        }
                    }

                    if (mask <= 0.001f) continue;

                    if (m_preset.dualBrushEnabled && !pathState.dualStamps.empty()) {
                        const float dualMask = sampleDualMaskAtDoc(pathState, docX, docY);
                        mask = combineDualMask(mask, dualMask, m_preset.dualBrushMode);
                        if (mask <= 0.001f) continue;
                    }

                    float toothCeiling = 1.0f;
                    if (checkGrain && !isEraser) {
                        mask = sampleGrainAtDoc(docX, docY, mask, params.pressure01, &toothCeiling);
                        if (mask <= 0.001f) continue;
                    }

                    const int idx = rowBaseIdx + lx;
                    const float prevAcc = scratch.accumAlpha[static_cast<std::size_t>(idx)];
                    const float candidateAcc = clamp01(prevAcc + (mask * flowF) * (1.0f - prevAcc));
                    const float nextAcc = std::max(prevAcc, std::min(toothCeiling, candidateAcc));
                    if (nextAcc <= prevAcc + 1e-4f) continue;

                    scratch.accumAlpha[static_cast<std::size_t>(idx)] = nextAcc;
                    const float aSrc = clamp01(nextAcc * strokeOpF);

                    const std::size_t off = static_cast<std::size_t>(idx) * 4ULL;
                    const float dstA = static_cast<float>(base[off + 3]) * (1.0f / 255.0f);

                    if (isEraser) {
                        const float outA = dstA * (1.0f - aSrc);
                        tilePixels[off + 0] = base[off + 0];
                        tilePixels[off + 1] = base[off + 1];
                        tilePixels[off + 2] = base[off + 2];
                        tilePixels[off + 3] = static_cast<std::uint8_t>(std::lround(outA * 255.0f));
                    } else if (dstA >= 0.999f) {
                        const float invA = 1.0f - aSrc;
                        tilePixels[off + 0] = static_cast<std::uint8_t>(std::lround(base[off + 0] * invA + srcR * aSrc));
                        tilePixels[off + 1] = static_cast<std::uint8_t>(std::lround(base[off + 1] * invA + srcG * aSrc));
                        tilePixels[off + 2] = static_cast<std::uint8_t>(std::lround(base[off + 2] * invA + srcB * aSrc));
                        tilePixels[off + 3] = 255;
                    } else if (dstA <= 0.001f) {
                        tilePixels[off + 0] = static_cast<std::uint8_t>(std::lround(srcR));
                        tilePixels[off + 1] = static_cast<std::uint8_t>(std::lround(srcG));
                        tilePixels[off + 2] = static_cast<std::uint8_t>(std::lround(srcB));
                        tilePixels[off + 3] = static_cast<std::uint8_t>(std::lround(aSrc * 255.0f));
                    } else {
                        const float dstWeight = dstA * (1.0f - aSrc);
                        const float outA = aSrc + dstWeight;
                        const float invOut = (outA > 1e-5f) ? (1.0f / outA) : 0.0f;
                        tilePixels[off + 0] = static_cast<std::uint8_t>(std::lround((srcR * aSrc + base[off + 0] * dstWeight) * invOut));
                        tilePixels[off + 1] = static_cast<std::uint8_t>(std::lround((srcG * aSrc + base[off + 1] * dstWeight) * invOut));
                        tilePixels[off + 2] = static_cast<std::uint8_t>(std::lround((srcB * aSrc + base[off + 2] * dstWeight) * invOut));
                        tilePixels[off + 3] = static_cast<std::uint8_t>(std::lround(clamp01(outA) * 255.0f));
                    }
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

    const int maxW = surface.widthPx() - 1;
    const int maxH = surface.heightPx() - 1;
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - radius - 1.0)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - radius - 1.0)));
    const int x1 = std::min(maxW, static_cast<int>(std::ceil(cx + radius + 1.0)));
    const int y1 = std::min(maxH, static_cast<int>(std::ceil(cy + radius + 1.0)));
    if (x1 < x0 || y1 < y0) return;

    const float rxInv = 1.0f / static_cast<float>(radius);
    const float ryInv = 1.0f / static_cast<float>(std::max(0.35, radius * params.aspectRatio));
    const float cosA = static_cast<float>(std::cos(-params.angleRad));
    const float sinA = static_cast<float>(std::sin(-params.angleRad));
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
            if (!scratch.active) {
                scratch.active = true;
                scratch.col = tc;
                scratch.row = tr;
                scratch.beforeSnapshot = surface.shareTileSnapshot(tc, tr);
                m_touchedTileIndices.push_back(tileIdx);
            }

            std::uint8_t* tilePixels = surface.mutableTilePixels(tc, tr);
            if (!tilePixels) continue;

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
                for (int lx = lx0; lx <= lx1; ++lx) {
                    const int docX = tileOriginX + lx;
                    const float px = static_cast<float>(docX) - fcx;
                    const float u = (px * cosA - py * sinA) * rxInv;
                    const float v = (px * sinA + py * cosA) * ryInv;
                    if (u * u + v * v >= 1.0f) continue;

                    float mask = sampleBitmapTip(m_preset.tipKind, u, v);
                    if (m_preset.dualBrushEnabled && !pathState.dualStamps.empty()) {
                        const float dualMask = sampleDualMaskAtDoc(pathState, docX, docY);
                        mask = combineDualMask(mask, dualMask, m_preset.dualBrushMode);
                    }
                    if (checkGrain) {
                        mask = sampleGrainAtDoc(docX, docY, mask, params.pressure01);
                    }
                    const float alpha = clamp01(mask * mixStrength);
                    if (alpha <= 0.002f) continue;

                    const std::size_t off = (static_cast<std::size_t>(ly) * kTileSize + static_cast<std::size_t>(lx)) * 4ULL;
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
