#pragma once
#include <QDialog>
#include "duplicates.h"
#include <memory>
namespace hdr {
class Catalog;
class DuplicateDialog final : public QDialog {
    Q_OBJECT
public:
    explicit DuplicateDialog(Catalog &catalog, const QString &cacheDirectory, QWidget *parent=nullptr, DuplicateTrash trash={});
    ~DuplicateDialog() override;
    bool busy() const;
    void reject() override;
protected:
    void closeEvent(QCloseEvent *event) override;
private:
    struct State;
    std::unique_ptr<State> s_;
};
}
