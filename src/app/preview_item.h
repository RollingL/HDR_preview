#pragma once
#include "decode_client.h"
#include "gpu_image.h"
#include <atomic>
#include <memory>
#include <QElapsedTimer>
#include <QQuickRhiItem>
#include <QThreadPool>
#include <QUrl>
#include <QtQml/qqmlregistration.h>
#include <vector>

namespace hdr {

// QML item that shows one HDR/EXR image: flat (pan and zoom) or as a 360°
// panorama, with exposure and tone mapping applied on the GPU.
//
// Loading is progressive: a small proxy appears as soon as the file is
// decoded, then the full-resolution texture is uploaded over several frames.
class PreviewItem : public QQuickRhiItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY statusChanged)
    Q_PROPERTY(bool sharp READ sharp NOTIFY sharpChanged)
    // The graphics card could not take the full image; a reduced one is shown.
    Q_PROPERTY(bool degraded READ degraded NOTIFY sharpChanged)
    Q_PROPERTY(double exposure READ exposure WRITE setExposure NOTIFY exposureChanged)
    Q_PROPERTY(double autoExposureValue READ autoExposureValue NOTIFY imageInfoChanged)
    Q_PROPERTY(ToneMapping toneMapping READ toneMapping WRITE setToneMapping NOTIFY toneMappingChanged)
    Q_PROPERTY(bool panorama READ panorama WRITE setPanorama NOTIFY panoramaChanged)
    Q_PROPERTY(bool panoramaAvailable READ panoramaAvailable NOTIFY imageInfoChanged)
    Q_PROPERTY(QSize imageSize READ imageSize NOTIFY imageInfoChanged)
    Q_PROPERTY(QString imageDescription READ imageDescription NOTIFY imageInfoChanged)
    Q_PROPERTY(QString textureDescription READ textureDescription NOTIFY sharpChanged)
    Q_PROPERTY(double zoom READ zoom NOTIFY viewChanged)
    Q_PROPERTY(double yaw READ yaw WRITE setYaw NOTIFY viewChanged)
    Q_PROPERTY(double pitch READ pitch WRITE setPitch NOTIFY viewChanged)
    Q_PROPERTY(double fieldOfView READ fieldOfView WRITE setFieldOfView NOTIFY viewChanged)
    Q_PROPERTY(int loadMilliseconds READ loadMilliseconds NOTIFY sharpChanged)
    // Pictures of the image's light for the lighting balls, as PNG data URLs.
    // Made at the automatic exposure; empty until ready or for non-panoramas.
    Q_PROPERTY(QString environmentProbe READ environmentProbe NOTIFY lightProbeChanged)
    Q_PROPERTY(QString irradianceProbe READ irradianceProbe NOTIFY lightProbeChanged)

public:
    enum Status { Empty, Loading, Ready, Error };
    Q_ENUM(Status)
    enum ToneMapping { Reinhard, Linear };
    Q_ENUM(ToneMapping)

    explicit PreviewItem(QQuickItem *parent = nullptr);
    ~PreviewItem() override;

    QUrl source() const { return source_; }
    void setSource(const QUrl &source);
    Status status() const { return status_; }
    double progress() const { return progress_; }
    QString errorString() const { return error_; }
    bool sharp() const { return sharp_; }
    bool degraded() const { return degraded_; }
    double exposure() const { return exposure_; }
    void setExposure(double ev);
    double autoExposureValue() const { return autoExposure_; }
    QString environmentProbe() const { return environmentProbe_; }
    QString irradianceProbe() const { return irradianceProbe_; }
    ToneMapping toneMapping() const { return toneMapping_; }
    void setToneMapping(ToneMapping mapping);
    bool panorama() const { return panorama_; }
    void setPanorama(bool enabled);
    bool panoramaAvailable() const { return imageSize_.width() == imageSize_.height() * 2; }
    QSize imageSize() const { return imageSize_; }
    QString imageDescription() const { return imageDescription_; }
    QString textureDescription() const { return textureDescription_; }
    double zoom() const { return scale_; }
    double yaw() const { return yaw_; }
    void setYaw(double degrees);
    double pitch() const { return pitch_; }
    void setPitch(double degrees);
    double fieldOfView() const { return fieldOfView_; }
    void setFieldOfView(double degrees);
    int loadMilliseconds() const { return loadMilliseconds_; }

    Q_INVOKABLE void fit();
    Q_INVOKABLE void actualSize();
    Q_INVOKABLE void resetView();

    // Shows pixels directly, without a file. Used by tests and self-checks.
    void setPixels(std::vector<float> rgba, int width, int height);
    // Pretends the graphics device only takes small textures, so that the
    // in-pieces path can be tested with small images.
    void setTextureLimitsForTesting(int textureEdge, int tileEdge);

signals:
    void sourceChanged();
    void statusChanged();
    void progressChanged();
    void sharpChanged();
    void exposureChanged();
    void toneMappingChanged();
    void panoramaChanged();
    void imageInfoChanged();
    void lightProbeChanged();
    void viewChanged();
    // Unlike viewChanged, this excludes fitting on load/resize and panning.
    void wheelZoomed();

protected:
    QQuickRhiItemRenderer *createRenderer() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    friend class PreviewRenderer;

    void clearImage();
    void setStatus(Status status, const QString &error = {});
    void prepare(std::shared_ptr<DecodedImage> decoded, std::vector<float> ownedPixels, int width, int height);
    void proxyPrepared(std::shared_ptr<GpuImage> proxy, double autoExposure);
    void lightProbePrepared(const QString &environment, const QString &irradiance);
    void fullPrepared(std::shared_ptr<GpuImage> full);
    // Called (queued) by the renderer.
    void textureReady(quint64 generation, const QString &description);
    void textureFailed(quint64 generation);
    void deviceChanged(int maximumTextureEdge, int maximumTextureLayers);

    DecodeClient decoder_;
    QUrl source_;
    Status status_ = Empty;
    QString error_;
    double progress_ = 0;
    bool sharp_ = false;
    bool degraded_ = false;
    bool proxyShown_ = false;
    // Set when the image being prepared is no longer wanted, so the background
    // work lets go of its (possibly many gigabytes of) pixels early.
    std::shared_ptr<std::atomic_bool> prepareCancelled_;
    // Its own threads: the shared ones may be busy with the library's jobs,
    // which would keep an image that is already read from appearing.
    QThreadPool preparing_;
    QSize imageSize_;
    QString imageDescription_, textureDescription_;
    double autoExposure_ = 0;
    QString environmentProbe_;
    QString irradianceProbe_;
    int loadMilliseconds_ = 0;
    QElapsedTimer loadTimer_;

    // View state.
    double exposure_ = 0;
    ToneMapping toneMapping_ = Reinhard;
    bool panorama_ = false;
    bool fitting_ = true;
    double scale_ = 1;      // item pixels per image pixel
    QPointF center_;        // image pixel shown at the item's centre
    double yaw_ = 0, pitch_ = 0, fieldOfView_ = 75;
    QPointF lastMouse_;

    // Handed to the renderer during synchronize().
    quint64 generation_ = 0;
    std::shared_ptr<GpuImage> proxy_, full_;
    bool proxyPending_ = false, fullPending_ = false, clearPending_ = false;
    int maximumTextureEdge_ = 16384;
    int maximumTextureLayers_ = 0; // 0: the device cannot show an image in pieces
    int testTextureEdge_ = 0, testTileEdge_ = 0;
    bool deviceSeen_ = false;
};

} // namespace hdr
