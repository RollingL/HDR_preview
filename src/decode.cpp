#include "decode.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QSaveFile>
namespace hdr {
DecodeService::DecodeService(const QString &cache,QObject *p):QObject(p),cache_(cache) {
    QDir().mkpath(cache_); timeout_.setSingleShot(true); timeout_.setInterval(90000);
    connect(&process_,&QProcess::started,this,[this]{emit started(active_.id);});
    connect(&process_,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,&DecodeService::complete);
    connect(&process_,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){ if(e==QProcess::FailedToStart) complete(-1,QProcess::CrashExit); });
    connect(&timeout_,&QTimer::timeout,this,[this]{timedOut_=true;process_.kill();});
}
DecodeService::~DecodeService() { disconnect(&process_,nullptr,this,nullptr); cancelAll(); process_.waitForFinished(3000); }
QString DecodeService::thumbnailPath(const Entry &e) const { return cache_+'/'+cacheKey(e.path,e.version)+".png"; }
quint64 DecodeService::request(const Entry &e,bool preview,const QRect &region) {
    if(!preview) {
        if(active_.id && !canceled_ && !active_.preview && active_.entry.path==e.path && active_.entry.version==e.version) return active_.id;
        for(const auto &j:queue_) if(!j.preview && j.entry.path==e.path && j.entry.version==e.version) return j.id;
    } else cancelPreview();
    Job j{++serial_,e,preview,region};
    if(preview) queue_.prepend(j); else queue_.enqueue(j);
    QTimer::singleShot(0,this,&DecodeService::startNext); return j.id;
}
void DecodeService::cancelPreview() {
    for(int i=queue_.size()-1;i>=0;--i) if(queue_[i].preview) queue_.removeAt(i);
    if(active_.id && active_.preview) { canceled_=true; process_.kill(); }
}
void DecodeService::cancelAll() { queue_.clear(); if(active_.id){canceled_=true;process_.kill();} }
void DecodeService::startNext() {
    if(active_.id || queue_.isEmpty()) return;
    active_=queue_.dequeue(); canceled_=false; timedOut_=false;
    temp_=std::make_unique<QTemporaryDir>();
    QJsonObject req{{"path",active_.entry.path},{"version",active_.entry.version},{"edge",active_.preview?1536:384}};
    if(!active_.region.isEmpty()) req["region"]=QJsonArray{active_.region.x(),active_.region.y(),active_.region.width(),active_.region.height()};
    QFile file(temp_->filePath("request.json"));
    if(!file.open(QIODevice::WriteOnly)) { complete(-1,QProcess::CrashExit); return; }
    file.write(QJsonDocument(req).toJson()); file.close();
    process_.setProgram(QCoreApplication::applicationFilePath());
    process_.setArguments({"--decode",file.fileName(),temp_->filePath("response.json")});
    process_.start(); timeout_.start();
}
void DecodeService::complete(int code,QProcess::ExitStatus status) {
    if(!active_.id) return;
    timeout_.stop();
    DecodeResult r; r.id=active_.id; r.path=active_.entry.path; r.version=active_.entry.version; r.preview=active_.preview; r.cacheKey=cacheKey(r.path,r.version);
    if(!canceled_) {
        QFile f(temp_->filePath("response.json"));
        if(code!=0 || status!=QProcess::NormalExit || !f.open(QIODevice::ReadOnly)) {
            r.code=timedOut_?"timeout":"decoder_crash"; r.error=timedOut_?"解码超过 90 秒；可重试或检查文件":"独立解码进程未正常完成；其他文件仍可继续处理";
        } else {
            auto obj=QJsonDocument::fromJson(f.readAll()).object();
            r.error=obj["error"].toString(); r.code=obj["code"].toString(); r.metadata=obj["metadata"].toObject();
            int w=obj["width"].toInt(),h=obj["height"].toInt();
            if(r.error.isEmpty()) {
                QFile pixels(f.fileName()+".float");
                if(w<=0||h<=0||w>2048||h>2048||!pixels.open(QIODevice::ReadOnly)||pixels.size()!=qint64(w)*h*16) {
                    r.code="protocol"; r.error="解码结果不完整";
                } else {
                    r.image=std::make_shared<FloatImage>(); r.image->width=w; r.image->height=h;
                    auto area=obj["region"].toArray(); r.image->region=QRect(area[0].toInt(),area[1].toInt(),area[2].toInt(),area[3].toInt());
                    r.image->pixels.resize(qint64(w)*h*4); pixels.read(reinterpret_cast<char *>(r.image->pixels.data()),pixels.size());
                    if(!r.preview) {
                        auto image=toneMap(*r.image,0,true);
                        QSaveFile out(thumbnailPath(active_.entry));
                        if(!out.open(QIODevice::WriteOnly) || !image.save(&out,"PNG") || !out.commit()) {
                            r.code="cache_io"; r.error="无法保存缩略图，请检查缓存位置及可用空间："+out.errorString();
                        }
                        r.image.reset();
                    }
                }
            }
        }
        if(fileVersion(r.path)!=r.version) { r.code="changed";r.error="文件已变化，请刷新";r.image.reset(); }
        emit ready(r);
    }
    active_={}; temp_.reset(); QTimer::singleShot(0,this,&DecodeService::startNext);
}
void DecodeService::clearCache() { cancelAll(); for(const auto &f:QDir(cache_).entryInfoList({"*.png"},QDir::Files)) QFile::remove(f.absoluteFilePath()); }
void DecodeService::trimCache(qint64 limit) {
    auto files=QDir(cache_).entryInfoList({"*.png"},QDir::Files,QDir::Time|QDir::Reversed); qint64 total=0;
    for(const auto &f:files) total+=f.size();
    for(const auto &f:files) { if(total<=limit) break; if(QFile::remove(f.absoluteFilePath())) total-=f.size(); }
}
}
