#pragma once

#include <QImage>
#include <QQuickImageProvider>
#include <functional>

namespace studio {

// Proveedor ligero de miniaturas de capas para pestañas y árbol (Documento 07).
class LayerThumbnailProvider : public QQuickImageProvider {
public:
    using FetchFn = std::function<QImage(quint64 layerId, int reqW, int reqH)>;

    explicit LayerThumbnailProvider(FetchFn fetcher);

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    FetchFn m_fetcher;
};

} // namespace studio
