#include "RhiTileAtlasEngine.hpp"

#include <QByteArray>
#include <QFile>
#include <QPoint>
#if __has_include(<rhi/qshader.h>)
#include <rhi/qshader.h>
#elif __has_include(<QtShaderTools/qshader.h>)
#include <QtShaderTools/qshader.h>
#else
#include <QShader>
#endif
#include <QSize>
#include <cstring>
#include <rhi/qrhi.h>

namespace p1 {

namespace {

QShader loadQsbShader(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QShader::fromSerialized(f.readAll());
}

struct QuadVertex {
    float x;
    float y;
    float u;
    float v;
};

struct UniformBlock {
    float mvp[16];
    float params[4];
};

} // namespace

RhiTileAtlasEngine::~RhiTileAtlasEngine() {
    release();
}

void RhiTileAtlasEngine::release() {
    m_pipeline.reset();
    for (int i = 0; i < kAtlasCount; ++i) {
        m_srbs[i].reset();
        m_atlases[i].reset();
    }
    m_sampler.reset();
    m_ubuf.reset();
    m_vbuf.reset();
    m_rhi = nullptr;
    m_lastRpDesc = nullptr;
}

bool RhiTileAtlasEngine::ensureInitialized(QRhi* rhi, QRhiRenderPassDescriptor* rpDesc, PixelFormat format) {
    if (!rhi || !rpDesc) {
        return false;
    }

    if (m_rhi != rhi) {
        release();
        m_rhi = rhi;
        m_rgba16fSupported = rhi->isTextureFormatSupported(QRhiTexture::RGBA16F);
        m_timestampsSupported = rhi->isFeatureSupported(QRhi::Timestamps);
        m_maxTextureSize = rhi->resourceLimit(QRhi::TextureSizeMax);
    }

    const PixelFormat effectiveFormat =
        (format == PixelFormat::RGBA16F && !m_rgba16fSupported) ? PixelFormat::RGBA8 : format;

    const bool needAtlases = (!m_atlases[0] || m_activeFormat != effectiveFormat);
    if (needAtlases) {
        if (!createAtlases(rhi, effectiveFormat)) {
            return false;
        }
        m_activeFormat = effectiveFormat;
        m_pipeline.reset(); // Reconstruir SRB/pipeline con las nuevas texturas
    }

    if (!m_pipeline || m_lastRpDesc != rpDesc) {
        if (!createPipelines(rhi, rpDesc)) {
            return false;
        }
        m_lastRpDesc = rpDesc;
    }
    return true;
}

bool RhiTileAtlasEngine::createAtlases(QRhi* rhi, PixelFormat format) {
    const QRhiTexture::Format texFmt =
        (format == PixelFormat::RGBA16F) ? QRhiTexture::RGBA16F : QRhiTexture::RGBA8;

    for (int i = 0; i < kAtlasCount; ++i) {
        m_srbs[i].reset();
        m_atlases[i].reset(rhi->newTexture(texFmt, QSize(kAtlasPixelDim, kAtlasPixelDim), 1));
        if (!m_atlases[i] || !m_atlases[i]->create()) {
            return false;
        }
    }
    return true;
}

bool RhiTileAtlasEngine::createPipelines(QRhi* rhi, QRhiRenderPassDescriptor* rpDesc) {
    if (!m_vbuf) {
        // Dos quads (uno por cada atlas de 10x10 tiles = 2560x2560 px en espacio mundo):
        // Atlas 0: filas 0..9, cols 0..9 -> [0..2560] x [0..2560]
        // Atlas 1: filas 0..9, cols 10..19 -> [2560..5120] x [0..2560]
        const float w = static_cast<float>(kAtlasPixelDim);
        const float h = static_cast<float>(kAtlasPixelDim);
        const QuadVertex verts[12] = {
            // Atlas 0 (2 triángulos)
            {0.0f, 0.0f, 0.0f, 0.0f}, {w, 0.0f, 1.0f, 0.0f}, {w, h, 1.0f, 1.0f},
            {0.0f, 0.0f, 0.0f, 0.0f}, {w, h, 1.0f, 1.0f}, {0.0f, h, 0.0f, 1.0f},
            // Atlas 1 (2 triángulos)
            {w, 0.0f, 0.0f, 0.0f}, {2.0f * w, 0.0f, 1.0f, 0.0f}, {2.0f * w, h, 1.0f, 1.0f},
            {w, 0.0f, 0.0f, 0.0f}, {2.0f * w, h, 1.0f, 1.0f}, {w, h, 0.0f, 1.0f}
        };
        m_vbuf.reset(rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::VertexBuffer, sizeof(verts)));
        if (!m_vbuf || !m_vbuf->create()) {
            return false;
        }
    }

    if (!m_ubuf) {
        m_ubuf.reset(rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(UniformBlock)));
        if (!m_ubuf || !m_ubuf->create()) {
            return false;
        }
    }

    if (!m_sampler) {
        m_sampler.reset(rhi->newSampler(QRhiSampler::Linear, QRhiSampler::Linear,
                                       QRhiSampler::None, QRhiSampler::ClampToEdge,
                                       QRhiSampler::ClampToEdge));
        if (!m_sampler || !m_sampler->create()) {
            return false;
        }
    }

    for (int i = 0; i < kAtlasCount; ++i) {
        m_srbs[i].reset(rhi->newShaderResourceBindings());
        m_srbs[i]->setBindings({
            QRhiShaderResourceBinding::uniformBuffer(
                0, QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage,
                m_ubuf.get()),
            QRhiShaderResourceBinding::sampledTexture(
                1, QRhiShaderResourceBinding::FragmentStage,
                m_atlases[i].get(), m_sampler.get())
        });
        if (!m_srbs[i]->create()) {
            return false;
        }
    }

    const QShader vs = loadQsbShader(QStringLiteral(":/shaders/tile.vert.qsb"));
    const QShader fs = loadQsbShader(QStringLiteral(":/shaders/tile.frag.qsb"));
    if (!vs.isValid() || !fs.isValid()) {
        return false;
    }

    m_pipeline.reset(rhi->newGraphicsPipeline());
    m_pipeline->setShaderStages({
        {QRhiShaderStage::Vertex, vs},
        {QRhiShaderStage::Fragment, fs}
    });

    QRhiVertexInputLayout inputLayout;
    inputLayout.setBindings({{sizeof(QuadVertex)}});
    inputLayout.setAttributes({
        {0, 0, QRhiVertexInputAttribute::Float2, 0},
        {0, 1, QRhiVertexInputAttribute::Float2, 2 * sizeof(float)}
    });
    m_pipeline->setVertexInputLayout(inputLayout);
    m_pipeline->setShaderResourceBindings(m_srbs[0].get());
    m_pipeline->setRenderPassDescriptor(rpDesc);

    QRhiGraphicsPipeline::TargetBlend blend{};
    blend.enable = true;
    m_pipeline->setTargetBlends({blend});

    return m_pipeline->create();
}

void RhiTileAtlasEngine::enqueueFullUpload(QRhi* rhi, QRhiResourceUpdateBatch* batch,
                                           const std::vector<std::span<const std::byte>>& allTiles,
                                           PixelFormat format) {
    if (!rhi || !batch) {
        return;
    }

    const float w = static_cast<float>(kAtlasPixelDim);
    const float h = static_cast<float>(kAtlasPixelDim);
    const QuadVertex verts[12] = {
        {0.0f, 0.0f, 0.0f, 0.0f}, {w, 0.0f, 1.0f, 0.0f}, {w, h, 1.0f, 1.0f},
        {0.0f, 0.0f, 0.0f, 0.0f}, {w, h, 1.0f, 1.0f}, {0.0f, h, 0.0f, 1.0f},
        {w, 0.0f, 0.0f, 0.0f}, {2.0f * w, 0.0f, 1.0f, 0.0f}, {2.0f * w, h, 1.0f, 1.0f},
        {w, 0.0f, 0.0f, 0.0f}, {2.0f * w, h, 1.0f, 1.0f}, {w, h, 0.0f, 1.0f}
    };
    batch->updateDynamicBuffer(m_vbuf.get(), 0, sizeof(verts), verts);

    const std::size_t bpp = bytesPerPixel(format);
    const quint32 stride = static_cast<quint32>(kTileSize * bpp);

    QVector<QRhiTextureUploadEntry> entries[kAtlasCount];
    for (int idx = 0; idx < static_cast<int>(allTiles.size()) && idx < kTotalTiles; ++idx) {
        const int col = idx % kGridCols;
        const int row = idx / kGridCols;
        const int atlasIdx = (col < kAtlasTileCols) ? 0 : 1;
        const int localCol = col % kAtlasTileCols;

        const auto span = allTiles[static_cast<std::size_t>(idx)];
        QByteArray raw = QByteArray::fromRawData(
            reinterpret_cast<const char*>(span.data()),
            static_cast<qsizetype>(span.size()));

        QRhiTextureSubresourceUploadDescription subres;
        subres.setData(raw);
        subres.setDataStride(stride);
        subres.setSourceSize(QSize(kTileSize, kTileSize));
        subres.setDestinationTopLeft(QPoint(localCol * kTileSize, row * kTileSize));
        entries[atlasIdx].push_back(QRhiTextureUploadEntry(0, 0, subres));
    }

    for (int a = 0; a < kAtlasCount; ++a) {
        if (!entries[a].isEmpty() && m_atlases[a]) {
            QRhiTextureUploadDescription desc;
            desc.setEntries(entries[a].cbegin(), entries[a].cend());
            batch->uploadTexture(m_atlases[a].get(), desc);
        }
    }
}

std::size_t RhiTileAtlasEngine::enqueueDirtyUploads(QRhi* rhi, QRhiResourceUpdateBatch* batch,
                                                    const std::vector<DirtyTileUpload>& dirty,
                                                    PixelFormat format) {
    if (!rhi || !batch || dirty.empty()) {
        return 0;
    }

    const std::size_t bpp = bytesPerPixel(format);
    const quint32 fullRowStride = static_cast<quint32>(kTileSize * bpp);
    std::size_t totalBytes = 0;

    QVector<QRhiTextureUploadEntry> entries[kAtlasCount];
    for (const auto& d : dirty) {
        const int atlasIdx = (d.col < kAtlasTileCols) ? 0 : 1;
        const int localCol = d.col % kAtlasTileCols;

        // Puntero directo al primer píxel del SubRect dentro del buffer de 256x256 (cero copias)
        const std::size_t startOffset =
            (static_cast<std::size_t>(d.region.y) * kTileSize + static_cast<std::size_t>(d.region.x)) * bpp;
        const std::size_t remainingBytes = d.fullTileBytes.size() - startOffset;

        QByteArray raw = QByteArray::fromRawData(
            reinterpret_cast<const char*>(d.fullTileBytes.data() + startOffset),
            static_cast<qsizetype>(remainingBytes));

        QRhiTextureSubresourceUploadDescription subres;
        subres.setData(raw);
        subres.setDataStride(fullRowStride);
        subres.setSourceSize(QSize(d.region.w, d.region.h));
        subres.setDestinationTopLeft(QPoint(localCol * kTileSize + d.region.x,
                                            d.row * kTileSize + d.region.y));
        entries[atlasIdx].push_back(QRhiTextureUploadEntry(0, 0, subres));

        totalBytes += static_cast<std::size_t>(d.region.w) * static_cast<std::size_t>(d.region.h) * bpp;
    }

    for (int a = 0; a < kAtlasCount; ++a) {
        if (!entries[a].isEmpty() && m_atlases[a]) {
            QRhiTextureUploadDescription desc;
            desc.setEntries(entries[a].cbegin(), entries[a].cend());
            batch->uploadTexture(m_atlases[a].get(), desc);
        }
    }

    return totalBytes;
}

void RhiTileAtlasEngine::updateUniforms(QRhiResourceUpdateBatch* batch, const QMatrix4x4& mvp, PixelFormat format) {
    if (!batch || !m_ubuf) {
        return;
    }
    UniformBlock ubo{};
    std::memcpy(ubo.mvp, mvp.constData(), sizeof(ubo.mvp));
    ubo.params[0] = (format == PixelFormat::RGBA16F) ? 1.0f : 0.0f;
    batch->updateDynamicBuffer(m_ubuf.get(), 0, sizeof(ubo), &ubo);
}

void RhiTileAtlasEngine::recordDrawCalls(QRhiCommandBuffer* cb, const QSize& viewportPixelSize) {
    if (!cb || !m_pipeline || !m_vbuf) {
        return;
    }
    cb->setGraphicsPipeline(m_pipeline.get());
    cb->setViewport(QRhiViewport(0.0f, 0.0f,
                                 static_cast<float>(viewportPixelSize.width()),
                                 static_cast<float>(viewportPixelSize.height())));
    const QRhiCommandBuffer::VertexInput vbufBinding(m_vbuf.get(), 0);
    cb->setVertexInput(0, 1, &vbufBinding);

    // Atlas 0 (primeros 6 vértices) y Atlas 1 (siguientes 6 vértices)
    cb->setShaderResources(m_srbs[0].get());
    cb->draw(6, 1, 0, 0);

    cb->setShaderResources(m_srbs[1].get());
    cb->draw(6, 1, 6, 0);
}

std::string RhiTileAtlasEngine::backendName() const {
    return m_rhi ? std::string(m_rhi->backendName()) : "Unknown";
}

std::string RhiTileAtlasEngine::deviceName() const {
    return m_rhi ? std::string(m_rhi->driverInfo().deviceName.constData()) : "Unknown";
}

std::string RhiTileAtlasEngine::deviceTypeName() const {
    if (!m_rhi) {
        return "Unknown";
    }
    switch (m_rhi->driverInfo().deviceType) {
        case QRhiDriverInfo::IntegratedDevice: return "IntegratedDevice";
        case QRhiDriverInfo::DiscreteDevice: return "DiscreteDevice";
        case QRhiDriverInfo::ExternalDevice: return "ExternalDevice";
        case QRhiDriverInfo::VirtualDevice: return "VirtualDevice";
        case QRhiDriverInfo::CpuDevice: return "CpuDevice";
        default: return "UnknownDevice";
    }
}

} // namespace p1
