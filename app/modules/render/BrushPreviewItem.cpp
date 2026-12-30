#include "BrushPreviewItem.hpp"

#include <QMouseEvent>
#include <QPainter>
#include <QTabletEvent>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>

namespace studio {

namespace {

std::int64_t previewNowUs() noexcept {
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

BrushPreviewItem::BrushPreviewItem(QQuickItem* parent)
    : QQuickPaintedItem(parent)
    , m_backdrop(kPreviewCols, kPreviewRows, ColorRGBA8{246, 244, 238, 255})
    , m_layer(kPreviewCols, kPreviewRows, ColorRGBA8{0, 0, 0, 0})
    , m_composited(kPreviewW, kPreviewH, QImage::Format_RGBA8888) {
    setAcceptedMouseButtons(Qt::LeftButton);
    const auto defaults = BrushEngine::defaultPresets();
    if (!defaults.empty()) {
        m_preset = defaults.front();
    }
    rebuildBackdrop();
    renderAutoSampleStroke();
}

void BrushPreviewItem::syncState(const BrushPreset& preset,
                                 const QColor& activeColor,
                                 PaperSurfaceType paperType,
                                 double docGrainScale,
                                 double docGrainStrength,
                                 double docContrast,
                                 double docBrightness,
                                 bool paperVisible) {
    m_preset = preset;
    if (activeColor.isValid()) {
        m_activeColor = activeColor;
    }
    m_preset.color = ColorRGBA8{
        static_cast<std::uint8_t>(m_activeColor.red()),
        static_cast<std::uint8_t>(m_activeColor.green()),
        static_cast<std::uint8_t>(m_activeColor.blue()),
        255
    };
    if (m_preset.isEraser) {
        // En el lienzo de prueba, mostrar el trazo del borrador sobre un fondo con un tono base suave
        m_preset.isEraser = false;
    }

    const bool backdropChanged =
        (m_paperType != paperType) ||
        (std::abs(m_docGrainScale - docGrainScale) > 1e-4) ||
        (std::abs(m_docGrainStrength - docGrainStrength) > 1e-4) ||
        (std::abs(m_docContrast - docContrast) > 1e-4) ||
        (std::abs(m_docBrightness - docBrightness) > 1e-4) ||
        (m_paperVisible != paperVisible);

    m_paperType = paperType;
    m_docGrainScale = docGrainScale;
    m_docGrainStrength = docGrainStrength;
    m_docContrast = docContrast;
    m_docBrightness = docBrightness;
    m_paperVisible = paperVisible;

    m_engine.setPreset(m_preset);
    m_engine.setPaperSurface(&m_surfaceSystem,
                             m_paperType,
                             m_docGrainScale,
                             m_docGrainStrength,
                             m_docContrast,
                             m_docBrightness);

    if (backdropChanged) {
        rebuildBackdrop();
    }
    if (m_autoSampleMode) {
        renderAutoSampleStroke();
    } else {
        rebuildComposite();
        update();
    }
}

void BrushPreviewItem::drawSampleStroke() {
    m_autoSampleMode = true;
    renderAutoSampleStroke();
}

void BrushPreviewItem::clearPreview() {
    m_autoSampleMode = false;
    m_layer.reset(ColorRGBA8{0, 0, 0, 0});
    rebuildComposite();
    update();
}

void BrushPreviewItem::rebuildBackdrop() {
    m_backdrop.reset(ColorRGBA8{246, 244, 238, 255});
    const double visualPaperStrength = std::clamp(m_docGrainStrength * 0.10, 0.0, 0.12);
    for (int row = 0; row < kPreviewRows; ++row) {
        for (int col = 0; col < kPreviewCols; ++col) {
            std::uint8_t* dst = m_backdrop.mutableTilePixels(col, row);
            if (!dst) continue;
            const int originX = col * kTileSize;
            const int originY = row * kTileSize;
            for (int y = 0; y < kTileSize; ++y) {
                const int docY = originY + y;
                for (int x = 0; x < kTileSize; ++x) {
                    const int docX = originX + x;
                    ColorRGBA8 base{246, 244, 238, 255};
                    if (!m_paperVisible) {
                        const bool alt = (((docX / 16) + (docY / 16)) & 1) == 0;
                        const std::uint8_t v = alt ? 236 : 216;
                        base = ColorRGBA8{v, v, static_cast<std::uint8_t>(v + 4), 255};
                    } else if (m_paperType != PaperSurfaceType::None) {
                        base = m_surfaceSystem.applySubtlePaperGrain(
                            m_paperType, docX, docY, base,
                            visualPaperStrength, m_docGrainScale, m_docContrast, m_docBrightness);
                    }
                    const std::size_t off = (static_cast<std::size_t>(y) * kTileSize + static_cast<std::size_t>(x)) * 4ULL;
                    dst[off + 0] = base.r;
                    dst[off + 1] = base.g;
                    dst[off + 2] = base.b;
                    dst[off + 3] = 255;
                }
            }
        }
    }
}

void BrushPreviewItem::rebuildComposite() {
    for (int row = 0; row < kPreviewRows; ++row) {
        for (int col = 0; col < kPreviewCols; ++col) {
            const std::uint8_t* bg = m_backdrop.tilePixels(col, row);
            const std::uint8_t* fg = m_layer.tilePixels(col, row);
            const bool fgEmpty = m_layer.isDefaultTile(col, row) && (m_layer.defaultColor().a == 0);
            const int originX = col * kTileSize;
            const int originY = row * kTileSize;

            for (int y = 0; y < kTileSize; ++y) {
                uchar* outRow = m_composited.scanLine(originY + y);
                for (int x = 0; x < kTileSize; ++x) {
                    const std::size_t off = (static_cast<std::size_t>(y) * kTileSize + static_cast<std::size_t>(x)) * 4ULL;
                    const int dstOff = (originX + x) * 4;
                    if (!fg || fgEmpty || fg[off + 3] == 0) {
                        outRow[dstOff + 0] = bg[off + 0];
                        outRow[dstOff + 1] = bg[off + 1];
                        outRow[dstOff + 2] = bg[off + 2];
                        outRow[dstOff + 3] = 255;
                        continue;
                    }
                    const float a = static_cast<float>(fg[off + 3]) * (1.0f / 255.0f);
                    const float inv = 1.0f - a;
                    outRow[dstOff + 0] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(fg[off + 0] * a + bg[off + 0] * inv)), 0, 255));
                    outRow[dstOff + 1] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(fg[off + 1] * a + bg[off + 1] * inv)), 0, 255));
                    outRow[dstOff + 2] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(fg[off + 2] * a + bg[off + 2] * inv)), 0, 255));
                    outRow[dstOff + 3] = 255;
                }
            }
        }
    }
}

void BrushPreviewItem::renderAutoSampleStroke() {
    m_layer.reset(ColorRGBA8{0, 0, 0, 0});

    // Trazo en S suave con curva de presión realista (entrada suave -> cuerpo pleno -> salida cónica)
    m_engine.setPreset(m_preset);
    m_engine.setPaperSurface(&m_surfaceSystem,
                             m_paperType,
                             m_docGrainScale,
                             m_docGrainStrength,
                             m_docContrast,
                             m_docBrightness);

    m_normalizer.reset();
    constexpr int kSteps = 72;
    const std::int64_t t0 = previewNowUs();
    for (int i = 0; i <= kSteps; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(kSteps);
        const double px = 38.0 + t * (static_cast<double>(kPreviewW) - 76.0);
        const double py = static_cast<double>(kPreviewH) * 0.50 - std::sin(t * 2.0 * 3.14159265358979323846) * 58.0;
        const double pressure = 0.14 + 0.86 * std::sin(t * 3.14159265358979323846);

        RawInputSample raw{};
        raw.source = InputSource::Qt_TabletEvent;
        raw.phase = (i == 0) ? InputPhase::Down : ((i == kSteps) ? InputPhase::Up : InputPhase::Move);
        raw.x = px;
        raw.y = py;
        raw.pressure = pressure;
        raw.tiltXDeg = -18.0 + 36.0 * t;
        raw.tiltYDeg = 12.0;
        raw.eventTimestampUs = t0 + static_cast<std::int64_t>(i) * 6000LL;
        raw.receivedTimestampUs = raw.eventTimestampUs;
        raw.caps.hasPressure = true;
        raw.caps.hasTiltX = true;
        raw.caps.hasTiltY = true;

        const NormalizedInputSample norm = m_normalizer.normalize(raw, px, py);
        if (i == 0) {
            m_engine.beginStroke(m_layer, norm, &m_backdrop);
        } else {
            m_engine.continueStroke(m_layer, norm, &m_backdrop);
        }
    }
    m_engine.endStroke(m_layer, 1, nullptr);
    rebuildComposite();
    update();
}

void BrushPreviewItem::paint(QPainter* painter) {
    if (!painter) return;
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter->drawImage(boundingRect(), m_composited);
}

void BrushPreviewItem::itemToPreview(double itemX, double itemY, double& outX, double& outY) const noexcept {
    const double w = std::max(1.0, width());
    const double h = std::max(1.0, height());
    outX = std::clamp(itemX / w, 0.0, 1.0) * static_cast<double>(kPreviewW);
    outY = std::clamp(itemY / h, 0.0, 1.0) * static_cast<double>(kPreviewH);
}

void BrushPreviewItem::processSample(const RawInputSample& raw) {
    double px = 0.0, py = 0.0;
    itemToPreview(raw.x, raw.y, px, py);
    if (raw.phase == InputPhase::Down) {
        m_autoSampleMode = false;
        m_normalizer.reset();
        const NormalizedInputSample norm = m_normalizer.normalize(raw, px, py);
        m_engine.setPreset(m_preset);
        m_engine.setPaperSurface(&m_surfaceSystem,
                                 m_paperType,
                                 m_docGrainScale,
                                 m_docGrainStrength,
                                 m_docContrast,
                                 m_docBrightness);
        m_engine.beginStroke(m_layer, norm, &m_backdrop);
    } else if (raw.phase == InputPhase::Move) {
        const NormalizedInputSample norm = m_normalizer.normalize(raw, px, py);
        m_engine.continueStroke(m_layer, norm, &m_backdrop);
    } else {
        const NormalizedInputSample norm = m_normalizer.normalize(raw, px, py);
        m_engine.continueStroke(m_layer, norm, &m_backdrop);
        m_engine.endStroke(m_layer, 1, nullptr);
    }
    rebuildComposite();
    update();
}

bool BrushPreviewItem::event(QEvent* ev) {
    if (ev->type() == QEvent::TabletPress ||
        ev->type() == QEvent::TabletMove ||
        ev->type() == QEvent::TabletRelease) {
        auto* tev = static_cast<QTabletEvent*>(ev);
        const std::int64_t tUs = previewNowUs();
        RawInputSample raw{};
        raw.source = InputSource::Qt_TabletEvent;
        raw.x = tev->position().x();
        raw.y = tev->position().y();
        raw.eventTimestampUs = static_cast<std::int64_t>(tev->timestamp()) * 1000LL;
        raw.receivedTimestampUs = tUs;
        raw.pressure = static_cast<double>(tev->pressure());
        raw.tiltXDeg = static_cast<double>(tev->xTilt());
        raw.tiltYDeg = static_cast<double>(tev->yTilt());
        raw.caps.hasPressure = true;
        raw.caps.hasTiltX = true;
        raw.caps.hasTiltY = true;

        if (ev->type() == QEvent::TabletPress) {
            raw.phase = InputPhase::Down;
            m_tabletStrokeActive = true;
            m_mouseStrokeActive = false;
        } else if (ev->type() == QEvent::TabletRelease) {
            raw.phase = InputPhase::Up;
            m_tabletStrokeActive = false;
        } else {
            raw.phase = InputPhase::Move;
        }

        if (m_tabletStrokeActive || raw.phase == InputPhase::Up) {
            processSample(raw);
            tev->accept();
            return true;
        }
    }
    return QQuickPaintedItem::event(ev);
}

void BrushPreviewItem::mousePressEvent(QMouseEvent* ev) {
    if (m_tabletStrokeActive) {
        ev->accept();
        return;
    }
    if (ev->button() == Qt::LeftButton) {
        m_mouseStrokeActive = true;
        const std::int64_t tUs = previewNowUs();
        RawInputSample raw{};
        raw.source = InputSource::Qt_TabletEvent;
        raw.phase = InputPhase::Down;
        raw.x = ev->position().x();
        raw.y = ev->position().y();
        raw.eventTimestampUs = tUs;
        raw.receivedTimestampUs = tUs;
        processSample(raw);
        ev->accept();
    }
}

void BrushPreviewItem::mouseMoveEvent(QMouseEvent* ev) {
    if (m_tabletStrokeActive) {
        ev->accept();
        return;
    }
    if (m_mouseStrokeActive && (ev->buttons() & Qt::LeftButton)) {
        const std::int64_t tUs = previewNowUs();
        RawInputSample raw{};
        raw.source = InputSource::Qt_TabletEvent;
        raw.phase = InputPhase::Move;
        raw.x = ev->position().x();
        raw.y = ev->position().y();
        raw.eventTimestampUs = tUs;
        raw.receivedTimestampUs = tUs;
        processSample(raw);
        ev->accept();
    }
}

void BrushPreviewItem::mouseReleaseEvent(QMouseEvent* ev) {
    if (m_tabletStrokeActive) {
        ev->accept();
        return;
    }
    if (m_mouseStrokeActive && ev->button() == Qt::LeftButton) {
        m_mouseStrokeActive = false;
        const std::int64_t tUs = previewNowUs();
        RawInputSample raw{};
        raw.source = InputSource::Qt_TabletEvent;
        raw.phase = InputPhase::Up;
        raw.x = ev->position().x();
        raw.y = ev->position().y();
        raw.eventTimestampUs = tUs;
        raw.receivedTimestampUs = tUs;
        processSample(raw);
        ev->accept();
    }
}

} // namespace studio
