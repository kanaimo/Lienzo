#pragma once

#include "CanvasSqliteStore.hpp"

#include <string>
#include <vector>

namespace p4 {

struct TileSizeBenchRow {
    int tileSize = 256;
    int tileCount = 0;
    double rawMB = 0.0;
    double dbMB = 0.0;
    double compressionRatio = 0.0;
    double writeMs = 0.0;
    double randomReadMs = 0.0;
};

struct CrashRoundResult {
    int round = 0;
    bool childHardKilled = false;
    bool integrityOk = false;
    std::size_t expectedCommittedTiles = 0;
    std::size_t actualCommittedTiles = 0;
    bool exactRecovery = false;
};

struct P4BenchReport {
    std::string osDesc;
    double maxProcessRamMB = 0.0;

    // 1. Documento 2,000 tiles (500 MB raw) + jerarquía + estática/animada + CoW dedup
    int totalTilesCreated = 0;
    double rawDocumentMB = 0.0;
    double compressedWalDbMB = 0.0;
    double compressionRatio = 0.0;
    std::size_t uniqueBlocks = 0;
    std::size_t totalMappings = 0;
    double initialWriteMs = 0.0;

    // 2. Guardado incremental (5% = 100 tiles)
    int incrementalTilesModified = 100;
    double incrementalWriteMs = 0.0;

    // 3. Prueba de presupuesto RAM (LRU 16 MB sobre 500 MB de tiles)
    double lruBudgetMB = 16.0;
    double lruPeakResidentMB = 0.0;
    std::size_t lruEvictions = 0;
    std::size_t lruReloadHits = 0;
    bool lruReloadVerified = false;

    // 4. Exportación atómica VACUUM INTO + preservación jerarquía
    double vacuumIntoMs = 0.0;
    double exportedFileMB = 0.0;
    bool layerTreePreserved = false;
    bool staticAndAnimatedCoexist = false;
    bool exportedIntegrityOk = false;

    // 5. Comparativa 256x256 vs 512x512
    std::vector<TileSizeBenchRow> tileSizeComparison;

    // 6. Recuperación tras 10 cierres abruptos reales (TerminateProcess / SIGKILL)
    int crashRoundsPassed = 0;
    int crashRoundsTotal = 10;
    std::vector<CrashRoundResult> crashRounds;
};

class CanvasBenchSuite {
public:
    static P4BenchReport runFullSuite(const std::string& workDir,
                                      const std::string& selfExePath,
                                      const std::string& osDesc);

    // Modo subproceso trabajador para simular caída abrupta del proceso sin cerrar SQLite
    [[noreturn]] static void runCrashWorkerAndHardKill(const std::string& dbPath, int round);

    static bool writeSummaryJson(const std::string& path, const P4BenchReport& report);
    static bool writeCsv(const std::string& path, const P4BenchReport& report);
};

} // namespace p4
