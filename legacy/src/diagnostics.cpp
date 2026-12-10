#include "diagnostics.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QSaveFile>
#include <QSysInfo>
namespace hdr {
namespace { QMutex mutex;QString logPath;constexpr qint64 Limit=1024*1024; }
Diagnostics::Diagnostics(const QString &directory){
    {QMutexLocker guard(&mutex);QDir().mkpath(directory+"/logs");logPath=directory+"/logs/session.log";}
    previous_=qInstallMessageHandler(&Diagnostics::message);
    record("启动 HDRShelf "+QCoreApplication::applicationVersion()+" · Qt "+qVersion()+" · "+QSysInfo::prettyProductName());
}
Diagnostics::~Diagnostics(){qInstallMessageHandler(previous_);QMutexLocker guard(&mutex);logPath.clear();}
void Diagnostics::message(QtMsgType type,const QMessageLogContext&,const QString &text){
    if(type==QtDebugMsg)return;
    record(QString::number(int(type))+" "+text);
}
void Diagnostics::record(const QString &message){
    QMutexLocker guard(&mutex);if(logPath.isEmpty())return;
    auto line=(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)+" "+message.left(8192)+"\n").toUtf8();
    if(QFileInfo(logPath).size()+line.size()>Limit){
        if(QFile::exists(logPath+".1")&&!QFile::remove(logPath+".1"))return;
        if(QFile::exists(logPath)&&!QFile::rename(logPath,logPath+".1"))return;
    }
    QFile file(logPath);if(file.open(QIODevice::WriteOnly|QIODevice::Append))file.write(line);
}
bool Diagnostics::exportReport(const QString &destination,QString *error){
    QByteArray report=(QString("HDRShelf 诊断报告\n版本：%1\nQt：%2\n系统：%3 / %4\n日志可能包含本地文件路径，请在分享前检查。\n\n")
        .arg(QCoreApplication::applicationVersion(),qVersion(),QSysInfo::prettyProductName(),QSysInfo::currentCpuArchitecture())).toUtf8();
    {QMutexLocker guard(&mutex);
        if(logPath.isEmpty()){if(error)*error="诊断日志尚未初始化";return false;}
        const auto dest=QFileInfo(destination).absoluteFilePath();
        if(dest==QFileInfo(logPath).absoluteFilePath()||dest==QFileInfo(logPath+".1").absoluteFilePath()) {if(error)*error="请选择日志目录以外的导出文件";return false;}
        for(const auto &path:{logPath+".1",logPath}){QFile f(path);if(!f.exists())continue;if(!f.open(QIODevice::ReadOnly)){if(error)*error=f.errorString();return false;}if(f.size()>Limit)f.seek(f.size()-Limit);report+=f.read(Limit);}
    }
    QSaveFile output(destination);if(!output.open(QIODevice::WriteOnly)||output.write(report)!=report.size()||!output.commit()){if(error)*error=output.errorString();return false;}return true;
}
}
