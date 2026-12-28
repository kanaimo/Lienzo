#include "MixingPadItem.hpp"

#include <QMouseEvent>
#include <QPainter>
#include <algorithm>
#include <cmath>

namespace studio {

MixingPadItem::MixingPadItem(QQuickItem* parent)
    : QQuickPaintedItem(parent)
    , m_surface(kPadW, kPadH, QImage::Format_RGBA8888) {
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    resetPalettePool();
}

void MixingPadItem::setActiveColor(const QColor& c) {
    if (!c.isValid() || m_activeColor == c) return;
    m_activeColor = c;
    emit activeColorChanged();
}

void MixingPadItem::setPickMode(bool enabled) {
    if (m_pickMode == enabled) return;
    m_pickMode = enabled;
    emit pickModeChanged();
}

void MixingPadItem::resetPalettePool() {
    m_surface.fill(QColor(46, 48, 56));
    QPainter p(&m_surface);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);

    // Pozos iniciales de pintura tradicional (primarios + tierra + blanco + negro)
    const QColor pools[] = {
        QColor(246, 244, 238), // Blanco titanio cálido
        QColor(235, 185, 58),  // Ocre / amarillo
        QColor(214, 68, 54),   // Bermellón
        QColor(37, 99, 235),   // Ultramar
        QColor(34, 154, 108),  // Viridián
        QColor(28, 30, 38)     // Negro marfil
    };
    for (int i = 0; i < 6; ++i) {
        const int cx = 20 + i * 40;
        p.setBrush(pools[i]);
        p.drawEllipse(QPoint(cx, 24), 14, 14);
    }
    update();
}

void MixingPadItem::depositActiveColor() {
    QPainter p(&m_surface);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(m_activeColor);
    p.drawEllipse(QPoint(kPadW / 2, kPadH / 2 + 12), 20, 18);
    update();
}

void MixingPadItem::paint(QPainter* painter) {
    if (!painter) return;
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter->drawImage(boundingRect(), m_surface);
}

void MixingPadItem::dabMix(double nx, double ny, bool isDown) {
    const double px = std::clamp(nx * kPadW, 0.0, static_cast<double>(kPadW - 1));
    const double py = std::clamp(ny * kPadH, 0.0, static_cast<double>(kPadH - 1));

    const int ix = std::clamp(static_cast<int>(px), 0, kPadW - 1);
    const int iy = std::clamp(static_cast<int>(py), 0, kPadH - 1);
    const QColor under = m_surface.pixelColor(ix, iy);

    if (isDown) {
        m_carryR = under.redF() * 0.55f + m_activeColor.redF() * 0.45f;
        m_carryG = under.greenF() * 0.55f + m_activeColor.greenF() * 0.45f;
        m_carryB = under.blueF() * 0.55f + m_activeColor.blueF() * 0.45f;
        m_lastX = px;
        m_lastY = py;
    } else {
        m_carryR = m_carryR * 0.72f + under.redF() * 0.16f + m_activeColor.redF() * 0.12f;
        m_carryG = m_carryG * 0.72f + under.greenF() * 0.16f + m_activeColor.greenF() * 0.12f;
        m_carryB = m_carryB * 0.72f + under.blueF() * 0.16f + m_activeColor.blueF() * 0.12f;
    }

    const int r = 13;
    const int x0 = std::max(0, ix - r);
    const int x1 = std::min(kPadW - 1, ix + r);
    const int y0 = std::max(0, iy - r);
    const int y1 = std::min(kPadH - 1, iy + r);

    const float mixR = m_carryR * 255.0f;
    const float mixG = m_carryG * 255.0f;
    const float mixB = m_carryB * 255.0f;

    for (int y = y0; y <= y1; ++y) {
        uchar* row = m_surface.scanLine(y);
        for (int x = x0; x <= x1; ++x) {
            const float dx = static_cast<float>(x - px);
            const float dy = static_cast<float>(y - py);
            const float distSq = (dx * dx + dy * dy) / static_cast<float>(r * r);
            if (distSq >= 1.0f) continue;
            const float a = (1.0f - distSq) * 0.55f;
            const float inv = 1.0f - a;
            const int off = x * 4;
            row[off + 0] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(row[off + 0] * inv + mixR * a)), 0, 255));
            row[off + 1] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(row[off + 1] * inv + mixG * a)), 0, 255));
            row[off + 2] = static_cast<uchar>(std::clamp(static_cast<int>(std::lround(row[off + 2] * inv + mixB * a)), 0, 255));
            row[off + 3] = 255;
        }
    }
    m_lastX = px;
    m_lastY = py;
    update();
}

void MixingPadItem::sampleAt(double nx, double ny) {
    const int ix = std::clamp(static_cast<int>(nx * kPadW), 0, kPadW - 1);
    const int iy = std::clamp(static_cast<int>(ny * kPadH), 0, kPadH - 1);
    const QColor c = m_surface.pixelColor(ix, iy);
    if (c.isValid()) {
        emit colorPicked(c);
    }
}

void MixingPadItem::mousePressEvent(QMouseEvent* ev) {
    const double w = std::max(1.0, width());
    const double h = std::max(1.0, height());
    const double nx = ev->position().x() / w;
    const double ny = ev->position().y() / h;

    if (ev->button() == Qt::RightButton || m_pickMode || (ev->modifiers() & Qt::AltModifier)) {
        m_sampling = true;
        sampleAt(nx, ny);
        ev->accept();
        return;
    }

    if (ev->button() == Qt::LeftButton) {
        m_stroking = true;
        dabMix(nx, ny, true);
        ev->accept();
    }
}

void MixingPadItem::mouseMoveEvent(QMouseEvent* ev) {
    const double w = std::max(1.0, width());
    const double h = std::max(1.0, height());
    const double nx = ev->position().x() / w;
    const double ny = ev->position().y() / h;

    if (m_sampling) {
        sampleAt(nx, ny);
        ev->accept();
        return;
    }
    if (m_stroking) {
        dabMix(nx, ny, false);
        ev->accept();
    }
}

void MixingPadItem::mouseReleaseEvent(QMouseEvent* ev) {
    m_stroking = false;
    m_sampling = false;
    ev->accept();
}

} // namespace studio
