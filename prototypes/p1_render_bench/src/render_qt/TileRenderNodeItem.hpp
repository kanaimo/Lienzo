#pragma once

#include "TileRhiItem.hpp" // Reutiliza RenderFrameTelemetry
#include "../core/TileTypes.hpp"

#include <QQuickItem>
#include <vector>

namespace p1 {

class SyntheticTileGrid;

class TileRenderNodeItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(qreal panX READ panX WRITE setPanX NOTIFY cameraChanged)
    Q_PROPERTY(qreal panY READ panY WRITE setPanY NOTIFY cameraChanged)
    Q_PROPERTY(qreal zoom READ zoom WRITE setZoom NOTIFY cameraChanged)

public:
    explicit TileRenderNodeItem(QQuickItem* parent = nullptr);

    void setTileGrid(SyntheticTileGrid* grid);
    void queueFullUpload();
    void queueDirtyUploads(std::vector<DirtyTileUpload> dirty, PixelFormat format);

    qreal panX() const noexcept { return m_panX; }
    qreal panY() const noexcept { return m_panY; }
    qreal zoom() const noexcept { return m_zoom; }
    void setPanX(qreal v);
    void setPanY(qreal v);
    void setZoom(qreal v);

    RenderFrameTelemetry latestTelemetry() const;

signals:
    void cameraChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override;

private:
    friend class TileQsgRenderNode;
    friend class TileQsgRenderNodeFinal;

    SyntheticTileGrid* m_grid = nullptr;
    PixelFormat m_pendingFormat = PixelFormat::RGBA8;
    bool m_needsFullUpload = true;
    std::vector<DirtyTileUpload> m_pendingDirty;

    qreal m_panX = 0.0;
    qreal m_panY = 0.0;
    qreal m_zoom = 0.25;

    mutable RenderFrameTelemetry m_latestTelemetry{};
};

} // namespace p1
