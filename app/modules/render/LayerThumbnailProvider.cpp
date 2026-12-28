#include "LayerThumbnailProvider.hpp"

#include <QColor>
#include <QStringList>

namespace studio {

LayerThumbnailProvider::LayerThumbnailProvider(FetchFn fetcher)
    : QQuickImageProvider(QQuickImageProvider::Image)
    , m_fetcher(std::move(fetcher)) {}

QImage LayerThumbnailProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    const int w = requestedSize.width() > 0 ? requestedSize.width() : 48;
    const int h = requestedSize.height() > 0 ? requestedSize.height() : 30;

    // Formato esperado: "<layerId>_<rev>"
    const QStringList parts = id.split('_');
    bool ok = false;
    const quint64 layerId = parts.isEmpty() ? 0 : parts.first().toULongLong(&ok);

    QImage img;
    if (ok && m_fetcher) {
        img = m_fetcher(layerId, w, h);
    }
    if (img.isNull()) {
        img = QImage(w, h, QImage::Format_RGBA8888);
        img.fill(QColor(34, 38, 48, 255));
    }
    if (size) {
        *size = img.size();
    }
    return img;
}

} // namespace studio
