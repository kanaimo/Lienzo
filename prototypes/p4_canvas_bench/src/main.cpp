#include "core/CanvasBenchSuite.hpp"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QString>
#include <cstdlib>
#include <filesystem>
#include <iostream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

std::string queryOsDescription() {
#ifdef _WIN32
    OSVERSIONINFOEXW osvi{};
    osvi.dwOSVersionInfoSize = sizeof(osvi);
    using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOEXW);
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
        auto fn = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"));
        if (fn && fn(&osvi) == 0) {
            return "Windows " + std::to_string(osvi.dwMajorVersion) + "." +
                   std::to_string(osvi.dwMinorVersion) + " (Build " +
                   std::to_string(osvi.dwBuildNumber) + ")";
        }
    }
    return "Windows";
#else
    return "POSIX";
#endif
}

std::string getSelfExeUtf8() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (len > 0) {
        const int utf8Len = WideCharToMultiByte(CP_UTF8, 0, buf, static_cast<int>(len), nullptr, 0, nullptr, nullptr);
        std::string out(static_cast<std::size_t>(utf8Len), '\0');
        WideCharToMultiByte(CP_UTF8, 0, buf, static_cast<int>(len), out.data(), utf8Len, nullptr, nullptr);
        return out;
    }
#endif
    return QCoreApplication::applicationFilePath().toStdString();
}

} // namespace

class P4ViewModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString summaryText READ summaryText NOTIFY changed)
    Q_PROPERTY(QString detailText READ detailText NOTIFY changed)
    Q_PROPERTY(bool allPassed READ allPassed NOTIFY changed)

public:
    explicit P4ViewModel(QString outDir, QObject* parent = nullptr)
        : QObject(parent), m_outDir(std::move(outDir)) {}

    QString summaryText() const { return m_summaryText; }
    QString detailText() const { return m_detailText; }
    bool allPassed() const noexcept { return m_allPassed; }

    Q_INVOKABLE void runSuite() {
        QDir().mkpath(m_outDir);
        const std::string workDir = (m_outDir + QStringLiteral("/_p4_tmp")).toStdString();
        const auto r = p4::CanvasBenchSuite::runFullSuite(workDir, getSelfExeUtf8(), queryOsDescription());
        std::error_code ec;
        std::filesystem::remove_all(workDir, ec);

        p4::CanvasBenchSuite::writeSummaryJson((m_outDir + QStringLiteral("/p4_summary.json")).toStdString(), r);
        p4::CanvasBenchSuite::writeCsv((m_outDir + QStringLiteral("/p4_suite.csv")).toStdString(), r);

        m_allPassed = r.lruReloadVerified && r.exportedIntegrityOk && r.layerTreePreserved &&
                      r.staticAndAnimatedCoexist && (r.crashRoundsPassed == r.crashRoundsTotal);

        m_summaryText = m_allPassed
            ? QStringLiteral("VALIDACIÓN P4 SUPERADA (%1/%2 recuperaciones ante caída)")
                  .arg(r.crashRoundsPassed).arg(r.crashRoundsTotal)
            : QStringLiteral("ATENCIÓN: Revisar métricas de P4");

        QString compLines;
        for (const auto& t : r.tileSizeComparison) {
            compLines += QStringLiteral("\n  - Tiles %1x%1 (%2 tiles, %3 MB): Compresión %4x | Escritura %5 ms | Lectura %6 ms")
                .arg(t.tileSize)
                .arg(t.tileCount)
                .arg(t.rawMB, 0, 'f', 1)
                .arg(t.compressionRatio, 0, 'f', 2)
                .arg(t.writeMs, 0, 'f', 1)
                .arg(t.randomReadMs, 0, 'f', 1);
        }

        m_detailText = QStringLiteral(
            "SQLite 3.55.0 (WAL) + LZ4 1.10.0 | RAM máx proceso: %1 MB\n\n"
            "1. Documento 2,000 tiles (500 MB sin comprimir):\n"
            "   - Tamaño comprimido (.canvas): %2 MB (%3x)\n"
            "   - Bloques únicos deduplicados (CoW): %4 / %5 referencias\n"
            "   - Guardado inicial: %6 ms | Guardado incremental 100 tiles (5%): %7 ms\n\n"
            "2. Caché LRU (%8 MB límite sobre 500 MB):\n"
            "   - Expulsiones reales: %9 | Recargas verificadas: %10/120 (%11)\n\n"
            "3. Exportación atómica (VACUUM INTO):\n"
            "   - Tiempo: %12 ms | Integridad: %13 | Árbol + Estática/Animada: %14\n\n"
            "4. Comparativa de tamaño de tile:%15\n\n"
            "5. Recuperación tras cierres abruptos del SO (TerminateProcess): %16 / %17 OK\n\n"
            "Resultados exportados en:\n  %18/p4_summary.json y p4_suite.csv")
            .arg(r.maxProcessRamMB, 0, 'f', 1)
            .arg(r.compressedWalDbMB, 0, 'f', 2)
            .arg(r.compressionRatio, 0, 'f', 2)
            .arg(r.uniqueBlocks)
            .arg(r.totalMappings)
            .arg(r.initialWriteMs, 0, 'f', 1)
            .arg(r.incrementalWriteMs, 0, 'f', 2)
            .arg(r.lruBudgetMB, 0, 'f', 0)
            .arg(r.lruEvictions)
            .arg(r.lruReloadHits)
            .arg(r.lruReloadVerified ? QStringLiteral("OK") : QStringLiteral("FALLO"))
            .arg(r.vacuumIntoMs, 0, 'f', 1)
            .arg(r.exportedIntegrityOk ? QStringLiteral("OK") : QStringLiteral("FALLO"))
            .arg((r.layerTreePreserved && r.staticAndAnimatedCoexist) ? QStringLiteral("OK") : QStringLiteral("FALLO"))
            .arg(compLines)
            .arg(r.crashRoundsPassed)
            .arg(r.crashRoundsTotal)
            .arg(m_outDir);

        emit changed();
    }

signals:
    void changed();

private:
    QString m_outDir;
    QString m_summaryText = QStringLiteral("Ejecutando pruebas...");
    QString m_detailText;
    bool m_allPassed = false;
};

#include "main.moc"

int main(int argc, char* argv[]) {
    // Manejo inmediato de subproceso de caída abrupta sin inicializar Qt GUI
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--crash-worker" && i + 2 < argc) {
            p4::CanvasBenchSuite::runCrashWorkerAndHardKill(argv[i + 1], std::atoi(argv[i + 2]));
        }
    }

    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("p4_canvas_bench"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption suiteOpt(QStringLiteral("run-suite"), QStringLiteral("Ejecuta la suite y cierra al terminar."));
    QCommandLineOption outOpt(QStringLiteral("out"), QStringLiteral("Carpeta de salida."), QStringLiteral("dir"),
                              QCoreApplication::applicationDirPath() + QStringLiteral("/results"));
    parser.addOption(suiteOpt);
    parser.addOption(outOpt);
    parser.process(app);

    P4ViewModel vm(parser.value(outOpt));
    vm.runSuite();

    if (parser.isSet(suiteOpt)) {
        std::cout << vm.summaryText().toStdString() << "\n" << vm.detailText().toStdString() << "\n";
        return vm.allPassed() ? 0 : 1;
    }

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("p4vm"), &vm);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        return -1;
    }
    return app.exec();
}
