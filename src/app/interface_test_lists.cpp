#include "app_controller.h"
#include "file_controller.h"
#include "interface_bench.h"
#include "preview_item.h"
#include <algorithm>

namespace hdr {

namespace {

void checkKeys(Bench &bench, AppController &controller, QQuickItem *view)
{
    AssetListModel *assets = controller.assets();
    const auto row = [&] { return assets->rowOf(assets->currentId()); };
    assets->select(0);
    view->forceActiveFocus();
    bench.key(Qt::Key_End);
    bench.check(row() == assets->count() - 1, "End goes to the last asset");
    bench.key(Qt::Key_Home);
    bench.check(row() == 0, "Home goes to the first");
    bench.key(Qt::Key_PageDown);
    const int page = row();
    bench.check(page > Bench::read(view, "columns").toInt() && page < assets->count() - 1, "Page Down goes on by a windowful");
    bench.key(Qt::Key_PageUp);
    bench.check(row() == 0, "Page Up comes back");
    bench.key(Qt::Key_Right, Qt::ShiftModifier);
    bench.key(Qt::Key_Right, Qt::ShiftModifier);
    bench.check(assets->selectionCount() == 3, "Shift and the arrow keys select on the way");
    bench.key(Qt::Key_Left, Qt::ShiftModifier);
    bench.check(assets->selectionCount() == 2, "and give back when going the other way");
    assets->select(0);
}

void checkNarrowList(Bench &bench, QQuickItem *library, QQuickItem *view)
{
    QQmlProperty::write(library, "listMode", true);
    bench.window->resize(1040, 640);
    bench.wait(400);
    const auto nameWidth = [&] {
        const QQuickItem *name = bench.item("listName");
        return name ? name->width() : 0;
    };
    bench.check(nameWidth() >= 180, "the list leaves room for the names in the narrowest window");
    bench.check(!Bench::read(view->parentItem(), "formatColumn").toBool(), "by giving up the format column");
    bench.window->resize(1700, 860);
    bench.wait(400);
    bench.check(Bench::read(view->parentItem(), "formatColumn").toBool() && Bench::read(view->parentItem(), "sizeColumn").toBool()
                    && nameWidth() >= 180, "a wide window shows every column");
    QQmlProperty::write(library, "listMode", false);
    bench.window->resize(1440, 860);
    bench.wait(400);
}

// Files that appear by themselves must not throw the user back to the top.
void checkPlaceIsKept(Bench &bench, AppController &controller, QQuickItem *view, const QString &folder, const QString &name)
{
    const auto scroll = [&] { return Bench::read(view, "contentY").toReal() - Bench::read(view, "originY").toReal(); };
    const int before = controller.totalCount();
    controller.assets()->select(before - 1);
    QMetaObject::invokeMethod(view, "positionViewAtEnd");
    bench.wait(100);
    const qreal place = scroll();
    writePicture(folder + '/' + name, char(200), char(20), char(120));
    controller.rescanAll();
    bench.check(bench.waitUntil([&] { return !controller.busy() && controller.totalCount() == before + 1; }),
                "a new file is found");
    bench.wait(200);
    bench.check(place > 400 && qAbs(scroll() - place) <= Bench::read(view, "cellHeight").toReal() + 1,
                QString("the list stays where it was for %1 (%2, now %3)").arg(name).arg(place).arg(scroll()));
}

// Delete, while files are still being dealt with, must not be silently ignored.
void checkDeleteWhileBusy(Bench &bench, AppController &controller, FileController &files, QQuickItem *view)
{
    controller.assets()->select(0);
    view->forceActiveFocus();
    QString said;
    const auto listener = QObject::connect(&files, &FileController::finished, [&](const QString &summary) { said = summary; });
    files.findDuplicates();
    bench.key(Qt::Key_Delete);
    bench.check(said.contains("还没做完"), "Delete says why nothing can be deleted right now");
    QObject::disconnect(listener);
    bench.wait(300);
    bench.key(Qt::Key_Return);
    bench.check(bench.waitUntil([&] { return !files.busy(); }), "the job goes on");
    files.clearDuplicates();
    bench.wait(300);
}

void checkTicks(Bench &bench, FileController &files)
{
    QObject *dialog = bench.window->findChild<QObject *>("duplicatesDialog");
    QMetaObject::invokeMethod(dialog, "open");
    files.findDuplicates();
    bench.check(bench.waitUntil([&] { return !files.busy() && files.duplicateGroups().size() >= 20; }), "every pair is found");
    bench.wait(300);
    QQuickItem *list = bench.item("duplicateList");
    if (!list) {
        bench.check(false, "the list of duplicates is there");
        return;
    }
    QMetaObject::invokeMethod(list, "positionViewAtEnd");
    bench.wait(100);
    const qreal place = Bench::read(list, "contentY").toReal();
    const int last = int(files.duplicateGroups().size()) - 1;
    files.markDuplicate(last, 1, true);
    bench.wait(100);
    bench.check(place > 400 && qAbs(Bench::read(list, "contentY").toReal() - place) < 1, "ticking a file does not scroll the list");
    bench.check(files.isMarked(last, 1) && files.markedCount() == 1, "the file is ticked");
    const auto ticks = [&] {
        QList<QQuickItem *> shown;
        for (QQuickItem *tick : bench.items("duplicateTick")) {
            const qreal y = tick->mapToItem(list, QPointF()).y();
            if (y >= 0 && y + tick->height() <= list->height())
                shown.append(tick);
        }
        std::sort(shown.begin(), shown.end(), [](const QQuickItem *a, const QQuickItem *b) {
            return a->mapToScene(QPointF()).y() < b->mapToScene(QPointF()).y();
        });
        return shown;
    }();
    if (ticks.size() < 2) {
        bench.check(false, "the last group is in view");
        return;
    }
    QQuickItem *kept = ticks[ticks.size() - 2];
    bench.click(Bench::centre(kept));
    bench.wait(100);
    bench.check(!files.isMarked(last, 0) && files.markedCount() == 1, "the last copy of a group cannot be ticked");
    bench.check(!Bench::read(kept, "checked").toBool() && Bench::read(ticks.last(), "checked").toBool(),
                "and does not look as if it was");
    bench.click(Bench::centre(ticks.last()));
    bench.click(Bench::centre(kept));
    bench.wait(100);
    bench.check(files.isMarked(last, 0) && !files.isMarked(last, 1) && Bench::read(kept, "checked").toBool(),
                "the other copy can be ticked instead");
    QMetaObject::invokeMethod(dialog, "close");
    bench.wait(500);
}

} // namespace

void checkLongLists(Bench &bench, AppController &controller, FileController &files, const QString &folder)
{
    const int before = controller.totalCount();
    constexpr int Pairs = 24;
    for (int i = 0; i < Pairs; ++i) {
        for (const char *copy : {"", "_copy"})
            writePicture(folder + QString("/pair_%1%2.hdr").arg(i).arg(copy), char(130 + i * 5), char(60), char(255 - i * 9));
    }
    controller.showScope("all");
    controller.rescanAll();
    bench.check(bench.waitUntil([&] { return !controller.busy() && controller.totalCount() == before + 2 * Pairs; }, 60000),
                "a longer list is ready");
    bench.wait(300);
    QQuickItem *view = bench.item("assetGridView");
    QQuickItem *library = bench.item("libraryPage");
    checkKeys(bench, controller, view);
    checkNarrowList(bench, library, view);
    checkPlaceIsKept(bench, controller, view, folder, "0_new.hdr");
    // New files start without a size and move once it is known.
    controller.setSortKey(int(AssetListModel::Sort::Resolution));
    bench.wait(200);
    checkPlaceIsKept(bench, controller, view, folder, "0_newer.hdr");
    controller.setSortKey(int(AssetListModel::Sort::Name));
    checkDeleteWhileBusy(bench, controller, files, view);
    checkTicks(bench, files);

    // The thumbnail stands in for an image that is still being read.
    QMetaObject::invokeMethod(bench.window, "openAsset", Q_ARG(QVariant, controller.assets()->idAt(3)));
    const QQuickItem *standIn = bench.item("previewStandIn");
    const auto *image = bench.window->findChild<PreviewItem *>();
    bench.check(standIn && image && image->status() == PreviewItem::Loading && standIn->isVisible()
                    && !Bench::read(const_cast<QQuickItem *>(standIn), "source").toUrl().isEmpty(),
                "the thumbnail shows until the image is there");
    // Without a graphics device (offscreen runs) the image never gets there.
    if (bench.window->rhi()) {
        bench.check(bench.waitUntil([&] { return image->status() == PreviewItem::Ready; }) && !standIn->isVisible(),
                    "and gives way to it");
    }
    bench.key(Qt::Key_Escape);
    bench.wait(300);
}

} // namespace hdr
