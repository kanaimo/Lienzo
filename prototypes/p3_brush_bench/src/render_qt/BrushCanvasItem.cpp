#include "BrushCanvasItem.hpp"
#include "../platform/SystemMemoryProbe.hpp"

#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMatrix4x4>
#include <QMouseEvent>
#include <QPoint>
#include <QQuickWindow>
#include <QSGRenderNode>
#include <QTabletEvent>
#include <QWheelEvent>

#if __has_include(<rhi/qshader.h>)
#include <rhi/qshader.h>
#elif __has_include(<QtShaderTools/qshader.h>)
#include <QtShaderTools/qshader.h>
#else
#include <QShader>
#endif

#include <rhi/qrhi.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>

namespace p3 {

namespace {

constexpr double kPi = 3.14159265358979323846;

std::int64_t nowUs() noexcept {
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

QShader loadQsbShader(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QShader::fromSerialized(f.readAll());
}

struct CanvasVertex {
    float x;
    float y;
    float u;
    float v;
};

struct CanvasUniforms {
    float mvp[16];
    float params[4];
};

struct QueuedSubUpload {
    int col = 0;
    int row = 0;
    DirtyRect region{};
    QByteArray pixels; // w * h * 4 bytes contiguos (zero-race en render thread)
};

} // namespace

class BrushCanvasRenderNode : public QSGRenderNode {
public:
    explicit BrushCanvasRenderNode(BrushCanvasItem* owner) : m_owner(owner) {}

    ~BrushCanvasRenderNode() override {
        releaseResources();
    }

    void syncFromItem(BrushCanvasItem* item) {
        m_window = item->window();
        m_itemWidth = item->width();
        m_itemHeight = item->height();
        m_panX = item->m_panX;
        m_panY = item->m_panY;
        m_zoom = item->m_zoom;
        m_rotationDeg = item->m_rotationDeg;

        if (item->m_needsFullUpload) {
            m_doFullUpload = true;
            m_fullTilesSnapshot.clear();
            m_fullTilesSnapshot.reserve(kCanvasCols * kCanvasRows);
            for (int r = 0; r < kCanvasRows; ++r) {
                for (int c = 0; c < kCanvasCols; ++c) {
                    const std::uint8_t* ptr = item->m_surface.tilePixels(c, r);
                    QByteArray tileCopy(reinterpret_cast<const char*>(ptr), kTileSize * kTileSize * 4);
                    m_fullTilesSnapshot.push_back(std::move(tileCopy));
                }
            }
            m_subQueue.clear();
            item->m_pendingDirty.clear();
            item->m_needsFullUpload = false;
        } else if (!item->m_pendingDirty.empty()) {
            for (const auto& d : item->m_pendingDirty) {
                if (!d.fullTileRgba || !d.region.valid()) {
                    continue;
                }
                QueuedSubUpload sub{};
                sub.col = d.col;
                sub.row = d.row;
                sub.region = d.region;
                const int rowBytes = d.region.w * 4;
                sub.pixels.resize(rowBytes * d.region.h);
                for (int y = 0; y < d.region.h; ++y) {
                    const std::size_t srcOffset =
                        (static_cast<std::size_t>(d.region.y + y) * kTileSize + static_cast<std::size_t>(d.region.x)) * 4;
                    std::memcpy(sub.pixels.data() + static_cast<std::size_t>(y) * rowBytes,
                                d.fullTileRgba + srcOffset,
                                static_cast<std::size_t>(rowBytes));
                }
                m_subQueue.push_back(std::move(sub));
            }
            item->m_pendingDirty.clear();
        }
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

        if (!ensurePipeline(r, rt->renderPassDescriptor())) {
            return;
        }

        QRhiResourceUpdateBatch* batch = r->nextResourceUpdateBatch();
        if (!m_vbufUploaded) {
            const float cw = static_cast<float>(kCanvasWidth);
            const float ch = static_cast<float>(kCanvasHeight);
            const CanvasVertex verts[6] = {
                {0.0f, 0.0f, 0.0f, 0.0f}, {cw, 0.0f, 1.0f, 0.0f}, {cw, ch, 1.0f, 1.0f},
                {0.0f, 0.0f, 0.0f, 0.0f}, {cw, ch, 1.0f, 1.0f}, {0.0f, ch, 0.0f, 1.0f}
            };
            batch->updateDynamicBuffer(m_vbuf.get(), 0, sizeof(verts), verts);
            m_vbufUploaded = true;
        }

        int uploadedTiles = 0;
        std::size_t uploadedBytes = 0;

        if (m_doFullUpload && !m_fullTilesSnapshot.empty()) {
            QVector<QRhiTextureUploadEntry> entries;
            entries.reserve(static_cast<qsizetype>(m_fullTilesSnapshot.size()));
            for (int rIdx = 0; rIdx < kCanvasRows; ++rIdx) {
                for (int cIdx = 0; cIdx < kCanvasCols; ++cIdx) {
                    const int idx = rIdx * kCanvasCols + cIdx;
                    QRhiTextureSubresourceUploadDescription subres;
                    subres.setData(m_fullTilesSnapshot[static_cast<std::size_t>(idx)]);
                    subres.setDataStride(static_cast<quint32>(kTileSize * 4));
                    subres.setSourceSize(QSize(kTileSize, kTileSize));
                    subres.setDestinationTopLeft(QPoint(cIdx * kTileSize, rIdx * kTileSize));
                    entries.push_back(QRhiTextureUploadEntry(0, 0, subres));
                    uploadedBytes += static_cast<std::size_t>(kTileSize * kTileSize * 4);
                    ++uploadedTiles;
                }
            }
            QRhiTextureUploadDescription desc;
            desc.setEntries(entries.cbegin(), entries.cend());
            batch->uploadTexture(m_canvasTex.get(), desc);
            m_fullTilesSnapshot.clear();
            m_doFullUpload = false;
        } else if (!m_subQueue.empty()) {
            QVector<QRhiTextureUploadEntry> entries;
            entries.reserve(static_cast<qsizetype>(m_subQueue.size()));
            for (const auto& sub : m_subQueue) {
                QRhiTextureSubresourceUploadDescription subres;
                subres.setData(sub.pixels);
                subres.setDataStride(static_cast<quint32>(sub.region.w * 4));
                subres.setSourceSize(QSize(sub.region.w, sub.region.h));
                subres.setDestinationTopLeft(QPoint(sub.col * kTileSize + sub.region.x,
                                                    sub.row * kTileSize + sub.region.y));
                entries.push_back(QRhiTextureUploadEntry(0, 0, subres));
                uploadedBytes += static_cast<std::size_t>(sub.region.w * sub.region.h * 4);
                ++uploadedTiles;
            }
            QRhiTextureUploadDescription desc;
            desc.setEntries(entries.cbegin(), entries.cend());
            batch->uploadTexture(m_canvasTex.get(), desc);
            m_subQueue.clear();
        }

        if (projectionMatrix() && matrix()) {
            QMatrix4x4 cam;
            cam.translate(static_cast<float>(m_itemWidth * 0.5 + m_panX),
                          static_cast<float>(m_itemHeight * 0.5 + m_panY),
                          0.0f);
            cam.rotate(static_cast<float>(m_rotationDeg), 0.0f, 0.0f, 1.0f);
            cam.scale(static_cast<float>(m_zoom), static_cast<float>(m_zoom), 1.0f);
            cam.translate(-static_cast<float>(kCanvasWidth * 0.5),
                          -static_cast<float>(kCanvasHeight * 0.5),
                          0.0f);

            const QMatrix4x4 mvp = (*projectionMatrix()) * (*matrix()) * cam;
            CanvasUniforms ubo{};
            std::memcpy(ubo.mvp, mvp.constData(), sizeof(ubo.mvp));
            batch->updateDynamicBuffer(m_ubuf.get(), 0, sizeof(ubo), &ubo);
        }

        cb->resourceUpdate(batch);

        if (m_owner) {
            m_owner->m_rhiBackend = r->backendName();
            m_owner->m_gpuName = r->driverInfo().deviceName.constData();
            if (uploadedTiles > 0) {
                m_owner->m_lastUploadedTiles = uploadedTiles;
                m_owner->m_lastUploadedBytes = uploadedBytes;
            }
        }
    }

    void render(const RenderState* state) override {
        Q_UNUSED(state);
        QRhiCommandBuffer* cb = commandBuffer();
        QRhiRenderTarget* rt = renderTarget();
        if (!cb || !rt || !m_pipeline || !m_vbuf || !m_srb) {
            return;
        }
        cb->setGraphicsPipeline(m_pipeline.get());
        cb->setViewport(QRhiViewport(0.0f, 0.0f,
                                     static_cast<float>(rt->pixelSize().width()),
                                     static_cast<float>(rt->pixelSize().height())));
        const QRhiCommandBuffer::VertexInput vbufBinding(m_vbuf.get(), 0);
        cb->setVertexInput(0, 1, &vbufBinding);
        cb->setShaderResources(m_srb.get());
        cb->draw(6);
    }

    void releaseResources() override {
        m_pipeline.reset();
        m_srb.reset();
        m_canvasTex.reset();
        m_sampler.reset();
        m_ubuf.reset();
        m_vbuf.reset();
        m_rhi = nullptr;
        m_lastRpDesc = nullptr;
        m_vbufUploaded = false;
    }

    QRectF rect() const override {
        return QRectF(0.0, 0.0, m_itemWidth, m_itemHeight);
    }

    RenderingFlags flags() const override {
        return BoundedRectRendering | DepthAwareRendering;
    }

    StateFlags changedStates() const override {
        return BlendState | ViewportState;
    }

private:
    bool ensurePipeline(QRhi* r, QRhiRenderPassDescriptor* rpDesc) {
        if (!r || !rpDesc) {
            return false;
        }
        if (m_rhi != r) {
            releaseResources();
            m_rhi = r;
        }
        if (!m_vbuf) {
            m_vbuf.reset(r->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::VertexBuffer, 6 * sizeof(CanvasVertex)));
            if (!m_vbuf || !m_vbuf->create()) {
                return false;
            }
            m_vbufUploaded = false;
        }
        if (!m_ubuf) {
            m_ubuf.reset(r->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(CanvasUniforms)));
            if (!m_ubuf || !m_ubuf->create()) {
                return false;
            }
        }
        if (!m_sampler) {
            m_sampler.reset(r->newSampler(QRhiSampler::Linear, QRhiSampler::Linear,
                                          QRhiSampler::None, QRhiSampler::ClampToEdge,
                                          QRhiSampler::ClampToEdge));
            if (!m_sampler || !m_sampler->create()) {
                return false;
            }
        }
        if (!m_canvasTex) {
            m_canvasTex.reset(r->newTexture(QRhiTexture::RGBA8, QSize(kCanvasWidth, kCanvasHeight), 1));
            if (!m_canvasTex || !m_canvasTex->create()) {
                return false;
            }
            m_doFullUpload = true;
        }
        if (!m_srb) {
            m_srb.reset(r->newShaderResourceBindings());
            m_srb->setBindings({
                QRhiShaderResourceBinding::uniformBuffer(
                    0, QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage,
                    m_ubuf.get()),
                QRhiShaderResourceBinding::sampledTexture(
                    1, QRhiShaderResourceBinding::FragmentStage,
                    m_canvasTex.get(), m_sampler.get())
            });
            if (!m_srb->create()) {
                return false;
            }
        }
        if (!m_pipeline || m_lastRpDesc != rpDesc) {
            const QShader vs = loadQsbShader(QStringLiteral(":/shaders/canvas.vert.qsb"));
            const QShader fs = loadQsbShader(QStringLiteral(":/shaders/canvas.frag.qsb"));
            if (!vs.isValid() || !fs.isValid()) {
                return false;
            }
            m_pipeline.reset(r->newGraphicsPipeline());
            m_pipeline->setShaderStages({
                {QRhiShaderStage::Vertex, vs},
                {QRhiShaderStage::Fragment, fs}
            });
            QRhiVertexInputLayout inputLayout;
            inputLayout.setBindings({{sizeof(CanvasVertex)}});
            inputLayout.setAttributes({
                {0, 0, QRhiVertexInputAttribute::Float2, 0},
                {0, 1, QRhiVertexInputAttribute::Float2, 2 * sizeof(float)}
            });
            m_pipeline->setVertexInputLayout(inputLayout);
            m_pipeline->setShaderResourceBindings(m_srb.get());
            m_pipeline->setRenderPassDescriptor(rpDesc);

            QRhiGraphicsPipeline::TargetBlend blend{};
            blend.enable = true;
            m_pipeline->setTargetBlends({blend});

            if (!m_pipeline->create()) {
                return false;
            }
            m_lastRpDesc = rpDesc;
        }
        return true;
    }

    BrushCanvasItem* m_owner = nullptr;
    QQuickWindow* m_window = nullptr;
    QRhi* m_rhi = nullptr;
    QRhiRenderPassDescriptor* m_lastRpDesc = nullptr;

    std::unique_ptr<QRhiBuffer> m_vbuf;
    std::unique_ptr<QRhiBuffer> m_ubuf;
    std::unique_ptr<QRhiSampler> m_sampler;
    std::unique_ptr<QRhiTexture> m_canvasTex;
    std::unique_ptr<QRhiShaderResourceBindings> m_srb;
    std::unique_ptr<QRhiGraphicsPipeline> m_pipeline;

    bool m_vbufUploaded = false;
    bool m_doFullUpload = true;
    std::vector<QByteArray> m_fullTilesSnapshot;
    std::vector<QueuedSubUpload> m_subQueue;

    double m_itemWidth = 1280.0;
    double m_itemHeight = 720.0;
    double m_panX = 0.0;
    double m_panY = 0.0;
    double m_zoom = 0.55;
    double m_rotationDeg = 0.0;
};

class BrushCanvasRenderNodeFinal final : public BrushCanvasRenderNode {
public:
    using BrushCanvasRenderNode::BrushCanvasRenderNode;
};

BrushCanvasItem::BrushCanvasItem(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton | Qt::MiddleButton);

    m_presets = NativeRasterBrushBackend::defaultPresets();
    applyCurrentPreset();
    m_surface.seedTestColorSwatches();
    m_needsFullUpload = true;

    refreshCompatibilityText();
    sampleMemoryPeak();
}

void BrushCanvasItem::setOutputDir(const QString& dir) {
    m_outputDir = dir;
}

void BrushCanvasItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (!m_initialFitDone && newGeometry.width() > 64.0 && newGeometry.height() > 64.0) {
        m_initialFitDone = true;
        const qreal zx = (newGeometry.width() * 0.90) / static_cast<qreal>(kCanvasWidth);
        const qreal zy = (newGeometry.height() * 0.90) / static_cast<qreal>(kCanvasHeight);
        m_zoom = std::clamp(std::min(zx, zy), 0.15, 2.0);
        m_panX = 0.0;
        m_panY = 0.0;
        m_rotationDeg = 0.0;
        emit viewChanged();
    }
    update();
}

void BrushCanvasItem::setPanX(qreal v) {
    if (qFuzzyCompare(m_panX, v)) return;
    m_panX = v;
    emit viewChanged();
    update();
}

void BrushCanvasItem::setPanY(qreal v) {
    if (qFuzzyCompare(m_panY, v)) return;
    m_panY = v;
    emit viewChanged();
    update();
}

void BrushCanvasItem::setZoom(qreal v) {
    const qreal clamped = std::clamp(v, 0.15, 6.0);
    if (qFuzzyCompare(m_zoom, clamped)) return;
    m_zoom = clamped;
    emit viewChanged();
    update();
}

void BrushCanvasItem::setRotationDeg(qreal deg) {
    const qreal clamped = std::clamp(deg, -180.0, 180.0);
    if (qFuzzyCompare(m_rotationDeg, clamped)) return;
    m_rotationDeg = clamped;
    emit viewChanged();
    update();
}

void BrushCanvasItem::setBrushSize(qreal px) {
    const qreal clamped = std::clamp(px, 2.0, 140.0);
    if (qFuzzyCompare(m_activeBrushSizePx, clamped)) return;
    m_activeBrushSizePx = clamped;
    applyCurrentPreset();
    emit brushChanged();
}

void BrushCanvasItem::setPanMode(bool enabled) {
    if (m_panMode == enabled) return;
    m_panMode = enabled;
    emit viewChanged();
}

void BrushCanvasItem::selectPreset(int index) {
    if (index < 0 || index >= static_cast<int>(m_presets.size())) {
        return;
    }
    m_activePresetIndex = index;
    m_activeBrushSizePx = m_presets[static_cast<std::size_t>(index)].baseSizePx;
    applyCurrentPreset();
    refreshCompatibilityText();
    emit brushChanged();
}

void BrushCanvasItem::setBrushColorHex(const QString& hex) {
    const QColor c(hex);
    if (!c.isValid()) return;
    m_activeColor = c;
    applyCurrentPreset();
    emit brushChanged();
}

void BrushCanvasItem::applyCurrentPreset() {
    if (m_activePresetIndex < 0 || m_activePresetIndex >= static_cast<int>(m_presets.size())) {
        return;
    }
    BrushPreset p = m_presets[static_cast<std::size_t>(m_activePresetIndex)];
    p.baseSizePx = m_activeBrushSizePx;
    p.color = ColorRGBA8{
        static_cast<std::uint8_t>(m_activeColor.red()),
        static_cast<std::uint8_t>(m_activeColor.green()),
        static_cast<std::uint8_t>(m_activeColor.blue()),
        255
    };
    m_backend.setPreset(p);
}

void BrushCanvasItem::clearCanvas() {
    m_surface.resetCanvas();
    m_needsFullUpload = true;
    m_statusText = QStringLiteral("Lienzo limpio (%1x%2 px, tiles 256x256).").arg(kCanvasWidth).arg(kCanvasHeight);
    emit telemetryChanged();
    update();
}

void BrushCanvasItem::seedMixSwatches() {
    m_surface.seedTestColorSwatches();
    m_needsFullUpload = true;
    m_statusText = QStringLiteral("Franjas de pigmento listas para probar el pincel Mezcla.");
    emit telemetryChanged();
    update();
}

void BrushCanvasItem::resetCamera() {
    const qreal zx = (width() > 64.0) ? ((width() * 0.90) / static_cast<qreal>(kCanvasWidth)) : 0.55;
    const qreal zy = (height() > 64.0) ? ((height() * 0.90) / static_cast<qreal>(kCanvasHeight)) : 0.55;
    m_zoom = std::clamp(std::min(zx, zy), 0.15, 2.0);
    m_panX = 0.0;
    m_panY = 0.0;
    m_rotationDeg = 0.0;
    emit viewChanged();
    update();
}

void BrushCanvasItem::itemToDoc(double itemX, double itemY, double& outDocX, double& outDocY) const noexcept {
    const double vx = itemX - (width() * 0.5 + m_panX);
    const double vy = itemY - (height() * 0.5 + m_panY);
    const double rad = -m_rotationDeg * kPi / 180.0;
    const double c = std::cos(rad);
    const double s = std::sin(rad);
    const double rx = vx * c - vy * s;
    const double ry = vx * s + vy * c;
    const double z = (m_zoom > 0.01) ? m_zoom : 0.01;
    outDocX = rx / z + static_cast<double>(kCanvasWidth) * 0.5;
    outDocY = ry / z + static_cast<double>(kCanvasHeight) * 0.5;
}

void BrushCanvasItem::handleWin32Sample(const RawInputSample& sample) {
    m_lastNativeSampleUs = sample.receivedTimestampUs;
    if (sample.phase == InputPhase::Down) {
        m_nativeStrokeActive = true;
        m_qtMouseStrokeActive = false;
        m_qtTabletStrokeActive = false;
    }

    if (sample.caps.hasPressure) m_observedCaps.hasPressure = true;
    if (sample.caps.hasTiltX) m_observedCaps.hasTiltX = true;
    if (sample.caps.hasTiltY) m_observedCaps.hasTiltY = true;
    if (sample.caps.hasTwist) m_observedCaps.hasTwist = true;
    if (m_observedCaps.hasTiltX && m_observedCaps.hasTiltY) m_observedCaps.hasAzimuth = true;
    if (!m_hasObservedPenCaps) {
        m_hasObservedPenCaps = true;
        refreshCompatibilityText();
    }

    processNormalizedSample(sample);

    if (sample.phase == InputPhase::Up) {
        m_nativeStrokeActive = false;
    }
}

void BrushCanvasItem::processNormalizedSample(const RawInputSample& raw) {
    double docX = 0.0;
    double docY = 0.0;
    itemToDoc(raw.x, raw.y, docX, docY);

    const auto t0 = std::chrono::steady_clock::now();

    if (raw.phase == InputPhase::Down) {
        m_normalizer.reset();
        m_curSamples = 0;
        m_curHistorical = 0;
        m_curMaxStepMs = 0.0;
        m_curTotalStepMs = 0.0;
        m_curSource = raw.source;
        const NormalizedInputSample norm = m_normalizer.normalize(raw, docX, docY);
        m_backend.beginStroke(m_surface, norm);
    } else if (raw.phase == InputPhase::Move) {
        const NormalizedInputSample norm = m_normalizer.normalize(raw, docX, docY);
        m_backend.continueStroke(m_surface, norm);
    } else {
        const NormalizedInputSample norm = m_normalizer.normalize(raw, docX, docY);
        m_backend.continueStroke(m_surface, norm);
        const StrokeTelemetry st = m_backend.endStroke(m_surface);

        LiveStrokeStats rec{};
        rec.presetId = m_backend.preset().id;
        rec.sourceLabel = toString(m_curSource);
        rec.samples = m_curSamples + 1;
        rec.historicalSamples = m_curHistorical + (raw.isHistorical ? 1 : 0);
        rec.dabs = st.dabsEmitted;
        rec.avgStepMs = (rec.samples > 0) ? (m_curTotalStepMs / rec.samples) : 0.0;
        rec.maxStepMs = m_curMaxStepMs;
        rec.dirtyTiles = st.dirtyTilesTouched;
        m_liveStrokes.push_back(std::move(rec));

        sampleMemoryPeak();
    }

    const double stepMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    ++m_curSamples;
    if (raw.isHistorical) {
        ++m_curHistorical;
    }
    m_curTotalStepMs += stepMs;
    if (stepMs > m_curMaxStepMs) {
        m_curMaxStepMs = stepMs;
    }

    std::vector<TileDirtyUpload> dirty;
    m_surface.collectDirtyUploads(dirty, true);
    if (!dirty.empty()) {
        for (auto& d : dirty) {
            m_pendingDirty.push_back(std::move(d));
        }
        update();
    }

    refreshTelemetryText();
}

bool BrushCanvasItem::event(QEvent* ev) {
    if (ev->type() == QEvent::TabletPress ||
        ev->type() == QEvent::TabletMove ||
        ev->type() == QEvent::TabletRelease) {
        auto* tev = static_cast<QTabletEvent*>(ev);
        const std::int64_t tUs = nowUs();
        // Si Win32 WM_POINTER 400 Hz ya está alimentando este trazo, no duplicar desde Qt
        if (m_nativeStrokeActive || (tUs - m_lastNativeSampleUs) < 150000) {
            tev->accept();
            return true;
        }
        if (m_panMode) {
            return QQuickItem::event(ev);
        }

        RawInputSample raw{};
        raw.source = InputSource::Qt_TabletEvent;
        raw.x = tev->position().x();
        raw.y = tev->position().y();
        raw.eventTimestampUs = static_cast<std::int64_t>(tev->timestamp()) * 1000LL;
        raw.receivedTimestampUs = tUs;
        raw.pressure = static_cast<double>(tev->pressure());
        raw.tiltXDeg = static_cast<double>(tev->xTilt());
        raw.tiltYDeg = static_cast<double>(tev->yTilt());
        raw.caps.hasPressure = true;
        raw.caps.hasTiltX = true;
        raw.caps.hasTiltY = true;

        if (ev->type() == QEvent::TabletPress) {
            raw.phase = InputPhase::Down;
            m_qtTabletStrokeActive = true;
        } else if (ev->type() == QEvent::TabletRelease) {
            raw.phase = InputPhase::Up;
            m_qtTabletStrokeActive = false;
        } else {
            raw.phase = InputPhase::Move;
        }

        if (m_qtTabletStrokeActive || raw.phase == InputPhase::Up) {
            processNormalizedSample(raw);
            tev->accept();
            return true;
        }
    }
    return QQuickItem::event(ev);
}

void BrushCanvasItem::mousePressEvent(QMouseEvent* ev) {
    if (ev->button() == Qt::RightButton || ev->button() == Qt::MiddleButton ||
        (ev->button() == Qt::LeftButton && (m_panMode || (ev->modifiers() & Qt::ControlModifier)))) {
        m_panningWithMouse = true;
        m_lastPanPos = ev->position();
        ev->accept();
        return;
    }

    const std::int64_t tUs = nowUs();
    if (m_nativeStrokeActive || m_qtTabletStrokeActive || (tUs - m_lastNativeSampleUs) < 150000) {
        ev->accept();
        return;
    }

    if (ev->button() == Qt::LeftButton) {
        m_qtMouseStrokeActive = true;
        RawInputSample raw{};
        raw.source = InputSource::Qt_TabletEvent;
        raw.phase = InputPhase::Down;
        raw.x = ev->position().x();
        raw.y = ev->position().y();
        raw.eventTimestampUs = tUs;
        raw.receivedTimestampUs = tUs;
        // Ratón no tiene presión de hardware: dejar std::nullopt (02_TABLET_INPUT)
        processNormalizedSample(raw);
        ev->accept();
    }
}

void BrushCanvasItem::mouseMoveEvent(QMouseEvent* ev) {
    if (m_panningWithMouse) {
        const QPointF delta = ev->position() - m_lastPanPos;
        m_lastPanPos = ev->position();
        m_panX += delta.x();
        m_panY += delta.y();
        emit viewChanged();
        update();
        ev->accept();
        return;
    }

    const std::int64_t tUs = nowUs();
    if (m_nativeStrokeActive || m_qtTabletStrokeActive || (tUs - m_lastNativeSampleUs) < 150000) {
        ev->accept();
        return;
    }

    if (m_qtMouseStrokeActive && (ev->buttons() & Qt::LeftButton)) {
        RawInputSample raw{};
        raw.source = InputSource::Qt_TabletEvent;
        raw.phase = InputPhase::Move;
        raw.x = ev->position().x();
        raw.y = ev->position().y();
        raw.eventTimestampUs = tUs;
        raw.receivedTimestampUs = tUs;
        processNormalizedSample(raw);
        ev->accept();
    }
}

void BrushCanvasItem::mouseReleaseEvent(QMouseEvent* ev) {
    if (m_panningWithMouse) {
        m_panningWithMouse = false;
        ev->accept();
        return;
    }

    const std::int64_t tUs = nowUs();
    if (m_nativeStrokeActive || m_qtTabletStrokeActive) {
        ev->accept();
        return;
    }

    if (m_qtMouseStrokeActive && ev->button() == Qt::LeftButton) {
        m_qtMouseStrokeActive = false;
        RawInputSample raw{};
        raw.source = InputSource::Qt_TabletEvent;
        raw.phase = InputPhase::Up;
        raw.x = ev->position().x();
        raw.y = ev->position().y();
        raw.eventTimestampUs = tUs;
        raw.receivedTimestampUs = tUs;
        processNormalizedSample(raw);
        ev->accept();
    }
}

void BrushCanvasItem::wheelEvent(QWheelEvent* ev) {
    const double steps = ev->angleDelta().y() / 120.0;
    if (std::abs(steps) > 1e-4) {
        const double factor = std::pow(1.12, steps);
        setZoom(m_zoom * factor);
    }
    ev->accept();
}

void BrushCanvasItem::refreshCompatibilityText() {
    if (m_activePresetIndex < 0 || m_activePresetIndex >= static_cast<int>(m_presets.size())) {
        return;
    }
    const auto rep = NativeRasterBrushBackend::buildCompatibilityReport(
        m_presets[static_cast<std::size_t>(m_activePresetIndex)], m_observedCaps);

    QString missing = rep.missingInputAxes.empty()
        ? QStringLiteral("ninguno")
        : QString::fromStdString([&]() {
              std::string s;
              for (std::size_t i = 0; i < rep.missingInputAxes.size(); ++i) {
                  if (i > 0) s += ", ";
                  s += rep.missingInputAxes[i];
              }
              return s;
          }());

    m_compatText = QStringLiteral("Backend: %1 | Ejes sin hw: %2")
                       .arg(QString::fromStdString(rep.backendType), missing);
    emit telemetryChanged();
}

void BrushCanvasItem::refreshTelemetryText() {
    const auto& st = m_backend.activeTelemetry();
    const double avgMs = (m_curSamples > 0) ? (m_curTotalStepMs / m_curSamples) : 0.0;
    m_telemetryText = QStringLiteral("Fuente: %1 | Muestras: %2 (hist: %3) | Dabs: %4 | Paso: %5 ms | Tiles sucios: %6 | RAM: %7 MB")
                          .arg(QString::fromLatin1(toString(m_curSource)))
                          .arg(m_curSamples)
                          .arg(m_curHistorical)
                          .arg(st.dabsEmitted)
                          .arg(avgMs, 0, 'f', 3)
                          .arg(m_lastUploadedTiles)
                          .arg(m_maxProcessRamMB, 0, 'f', 1);
    emit telemetryChanged();
}

void BrushCanvasItem::sampleMemoryPeak() {
    const auto mem = queryProcessAndGpuMemory();
    if (mem.processWorkingSetMB > m_maxProcessRamMB) {
        m_maxProcessRamMB = mem.processWorkingSetMB;
    }
}

void BrushCanvasItem::runStartupSuite() {
    m_suiteResults = BrushBenchSuite::runAutomatedSuite();
    sampleMemoryPeak();

    int passedDet = 0;
    int passedMissing = 0;
    for (const auto& r : m_suiteResults) {
        if (r.deterministicMatch) ++passedDet;
        if (r.missingAxisSafe) ++passedMissing;
    }

    QString summary;
    writeExports(summary);
    m_statusText = QStringLiteral("Suite P3 lista: %1/%2 deterministas, %3/%4 ejes seguros. Dibuja ahora con UGEE 1600.")
                       .arg(passedDet)
                       .arg(m_suiteResults.size())
                       .arg(passedMissing)
                       .arg(m_suiteResults.size());
    emit telemetryChanged();
}

QString BrushCanvasItem::runSuiteAndExport() {
    m_suiteResults = BrushBenchSuite::runAutomatedSuite();
    sampleMemoryPeak();
    QString summary;
    writeExports(summary);
    m_statusText = summary;
    emit telemetryChanged();
    return summary;
}

QString BrushCanvasItem::exportResults() {
    if (m_suiteResults.empty()) {
        m_suiteResults = BrushBenchSuite::runAutomatedSuite();
    }
    sampleMemoryPeak();
    QString summary;
    writeExports(summary);
    m_statusText = summary;
    emit telemetryChanged();
    return summary;
}

bool BrushCanvasItem::writeExports(QString& outSummaryMsg) {
    if (m_outputDir.isEmpty()) {
        m_outputDir = QDir::currentPath() + QStringLiteral("/results");
    }
    QDir().mkpath(m_outputDir);

    const std::string jsonPath = (m_outputDir + QStringLiteral("/p3_summary.json")).toStdString();
    const std::string csvPath = (m_outputDir + QStringLiteral("/p3_suite.csv")).toStdString();

    std::vector<PresetCompatibilityReport> reports;
    reports.reserve(m_presets.size());
    for (const auto& p : m_presets) {
        reports.push_back(NativeRasterBrushBackend::buildCompatibilityReport(p, m_observedCaps));
    }

    const bool okJson = BrushBenchSuite::writeSummaryJson(
        jsonPath,
        m_suiteResults,
        m_liveStrokes,
        reports,
        queryOsDescription(),
        m_rhiBackend,
        m_gpuName,
        m_maxProcessRamMB);
    const bool okCsv = BrushBenchSuite::writeCsv(csvPath, m_suiteResults);

    if (okJson && okCsv) {
        m_lastExportPath = m_outputDir;
        outSummaryMsg = QStringLiteral("Exportado P3 (%1 trazos reales + %2 tests) en results/")
                            .arg(m_liveStrokes.size())
                            .arg(m_suiteResults.size());
        return true;
    }

    outSummaryMsg = QStringLiteral("Error al escribir archivos P3 en %1").arg(m_outputDir);
    return false;
}

QSGNode* BrushCanvasItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) {
    auto* node = static_cast<BrushCanvasRenderNodeFinal*>(oldNode);
    if (!node) {
        node = new BrushCanvasRenderNodeFinal(this);
    }
    node->syncFromItem(this);
    node->markDirty(QSGNode::DirtyMaterial);
    return node;
}

} // namespace p3
