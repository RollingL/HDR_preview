#pragma once
#include "duplicates.h"
#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QThreadPool>
#include <QUrl>
#include <QVariant>
#include <atomic>
#include <memory>

namespace hdr {

class AppController;

// File actions offered by the interface: copying, the recycle bin, showing a
// file in the file manager, and finding duplicates. Slow work runs in the
// background; one job at a time.
class FileController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString busyText READ busyText NOTIFY busyChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString sharedFolder READ sharedFolder NOTIFY sharedFolderChanged)
    // True while the user drags assets out of the window.
    Q_PROPERTY(bool dragging READ dragging NOTIFY draggingChanged)
    Q_PROPERTY(QVariantList duplicateGroups READ duplicateGroups NOTIFY duplicatesChanged)
    Q_PROPERTY(QString duplicateSummary READ duplicateSummary NOTIFY duplicatesChanged)
    // The ticks are kept apart from the groups: the list would be built anew
    // and jump back to its top with every tick otherwise.
    Q_PROPERTY(int markedCount READ markedCount NOTIFY marksChanged)

public:
    explicit FileController(AppController *app);
    ~FileController() override;

    bool busy() const { return busy_; }
    QString busyText() const { return busyText_; }
    double progress() const { return progress_; }
    QString sharedFolder() const;
    bool dragging() const { return dragging_; }
    QVariantList duplicateGroups() const;
    QString duplicateSummary() const { return duplicateSummary_; }

    Q_INVOKABLE void cancel();

    // Shared assets: a folder (often on a network share) the team copies into.
    Q_INVOKABLE void setSharedFolder(const QUrl &folder);
    Q_INVOKABLE void clearSharedFolder();
    Q_INVOKABLE void copySelectionToShared();
    // True when a selected asset lies in the shared folder. Those are not
    // copied into it again and not sent to the recycle bin from here.
    Q_INVOKABLE bool selectionInShared() const;
    Q_INVOKABLE void copySelectionTo(const QUrl &folder);

    Q_INVOKABLE void reveal(qint64 assetId);
    Q_INVOKABLE void revealFolder(const QString &path);
    Q_INVOKABLE void copyPath(qint64 assetId);
    Q_INVOKABLE void copyText(const QString &text);
    // Lets the user drag the selected files into another program (a 3D
    // package, the file manager...). Returns when the drag has ended.
    Q_INVOKABLE void dragSelection();
    // For the interface self-test: drags are counted, not handed to the system.
    void countDragsForTest() { countDrags_ = true; }
    int dragsForTest() const { return dragCount_; }
    // Present files go to the recycle bin; entries whose file is already gone
    // are simply dropped from the library. What cannot be looked at right now
    // (a drive that is not connected) stays as it is. Runs in the background.
    Q_INVOKABLE void trashSelection();
    // Says why a new job has to wait.
    Q_INVOKABLE void explainBusy();

    Q_INVOKABLE void findDuplicates();
    Q_INVOKABLE void clearDuplicates();
    // Marks one copy for removal; refuses to mark the last unmarked copy of a group.
    Q_INVOKABLE void markDuplicate(int group, int file, bool marked);
    Q_INVOKABLE bool isMarked(int group, int file) const;
    int markedCount() const;
    Q_INVOKABLE void trashMarkedDuplicates();

signals:
    void busyChanged();
    void progressChanged();
    void sharedFolderChanged();
    void draggingChanged();
    void duplicatesChanged();
    void marksChanged();
    // A finished job's summary, for a message box. `details` may be empty.
    void finished(const QString &summary, const QString &details);

private:
    struct MarkedGroup {
        DuplicateGroup group;
        QVector<bool> marked;
    };

    // Assets whose files a background job has moved away. Its thread adds them
    // one by one; the interface takes them out of the library now and then.
    class RemovedAssets;

    bool begin(const QString &text);
    void end(const QString &summary, const QStringList &details = {});
    void copySelection(const QString &directory);
    void setProgress(double value);
    void forgetRemoved();
    static void report(const QPointer<FileController> &self, double fraction);

    AppController *app_;
    bool busy_ = false;
    bool dragging_ = false;
    bool countDrags_ = false;
    int dragCount_ = 0;
    QString busyText_;
    double progress_ = 0;
    QElapsedTimer sinceForgotten_;
    std::shared_ptr<std::atomic_bool> cancelled_;
    std::shared_ptr<RemovedAssets> removed_;
    QThreadPool jobs_; // one job at a time
    QVector<MarkedGroup> duplicates_;
    QString duplicateSummary_;
};

} // namespace hdr
