#include "preview_item.h"
#include "light_probe.h"
#include "panorama_math.h"
#include "pixel_math.h"
#include "preview_renderer.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QPointer>
#include <QQuickWindow>
#include <QTimer>
#include <cmath>

namespace hdr {

namespace {

// QML's Image can load a picture straight from such an address.
QString pngDataUrl(const QImage &image)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(bytes.toBase64());
}

constexpr int ProxyEdge = 2048;
// Pieces of an image too large for one texture are at most this wide and tall.
constexpr int MaximumTileEdge = 8192;
constexpr double MinScale = 1.0 / 256.0;
constexpr double MaxScale = 64.0;

// Keeps the decoded pixels alive while background threads read them.
struct PixelSource {
    std::shared_ptr<DecodedImage> decoded;
    std::vector<float> owned;
    const float *pixels() const { return decoded ? decoded->pixels() : owned.data(); }
};

} // namespace

PreviewItem::PreviewItem(QQuickItem *parent) : QQuickRhiItem(parent)
{
    setAcceptedMouseButtons(Qt::LeftButton);
    // One for the image being shown, one for an abandoned image that is still
    // finishing its current step.
    preparing_.setMaxThreadCount(2);
    // Not right away: the window should come up first.
    QTimer::singleShot(1000, &decoder_, &DecodeClient::keepWorkerReady);
    connect(&decoder_, &DecodeClient::headerReceived, this, [this](const SourceInfo &info) {
        imageSize_ = QSize(info.width, info.height);
        imageDescription_ = QString("%1 × %2 · %3 %4").arg(info.width).arg(info.height)
                                .arg(info.format.toUpper(), info.pixelType);
        if (!panoramaAvailable() && panorama_)
            setPanorama(false);
        fitting_ = true;
        fit();
        emit imageInfoChanged();
    });
    connect(&decoder_, &DecodeClient::progressChanged, this, [this](double fraction) {
        progress_ = fraction * 0.8; // The rest is preparing and uploading.
        emit progressChanged();
    });
    connect(&decoder_, &DecodeClient::failed, this, [this](const QString &, const QString &message) {
        clearImage();
        setStatus(Error, message);
    });
    connect(&decoder_, &DecodeClient::finished, this, [this](std::shared_ptr<DecodedImage> image) {
        const int width = image->info.width, height = image->info.height;
        prepare(std::move(image), {}, width, height);
    });
}

PreviewItem::~PreviewItem()
{
    if (prepareCancelled_)
        *prepareCancelled_ = true;
}

void PreviewItem::setSource(const QUrl &source)
{
    if (source == source_)
        return;
    source_ = source;
    emit sourceChanged();
    clearImage();
    if (source_.isEmpty()) {
        setStatus(Empty);
        return;
    }
    loadTimer_.start();
    setStatus(Loading);
    decoder_.start(source_.isLocalFile() ? source_.toLocalFile() : source_.toString());
}

void PreviewItem::setPixels(std::vector<float> rgba, int width, int height)
{
    source_.clear();
    emit sourceChanged();
    clearImage();
    imageSize_ = QSize(width, height);
    imageDescription_ = QString("%1 × %2").arg(width).arg(height);
    emit imageInfoChanged();
    fitting_ = true;
    fit();
    loadTimer_.start();
    setStatus(Loading);
    prepare(nullptr, std::move(rgba), width, height);
}

void PreviewItem::clearImage()
{
    decoder_.cancel();
    ++generation_;
    if (prepareCancelled_)
        *prepareCancelled_ = true;
    prepareCancelled_.reset();
    proxyShown_ = false;
    proxy_.reset();
    full_.reset();
    proxyPending_ = fullPending_ = false;
    clearPending_ = true;
    progress_ = 0;
    emit progressChanged();
    if (sharp_ || degraded_) {
        sharp_ = degraded_ = false;
        emit sharpChanged();
    }
    if (!environmentProbe_.isEmpty()) {
        environmentProbe_.clear();
        irradianceProbe_.clear();
        emit lightProbeChanged();
    }
    if (!imageSize_.isEmpty()) {
        imageSize_ = {};
        imageDescription_.clear();
        emit imageInfoChanged();
    }
    update();
}

void PreviewItem::setStatus(Status status, const QString &error)
{
    if (status_ == status && error_ == error)
        return;
    status_ = status;
    error_ = error;
    emit statusChanged();
}

void PreviewItem::prepare(std::shared_ptr<DecodedImage> decoded, std::vector<float> ownedPixels, int width, int height)
{
    auto source = std::make_shared<PixelSource>();
    source->decoded = std::move(decoded);
    source->owned = std::move(ownedPixels);
    const quint64 generation = generation_;
    const int maximumEdge = testTextureEdge_ > 0 ? testTextureEdge_ : maximumTextureEdge_;
    // Each piece gets a one-texel border, hence the -2.
    const int tileEdge = testTileEdge_ > 0 ? testTileEdge_ : std::min(MaximumTileEdge, maximumTextureEdge_ - 2);
    const int maximumLayers = maximumTextureLayers_;
    const QPointer<PreviewItem> self(this);

    const auto cancelled = std::make_shared<std::atomic_bool>(false);
    prepareCancelled_ = cancelled;

    preparing_.start([=]() mutable {
        // Each step can take seconds on a huge image, and `source` holds all of
        // its pixels. Stop between steps once another image has been asked for.
        const auto stale = [&] { return cancelled->load(std::memory_order_relaxed); };
        const float *pixels = source->pixels();
        const double exposure = autoExposure(pixels, width, height);
        if (stale())
            return;
        std::shared_ptr<GpuImage> proxy;
        if (std::max(width, height) > ProxyEdge)
            proxy = makeGpuImage(pixels, width, height, ProxyEdge);
        if (stale())
            return;
        QMetaObject::invokeMethod(qApp, [=] {
            if (self && self->generation_ == generation)
                self->proxyPrepared(proxy, exposure);
        });
        proxy.reset();
        // Only a 2:1 image is a panorama that can light something.
        if (width == height * 2) {
            const LightProbe probe = makeLightProbe(pixels, width, height, exposure);
            const QString environment = pngDataUrl(probe.environment);
            const QString irradiance = pngDataUrl(probe.irradiance);
            QMetaObject::invokeMethod(qApp, [=] {
                if (self && self->generation_ == generation)
                    self->lightProbePrepared(environment, irradiance);
            });
        }
        if (stale())
            return;
        auto full = makeGpuImage(pixels, width, height, maximumEdge);
        if (stale())
            return;
        if (full->reduced() && planTiles(width, height, tileEdge).layerCount() <= maximumLayers) {
            full->tiles = makeTileSet(pixels, width, height, tileEdge, cancelled.get());
            if (!full->tiles)
                return; // Cancelled between two pieces.
            full->tiles->overviewFactor = reductionFactor(width, height, maximumEdge);
        }
        source.reset(); // Frees the shared memory before the upload starts.
        QMetaObject::invokeMethod(qApp, [=] {
            if (self && self->generation_ == generation)
                self->fullPrepared(full);
        });
    });
}

void PreviewItem::proxyPrepared(std::shared_ptr<GpuImage> proxy, double autoExposure)
{
    autoExposure_ = autoExposure;
    emit imageInfoChanged();
    progress_ = 0.85;
    emit progressChanged();
    if (!proxy)
        return;
    proxy_ = std::move(proxy);
    proxyPending_ = true;
    proxyShown_ = true;
    setStatus(Ready);
    update();
}

void PreviewItem::lightProbePrepared(const QString &environment, const QString &irradiance)
{
    environmentProbe_ = environment;
    irradianceProbe_ = irradiance;
    emit lightProbeChanged();
}

void PreviewItem::fullPrepared(std::shared_ptr<GpuImage> full)
{
    full_ = std::move(full);
    fullPending_ = true;
    progress_ = 0.9;
    emit progressChanged();
    update();
}

// The graphics card refused the texture for the full image (out of video
// memory). Loading is over either way: say so instead of waiting forever.
void PreviewItem::textureFailed(quint64 generation)
{
    if (generation != generation_)
        return;
    full_.reset();
    proxy_.reset();
    progress_ = 1;
    emit progressChanged();
    if (!proxyShown_) {
        clearImage();
        setStatus(Error, "显卡内存不够，这张图显示不了。关掉其它占用显卡的软件后再打开试试。");
        return;
    }
    degraded_ = true;
    textureDescription_ = "显卡内存不够，显示的是缩小的预览";
    emit sharpChanged();
}

void PreviewItem::textureReady(quint64 generation, const QString &description)
{
    if (generation != generation_)
        return;
    full_.reset();
    proxy_.reset();
    textureDescription_ = description;
    loadMilliseconds_ = int(loadTimer_.elapsed());
    sharp_ = true;
    progress_ = 1;
    emit progressChanged();
    emit sharpChanged();
    setStatus(Ready);
}

void PreviewItem::setTextureLimitsForTesting(int textureEdge, int tileEdge)
{
    testTextureEdge_ = textureEdge;
    testTileEdge_ = tileEdge;
}

void PreviewItem::deviceChanged(int maximumTextureEdge, int maximumTextureLayers)
{
    // The first call only reports the limit. Later calls mean the graphics
    // device was replaced and the textures are gone.
    // An image already being prepared only has to start over if the new
    // limits change how it would be shown.
    const bool oversized = std::max(imageSize_.width(), imageSize_.height()) > maximumTextureEdge;
    const bool reload = deviceSeen_ || maximumTextureEdge != maximumTextureEdge_
        || (oversized && maximumTextureLayers != maximumTextureLayers_);
    maximumTextureLayers_ = maximumTextureLayers;
    deviceSeen_ = true;
    maximumTextureEdge_ = maximumTextureEdge;
    if (reload && !source_.isEmpty()) {
        const QUrl source = source_;
        source_.clear();
        setSource(source);
    }
}

void PreviewItem::setExposure(double ev)
{
    ev = std::clamp(ev, MinExposure, MaxExposure);
    if (qFuzzyCompare(ev + 100.0, exposure_ + 100.0))
        return;
    exposure_ = ev;
    emit exposureChanged();
    update();
}

void PreviewItem::setToneMapping(ToneMapping mapping)
{
    if (mapping == toneMapping_)
        return;
    toneMapping_ = mapping;
    emit toneMappingChanged();
    update();
}

void PreviewItem::setPanorama(bool enabled)
{
    enabled = enabled && panoramaAvailable();
    if (enabled == panorama_)
        return;
    panorama_ = enabled;
    emit panoramaChanged();
    update();
}

void PreviewItem::setYaw(double degrees)
{
    yaw_ = panorama::wrapYaw(degrees);
    emit viewChanged();
    update();
}

void PreviewItem::setPitch(double degrees)
{
    pitch_ = panorama::clampPitch(degrees);
    emit viewChanged();
    update();
}

void PreviewItem::setFieldOfView(double degrees)
{
    fieldOfView_ = panorama::clampFov(degrees);
    emit viewChanged();
    update();
}

void PreviewItem::fit()
{
    fitting_ = true;
    if (!imageSize_.isEmpty() && width() > 0 && height() > 0) {
        scale_ = std::min(width() / imageSize_.width(), height() / imageSize_.height());
        center_ = QPointF(imageSize_.width() / 2.0, imageSize_.height() / 2.0);
    }
    emit viewChanged();
    update();
}

void PreviewItem::actualSize()
{
    fitting_ = false;
    const double ratio = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    scale_ = 1.0 / ratio; // One image pixel per screen pixel.
    emit viewChanged();
    update();
}

void PreviewItem::resetView()
{
    yaw_ = pitch_ = 0;
    fieldOfView_ = panorama::defaultFov;
    fit();
}

void PreviewItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickRhiItem::geometryChange(newGeometry, oldGeometry);
    if (fitting_)
        fit();
}

void PreviewItem::mousePressEvent(QMouseEvent *event)
{
    lastMouse_ = event->position();
    setCursor(Qt::ClosedHandCursor);
    event->accept();
}

void PreviewItem::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF delta = event->position() - lastMouse_;
    lastMouse_ = event->position();
    if (panorama_) {
        const double degreesPerPixel = fieldOfView_ / std::max(1.0, height());
        yaw_ = panorama::wrapYaw(yaw_ - delta.x() * degreesPerPixel);
        pitch_ = panorama::clampPitch(pitch_ + delta.y() * degreesPerPixel);
    } else {
        fitting_ = false;
        center_ -= delta / scale_;
    }
    emit viewChanged();
    update();
}

void PreviewItem::mouseReleaseEvent(QMouseEvent *event)
{
    unsetCursor();
    event->accept();
}

void PreviewItem::wheelEvent(QWheelEvent *event)
{
    const double steps = event->angleDelta().y() / 120.0;
    if (panorama_) {
        fieldOfView_ = panorama::clampFov(fieldOfView_ - steps * 5.0);
    } else if (!imageSize_.isEmpty()) {
        // Keep the image point under the cursor where it is.
        const QPointF offset = event->position() - QPointF(width() / 2.0, height() / 2.0);
        const QPointF anchor = center_ + offset / scale_;
        scale_ = std::clamp(scale_ * std::pow(1.2, steps), MinScale, MaxScale);
        center_ = anchor - offset / scale_;
        fitting_ = false;
    }
    emit viewChanged();
    if (steps != 0 && !imageSize_.isEmpty())
        emit wheelZoomed();
    update();
    event->accept();
}

QQuickRhiItemRenderer *PreviewItem::createRenderer()
{
    return new PreviewRenderer;
}

} // namespace hdr
