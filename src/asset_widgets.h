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
    void setEntry(const Entry *entry, const QPixmap &thumbnail, int selectedCount);
signals:
    void requestOpen();
    void requestFavorite();
    void requestCopy();
    void requestMenu();
private:
    QWidget *preview_;
    QLabel *name_, *selection_, *format_, *resolution_, *size_, *modified_, *path_, *state_;
    QTextEdit *details_;
    QToolButton *open_, *favorite_, *copy_, *menu_;
};
}
