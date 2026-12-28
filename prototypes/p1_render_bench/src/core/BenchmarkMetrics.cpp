#include "BenchmarkMetrics.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <numeric>
#include <sstream>

namespace p1 {

namespace {

double percentileSorted(const std::vector<double>& sorted, double p) {
    if (sorted.empty()) {
        return 0.0;
    }
    const double idx = p * static_cast<double>(sorted.size() - 1);
    const std::size_t lo = static_cast<std::size_t>(std::floor(idx));
    const std::size_t hi = static_cast<std::size_t>(std::ceil(idx));
    const double frac = idx - static_cast<double>(lo);
    return sorted[lo] * (1.0 - frac) + sorted[hi] * frac;
}

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += c; break;
        }
    }
    return out;
}

} // namespace

void BenchmarkMetrics::clear() {
    m_samples.clear();
}

void BenchmarkMetrics::reserve(std::size_t count) {
    m_samples.reserve(count);
}

void BenchmarkMetrics::addSample(const FrameSample& sample) {
    m_samples.push_back(sample);
}

ScenarioSummary BenchmarkMetrics::computeSummary(const ScenarioMetadata& meta) const {
    ScenarioSummary summary{};
    summary.meta = meta;
    summary.sampleCount = m_samples.size();
    if (m_samples.empty()) {
        return summary;
    }

    std::vector<double> frametimes;
    frametimes.reserve(m_samples.size());

    double sumFrametime = 0.0;
    double sumCpuUpload = 0.0;
    double sumCpuRender = 0.0;
    double sumGpu = 0.0;
    std::size_t gpuCount = 0;

    for (const auto& s : m_samples) {
        frametimes.push_back(s.frametimeMs);
        sumFrametime += s.frametimeMs;
        sumCpuUpload += s.cpuSyncUploadMs;
        sumCpuRender += s.cpuRenderRecordMs;
        if (s.gpuTimingSupported && s.gpuFrameMs > 0.0) {
            sumGpu += s.gpuFrameMs;
            ++gpuCount;
        }
        if (s.droppedFrame) {
            ++summary.droppedFrames;
        }
        summary.maxProcessRamMB = std::max(summary.maxProcessRamMB, s.processRamMB);
        if (s.gpuLocalMemMB >= 0.0) {
            summary.maxGpuLocalMemMB = std::max(summary.maxGpuLocalMemMB, s.gpuLocalMemMB);
        }
    }

    std::sort(frametimes.begin(), frametimes.end());

    const double n = static_cast<double>(m_samples.size());
    summary.durationSec = sumFrametime / 1000.0;
    summary.avgFrametimeMs = sumFrametime / n;
    summary.avgFps = (summary.avgFrametimeMs > 0.0) ? (1000.0 / summary.avgFrametimeMs) : 0.0;
    summary.p95FrametimeMs = percentileSorted(frametimes, 0.95);
    summary.p99FrametimeMs = percentileSorted(frametimes, 0.99);
    summary.maxFrametimeMs = frametimes.back();
    summary.avgCpuUploadMs = sumCpuUpload / n;
    summary.avgCpuRenderMs = sumCpuRender / n;
    summary.avgGpuFrameMs = (gpuCount > 0) ? (sumGpu / static_cast<double>(gpuCount)) : -1.0;

    return summary;
}

bool BenchmarkMetrics::writeCsv(const std::string& filePath, const ScenarioMetadata& meta) const {
    std::ofstream out(filePath, std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    out << "# renderer=" << meta.rendererMode
        << ",scenario=" << meta.scenarioId
        << ",format=" << meta.pixelFormat
        << ",backend=" << meta.rhiBackend
        << ",gpu=" << meta.gpuDeviceName
        << ",screen=" << meta.screenWidth << "x" << meta.screenHeight << "@" << meta.screenRefreshHz << "Hz"
        << ",run=" << meta.runIndex << "\n";

    out << "frame_index,frametime_ms,cpu_upload_ms,cpu_render_record_ms,gpu_frame_ms,"
           "gpu_timing_supported,dropped_frame,uploaded_tiles,uploaded_bytes,process_ram_mb,gpu_local_mem_mb\n";

    out << std::fixed << std::setprecision(4);
    for (const auto& s : m_samples) {
        out << s.frameIndex << ","
            << s.frametimeMs << ","
            << s.cpuSyncUploadMs << ","
            << s.cpuRenderRecordMs << ","
            << (s.gpuTimingSupported ? s.gpuFrameMs : -1.0) << ","
            << (s.gpuTimingSupported ? 1 : 0) << ","
            << (s.droppedFrame ? 1 : 0) << ","
            << s.uploadedTileCount << ","
            << s.uploadedBytes << ","
            << s.processRamMB << ","
            << s.gpuLocalMemMB << "\n";
    }
    return true;
}

bool BenchmarkMetrics::writeSummaryJson(const std::string& filePath,
                                        const std::vector<ScenarioSummary>& summaries) {
    std::ofstream out(filePath, std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    out << std::fixed << std::setprecision(4);
    out << "{\n  \"summaries\": [\n";
    for (std::size_t i = 0; i < summaries.size(); ++i) {
        const auto& s = summaries[i];
        out << "    {\n"
            << "      \"renderer\": \"" << jsonEscape(s.meta.rendererMode) << "\",\n"
            << "      \"scenario\": \"" << jsonEscape(s.meta.scenarioId) << "\",\n"
            << "      \"pixel_format\": \"" << jsonEscape(s.meta.pixelFormat) << "\",\n"
            << "      \"rhi_backend\": \"" << jsonEscape(s.meta.rhiBackend) << "\",\n"
            << "      \"gpu_device\": \"" << jsonEscape(s.meta.gpuDeviceName) << "\",\n"
            << "      \"gpu_type\": \"" << jsonEscape(s.meta.gpuDeviceType) << "\",\n"
            << "      \"os\": \"" << jsonEscape(s.meta.osDescription) << "\",\n"
            << "      \"screen_width\": " << s.meta.screenWidth << ",\n"
            << "      \"screen_height\": " << s.meta.screenHeight << ",\n"
            << "      \"screen_refresh_hz\": " << s.meta.screenRefreshHz << ",\n"
            << "      \"timestamps_supported\": " << (s.meta.timestampsSupported ? "true" : "false") << ",\n"
            << "      \"rgba16f_supported\": " << (s.meta.rgba16fSupported ? "true" : "false") << ",\n"
            << "      \"run_index\": " << s.meta.runIndex << ",\n"
            << "      \"sample_count\": " << s.sampleCount << ",\n"
            << "      \"dropped_frames\": " << s.droppedFrames << ",\n"
            << "      \"duration_sec\": " << s.durationSec << ",\n"
            << "      \"avg_fps\": " << s.avgFps << ",\n"
            << "      \"avg_frametime_ms\": " << s.avgFrametimeMs << ",\n"
            << "      \"p95_frametime_ms\": " << s.p95FrametimeMs << ",\n"
            << "      \"p99_frametime_ms\": " << s.p99FrametimeMs << ",\n"
            << "      \"max_frametime_ms\": " << s.maxFrametimeMs << ",\n"
            << "      \"avg_cpu_upload_ms\": " << s.avgCpuUploadMs << ",\n"
            << "      \"avg_cpu_render_record_ms\": " << s.avgCpuRenderMs << ",\n"
            << "      \"avg_gpu_frame_ms\": " << s.avgGpuFrameMs << ",\n"
            << "      \"max_process_ram_mb\": " << s.maxProcessRamMB << ",\n"
            << "      \"max_gpu_local_mem_mb\": " << s.maxGpuLocalMemMB << "\n"
            << "    }" << (i + 1 < summaries.size() ? "," : "") << "\n";
    }
    out << "  ]\n}\n";
    return true;
}

} // namespace p1
