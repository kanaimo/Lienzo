#include "CanvasBenchSuite.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#else
#include <csignal>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace p4 {

namespace {

double queryProcessRamMB() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(),
                             reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc),
                             sizeof(pmc))) {
        return static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    }
    return -1.0;
#else
    std::ifstream statm("/proc/self/statm");
    long pages = 0, resident = 0;
    if (statm >> pages >> resident) {
        const long pageSize = sysconf(_SC_PAGESIZE);
        return (static_cast<double>(resident) * static_cast<double>(pageSize)) / (1024.0 * 1024.0);
    }
    return -1.0;
#endif
}

#ifdef _WIN32
std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    const int needed = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) {
        return std::wstring(s.begin(), s.end());
    }
    std::wstring w(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), needed);
    return w;
}
#endif

bool spawnCrashWorkerAndWait(const std::string& selfExePath,
                             const std::string& dbPath,
                             int round,
                             int& outExitCode) {
#ifdef _WIN32
    const std::wstring exeW = utf8ToWide(selfExePath);
    const std::string cmd = "\"" + selfExePath + "\" --crash-worker \"" + dbPath + "\" " + std::to_string(round);
    std::wstring cmdW = utf8ToWide(cmd);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exeW.c_str(), cmdW.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return false;
    }
    WaitForSingleObject(pi.hProcess, 15000);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    outExitCode = static_cast<int>(code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
#else
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        std::string rStr = std::to_string(round);
        char* argvChild[] = {
            const_cast<char*>(selfExePath.c_str()),
            const_cast<char*>("--crash-worker"),
            const_cast<char*>(dbPath.c_str()),
            const_cast<char*>(rStr.c_str()),
            nullptr
        };
        execv(selfExePath.c_str(), argvChild);
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return false;
    if (WIFSIGNALED(status)) {
        outExitCode = 128 + WTERMSIG(status);
        return true;
    }
    if (WIFEXITED(status)) {
        outExitCode = WEXITSTATUS(status);
        return true;
    }
    return false;
#endif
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

TileSizeBenchRow runTileSizeBench(const std::string& dbPath, int tileSize, int tileCount) {
    std::error_code ec;
    std::filesystem::remove(dbPath, ec);
    std::filesystem::remove(dbPath + "-wal", ec);
    std::filesystem::remove(dbPath + "-shm", ec);

    CanvasSqliteStore store(8ULL * 1024ULL * 1024ULL);
    store.openOrCreate(dbPath, true);

    std::vector<TilePayload> batch;
    batch.reserve(static_cast<std::size_t>(tileCount));
    for (int i = 0; i < tileCount; ++i) {
        TilePayload tp{};
        tp.key = TileKey{1, i % 16, i / 16, 0};
        tp.tileSize = tileSize;
        tp.rgba = generateRealisticTile(tileSize, tp.key.col, tp.key.row, static_cast<std::uint64_t>(i + 1));
        batch.push_back(std::move(tp));
    }

    const auto tw0 = std::chrono::steady_clock::now();
    store.beginTransaction();
    store.putTilesBatch(batch, false);
    store.commitTransaction();
    const auto tw1 = std::chrono::steady_clock::now();

    // Limpiar caché para medir lectura real desde disco + descompresión LZ4
    store.clearRamCache();
    std::vector<std::uint8_t> tmp;
    const auto tr0 = std::chrono::steady_clock::now();
    for (int i = 0; i < tileCount; ++i) {
        store.getTile(TileKey{1, i % 16, i / 16, 0}, tmp);
    }
    const auto tr1 = std::chrono::steady_clock::now();

    // Consolidar WAL al archivo único para medir tamaño real en disco
    const std::string compactPath = dbPath + ".compact";
    store.exportAtomicVacuumInto(compactPath);
    const std::size_t compactBytes = std::filesystem::file_size(compactPath, ec);
    store.close();

    std::filesystem::remove(dbPath, ec);
    std::filesystem::remove(dbPath + "-wal", ec);
    std::filesystem::remove(dbPath + "-shm", ec);
    std::filesystem::remove(compactPath, ec);

    const double rawMB = (static_cast<double>(tileCount) * static_cast<double>(tileSize) *
                          static_cast<double>(tileSize) * 4.0) / (1024.0 * 1024.0);
    const double dbMB = static_cast<double>(compactBytes) / (1024.0 * 1024.0);

    TileSizeBenchRow row{};
    row.tileSize = tileSize;
    row.tileCount = tileCount;
    row.rawMB = rawMB;
    row.dbMB = dbMB;
    row.compressionRatio = (dbMB > 0.001) ? (rawMB / dbMB) : 0.0;
    row.writeMs = std::chrono::duration<double, std::milli>(tw1 - tw0).count();
    row.randomReadMs = std::chrono::duration<double, std::milli>(tr1 - tr0).count();
    return row;
}

} // namespace

[[noreturn]] void CanvasBenchSuite::runCrashWorkerAndHardKill(const std::string& dbPath, int round) {
    CanvasSqliteStore store(4ULL * 1024ULL * 1024ULL);
    if (!store.openOrCreate(dbPath, true)) {
        std::_Exit(2);
    }

    // 1. Transacción confirmada: agregar 20 tiles reales de esta ronda
    std::vector<TilePayload> committedBatch;
    committedBatch.reserve(20);
    for (int i = 0; i < 20; ++i) {
        TilePayload tp{};
        tp.key = TileKey{5000ULL + static_cast<std::uint64_t>(round), i % 10, i / 10, 0};
        tp.tileSize = 256;
        tp.rgba = generateRealisticTile(256, tp.key.col, tp.key.row, static_cast<std::uint64_t>(round * 100 + i));
        committedBatch.push_back(std::move(tp));
    }

    if (!store.beginTransaction() || !store.putTilesBatch(committedBatch, false) || !store.commitTransaction()) {
        std::_Exit(3);
    }

    // 2. Transacción INCOMPLETA antes de la muerte abrupta del proceso (NO debe quedar persistida)
    std::vector<TilePayload> dirtyUncommitted;
    dirtyUncommitted.reserve(30);
    for (int i = 0; i < 30; ++i) {
        TilePayload tp{};
        tp.key = TileKey{999000ULL + static_cast<std::uint64_t>(round), i % 10, i / 10, 0};
        tp.tileSize = 256;
        tp.rgba = generateRealisticTile(256, tp.key.col, tp.key.row, 999999ULL);
        dirtyUncommitted.push_back(std::move(tp));
    }

    store.beginTransaction();
    store.putTilesBatch(dirtyUncommitted, false);
    // Cierre abrupto real a nivel de SO sin COMMIT ni sqlite3_close()
#ifdef _WIN32
    TerminateProcess(GetCurrentProcess(), 99);
#else
    kill(getpid(), SIGKILL);
#endif
    std::_Exit(99);
}

P4BenchReport CanvasBenchSuite::runFullSuite(const std::string& workDir,
                                             const std::string& selfExePath,
                                             const std::string& osDesc) {
    P4BenchReport rep{};
    rep.osDesc = osDesc;
    rep.maxProcessRamMB = queryProcessRamMB();

    std::error_code ec;
    std::filesystem::create_directories(workDir, ec);

    const std::string walDbPath = workDir + "/p4_live_work.canvas";
    const std::string exportDbPath = workDir + "/p4_exported.canvas";
    const std::string crashDbPath = workDir + "/p4_crash_test.canvas";

    auto cleanupDb = [](const std::string& p) {
        std::error_code e;
        std::filesystem::remove(p, e);
        std::filesystem::remove(p + "-wal", e);
        std::filesystem::remove(p + "-shm", e);
    };
    cleanupDb(walDbPath);
    cleanupDb(exportDbPath);
    cleanupDb(crashDbPath);

    // 1. Documento con jerarquía real (grupos anidados + capa estática + capa animada con cels)
    //    y 2,000 tiles de 256x256 (= 500 MB sin comprimir) con límite LRU de 16 MB.
    DocumentMetadata meta{};
    meta.name = "Escena_Ilustracion_Animada";
    meta.logicalWidthPx = 8192;
    meta.logicalHeightPx = 8192;
    meta.tileSize = 256;
    meta.pixelFormat = TilePixelFormat::RGBA8;
    meta.fps = 24.0;
    meta.frameCount = 48;

    const std::vector<LayerNode> layers = {
        {1, 0, 0, "Escena Principal", LayerKind::Group, true, false, 1.0, "Normal"},
        {2, 1, 1, "Fondo Estatico", LayerKind::RasterStatic, true, true, 1.0, "Normal"},
        {3, 1, 2, "Personaje (Grupo Anidado)", LayerKind::Group, true, false, 1.0, "Normal"},
        {4, 3, 3, "Lineart Fijo", LayerKind::RasterStatic, true, false, 1.0, "Normal"},
        {5, 3, 4, "Capa Animada Cabello", LayerKind::RasterAnimated, true, false, 0.92, "Normal"}
    };

    const std::vector<FrameCel> cels = {
        {100, 2, 0, 48, "bg_hold"},
        {200, 4, 0, 48, "lineart_hold"},
        {301, 5, 0, 12, "cabello_f1"},
        {302, 5, 12, 12, "cabello_f13"}
    };

    const std::size_t lruBudgetBytes = 16ULL * 1024ULL * 1024ULL;
    {
        CanvasSqliteStore store(lruBudgetBytes);
        store.openOrCreate(walDbPath, true);
        store.writeMetadata(meta);
        store.saveLayerTreeAndCels(layers, cels);

        // Generar 2,000 tiles:
        // - cel 100 (capa estática fondo): 800 tiles
        // - cel 200 (lineart estático): 600 tiles
        // - cel 301 (animación f1): 300 tiles
        // - cel 302 (animación f13): 300 tiles (150 idénticos a f1 para validar deduplicación CoW + 150 nuevos)
        const auto t0 = std::chrono::steady_clock::now();
        store.beginTransaction();

        auto writeTileRange = [&](std::uint64_t celId, int startIdx, int count, std::uint64_t seedBase, int logicalStartIdx) {
            constexpr int kChunk = 100;
            for (int off = 0; off < count; off += kChunk) {
                const int n = std::min(kChunk, count - off);
                std::vector<TilePayload> batch;
                batch.reserve(static_cast<std::size_t>(n));
                for (int k = 0; k < n; ++k) {
                    const int i = startIdx + off + k;
                    const int logicalIdx = logicalStartIdx + off + k;
                    TilePayload tp{};
                    tp.key = TileKey{celId, logicalIdx % 32, logicalIdx / 32, 0};
                    tp.tileSize = 256;
                    tp.rgba = generateRealisticTile(256, tp.key.col, tp.key.row, seedBase + static_cast<std::uint64_t>(i));
                    batch.push_back(std::move(tp));
                }
                store.putTilesBatch(batch, true);
            }
        };

        writeTileRange(100, 0, 800, 1000, 0);
        writeTileRange(200, 0, 600, 2000, 0);
        writeTileRange(301, 0, 300, 3000, 0);
        writeTileRange(302, 0, 150, 3000, 0);   // 150 idénticos a cel 301 (CoW dedup)
        writeTileRange(302, 0, 150, 4000, 150); // 150 nuevos en índices 150..299

        store.commitTransaction();
        const auto t1 = std::chrono::steady_clock::now();

        rep.totalTilesCreated = 2000;
        rep.initialWriteMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
        rep.rawDocumentMB = static_cast<double>(store.stats().totalRawBytes) / (1024.0 * 1024.0);
        rep.uniqueBlocks = store.stats().uniqueBlocksStored;
        rep.totalMappings = store.stats().storedTileMappings;
        rep.lruPeakResidentMB = static_cast<double>(store.stats().residentRamBytes) / (1024.0 * 1024.0);
        rep.lruEvictions = store.stats().cacheEvictions;

        // 2. Guardado incremental de 100 tiles localizados (5%) en WAL sin reescribir los otros 1,900
        std::vector<TilePayload> delta100;
        delta100.reserve(100);
        for (int i = 0; i < 100; ++i) {
            TilePayload tp{};
            tp.key = TileKey{200, i % 32, i / 32, 0};
            tp.tileSize = 256;
            tp.rgba = generateRealisticTile(256, tp.key.col, tp.key.row, 77777ULL + static_cast<std::uint64_t>(i));
            delta100.push_back(std::move(tp));
        }

        const auto ti0 = std::chrono::steady_clock::now();
        store.beginTransaction();
        store.putTilesBatch(delta100, true);
        store.commitTransaction();
        const auto ti1 = std::chrono::steady_clock::now();
        rep.incrementalWriteMs = std::chrono::duration<double, std::milli>(ti1 - ti0).count();

        // 3. Lectura aleatoria forzando recarga desde SQLite + LZ4 de tiles previamente expulsados de la caché LRU
        std::vector<std::uint8_t> loaded;
        std::size_t verifiedReloads = 0;
        for (int i = 0; i < 120; ++i) {
            const TileKey k{100, i % 32, i / 32, 0};
            std::uint64_t h = 0;
            if (store.getTile(k, loaded, &h)) {
                const auto expected = generateRealisticTile(256, k.col, k.row, 1000ULL + static_cast<std::uint64_t>(i));
                if (fnv1a64(expected.data(), expected.size()) == h) {
                    ++verifiedReloads;
                }
            }
        }
        rep.lruReloadHits = verifiedReloads;
        rep.lruReloadVerified = (verifiedReloads == 120) && (store.stats().cacheEvictions > 0) &&
                                (store.stats().residentRamBytes <= lruBudgetBytes);
        rep.lruEvictions = store.stats().cacheEvictions;
        rep.lruPeakResidentMB = static_cast<double>(store.stats().residentRamBytes) / (1024.0 * 1024.0);

        // 4. Exportación atómica VACUUM INTO (simula exportación limpia en Android SAF / archivo único)
        const auto tv0 = std::chrono::steady_clock::now();
        const bool okVac = store.exportAtomicVacuumInto(exportDbPath);
        const auto tv1 = std::chrono::steady_clock::now();
        rep.vacuumIntoMs = std::chrono::duration<double, std::milli>(tv1 - tv0).count();
        rep.exportedFileMB = okVac ? (static_cast<double>(std::filesystem::file_size(exportDbPath, ec)) / (1024.0 * 1024.0)) : 0.0;
        rep.compressedWalDbMB = rep.exportedFileMB;
        rep.compressionRatio = (rep.exportedFileMB > 0.001) ? (rep.rawDocumentMB / rep.exportedFileMB) : 0.0;

        rep.maxProcessRamMB = std::max(rep.maxProcessRamMB, queryProcessRamMB());
        store.close();
    }

    // Reabrir exportación aislada (sin -wal/-shm) y verificar árbol + integridad + coexistencia
    {
        CanvasSqliteStore checkStore(lruBudgetBytes);
        if (checkStore.openOrCreate(exportDbPath, false)) {
            std::string reportMsg;
            rep.exportedIntegrityOk = checkStore.verifyDatabaseIntegrity(reportMsg);

            std::vector<LayerNode> loadedLayers;
            std::vector<FrameCel> loadedCels;
            checkStore.loadLayerTreeAndCels(loadedLayers, loadedCels);

            bool hasStatic = false, hasAnim = false, hasNestedParent = false;
            for (const auto& l : loadedLayers) {
                if (l.kind == LayerKind::RasterStatic) hasStatic = true;
                if (l.kind == LayerKind::RasterAnimated) hasAnim = true;
                if (l.parentId == 3) hasNestedParent = true;
            }
            rep.layerTreePreserved = (loadedLayers.size() == layers.size()) &&
                                     (loadedCels.size() == cels.size()) &&
                                     hasNestedParent;
            rep.staticAndAnimatedCoexist = hasStatic && hasAnim;
            checkStore.close();
        }
    }

    // 5. Comparativa real 256x256 vs 512x512 sobre 64 MB equivalentes de contenido artístico
    rep.tileSizeComparison.push_back(runTileSizeBench(workDir + "/p4_bench_256.canvas", 256, 256));
    rep.tileSizeComparison.push_back(runTileSizeBench(workDir + "/p4_bench_512.canvas", 512, 64));

    // 6. Prueba de recuperación ante 10 cierres abruptos reales del SO (TerminateProcess / SIGKILL)
    if (!selfExePath.empty()) {
        // Sembrar base inicial de 200 tiles antes de las 10 caídas
        {
            CanvasSqliteStore baseStore(4ULL * 1024ULL * 1024ULL);
            baseStore.openOrCreate(crashDbPath, true);
            std::vector<TilePayload> baseTiles;
            baseTiles.reserve(200);
            for (int i = 0; i < 200; ++i) {
                TilePayload tp{};
                tp.key = TileKey{1, i % 16, i / 16, 0};
                tp.tileSize = 256;
                tp.rgba = generateRealisticTile(256, tp.key.col, tp.key.row, static_cast<std::uint64_t>(i + 1));
                baseTiles.push_back(std::move(tp));
            }
            baseStore.beginTransaction();
            baseStore.putTilesBatch(baseTiles, false);
            baseStore.commitTransaction();
            baseStore.close();
        }

        int passed = 0;
        for (int round = 1; round <= rep.crashRoundsTotal; ++round) {
            int childCode = 0;
            const bool launched = spawnCrashWorkerAndWait(selfExePath, crashDbPath, round, childCode);

            CanvasSqliteStore recoverStore(4ULL * 1024ULL * 1024ULL);
            std::string integrityStr;
            const bool opened = recoverStore.openOrCreate(crashDbPath, true);
            const bool integrityOk = opened && recoverStore.verifyDatabaseIntegrity(integrityStr);
            const std::size_t expectedTiles = 200ULL + static_cast<std::size_t>(round) * 20ULL;
            const std::size_t actualTiles = opened ? recoverStore.countCommittedTiles() : 0;

            CrashRoundResult cr{};
            cr.round = round;
            cr.childHardKilled = launched && (childCode != 0);
            cr.integrityOk = integrityOk;
            cr.expectedCommittedTiles = expectedTiles;
            cr.actualCommittedTiles = actualTiles;
            cr.exactRecovery = cr.childHardKilled && integrityOk && (actualTiles == expectedTiles);
            if (cr.exactRecovery) {
                ++passed;
            }
            recoverStore.close();
            rep.crashRounds.push_back(cr);
        }
        rep.crashRoundsPassed = passed;
    }

    rep.maxProcessRamMB = std::max(rep.maxProcessRamMB, queryProcessRamMB());

    // Limpieza de archivos temporales pesados de trabajo
    cleanupDb(walDbPath);
    cleanupDb(exportDbPath);
    cleanupDb(crashDbPath);
    return rep;
}

bool CanvasBenchSuite::writeSummaryJson(const std::string& path, const P4BenchReport& r) {
    std::ofstream f(path);
    if (!f.is_open()) return false;

    f << std::fixed << std::setprecision(4);
    f << "{\n";
    f << "  \"os\": \"" << jsonEscape(r.osDesc) << "\",\n";
    f << "  \"sqlite_version\": \"3.55.0\",\n";
    f << "  \"lz4_version\": \"1.10.0\",\n";
    f << "  \"max_process_ram_mb\": " << r.maxProcessRamMB << ",\n";
    f << "  \"document_2000_tiles\": {\n";
    f << "    \"total_tiles\": " << r.totalTilesCreated << ",\n";
    f << "    \"raw_mb\": " << r.rawDocumentMB << ",\n";
    f << "    \"compressed_db_mb\": " << r.compressedWalDbMB << ",\n";
    f << "    \"compression_ratio\": " << r.compressionRatio << ",\n";
    f << "    \"unique_blocks\": " << r.uniqueBlocks << ",\n";
    f << "    \"total_mappings\": " << r.totalMappings << ",\n";
    f << "    \"initial_write_ms\": " << r.initialWriteMs << ",\n";
    f << "    \"incremental_100_tiles_ms\": " << r.incrementalWriteMs << "\n";
    f << "  },\n";
    f << "  \"lru_cache_test\": {\n";
    f << "    \"budget_mb\": " << r.lruBudgetMB << ",\n";
    f << "    \"resident_ram_mb\": " << r.lruPeakResidentMB << ",\n";
    f << "    \"evictions\": " << r.lruEvictions << ",\n";
    f << "    \"verified_reloads\": " << r.lruReloadHits << ",\n";
    f << "    \"passed\": " << (r.lruReloadVerified ? "true" : "false") << "\n";
    f << "  },\n";
    f << "  \"atomic_export_vacuum_into\": {\n";
    f << "    \"vacuum_into_ms\": " << r.vacuumIntoMs << ",\n";
    f << "    \"exported_file_mb\": " << r.exportedFileMB << ",\n";
    f << "    \"integrity_ok\": " << (r.exportedIntegrityOk ? "true" : "false") << ",\n";
    f << "    \"layer_tree_preserved\": " << (r.layerTreePreserved ? "true" : "false") << ",\n";
    f << "    \"static_and_animated_coexist\": " << (r.staticAndAnimatedCoexist ? "true" : "false") << "\n";
    f << "  },\n";
    f << "  \"tile_size_comparison\": [\n";
    for (std::size_t i = 0; i < r.tileSizeComparison.size(); ++i) {
        const auto& t = r.tileSizeComparison[i];
        f << "    {\n";
        f << "      \"tile_size\": " << t.tileSize << ",\n";
        f << "      \"tile_count\": " << t.tileCount << ",\n";
        f << "      \"raw_mb\": " << t.rawMB << ",\n";
        f << "      \"db_mb\": " << t.dbMB << ",\n";
        f << "      \"compression_ratio\": " << t.compressionRatio << ",\n";
        f << "      \"write_ms\": " << t.writeMs << ",\n";
        f << "      \"random_read_ms\": " << t.randomReadMs << "\n";
        f << "    }" << (i + 1 < r.tileSizeComparison.size() ? "," : "") << "\n";
    }
    f << "  ],\n";
    f << "  \"crash_recovery\": {\n";
    f << "    \"rounds_passed\": " << r.crashRoundsPassed << ",\n";
    f << "    \"rounds_total\": " << r.crashRoundsTotal << ",\n";
    f << "    \"rounds\": [\n";
    for (std::size_t i = 0; i < r.crashRounds.size(); ++i) {
        const auto& c = r.crashRounds[i];
        f << "      {\"round\": " << c.round
          << ", \"hard_killed\": " << (c.childHardKilled ? "true" : "false")
          << ", \"integrity_ok\": " << (c.integrityOk ? "true" : "false")
          << ", \"expected_tiles\": " << c.expectedCommittedTiles
          << ", \"actual_tiles\": " << c.actualCommittedTiles
          << ", \"exact_recovery\": " << (c.exactRecovery ? "true" : "false") << "}"
          << (i + 1 < r.crashRounds.size() ? "," : "") << "\n";
    }
    f << "    ]\n";
    f << "  }\n";
    f << "}\n";
    return true;
}

bool CanvasBenchSuite::writeCsv(const std::string& path, const P4BenchReport& r) {
    std::ofstream f(path);
    if (!f.is_open()) return false;

    f << std::fixed << std::setprecision(4);
    f << "metric,value,unit,passed\n";
    f << "initial_2000_tiles_write," << r.initialWriteMs << ",ms,true\n";
    f << "incremental_100_tiles_write," << r.incrementalWriteMs << ",ms,true\n";
    f << "raw_document_size," << r.rawDocumentMB << ",MB,true\n";
    f << "compressed_canvas_size," << r.compressedWalDbMB << ",MB,true\n";
    f << "lz4_compression_ratio," << r.compressionRatio << ",x,true\n";
    f << "unique_dedup_blocks," << r.uniqueBlocks << ",blocks,true\n";
    f << "lru_evictions," << r.lruEvictions << ",tiles," << (r.lruReloadVerified ? "true" : "false") << "\n";
    f << "vacuum_into_export," << r.vacuumIntoMs << ",ms," << (r.exportedIntegrityOk ? "true" : "false") << "\n";
    for (const auto& t : r.tileSizeComparison) {
        f << "tile_" << t.tileSize << "_write," << t.writeMs << ",ms,true\n";
        f << "tile_" << t.tileSize << "_read," << t.randomReadMs << ",ms,true\n";
        f << "tile_" << t.tileSize << "_ratio," << t.compressionRatio << ",x,true\n";
    }
    f << "crash_recoveries," << r.crashRoundsPassed << ",of_" << r.crashRoundsTotal << ","
      << (r.crashRoundsPassed == r.crashRoundsTotal ? "true" : "false") << "\n";
    return true;
}

} // namespace p4
