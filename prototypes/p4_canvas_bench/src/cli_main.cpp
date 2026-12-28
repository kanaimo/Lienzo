#include "core/CanvasBenchSuite.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/utsname.h>
#include <unistd.h>
#endif

namespace {

std::string queryOs() {
#ifdef _WIN32
    return "Windows (CLI)";
#else
    struct utsname u{};
    if (uname(&u) == 0) {
        return std::string(u.sysname) + " " + u.release + " " + u.machine;
    }
    return "POSIX";
#endif
}

std::string resolveSelfExe(const char* argv0) {
#ifdef _WIN32
    wchar_t buf[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (len > 0) {
        const int utf8Len = WideCharToMultiByte(CP_UTF8, 0, buf, static_cast<int>(len), nullptr, 0, nullptr, nullptr);
        std::string out(static_cast<std::size_t>(utf8Len), '\0');
        WideCharToMultiByte(CP_UTF8, 0, buf, static_cast<int>(len), out.data(), utf8Len, nullptr, nullptr);
        return out;
    }
    return argv0 ? argv0 : "";
#else
    std::error_code ec;
    auto p = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (!ec && !p.empty()) {
        return p.string();
    }
    return std::filesystem::absolute(argv0 ? argv0 : "", ec).string();
#endif
}

} // namespace

int main(int argc, char* argv[]) {
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--crash-worker" && i + 2 < argc) {
            const std::string dbPath = argv[i + 1];
            const int round = std::atoi(argv[i + 2]);
            p4::CanvasBenchSuite::runCrashWorkerAndHardKill(dbPath, round);
        }
    }

    std::string outDir = "results";
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--out" && i + 1 < argc) {
            outDir = argv[i + 1];
        }
    }

    std::filesystem::create_directories(outDir);
    const std::string selfExe = resolveSelfExe(argc > 0 ? argv[0] : "");
    const std::string workDir = outDir + "/_p4_tmp";

    std::cout << "Ejecutando suite P4 (.canvas SQLite 3.55.0 WAL + LZ4 1.10.0)...\n";
    const auto rep = p4::CanvasBenchSuite::runFullSuite(workDir, selfExe, queryOs());
    std::filesystem::remove_all(workDir);

    p4::CanvasBenchSuite::writeSummaryJson(outDir + "/p4_summary.json", rep);
    p4::CanvasBenchSuite::writeCsv(outDir + "/p4_suite.csv", rep);

    std::cout << "  - 2,000 tiles (" << rep.rawDocumentMB << " MB raw -> "
              << rep.compressedWalDbMB << " MB .canvas, ratio " << rep.compressionRatio << "x)\n"
              << "  - Guardado inicial: " << rep.initialWriteMs << " ms | Incremental 100 tiles: "
              << rep.incrementalWriteMs << " ms\n"
              << "  - Cache LRU (" << rep.lruBudgetMB << " MB): " << rep.lruEvictions
              << " expulsiones, recargas OK=" << (rep.lruReloadVerified ? "SI" : "NO") << "\n"
              << "  - Exportacion atomica VACUUM INTO: " << rep.vacuumIntoMs
              << " ms | Integridad=" << (rep.exportedIntegrityOk ? "OK" : "FAIL")
              << " | Jerarquia=" << (rep.layerTreePreserved ? "OK" : "FAIL") << "\n"
              << "  - Recuperaciones ante cierre abrupto: " << rep.crashRoundsPassed << "/" << rep.crashRoundsTotal << "\n";

    return (rep.lruReloadVerified && rep.exportedIntegrityOk && rep.layerTreePreserved &&
            rep.staticAndAnimatedCoexist && rep.crashRoundsPassed == rep.crashRoundsTotal)
        ? 0
        : 1;
}
