#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include <memory>

namespace hdr {

class EjectNotice;

// Windows only. Notices changes anywhere below one folder that matter to the
// library: image files that appear, change or vanish, and sub-folders that do.
//
// QFileSystemWatcher needs an open handle on every single sub-folder, and
// Windows refuses to rename or move a folder while anything inside it is open.
// So people could not tidy up their own folders while the app was running.
// This keeps handles on the top folder only, whatever the number of
// sub-folders, and lets go of them when the user ejects the drive.
class TreeWatch : public QObject {
    Q_OBJECT
public:
    explicit TreeWatch(const QString &folder, QObject *parent = nullptr);
    ~TreeWatch() override;

    QString folder() const { return folder_; }
    // Changes inside these folders are of no interest. The system reports them
    // all the same: it watches the whole tree or nothing.
    void setIgnored(const QStringList &folders) { ignored_ = folders; }
    // False when the folder cannot be watched, or not any more.
    bool alive() const;

signals:
    void changed();

private:
    class Request;

    void open();
    void close();
    bool isIgnored(QStringView name) const;

    QString folder_;
    QStringList ignored_;
    // Windows does not say whether a changed name is a file or a folder, so
    // the two are asked for separately.
    std::unique_ptr<Request> files_;
    std::unique_ptr<Request> folders_;
    std::unique_ptr<EjectNotice> notice_;
};

} // namespace hdr
