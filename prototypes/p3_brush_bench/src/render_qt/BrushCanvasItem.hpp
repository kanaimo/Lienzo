#pragma once

#include "../core/BrushBenchSuite.hpp"
#include "../core/BrushEngine.hpp"
#include "../core/BrushTypes.hpp"
#include "../core/TiledSurface.hpp"

#include <QColor>
#include <QQuickItem>
#include <QString>
#include <vector>

namespace p3 {

class BrushCanvasItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(qreal panX READ panX WRITE setPanX NOTIFY viewChanged)
    Q_PROPERTY(qreal panY READ panY WRITE setPanY NOTIFY viewChanged)
    Q_PROPERTY(qreal zoom READ zoom WRITE setZoom NOTIFY viewChanged)
    Q_PROPERTY(qreal rotationDeg READ rotationDeg WRITE setRotationDeg NOTIFY viewChanged)
    Q_PROPERTY(int activePresetIndex READ activePresetIndex NOTIFY brushChanged)
    Q_PROPERTY(qreal brushSizePx READ brushSizePx WRITE setBrushSize NOTIFY brushChanged)
    Q_PROPERTY(QColor brushColor READ brushColor NOTIFY brushChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY telemetryChanged)
    Q_PROPERTY(QString telemetryText READ telemetryText NOTIFY telemetryChanged)
    Q_PROPERTY(QString compatText READ compatText NOTIFY telemetryChanged)
    Q_PROPERTY(QString lastExportPath READ lastExportPath NOTIFY telemetryChanged)
    Q_PROPERTY(bool panMode READ panMode WRITE setPanMode NOTIFY viewChanged)

public:
    explicit BrushCanvasItem(QQuickItem* parent = nullptr);

    void setOutputDir(const QString& dir);
    void handleWin32Sample(const RawInputSample& sample);

    qreal panX() const noexcept { return m_panX; }
    qreal panY() const noexcept { return m_panY; }
    qreal zoom() const noexcept { return m_zoom; }
    qreal rotationDeg() const noexcept { return m_rotationDeg; }
    int activePresetIndex() const noexcept { return m_activePresetIndex; }
    qreal brushSizePx() const noexcept { return m_activeBrushSizePx; }
    QColor brushColor() const noexcept { return m_activeColor; }
    QString statusText() const { return m_statusText; }
    QString telemetryText() const { return m_telemetryText; }
    QString compatText() const { return m_compatText; }
    QString lastExportPath() const { return m_lastExportPath; }
    bool panMode() const noexcept { return m_panMode; }

    void setPanX(qreal v);
    void setPanY(qreal v);
    void setZoom(qreal v);
    void setRotationDeg(qreal deg);
    void setBrushSize(qreal px);
    void setPanMode(bool enabled);

    Q_INVOKABLE void selectPreset(int index);
    Q_INVOKABLE void setBrushColorHex(const QString& hex);
    Q_INVOKABLE void clearCanvas();
    Q_INVOKABLE void seedMixSwatches();
    Q_INVOKABLE void resetCamera();
    Q_INVOKABLE void runStartupSuite();
    Q_INVOKABLE QString runSuiteAndExport();
    Q_INVOKABLE QString exportResults();

signals:
    void viewChanged();
    void brushChanged();
    void telemetryChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    bool event(QEvent* ev) override;
    void mousePressEvent(QMouseEvent* ev) override;
    void mouseMoveEvent(QMouseEvent* ev) override;
    void mouseReleaseEvent(QMouseEvent* ev) override;
    void wheelEvent(QWheelEvent* ev) override;

private:
    friend class BrushCanvasRenderNode;
    friend class BrushCanvasRenderNodeFinal;

    void itemToDoc(double itemX, double itemY, double& outDocX, double& outDocY) const noexcept;
    void processNormalizedSample(const RawInputSample& raw);
    void applyCurrentPreset();
    void refreshCompatibilityText();
    void refreshTelemetryText();
    void sampleMemoryPeak();
    bool writeExports(QString& outSummaryMsg);

    TiledSurface m_surface;
    InputNormalizer m_normalizer;
    NativeRasterBrushBackend m_backend;
    std::vector<BrushPreset> m_presets;

    int m_activePresetIndex = 0;
    qreal m_activeBrushSizePx = 14.0;
    QColor m_activeColor{24, 28, 36};

    qreal m_panX = 0.0;
    qreal m_panY = 0.0;
    qreal m_zoom = 0.55;
    qreal m_rotationDeg = 0.0;
    bool m_initialFitDone = false;
    bool m_panMode = false;

    bool m_needsFullUpload = true;
    std::vector<TileDirtyUpload> m_pendingDirty;

    // Control de estado de entrada (evita duplicar trazos WM_POINTER + Mouse sintetizado)
    bool m_nativeStrokeActive = false;
    bool m_qtMouseStrokeActive = false;
    bool m_qtTabletStrokeActive = false;
    bool m_panningWithMouse = false;
    QPointF m_lastPanPos{};
    std::int64_t m_lastNativeSampleUs = 0;

    // Estadísticas acumuladas del trazo en curso
    int m_curSamples = 0;
    int m_curHistorical = 0;
    double m_curMaxStepMs = 0.0;
    double m_curTotalStepMs = 0.0;
    InputSource m_curSource = InputSource::Synthetic_Bench;
    InputCapabilities m_observedCaps{};
    bool m_hasObservedPenCaps = false;

    // Resultados de laboratorio y trazos reales
    QString m_outputDir;
    std::vector<BenchCaseResult> m_suiteResults;
    std::vector<LiveStrokeStats> m_liveStrokes;
    std::string m_rhiBackend = "Unknown";
    std::string m_gpuName = "Unknown";
    double m_maxProcessRamMB = 0.0;
    int m_lastUploadedTiles = 0;
    std::size_t m_lastUploadedBytes = 0;

    QString m_statusText = QStringLiteral("Listo. Dibuja con tu UGEE 1600 o ratón.");
    QString m_telemetryText = QStringLiteral("Fuente: esperando trazo...");
    QString m_compatText = QStringLiteral("Compatibilidad: esperando dispositivo...");
    QString m_lastExportPath;
};

} // namespace p3
