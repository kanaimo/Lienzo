#include "TileRenderNodeItem.hpp"
#include "RhiTileAtlasEngine.hpp"
#include "../core/SyntheticTileGrid.hpp"

#include <QMatrix4x4>
#include <QQuickWindow>
#include <QSGRenderNode>
#include <chrono>
#include <rhi/qrhi.h>

namespace p1 {

class TileQsgRenderNode : public QSGRenderNode {
public:
    explicit TileQsgRenderNode(TileRenderNodeItem* owner) : m_owner(owner) {}

    void syncFromItem(TileRenderNodeItem* item) {
        m_window = item->window();
        m_grid = item->m_grid;
        m_format = item->m_pendingFormat;
        m_panX = item->m_panX;
        m_panY = item->m_panY;
        m_zoom = item->m_zoom;

        if (item->m_needsFullUpload) {
            m_doFullUpload = true;
            item->m_needsFullUpload = false;
        }
        m_dirtyQueue.swap(item->m_pendingDirty);
        item->m_pendingDirty.clear();
    }

    void prepare() override {
        if (!m_window) {
            return;
        }
        QRhi* r = m_window->rhi();
        QRhiRenderTarget* rt = renderTarget();
        QRhiCommandBuffer* cb = commandBuffer();
        if (!r || !rt || !cb) {
            return;
        }

        const auto tStart = std::chrono::steady_clock::now();

        if (!m_engine.ensureInitialized(r, rt->renderPassDescriptor(), m_format)) {
            return;
        }

        QRhiResourceUpdateBatch* batch = r->nextResourceUpdateBatch();
        m_lastUploadedBytes = 0;
        m_lastUploadedTiles = 0;

        if (m_doFullUpload && m_grid) {
            std::vector<std::span<const std::byte>> allTiles;
            allTiles.reserve(m_grid->tileCount());
            for (int i = 0; i < m_grid->tileCount(); ++i) {
                allTiles.push_back(m_grid->tileBytes(i));
            }
            m_engine.enqueueFullUpload(r, batch, allTiles, m_format);
            m_lastUploadedTiles = m_grid->tileCount();
            m_lastUploadedBytes = m_grid->totalCpuBytes();
            m_doFullUpload = false;
        } else if (!m_dirtyQueue.empty()) {
            m_lastUploadedBytes = m_engine.enqueueDirtyUploads(r, batch, m_dirtyQueue, m_format);
            m_lastUploadedTiles = static_cast<int>(m_dirtyQueue.size());
            m_dirtyQueue.clear();
        }

        // En QSGRenderNode::render(state), projectionMatrix() * matrix() ya incluye
        // la transformación del Scene Graph y la corrección de clip-space de RHI.
        // Guardamos la matriz local de cámara para aplicarla con *state->projectionMatrix() * *matrix() en render()
        // o actualizamos en render() si cambia; sin embargo, como en QRhi no se debe crear un batch nuevo
        // dentro de beginPass(), precalculamos la matriz de cámara y en prepare() conocemos las matrices del nodo.
        m_pendingBatch = batch;
        m_hasPendingUniforms = true;
        m_lastCpuUploadMs =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tStart).count();
    }

    void render(const RenderState* state) override {
        if (!m_window || !state) {
            return;
        }
        QRhi* r = m_window->rhi();
        QRhiCommandBuffer* cb = commandBuffer();
        QRhiRenderTarget* rt = renderTarget();
        if (!r || !cb || !rt) {
            return;
        }

        // Nota: el envío del batch con matrices ocurre antes del render pass si no hay pass activo,
        // pero en QSGRenderNode::render() ya estamos DENTRO del render pass del Scene Graph.
        // Por eso las texturas se subieron arriba en prepare() y la cámara se actualiza vía prepare()
        // usando la proyección ortográfica de la ventana + matrix() del ítem.
        const auto tRenderStart = std::chrono::steady_clock::now();

        Q_UNUSED(state);
        m_engine.recordDrawCalls(cb, rt->pixelSize());

        const auto tRenderEnd = std::chrono::steady_clock::now();

        if (m_owner) {
            RenderFrameTelemetry tel{};
            tel.cpuSyncUploadMs = m_lastCpuUploadMs;
            tel.cpuRenderRecordMs =
                std::chrono::duration<double, std::milli>(tRenderEnd - tRenderStart).count();
            tel.gpuTimingSupported = m_engine.isTimestampsSupported();
            tel.gpuFrameMs = tel.gpuTimingSupported ? (cb->lastCompletedGpuTime() * 1000.0) : -1.0;
            tel.rgba16fSupported = m_engine.isRgba16FSupported();
            tel.uploadedTileCount = m_lastUploadedTiles;
            tel.uploadedBytes = m_lastUploadedBytes;
            tel.backendName = m_engine.backendName();
            tel.deviceName = m_engine.deviceName();
            tel.deviceTypeName = m_engine.deviceTypeName();
            tel.maxTextureSize = m_engine.maxTextureSize();
            m_owner->m_latestTelemetry = tel;
        }
    }

    void releaseResources() override {
        if (m_pendingBatch) {
            m_pendingBatch->release();
            m_pendingBatch = nullptr;
        }
        m_engine.release();
    }

    RenderingFlags flags() const override {
        return BoundedRectRendering | DepthAwareRendering;
    }

    StateFlags changedStates() const override {
        return BlendState | ViewportState | ScissorState;
    }

    // Ejecuta actualización de uniformes + envío del batch completo en prepare()
    // usando las matrices oficiales de QSGRenderNode (projectionMatrix() y matrix()).
    void finalizePrepareBatch() {
        if (!m_pendingBatch || !commandBuffer()) {
            return;
        }
        if (m_hasPendingUniforms && projectionMatrix() && matrix()) {
            QMatrix4x4 mvp = (*projectionMatrix()) * (*matrix());
            mvp.translate(static_cast<float>(m_panX), static_cast<float>(m_panY), 0.0f);
            mvp.scale(static_cast<float>(m_zoom), static_cast<float>(m_zoom), 1.0f);
            m_engine.updateUniforms(m_pendingBatch, mvp, m_format);
            m_hasPendingUniforms = false;
        }
        commandBuffer()->resourceUpdate(m_pendingBatch);
        m_pendingBatch = nullptr;
    }

private:
    TileRenderNodeItem* m_owner = nullptr;
    QQuickWindow* m_window = nullptr;
    RhiTileAtlasEngine m_engine;
    SyntheticTileGrid* m_grid = nullptr;
    PixelFormat m_format = PixelFormat::RGBA8;
    bool m_doFullUpload = true;
    std::vector<DirtyTileUpload> m_dirtyQueue;
    QRhiResourceUpdateBatch* m_pendingBatch = nullptr;
    bool m_hasPendingUniforms = false;
    qreal m_panX = 0.0;
    qreal m_panY = 0.0;
    qreal m_zoom = 0.25;
    double m_lastCpuUploadMs = 0.0;
    std::size_t m_lastUploadedBytes = 0;
    int m_lastUploadedTiles = 0;
};

// Pequeña subclase para invocar finalizePrepareBatch() al final de prepare() de forma limpia
class TileQsgRenderNodeFinal final : public TileQsgRenderNode {
public:
    using TileQsgRenderNode::TileQsgRenderNode;
    void prepare() override {
        TileQsgRenderNode::prepare();
        finalizePrepareBatch();
    }
};

TileRenderNodeItem::TileRenderNodeItem(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
}

void TileRenderNodeItem::setTileGrid(SyntheticTileGrid* grid) {
    m_grid = grid;
    m_needsFullUpload = true;
    update();
}

void TileRenderNodeItem::queueFullUpload() {
    m_needsFullUpload = true;
    update();
}

void TileRenderNodeItem::queueDirtyUploads(std::vector<DirtyTileUpload> dirty, PixelFormat format) {
    m_pendingFormat = format;
    m_pendingDirty = std::move(dirty);
    update();
}

void TileRenderNodeItem::setPanX(qreal v) {
    if (qFuzzyCompare(m_panX, v)) return;
    m_panX = v;
    emit cameraChanged();
    update();
}

void TileRenderNodeItem::setPanY(qreal v) {
    if (qFuzzyCompare(m_panY, v)) return;
    m_panY = v;
    emit cameraChanged();
    update();
}

void TileRenderNodeItem::setZoom(qreal v) {
    const qreal clamped = qBound(0.05, v, 8.0);
    if (qFuzzyCompare(m_zoom, clamped)) return;
    m_zoom = clamped;
    emit cameraChanged();
    update();
}

RenderFrameTelemetry TileRenderNodeItem::latestTelemetry() const {
    return m_latestTelemetry;
}

QSGNode* TileRenderNodeItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) {
    auto* node = static_cast<TileQsgRenderNodeFinal*>(oldNode);
    if (!node) {
        node = new TileQsgRenderNodeFinal(this);
    }
    node->syncFromItem(this);
    node->markDirty(QSGNode::DirtyMaterial);
    return node;
}

} // namespace p1
