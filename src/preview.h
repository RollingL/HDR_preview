#pragma once
#include "types.h"
#include <QDialog>
#include <memory>
namespace hdr {
// Owns a snapshot of the gallery order; all image coordinates are relative to the data window.
class PreviewDialog : public QDialog {
    Q_OBJECT
public:
    PreviewDialog(Entries entries, int current, const QString &cache, QWidget *parent=nullptr);
    ~PreviewDialog() override;
    int currentIndex() const;
    double zoomScale() const;
    QRect displayedRegion() const;
    bool renderBusy() const;
public slots:
    void setCurrentIndex(int index);
    void fitImage();
    void actualSize();
signals:
    void imageDisplayed(int index);
    void previewError(const QString &error);
protected:
    void reject() override;
private:
    struct State;
    std::unique_ptr<State> d;
};
}
