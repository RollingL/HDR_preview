#pragma once
#include "gpu_image.h"
#include <QPointer>
#include <QQuickRhiItem>
#include <rhi/qrhi.h>
#include <memory>

namespace hdr {

class PreviewItem;

// Render-thread half of PreviewItem. Owns the GPU resources.
class PreviewRenderer : public QQuickRhiItemRenderer {
public:
    PreviewRenderer();
    ~PreviewRenderer() override;

protected:
    void initialize(QRhiCommandBuffer *commands) override;
    void synchronize(QQuickRhiItem *item) override;
    void render(QRhiCommandBuffer *commands) override;

private:
    struct Uniforms {
        float clipCorrection[16];
        float viewportAndImage[4];
        float view2d[4];
        float camera[4];
        float background[4];
        qint32 flags[4];
        float tileGrid[4];
        float tileExtra[4];
    };

    void createDeviceResources();
    void releaseImage();
    std::unique_ptr<QRhiTexture> createTexture(const GpuImage &image);
    void showTexture(QRhiTexture *texture, QRhiTexture *tiles = nullptr);
    void uploadProxy(QRhiResourceUpdateBatch *updates);
    void uploadFullRows(QRhiResourceUpdateBatch *updates);
    void uploadTileRows(QRhiResourceUpdateBatch *updates);
    void finishImage(const GpuImage &image, const TileSet *tiles);

    QRhi *rhi_ = nullptr;
    int sampleCount_ = 0;
    std::unique_ptr<QRhiBuffer> vertexBuffer_, uniformBuffer_;
    std::unique_ptr<QRhiSampler> clampSampler_, wrapSampler_, tileSampler_;
    std::unique_ptr<QRhiTexture> placeholder_, placeholderTiles_, proxyTexture_, fullTexture_, tileTexture_;
    std::unique_ptr<QRhiShaderResourceBindings> flatBindings_, panoramaBindings_;
    std::unique_ptr<QRhiGraphicsPipeline> pipeline_;
    bool verticesUploaded_ = false;
    bool hasImage_ = false;
    bool limitsReported_ = false;
    bool pipelineBroken_ = false;

    // Image data waiting to reach the GPU.
    std::shared_ptr<GpuImage> proxyData_, fullData_, finishedData_;
    int uploadedRows_ = 0;
    // Pieces of an oversized image, uploaded layer by layer after the overview.
    std::shared_ptr<TileSet> tileData_;
    int tileLayer_ = 0;
    int tileRows_ = 0;
    bool tilesShown_ = false;
    float tileGrid_[4] = {};
    float overviewLevel_ = 1;
    // Pixel data that must stay alive until the current frame is submitted.
    std::vector<QByteArray> retired_;
    quint64 generation_ = 0;

    // Copied from the item in synchronize().
    QPointer<PreviewItem> item_;
    QSizeF imageSize_;
    QPointF center_;
    double scale_ = 1, devicePixelRatio_ = 1, exposure_ = 0;
    double yaw_ = 0, pitch_ = 0, fieldOfView_ = 75;
    bool reinhard_ = true, panorama_ = false;
};

} // namespace hdr
