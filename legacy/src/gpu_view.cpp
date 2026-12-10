#include "gpu_view.h"
#include "panorama_math.h"
#include "diagnostics.h"
#include <QWheelEvent>
#include <QMouseEvent>
#include <QTimer>
#include <QOpenGLContext>
#include <cmath>
#include <algorithm>
namespace hdr {
namespace {
constexpr qint64 UploadBytesPerCall=8LL*1024*1024;
constexpr qint64 UploadBytesPerPaint=32LL*1024*1024;
constexpr qint64 UploadMsPerPaint=6;
}
GpuImageView::GpuImageView(QWidget *parent):QOpenGLWidget(parent){setObjectName("previewGpuView");setMinimumSize(200,150);setCursor(Qt::OpenHandCursor);}
GpuImageView::~GpuImageView() {
    if(auto *gl=context())disconnect(gl,&QOpenGLContext::aboutToBeDestroyed,this,&GpuImageView::cleanupGL);
    cleanupGL();
}
void GpuImageView::cleanupGL() {
    if(auto *gl=context(); gl&&program_) {
        makeCurrent();
        if(QOpenGLContext::currentContext()==gl) {
            releaseTextures();
            glDeleteFramebuffers(1,&mipFramebuffer_);
            glDeleteVertexArrays(1,&vao_);
            program_.reset();
            reduction_.reset();
            doneCurrent();
        }
    }
    program_.reset();
    reduction_.reset();
    vao_=mipFramebuffer_=texture_=tailTexture_=0;
    uploadLayer_=-1;
    building_=ready_=false;
    dirty_=bool(image_);
}
void GpuImageView::setImage(std::shared_ptr<FloatImage> image){
    image_=std::move(image);dirty_=true;uploadLayer_=-1;building_=false;
    if(!image_&&ready_&&isValid()){
        // Release the previous large allocation even when the fallback hides this widget.
        makeCurrent();
        if(QOpenGLContext::currentContext()==context()){releaseTextures();doneCurrent();dirty_=false;}
    }
    if(image_&&image_->width>0&&image_->height>0){center_=QPointF(image_->width/2.,image_->height/2.);scale_=std::min(double(width())/image_->width,double(height())/image_->height);}fitting_=true;resetPanorama();update();
}
void GpuImageView::setPanorama(bool enabled){if(panorama_==enabled)return;panorama_=enabled;dragging_=false;setCursor(Qt::OpenHandCursor);emit changed();update();}
void GpuImageView::resetPanorama(){yaw_=pitch_=0;fov_=hdr::panorama::defaultFov;emit changed();update();}
void GpuImageView::setDisplay(double exposure,bool reinhard){exposure_=exposure;reinhard_=reinhard;update();}
void GpuImageView::fit(){if(panorama_){resetPanorama();return;}fitting_=true;if(image_)scale_=std::min(double(width())/image_->width,double(height())/image_->height);if(image_)center_=QPointF(image_->width/2.,image_->height/2.);emit changed();update();}
void GpuImageView::one(){if(panorama_)return;fitting_=false;scale_=1./devicePixelRatioF();emit changed();update();}
void GpuImageView::fail(const QString &reason){if(broken_)return;broken_=true;if(ready_&&QOpenGLContext::currentContext()==context())releaseTextures();QTimer::singleShot(0,this,[this,reason]{emit failed(reason);});}
void GpuImageView::initializeGL(){
    if(!initializeOpenGLFunctions()){fail("OpenGL 3.3 不可用");return;}
    connect(context(),&QOpenGLContext::aboutToBeDestroyed,this,&GpuImageView::cleanupGL,Qt::DirectConnection);
    program_=std::make_unique<QOpenGLShaderProgram>();
    reduction_=std::make_unique<QOpenGLShaderProgram>();
    const char *vertex=R"(#version 330 core
void main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.0-1.0,0,1);})";
    const char *fragment=R"(#version 330 core
uniform sampler2DArray sourceImage;uniform sampler2D tailImage;uniform int tileLastLevel;uniform int lastLevel;uniform ivec2 tileSize;uniform vec2 viewportSize;uniform vec2 imageSize;uniform vec2 center;uniform float zoom;uniform float exposure;uniform bool reinhard;uniform bool hasImage;uniform bool panoramaMode;uniform vec3 camera;
out vec4 color;
vec3 srgb(vec3 x){return mix(1.055*pow(x,vec3(1.0/2.4))-.055,12.92*x,lessThanEqual(x,vec3(.0031308)));}
ivec2 levelSize(int level){return max(ivec2(1),(ivec2(imageSize)+ivec2((1<<level)-1))>>level);}
vec4 premultAt(ivec2 p,int level){
ivec2 extent=levelSize(level);
if(panoramaMode)p.x=((p.x%extent.x)+extent.x)%extent.x;
p=clamp(p,ivec2(0),extent-ivec2(1));
vec4 t;
if(level<=tileLastLevel){ivec2 tileExtent=max(ivec2(1),tileSize>>level);int columns=(extent.x+tileExtent.x-1)/tileExtent.x;ivec2 tile=p/tileExtent;t=texelFetch(sourceImage,ivec3(p%tileExtent,tile.y*columns+tile.x),level);}
else t=texelFetch(tailImage,p,level-tileLastLevel-1);
return level==0?vec4(t.rgb*t.a,t.a):t;
}
float cellCenter(int i,int count,float span,float length,bool wrap){
float last=(float(count-1)*span+length)*.5;
if(wrap&&i<0)return last-length;
if(wrap&&i>=count)return span*.5+length;
return i==count-1?last:(float(i)+.5)*span;
}
void axisFilter(float p,int length,int level,bool wrap,out int lo,out float blend){
float span=exp2(float(level));int count=(length+(1<<level)-1)>>level;
if(count<=1){lo=0;blend=0.0;return;}
if(wrap)p=mod(p,float(length));
lo=int(floor(p/span-.5));float last=(float(count-1)*span+float(length))*.5;
if(p>=last)lo=count-1;else lo=min(lo,count-2);
float a=cellCenter(lo,count,span,float(length),wrap),b=cellCenter(lo+1,count,span,float(length),wrap);
blend=clamp((p-a)/(b-a),0.0,1.0);
}
vec4 bilinear(vec2 pixel,int level){
ivec2 lo;vec2 f;axisFilter(pixel.x,int(imageSize.x),level,panoramaMode,lo.x,f.x);axisFilter(pixel.y,int(imageSize.y),level,false,lo.y,f.y);
return mix(mix(premultAt(lo,level),premultAt(lo+ivec2(1,0),level),f.x),mix(premultAt(lo+ivec2(0,1),level),premultAt(lo+ivec2(1,1),level),f.x),f.y);
}
vec4 filtered(vec2 pixel){
vec2 dx=dFdx(pixel),dy=dFdy(pixel);
// atan wraps at the panorama seam; unwrap finite pixel differences before LOD.
if(panoramaMode){dx.x-=round(dx.x/imageSize.x)*imageSize.x;dy.x-=round(dy.x/imageSize.x)*imageSize.x;}
float lx=length(dx),ly=length(dy);vec2 major=lx>=ly?dx:dy;
float longest=max(lx,ly),shortest=min(lx,ly);
// Bounded anisotropic integration keeps latitude detail near panorama poles.
// At most 16 taps; beyond that anisotropy the mip still bounds aliasing/work.
float footprint=max(1.0,max(shortest,longest/16.0));
int taps=int(clamp(ceil(longest/footprint),1.0,16.0));
float lod=clamp(log2(footprint),0.0,float(lastLevel));int low=int(floor(lod));vec4 c=vec4(0);
for(int i=0;i<16;++i){if(i>=taps)break;vec2 location=pixel+major*((float(i)+.5)/float(taps)-.5);
c+=mix(bilinear(location,low),bilinear(location,min(low+1,lastLevel)),fract(lod))/float(taps);}
return vec4(c.a>0.0?c.rgb/c.a:vec3(0),c.a);
}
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
    if(!program_->addShaderFromSourceCode(QOpenGLShader::Vertex,vertex)||!program_->addShaderFromSourceCode(QOpenGLShader::Fragment,fragment)||!program_->link()){fail("GPU 显示着色器初始化失败");return;}
    const char *reduceFragment=R"(#version 330 core
uniform sampler2DArray sourceImage;uniform sampler2D tailImage;
uniform ivec2 imageSize;uniform ivec2 tileSize;uniform int sourceLevel;uniform int tileLastLevel;uniform int outputLayer;
out vec4 color;
ivec2 extent(int level){return max(ivec2(1),(imageSize+ivec2((1<<level)-1))>>level);}
vec4 source(ivec2 p){
if(sourceLevel>tileLastLevel)return texelFetch(tailImage,p,sourceLevel-tileLastLevel-1);
ivec2 size=max(ivec2(1),tileSize>>sourceLevel);int columns=(extent(sourceLevel).x+size.x-1)/size.x;ivec2 tile=p/size;
vec4 t=texelFetch(sourceImage,ivec3(p%size,tile.y*columns+tile.x),sourceLevel);
return sourceLevel==0?vec4(t.rgb*t.a,t.a):t;
}
void main(){
int level=sourceLevel+1;ivec2 outputSize=extent(level);ivec2 cell=ivec2(gl_FragCoord.xy);
if(level<=tileLastLevel){ivec2 size=max(ivec2(1),tileSize>>level);int columns=(outputSize.x+size.x-1)/size.x;cell+=ivec2(outputLayer%columns,outputLayer/columns)*size;}
cell=clamp(cell,ivec2(0),outputSize-ivec2(1));ivec2 first=cell*2;vec4 average=vec4(0);float total=0.0;
for(int y=0;y<2;++y)for(int x=0;x<2;++x){ivec2 p=first+ivec2(x,y);if(any(greaterThanEqual(p,extent(sourceLevel))))continue;
// Edge cells can cover fewer original pixels. Keep their true area, including
// odd image dimensions, rather than averaging duplicated padding into the mip.
ivec2 coverage=min(ivec2(1<<sourceLevel),imageSize-(p<<sourceLevel));float weight=float(coverage.x)*float(coverage.y);total+=weight;average=mix(average,source(p),weight/total);}
color=average;
})";
    if(!reduction_->addShaderFromSourceCode(QOpenGLShader::Vertex,vertex)||!reduction_->addShaderFromSourceCode(QOpenGLShader::Fragment,reduceFragment)||!reduction_->link()){fail("GPU 缩小滤波着色器初始化失败");return;}
    glGenVertexArrays(1,&vao_);glGenFramebuffers(1,&mipFramebuffer_);ready_=true;
}

bool GpuImageView::prepareTextures() {
    releaseTextures();
    const qint64 pixels=qint64(image_->width)*image_->height;
    if(image_->width<=0||image_->height<=0||image_->width>65536||image_->height>65536||
       pixels>1073741824LL||image_->pixels.size()!=pixels*4) {
        fail("完整原图超出纹理上限或像素数据不完整");
        return false;
    }
    GLint limit=0,maxLayers=0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);
    glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS,&maxLayers);
    if(limit<=0){fail("无法读取 GPU 纹理上限");return false;}

    // Tiling only changes storage. Zoom and pan keep using the original pixels.
    const auto tileExtent=[limit](int size){
        int power=1;
        while(power<2048&&power<size&&power<=limit/2)power*=2;
        return power;
    };
    tileWidth_=tileExtent(image_->width);
    tileHeight_=tileExtent(image_->height);
    tileLastLevel_=int(std::log2(std::max(tileWidth_,tileHeight_)));
    lastLevel_=0;
    while((1<<lastLevel_)<std::max(image_->width,image_->height))++lastLevel_;
    tileColumns_=(image_->width+tileWidth_-1)/tileWidth_;
    textureLayers_=tileColumns_*((image_->height+tileHeight_-1)/tileHeight_);
    if(textureLayers_>maxLayers){
        fail(QString("完整原图需要 %1 层，超出 GPU 纹理上限 %2 层").arg(textureLayers_).arg(maxLayers));
        return false;
    }

    const auto configure=[this](GLenum target,int maxLevel) {
        glTexParameteri(target,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(target,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(target,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(target,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexParameteri(target,GL_TEXTURE_BASE_LEVEL,0);
        glTexParameteri(target,GL_TEXTURE_MAX_LEVEL,maxLevel);
    };
    glActiveTexture(GL_TEXTURE0);
    glGenTextures(1,&texture_);
    glBindTexture(GL_TEXTURE_2D_ARRAY,texture_);
    configure(GL_TEXTURE_2D_ARRAY,tileLastLevel_);
    for(int level=0;level<=tileLastLevel_;++level) {
        glTexImage3D(GL_TEXTURE_2D_ARRAY,level,GL_RGBA32F,
                     std::max(1,tileWidth_>>level),std::max(1,tileHeight_>>level),
                     textureLayers_,0,GL_RGBA,GL_FLOAT,nullptr);
        if(glGetError()!=GL_NO_ERROR){fail("GPU 原图纹理内存不足");return false;}
    }

    glActiveTexture(GL_TEXTURE1);
    glGenTextures(1,&tailTexture_);
    glBindTexture(GL_TEXTURE_2D,tailTexture_);
    const int tailStart=tileLastLevel_+1;
    const auto padded=[](int size){
        int power=1;
        while(power<size)power*=2;
        return power;
    };
    const int tailWidth=padded((image_->width+(1<<tailStart)-1)>>tailStart),
              tailHeight=padded((image_->height+(1<<tailStart)-1)>>tailStart);
    const int tailLast=std::max(0,lastLevel_-tailStart);
    configure(GL_TEXTURE_2D,tailLast);
    for(int level=0;level<=tailLast;++level)
        glTexImage2D(GL_TEXTURE_2D,level,GL_RGBA32F,std::max(1,tailWidth>>level),std::max(1,tailHeight>>level),
                     0,GL_RGBA,GL_FLOAT,nullptr);
    glActiveTexture(GL_TEXTURE0);
    if(glGetError()!=GL_NO_ERROR){fail("GPU 原图纹理内存不足");return false;}
    uploadLayer_=uploadRow_=0;
    uploadNs_=0;
    return true;
}

bool GpuImageView::uploadRows(const QElapsedTimer &paintTime) {
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY,texture_);
    GLint previousRowLength=0;
    glGetIntegerv(GL_UNPACK_ROW_LENGTH,&previousRowLength);
    glPixelStorei(GL_UNPACK_ROW_LENGTH,image_->width);
    qint64 submitted=0;
    while(uploadLayer_<textureLayers_ && (submitted==0||!paintTime.hasExpired(UploadMsPerPaint))) {
        const int x=(uploadLayer_%tileColumns_)*tileWidth_;
        const int y=(uploadLayer_/tileColumns_)*tileHeight_;
        const int width=std::min(tileWidth_,image_->width-x);
        const int remaining=std::min(tileHeight_,image_->height-y)-uploadRow_;
        const qint64 rowBytes=qint64(width)*4*sizeof(float);
        const int rows=std::min(remaining,int(std::min(UploadBytesPerCall,UploadBytesPerPaint-submitted)/rowBytes));
        if(rows==0)break;
        const auto *pixels=image_->pixels.constData()+(qint64(y+uploadRow_)*image_->width+x)*4;
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY,0,0,uploadRow_,uploadLayer_,width,rows,1,GL_RGBA,GL_FLOAT,pixels);
        submitted+=rows*rowBytes;
        uploadRow_+=rows;
        if(uploadRow_==std::min(tileHeight_,image_->height-y)){
            ++uploadLayer_;
            uploadRow_=0;
        }
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH,previousRowLength);
    if(glGetError()!=GL_NO_ERROR){fail("无法上传完整原图到 GPU");return false;}
    if(uploadLayer_==textureLayers_){
        uploadLayer_=-1;
        ++uploads_;
        buildLevel_=1;
        buildLayer_=0;
        building_=lastLevel_>0;
    }
    return true;
}

void GpuImageView::paintGL() {
    if(!ready_||broken_)return;
    QElapsedTimer paintTime;
    paintTime.start();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_FRAMEBUFFER_SRGB);
    const bool preparing=dirty_;
    if(preparing){
        dirty_=false;
        while(glGetError()!=GL_NO_ERROR){}
        if(image_){if(!prepareTextures())return;}
        else releaseTextures();
    }
    const bool uploading=uploadLayer_>=0;
    if(uploading){
        // An allocation can consume the first frame's entire budget.
        if((!preparing||!paintTime.hasExpired(UploadMsPerPaint))&&!uploadRows(paintTime))return;
        uploadNs_+=paintTime.nsecsElapsed();
        if(uploadLayer_<0)
            Diagnostics::record(QString("原图 GPU 纹理准备与上传提交 %1×%2：%3 ms（不含 GPU 完成等待）")
                                .arg(image_->width).arg(image_->height).arg(uploadNs_/1000000));
    }
    if(building_&&(!uploading||!paintTime.hasExpired(UploadMsPerPaint))&&!buildMipmaps())return;
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D_ARRAY,texture_);
    glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,tailTexture_);glActiveTexture(GL_TEXTURE0);
    const float dpr=float(devicePixelRatioF());
    const bool busy=renderBusy(),presenting=bool(image_)&&!busy;
    program_->bind();
    program_->setUniformValue("tailImage",1);
    program_->setUniformValue("tileLastLevel",tileLastLevel_);
    program_->setUniformValue("lastLevel",lastLevel_);
    program_->setUniformValue("sourceImage",0);
    glUniform2i(program_->uniformLocation("tileSize"),tileWidth_,tileHeight_);
    program_->setUniformValue("viewportSize",QVector2D(width()*dpr,height()*dpr));
    program_->setUniformValue("imageSize",QVector2D(image_?image_->width:1,image_?image_->height:1));
    program_->setUniformValue("center",QVector2D(center_));
    program_->setUniformValue("zoom",float(scale_)*dpr);
    program_->setUniformValue("exposure",float(exposure_));
    program_->setUniformValue("reinhard",reinhard_);
    program_->setUniformValue("hasImage",presenting);
    program_->setUniformValue("panoramaMode",panorama_);
    program_->setUniformValue("camera",QVector3D(float(yaw_),float(pitch_),float(fov_)));
    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES,0,3);
    program_->release();
    if(presenting)emit presented();
    if(busy)update();
}
void GpuImageView::releaseTextures(){
    // A framebuffer attachment otherwise retains a deleted texture allocation.
    if(mipFramebuffer_){GLint previous=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&previous);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,mipFramebuffer_);glFramebufferTexture(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,0,0);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,GLuint(previous));}
    glDeleteTextures(1,&texture_);glDeleteTextures(1,&tailTexture_);texture_=tailTexture_=0;uploadLayer_=-1;building_=false;
}
bool GpuImageView::buildMipmaps(){
    // Bounded command submission per paint lets image changes / cancellation
    // discard an unfinished chain between frames without CPU image copies.
    constexpr int passBudget=16;
    constexpr qint64 pixelBudget=4*1024*1024; qint64 submitted=0;
    const bool scissor=glIsEnabled(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER,mipFramebuffer_);glBindVertexArray(vao_);
    glDisable(GL_SCISSOR_TEST);reduction_->bind();reduction_->setUniformValue("sourceImage",0);reduction_->setUniformValue("tailImage",1);
    glUniform2i(reduction_->uniformLocation("imageSize"),image_->width,image_->height);
    glUniform2i(reduction_->uniformLocation("tileSize"),tileWidth_,tileHeight_);reduction_->setUniformValue("tileLastLevel",tileLastLevel_);
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D_ARRAY,texture_);glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,tailTexture_);
    bool valid=true;
    for(int pass=0;pass<passBudget&&buildLevel_<=lastLevel_;++pass){
        const int level=buildLevel_,divisor=1<<level;
        const int width=(image_->width+divisor-1)/divisor,height=(image_->height+divisor-1)/divisor;
        const bool tiled=level<=tileLastLevel_;
        const int w=tiled?std::max(1,tileWidth_>>level):width,h=tiled?std::max(1,tileHeight_>>level):height;
        const int columns=(width+w-1)/w,layers=tiled?columns*((height+h-1)/h):1;
        if(pass>0&&submitted+qint64(w)*h>pixelBudget)break;
        submitted+=qint64(w)*h;
        // Restrict sampling to completed levels. The render target is excluded
        // from the sampled mip range, avoiding framebuffer texture feedback.
        glActiveTexture(GL_TEXTURE0);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAX_LEVEL,std::min(level-1,tileLastLevel_));
        glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,tailTexture_);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,std::max(0,level-tileLastLevel_-2));
        // The first tail pass writes level 0. Unbind that sampler completely;
        // its uniform branch reads only the array, so no attached target can
        // be reached even on drivers conservative about texture feedback.
        if(level<=tileLastLevel_+1)glBindTexture(GL_TEXTURE_2D,0);
        if(tiled)glFramebufferTextureLayer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,texture_,level,buildLayer_);
        else glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tailTexture_,level-tileLastLevel_-1);
        glDrawBuffer(GL_COLOR_ATTACHMENT0);glViewport(0,0,w,h);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){valid=false;break;}
        reduction_->setUniformValue("sourceLevel",level-1);reduction_->setUniformValue("outputLayer",buildLayer_);glDrawArrays(GL_TRIANGLES,0,3);
        if(glGetError()!=GL_NO_ERROR){valid=false;break;}
        if(++buildLayer_>=layers){buildLayer_=0;++buildLevel_;}
    }
    reduction_->release();if(scissor)glEnable(GL_SCISSOR_TEST);glBindFramebuffer(GL_FRAMEBUFFER,defaultFramebufferObject());
    const auto dpr=devicePixelRatioF();glViewport(0,0,qRound(width()*dpr),qRound(height()*dpr));
    glActiveTexture(GL_TEXTURE0);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAX_LEVEL,tileLastLevel_);
    glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,tailTexture_);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,std::max(0,lastLevel_-tileLastLevel_-1));glActiveTexture(GL_TEXTURE0);
    if(!valid){releaseTextures();fail("GPU 缩小滤波纹理生成失败，已停止 GPU 显示");return false;}
    building_=buildLevel_<=lastLevel_;return true;
}
void GpuImageView::resizeGL(int,int){if(!panorama_&&fitting_)fit();}
void GpuImageView::wheelEvent(QWheelEvent *event){const double delta=event->angleDelta().y()?event->angleDelta().y():event->pixelDelta().y()*4.;if(delta==0)return;if(panorama_){fov_=hdr::panorama::clampFov(fov_*std::pow(1.0015,-delta));emit changed();update();event->accept();return;}fitting_=false;const QPointF offset=event->position()-QPointF(width()/2.,height()/2.);const auto anchor=center_+offset/scale_;scale_=std::clamp(scale_*std::pow(1.0015,delta),.0001,32.);center_=anchor-offset/scale_;emit changed();update();event->accept();}
void GpuImageView::mousePressEvent(QMouseEvent *event){if(event->button()==Qt::LeftButton){dragging_=true;lastMouse_=event->position();setCursor(Qt::ClosedHandCursor);event->accept();}}
void GpuImageView::mouseMoveEvent(QMouseEvent *event){if(dragging_){const auto delta=event->position()-lastMouse_;if(panorama_){const double degreesPerPixel=fov_/std::max(1,height());yaw_=hdr::panorama::wrapYaw(yaw_-delta.x()*degreesPerPixel);pitch_=hdr::panorama::clampPitch(pitch_+delta.y()*degreesPerPixel);}else{fitting_=false;center_-=delta/scale_;}emit changed();lastMouse_=event->position();update();event->accept();}}
void GpuImageView::mouseReleaseEvent(QMouseEvent *event){if(event->button()==Qt::LeftButton){dragging_=false;setCursor(Qt::OpenHandCursor);event->accept();}}
}
