#include "TileRhiItem.hpp"
#include "RhiTileAtlasEngine.hpp"
#include "../core/SyntheticTileGrid.hpp"

#include <QColor>
#include <QMatrix4x4>
#include <QQuickRhiItemRenderer>
#include <QQuickWindow>
#include <chrono>
#include <rhi/qrhi.h>

namespace p1 {

class TileRhiRenderer : public QQuickRhiItemRenderer {
public:
    void synchronize(QQuickRhiItem* item) override {
        auto* rhiItem = static_cast<TileRhiItem*>(item);
        m_grid = rhiItem->m_grid;
        m_format = rhiItem->m_pendingFormat;
        m_panX = rhiItem->m_panX;
        m_panY = rhiItem->m_panY;
        m_zoom = rhiItem->m_zoom;
        m_itemSize = QSizeF(rhiItem->width(), rhiItem->height());

        if (rhiItem->m_needsFullUpload) {
            m_doFullUpload = true;
            rhiItem->m_needsFullUpload = false;
        }
        m_dirtyQueue.swap(rhiItem->m_pendingDirty);
        rhiItem->m_pendingDirty.clear();

        m_parentItem = rhiItem;
    }

    void initialize(QRhiCommandBuffer* cb) override {
        Q_UNUSED(cb);
        // La inicialización real ocurre en render() con el renderPassDescriptor activo
    }

    void render(QRhiCommandBuffer* cb) override {
        QRhi* r = rhi();
        QRhiRenderTarget* rt = renderTarget();
        if (!r || !rt) {
            return;
        }

        const auto tUploadStart = std::chrono::steady_clock::now();

        if (!m_engine.ensureInitialized(r, rt->renderPassDescriptor(), m_format)) {
            return;
        }

        QRhiResourceUpdateBatch* batch = r->nextResourceUpdateBatch();
        std::size_t uploadedBytes = 0;
        int uploadedTiles = 0;

        if (m_doFullUpload && m_grid) {
            std::vector<std::span<const std::byte>> allTiles;
            allTiles.reserve(m_grid->tileCount());
            for (int i = 0; i < m_grid->tileCount(); ++i) {
                allTiles.push_back(m_grid->tileBytes(i));
            }
            m_engine.enqueueFullUpload(r, batch, allTiles, m_format);
            uploadedTiles = m_grid->tileCount();
            uploadedBytes = m_grid->totalCpuBytes();
            m_doFullUpload = false;
        } else if (!m_dirtyQueue.empty()) {
            uploadedBytes = m_engine.enqueueDirtyUploads(r, batch, m_dirtyQueue, m_format);
            uploadedTiles = static_cast<int>(m_dirtyQueue.size());
            m_dirtyQueue.clear();
        }

        // Proyección ortográfica 2D en espacio del ítem (Y hacia abajo)
        const float w = static_cast<float>(std::max(1.0, m_itemSize.width()));
        const float h = static_cast<float>(std::max(1.0, m_itemSize.height()));
        QMatrix4x4 mvp = r->clipSpaceCorrMatrix();
        mvp.ortho(0.0f, w, h, 0.0f, -1.0f, 1.0f);
        mvp.translate(static_cast<float>(m_panX), static_cast<float>(m_panY), 0.0f);
        mvp.scale(static_cast<float>(m_zoom), static_cast<float>(m_zoom), 1.0f);

        m_engine.updateUniforms(batch, mvp, m_format);

        const auto tUploadEnd = std::chrono::steady_clock::now();
        const auto tRenderStart = tUploadEnd;

        cb->beginPass(rt, QColor::fromRgbF(0.11f, 0.12f, 0.14f, 1.0f), {1.0f, 0}, batch);
        m_engine.recordDrawCalls(cb, rt->pixelSize());
        cb->endPass();

        const auto tRenderEnd = std::chrono::steady_clock::now();

        if (m_parentItem) {
            RenderFrameTelemetry tel{};
            tel.cpuSyncUploadMs =
                std::chrono::duration<double, std::milli>(tUploadEnd - tUploadStart).count();
            tel.cpuRenderRecordMs =
                std::chrono::duration<double, std::milli>(tRenderEnd - tRenderStart).count();
            tel.gpuTimingSupported = m_engine.isTimestampsSupported();
            tel.gpuFrameMs = tel.gpuTimingSupported ? (cb->lastCompletedGpuTime() * 1000.0) : -1.0;
            tel.rgba16fSupported = m_engine.isRgba16FSupported();
            tel.uploadedTileCount = uploadedTiles;
            tel.uploadedBytes = uploadedBytes;
            tel.backendName = m_engine.backendName();
            tel.deviceName = m_engine.deviceName();
            tel.deviceTypeName = m_engine.deviceTypeName();
            tel.maxTextureSize = m_engine.maxTextureSize();
            m_parentItem->m_latestTelemetry = tel;
        }
    }

private:
    RhiTileAtlasEngine m_engine;
    SyntheticTileGrid* m_grid = nullptr;
    TileRhiItem* m_parentItem = nullptr;
    PixelFormat m_format = PixelFormat::RGBA8;
    bool m_doFullUpload = true;
    std::vector<DirtyTileUpload> m_dirtyQueue;
    qreal m_panX = 0.0;
    qreal m_panY = 0.0;
    qreal m_zoom = 0.25;
    QSizeF m_itemSize{800.0, 600.0};
};

TileRhiItem::TileRhiItem(QQuickItem* parent) : QQuickRhiItem(parent) {
    setMirrorVertically(false);
}

void TileRhiItem::setTileGrid(SyntheticTileGrid* grid) {
    m_grid = grid;
    m_needsFullUpload = true;
    update();
}

void TileRhiItem::queueFullUpload() {
    m_needsFullUpload = true;
    update();
}

void TileRhiItem::queueDirtyUploads(std::vector<DirtyTileUpload> dirty, PixelFormat format) {
    m_pendingFormat = format;
    m_pendingDirty = std::move(dirty);
    update();
}

void TileRhiItem::setPanX(qreal v) {
    if (qFuzzyCompare(m_panX, v)) return;
    m_panX = v;
    emit cameraChanged();
    update();
}

void TileRhiItem::setPanY(qreal v) {
    if (qFuzzyCompare(m_panY, v)) return;
    m_panY = v;
    emit cameraChanged();
    update();
}

void TileRhiItem::setZoom(qreal v) {
    const qreal clamped = qBound(0.05, v, 8.0);
    if (qFuzzyCompare(m_zoom, clamped)) return;
    m_zoom = clamped;
    emit cameraChanged();
    update();
}

RenderFrameTelemetry TileRhiItem::latestTelemetry() const {
    return m_latestTelemetry;
}

QQuickRhiItemRenderer* TileRhiItem::createRenderer() {
    return new TileRhiRenderer();
}

} // namespace p1
