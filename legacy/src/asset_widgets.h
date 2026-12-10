#pragma once
#include "types.h"
#include <QStyledItemDelegate>
#include <QWidget>
#include <QPixmap>
class QLabel;
class QListView;
class QTextEdit;
class QToolButton;
namespace hdr {
class AssetDelegate final : public QStyledItemDelegate {
public:
    explicit AssetDelegate(QListView *parent);
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override;
    void paint(QPainter *, const QStyleOptionViewItem &, const QModelIndex &) const override;
};
class AssetInspector final : public QWidget {
    Q_OBJECT
public:
    explicit AssetInspector(QWidget *parent=nullptr);
    void setEntry(const Entry *entry, const QPixmap &thumbnail, int selectedCount, bool libraryView = true);
signals:
    void requestOpen();
    void requestFavorite();
    void requestCopy();
    void requestMenu();
protected:
    void changeEvent(QEvent *event) override;
private:
    void refreshIcons();
    bool favoriteState_=false;
    QWidget *preview_;
    QWidget *detailsDivider_;
    QLabel *name_, *selection_, *format_, *resolution_, *size_, *modified_, *path_, *state_;
    QLabel *detailsHeading_;
    QTextEdit *details_;
    QToolButton *open_=nullptr, *favorite_=nullptr, *copy_=nullptr, *menu_=nullptr;
};
}
