#include "BrushBenchSuite.hpp"

#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace p3 {

namespace {

constexpr double kTwoPi = 6.28318530717958647692;

std::vector<RawInputSample> buildTrajectory(const std::string& kind,
                                            double rateHz,
                                            bool omitPressureAndTwist) {
    std::vector<RawInputSample> pts;
    const double dtUs = 1e6 / rateHz;
    const int count = (kind == "fast_400hz" || kind == "fast_115hz")
        ? static_cast<int>(rateHz * 0.45)
        : static_cast<int>(rateHz * 0.80);
    pts.reserve(static_cast<std::size_t>(count));

    for (int i = 0; i < count; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(std::max(1, count - 1));
        RawInputSample s{};
        s.source = InputSource::Synthetic_Bench;
        s.phase = (i == 0) ? InputPhase::Down : ((i == count - 1) ? InputPhase::Up : InputPhase::Move);
        s.eventTimestampUs = static_cast<std::int64_t>(std::llround(i * dtUs));
        s.receivedTimestampUs = s.eventTimestampUs + 120;

        if (!omitPressureAndTwist) {
            // Rampa realista de presión + inclinación sin twist (simulando UGEE 1600)
            s.pressure = std::sin(t * 3.14159265) * 0.88 + 0.08;
            s.tiltXDeg = -18.0 + 36.0 * t;
            s.tiltYDeg = 12.0 * std::cos(t * 3.14159265);
            s.caps = {true, true, true, true, false, true};
        } else {
            // Prueba estricta §8: ejes ausentes NO se rellenan con 0.0
            s.caps = {false, false, false, false, false, false};
        }

        if (kind == "circle") {
            const double ang = t * kTwoPi;
            s.x = 640.0 + 220.0 * std::cos(ang);
            s.y = 480.0 + 180.0 * std::sin(ang);
        } else if (kind == "zigzag") {
            s.x = 200.0 + t * 900.0;
            s.y = 420.0 + 130.0 * std::sin(t * kTwoPi * 4.5);
        } else if (kind == "smudge_cross") {
            s.x = 220.0 + t * 580.0;
            s.y = 290.0 + 30.0 * std::sin(t * kTwoPi);
        } else {
            // fast_400hz / fast_115hz diagonal
            s.x = 180.0 + t * 1450.0;
            s.y = 180.0 + t * 760.0;
        }
        pts.push_back(s);
    }
    return pts;
}

BenchCaseResult executeSingleCase(const std::string& testId,
                                  const BrushPreset& preset,
                                  const std::string& trajectoryKind,
                                  double rateHz,
                                  bool omitAxes) {
    TiledSurface surf;
    if (preset.family == BrushFamily::SmudgeMix) {
        surf.seedTestColorSwatches();
    }

    NativeRasterBrushBackend backend;
    backend.setPreset(preset);
    InputNormalizer norm;

    const auto samples = buildTrajectory(trajectoryKind, rateHz, omitAxes);
    const auto tStart = std::chrono::steady_clock::now();

    double normUs = 0.0;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const auto tn0 = std::chrono::steady_clock::now();
        const NormalizedInputSample ns = norm.normalize(samples[i], samples[i].x, samples[i].y);
        const auto tn1 = std::chrono::steady_clock::now();
        normUs += std::chrono::duration<double, std::micro>(tn1 - tn0).count();

        if (i == 0) {
            backend.beginStroke(surf, ns);
        } else {
            backend.continueStroke(surf, ns);
        }
    }
    const StrokeTelemetry tel = backend.endStroke(surf);
    const auto tEnd = std::chrono::steady_clock::now();

    const std::uint64_t hash1 = surf.computeContentHash();

    // Segunda ejecución idéntica para verificar determinismo bit a bit con semilla fija (§8)
    TiledSurface surf2;
    if (preset.family == BrushFamily::SmudgeMix) {
        surf2.seedTestColorSwatches();
    }
    backend.setPreset(preset);
    norm.reset();
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const NormalizedInputSample ns = norm.normalize(samples[i], samples[i].x, samples[i].y);
        if (i == 0) backend.beginStroke(surf2, ns);
        else backend.continueStroke(surf2, ns);
    }
    backend.endStroke(surf2);
    const std::uint64_t hash2 = surf2.computeContentHash();

    BenchCaseResult res{};
    res.testId = testId;
    res.presetId = preset.id;
    res.family = toString(preset.family);
    res.tipKind = toString(preset.tipKind);
    res.trajectoryType = trajectoryKind;
    res.inputRateHz = rateHz;
    res.samplesCount = tel.samplesProcessed;
    res.dabsCount = tel.dabsEmitted;
    res.totalNormMs = normUs / 1000.0;
    res.totalEvalMs = tel.totalBrushEvalUs / 1000.0;
    res.totalRasterMs = tel.totalRasterUs / 1000.0;
    res.totalCpuMs = std::chrono::duration<double, std::milli>(tEnd - tStart).count();
    res.dirtyTilesTouched = tel.dirtyTilesTouched;
    res.surfaceCpuMB = static_cast<double>(surf.allocatedCpuBytes()) / (1024.0 * 1024.0);
    res.coverageRatio = surf.computeInkCoverageRatio();
    res.contentHash = hash1;
    res.deterministicMatch = (hash1 == hash2);
    // Si omitAxes == true, verificar que el trazo pintó (no quedó en 0.0 invisible)
    res.missingAxisSafe = !omitAxes || (res.coverageRatio > 0.001);
    return res;
}

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else out += c;
    }
    return out;
}

} // namespace

std::vector<BenchCaseResult> BrushBenchSuite::runAutomatedSuite() {
    const auto presets = NativeRasterBrushBackend::defaultPresets();
    std::vector<BenchCaseResult> out;

    // 1. Entintado a 400 Hz vs 115 Hz (reflejando hallazgo real P2)
    out.push_back(executeSingleCase("inking_fast_400hz", presets[0], "fast_400hz", 400.0, false));
    out.push_back(executeSingleCase("inking_fast_115hz", presets[0], "fast_115hz", 115.0, false));
    out.push_back(executeSingleCase("inking_circle_400hz", presets[0], "circle", 400.0, false));

    // 2. Lápiz texturizado (punta bitmap + grano + inclinación)
    out.push_back(executeSingleCase("pencil_zigzag_400hz", presets[1], "zigzag", 400.0, false));

    // 3. Aerógrafo (flujo acumulado + opacidad indirecta)
    out.push_back(executeSingleCase("airbrush_circle_400hz", presets[2], "circle", 400.0, false));

    // 4. Pincel de mezcla sobre franjas de color
    out.push_back(executeSingleCase("smudge_cross_400hz", presets[3], "smudge_cross", 400.0, false));

    // 5. Prueba estricta §8: dispositivo sin eje presión ni twist (no debe colapsar a 0)
    out.push_back(executeSingleCase("inking_no_pressure_axis", presets[0], "circle", 200.0, true));

    return out;
}

bool BrushBenchSuite::writeCsv(const std::string& path, const std::vector<BenchCaseResult>& results) {
    std::ofstream f(path);
    if (!f.is_open()) return false;

    f << "test_id,preset_id,family,tip_kind,trajectory,rate_hz,samples,dabs,"
      << "norm_ms,eval_ms,raster_ms,total_cpu_ms,dirty_tiles,surface_mb,coverage_pct,"
      << "content_hash_hex,deterministic_match,missing_axis_safe\n";

    f << std::fixed << std::setprecision(4);
    for (const auto& r : results) {
        f << r.testId << ','
          << r.presetId << ','
          << r.family << ','
          << r.tipKind << ','
          << r.trajectoryType << ','
          << r.inputRateHz << ','
          << r.samplesCount << ','
          << r.dabsCount << ','
          << r.totalNormMs << ','
          << r.totalEvalMs << ','
          << r.totalRasterMs << ','
          << r.totalCpuMs << ','
          << r.dirtyTilesTouched << ','
          << r.surfaceCpuMB << ','
          << (r.coverageRatio * 100.0) << ','
          << std::hex << r.contentHash << std::dec << ','
          << (r.deterministicMatch ? "true" : "false") << ','
          << (r.missingAxisSafe ? "true" : "false") << '\n';
    }
    return true;
}

bool BrushBenchSuite::writeSummaryJson(const std::string& path,
                                       const std::vector<BenchCaseResult>& suiteResults,
                                       const std::vector<LiveStrokeStats>& liveResults,
                                       const std::vector<PresetCompatibilityReport>& compatReports,
                                       const std::string& osDesc,
                                       const std::string& rhiBackend,
                                       const std::string& gpuName,
                                       double maxProcessRamMB) {
    std::ofstream f(path);
    if (!f.is_open()) return false;

    f << std::fixed << std::setprecision(4);
    f << "{\n";
    f << "  \"os\": \"" << jsonEscape(osDesc) << "\",\n";
    f << "  \"rhi_backend\": \"" << jsonEscape(rhiBackend) << "\",\n";
    f << "  \"gpu_device\": \"" << jsonEscape(gpuName) << "\",\n";
    f << "  \"max_process_ram_mb\": " << maxProcessRamMB << ",\n";

    f << "  \"deterministic_suite\": [\n";
    for (std::size_t i = 0; i < suiteResults.size(); ++i) {
        const auto& r = suiteResults[i];
        f << "    {\n";
        f << "      \"test_id\": \"" << jsonEscape(r.testId) << "\",\n";
        f << "      \"preset_id\": \"" << jsonEscape(r.presetId) << "\",\n";
        f << "      \"family\": \"" << jsonEscape(r.family) << "\",\n";
        f << "      \"tip_kind\": \"" << jsonEscape(r.tipKind) << "\",\n";
        f << "      \"input_rate_hz\": " << r.inputRateHz << ",\n";
        f << "      \"samples\": " << r.samplesCount << ",\n";
        f << "      \"dabs\": " << r.dabsCount << ",\n";
        f << "      \"total_cpu_ms\": " << r.totalCpuMs << ",\n";
        f << "      \"raster_ms\": " << r.totalRasterMs << ",\n";
        f << "      \"dirty_tiles_touched\": " << r.dirtyTilesTouched << ",\n";
        f << "      \"surface_cpu_mb\": " << r.surfaceCpuMB << ",\n";
        f << "      \"coverage_pct\": " << (r.coverageRatio * 100.0) << ",\n";
        f << "      \"deterministic_match\": " << (r.deterministicMatch ? "true" : "false") << ",\n";
        f << "      \"missing_axis_safe\": " << (r.missingAxisSafe ? "true" : "false") << "\n";
        f << "    }" << (i + 1 < suiteResults.size() ? "," : "") << "\n";
    }
    f << "  ],\n";

    f << "  \"live_strokes\": [\n";
    for (std::size_t i = 0; i < liveResults.size(); ++i) {
        const auto& l = liveResults[i];
        f << "    {\n";
        f << "      \"preset_id\": \"" << jsonEscape(l.presetId) << "\",\n";
        f << "      \"input_source\": \"" << jsonEscape(l.sourceLabel) << "\",\n";
        f << "      \"samples\": " << l.samples << ",\n";
        f << "      \"historical_samples\": " << l.historicalSamples << ",\n";
        f << "      \"dabs\": " << l.dabs << ",\n";
        f << "      \"avg_step_ms\": " << l.avgStepMs << ",\n";
        f << "      \"max_step_ms\": " << l.maxStepMs << ",\n";
        f << "      \"dirty_tiles\": " << l.dirtyTiles << "\n";
        f << "    }" << (i + 1 < liveResults.size() ? "," : "") << "\n";
    }
    f << "  ],\n";

    f << "  \"compatibility_reports\": [\n";
    for (std::size_t i = 0; i < compatReports.size(); ++i) {
        const auto& c = compatReports[i];
        f << "    {\n";
        f << "      \"preset_id\": \"" << jsonEscape(c.presetId) << "\",\n";
        f << "      \"backend_type\": \"" << jsonEscape(c.backendType) << "\",\n";
        f << "      \"conserved_count\": " << c.conservedParams.size() << ",\n";
        f << "      \"missing_hardware_axes\": [";
        for (std::size_t j = 0; j < c.missingInputAxes.size(); ++j) {
            f << "\"" << jsonEscape(c.missingInputAxes[j]) << "\"";
            if (j + 1 < c.missingInputAxes.size()) f << ", ";
        }
        f << "]\n";
        f << "    }" << (i + 1 < compatReports.size() ? "," : "") << "\n";
    }
    f << "  ]\n";
    f << "}\n";
    return true;
}

} // namespace p3
