#pragma once

#include "BrushEngine.hpp"
#include "TiledSurface.hpp"

#include <string>
#include <vector>

namespace p3 {

struct BenchCaseResult {
    std::string testId;
    std::string presetId;
    std::string family;
    std::string tipKind;
    std::string trajectoryType;
    double inputRateHz = 0.0;
    int samplesCount = 0;
    int dabsCount = 0;
    double totalNormMs = 0.0;
    double totalEvalMs = 0.0;
    double totalRasterMs = 0.0;
    double totalCpuMs = 0.0;
    int dirtyTilesTouched = 0;
    double surfaceCpuMB = 0.0;
    double coverageRatio = 0.0;
    std::uint64_t contentHash = 0;
    bool deterministicMatch = false;
    bool missingAxisSafe = false;
};

struct LiveStrokeStats {
    std::string presetId;
    std::string sourceLabel;
    int samples = 0;
    int historicalSamples = 0;
    int dabs = 0;
    double avgStepMs = 0.0;
    double maxStepMs = 0.0;
    int dirtyTiles = 0;
};

// Laboratorio reproducible (§7 y §8 de 01_BRUSH_ENGINE):
// Ejecuta trayectorias deterministas sobre las 4 familias y valida determinismo, ejes ausentes y CPU/RAM.
class BrushBenchSuite {
public:
    static std::vector<BenchCaseResult> runAutomatedSuite();

    static bool writeSummaryJson(const std::string& path,
                                 const std::vector<BenchCaseResult>& suiteResults,
                                 const std::vector<LiveStrokeStats>& liveResults,
                                 const std::vector<PresetCompatibilityReport>& compatReports,
                                 const std::string& osDesc,
                                 const std::string& rhiBackend,
                                 const std::string& gpuName,
                                 double maxProcessRamMB);

    static bool writeCsv(const std::string& path, const std::vector<BenchCaseResult>& results);
};

} // namespace p3
