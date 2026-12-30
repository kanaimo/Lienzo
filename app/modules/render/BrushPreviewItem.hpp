#pragma once

#include "../brush/BrushEngine.hpp"
#include "../brush/BrushPreset.hpp"
#include "../input/InputNormalizer.hpp"
#include "../surface/SurfaceSystem.hpp"
#include "../tiles/TiledLayerSurface.hpp"

#include <QColor>
#include <QImage>
#include <QQuickPaintedItem>

namespace studio {

// Lienzo de prueba en tiempo real para el Estudio Avanzado de Pinceles:
// Permite trazar libremente (ratón o stylus con presión/inclinación) o generar
// un trazo de muestra automático que refleja al instante cambios de punta,
// textura dual del lienzo/pincel, dinámicas y mezcla.
class BrushPreviewItem : public QQuickPaintedItem {
    Q_OBJECT

public:
    explicit BrushPreviewItem(QQuickItem* parent = nullptr);

    void syncState(const BrushPreset& preset,
                   const QColor& activeColor,
                   PaperSurfaceType paperType,
                   double docGrainScale,
                   double docGrainStrength,
                   double docContrast,
                   double docBrightness,
                   bool paperVisible = true);

    Q_INVOKABLE void drawSampleStroke();
    Q_INVOKABLE void clearPreview();

    void paint(QPainter* painter) override;

protected:
    bool event(QEvent* ev) override;
    void mousePressEvent(QMouseEvent* ev) override;
    void mouseMoveEvent(QMouseEvent* ev) override;
    void mouseReleaseEvent(QMouseEvent* ev) override;

private:
    static constexpr int kPreviewCols = 2;
    static constexpr int kPreviewRows = 1;
    static constexpr int kPreviewW = kPreviewCols * kTileSize;
    static constexpr int kPreviewH = kPreviewRows * kTileSize;

    void rebuildBackdrop();
    void rebuildComposite();
    void renderAutoSampleStroke();
    void processSample(const RawInputSample& raw);
    void itemToPreview(double itemX, double itemY, double& outX, double& outY) const noexcept;

    SurfaceSystem m_surfaceSystem;
    BrushEngine m_engine;
    InputNormalizer m_normalizer;
    TiledLayerSurface m_backdrop;
    TiledLayerSurface m_layer;
    QImage m_composited;

    BrushPreset m_preset{};
    QColor m_activeColor{20, 24, 32};
    PaperSurfaceType m_paperType = PaperSurfaceType::None;
    double m_docGrainScale = 1.0;
    double m_docGrainStrength = 0.65;
    double m_docContrast = 1.0;
    double m_docBrightness = 0.0;
    bool m_paperVisible = true;

    bool m_autoSampleMode = true;
    bool m_mouseStrokeActive = false;
    bool m_tabletStrokeActive = false;
};

} // namespace studio
