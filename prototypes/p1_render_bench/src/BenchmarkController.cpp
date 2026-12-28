#include "BenchmarkController.hpp"
#include "platform/SystemMemoryProbe.hpp"
#include "render_qt/TileRenderNodeItem.hpp"
#include "render_qt/TileRhiItem.hpp"

#include <QDir>
#include <QMetaObject>
#include <QQuickWindow>
#include <QScreen>
#include <cmath>

namespace p1 {

BenchmarkController::BenchmarkController(QObject* parent)
    : QObject(parent), m_grid(std::make_unique<SyntheticTileGrid>(PixelFormat::RGBA8)) {
    m_dirtyScratch.reserve(kTotalTiles);
    m_driverTimer.setInterval(0);
    connect(&m_driverTimer, &QTimer::timeout, this, &BenchmarkController::onNextTick);
}

void BenchmarkController::attachWindowAndItems(QQuickWindow* window,
                                               TileRhiItem* rhiItem,
                                               TileRenderNodeItem* renderNodeItem,
                                               const QString& outputDir) {
    m_window = window;
    m_rhiItem = rhiItem;
    m_renderNodeItem = renderNodeItem;
    m_outputDir = outputDir;
    QDir().mkpath(m_outputDir);

    if (m_rhiItem) {
        m_rhiItem->setTileGrid(m_grid.get());
    }
    if (m_renderNodeItem) {
        m_renderNodeItem->setTileGrid(m_grid.get());
    }

    if (m_window) {
        connect(m_window, &QQuickWindow::frameSwapped,
                this, &BenchmarkController::onFrameSwapped,
                Qt::DirectConnection);
    }
}

void BenchmarkController::setUseRenderNode(bool v) {
    if (m_useRenderNode == v) return;
    m_useRenderNode = v;
    if (m_rhiItem) m_rhiItem->setVisible(!v);
    if (m_renderNodeItem) m_renderNodeItem->setVisible(v);
    emit stateChanged();
}

void BenchmarkController::setUseRgba16F(bool v) {
    if (m_useRgba16F == v) return;
    m_useRgba16F = v;
    m_grid->setFormat(v ? PixelFormat::RGBA16F : PixelFormat::RGBA8);
    if (m_rhiItem) m_rhiItem->queueFullUpload();
    if (m_renderNodeItem) m_renderNodeItem->queueFullUpload();
    emit stateChanged();
}

void BenchmarkController::setCurrentScenario(const QString& s) {
    if (m_currentScenario == s) return;
    m_currentScenario = s;
    emit stateChanged();
}

void BenchmarkController::runSingleScenario(int durationSec, int runIndex) {
    if (m_running) return;
    m_suiteActive = false;
    m_activeDurationSec = std::max(1, durationSec);
    m_activeRunIndex = runIndex;

    m_metrics.clear();
    m_metrics.reserve(static_cast<std::size_t>(m_activeDurationSec * 140));
    m_grid->setFormat(m_useRgba16F ? PixelFormat::RGBA16F : PixelFormat::RGBA8);
    if (m_rhiItem) m_rhiItem->queueFullUpload();
    if (m_renderNodeItem) m_renderNodeItem->queueFullUpload();

    {
        std::lock_guard<std::mutex> lk(m_frameMutex);
        m_hasLastSwap = false;
        m_frameCounter = 0;
        m_runStartTime = std::chrono::steady_clock::now();
    }

    m_running = true;
    m_statusText = QStringLiteral("Ejecutando %1 (%2, %3)...")
                       .arg(m_currentScenario,
                            m_useRenderNode ? QStringLiteral("QSGRenderNode") : QStringLiteral("QQuickRhiItem"),
                            m_useRgba16F ? QStringLiteral("RGBA16F") : QStringLiteral("RGBA8"));
    emit stateChanged();
    m_driverTimer.start();
}

void BenchmarkController::runFullSuite(int durationSecPerScenario, int repeats) {
    if (m_running) return;
    m_allSummaries.clear();
    m_suiteQueue.clear();
    m_suiteDurationSec = std::max(2, durationSecPerScenario);

    const QStringList scenarios = {
        QStringLiteral("A"),
        QStringLiteral("B"),
        QStringLiteral("C_full"),
        QStringLiteral("C_partial"),
        QStringLiteral("D_full"),
        QStringLiteral("D_partial"),
        QStringLiteral("E_full"),
        QStringLiteral("E_partial")
    };

    for (int rep = 1; rep <= std::max(1, repeats); ++rep) {
        for (bool useRn : {false, true}) {
            for (bool use16f : {false, true}) {
                for (const QString& sc : scenarios) {
                    m_suiteQueue.push_back(SuiteStep{useRn, use16f, sc, rep});
                }
            }
        }
    }

    m_suiteActive = true;
    m_suiteIndex = 0;
    startNextSuiteStep();
}

void BenchmarkController::startNextSuiteStep() {
    if (m_suiteIndex >= m_suiteQueue.size()) {
        m_suiteActive = false;
        m_running = false;
        const QString jsonPath = m_outputDir + QStringLiteral("/p1_summary.json");
        BenchmarkMetrics::writeSummaryJson(jsonPath.toStdString(), m_allSummaries);
        m_statusText = QStringLiteral("Suite completa finalizada (%1 ejecuciones). Guardado en %2")
                           .arg(m_allSummaries.size())
                           .arg(jsonPath);
        emit stateChanged();
        emit suiteFinished();
        return;
    }

    const SuiteStep step = m_suiteQueue[m_suiteIndex++];
    setUseRenderNode(step.renderNode);
    setUseRgba16F(step.rgba16f);
    setCurrentScenario(step.scenario);
    m_suiteActive = true; // runSingleScenario limpia m_suiteActive si no lo restauramos
    runSingleScenario(m_suiteDurationSec, step.runIndex);
    m_suiteActive = true;
}

void BenchmarkController::stopRun() {
    m_driverTimer.stop();
    m_suiteActive = false;
    if (m_running) {
        finishCurrentRun();
    }
}

void BenchmarkController::onNextTick() {
    if (!m_running) return;
    const auto now = std::chrono::steady_clock::now();
    const double elapsed = std::chrono::duration<double>(now - m_runStartTime).count();
    if (elapsed >= static_cast<double>(m_activeDurationSec)) {
        m_driverTimer.stop();
        finishCurrentRun();
        return;
    }

    std::uint64_t seq = 0;
    {
        std::lock_guard<std::mutex> lk(m_frameMutex);
        seq = m_frameCounter;
    }
    applyScenarioStep(seq);
}

void BenchmarkController::applyScenarioStep(std::uint64_t frameSeq) {
    const PixelFormat fmt = m_useRgba16F ? PixelFormat::RGBA16F : PixelFormat::RGBA8;

    auto updateCamera = [&](auto* item) {
        if (!item) return;
        if (m_currentScenario == QStringLiteral("B")) {
            const double t = static_cast<double>(frameSeq) * 0.05;
            item->setPanX(120.0 * std::sin(t));
            item->setPanY(80.0 * std::cos(t * 0.7));
            item->setZoom(0.28 + 0.14 * std::sin(t * 0.5));
        } else {
            item->setPanX(20.0);
            item->setPanY(20.0);
            item->setZoom(0.24);
        }
    };

    if (!m_useRenderNode) {
        updateCamera(m_rhiItem);
    } else {
        updateCamera(m_renderNodeItem);
    }

    int updateCount = 0;
    bool partial = false;
    if (m_currentScenario == QStringLiteral("C_full")) {
        updateCount = 10; partial = false;
    } else if (m_currentScenario == QStringLiteral("C_partial")) {
        updateCount = 10; partial = true;
    } else if (m_currentScenario == QStringLiteral("D_full")) {
        updateCount = 25; partial = false;
    } else if (m_currentScenario == QStringLiteral("D_partial")) {
        updateCount = 25; partial = true;
    } else if (m_currentScenario == QStringLiteral("E_full")) {
        updateCount = 50; partial = false;
    } else if (m_currentScenario == QStringLiteral("E_partial")) {
        updateCount = 50; partial = true;
    }

    if (updateCount > 0) {
        m_grid->stepUpdate(updateCount, partial, frameSeq, m_dirtyScratch);
        if (!m_useRenderNode && m_rhiItem) {
            m_rhiItem->queueDirtyUploads(m_dirtyScratch, fmt);
        } else if (m_useRenderNode && m_renderNodeItem) {
            m_renderNodeItem->queueDirtyUploads(m_dirtyScratch, fmt);
        }
    } else {
        if (!m_useRenderNode && m_rhiItem) m_rhiItem->update();
        if (m_useRenderNode && m_renderNodeItem) m_renderNodeItem->update();
    }
}

void BenchmarkController::onFrameSwapped() {
    if (!m_running) {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    RenderFrameTelemetry tel = m_useRenderNode
        ? (m_renderNodeItem ? m_renderNodeItem->latestTelemetry() : RenderFrameTelemetry{})
        : (m_rhiItem ? m_rhiItem->latestTelemetry() : RenderFrameTelemetry{});

    const double refreshHz = (m_window && m_window->screen())
        ? std::max(1.0, m_window->screen()->refreshRate())
        : 60.0;
    const double expectedMs = 1000.0 / refreshHz;
    const SystemMemorySnapshot mem = queryProcessAndGpuMemory();

    std::lock_guard<std::mutex> lk(m_frameMutex);
    if (!m_hasLastSwap) {
        m_hasLastSwap = true;
        m_lastSwapTime = now;
        return;
    }

    const double frametimeMs =
        std::chrono::duration<double, std::milli>(now - m_lastSwapTime).count();
    m_lastSwapTime = now;

    FrameSample sample{};
    sample.frameIndex = ++m_frameCounter;
    sample.frametimeMs = frametimeMs;
    sample.cpuSyncUploadMs = tel.cpuSyncUploadMs;
    sample.cpuRenderRecordMs = tel.cpuRenderRecordMs;
    sample.gpuFrameMs = tel.gpuFrameMs;
    sample.gpuTimingSupported = tel.gpuTimingSupported;
    sample.droppedFrame = (frametimeMs > expectedMs * 1.5);
    sample.uploadedTileCount = tel.uploadedTileCount;
    sample.uploadedBytes = tel.uploadedBytes;
    sample.processRamMB = mem.processWorkingSetMB;
    sample.gpuLocalMemMB = mem.gpuLocalMemMB;
    m_metrics.addSample(sample);

    if (m_frameCounter == 5) {
        const QString hw = QStringLiteral("Backend: %1 | GPU: %2 (%3) | MaxTex: %4 | Timestamps: %5 | RGBA16F: %6")
            .arg(QString::fromStdString(tel.backendName),
                 QString::fromStdString(tel.deviceName),
                 QString::fromStdString(tel.deviceTypeName))
            .arg(tel.maxTextureSize)
            .arg(tel.gpuTimingSupported ? QStringLiteral("Sí") : QStringLiteral("No"))
            .arg(tel.rgba16fSupported ? QStringLiteral("Sí") : QStringLiteral("No"));
        QMetaObject::invokeMethod(this, [this, hw]() {
            m_hwSummary = hw;
            emit stateChanged();
        }, Qt::QueuedConnection);
    }
}

void BenchmarkController::finishCurrentRun() {
    m_running = false;

    const RenderFrameTelemetry tel = m_useRenderNode
        ? (m_renderNodeItem ? m_renderNodeItem->latestTelemetry() : RenderFrameTelemetry{})
        : (m_rhiItem ? m_rhiItem->latestTelemetry() : RenderFrameTelemetry{});

    ScenarioMetadata meta{};
    meta.rendererMode = m_useRenderNode ? "QSGRenderNode" : "QQuickRhiItem";
    meta.scenarioId = m_currentScenario.toStdString();
    meta.pixelFormat = m_useRgba16F
        ? (tel.rgba16fSupported ? "RGBA16F" : "RGBA16F_FALLBACK_TO_RGBA8")
        : "RGBA8";
    meta.rhiBackend = tel.backendName;
    meta.gpuDeviceName = tel.deviceName;
    meta.gpuDeviceType = tel.deviceTypeName;
    meta.osDescription = queryOsDescription();
    if (m_window && m_window->screen()) {
        const QSize sz = m_window->screen()->size();
        meta.screenWidth = sz.width();
        meta.screenHeight = sz.height();
        meta.screenRefreshHz = m_window->screen()->refreshRate();
    }
    meta.timestampsSupported = tel.gpuTimingSupported;
    meta.rgba16fSupported = tel.rgba16fSupported;
    meta.runIndex = m_activeRunIndex;

    const QString csvName = QStringLiteral("%1/p1_%2_%3_%4_run%5.csv")
        .arg(m_outputDir,
             QString::fromStdString(meta.rendererMode),
             QString::fromStdString(meta.pixelFormat),
             m_currentScenario)
        .arg(m_activeRunIndex);

    m_metrics.writeCsv(csvName.toStdString(), meta);
    const ScenarioSummary sum = m_metrics.computeSummary(meta);
    m_allSummaries.push_back(sum);

    if (!m_suiteActive) {
        BenchmarkMetrics::writeSummaryJson(
            (m_outputDir + QStringLiteral("/p1_summary.json")).toStdString(),
            m_allSummaries);
        m_statusText = QStringLiteral("Listo: %1 FPS medio | p95=%2 ms | p99=%3 ms | CPU up=%4 ms | CSV=%5")
            .arg(sum.avgFps, 0, 'f', 1)
            .arg(sum.p95FrametimeMs, 0, 'f', 2)
            .arg(sum.p99FrametimeMs, 0, 'f', 2)
            .arg(sum.avgCpuUploadMs, 0, 'f', 3)
            .arg(csvName);
        emit stateChanged();
    } else {
        QMetaObject::invokeMethod(this, &BenchmarkController::startNextSuiteStep, Qt::QueuedConnection);
    }
}

} // namespace p1
