#include "platform/Win32StylusFeeder.hpp"
#include "render/BrushPreviewItem.hpp"
#include "render/CanvasViewportItem.hpp"
#include "render/LayerThumbnailProvider.hpp"
#include "render/MixingPadItem.hpp"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <memory>

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("art_studio"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.4.0"));

    qmlRegisterType<studio::CanvasViewportItem>("StudioApp", 1, 0, "CanvasViewportItem");
    qmlRegisterType<studio::MixingPadItem>("StudioApp", 1, 0, "MixingPadItem");
    qmlRegisterType<studio::BrushPreviewItem>("StudioApp", 1, 0, "BrushPreviewItem");

    studio::Win32StylusFeeder stylusFeeder;
    app.installNativeEventFilter(&stylusFeeder);

    QQmlApplicationEngine engine;
    auto canvasPtr = std::make_shared<QPointer<studio::CanvasViewportItem>>();
    engine.addImageProvider(
        QStringLiteral("layerthumb"),
        new studio::LayerThumbnailProvider([canvasPtr](quint64 layerId, int reqW, int reqH) -> QImage {
            if (*canvasPtr) {
                return (*canvasPtr)->renderLayerThumbnail(layerId, reqW, reqH);
            }
            return {};
        }));

    const QUrl url(QStringLiteral("qrc:/modules/ui/Main.qml"));

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &app,
                     [&, canvasPtr](QObject* obj, const QUrl& objUrl) {
                         if (!obj && url == objUrl) {
                             QCoreApplication::exit(-1);
                             return;
                         }
                         auto* window = qobject_cast<QQuickWindow*>(obj);
                         if (!window) return;

                         auto* canvas = window->findChild<studio::CanvasViewportItem*>(QStringLiteral("canvasViewport"));
                         if (!canvas) return;
                         *canvasPtr = canvas;

                         stylusFeeder.attachCanvasItem(canvas, [canvas](const studio::RawInputSample& sample) {
                             canvas->handleWin32Sample(sample);
                         });
                     }, Qt::QueuedConnection);

    engine.load(url);
    return app.exec();
}
