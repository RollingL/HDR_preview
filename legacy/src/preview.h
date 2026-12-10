#pragma once
#include "types.h"
#include <QDialog>
#include <memory>
namespace hdr {
// Displays one fully decoded original. Source coordinates are relative to its data window.
class PreviewDialog : public QDialog {
    Q_OBJECT
public:
    PreviewDialog(Entries entries, int current, const QString &cache, QWidget *parent=nullptr,
                  const QStringList &managedRoots={});
    ~PreviewDialog() override;
    int currentIndex() const;
    double zoomScale() const;
    QRect displayedRegion() const;
    bool renderBusy() const;
    bool isIdle() const;
    void openEntry(const Entry &entry,const QString &cache,const QStringList &managedRoots={});
public slots:
    void setCurrentIndex(int index);
    void fitImage();
    void actualSize();
    void done(int result) override;
signals:
    void imageDisplayed(int index);
    void previewError(const QString &error);
    void sourceInvalidated(const hdr::DecodeResult &result);
protected:
    void reject() override;
private:
    struct State;
    std::unique_ptr<State> d;
};
}
