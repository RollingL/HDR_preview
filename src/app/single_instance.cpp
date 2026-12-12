#include "single_instance.h"
#include <QCryptographicHash>
#include <QDir>
#include <QLocalSocket>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace hdr {

namespace {

// One name per data folder, however the path to it is spelled.
QString serverNameFor(const QString &dataDirectory)
{
    QString path = QDir(dataDirectory).canonicalPath();
    if (path.isEmpty())
        path = QDir(dataDirectory).absolutePath();
    const QByteArray hash = QCryptographicHash::hash(path.toLower().toUtf8(), QCryptographicHash::Sha1).toHex();
    return "HDRShelf-" + QString::fromLatin1(hash.left(20));
}

} // namespace

SingleInstance::SingleInstance(const QString &dataDirectory, QObject *parent)
    : QObject(parent), lock_((QDir().mkpath(dataDirectory), QDir(dataDirectory).filePath("instance.lock"))),
      serverName_(serverNameFor(dataDirectory))
{
    // Never taken over by age: the lock is held for as long as the window is
    // open. A lock left by a crashed process is still recognised, by its
    // process number, and replaced.
    lock_.setStaleLockTime(0);
    connect(&server_, &QLocalServer::newConnection, this, &SingleInstance::answer);
}

SingleInstance::Result SingleInstance::acquire(int waitMilliseconds)
{
    if (!lock_.tryLock(waitMilliseconds))
        return lock_.error() == QLockFile::LockFailedError ? Result::Taken : Result::Unavailable;
    // A socket file left by a crashed owner would block the name (not on Windows).
    QLocalServer::removeServer(serverName_);
    server_.setSocketOptions(QLocalServer::UserAccessOption);
    server_.listen(serverName_); // Without it later starts cannot reach us, but they still stay out.
    return Result::Acquired;
}

bool SingleInstance::notifyOwner(const QString &file, int timeoutMilliseconds) const
{
#ifdef Q_OS_WIN
    // Windows lets only the program the user just started bring a window to
    // the front; this passes that right on to the owner.
    AllowSetForegroundWindow(ASFW_ANY);
#endif
    QLocalSocket socket;
    socket.connectToServer(serverName_);
    if (!socket.waitForConnected(timeoutMilliseconds))
        return false;
    socket.write(file.toUtf8() + '\n');
    if (!socket.waitForBytesWritten(timeoutMilliseconds))
        return false;
    // The owner answers once it has taken the request.
    return socket.waitForReadyRead(timeoutMilliseconds) && socket.readAll().startsWith("ok");
}

void SingleInstance::answer()
{
    while (QLocalSocket *socket = server_.nextPendingConnection()) {
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QLocalSocket::readyRead, this, [this, socket] {
            if (!socket->canReadLine())
                return;
            const QString file = QString::fromUtf8(socket->readLine()).trimmed();
            socket->write("ok\n");
            socket->flush();
            emit activated(file);
        });
    }
}

} // namespace hdr
