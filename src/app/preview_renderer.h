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
    };

    void createDeviceResources();
    void releaseImage();
    std::unique_ptr<QRhiTexture> createTexture(const GpuImage &image);
    void showTexture(QRhiTexture *texture);
    void uploadProxy(QRhiResourceUpdateBatch *updates);
    void uploadFullRows(QRhiResourceUpdateBatch *updates);

    QRhi *rhi_ = nullptr;
    int sampleCount_ = 0;
    std::unique_ptr<QRhiBuffer> vertexBuffer_, uniformBuffer_;
    std::unique_ptr<QRhiSampler> clampSampler_, wrapSampler_;
    std::unique_ptr<QRhiTexture> placeholder_, proxyTexture_, fullTexture_;
    std::unique_ptr<QRhiShaderResourceBindings> flatBindings_, panoramaBindings_;
    std::unique_ptr<QRhiGraphicsPipeline> pipeline_;
    bool verticesUploaded_ = false;
    bool hasImage_ = false;

    // Image data waiting to reach the GPU.
    std::shared_ptr<GpuImage> proxyData_, fullData_, finishedData_;
    int uploadedRows_ = 0;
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
