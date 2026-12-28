#pragma once

#include "../core/TileTypes.hpp"

#include <QMatrix4x4>
#include <QSize>
#include <memory>
#include <string>
#include <vector>

class QRhi;
class QRhiBuffer;
class QRhiCommandBuffer;
class QRhiGraphicsPipeline;
class QRhiRenderPassDescriptor;
class QRhiResourceUpdateBatch;
class QRhiSampler;
class QRhiShaderResourceBindings;
class QRhiTexture;

namespace p1 {

// Motor compartido de composición de 200 tiles sobre 2 atlas de 2560x2560 (10x10 tiles c/u)
// para garantizar que QQuickRhiItem y QSGRenderNode ejecutan exactamente la misma lógica QRhi.
// Todo uso de <rhi/qrhi.h> (Qt6::GuiPrivate) queda encapsulado en render_qt.
class RhiTileAtlasEngine {
public:
    static constexpr int kAtlasTileCols = 10;
    static constexpr int kAtlasTileRows = 10; // 100 tiles por atlas -> 2560x2560 px (cabe en GPU >= 4096)
    static constexpr int kAtlasPixelDim = kAtlasTileCols * kTileSize;
    static constexpr int kAtlasCount = 2;

    RhiTileAtlasEngine() = default;
    ~RhiTileAtlasEngine();

    RhiTileAtlasEngine(const RhiTileAtlasEngine&) = delete;
    RhiTileAtlasEngine& operator=(const RhiTileAtlasEngine&) = delete;

    bool ensureInitialized(QRhi* rhi, QRhiRenderPassDescriptor* rpDesc, PixelFormat format);
    void release();

    // Encola la subida inicial de todos los tiles o de los tiles sucios sin copias intermedias
    void enqueueFullUpload(QRhi* rhi, QRhiResourceUpdateBatch* batch,
                           const std::vector<std::span<const std::byte>>& allTiles,
                           PixelFormat format);
    std::size_t enqueueDirtyUploads(QRhi* rhi, QRhiResourceUpdateBatch* batch,
                                    const std::vector<DirtyTileUpload>& dirty,
                                    PixelFormat format);

    void updateUniforms(QRhiResourceUpdateBatch* batch, const QMatrix4x4& mvp, PixelFormat format);
    void recordDrawCalls(QRhiCommandBuffer* cb, const QSize& viewportPixelSize);

    bool isRgba16FSupported() const noexcept { return m_rgba16fSupported; }
    bool isTimestampsSupported() const noexcept { return m_timestampsSupported; }
    std::string backendName() const;
    std::string deviceName() const;
    std::string deviceTypeName() const;
    int maxTextureSize() const noexcept { return m_maxTextureSize; }

private:
    bool createPipelines(QRhi* rhi, QRhiRenderPassDescriptor* rpDesc);
    bool createAtlases(QRhi* rhi, PixelFormat format);

    QRhi* m_rhi = nullptr;
    QRhiRenderPassDescriptor* m_lastRpDesc = nullptr;
    PixelFormat m_activeFormat = PixelFormat::RGBA8;
    bool m_rgba16fSupported = false;
    bool m_timestampsSupported = false;
    int m_maxTextureSize = 0;

    std::unique_ptr<QRhiBuffer> m_vbuf;
    std::unique_ptr<QRhiBuffer> m_ubuf;
    std::unique_ptr<QRhiSampler> m_sampler;
    std::unique_ptr<QRhiTexture> m_atlases[kAtlasCount];
    std::unique_ptr<QRhiShaderResourceBindings> m_srbs[kAtlasCount];
    std::unique_ptr<QRhiGraphicsPipeline> m_pipeline;
};

} // namespace p1
