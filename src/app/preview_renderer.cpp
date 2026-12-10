#include "preview_renderer.h"
#include "pixel_math.h"
#include "preview_item.h"
#include <QCoreApplication>
#include <QFile>
#include <QQuickWindow>
#include <algorithm>
#include <cstring>

namespace hdr {

namespace {

// How much pixel data is sent to the GPU per frame while the full image
// uploads. Small enough to keep the window responsive.
constexpr qint64 UploadBytesPerFrame = 96LL * 1024 * 1024;

QShader loadShader(const QString &name)
{
    QFile file(name);
    return file.open(QIODevice::ReadOnly) ? QShader::fromSerialized(file.readAll()) : QShader();
}

QRhiTexture::Format textureFormat(TexelFormat format)
{
    return format == TexelFormat::Half ? QRhiTexture::RGBA16F : QRhiTexture::RGBA32F;
}

} // namespace

PreviewRenderer::PreviewRenderer() = default;
PreviewRenderer::~PreviewRenderer() = default;

void PreviewRenderer::initialize(QRhiCommandBuffer *)
{
    if (rhi_ != rhi()) {
        // New graphics device: everything created on the old one is gone.
        rhi_ = rhi();
        pipeline_.reset();
        flatBindings_.reset();
        panoramaBindings_.reset();
        proxyTexture_.reset();
        fullTexture_.reset();
        placeholder_.reset();
        clampSampler_.reset();
        wrapSampler_.reset();
        vertexBuffer_.reset();
        uniformBuffer_.reset();
        proxyData_.reset();
        fullData_.reset();
        finishedData_.reset();
        hasImage_ = false;
        verticesUploaded_ = false;
        const int maximumEdge = rhi_->resourceLimit(QRhi::TextureSizeMax);
        QMetaObject::invokeMethod(qApp, [item = item_, maximumEdge] {
            if (item)
                item->deviceChanged(maximumEdge);
        });
    }
    if (sampleCount_ != renderTarget()->sampleCount()) {
        sampleCount_ = renderTarget()->sampleCount();
        pipeline_.reset();
    }
    if (!pipeline_)
        createDeviceResources();
}

void PreviewRenderer::createDeviceResources()
{
    if (!vertexBuffer_) {
        vertexBuffer_.reset(rhi_->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, 6 * sizeof(float)));
        vertexBuffer_->create();
        uniformBuffer_.reset(rhi_->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(Uniforms)));
        uniformBuffer_->create();
        clampSampler_.reset(rhi_->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::Linear,
                                             QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge));
        clampSampler_->create();
        // A panorama wraps around horizontally.
        wrapSampler_.reset(rhi_->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::Linear,
                                            QRhiSampler::Repeat, QRhiSampler::ClampToEdge));
        wrapSampler_->create();
        placeholder_.reset(rhi_->newTexture(QRhiTexture::RGBA8, QSize(1, 1)));
        placeholder_->create();
        showTexture(placeholder_.get());
    }

    pipeline_.reset(rhi_->newGraphicsPipeline());
    pipeline_->setShaderStages({
        {QRhiShaderStage::Vertex, loadShader(":/shaders/preview.vert.qsb")},
        {QRhiShaderStage::Fragment, loadShader(":/shaders/preview.frag.qsb")},
    });
    QRhiVertexInputLayout layout;
    layout.setBindings({{2 * sizeof(float)}});
    layout.setAttributes({{0, 0, QRhiVertexInputAttribute::Float2, 0}});
    pipeline_->setVertexInputLayout(layout);
    pipeline_->setSampleCount(sampleCount_);
    pipeline_->setShaderResourceBindings(flatBindings_.get());
    pipeline_->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
    pipeline_->create();
}

void PreviewRenderer::showTexture(QRhiTexture *texture)
{
    const auto stages = QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage;
    const auto build = [&](std::unique_ptr<QRhiShaderResourceBindings> &bindings, QRhiSampler *sampler) {
        bindings.reset(rhi_->newShaderResourceBindings());
        bindings->setBindings({
            QRhiShaderResourceBinding::uniformBuffer(0, stages, uniformBuffer_.get()),
            QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, texture, sampler),
        });
        bindings->create();
    };
    build(flatBindings_, clampSampler_.get());
    build(panoramaBindings_, wrapSampler_.get());
}

void PreviewRenderer::releaseImage()
{
    if (hasImage_ && placeholder_)
        showTexture(placeholder_.get());
    proxyTexture_.reset();
    fullTexture_.reset();
    proxyData_.reset();
    fullData_.reset();
    finishedData_.reset();
    uploadedRows_ = 0;
    hasImage_ = false;
}

void PreviewRenderer::synchronize(QQuickRhiItem *rhiItem)
{
    auto *item = static_cast<PreviewItem *>(rhiItem);
    item_ = item;
    if (item->clearPending_) {
        item->clearPending_ = false;
        releaseImage();
    }
    generation_ = item->generation_;
    if (item->proxyPending_) {
        item->proxyPending_ = false;
        proxyData_ = item->proxy_;
    }
    if (item->fullPending_) {
        item->fullPending_ = false;
        fullData_ = item->full_;
        uploadedRows_ = 0;
    }
    imageSize_ = item->imageSize_;
    center_ = item->center_;
    scale_ = item->scale_;
    devicePixelRatio_ = item->window() ? item->window()->effectiveDevicePixelRatio() : 1.0;
    exposure_ = item->exposure_;
    reinhard_ = item->toneMapping_ == PreviewItem::Reinhard;
    panorama_ = item->panorama_;
    yaw_ = item->yaw_;
    pitch_ = item->pitch_;
    fieldOfView_ = item->fieldOfView_;
}

std::unique_ptr<QRhiTexture> PreviewRenderer::createTexture(const GpuImage &image)
{
    std::unique_ptr<QRhiTexture> texture(rhi_->newTexture(textureFormat(image.format), image.size, 1,
                                                          QRhiTexture::MipMapped | QRhiTexture::UsedWithGenerateMips));
    if (!texture->create())
        return nullptr;
    return texture;
}

void PreviewRenderer::uploadProxy(QRhiResourceUpdateBatch *updates)
{
    auto data = std::move(proxyData_);
    proxyData_.reset();
    if (fullTexture_ && hasImage_)
        return; // The sharp image is already on screen.
    proxyTexture_ = createTexture(*data);
    if (!proxyTexture_)
        return;
    QRhiTextureSubresourceUploadDescription description(data->texels);
    updates->uploadTexture(proxyTexture_.get(), QRhiTextureUploadDescription({0, 0, description}));
    updates->generateMips(proxyTexture_.get());
    showTexture(proxyTexture_.get());
    hasImage_ = true;
}

void PreviewRenderer::uploadFullRows(QRhiResourceUpdateBatch *updates)
{
    const GpuImage &image = *fullData_;
    if (!fullTexture_) {
        fullTexture_ = createTexture(image);
        if (!fullTexture_) {
            fullData_.reset();
            return;
        }
    }
    const qint64 rowBytes = qint64(image.size.width()) * image.bytesPerPixel();
    const int rows = int(std::clamp<qint64>(UploadBytesPerFrame / rowBytes, 1, image.size.height() - uploadedRows_));
    // fromRawData does not copy; fullData_ keeps the pixels alive until the frame is submitted.
    QRhiTextureSubresourceUploadDescription description(
        QByteArray::fromRawData(image.texels.constData() + rowBytes * uploadedRows_, rowBytes * rows));
    description.setSourceSize(QSize(image.size.width(), rows));
    description.setDestinationTopLeft(QPoint(0, uploadedRows_));
    updates->uploadTexture(fullTexture_.get(), QRhiTextureUploadDescription({0, 0, description}));
    uploadedRows_ += rows;

    if (uploadedRows_ < image.size.height()) {
        update(); // Continue next frame.
        return;
    }
    updates->generateMips(fullTexture_.get());
    showTexture(fullTexture_.get());
    proxyTexture_.reset();
    hasImage_ = true;
    QString description16 = QString("%1 × %2 · %3").arg(image.size.width()).arg(image.size.height())
                                .arg(image.format == TexelFormat::Half ? "RGBA16F" : "RGBA32F");
    if (image.reduced())
        description16 += " · 已缩小";
    QMetaObject::invokeMethod(qApp, [item = item_, generation = generation_, description16] {
        if (item)
            item->textureReady(generation, description16);
    });
    // Keep the pixels until this frame has been handed to the GPU.
    finishedData_ = std::move(fullData_);
    fullData_.reset();
    update();
}

void PreviewRenderer::render(QRhiCommandBuffer *commands)
{
    QRhiResourceUpdateBatch *updates = rhi_->nextResourceUpdateBatch();
    finishedData_.reset();
    if (!verticesUploaded_) {
        static const float triangle[] = {-1.f, -1.f, 3.f, -1.f, -1.f, 3.f};
        updates->uploadStaticBuffer(vertexBuffer_.get(), triangle);
        updates->uploadTexture(placeholder_.get(), QImage(1, 1, QImage::Format_RGBA8888));
        verticesUploaded_ = true;
    }
    if (proxyData_)
        uploadProxy(updates);
    if (fullData_)
        uploadFullRows(updates);

    const QSize viewport = renderTarget()->pixelSize();
    Uniforms uniforms{};
    std::memcpy(uniforms.clipCorrection, rhi_->clipSpaceCorrMatrix().constData(), sizeof(uniforms.clipCorrection));
    uniforms.viewportAndImage[0] = float(viewport.width());
    uniforms.viewportAndImage[1] = float(viewport.height());
    uniforms.viewportAndImage[2] = float(imageSize_.width());
    uniforms.viewportAndImage[3] = float(imageSize_.height());
    uniforms.view2d[0] = float(center_.x());
    uniforms.view2d[1] = float(center_.y());
    uniforms.view2d[2] = float(scale_ * devicePixelRatio_);
    uniforms.view2d[3] = float(exposureGain(exposure_));
    uniforms.camera[0] = float(yaw_);
    uniforms.camera[1] = float(pitch_);
    uniforms.camera[2] = float(fieldOfView_);
    uniforms.background[0] = uniforms.background[1] = uniforms.background[2] = 0.075f;
    uniforms.flags[0] = reinhard_;
    uniforms.flags[1] = panorama_;
    uniforms.flags[2] = hasImage_ && !imageSize_.isEmpty();
    updates->updateDynamicBuffer(uniformBuffer_.get(), 0, sizeof(Uniforms), &uniforms);

    commands->beginPass(renderTarget(), QColor(19, 19, 19), {1.0f, 0}, updates);
    commands->setGraphicsPipeline(pipeline_.get());
    commands->setViewport(QRhiViewport(0, 0, float(viewport.width()), float(viewport.height())));
    commands->setShaderResources(panorama_ ? panoramaBindings_.get() : flatBindings_.get());
    const QRhiCommandBuffer::VertexInput vertexInput(vertexBuffer_.get(), 0);
    commands->setVertexInput(0, 1, &vertexInput);
    commands->draw(3);
    commands->endPass();
}

} // namespace hdr
