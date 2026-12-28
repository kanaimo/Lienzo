#include "BrushEngine.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace p3 {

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

double ResponseCurve::evaluate(double raw) const noexcept {
    if (!enabled) {
        return 1.0;
    }
    const double span = (maxIn - minIn);
    double t = (std::abs(span) > 1e-9) ? ((raw - minIn) / span) : 0.0;
    t = clamp01(t);
    if (invert) {
        t = 1.0 - t;
    }
    if (std::abs(gamma - 1.0) > 1e-6) {
        t = std::pow(t, gamma);
    }
    return minOut + (maxOut - minOut) * t;
}

void InputNormalizer::reset() noexcept {
    m_hasPrev = false;
    m_smoothedSpeed = 0.0;
}

NormalizedInputSample InputNormalizer::normalize(const RawInputSample& raw,
                                                 double docX,
                                                 double docY) noexcept {
    NormalizedInputSample out{};
    out.source = raw.source;
    out.phase = raw.phase;
    out.docX = docX;
    out.docY = docY;
    out.timestampUs = raw.eventTimestampUs;
    out.receivedTimestampUs = raw.receivedTimestampUs;
    out.isHistorical = raw.isHistorical;

    // Preservar ausencias exactamente como std::nullopt
    if (raw.pressure.has_value()) {
        out.pressure = clamp01(*raw.pressure);
    }
    if (raw.tiltXDeg.has_value()) {
        out.tiltXDeg = std::clamp(*raw.tiltXDeg, -90.0, 90.0);
    }
    if (raw.tiltYDeg.has_value()) {
        out.tiltYDeg = std::clamp(*raw.tiltYDeg, -90.0, 90.0);
    }
    if (raw.azimuthDeg.has_value()) {
        out.azimuthDeg = *raw.azimuthDeg;
    } else if (out.tiltXDeg.has_value() && out.tiltYDeg.has_value()) {
        const double az = std::atan2(*out.tiltXDeg, *out.tiltYDeg) * 180.0 / kPi;
        out.azimuthDeg = (az < 0.0) ? (az + 360.0) : az;
    }
    if (raw.twistDeg.has_value()) {
        out.twistDeg = *raw.twistDeg;
    }

    if (m_hasPrev && raw.phase == InputPhase::Move) {
        const double dx = docX - m_prevDocX;
        const double dy = docY - m_prevDocY;
        const double dist = std::hypot(dx, dy);
        const std::int64_t dtUs = std::max<std::int64_t>(250, raw.eventTimestampUs - m_prevTimestampUs);
        const double instSpeed = dist / (static_cast<double>(dtUs) * 1e-6);
        // Filtro EMA suave (referencia conceptual de suavizado temporal de libmypaint)
        m_smoothedSpeed = m_smoothedSpeed * 0.78 + instSpeed * 0.22;
    } else {
        m_smoothedSpeed = 0.0;
    }

    out.speedPxPerSec = m_smoothedSpeed;
    m_prevDocX = docX;
    m_prevDocY = docY;
    m_prevTimestampUs = raw.eventTimestampUs;
    m_hasPrev = (raw.phase != InputPhase::Up);
    return out;
}

NativeRasterBrushBackend::NativeRasterBrushBackend() {
    m_strokeTiles.resize(static_cast<std::size_t>(kCanvasCols * kCanvasRows));
    bakeTipBitmaps();
    m_preset = defaultPresets().front();
}

void NativeRasterBrushBackend::bakeTipBitmaps() {
    // Genera puntas bitmap deterministas 64x64 sin depender de archivos externos en P3
    for (int y = 0; y < kTipBitmapDim; ++y) {
        for (int x = 0; x < kTipBitmapDim; ++x) {
            const float nx = (static_cast<float>(x) + 0.5f) / static_cast<float>(kTipBitmapDim) * 2.0f - 1.0f;
            const float ny = (static_cast<float>(y) + 0.5f) / static_cast<float>(kTipBitmapDim) * 2.0f - 1.0f;
            const float r = std::hypot(nx, ny);
            const std::size_t idx = static_cast<std::size_t>(y * kTipBitmapDim + x);

            if (r >= 1.0f) {
                m_graphiteTip[idx] = 0.0f;
                m_bristleTip[idx] = 0.0f;
                continue;
            }

            // Punta grafito: borde irregular + grano interno
            const float n1 = valueNoise2D(static_cast<float>(x) * 0.35f, static_cast<float>(y) * 0.35f);
            const float n2 = valueNoise2D(static_cast<float>(x) * 0.85f + 13.0f, static_cast<float>(y) * 0.85f + 7.0f);
            const float edge = clamp01((1.0f - r) * 2.2f);
            m_graphiteTip[idx] = clamp01(edge * (0.45f + 0.55f * (0.65f * n1 + 0.35f * n2)));

            // Punta cerdas (Smudge/Pintura): varios mechones elípticos suavizados
            const float angle = std::atan2(ny, nx);
            const float tuft = 0.55f + 0.45f * std::sin(angle * 7.0f + n1 * 3.2f) * std::cos(r * 5.0f);
            const float radial = clamp01(1.0f - r * r);
            m_bristleTip[idx] = clamp01(radial * tuft);
        }
    }
}

std::vector<BrushPreset> NativeRasterBrushBackend::defaultPresets() {
    std::vector<BrushPreset> presets;

    // 1. Entintado (G-Pen limpio de alto contraste)
    {
        BrushPreset p{};
        p.id = "inking_gpen";
        p.name = "Entintado G-Pen";
        p.family = BrushFamily::Inking;
        p.baseSizePx = 16.0;
        p.opacity = 1.0;
        p.flow = 1.0;
        p.spacingRatio = 0.08;
        p.hardness = 0.90;
        p.tipKind = TipKind::ProceduralCircle;
        p.hasPaperGrain = false;
        p.pressureToSize = {true, 0.0, 1.0, 1.35, 0.12, 1.0, false};
        p.pressureToOpacity = {false, 0.0, 1.0, 1.0, 1.0, 1.0, false};
        p.pressureToFlow = {false, 0.0, 1.0, 1.0, 1.0, 1.0, false};
        p.color = {20, 24, 32, 255};
        presets.push_back(p);
    }

    // 2. Lápiz texturizado (punta bitmap + grano papel + respuesta de inclinación)
    {
        BrushPreset p{};
        p.id = "pencil_2b";
        p.name = "Lápiz Grafito 2B";
        p.family = BrushFamily::TexturedPencil;
        p.baseSizePx = 22.0;
        p.opacity = 0.86;
        p.flow = 0.52;
        p.spacingRatio = 0.16;
        p.hardness = 0.55;
        p.tipKind = TipKind::BitmapGraphite;
        p.hasPaperGrain = true;
        p.grainScale = 0.42;
        p.grainStrength = 0.58;
        p.scatterRatio = 0.04;
        p.pressureToSize = {true, 0.0, 1.0, 1.0, 0.45, 1.0, false};
        p.pressureToOpacity = {false, 0.0, 1.0, 1.0, 1.0, 1.0, false};
        p.pressureToFlow = {true, 0.0, 1.0, 1.1, 0.15, 1.0, false};
        p.tiltToSize = {true, 0.0, 65.0, 1.0, 1.0, 1.85, false};
        p.color = {46, 50, 58, 255};
        presets.push_back(p);
    }

    // 3. Aerógrafo suave (flujo bajo + gradiente suave)
    {
        BrushPreset p{};
        p.id = "airbrush_soft";
        p.name = "Aerógrafo Suave";
        p.family = BrushFamily::Airbrush;
        p.baseSizePx = 68.0;
        p.opacity = 0.90;
        p.flow = 0.14;
        p.spacingRatio = 0.12;
        p.hardness = 0.05;
        p.tipKind = TipKind::ProceduralCircle;
        p.hasPaperGrain = false;
        p.pressureToSize = {true, 0.0, 1.0, 1.0, 0.55, 1.0, false};
        p.pressureToOpacity = {false, 0.0, 1.0, 1.0, 1.0, 1.0, false};
        p.pressureToFlow = {true, 0.0, 1.0, 1.25, 0.10, 1.0, false};
        p.color = {35, 108, 200, 255};
        presets.push_back(p);
    }

    // 4. Mezcla / Smudge (punta cerdas bitmap + arrastre de color en lienzo)
    {
        BrushPreset p{};
        p.id = "smudge_blend";
        p.name = "Pincel de Mezcla";
        p.family = BrushFamily::SmudgeMix;
        p.baseSizePx = 42.0;
        p.opacity = 0.95;
        p.flow = 0.65;
        p.spacingRatio = 0.14;
        p.hardness = 0.45;
        p.followStrokeDirection = true;
        p.tipKind = TipKind::BitmapBristle;
        p.smudgeLength = 0.78;
        p.colorRate = 0.18;
        p.pressureToSize = {true, 0.0, 1.0, 1.0, 0.50, 1.0, false};
        p.pressureToFlow = {true, 0.0, 1.0, 1.0, 0.25, 1.0, false};
        p.color = {215, 76, 60, 255};
        presets.push_back(p);
    }

    return presets;
}

PresetCompatibilityReport NativeRasterBrushBackend::buildCompatibilityReport(
    const BrushPreset& preset,
    const InputCapabilities& caps) {
    PresetCompatibilityReport r{};
    r.presetId = preset.id;
    r.backendType = preset.backendType;

    r.conservedParams = {
        "baseSizePx", "opacity", "flow", "spacingRatio",
        "tipKind", "pressureCurves", "seedDeterminism"
    };
    if (preset.hasPaperGrain) {
        r.conservedParams.push_back("paperGrainSpaceAnchored");
    }
    if (preset.family == BrushFamily::SmudgeMix) {
        r.conservedParams.push_back("smudgeLength");
        r.conservedParams.push_back("colorRate");
    }
    if (preset.tiltToSize.enabled) {
        if (caps.hasTiltX || caps.hasTiltY) {
            r.conservedParams.push_back("tiltToSize");
        } else {
            r.missingInputAxes.push_back("tiltX/tiltY");
        }
    }
    if (!caps.hasTwist) {
        r.missingInputAxes.push_back("twist (ausente en hardware/driver)");
    }
    if (!caps.hasPressure && preset.pressureToSize.enabled) {
        r.missingInputAxes.push_back("pressure");
    }

    r.unsupportedParams = preset.unsupportedParams;
    return r;
}

void NativeRasterBrushBackend::setPreset(const BrushPreset& preset) {
    m_preset = preset;
}

std::uint64_t NativeRasterBrushBackend::nextRng() noexcept {
    // xorshift64* determinista con semilla fija del preset
    m_rngState ^= (m_rngState >> 12);
    m_rngState ^= (m_rngState << 25);
    m_rngState ^= (m_rngState >> 27);
    return m_rngState * 0x2545F4914F6CDD1DULL;
}

NativeRasterBrushBackend::EvalDabParams NativeRasterBrushBackend::evaluateSample(const NormalizedInputSample& s) {
    EvalDabParams out{};
    // Si presión no existe en este hardware/muestra, usar 1.0 neutro documentado (nunca 0.0 invisible)
    const double p = s.pressure.has_value() ? *s.pressure : 1.0;

    double sizeScale = m_preset.pressureToSize.evaluate(p);
    if (m_preset.tiltToSize.enabled && s.tiltXDeg.has_value() && s.tiltYDeg.has_value()) {
        const double tiltMag = std::hypot(*s.tiltXDeg, *s.tiltYDeg);
        sizeScale *= m_preset.tiltToSize.evaluate(tiltMag);
    }
    if (m_preset.velocityToSize.enabled) {
        sizeScale *= m_preset.velocityToSize.evaluate(s.speedPxPerSec);
    }

    out.diameterPx = std::max(1.0, m_preset.baseSizePx * sizeScale);
    out.opacity = clamp01(m_preset.opacity * m_preset.pressureToOpacity.evaluate(p));
    out.flow = clamp01(m_preset.flow * m_preset.pressureToFlow.evaluate(p));
    out.spacingPx = std::max(0.5, out.diameterPx * std::max(0.03, m_preset.spacingRatio));

    if (m_preset.followStrokeDirection) {
        out.angleRad = m_lastDirAngleRad;
    } else if (s.twistDeg.has_value()) {
        out.angleRad = (*s.twistDeg) * kPi / 180.0;
    } else {
        out.angleRad = m_preset.angleDeg * kPi / 180.0;
    }

    if (m_preset.scatterRatio > 0.0) {
        const double r1 = (static_cast<double>(nextRng() & 0xFFFFu) / 65535.0) * 2.0 - 1.0;
        const double r2 = (static_cast<double>(nextRng() & 0xFFFFu) / 65535.0) * 2.0 - 1.0;
        const double maxOffset = out.diameterPx * m_preset.scatterRatio;
        out.scatterOffsetX = r1 * maxOffset;
        out.scatterOffsetY = r2 * maxOffset;
    }
    return out;
}

float NativeRasterBrushBackend::sampleTipMask(TipKind kind, float u, float v, float hardness) const noexcept {
    // u, v en [-1, 1]
    if (kind == TipKind::ProceduralCircle) {
        const float r = std::hypot(u, v);
        if (r >= 1.0f) return 0.0f;
        const float h = clamp01(hardness);
        if (r <= h) return 1.0f;
        const float t = (1.0f - r) / std::max(1e-4f, 1.0f - h);
        // Smoothstep cúbico para caída suave sin bandas
        return t * t * (3.0f - 2.0f * t);
    }

    const float fx = clamp01((u + 1.0f) * 0.5f) * static_cast<float>(kTipBitmapDim - 1);
    const float fy = clamp01((v + 1.0f) * 0.5f) * static_cast<float>(kTipBitmapDim - 1);
    const int x0 = static_cast<int>(fx);
    const int y0 = static_cast<int>(fy);
    const int x1 = std::min(kTipBitmapDim - 1, x0 + 1);
    const int y1 = std::min(kTipBitmapDim - 1, y0 + 1);
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);

    const auto& buf = (kind == TipKind::BitmapGraphite) ? m_graphiteTip : m_bristleTip;
    const float v00 = buf[static_cast<std::size_t>(y0 * kTipBitmapDim + x0)];
    const float v10 = buf[static_cast<std::size_t>(y0 * kTipBitmapDim + x1)];
    const float v01 = buf[static_cast<std::size_t>(y1 * kTipBitmapDim + x0)];
    const float v11 = buf[static_cast<std::size_t>(y1 * kTipBitmapDim + x1)];
    const float a = v00 + (v10 - v00) * tx;
    const float b = v01 + (v11 - v01) * tx;
    return a + (b - a) * ty;
}

float NativeRasterBrushBackend::samplePaperGrain(double docX, double docY, double scale) noexcept {
    const float sx = static_cast<float>(docX * scale);
    const float sy = static_cast<float>(docY * scale);
    const float n1 = valueNoise2D(sx, sy);
    const float n2 = valueNoise2D(sx * 2.3f + 31.0f, sy * 2.3f + 17.0f);
    return 0.65f * n1 + 0.35f * n2;
}

void NativeRasterBrushBackend::beginStroke(TiledSurface& surface, const NormalizedInputSample& firstSample) {
    for (auto& st : m_strokeTiles) {
        st.active = false;
    }
    m_telemetry = StrokeTelemetry{};
    m_inStroke = true;
    m_lastX = firstSample.docX;
    m_lastY = firstSample.docY;
    m_lastDirAngleRad = m_preset.angleDeg * kPi / 180.0;
    m_distanceCarryPx = 0.0;
    m_rngState = (m_preset.seed != 0) ? m_preset.seed : 0x9E3779B97F4A7C15ULL;
    m_hasSmudgeColor = false;

    const double t0 = nowUs();
    const EvalDabParams params = evaluateSample(firstSample);
    const double t1 = nowUs();
    stampDab(surface, firstSample.docX + params.scatterOffsetX, firstSample.docY + params.scatterOffsetY, params);
    const double t2 = nowUs();

    m_telemetry.samplesProcessed += 1;
    m_telemetry.dabsEmitted += 1;
    m_telemetry.totalBrushEvalUs += (t1 - t0);
    m_telemetry.totalRasterUs += (t2 - t1);
}

void NativeRasterBrushBackend::continueStroke(TiledSurface& surface, const NormalizedInputSample& sample) {
    if (!m_inStroke) {
        beginStroke(surface, sample);
        return;
    }

    const double dx = sample.docX - m_lastX;
    const double dy = sample.docY - m_lastY;
    const double segLen = std::hypot(dx, dy);
    if (segLen > 1e-4) {
        m_lastDirAngleRad = std::atan2(dy, dx);
    }

    const double t0 = nowUs();
    const EvalDabParams params = evaluateSample(sample);
    const double t1 = nowUs();

    // Acumulador exacto sub-píxel de distancia (evita saltos o exceso de marcas a 400 Hz)
    const double step = params.spacingPx;
    double traveled = m_distanceCarryPx;
    int dabsThisSample = 0;

    if (segLen > 1e-5) {
        const double ux = dx / segLen;
        const double uy = dy / segLen;
        while (traveled + step <= segLen) {
            traveled += step;
            const double px = m_lastX + ux * traveled + params.scatterOffsetX;
            const double py = m_lastY + uy * traveled + params.scatterOffsetY;
            stampDab(surface, px, py, params);
            ++dabsThisSample;
        }
        m_distanceCarryPx = traveled - segLen;
    }

    const double t2 = nowUs();
    m_lastX = sample.docX;
    m_lastY = sample.docY;

    m_telemetry.samplesProcessed += 1;
    m_telemetry.dabsEmitted += dabsThisSample;
    m_telemetry.totalBrushEvalUs += (t1 - t0);
    m_telemetry.totalRasterUs += (t2 - t1);
}

StrokeTelemetry NativeRasterBrushBackend::endStroke(TiledSurface& surface) {
    (void)surface;
    int touched = 0;
    for (auto& st : m_strokeTiles) {
        if (st.active) {
            ++touched;
            st.active = false;
        }
    }
    m_inStroke = false;
    m_telemetry.dirtyTilesTouched = touched;
    return m_telemetry;
}

void NativeRasterBrushBackend::stampDab(TiledSurface& surface, double cx, double cy, const EvalDabParams& params) {
    if (m_preset.family == BrushFamily::SmudgeMix) {
        stampSmudgeDab(surface, cx, cy, params);
    } else {
        stampColorDabIndirect(surface, cx, cy, params);
    }
}

void NativeRasterBrushBackend::stampColorDabIndirect(TiledSurface& surface, double cx, double cy, const EvalDabParams& params) {
    const double radius = params.diameterPx * 0.5;
    if (radius < 0.25) return;

    const int x0 = std::max(0, static_cast<int>(std::floor(cx - radius - 1.0)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - radius - 1.0)));
    const int x1 = std::min(kCanvasWidth - 1, static_cast<int>(std::ceil(cx + radius + 1.0)));
    const int y1 = std::min(kCanvasHeight - 1, static_cast<int>(std::ceil(cy + radius + 1.0)));
    if (x1 < x0 || y1 < y0) return;

    const float invR = 1.0f / static_cast<float>(radius);
    const float cosA = static_cast<float>(std::cos(-params.angleRad));
    const float sinA = static_cast<float>(std::sin(-params.angleRad));
    const float flowF = static_cast<float>(params.flow);
    const float strokeOpF = static_cast<float>(params.opacity);
    const float hardnessF = static_cast<float>(m_preset.hardness);

    const float srcR = static_cast<float>(m_preset.color.r);
    const float srcG = static_cast<float>(m_preset.color.g);
    const float srcB = static_cast<float>(m_preset.color.b);

    const int col0 = x0 / kTileSize;
    const int col1 = x1 / kTileSize;
    const int row0 = y0 / kTileSize;
    const int row1 = y1 / kTileSize;

    for (int tr = row0; tr <= row1; ++tr) {
        for (int tc = col0; tc <= col1; ++tc) {
            const int tileIdx = tr * kCanvasCols + tc;
            std::uint8_t* tilePixels = surface.mutableTilePixels(tc, tr);
            if (!tilePixels) continue;

            auto& scratch = m_strokeTiles[static_cast<std::size_t>(tileIdx)];
            if (!scratch.active) {
                scratch.active = true;
                std::memcpy(scratch.baseSnapshot.data(), tilePixels, scratch.baseSnapshot.size());
                scratch.accumAlpha.fill(0.0f);
            }

            const int tileOriginX = tc * kTileSize;
            const int tileOriginY = tr * kTileSize;
            const int lx0 = std::max(0, x0 - tileOriginX);
            const int lx1 = std::min(kTileSize - 1, x1 - tileOriginX);
            const int ly0 = std::max(0, y0 - tileOriginY);
            const int ly1 = std::min(kTileSize - 1, y1 - tileOriginY);

            for (int ly = ly0; ly <= ly1; ++ly) {
                const float py = static_cast<float>(tileOriginY + ly) - static_cast<float>(cy);
                for (int lx = lx0; lx <= lx1; ++lx) {
                    const float px = static_cast<float>(tileOriginX + lx) - static_cast<float>(cx);
                    const float u = (px * cosA - py * sinA) * invR;
                    const float v = (px * sinA + py * cosA) * invR;
                    if (u * u + v * v > 1.0f) continue;

                    float mask = sampleTipMask(m_preset.tipKind, u, v, hardnessF);
                    if (mask <= 0.001f) continue;

                    if (m_preset.hasPaperGrain) {
                        const float grain = samplePaperGrain(tileOriginX + lx, tileOriginY + ly, m_preset.grainScale);
                        const float mod = (1.0f - static_cast<float>(m_preset.grainStrength)) +
                                          static_cast<float>(m_preset.grainStrength) * grain;
                        mask = clamp01(mask * mod);
                    }

                    const int idx = ly * kTileSize + lx;
                    const float prevAcc = scratch.accumAlpha[static_cast<std::size_t>(idx)];
                    const float dabContribution = mask * flowF;
                    const float nextAcc = clamp01(prevAcc + dabContribution * (1.0f - prevAcc));
                    if (nextAcc <= prevAcc + 1e-4f) continue;

                    scratch.accumAlpha[static_cast<std::size_t>(idx)] = nextAcc;
                    const float finalAlpha = clamp01(nextAcc * strokeOpF);
                    const float invAlpha = 1.0f - finalAlpha;

                    const std::size_t off = static_cast<std::size_t>(idx) * 4;
                    const auto* base = scratch.baseSnapshot.data();
                    tilePixels[off + 0] = static_cast<std::uint8_t>(std::lround(base[off + 0] * invAlpha + srcR * finalAlpha));
                    tilePixels[off + 1] = static_cast<std::uint8_t>(std::lround(base[off + 1] * invAlpha + srcG * finalAlpha));
                    tilePixels[off + 2] = static_cast<std::uint8_t>(std::lround(base[off + 2] * invAlpha + srcB * finalAlpha));
                    tilePixels[off + 3] = 255;
                }
            }

            surface.markTileDirty(tc, tr, DirtyRect{lx0, ly0, lx1 - lx0 + 1, ly1 - ly0 + 1});
        }
    }
}

void NativeRasterBrushBackend::stampSmudgeDab(TiledSurface& surface, double cx, double cy, const EvalDabParams& params) {
    const double radius = params.diameterPx * 0.5;
    if (radius < 0.5) return;

    float underR = 0.0f, underG = 0.0f, underB = 0.0f, underA = 1.0f;
    surface.sampleAverageColor(cx, cy, radius, underR, underG, underB, underA);

    if (!m_hasSmudgeColor) {
        m_smudgeR = underR;
        m_smudgeG = underG;
        m_smudgeB = underB;
        m_hasSmudgeColor = true;
    } else {
        const float carry = static_cast<float>(clamp01(m_preset.smudgeLength));
        m_smudgeR = m_smudgeR * carry + underR * (1.0f - carry);
        m_smudgeG = m_smudgeG * carry + underG * (1.0f - carry);
        m_smudgeB = m_smudgeB * carry + underB * (1.0f - carry);
    }

    const float cr = static_cast<float>(clamp01(m_preset.colorRate));
    const float fgR = static_cast<float>(m_preset.color.r) / 255.0f;
    const float fgG = static_cast<float>(m_preset.color.g) / 255.0f;
    const float fgB = static_cast<float>(m_preset.color.b) / 255.0f;

    const float paintR = (m_smudgeR * (1.0f - cr) + fgR * cr) * 255.0f;
    const float paintG = (m_smudgeG * (1.0f - cr) + fgG * cr) * 255.0f;
    const float paintB = (m_smudgeB * (1.0f - cr) + fgB * cr) * 255.0f;

    const int x0 = std::max(0, static_cast<int>(std::floor(cx - radius - 1.0)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - radius - 1.0)));
    const int x1 = std::min(kCanvasWidth - 1, static_cast<int>(std::ceil(cx + radius + 1.0)));
    const int y1 = std::min(kCanvasHeight - 1, static_cast<int>(std::ceil(cy + radius + 1.0)));
    if (x1 < x0 || y1 < y0) return;

    const float invR = 1.0f / static_cast<float>(radius);
    const float cosA = static_cast<float>(std::cos(-params.angleRad));
    const float sinA = static_cast<float>(std::sin(-params.angleRad));
    const float mixStrength = clamp01(static_cast<float>(params.flow * params.opacity));

    const int col0 = x0 / kTileSize;
    const int col1 = x1 / kTileSize;
    const int row0 = y0 / kTileSize;
    const int row1 = y1 / kTileSize;

    for (int tr = row0; tr <= row1; ++tr) {
        for (int tc = col0; tc <= col1; ++tc) {
            const int tileIdx = tr * kCanvasCols + tc;
            std::uint8_t* tilePixels = surface.mutableTilePixels(tc, tr);
            if (!tilePixels) continue;
            m_strokeTiles[static_cast<std::size_t>(tileIdx)].active = true;

            const int tileOriginX = tc * kTileSize;
            const int tileOriginY = tr * kTileSize;
            const int lx0 = std::max(0, x0 - tileOriginX);
            const int lx1 = std::min(kTileSize - 1, x1 - tileOriginX);
            const int ly0 = std::max(0, y0 - tileOriginY);
            const int ly1 = std::min(kTileSize - 1, y1 - tileOriginY);

            for (int ly = ly0; ly <= ly1; ++ly) {
                const float py = static_cast<float>(tileOriginY + ly) - static_cast<float>(cy);
                for (int lx = lx0; lx <= lx1; ++lx) {
                    const float px = static_cast<float>(tileOriginX + lx) - static_cast<float>(cx);
                    const float u = (px * cosA - py * sinA) * invR;
                    const float v = (px * sinA + py * cosA) * invR;
                    if (u * u + v * v > 1.0f) continue;

                    const float mask = sampleTipMask(m_preset.tipKind, u, v, static_cast<float>(m_preset.hardness));
                    const float alpha = clamp01(mask * mixStrength);
                    if (alpha <= 0.002f) continue;

                    const float invA = 1.0f - alpha;
                    const std::size_t off = static_cast<std::size_t>(ly * kTileSize + lx) * 4;
                    tilePixels[off + 0] = static_cast<std::uint8_t>(std::lround(tilePixels[off + 0] * invA + paintR * alpha));
                    tilePixels[off + 1] = static_cast<std::uint8_t>(std::lround(tilePixels[off + 1] * invA + paintG * alpha));
                    tilePixels[off + 2] = static_cast<std::uint8_t>(std::lround(tilePixels[off + 2] * invA + paintB * alpha));
                    tilePixels[off + 3] = 255;
                }
            }
            surface.markTileDirty(tc, tr, DirtyRect{lx0, ly0, lx1 - lx0 + 1, ly1 - ly0 + 1});
        }
    }
}

} // namespace p3
