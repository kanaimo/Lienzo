#include "BenchmarkController.hpp"
#include "render_qt/TileRenderNodeItem.hpp"
#include "render_qt/TileRhiItem.hpp"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickGraphicsConfiguration>
#include <QQuickWindow>
#include <QTimer>

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("p1_render_bench"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption autoSuiteOpt(QStringLiteral("run-suite"),
                                    QStringLiteral("Ejecuta automáticamente todos los escenarios A-E y cierra al terminar."));
    QCommandLineOption outDirOpt(QStringLiteral("out"),
                                 QStringLiteral("Carpeta de salida para CSV/JSON."),
                                 QStringLiteral("dir"),
                                 QCoreApplication::applicationDirPath() + QStringLiteral("/results"));
    QCommandLineOption durationOpt(QStringLiteral("seconds"),
                                   QStringLiteral("Duración por escenario en segundos."),
                                   QStringLiteral("sec"),
                                   QStringLiteral("4"));
    parser.addOption(autoSuiteOpt);
    parser.addOption(outDirOpt);
    parser.addOption(durationOpt);
    parser.process(app);

    qmlRegisterType<p1::TileRhiItem>("P1Bench", 1, 0, "TileRhiItem");
    qmlRegisterType<p1::TileRenderNodeItem>("P1Bench", 1, 0, "TileRenderNodeItem");

    p1::BenchmarkController controller;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("bench"), &controller);

    const QUrl url(QStringLiteral("qrc:/qml/Main.qml"));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &app,
                     [&](QObject* obj, const QUrl& objUrl) {
                         if (!obj && url == objUrl) {
                             QCoreApplication::exit(-1);
                             return;
                         }
                         auto* window = qobject_cast<QQuickWindow*>(obj);
                         if (window) {
                             QQuickGraphicsConfiguration gfxConfig;
                             gfxConfig.setTimestamps(true);
                             window->setGraphicsConfiguration(gfxConfig);

                             auto* rhiItem = window->findChild<p1::TileRhiItem*>(QStringLiteral("rhiItem"));
                             auto* rnItem = window->findChild<p1::TileRenderNodeItem*>(QStringLiteral("renderNodeItem"));
                             controller.attachWindowAndItems(window, rhiItem, rnItem, parser.value(outDirOpt));

                             if (parser.isSet(autoSuiteOpt)) {
                                 const int secs = std::max(2, parser.value(durationOpt).toInt());
                                 QObject::connect(&controller, &p1::BenchmarkController::suiteFinished,
                                                  &app, &QGuiApplication::quit);
                                 QTimer::singleShot(300, &controller, [&controller, secs]() {
                                     controller.runFullSuite(secs, 2);
                                 });
                             }
                         }
                     }, Qt::QueuedConnection);

    engine.load(url);
    return app.exec();
}
