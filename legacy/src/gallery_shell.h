#pragma once
#include <QLayout>
#include <QWidget>
#include <QLineEdit>
class QVBoxLayout;
class QHBoxLayout;
class QSplitter;
class QPaintEvent;
namespace hdr {
class SearchField final : public QLineEdit {
public:
    explicit SearchField(QWidget *parent=nullptr);
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent *) override;
};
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
    QSize sizeHint() const override;
    void setGeometry(const QRect &rect) override;
private:
    int arrange(const QRect &rect,bool test) const;
    QList<QLayoutItem*> items_;
};
class SummaryRow final : public QWidget {
public:
    SummaryRow(QWidget *leading,QWidget *actions,QWidget *parent=nullptr);

};
class GalleryShell final : public QWidget {
public:
    explicit GalleryShell(QWidget *parent=nullptr);
    QWidget *sidebar,*topBar,*workspace,*inspectorHost;
    QVBoxLayout *navigation,*content,*inspector;
    QHBoxLayout *header;
    FlowLayout *tools,*filters;
    QSplitter *outer,*body;
};
}
