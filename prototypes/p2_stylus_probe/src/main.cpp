#include "QtStylusProbeItem.hpp"
#include "core/InputSessionLogger.hpp"
#include "platform/Win32RawProbe.hpp"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>

int main(int argc, char* argv[]) {
    // Permite pasar --wintab (además de detectar -platform windows:nowmpointer)
    bool requestedWintab = false;
    for (int i = 1; i < argc; ++i) {
        if (QString::fromLocal8Bit(argv[i]) == QStringLiteral("--wintab") ||
            QString::fromLocal8Bit(argv[i]).contains(QStringLiteral("nowmpointer"))) {
            requestedWintab = true;
        }
    }

    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("p2_stylus_probe"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption wintabOpt(QStringLiteral("wintab"),
                                 QStringLiteral("Activa la sonda paralela Wintab32.dll (junto con -platform windows:nowmpointer para ruta Qt Wintab)."));
    QCommandLineOption outDirOpt(QStringLiteral("out"),
                                 QStringLiteral("Carpeta de salida para CSV/JSON."),
                                 QStringLiteral("dir"),
                                 QCoreApplication::applicationDirPath() + QStringLiteral("/results"));
    parser.addOption(wintabOpt);
    parser.addOption(outDirOpt);
    parser.process(app);

    p2::InputSessionLogger logger;
    p2::Win32RawProbe rawProbe(&logger);
    app.installNativeEventFilter(&rawProbe);

    qmlRegisterType<p2::QtStylusProbeItem>("P2Probe", 1, 0, "QtStylusProbeItem");

    const p2::InputRoute qtRoute = requestedWintab ? p2::InputRoute::Qt_Wintab : p2::InputRoute::Qt_WM_POINTER;
    const QString activeBackendLabel = requestedWintab ? QStringLiteral("wintab") : QStringLiteral("wm_pointer");

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("outDirPath"), parser.value(outDirOpt));
    engine.rootContext()->setContextProperty(QStringLiteral("activeBackendLabel"), activeBackendLabel);
    engine.rootContext()->setContextProperty(QStringLiteral("rawProbeSummary"), QStringLiteral("Inicializando..."));

    const QUrl url(QStringLiteral("qrc:/qml/Main.qml"));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &app,
                     [&](QObject* obj, const QUrl& objUrl) {
                         if (!obj && url == objUrl) {
                             QCoreApplication::exit(-1);
                             return;
                         }
                         auto* window = qobject_cast<QQuickWindow*>(obj);
                         if (window) {
                             rawProbe.initForWindow(window->winId(), requestedWintab);
                             engine.rootContext()->setContextProperty(QStringLiteral("rawProbeSummary"), rawProbe.rawProbeSummary());

                             if (auto* probe = window->findChild<p2::QtStylusProbeItem*>(QStringLiteral("stylusProbe"))) {
                                 probe->setLogger(&logger, qtRoute);
                                 QObject::connect(probe, &p2::QtStylusProbeItem::testTagChanged,
                                                  &rawProbe, [&rawProbe](const QString& tag) {
                                                      rawProbe.setTestTag(tag.toStdString());
                                                  });
                             }
                         }
                     }, Qt::QueuedConnection);

    engine.load(url);
    return app.exec();
}
