#pragma once
#include <QDialog>
#include <QFutureWatcher>
#include <QTimer>
#include <functional>
class QLabel;
class QLineEdit;
class QPushButton;
namespace hdr {
class GalleryWindow;
class CacheSettingsDialog final : public QDialog {
public:
    explicit CacheSettingsDialog(GalleryWindow &gallery);
protected:
    void reject() override;
    void closeEvent(QCloseEvent *event) override;
private:
    void run(const QString &root,bool clear);
    void resetApplication();
    GalleryWindow &gallery_;
    QWidget *sharedLocation_;
    QLineEdit *parent_;
    QLabel *current_,*status_;
    QPushButton *browse_,*apply_,*clear_,*close_,*reset_;
    QTimer wait_;
    QFutureWatcher<QString> task_;
    bool busy_=false,wasPaused_=false,resetting_=false;
    std::function<void()> pending_;
};
}
