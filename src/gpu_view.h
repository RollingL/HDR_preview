#pragma once
#include "types.h"
#include <QElapsedTimer>
#include <QOpenGLWidget>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <memory>
namespace hdr {
class GpuImageView final : public QOpenGLWidget, protected QOpenGLFunctions_3_3_Core {
    Q_OBJECT
public:
    explicit GpuImageView(QWidget *parent=nullptr);
    ~GpuImageView() override;
    void setImage(std::shared_ptr<FloatImage> image);
    void setDisplay(double exposure,bool reinhard);
    void setPanorama(bool enabled);
    bool panorama() const { return panorama_; }
    void resetPanorama();
    double yawDegrees() const { return yaw_; }
    double pitchDegrees() const { return pitch_; }
    double fieldOfView() const { return fov_; }
    void fit();
    void one();
    double zoomScale() const { return scale_; }
    quint64 textureUploads() const { return uploads_; }
    bool renderBusy() const { return image_ && !broken_ && (dirty_ || uploadLayer_>=0 || building_); }
    QPointF imagePointAt(const QPointF &position) const { return center_+(position-QPointF(width()/2.,height()/2.))/scale_; }
signals:
    void changed();
    void failed(const QString &reason);
    void presented();
protected:
    void initializeGL() override;
    void paintGL() override;
    void resizeGL(int,int) override;
    void wheelEvent(QWheelEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
private:
    void fail(const QString &reason);
    void cleanupGL();
    bool prepareTextures();
    bool uploadRows(const QElapsedTimer &paintTime);
    bool buildMipmaps();
    void releaseTextures();
    std::shared_ptr<FloatImage> image_;
    std::unique_ptr<QOpenGLShaderProgram> program_, reduction_;
    GLuint texture_=0,tailTexture_=0,mipFramebuffer_=0,vao_=0;
    quint64 uploads_=0;
    qint64 uploadNs_=0;
    int uploadLayer_=-1,uploadRow_=0,textureLayers_=0;
    int tileWidth_=1,tileHeight_=1,tileColumns_=1;
    int tileLastLevel_=0,lastLevel_=0,buildLevel_=1,buildLayer_=0;
    bool building_=false;
    bool dirty_=false,ready_=false,broken_=false,fitting_=true,dragging_=false;
    double scale_=1,exposure_=0;
    bool reinhard_=true,panorama_=false;
    double yaw_=0,pitch_=0,fov_=75;
    QPointF center_,lastMouse_;
};
}
