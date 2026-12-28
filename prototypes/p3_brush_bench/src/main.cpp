#include "platform/Win32StylusFeeder.hpp"
#include "render_qt/BrushCanvasItem.hpp"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("p3_brush_bench"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption suiteOnlyOpt(QStringLiteral("run-suite-only"),
                                    QStringLiteral("Ejecuta la suite determinista, exporta resultados P3 y cierra."));
    QCommandLineOption outDirOpt(QStringLiteral("out"),
                                 QStringLiteral("Carpeta de salida para CSV/JSON."),
                                 QStringLiteral("dir"),
                                 QCoreApplication::applicationDirPath() + QStringLiteral("/results"));
    parser.addOption(suiteOnlyOpt);
    parser.addOption(outDirOpt);
    parser.process(app);

    qmlRegisterType<p3::BrushCanvasItem>("P3Bench", 1, 0, "BrushCanvasItem");

    p3::Win32StylusFeeder stylusFeeder;
    app.installNativeEventFilter(&stylusFeeder);

    QQmlApplicationEngine engine;
    p3::BrushCanvasItem* attachedCanvas = nullptr;

    const QUrl url(QStringLiteral("qrc:/qml/Main.qml"));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &app,
                     [&](QObject* obj, const QUrl& objUrl) {
                         if (!obj && url == objUrl) {
                             QCoreApplication::exit(-1);
                             return;
                         }
                         auto* window = qobject_cast<QQuickWindow*>(obj);
                         if (!window) {
                             return;
                         }

                         auto* canvas = window->findChild<p3::BrushCanvasItem*>(QStringLiteral("brushCanvas"));
                         if (!canvas) {
                             return;
                         }
                         attachedCanvas = canvas;
                         canvas->setOutputDir(parser.value(outDirOpt));

                         stylusFeeder.attachCanvasItem(canvas, [canvas](const p3::RawInputSample& sample) {
                             canvas->handleWin32Sample(sample);
                         });

                         // Ejecutar la suite determinista justo tras inicializar QRhi/GPU
                         QTimer::singleShot(350, canvas, [canvas, suiteOnly = parser.isSet(suiteOnlyOpt)]() {
                             canvas->runStartupSuite();
                             if (suiteOnly) {
                                 QGuiApplication::quit();
                             }
                         });
                     }, Qt::QueuedConnection);

    QObject::connect(&app, &QCoreApplication::aboutToQuit, [&]() {
        if (attachedCanvas) {
            attachedCanvas->exportResults();
        }
    });

    engine.load(url);
    return app.exec();
}
