#pragma once
#include <QLayout>
#include <QWidget>
class QVBoxLayout;
class QHBoxLayout;
class QSplitter;
namespace hdr {
// Wrap complete control groups without shrinking labels or adding horizontal scrolling.
class FlowLayout final : public QLayout {
public:
    explicit FlowLayout(QWidget *parent=nullptr);
    ~FlowLayout() override;
    void addItem(QLayoutItem *item) override;
    int count() const override;
    QLayoutItem *itemAt(int i) const override;
    QLayoutItem *takeAt(int i) override;
    Qt::Orientations expandingDirections() const override { return {}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize minimumSize() const override;
    QSize sizeHint() const override { return minimumSize(); }
    void setGeometry(const QRect &rect) override;
private:
    int arrange(const QRect &rect,bool test) const;
    QList<QLayoutItem*> items_;
};
class GalleryShell final : public QWidget {
public:
    explicit GalleryShell(QWidget *parent=nullptr);
    QWidget *sidebar,*topBar,*workspace,*inspectorHost;
    QVBoxLayout *navigation,*content,*inspector;
    QHBoxLayout *header;
    FlowLayout *tools,*filters,*sorting;
    QSplitter *outer,*body;
};
}
