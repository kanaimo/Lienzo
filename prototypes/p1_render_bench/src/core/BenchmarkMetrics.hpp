#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace p1 {

struct FrameSample {
    std::uint64_t frameIndex = 0;
    double frametimeMs = 0.0;        // Intervalo entre frameSwapped consecutivos
    double cpuSyncUploadMs = 0.0;    // Tiempo CPU en preparación y creación de batch
    double cpuRenderRecordMs = 0.0;  // Tiempo CPU grabando comandos RHI
    double gpuFrameMs = 0.0;         // QRhiCommandBuffer::lastCompletedGpuTime()*1000 (0 si no soportado)
    bool gpuTimingSupported = false;
    bool droppedFrame = false;
    int uploadedTileCount = 0;
    std::size_t uploadedBytes = 0;
    double processRamMB = 0.0;
    double gpuLocalMemMB = 0.0;      // -1 si no observable por plataforma/API
};

struct ScenarioMetadata {
    std::string rendererMode;     // "QQuickRhiItem" | "QSGRenderNode"
    std::string scenarioId;       // "A", "B", "C_full", "C_partial", ...
    std::string pixelFormat;      // "RGBA8" | "RGBA16F"
    std::string rhiBackend;       // "D3D11" | "D3D12" | "Vulkan" | "OpenGL" | ...
    std::string gpuDeviceName;
    std::string gpuDeviceType;
    std::string osDescription;
    int screenWidth = 0;
    int screenHeight = 0;
    double screenRefreshHz = 60.0;
    bool timestampsSupported = false;
    bool rgba16fSupported = false;
    int runIndex = 1;
};

struct ScenarioSummary {
    ScenarioMetadata meta;
    std::size_t sampleCount = 0;
    std::size_t droppedFrames = 0;
    double durationSec = 0.0;
    double avgFps = 0.0;
    double avgFrametimeMs = 0.0;
    double p95FrametimeMs = 0.0;
    double p99FrametimeMs = 0.0;
    double maxFrametimeMs = 0.0;
    double avgCpuUploadMs = 0.0;
    double avgCpuRenderMs = 0.0;
    double avgGpuFrameMs = 0.0;
    double maxProcessRamMB = 0.0;
    double maxGpuLocalMemMB = -1.0;
};

class BenchmarkMetrics {
public:
    void clear();
    void reserve(std::size_t count);
    void addSample(const FrameSample& sample);

    ScenarioSummary computeSummary(const ScenarioMetadata& meta) const;

    bool writeCsv(const std::string& filePath, const ScenarioMetadata& meta) const;
    static bool writeSummaryJson(const std::string& filePath,
                                 const std::vector<ScenarioSummary>& summaries);

private:
    std::vector<FrameSample> m_samples;
};

} // namespace p1
