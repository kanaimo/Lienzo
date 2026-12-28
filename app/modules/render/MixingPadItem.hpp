#pragma once

#include <QColor>
#include <QImage>
#include <QQuickPaintedItem>

namespace studio {

// Godet interactivo / Paleta de mezcla física:
// El artista puede frotar y mezclar pigmentos directamente con ratón o stylus y muestrear el tono resultante.
class MixingPadItem : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QColor activeColor READ activeColor WRITE setActiveColor NOTIFY activeColorChanged)
    Q_PROPERTY(bool pickMode READ pickMode WRITE setPickMode NOTIFY pickModeChanged)

public:
    explicit MixingPadItem(QQuickItem* parent = nullptr);

    QColor activeColor() const noexcept { return m_activeColor; }
    void setActiveColor(const QColor& c);

    bool pickMode() const noexcept { return m_pickMode; }
    void setPickMode(bool enabled);

    Q_INVOKABLE void resetPalettePool();
    Q_INVOKABLE void depositActiveColor();

    void paint(QPainter* painter) override;

signals:
    void activeColorChanged();
    void pickModeChanged();
    void colorPicked(const QColor& color);

protected:
    void mousePressEvent(QMouseEvent* ev) override;
    void mouseMoveEvent(QMouseEvent* ev) override;
    void mouseReleaseEvent(QMouseEvent* ev) override;

private:
    static constexpr int kPadW = 240;
    static constexpr int kPadH = 120;

    void dabMix(double nx, double ny, bool isDown);
    void sampleAt(double nx, double ny);

    QImage m_surface;
    QColor m_activeColor{20, 24, 32};
    bool m_pickMode = false;
    bool m_stroking = false;
    bool m_sampling = false;
    double m_lastX = 0.0;
    double m_lastY = 0.0;
    float m_carryR = 0.0f;
    float m_carryG = 0.0f;
    float m_carryB = 0.0f;
};

} // namespace studio
