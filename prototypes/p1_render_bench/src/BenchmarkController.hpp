#pragma once

#include "core/BenchmarkMetrics.hpp"
#include "core/SyntheticTileGrid.hpp"

#include <QObject>
#include <QTimer>
#include <chrono>
#include <memory>
#include <mutex>
#include <vector>

class QQuickWindow;

namespace p1 {

class TileRhiItem;
class TileRenderNodeItem;

class BenchmarkController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool useRenderNode READ useRenderNode WRITE setUseRenderNode NOTIFY stateChanged)
    Q_PROPERTY(bool useRgba16F READ useRgba16F WRITE setUseRgba16F NOTIFY stateChanged)
    Q_PROPERTY(QString currentScenario READ currentScenario WRITE setCurrentScenario NOTIFY stateChanged)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString hwSummary READ hwSummary NOTIFY stateChanged)

public:
    explicit BenchmarkController(QObject* parent = nullptr);

    void attachWindowAndItems(QQuickWindow* window,
                              TileRhiItem* rhiItem,
                              TileRenderNodeItem* renderNodeItem,
                              const QString& outputDir);

    bool useRenderNode() const noexcept { return m_useRenderNode; }
    bool useRgba16F() const noexcept { return m_useRgba16F; }
    QString currentScenario() const { return m_currentScenario; }
    bool running() const noexcept { return m_running; }
    QString statusText() const { return m_statusText; }
    QString hwSummary() const { return m_hwSummary; }

    void setUseRenderNode(bool v);
    void setUseRgba16F(bool v);
    void setCurrentScenario(const QString& s);

    Q_INVOKABLE void runSingleScenario(int durationSec = 5, int runIndex = 1);
    Q_INVOKABLE void runFullSuite(int durationSecPerScenario = 4, int repeats = 2);
    Q_INVOKABLE void stopRun();

signals:
    void stateChanged();
    void suiteFinished();

private slots:
    void onFrameSwapped();
    void onNextTick();

private:
    struct SuiteStep {
        bool renderNode;
        bool rgba16f;
        QString scenario;
        int runIndex;
    };

    void startNextSuiteStep();
    void finishCurrentRun();
    void applyScenarioStep(std::uint64_t frameSeq);

    QQuickWindow* m_window = nullptr;
    TileRhiItem* m_rhiItem = nullptr;
    TileRenderNodeItem* m_renderNodeItem = nullptr;
    QString m_outputDir;

    std::unique_ptr<SyntheticTileGrid> m_grid;
    std::vector<DirtyTileUpload> m_dirtyScratch;
    BenchmarkMetrics m_metrics;
    std::vector<ScenarioSummary> m_allSummaries;

    bool m_useRenderNode = false;
    bool m_useRgba16F = false;
    QString m_currentScenario = QStringLiteral("A");
    bool m_running = false;
    bool m_suiteActive = false;
    int m_suiteDurationSec = 4;
    std::vector<SuiteStep> m_suiteQueue;
    std::size_t m_suiteIndex = 0;

    QString m_statusText = QStringLiteral("Listo. Elige escenario o ejecuta la suite completa.");
    QString m_hwSummary = QStringLiteral("Pendiente primer fotograma...");

    std::mutex m_frameMutex;
    std::chrono::steady_clock::time_point m_lastSwapTime{};
    std::chrono::steady_clock::time_point m_runStartTime{};
    bool m_hasLastSwap = false;
    std::uint64_t m_frameCounter = 0;
    int m_activeRunIndex = 1;
    int m_activeDurationSec = 5;
    QTimer m_driverTimer;
};

} // namespace p1
