#include "gpu_view.h"
#include "panorama_math.h"
#include "diagnostics.h"
#include <QElapsedTimer>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QTimer>
#include <cmath>
#include <algorithm>
namespace hdr {
GpuImageView::GpuImageView(QWidget *parent):QOpenGLWidget(parent){setObjectName("previewGpuView");setMinimumSize(200,150);setCursor(Qt::OpenHandCursor);}
GpuImageView::~GpuImageView(){if(context()&&ready_){makeCurrent();glDeleteTextures(1,&texture_);glDeleteVertexArrays(1,&vao_);program_.removeAllShaders();doneCurrent();}}
void GpuImageView::setImage(std::shared_ptr<FloatImage> image){
    image_=std::move(image);dirty_=true;
    if(!image_&&ready_&&isValid()){
        // Release the previous large allocation even when the fallback hides this widget.
        makeCurrent();glBindTexture(GL_TEXTURE_2D_ARRAY,texture_);glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_RGBA32F,1,1,1,0,GL_RGBA,GL_FLOAT,nullptr);doneCurrent();
    }
    if(image_){center_=QPointF(image_->width/2.,image_->height/2.);scale_=std::min(double(width())/image_->width,double(height())/image_->height);}fitting_=true;resetPanorama();update();
}
void GpuImageView::setPanorama(bool enabled){if(panorama_==enabled)return;panorama_=enabled;dragging_=false;setCursor(Qt::OpenHandCursor);emit changed();update();}
void GpuImageView::resetPanorama(){yaw_=pitch_=0;fov_=hdr::panorama::defaultFov;emit changed();update();}
void GpuImageView::setDisplay(double exposure,bool reinhard){exposure_=exposure;reinhard_=reinhard;update();}
void GpuImageView::fit(){if(panorama_){resetPanorama();return;}fitting_=true;if(image_)scale_=std::min(double(width())/image_->width,double(height())/image_->height);if(image_)center_=QPointF(image_->width/2.,image_->height/2.);emit changed();update();}
void GpuImageView::one(){if(panorama_)return;fitting_=false;scale_=1./devicePixelRatioF();emit changed();update();}
void GpuImageView::fail(const QString &reason){if(broken_)return;broken_=true;QTimer::singleShot(0,this,[this,reason]{emit failed(reason);});}
void GpuImageView::initializeGL(){
    if(!initializeOpenGLFunctions()){fail("OpenGL 3.3 不可用");return;}
    const char *vertex=R"(#version 330 core
void main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.0-1.0,0,1);})";
    const char *fragment=R"(#version 330 core
uniform sampler2DArray sourceImage;uniform ivec2 tileSize;uniform int tileColumns;uniform vec2 viewportSize;uniform vec2 imageSize;uniform vec2 center;uniform float zoom;uniform float exposure;uniform bool reinhard;uniform bool hasImage;uniform bool panoramaMode;uniform vec3 camera;
out vec4 color;
vec3 srgb(vec3 x){return mix(1.055*pow(x,vec3(1.0/2.4))-.055,12.92*x,lessThanEqual(x,vec3(.0031308)));}
vec4 premultAt(ivec2 p){if(panoramaMode){int w=int(imageSize.x);p.x=((p.x%w)+w)%w;p.y=clamp(p.y,0,int(imageSize.y)-1);}else p=clamp(p,ivec2(0),ivec2(imageSize)-ivec2(1));ivec2 tile=p/tileSize;int layer=tile.y*tileColumns+tile.x;vec4 t=texelFetch(sourceImage,ivec3(p%tileSize,layer),0);return vec4(t.rgb*t.a,t.a);}
vec4 filtered(vec2 pixel){vec2 t=pixel-vec2(.5);ivec2 lo=ivec2(floor(t));vec2 f=fract(t);vec4 c=mix(mix(premultAt(lo),premultAt(lo+ivec2(1,0)),f.x),mix(premultAt(lo+ivec2(0,1)),premultAt(lo+ivec2(1,1)),f.x),f.y);return vec4(c.a>0.0?c.rgb/c.a:vec3(0),c.a);}
void main(){vec2 screen=vec2(gl_FragCoord.x,viewportSize.y-gl_FragCoord.y);float checker=mod(floor(screen.x/16.0)+floor(screen.y/16.0),2.0);vec3 bg=vec3(mix(98.0,66.0,checker)/255.0);vec2 p=(screen-viewportSize*.5)/zoom+center;
if(panoramaMode){
vec2 ndc=screen/viewportSize*2.0-1.0;float tangent=tan(radians(camera.z)*.5);
vec3 ray=vec3(ndc.x*viewportSize.x/viewportSize.y*tangent,-ndc.y*tangent,1.0);
float yaw=radians(camera.x),pitch=radians(camera.y);
ray.yz=mat2(cos(pitch),-sin(pitch),sin(pitch),cos(pitch))*ray.yz;
ray.xz=mat2(cos(yaw),-sin(yaw),sin(yaw),cos(yaw))*ray.xz;
ray=normalize(ray);p=vec2(fract(.5+atan(ray.x,ray.z)/6.28318530718),acos(clamp(ray.y,-1.0,1.0))/3.14159265359)*imageSize;
}
if(!hasImage||(!panoramaMode&&(any(lessThan(p,vec2(0)))||any(greaterThanEqual(p,imageSize))))){color=vec4(bg,1);return;}
vec4 sampleColor=filtered(p);vec3 raw=max(sampleColor.rgb,vec3(0));vec3 x=reinhard?raw/(raw+vec3(exp2(-exposure))):clamp(raw*exp2(exposure),0,1);color=vec4(mix(bg,srgb(clamp(x,0,1)),clamp(sampleColor.a,0,1)),1);
})";
    if(!program_.addShaderFromSourceCode(QOpenGLShader::Vertex,vertex)||!program_.addShaderFromSourceCode(QOpenGLShader::Fragment,fragment)||!program_.link()){fail("GPU 显示着色器初始化失败");return;}
    glGenVertexArrays(1,&vao_);glGenTextures(1,&texture_);ready_=true;
}
void GpuImageView::paintGL(){
    if(!ready_||broken_)return;
    glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);glDisable(GL_FRAMEBUFFER_SRGB);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D_ARRAY,texture_);
    if(dirty_){
        dirty_=false;while(glGetError()!=GL_NO_ERROR){}
        if(image_){
            QElapsedTimer uploadTimer;uploadTimer.start();
            const qint64 pixels=qint64(image_->width)*image_->height;
            if(image_->width<=0||image_->height<=0||image_->width>65536||image_->height>65536||pixels>1073741824LL||image_->pixels.size()!=pixels*4){fail("完整原图超出纹理上限或像素数据不完整");return;}
            GLint limit=0,maxLayers=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS,&maxLayers);
            if(limit<=0){fail("无法读取 GPU 纹理上限");return;}
            // All original pixels stay resident. Tiling is storage only: zoom and
            // pan never request a different resolution or replace image regions.
            tileWidth_=std::min({2048,limit,image_->width});tileHeight_=std::min({2048,limit,image_->height});
            tileColumns_=(image_->width+tileWidth_-1)/tileWidth_;
            const int rows=(image_->height+tileHeight_-1)/tileHeight_,layers=tileColumns_*rows;
            if(layers>maxLayers){fail(QString("完整原图需要 %1 层，超出 GPU 纹理上限 %2 层").arg(layers).arg(maxLayers));return;}
            glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_RGBA32F,tileWidth_,tileHeight_,layers,0,GL_RGBA,GL_FLOAT,nullptr);
            if(glGetError()!=GL_NO_ERROR){fail("GPU 完整原图内存不足，请关闭其他高显存占用程序后重试");return;}
            glPixelStorei(GL_UNPACK_ROW_LENGTH,image_->width);
            for(int row=0;row<rows;++row)for(int column=0;column<tileColumns_;++column){
                const int x=column*tileWidth_,y=row*tileHeight_;
                const auto *data=image_->pixels.constData()+(qint64(y)*image_->width+x)*4;
                glTexSubImage3D(GL_TEXTURE_2D_ARRAY,0,0,0,row*tileColumns_+column,std::min(tileWidth_,image_->width-x),std::min(tileHeight_,image_->height-y),1,GL_RGBA,GL_FLOAT,data);
            }
            glPixelStorei(GL_UNPACK_ROW_LENGTH,0);++uploads_;
            Diagnostics::record(QString("原图 GPU 纹理准备与上传提交 %1×%2：%3 ms（不含 GPU 完成等待）").arg(image_->width).arg(image_->height).arg(uploadTimer.elapsed()));
        }else glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_RGBA32F,1,1,1,0,GL_RGBA,GL_FLOAT,nullptr);
        if(glGetError()!=GL_NO_ERROR){fail("GPU 原图纹理内存不足");return;}
    }
    const float dpr=float(devicePixelRatioF());program_.bind();program_.setUniformValue("sourceImage",0);glUniform2i(program_.uniformLocation("tileSize"),tileWidth_,tileHeight_);program_.setUniformValue("tileColumns",tileColumns_);program_.setUniformValue("viewportSize",QVector2D(width()*dpr,height()*dpr));program_.setUniformValue("imageSize",QVector2D(image_?image_->width:1,image_?image_->height:1));program_.setUniformValue("center",QVector2D(center_));program_.setUniformValue("zoom",float(scale_)*dpr);program_.setUniformValue("exposure",float(exposure_));program_.setUniformValue("reinhard",reinhard_);program_.setUniformValue("hasImage",bool(image_));program_.setUniformValue("panoramaMode",panorama_);program_.setUniformValue("camera",QVector3D(float(yaw_),float(pitch_),float(fov_)));glBindVertexArray(vao_);glDrawArrays(GL_TRIANGLES,0,3);program_.release();if(image_)emit presented();
}
void GpuImageView::resizeGL(int,int){if(!panorama_&&fitting_)fit();}
void GpuImageView::wheelEvent(QWheelEvent *event){const double delta=event->angleDelta().y()?event->angleDelta().y():event->pixelDelta().y()*4.;if(delta==0)return;if(panorama_){fov_=hdr::panorama::clampFov(fov_*std::pow(1.0015,-delta));emit changed();update();event->accept();return;}fitting_=false;const QPointF offset=event->position()-QPointF(width()/2.,height()/2.);const auto anchor=center_+offset/scale_;scale_=std::clamp(scale_*std::pow(1.0015,delta),.0001,32.);center_=anchor-offset/scale_;emit changed();update();event->accept();}
void GpuImageView::mousePressEvent(QMouseEvent *event){if(event->button()==Qt::LeftButton){dragging_=true;lastMouse_=event->position();setCursor(Qt::ClosedHandCursor);event->accept();}}
void GpuImageView::mouseMoveEvent(QMouseEvent *event){if(dragging_){const auto delta=event->position()-lastMouse_;if(panorama_){const double degreesPerPixel=fov_/std::max(1,height());yaw_=hdr::panorama::wrapYaw(yaw_-delta.x()*degreesPerPixel);pitch_=hdr::panorama::clampPitch(pitch_+delta.y()*degreesPerPixel);}else{fitting_=false;center_-=delta/scale_;}emit changed();lastMouse_=event->position();update();event->accept();}}
void GpuImageView::mouseReleaseEvent(QMouseEvent *event){if(event->button()==Qt::LeftButton){dragging_=false;setCursor(Qt::OpenHandCursor);event->accept();}}
}
