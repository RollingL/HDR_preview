#include <QThread>
#include "catalog.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QUuid>
#include <QDateTime>
namespace hdr {
Catalog::Catalog(const QString &dir, QObject *p) : QObject(p), directory_(dir), connection_(QUuid::createUuid().toString()) {}
Catalog::~Catalog() { db_.close(); db_ = {}; QSqlDatabase::removeDatabase(connection_); }
bool Catalog::execute(const QString &sql) {
    QSqlQuery q(db_);
    if (q.exec(sql)) return true;
    error_ = q.lastError().text(); emit failure(error_); return false;
}
bool Catalog::open() {
    QDir().mkpath(directory_);
    QFile favorites(directory_ + "/favorites.json");
    if (favorites.exists()) {
        if (!favorites.open(QIODevice::ReadOnly)) {
            error_="无法读取收藏备份，已保留现有数据："+favorites.errorString(); return false;
        }
        QJsonParseError err;
        auto doc = QJsonDocument::fromJson(favorites.readAll(), &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            error_ = "收藏备份损坏，请先保留 favorites.json 并检查内容。"; return false;
        }
        favorites_ = doc.object();
    }
    QFile recent(directory_ + "/recent-previews.json");
    if(recent.exists()) {
        if(!recent.open(QIODevice::ReadOnly)) {error_="无法读取最近预览，已保留现有数据："+recent.errorString();return false;}
        const auto contents=recent.readAll();
        if(recent.error()!=QFileDevice::NoError) {error_="无法读取最近预览，已保留现有数据："+recent.errorString();return false;}
        QJsonParseError error;
        const auto doc=QJsonDocument::fromJson(contents,&error);
        if(error.error!=QJsonParseError::NoError||!doc.isArray()) {error_="最近预览记录损坏，请先保留 recent-previews.json 并检查内容。";return false;}
        for(const auto &value:doc.array()) if(value.isString()&&!value.toString().isEmpty()&&!recent_.contains(value.toString())) {
            recent_<<value.toString();if(recent_.size()>=200)break;
        }
    }
    db_ = QSqlDatabase::addDatabase("QSQLITE", connection_);
    db_.setDatabaseName(directory_ + "/catalog.sqlite");
    if (!db_.open()) { error_ = db_.lastError().text(); return false; }
    QSqlQuery check(db_);
    if (!check.exec("PRAGMA quick_check") || !check.next() || check.value(0).toString() != "ok") {
        error_ = "索引检查失败。请备份数据目录，再移走 catalog.sqlite 及其 -wal/-shm 文件，重启后重新添加目录。收藏备份应保留。";
        return false;
    }
    check.finish();
    QSqlQuery v(db_); v.exec("PRAGMA user_version"); v.next();
    const int schemaVersion = v.value(0).toInt();
    if (schemaVersion > 2) { error_ = "索引由更新版本创建，请使用更新的应用。"; return false; }
    v.finish();
    if (schemaVersion == 1) {
        // VACUUM INTO includes committed WAL contents; never copy only the main DB.
        const auto backup = directory_ + "/catalog-before-v2-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".sqlite";
        QSqlQuery copy(db_); copy.prepare("VACUUM INTO ?"); copy.addBindValue(backup);
        if (!copy.exec()) { error_ = "索引升级前备份失败：" + copy.lastError().text(); return false; }
    }

    bool initialized = execute("PRAGMA journal_mode=WAL") && execute("PRAGMA busy_timeout=5000") &&
      execute("CREATE TABLE IF NOT EXISTS roots(path TEXT PRIMARY KEY)") &&
      execute("CREATE TABLE IF NOT EXISTS exclusions(path TEXT PRIMARY KEY)") &&
      execute("CREATE TABLE IF NOT EXISTS files(id INTEGER PRIMARY KEY,path TEXT UNIQUE NOT NULL,version TEXT,size INTEGER,modified INTEGER,format TEXT,width INTEGER DEFAULT 0,height INTEGER DEFAULT 0,channels INTEGER DEFAULT 0,color TEXT DEFAULT '',status TEXT DEFAULT 'pending',error TEXT DEFAULT '',favorite INTEGER DEFAULT 0,display_path TEXT DEFAULT '')") &&
      execute("CREATE INDEX IF NOT EXISTS files_size ON files(size)");
    if (!initialized) return false;
    if (!db_.transaction()) { error_=db_.lastError().text(); return false; }
    if ((schemaVersion == 1 && !execute("ALTER TABLE files ADD COLUMN display_path TEXT DEFAULT ''")) ||
        !execute("CREATE TABLE IF NOT EXISTS path_labels(path TEXT PRIMARY KEY,display_path TEXT NOT NULL)") ||
        !execute("PRAGMA user_version=2")) { db_.rollback(); return false; }
    if (!db_.commit()) { error_=db_.lastError().text(); return false; }
    QSqlQuery labels(db_); labels.exec("SELECT path,display_path FROM path_labels");
    while(labels.next()) pathLabels_.insert(labels.value(0).toString(),labels.value(1).toString());

    // Startup works from saved path labels even if a mapped library is offline.
    // JSON is the authoritative user-data backup, also across a crash between
    // saving it and committing the derived SQLite favorite flag.
    if (favorites.exists()) {
        if (!db_.transaction() || !execute("UPDATE files SET favorite=0")) return false;
        for (auto it=favorites_.begin(); it!=favorites_.end(); ++it) {
            if (!it.value().toBool()) continue;
            QSqlQuery q(db_); q.prepare("UPDATE files SET favorite=1 WHERE path=?"); q.addBindValue(it.key());
            if (!q.exec()) { db_.rollback(); error_=q.lastError().text(); return false; }
        }
        if (!db_.commit()) { error_=db_.lastError().text(); return false; }
    } else {
        for (const auto &e:entries()) if(e.favorite) favorites_[e.path]=true;
        if (!backupFavorites()) { error_="无法创建收藏备份"; return false; }
    }
    return true;
}
QStringList Catalog::roots() const { QSqlQuery q(db_); q.exec("SELECT path FROM roots ORDER BY path"); QStringList out; while(q.next()) out << q.value(0).toString(); return out; }
QStringList Catalog::exclusions() const { QSqlQuery q(db_); q.exec("SELECT path FROM exclusions ORDER BY path"); QStringList out; while(q.next()) out << q.value(0).toString(); return out; }
bool Catalog::savePathLabels(const QString &path, QHash<QString, QString> &pending) {
    QString display = QDir::cleanPath(QDir::fromNativeSeparators(path));
    QSqlQuery q(db_); q.prepare("INSERT INTO path_labels(path,display_path) VALUES(?,?) ON CONFLICT(path) DO UPDATE SET display_path=excluded.display_path");
    while (!display.isEmpty()) {
        QString key = display;
#ifdef Q_OS_WIN
        key = key.toCaseFolded();
#endif
        if (pending.value(key, pathLabels_.value(key)) != display) {
            q.bindValue(0,key); q.bindValue(1,display);
            if (!q.exec()) { emit failure(q.lastError().text()); return false; }
            pending.insert(key,display);
        }
        const auto parent = QFileInfo(display).path();
        if (parent == display || parent == ".") break;
        display = parent;
    }
    return true;
}
void Catalog::addRoot(const QString &path) {
    QSqlQuery q(db_); q.prepare("INSERT OR IGNORE INTO roots VALUES(?)"); q.addBindValue(normalizedPath(path));
    if (!q.exec()) { emit failure(q.lastError().text()); return; }
    QHash<QString,QString> labels;
    if(savePathLabels(displayPathForFile(path),labels)) pathLabels_.insert(labels);
    emit changed();
}
void Catalog::removeRoot(const QString &path) {
    if(!db_.transaction()) {emit failure(db_.lastError().text());return;}
    QSqlQuery q(db_);q.prepare("DELETE FROM roots WHERE path=?");q.addBindValue(normalizedPath(path));
    if(!q.exec()) {db_.rollback();emit failure(q.lastError().text());return;}
    if(!prune()) {db_.rollback();emit failure(error_);return;}
    if(!db_.commit()) {db_.rollback();emit failure(db_.lastError().text());return;}
    emit changed();
}
void Catalog::setExclusions(const QStringList &paths) {
    if(!db_.transaction()) { emit failure(db_.lastError().text()); return; }
    if(!execute("DELETE FROM exclusions")) { db_.rollback(); return; }
    QSqlQuery q(db_); q.prepare("INSERT OR IGNORE INTO exclusions VALUES(?)");
    QHash<QString,QString> labels;
    for (const auto &p : paths) {
        if(!savePathLabels(displayPathForFile(p),labels)) { db_.rollback(); return; }
        q.bindValue(0,normalizedPath(p));
        if(!q.exec()) { db_.rollback(); emit failure(q.lastError().text()); return; }
    }
    if(!prune()) {db_.rollback();emit failure(error_);return;}
    if(!db_.commit()) { db_.rollback(); emit failure(db_.lastError().text()); return; }
    pathLabels_.insert(labels);
    emit changed();
}
bool Catalog::prune() {
    const auto r = roots(), x = exclusions(); const auto all = entries();
    QSqlQuery q(db_); q.prepare("DELETE FROM files WHERE id=?");
    for (const auto &e : all) {
        bool keep = false; for (const auto &p : r) if (inside(e.path,p)) keep = true;
        for (const auto &p : x) if (inside(e.path,p)) keep = false;
        if(!keep) {
            q.bindValue(0,e.id);
            if(!q.exec()) {error_=q.lastError().text();return false;}
        }
    }
    return true;
}
Entries Catalog::entries() const {
    QSqlQuery q(db_); q.exec("SELECT id,path,version,size,modified,format,width,height,channels,color,status,error,favorite,display_path FROM files");
    Entries out;
    while(q.next()) {
        Entry e; e.id=q.value(0).toLongLong(); e.path=q.value(1).toString(); e.version=q.value(2).toString(); e.size=q.value(3).toLongLong();
        e.modified=q.value(4).toLongLong(); e.format=q.value(5).toString(); e.width=q.value(6).toInt(); e.height=q.value(7).toInt(); e.channels=q.value(8).toInt();
        e.color=q.value(9).toString(); e.status=q.value(10).toString(); e.error=q.value(11).toString(); e.favorite=q.value(12).toBool(); e.displayPath=q.value(13).toString(); out << e;
    }
    return out;
}
void Catalog::upsert(const Entries &list) {
    if(list.isEmpty()) return;
    if (!db_.transaction()) { emit failure(db_.lastError().text()); return; }
    QSqlQuery q(db_);
    q.prepare("INSERT INTO files(path,version,size,modified,format,favorite,display_path) VALUES(?,?,?,?,?,?,?) ON CONFLICT(path) DO UPDATE SET display_path=CASE WHEN excluded.display_path!='' THEN excluded.display_path ELSE files.display_path END,version=excluded.version,size=excluded.size,modified=excluded.modified,format=excluded.format,width=CASE WHEN files.version=excluded.version THEN files.width ELSE 0 END,height=CASE WHEN files.version=excluded.version THEN files.height ELSE 0 END,channels=CASE WHEN files.version=excluded.version THEN files.channels ELSE 0 END,color=CASE WHEN files.version=excluded.version THEN files.color ELSE '' END,status=CASE WHEN files.version=excluded.version AND files.status NOT IN ('offline','missing') THEN files.status ELSE 'pending' END,error=CASE WHEN files.version=excluded.version AND files.status NOT IN ('offline','missing') THEN files.error ELSE '' END");
    QHash<QString,QString> labels;
    for (const auto &e : list) {
        q.bindValue(0,e.path); q.bindValue(1,e.version); q.bindValue(2,e.size); q.bindValue(3,e.modified); q.bindValue(4,e.format); q.bindValue(5,favorites_.value(e.path).toBool()); q.bindValue(6,e.displayPath);
        if(!e.displayPath.isEmpty() && !savePathLabels(e.displayPath,labels)) { db_.rollback(); return; }
        if (!q.exec()) { db_.rollback(); emit failure(q.lastError().text()); return; }
    }
    if (!db_.commit()) { db_.rollback(); emit failure(db_.lastError().text()); return; }
    pathLabels_.insert(labels);
    emit changed();
}
bool Catalog::refreshEntries(const Entries &expected,const Entries &refreshed,Entries *applied) {
    if(applied)applied->clear();
    auto fail=[this](const QString &message){error_=message;emit failure(error_);return false;};
    if(QThread::currentThread()!=thread())return fail("刷新结果必须在图库线程应用");
    if(expected.size()!=refreshed.size())return fail("刷新结果与请求数量不一致");
    for(qsizetype i=0;i<expected.size();++i)if(expected[i].path!=refreshed[i].path)return fail("刷新结果路径与请求不一致");
    if(expected.isEmpty())return true;
    if(!db_.transaction())return fail(db_.lastError().text());
    auto rollback=[&](const QString &message){db_.rollback();return fail(message);};
    QSqlQuery update(db_),read(db_);
    if(!update.prepare("UPDATE files SET display_path=CASE WHEN :display!='' THEN :display ELSE display_path END,"
                       "width=CASE WHEN version=:version THEN width ELSE 0 END,height=CASE WHEN version=:version THEN height ELSE 0 END,"
                       "channels=CASE WHEN version=:version THEN channels ELSE 0 END,color=CASE WHEN version=:version THEN color ELSE '' END,"
                       "version=:version,size=:size,modified=:modified,format=:format,status=:status,error=:error "
                       "WHERE id=:id AND path=:path AND version=:expectedVersion")||
       !read.prepare("SELECT version,size,modified,format,width,height,channels,color,status,error,favorite,display_path FROM files WHERE id=? AND path=?"))
        return rollback(update.lastError().isValid()?update.lastError().text():read.lastError().text());
    Entries committed;QHash<QString,QString> labels;
    for(qsizetype i=0;i<expected.size();++i){
        const auto &before=expected[i];const auto &after=refreshed[i];
        const QString version=(after.status=="missing"||after.status=="offline")?before.version:after.version;
        update.bindValue(":display",after.displayPath);update.bindValue(":version",version);update.bindValue(":size",after.size);
        update.bindValue(":modified",after.modified);update.bindValue(":format",after.format);update.bindValue(":status",after.status);update.bindValue(":error",after.error);
        update.bindValue(":id",before.id);update.bindValue(":path",before.path);update.bindValue(":expectedVersion",before.version);
        if(!update.exec())return rollback(update.lastError().text());
        if(update.numRowsAffected()==0)continue;
        if(!after.displayPath.isEmpty()&&!savePathLabels(after.displayPath,labels)){db_.rollback();return false;}
        read.bindValue(0,before.id);read.bindValue(1,before.path);
        if(!read.exec()||!read.next())return rollback(read.lastError().isValid()?read.lastError().text():QString("刷新后的素材记录不可用"));
        Entry actual=after;actual.id=before.id;actual.version=read.value(0).toString();actual.size=read.value(1).toLongLong();actual.modified=read.value(2).toLongLong();actual.format=read.value(3).toString();
        actual.width=read.value(4).toInt();actual.height=read.value(5).toInt();actual.channels=read.value(6).toInt();actual.color=read.value(7).toString();actual.status=read.value(8).toString();actual.error=read.value(9).toString();actual.favorite=read.value(10).toBool();actual.displayPath=read.value(11).toString();
        read.finish();committed<<actual;
    }
    update.finish();
    if(!db_.commit())return rollback(db_.lastError().text());
    pathLabels_.insert(labels);if(applied)*applied=committed;
    if(!committed.isEmpty())emit changed();
    return true;
}
void Catalog::decoded(const DecodeResult &r) {
    QSqlQuery q(db_);
    if (r.error.isEmpty()) {
        q.prepare("UPDATE files SET width=?,height=?,channels=?,color=?,status='ready',error='' WHERE path=? AND version=?");
        q.addBindValue(r.metadata["width"].toInt()); q.addBindValue(r.metadata["height"].toInt()); q.addBindValue(r.metadata["channels"].toInt()); q.addBindValue(r.metadata["color"].toString());
    } else {
        q.prepare("UPDATE files SET status=?,error=? WHERE path=? AND version=?"); q.addBindValue(r.code); q.addBindValue(r.error);
    }
    q.addBindValue(r.path); q.addBindValue(r.version);
    if (!q.exec()) emit failure(q.lastError().text()); emit changed();
}
void Catalog::setStatus(const QString &p,const QString &s,const QString &e) {
    setStatuses({p},s,e);
}
void Catalog::setStatuses(const QStringList &paths,const QString &status,const QString &error) {
    if(paths.isEmpty()) return;
    if(!db_.transaction()) { emit failure(db_.lastError().text()); return; }
    QSqlQuery q(db_); q.prepare("UPDATE files SET status=?,error=? WHERE path=?");
    for(const auto &path:paths) {
        q.bindValue(0,status); q.bindValue(1,error); q.bindValue(2,path);
        if(!q.exec()) { db_.rollback(); emit failure(q.lastError().text()); return; }
    }
    if(!db_.commit()) { db_.rollback(); emit failure(db_.lastError().text()); return; }
    emit changed();
}
void Catalog::setFavorites(const Entries &entries, bool value) {
    if(entries.isEmpty()) return;
    const auto before = favorites_;
    for (const auto &e : entries) { if (value) favorites_[e.path] = true; else favorites_.remove(e.path); }
    if (!backupFavorites()) { favorites_=before; return; }
    // JSON remains authoritative if SQLite fails; replayed on next startup.
    if(!db_.transaction()) { emit failure(db_.lastError().text()); return; }
    QSqlQuery q(db_); q.prepare("UPDATE files SET favorite=? WHERE path=?");
    for (const auto &e : entries) {
        q.bindValue(0,value); q.bindValue(1,e.path);
        if(!q.exec()) { db_.rollback(); emit failure(q.lastError().text()); return; }
    }
    if(!db_.commit()) { db_.rollback(); emit failure(db_.lastError().text()); return; }
    emit changed();
}
bool Catalog::backupFavorites() {
    QSaveFile f(directory_ + "/favorites.json");
    if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(favorites_).toJson()) < 0 || !f.commit()) { emit failure("无法保存收藏备份：" + f.errorString()); return false; }
    return true;
}
void Catalog::removeFile(const QString &path) { removeFiles({path}); }
bool Catalog::removeFiles(const QStringList &paths) {
    if(paths.isEmpty()) return true;
    if(!db_.transaction()) { error_=db_.lastError().text(); emit failure(error_); return false; }
    QSqlQuery query(db_);
    if(!query.prepare("DELETE FROM files WHERE path=?")) {
        error_=query.lastError().text(); db_.rollback(); emit failure(error_); return false;
    }
    for(const auto &path:paths) {
        query.bindValue(0,path);
        if(!query.exec()) {
            error_=query.lastError().text(); db_.rollback(); emit failure(error_); return false;
        }
    }
    if(!db_.commit()) { error_=db_.lastError().text(); db_.rollback(); emit failure(error_); return false; }
    emit changed();
    return true;
}
void Catalog::invalidateCache() { execute("UPDATE files SET status='pending',error='' WHERE status NOT IN ('offline','missing')"); emit changed(); }
bool Catalog::saveRecent(const QStringList &paths) {
    QSaveFile file(directory_+"/recent-previews.json");const auto data=QJsonDocument(QJsonArray::fromStringList(paths)).toJson();
    if(!file.open(QIODevice::WriteOnly)||file.write(data)!=data.size()||!file.commit()) {emit failure("无法保存最近预览："+file.errorString());return false;}
    recent_=paths;emit changed();return true;
}
void Catalog::recordPreview(const QString &path) {
    if(path.isEmpty())return;
    // Preview passes an indexed path. Canonicalizing it again could touch SMB on the GUI thread.
    auto key=QDir::cleanPath(QDir::fromNativeSeparators(QFileInfo(path).absoluteFilePath()));
#ifdef Q_OS_WIN
    key=key.toCaseFolded();
#endif
    auto next=recent_;next.removeAll(key);next.prepend(key);
    while(next.size()>200)next.removeLast();
    if(next!=recent_)saveRecent(next);
}
void Catalog::clearRecent() {saveRecent({});}

}
