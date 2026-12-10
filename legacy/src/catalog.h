#pragma once
#include "types.h"
#include <QObject>
#include <QSqlDatabase>
#include <QStringList>
#include <QHash>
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
    QString displayPath(const QString &path) const { return pathLabels_.value(path, path); }
    void addRoot(const QString &path);
    void removeRoot(const QString &path);
    void setExclusions(const QStringList &paths);
    Entries entries() const;
    void upsert(const Entries &entries);
    // Call on the catalog thread. Applies only existing rows matching the snapshot.
    bool refreshEntries(const Entries &expected, const Entries &refreshed, Entries *applied);
    void decoded(const DecodeResult &result);
    void setStatus(const QString &path, const QString &status, const QString &error);
    void setStatuses(const QStringList &paths, const QString &status, const QString &error);
    void setFavorites(const Entries &entries, bool value);
    void removeFile(const QString &path);
    // Removes index rows only; independent favorites and recent history survive.
    bool removeFiles(const QStringList &paths);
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
    bool savePathLabels(const QString &path, QHash<QString, QString> &pending);
    QHash<QString, QString> pathLabels_;
    bool prune();
    QSqlDatabase db_;
    QString directory_, error_, connection_;
    QJsonObject favorites_;
    QStringList recent_;
    bool saveRecent(const QStringList &paths);
};
}
