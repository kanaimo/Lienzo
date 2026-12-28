#pragma once

#include "core/InputSessionLogger.hpp"

#include <QPointF>
#include <QQuickItem>
#include <vector>

namespace p2 {

class QtStylusProbeItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QString currentTestTag READ currentTestTag WRITE setCurrentTestTag NOTIFY hudChanged)
    Q_PROPERTY(QString deviceSummary READ deviceSummary NOTIFY hudChanged)
    Q_PROPERTY(QString liveCapabilities READ liveCapabilities NOTIFY hudChanged)
    Q_PROPERTY(double livePressure READ livePressure NOTIFY hudChanged)
    Q_PROPERTY(bool pressureAvailable READ pressureAvailable NOTIFY hudChanged)
    Q_PROPERTY(double liveTiltX READ liveTiltX NOTIFY hudChanged)
    Q_PROPERTY(double liveTiltY READ liveTiltY NOTIFY hudChanged)
    Q_PROPERTY(bool tiltAvailable READ tiltAvailable NOTIFY hudChanged)
    Q_PROPERTY(double liveTwist READ liveTwist NOTIFY hudChanged)
    Q_PROPERTY(bool twistAvailable READ twistAvailable NOTIFY hudChanged)
    Q_PROPERTY(QString lastTool READ lastTool NOTIFY hudChanged)
    Q_PROPERTY(quint64 sampleCount READ sampleCount NOTIFY hudChanged)

public:
    explicit QtStylusProbeItem(QQuickItem* parent = nullptr);

    void setLogger(InputSessionLogger* logger, InputRoute qtRoute);
    void connectWindowSignals();

    QString currentTestTag() const { return m_testTag; }
    void setCurrentTestTag(const QString& tag);

    QString deviceSummary() const { return m_deviceSummary; }
    QString liveCapabilities() const { return m_liveCapabilities; }
    double livePressure() const noexcept { return m_livePressure; }
    bool pressureAvailable() const noexcept { return m_pressureAvailable; }
    double liveTiltX() const noexcept { return m_liveTiltX; }
    double liveTiltY() const noexcept { return m_liveTiltY; }
    bool tiltAvailable() const noexcept { return m_tiltAvailable; }
    double liveTwist() const noexcept { return m_liveTwist; }
    bool twistAvailable() const noexcept { return m_twistAvailable; }
    QString lastTool() const { return m_lastTool; }
    quint64 sampleCount() const noexcept { return m_sampleCount; }

    Q_INVOKABLE void clearStrokes();
    Q_INVOKABLE QString exportResults(const QString& outDir, const QString& activeBackend);

signals:
    void hudChanged();
    void testTagChanged(const QString& tag);

protected:
    bool event(QEvent* ev) override;
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override;

private slots:
    void onFrameSwapped();

private:
    struct StrokeVertex {
        float x;
        float y;
        float r;
        float g;
        float b;
        float a;
    };

    void handleTabletEvent(class QTabletEvent* te, std::int64_t rxUs);
    void handlePointerEvent(class QPointerEvent* pe, std::int64_t rxUs);

    InputSessionLogger* m_logger = nullptr;
    InputRoute m_qtRoute = InputRoute::Qt_WM_POINTER;
    bool m_windowConnected = false;

    QString m_testTag = QStringLiteral("slow");
    QString m_deviceSummary = QStringLiteral("Acerca o apoya el lápiz UGEE para detectar capacidades...");
    QString m_liveCapabilities = QStringLiteral("Sin datos aún");
    double m_livePressure = 0.0;
    bool m_pressureAvailable = false;
    double m_liveTiltX = 0.0;
    double m_liveTiltY = 0.0;
    bool m_tiltAvailable = false;
    double m_liveTwist = 0.0;
    bool m_twistAvailable = false;
    QString m_lastTool = QStringLiteral("N/A");
    quint64 m_sampleCount = 0;

    // Segmentos para dibujar trazos con QSGGeometryNode sin suavizado
    std::vector<StrokeVertex> m_vertices;
    bool m_hasPrevPoint = false;
    QPointF m_prevPoint;
    std::vector<std::uint64_t> m_pendingQueuedIndices;
};

} // namespace p2
