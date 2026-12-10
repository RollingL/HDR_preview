#include "single_instance.h"
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QThread>
#include <QTimer>
#include <QVariant>
#include <algorithm>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
namespace hdr {
namespace { const QByteArray Activate("activate\n"); }
SingleInstance::SingleInstance(QObject *parent): QObject(parent), server_(std::make_unique<QLocalServer>()) {
    server_->setSocketOptions(QLocalServer::UserAccessOption);
    server_->setMaxPendingConnections(16);
    connect(server_.get(), &QLocalServer::newConnection, this, &SingleInstance::acceptConnections);
}
SingleInstance::~SingleInstance() {
    server_->close();
    if(lock_) lock_->unlock();
}
void SingleInstance::acceptConnections() {
    while(auto *socket=server_->nextPendingConnection()) {
        socket->setReadBufferSize(64);
        auto message=std::make_shared<QByteArray>();
        auto receive=[this,socket,message] {
            if(socket->property("activationHandled").toBool()) return;
            *message+=socket->readAll();
            if(message->contains('\n') || message->size()>=64) {
                socket->setProperty("activationHandled",true);
                if(*message==Activate) { socket->write("ok\n"); emit activationRequested(); }
                // Let the sender close after its write completes. Closing a Windows
                // named pipe here can make waitForBytesWritten report failure even
                // though the activation message has already arrived.

            }
        };
        connect(socket,&QLocalSocket::readyRead,this,receive);
        connect(socket,&QLocalSocket::disconnected,this,[socket,receive]{receive();socket->deleteLater();});
        QTimer::singleShot(2000,socket,[socket]{socket->abort();socket->deleteLater();});
        receive();
    }
}
SingleInstance::Result SingleInstance::start(const QString &dataDirectory) {
    error_.clear();
    if(dataDirectory.isEmpty() || !QDir().mkpath(dataDirectory)) {
        error_=QStringLiteral("无法创建应用数据目录，不能建立单实例锁。"); return Result::Error;
    }
    QString canonical=QFileInfo(dataDirectory).canonicalFilePath();
    if(canonical.isEmpty()) { error_=QStringLiteral("无法确认应用数据目录。"); return Result::Error; }
    canonical=QDir::cleanPath(QDir::fromNativeSeparators(canonical));
#ifdef Q_OS_WIN
    canonical=canonical.toCaseFolded();
#endif
    if(lock_ && lock_->isLocked()) {
        if(canonical==directory_) return Result::Primary;
        error_=QStringLiteral("单实例服务已绑定另一个应用数据目录。"); return Result::Error;
    }
    directory_=canonical;
    lock_=std::make_unique<QLockFile>(directory_+"/.hdrshelf-instance.lock");
    // Never consider a live lock stale merely because it is old. Qt may recover a dead owner.
    lock_->setStaleLockTime(0);
    const auto name="HDRShelf-"+QString::fromLatin1(QCryptographicHash::hash(directory_.toUtf8(),QCryptographicHash::Sha256).toHex().left(40));
    QString communicationError;
    QElapsedTimer elapsed; elapsed.start();
    do {
        if(lock_->tryLock(0)) {
            // Only the exclusive lock owner may remove a socket left behind by a crash.
            QLocalServer::removeServer(name);
            if(!server_->listen(name)) {
                error_=QStringLiteral("无法建立单实例通信：")+server_->errorString(); lock_->unlock(); return Result::Error;
            }
            return Result::Primary;
        }
        if(lock_->error()!=QLockFile::LockFailedError) {
            error_=QStringLiteral("无法锁定应用数据目录，请检查目录权限或磁盘状态。"); return Result::Error;
        }
#ifdef Q_OS_WIN
        qint64 primaryPid=0;QString host,application;
        if(lock_->getLockInfo(&primaryPid,&host,&application) && primaryPid>0 && quint64(primaryPid)<=MAXDWORD)
            AllowSetForegroundWindow(static_cast<DWORD>(primaryPid));
#endif
        QLocalSocket socket;
        socket.connectToServer(name,QIODevice::ReadWrite);
        if(socket.waitForConnected(100)) {
            if(socket.write(Activate)==Activate.size()) {
                // Confirm delivery with the receiver. On Windows a synchronous
                // write may finish before waitForBytesWritten can observe it.
                QByteArray reply;QElapsedTimer responseTime;responseTime.start();
                while(responseTime.elapsed()<500) {
                    reply+=socket.readAll();
                    if(reply=="ok\n") { socket.disconnectFromServer(); return Result::AlreadyRunning; }
                    if(socket.state()==QLocalSocket::UnconnectedState)break;
                    socket.waitForReadyRead(std::max(1,500-int(responseTime.elapsed())));
                }
            }
        }
        communicationError=socket.errorString();
        QThread::msleep(25);
    } while(elapsed.elapsed()<2000);
    error_=QStringLiteral("程序已在运行，但暂时无法激活窗口。请稍候后重试。\n")+communicationError;
    return Result::Error;
}
}
