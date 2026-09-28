#pragma once
#include "types.h"
#include <QObject>
#include <QSqlDatabase>
#include <QStringList>
namespace hdr {
class Catalog : public QObject {
    Q_OBJECT
public:
    explicit Catalog(const QString &directory, QObject *parent = nullptr);
    ~Catalog();
    bool open();
    QString error() const { return error_; }
    QString directory() const { return directory_; }
    QStringList roots() const;
    QStringList exclusions() const;
    void addRoot(const QString &path);
    void removeRoot(const QString &path);
    void setExclusions(const QStringList &paths);
    Entries entries() const;
    void upsert(const Entries &entries);
    void decoded(const DecodeResult &result);
    void setStatus(const QString &path, const QString &status, const QString &error);
    void setStatuses(const QStringList &paths, const QString &status, const QString &error);
    void setFavorites(const Entries &entries, bool value);
    void removeFile(const QString &path);
    bool backupFavorites();
    void invalidateCache();
    QStringList recentPaths() const { return recent_; }
    void recordPreview(const QString &path);
    void clearRecent();
signals:
    void changed();
    void failure(const QString &message);
private:
    bool execute(const QString &sql);
    void prune();
    QSqlDatabase db_;
    QString directory_, error_, connection_;
    QJsonObject favorites_;
    QStringList recent_;
    bool saveRecent(const QStringList &paths);
};
}
