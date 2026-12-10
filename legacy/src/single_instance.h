#pragma once
#include <QObject>
#include <QString>
#include <memory>
class QLocalServer;
class QLockFile;
namespace hdr {
class SingleInstance final : public QObject {
    Q_OBJECT
public:
    enum class Result { Primary, AlreadyRunning, Error };
    explicit SingleInstance(QObject *parent = nullptr);
    ~SingleInstance() override;
    // Call before opening the catalog. Keep this object alive for the application's lifetime.
    Result start(const QString &dataDirectory);
    QString error() const { return error_; }
signals:
    void activationRequested();
private:
    std::unique_ptr<QLockFile> lock_;
    std::unique_ptr<QLocalServer> server_;
    QString error_, directory_;
    void acceptConnections();
};
}
