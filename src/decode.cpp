#include "decode.h"
#include "diagnostics.h"
#include "cache_store.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QSaveFile>
#include <QtConcurrent>
namespace hdr {
namespace {
DecodeResult checkedSourceVersion(DecodeResult result, const Cancel &canceled) {
    if (!canceled->load() && fileVersion(result.path) != result.version) {
        result.code = "changed";
        result.error = "文件已变化，请刷新";
        result.image.reset();
    }
    return result;
}
}
DecodeService::DecodeService(const QString &cache,QObject *p):QObject(p),cache_(cache) {
    connect(&reader_,&QFutureWatcher<DecodeResult>::finished,this,[this]{
        if(!reading_ || !active_.id) return;
        auto result=reader_.result(); reading_=false; deliver(std::move(result));
    });
    connect(&maintenance_,&QFutureWatcher<void>::finished,this,[this]{
        maintenanceBusy_=false;
        if(pendingTrimLimit_<0)return;
        const auto limit=pendingTrimLimit_;pendingTrimLimit_=-1;trimCache(limit);
    });
    QDir().mkpath(cache_); timeout_.setSingleShot(true); timeout_.setInterval(90000);
    connect(&process_,&QProcess::started,this,[this]{emit started(active_.id);});
    connect(&process_,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,&DecodeService::complete);
    connect(&process_,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){ if(e==QProcess::FailedToStart) complete(-1,QProcess::CrashExit); });
    connect(&timeout_,&QTimer::timeout,this,[this]{timedOut_=true;process_.kill();});
}
DecodeService::~DecodeService() { disconnect(&reader_,nullptr,this,nullptr); disconnect(&maintenance_,nullptr,this,nullptr); disconnect(&process_,nullptr,this,nullptr); cancelAll(); process_.waitForFinished(3000); reader_.waitForFinished(); maintenance_.waitForFinished(); releaseJob(); }
void DecodeService::releaseJob() {
    if(temp_&&temp_->isValid()) {
        const QFileInfo file(temp_->path()+".worker.lock");QLockFile lock(file.filePath());lock.setStaleLockTime(0);
        // A killed worker cannot unlink its lock. Reclaim it only after the process has exited.
        const bool idle=process_.state()==QProcess::NotRunning&&!file.isSymLink()&&!file.isJunction()&&
            (!file.exists()||(file.isFile()&&lock.tryLock(0)));
        if(!idle)temp_->setAutoRemove(false);
        temp_.reset();
    }
    temp_.reset();jobOwner_.reset();
}
void DecodeService::setWorkerTimeout(int milliseconds) { if(milliseconds>0 && !active_.id) timeout_.setInterval(milliseconds); }
void DecodeService::setCacheDirectory(const QString &directory) {
    cancelAll();
    // Existing maintenance captures its original root. A pending clear of that
    // root must never become a clear of the newly selected destination.
    if(cache_!=directory)pendingTrimLimit_=-1;
    cache_=directory;QDir().mkpath(cache_);
}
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
quint64 DecodeService::requestFull(const Entry &e) {
    cancelPreview(); Job j{++serial_,e,true,{},true}; queue_.prepend(j);
    QTimer::singleShot(0,this,&DecodeService::startNext); return j.id;
}
void DecodeService::cancelPreview() {
    for(int i=queue_.size()-1;i>=0;--i) if(queue_[i].preview) queue_.removeAt(i);
    if(active_.id && active_.preview) { canceled_=true; if(readCanceled_) *readCanceled_=true; process_.kill(); }
}
void DecodeService::cancelAll() { queue_.clear(); if(active_.id){canceled_=true;if(readCanceled_) *readCanceled_=true;process_.kill();} }
void DecodeService::startNext() {
    if(active_.id || queue_.isEmpty()) return;
    active_=queue_.dequeue(); canceled_=false; timedOut_=false;
    readCanceled_=std::make_shared<std::atomic_bool>(false);
    const auto cacheError=[this](const QString &detail) {
        DecodeResult r;r.id=active_.id;r.path=active_.entry.path;r.version=active_.entry.version;r.preview=active_.preview;
        r.cacheKey=cacheKey(r.path,r.version);r.code="cache_io";r.error="无法创建解码临时文件，请检查缓存位置及可用空间："+detail;verifySource(std::move(r));
    };
    const auto work=QDir(cache_).absoluteFilePath("../work");
    if(!QDir().mkpath(cache_)||!QDir().mkpath(work)){cacheError(work);return;}
    temp_=std::make_unique<QTemporaryDir>(work+"/job-XXXXXX");
    if(!temp_->isValid()){cacheError(temp_->errorString());return;}
    const auto lockPath=temp_->path()+".owner.lock";const QFileInfo lock(lockPath);
    if(lock.isSymLink()||lock.isJunction()||(lock.exists()&&!lock.isFile())){cacheError("临时任务锁不安全");return;}
    jobOwner_=std::make_unique<QLockFile>(lockPath);jobOwner_->setStaleLockTime(0);
    if(!jobOwner_->tryLock(0)){cacheError("无法锁定临时任务");return;}
    QJsonObject req{{"managedJob",true},{"path",active_.entry.path},{"version",active_.entry.version},{"edge",active_.preview?1536:384}};
    req["full"]=active_.full;
    if(!active_.region.isEmpty()) req["region"]=QJsonArray{active_.region.x(),active_.region.y(),active_.region.width(),active_.region.height()};
    QFile file(temp_->filePath("request.json"));
    if(!file.open(QIODevice::WriteOnly)) { cacheError(file.errorString()); return; }
    const auto requestBytes=QJsonDocument(req).toJson();
    if(file.write(requestBytes)!=requestBytes.size()||!file.flush()){const auto error=file.errorString();file.close();cacheError(error);return;}
    file.close();
    process_.setProgram(QCoreApplication::applicationFilePath());
    process_.setArguments({"--decode",file.fileName(),temp_->filePath("response.json")});
    process_.start(); timeout_.start();
}
void DecodeService::complete(int code,QProcess::ExitStatus status) {
    if(!active_.id || reading_) return;
    timeout_.stop();
    DecodeResult r; r.id=active_.id; r.path=active_.entry.path; r.version=active_.entry.version; r.preview=active_.preview; r.cacheKey=cacheKey(r.path,r.version);
    if(!canceled_) {
        QFile f(temp_->filePath("response.json"));
        if(code!=0 || status!=QProcess::NormalExit || !f.open(QIODevice::ReadOnly)) {
            r.code=timedOut_?"timeout":"decoder_crash"; r.error=timedOut_?QString("解码超过 %1 秒；可重试或检查文件").arg(timeout_.interval()/1000.0):QString("独立解码进程未正常完成；其他文件仍可继续处理");
        } else {
            if(f.size()>1024*1024) {f.close();r.code="protocol";r.error="解码响应超过大小限制";verifySource(std::move(r));return;}
            QJsonParseError parseError;
            const auto response=f.readAll();f.close();
            const auto document=QJsonDocument::fromJson(response,&parseError);
            if(parseError.error!=QJsonParseError::NoError || !document.isObject()) {
                r.code="protocol";r.error="解码响应格式无效";verifySource(std::move(r));return;
            }
            auto obj=document.object();
            r.error=obj["error"].toString(); r.code=obj["code"].toString(); r.metadata=obj["metadata"].toObject();
            int w=obj["width"].toInt(),h=obj["height"].toInt();
            if(r.error.isEmpty()) {
                if(active_.full) {
                    const auto timing=obj["timing"].toObject();
                    Diagnostics::record(QString("原图解码 %1×%2：工作进程 %3 ms，读取 %4 ms，颜色处理 %5 ms，临时写入 %6 ms · %7")
                        .arg(w).arg(h).arg(timing["totalMs"].toDouble()).arg(timing["readMs"].toDouble(),0,'f',1)
                        .arg(timing["convertMs"].toDouble(),0,'f',1).arg(timing["writeMs"].toDouble(),0,'f',1).arg(r.path));
                    const auto rawPath=f.fileName()+".float";
                    const auto canceled=readCanceled_;
                    auto area=obj["region"].toArray();
                    const QRect region(area[0].toInt(),area[1].toInt(),area[2].toInt(),area[3].toInt());
                    reading_=true;
                    reader_.setFuture(QtConcurrent::run([r,w,h,rawPath,canceled,region]() mutable {
                        QElapsedTimer readTimer;readTimer.start();
                        try {
                            QFile pixels(rawPath);
                            if(w<=0 || h<=0 || w>65536 || h>65536 || qint64(w)*h>1073741824LL) {
                                r.code="protocol";r.error="完整原图超过尺寸限制";return checkedSourceVersion(std::move(r),canceled);
                            }
                            const qint64 bytes=qint64(w)*h*16;
                            if(!pixels.open(QIODevice::ReadOnly) || pixels.size()!=bytes) {
                                r.code="protocol"; r.error="完整原图数据不完整或超过尺寸限制"; return checkedSourceVersion(std::move(r),canceled);
                            }
                            if(*canceled) return r;
                            r.image=std::make_shared<FloatImage>(); r.image->width=w; r.image->height=h; r.image->region=region;
                            r.image->pixels.resizeForOverwrite(qint64(w)*h*4);
                            qint64 offset=0;
                            while(offset<bytes && !*canceled) {
                                const qint64 size=std::min(16LL*1024*1024,bytes-offset);
                                const auto n=pixels.read(reinterpret_cast<char *>(r.image->pixels.data())+offset,size);
                                if(n<=0) {r.code="io";r.error="读取完整原图临时数据失败";r.image.reset();return checkedSourceVersion(std::move(r),canceled);}
                                offset+=n;
                            }
                            if(*canceled) r.image.reset();
                            else Diagnostics::record(QString("原图数据载入 %1 MiB：%2 ms · %3").arg(bytes/(1024*1024)).arg(readTimer.elapsed()).arg(r.path));
                        } catch(const std::bad_alloc &) {r.code="memory";r.error="内存不足，无法载入完整原图";r.image.reset();}
                        return checkedSourceVersion(std::move(r),canceled);
                    }));
                    return;
                }
                QFile pixels(f.fileName()+".float");
                if(w<=0||h<=0||w>2048||h>2048||!pixels.open(QIODevice::ReadOnly)||pixels.size()!=qint64(w)*h*16) {
                    r.code="protocol"; r.error="解码结果不完整";
                } else {
                    r.image=std::make_shared<FloatImage>(); r.image->width=w; r.image->height=h;
                    auto area=obj["region"].toArray(); r.image->region=QRect(area[0].toInt(),area[1].toInt(),area[2].toInt(),area[3].toInt());
                    r.image->pixels.resizeForOverwrite(qint64(w)*h*4);
                    const qint64 bytes=qint64(w)*h*16;
                    if(pixels.read(reinterpret_cast<char *>(r.image->pixels.data()),bytes)!=bytes) {
                        pixels.close();r.image.reset();r.code="io";r.error="读取预览临时数据失败";verifySource(std::move(r));return;
                    }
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
    }
    verifySource(std::move(r));
}
void DecodeService::verifySource(DecodeResult result) {
    if (canceled_) {
        deliver(std::move(result));
        return;
    }
    reading_ = true;
    reader_.setFuture(QtConcurrent::run(checkedSourceVersion, std::move(result), readCanceled_));
}
void DecodeService::deliver(DecodeResult r) {
    if(!r.error.isEmpty()&&!canceled_)Diagnostics::record("解码失败 ["+r.code+"] "+r.path+" · "+r.error);
    if(!active_.id || active_.id!=r.id) return;
    if(!canceled_) emit ready(r);
    if(!canceled_ && !active_.preview && r.error.isEmpty() && ++completedThumbnails_%64==0) trimCache();
    active_={}; releaseJob(); readCanceled_.reset(); QTimer::singleShot(0,this,&DecodeService::startNext);
}
void DecodeService::clearCache() { cancelAll(); trimCache(0); }
void DecodeService::trimCache(qint64 limit) {
    if(limit<0)return;
    if(maintenanceBusy_){pendingTrimLimit_=pendingTrimLimit_<0?limit:std::min(pendingTrimLimit_,limit);return;}
    const auto root=QDir::cleanPath(QDir(cache_).absoluteFilePath(".."));
    maintenanceBusy_=true;
    maintenance_.setFuture(QtConcurrent::run([root,limit]{CacheStore::trim(root,limit);}));
}
}
