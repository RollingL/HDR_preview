#include "preview_renderer.h"
#include "pixel_math.h"
#include "preview_item.h"
#include <QCoreApplication>
#include <QFile>
#include <QQuickWindow>
#include <algorithm>
#include <cmath>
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
        tileTexture_.reset();
        placeholder_.reset();
        placeholderTiles_.reset();
        clampSampler_.reset();
        wrapSampler_.reset();
        tileSampler_.reset();
        vertexBuffer_.reset();
        uniformBuffer_.reset();
        proxyData_.reset();
        fullData_.reset();
        finishedData_.reset();
        tileData_.reset();
        retired_.clear();
        hasImage_ = false;
        tilesShown_ = false;
        verticesUploaded_ = false;
        limitsReported_ = false;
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
        // The pieces have no smaller levels. A sampler that asks for them makes
        // the texture incomplete on OpenGL, which then draws black.
        tileSampler_.reset(rhi_->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::None,
                                            QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge));
        tileSampler_->create();
        placeholder_.reset(rhi_->newTexture(QRhiTexture::RGBA8, QSize(1, 1)));
        placeholder_->create();
        placeholderTiles_.reset(rhi_->newTextureArray(QRhiTexture::RGBA8, 1, QSize(1, 1)));
        placeholderTiles_->create();
        showTexture(placeholder_.get());
    }

    pipelineBroken_ = false;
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
    if (!pipeline_->create()) {
        // Drawing with a broken pipeline is undefined; render() leaves the item empty instead.
        qWarning("HDR Shelf: the preview's graphics pipeline could not be created");
        pipelineBroken_ = true;
    }
}

void PreviewRenderer::showTexture(QRhiTexture *texture, QRhiTexture *tiles)
{
    tilesShown_ = tiles != nullptr;
    QRhiTexture *tileTexture = tiles ? tiles : placeholderTiles_.get();
    const auto stages = QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage;
    const auto build = [&](std::unique_ptr<QRhiShaderResourceBindings> &bindings, QRhiSampler *sampler) {
        bindings.reset(rhi_->newShaderResourceBindings());
        bindings->setBindings({
            QRhiShaderResourceBinding::uniformBuffer(0, stages, uniformBuffer_.get()),
            QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, texture, sampler),
            QRhiShaderResourceBinding::sampledTexture(2, QRhiShaderResourceBinding::FragmentStage, tileTexture,
                                                      tileSampler_.get()),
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
    tileTexture_.reset();
    proxyData_.reset();
    fullData_.reset();
    finishedData_.reset();
    tileData_.reset();
    uploadedRows_ = 0;
    tileLayer_ = tileRows_ = 0;
    hasImage_ = false;
}

void PreviewRenderer::synchronize(QQuickRhiItem *rhiItem)
{
    auto *item = static_cast<PreviewItem *>(rhiItem);
    item_ = item;
    if (!limitsReported_ && rhi_) {
        // Tell the item what this graphics device can take. initialize() cannot
        // do it: on the very first frame it runs before the item is known.
        limitsReported_ = true;
        const int maximumEdge = rhi_->resourceLimit(QRhi::TextureSizeMax);
        const int maximumLayers = rhi_->isFeatureSupported(QRhi::TextureArrays)
            ? rhi_->resourceLimit(QRhi::TextureArraySizeMax) : 0;
        QMetaObject::invokeMethod(qApp, [item = item_, maximumEdge, maximumLayers] {
            if (item)
                item->deviceChanged(maximumEdge, maximumLayers);
        });
    }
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
        tileData_.reset();
        tileLayer_ = tileRows_ = 0;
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
        // HDRSHELF_TEST_FAIL_FULL_TEXTURE stands in for a graphics card that is
        // out of memory, to check what the user gets to see then.
        if (!qEnvironmentVariableIsSet("HDRSHELF_TEST_FAIL_FULL_TEXTURE"))
            fullTexture_ = createTexture(image);
        if (!fullTexture_) {
            fullData_.reset(); // Frees the pixels; the reduced image stays on screen.
            QMetaObject::invokeMethod(qApp, [item = item_, generation = generation_] {
                if (item)
                    item->textureFailed(generation);
            });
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
    // Keep the pixels until this frame has been handed to the GPU.
    finishedData_ = std::move(fullData_);
    fullData_.reset();
    tileData_ = finishedData_->tiles;
    if (tileData_) {
        const TileSet &tiles = *tileData_;
        tileTexture_.reset(rhi_->newTextureArray(textureFormat(tiles.format), tiles.layerCount(), tiles.layerSize()));
        if (!tileTexture_->create()) {
            // Not enough video memory for the pieces: stay with the overview.
            tileTexture_.reset();
            tileData_.reset();
        }
    }
    if (!tileData_)
        finishImage(*finishedData_, nullptr);
    update();
}

void PreviewRenderer::uploadTileRows(QRhiResourceUpdateBatch *updates)
{
    TileSet &tiles = *tileData_;
    const QSize layer = tiles.layerSize();
    const qint64 rowBytes = qint64(layer.width()) * tiles.bytesPerPixel();
    qint64 budget = UploadBytesPerFrame;
    while (budget > 0 && tileLayer_ < tiles.layerCount()) {
        QByteArray &texels = tiles.layers[size_t(tileLayer_)];
        const int rows = int(std::clamp<qint64>(budget / rowBytes, 1, layer.height() - tileRows_));
        QRhiTextureSubresourceUploadDescription description(
            QByteArray::fromRawData(texels.constData() + rowBytes * tileRows_, rowBytes * rows));
        description.setSourceSize(QSize(layer.width(), rows));
        description.setDestinationTopLeft(QPoint(0, tileRows_));
        updates->uploadTexture(tileTexture_.get(), QRhiTextureUploadDescription({tileLayer_, 0, description}));
        budget -= rowBytes * rows;
        tileRows_ += rows;
        if (tileRows_ == layer.height()) {
            // This piece is done: free its memory once the frame is submitted.
            retired_.push_back(std::move(texels));
            ++tileLayer_;
            tileRows_ = 0;
        }
    }
    if (tileLayer_ < tiles.layerCount()) {
        update();
        return;
    }
    tileGrid_[0] = float(tiles.columns);
    tileGrid_[1] = float(tiles.rows);
    tileGrid_[2] = float(tiles.tileSize.width());
    tileGrid_[3] = float(tiles.tileSize.height());
    overviewLevel_ = std::max(1.f, std::log2(float(tiles.overviewFactor)));
    showTexture(fullTexture_.get(), tileTexture_.get());
    GpuImage summary;
    summary.size = summary.sourceSize = tiles.sourceSize;
    summary.format = tiles.format;
    finishImage(summary, &tiles);
    tileData_.reset();
    update();
}

void PreviewRenderer::finishImage(const GpuImage &image, const TileSet *tiles)
{
    QString text = QString("%1 × %2 · %3").arg(image.size.width()).arg(image.size.height())
                       .arg(image.format == TexelFormat::Half ? "RGBA16F" : "RGBA32F");
    if (tiles)
        text += QString(" · 分 %1 块").arg(tiles->layerCount());
    else if (image.reduced())
        text += " · 已缩小";
    QMetaObject::invokeMethod(qApp, [item = item_, generation = generation_, text] {
        if (item)
            item->textureReady(generation, text);
    });
}

void PreviewRenderer::render(QRhiCommandBuffer *commands)
{
    QRhiResourceUpdateBatch *updates = rhi_->nextResourceUpdateBatch();
    finishedData_.reset();
    retired_.clear();
    if (!verticesUploaded_) {
        static const float triangle[] = {-1.f, -1.f, 3.f, -1.f, -1.f, 3.f};
        updates->uploadStaticBuffer(vertexBuffer_.get(), triangle);
        const QImage blank(1, 1, QImage::Format_RGBA8888);
        updates->uploadTexture(placeholder_.get(), blank);
        updates->uploadTexture(placeholderTiles_.get(), QRhiTextureUploadDescription(
            QRhiTextureUploadEntry(0, 0, QRhiTextureSubresourceUploadDescription(blank))));
        verticesUploaded_ = true;
    }
    if (proxyData_)
        uploadProxy(updates);
    if (fullData_)
        uploadFullRows(updates);
    else if (tileData_ && tileTexture_)
        uploadTileRows(updates);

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
    uniforms.flags[3] = tilesShown_;
    std::memcpy(uniforms.tileGrid, tileGrid_, sizeof(tileGrid_));
    uniforms.tileExtra[0] = overviewLevel_;
    updates->updateDynamicBuffer(uniformBuffer_.get(), 0, sizeof(Uniforms), &uniforms);

    commands->beginPass(renderTarget(), QColor(19, 19, 19), {1.0f, 0}, updates);
    if (pipelineBroken_) {
        commands->endPass();
        return;
    }
    commands->setGraphicsPipeline(pipeline_.get());
    commands->setViewport(QRhiViewport(0, 0, float(viewport.width()), float(viewport.height())));
    commands->setShaderResources(panorama_ ? panoramaBindings_.get() : flatBindings_.get());
    const QRhiCommandBuffer::VertexInput vertexInput(vertexBuffer_.get(), 0);
    commands->setVertexInput(0, 1, &vertexInput);
    commands->draw(3);
    commands->endPass();
}

} // namespace hdr
