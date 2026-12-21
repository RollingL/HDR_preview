#include "app_controller.h"
#include "file_controller.h"
#include "preview_item.h"
#include "self_test.h"
#include <QClipboard>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSqlDatabase>
#include <QStyleHints>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QWheelEvent>
#include <functional>
#include <qpa/qwindowsysteminterface.h>

namespace hdr {

namespace {

// The window under test and the few ways the test touches it: real mouse and
// key events through the window system, properties read back from the items.
struct Bench {
    QQuickWindow *window = nullptr;
    int failures = 0;

    void wait(int ms) const
    {
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    }
    bool waitUntil(const std::function<bool()> &condition, int timeoutMs = 20000) const
    {
        QElapsedTimer timer;
        timer.start();
        while (!condition()) {
            if (timer.elapsed() > timeoutMs)
                return false;
            wait(20);
        }
        return true;
    }
    void check(bool condition, const QString &what)
    {
        if (condition)
            return;
        ++failures;
        QTextStream(stderr) << "FAIL: " << what << '\n';
    }

    // Looks through the visual tree, where delegates and popups' contents are too.
    static void collect(QQuickItem *from, const QString &name, QList<QQuickItem *> &found)
    {
        if (from->objectName() == name)
            found.append(from);
        for (QQuickItem *child : from->childItems())
            collect(child, name, found);
    }
    QList<QQuickItem *> items(const QString &name) const
    {
        QList<QQuickItem *> found;
        collect(window->contentItem(), name, found);
        return found;
    }
    QQuickItem *item(const QString &name) const
    {
        return items(name).value(0);
    }
    static QVariant read(QObject *object, const char *property)
    {
        return QQmlProperty::read(object, QString::fromLatin1(property));
    }
    static QPointF centre(const QQuickItem *item)
    {
        return item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
    }

    void mouse(QEvent::Type type, QPointF at, Qt::MouseButtons held, Qt::MouseButton button,
               Qt::KeyboardModifiers modifiers = {}) const
    {
        QWindowSystemInterface::handleMouseEvent(window, at, window->mapToGlobal(at), held, button, type, modifiers);
        QCoreApplication::processEvents();
    }
    void press(QPointF at, Qt::KeyboardModifiers modifiers = {}) const
    {
        mouse(QEvent::MouseMove, at, {}, Qt::NoButton, modifiers);
        mouse(QEvent::MouseButtonPress, at, Qt::LeftButton, Qt::LeftButton, modifiers);
    }
    void move(QPointF at) const
    {
        mouse(QEvent::MouseMove, at, Qt::LeftButton, Qt::NoButton);
    }
    void release(QPointF at, Qt::KeyboardModifiers modifiers = {}) const
    {
        mouse(QEvent::MouseButtonRelease, at, {}, Qt::LeftButton, modifiers);
    }
    void click(QPointF at, Qt::KeyboardModifiers modifiers = {}) const
    {
        press(at, modifiers);
        release(at, modifiers);
    }
    void wheel(QPointF at, int delta, Qt::KeyboardModifiers modifiers = {}) const
    {
        QWheelEvent event(at, window->mapToGlobal(at), {}, QPoint(0, delta), Qt::NoButton,
                          modifiers, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(window, &event);
        QCoreApplication::processEvents();
    }
    // Shortcuts first, as the window system does, then the focused item.
    void key(int code, Qt::KeyboardModifiers modifiers = {}, const QString &text = {}) const
    {
        if (!QWindowSystemInterface::handleShortcutEvent(window, 0, code, modifiers, 0, 0, 0, text)) {
            QWindowSystemInterface::handleKeyEvent(window, QEvent::KeyPress, code, modifiers, text);
            QWindowSystemInterface::handleKeyEvent(window, QEvent::KeyRelease, code, modifiers, text);
        }
        QCoreApplication::processEvents();
    }
    bool focusIsIn(const QQuickItem *ancestor) const
    {
        for (const QQuickItem *at = window->activeFocusItem(); at; at = at->parentItem()) {
            if (at == ancestor)
                return true;
        }
        return false;
    }
};

void writeFile(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.write(contents);
}

// A tiny Radiance picture of one colour; rows this narrow are stored unpacked.
void writePicture(const QString &path, char red, char green, char blue)
{
    QByteArray contents("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 4\n");
    for (int pixel = 0; pixel < 8; ++pixel)
        contents.append(red).append(green).append(blue).append(char(128));
    writeFile(path, contents);
}

// Every control of the toolbar keeps its full size inside the toolbar and
// none lies over the next one.
bool toolbarFits(const QQuickItem *toolbarRow)
{
    qreal edge = 0;
    for (const QQuickItem *child : toolbarRow->childItems()) {
        if (!child->isVisible())
            continue;
        if (child->x() < edge - 0.5 || child->x() + child->width() > toolbarRow->width() + 0.5)
            return false;
        if (child->implicitWidth() > 0 && child->width() < child->implicitWidth() - 0.5)
            return false;
        edge = child->x() + child->width();
    }
    return true;
}

void checkNarrowLibrary(Bench &bench, AppController &controller)
{
    QQuickWindow *window = bench.window;
    auto *view = bench.item("assetGridView");
    auto *path = bench.item("directoryField");
    auto *copy = bench.item("copyPathButton");
    if (!view || !path || !copy) {
        bench.check(false, "the grid and directory controls are available");
        return;
    }
    const auto columns = [&] { return Bench::read(view, "columns").toInt(); };
    const auto scroll = [&] { return Bench::read(view, "contentY").toReal(); };
    const auto first = controller.assets()->idAt(0);
    const auto last = controller.assets()->idAt(4);
    window->resize(1040, 540);
    controller.assets()->select(0);
    bench.wait(350);
    bench.check(columns() == 2, "two default thumbnails fit side by side in the narrowest window");

    const QString directory = controller.current().value("directory").toString();
    const QString displayed = Bench::read(path, "text").toString();
    bench.check(displayed.endsWith("...") && directory.startsWith(displayed.chopped(3))
                    && Bench::read(path, "contentWidth").toReal() <= path->width() + 1,
                "a long directory fits on one line and ends in three dots");
    bench.click(Bench::centre(path));
    bench.check(Bench::read(path, "text").toString() == directory, "the entire directory is available for selection");
    if (QGuiApplication::platformName() == "offscreen") {
        bench.click(Bench::centre(copy));
        bench.check(QGuiApplication::clipboard()->text() == QDir::toNativeSeparators(controller.library()->asset(first)->path),
                    "copy path includes the full directory and the file name");
    }
    const auto singleValue = [&](const char *cellName, const char *key) {
        auto *cell = bench.item(cellName);
        const QString value = controller.current().value(key).toString();
        bench.check(cell && cell->childItems().size() == 1 && !value.isEmpty()
                        && Bench::read(cell->childItems().first(), "text") == value,
                    QString("only the asset's %1 is shown in its cell").arg(key));
    };
    singleValue("resolutionCell", "resolution");
    singleValue("formatCell", "format");
    singleValue("sizeCell", "size");

    bench.wheel(Bench::centre(view), 120, Qt::ControlModifier);
    bench.wait(100);
    bench.check(columns() == 1, "enlarging thumbnails still allows a single column");
    QMetaObject::invokeMethod(window, "openAsset", Q_ARG(QVariant, first));
    for (int i = 0; i < 4; ++i)
        bench.key(Qt::Key_Right);
    bench.key(Qt::Key_Escape);
    const auto lastIsVisible = [&] {
        for (auto *star : bench.items("favoriteStar")) {
            auto *tile = star->parentItem();
            if (Bench::read(tile, "assetId").toLongLong() == last) {
                const qreal y = tile->mapToItem(view, QPointF()).y();
                return y >= -1 && y + tile->height() <= view->height() + 1;
            }
        }
        return false;
    };
    bench.wait(350);
    bench.check(controller.assets()->currentId() == last && lastIsVisible(), "Esc reveals the last image previewed");
    const qreal before = scroll();
    bench.key(Qt::Key_Return);
    bench.check(bench.item("previewPage")->isEnabled(), "Enter can reopen the preview after returning");
    bench.key(Qt::Key_Escape);
    bench.wait(350);
    bench.check(scroll() == before, "returning to a visible thumbnail does not move it");

    bench.key(Qt::Key_I, Qt::ControlModifier);
    bench.wait(60);
    bench.check(columns() == 1, "columns stay fixed while the detail panel is sliding out");
    bench.wait(350);
    bench.check(columns() == 2 && lastIsVisible(), "the new layout keeps the selected thumbnail in view");
    bench.key(Qt::Key_I, Qt::ControlModifier);
    bench.wait(350);
    bench.check(columns() == 1 && lastIsVisible(), "bringing the panel back keeps the same image visible");
    bench.wheel(Bench::centre(view), -120, Qt::ControlModifier);
    window->resize(1440, 860);
    bench.wait(400);
}

void checkCustomColor(Bench &bench, AppController &controller, QObject *picker)
{
    auto *model = controller.assets();
    const auto original = model->ids();
    const auto current = model->currentId();
    const auto open = [&] {
        bench.click(Bench::centre(bench.item("colorButton")));
        if (!bench.waitUntil([&] { return Bench::read(picker, "opened").toBool(); }, 2000))
            return false;
        auto *button = bench.item("customColorButton");
        if (!button)
            return false;
        bench.click(Bench::centre(button));
        bench.wait(100);
        return bench.item("colorWheel") && bench.item("colorApply") && bench.item("colorHex")
            && bench.item("customColorPicker") && bench.item("colorBrightness");
    };
    if (!open()) {
        bench.check(false, "the custom colour editor opens inside the picker");
        return;
    }
    auto *wheel = bench.item("colorWheel");
    const auto centre = Bench::centre(wheel);
    const qreal radius = wheel->width() / 2 - 14;
    // Counter-clockwise HSV hue from 3 o'clock: 120° green is top-left, 240° blue is bottom-left.
    const auto green = centre + QPointF(-0.5, -0.866) * radius;
    const auto blue = centre + QPointF(-0.5, 0.866) * radius;
    const auto hex = [&] { return Bench::read(bench.item("colorHex"), "text").toString(); };
    bench.check(hex() == "#5B9BEA", "the default colour is sky blue");
    bench.press(centre);
    bench.move(green);
    bench.check(bench.waitUntil([&] { return model->idAt(0) == original.at(1).toLongLong(); }, 1000),
                "a drag previews green before release");
    bench.move(blue);
    bench.release(blue);
    bench.check(model->idAt(0) == original.at(2).toLongLong() && !controller.matchingColor(),
                "release flushes the last sample without committing");
    bench.check(current == model->currentId(), "preview keeps the selection");
    bench.key(Qt::Key_Escape);
    bench.wait(120);
    bench.check(model->ids() == original && !controller.matchingColor(), "Esc rolls back the order");

    if (!open()) {
        bench.check(false, "the custom editor reopens");
        return;
    }
    // Exercise slow-machine behaviour without requiring a slow machine.
    auto *editor = bench.item("customColorPicker");
    editor->setProperty("slowPreview", true);
    bench.press(blue);
    bench.wait(150);
    bench.check(model->ids() == original && hex() != "#5B9BEA", "release-only mode still moves the marker");
    bench.release(blue);
    bench.check(model->idAt(0) == original.at(2).toLongLong(), "release-only mode sorts on release");
    bench.click(Bench::centre(bench.item("colorBrightness")));
    bench.check(hex() != "#0000EA", "the brightness slider updates the colour");
    bench.click(Bench::centre(bench.item("colorHex")));
    bench.key(Qt::Key_A, Qt::ControlModifier);
    bench.key(Qt::Key_B, {}, "b");
    bench.check(!bench.item("colorApply")->isEnabled(), "a partial HEX value cannot be applied");
    bench.key(Qt::Key_A, Qt::ControlModifier);
    for (const QChar c : QStringLiteral("5b9bea"))
        bench.key(c.toUpper().unicode(), {}, QString(c));
    bench.key(Qt::Key_Return);
    bench.wait(120);
    bench.check(controller.matchColor() == QColor("#5b9bea") && !Bench::read(picker, "opened").toBool(),
                "typing HEX and pressing Enter commits the exact value");
    const auto committed = model->ids();
    if (open()) {
        bench.click(green);
        bench.check(model->idAt(0) == original.at(1).toLongLong(), "a second edit is previewed");
        bench.click(Bench::centre(bench.item("colorBack")));
        bench.wait(100);
        bench.check(model->ids() == committed && controller.matchColor() == QColor("#5b9bea"),
                    "back restores the previous colour order");
        bench.key(Qt::Key_Escape);
    } else {
        bench.check(false, "a committed custom colour can be edited again");
    }
    controller.clearMatchColor();
}

void checkCleanMode(Bench &bench)
{
    auto *hint = bench.item("previewAdjustment");
    auto *image = bench.window->findChild<PreviewItem *>();
    if (!hint || !image || !bench.waitUntil([&] { return image->panoramaAvailable(); })) {
        bench.check(false, "the test panorama and clean mode readout are available");
        return;
    }
    const auto active = [&] { return Bench::read(hint, "active").toBool(); };
    const auto message = [&] { return Bench::read(hint, "message").toString(); };
    bench.check(!active(), "hiding the controls does not bring up a readout");
    bench.key(Qt::Key_Up);
    bench.check(active() && message() == "+0.25 EV", "clean mode gives exposure feedback");
    bench.key(Qt::Key_1);
    bench.check(active() && message().endsWith('%'), "actual size replaces the exposure readout");
    const QString original = message();
    bench.wheel(Bench::centre(image), 120);
    bench.check(active() && message().endsWith('%') && message() != original, "wheel zoom refreshes the percentage");
    bench.key(Qt::Key_Space);
    bench.wheel(Bench::centre(image), 120);
    bench.check(active() && message() == "FOV 70°", "panorama zoom shows the new field of view");
    // The toast is initially transparent even after show() starts its timer.
    bench.check(bench.waitUntil([&] { return active() && hint->isVisible(); }, 1000), "the readout appears");
    bench.check(bench.waitUntil([&] { return !active() && !hint->isVisible(); }, 2000),
                "the readout fades away after the last input");
    const QPointF at = Bench::centre(image);
    bench.press(at);
    bench.move(at + QPointF(20, 10));
    bench.release(at + QPointF(20, 10));
    bench.check(!active(), "panning does not bring back the readout");
    bench.key(Qt::Key_Space);
    bench.key(Qt::Key_F);
    bench.check(active(), "fit gives zoom feedback");
    bench.key(Qt::Key_Right);
    bench.check(!active(), "stepping to a new image clears the old readout");
}

} // namespace

int runInterfaceSelfTest(QGuiApplication &app)
{
    QTemporaryDir data, material;
    const QString folder = QDir(material.path()).canonicalPath() + "/HDRI 环境/long directory name for testing path elision";
    if (!QDir().mkpath(folder))
        return 1;
    writePicture(folder + "/a_orange.hdr", char(255), char(128), char(26));
    writePicture(folder + "/b_green.hdr", char(40), char(200), char(40));
    writePicture(folder + "/c_blue.hdr", char(26), char(77), char(255));
    // Two identical files, for the duplicate search.
    writePicture(folder + "/d_grey.hdr", char(128), char(128), char(128));
    writePicture(folder + "/e_grey.hdr", char(128), char(128), char(128));

    AppController controller(data.path());
    FileController files(&controller);
    files.countDragsForTest();
    controller.addFolder(QUrl::fromLocalFile(folder));

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("app", &controller);
    engine.rootContext()->setContextProperty("files", &files);
    engine.loadFromModule("HDRShelf", "Main");
    Bench bench;
    bench.window = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!bench.window)
        return 1;
    QQuickWindow *window = bench.window;
    window->resize(1440, 860);
    window->requestActivate();
    const auto check = [&](bool condition, const char *what) { bench.check(condition, QString::fromUtf8(what)); };
    check(bench.waitUntil([&] { return !controller.busy() && controller.totalCount() == 5 && window->isActive(); }, 60000),
          "the scratch library is ready and the window has the keyboard");
    bench.wait(300);

    QQuickItem *library = bench.item("libraryPage");
    QQuickItem *preview = bench.item("previewPage");
    QQuickItem *detailToggle = bench.item("detailToggle");
    QQuickItem *viewSwitch = bench.item("viewSwitch");
    QQuickItem *search = bench.item("searchField");
    QQuickItem *colorButton = bench.item("colorButton");
    QObject *picker = window->findChild<QObject *>("colorPicker");
    QObject *duplicates = window->findChild<QObject *>("duplicatesDialog");
    QQuickItem *toast = bench.item("toast");
    if (!library || !preview || !detailToggle || !viewSwitch || !search || !colorButton || !picker || !duplicates || !toast) {
        QTextStream(stderr) << "FAIL: an item the test looks for by name is missing\n";
        return 1;
    }
    const auto libraryValue = [&](const char *name) { return Bench::read(library, name); };
    const auto setLibrary = [&](const char *name, const QVariant &value) {
        QQmlProperty::write(library, QString::fromLatin1(name), value);
    };
    const auto previewShowing = [&] { return preview->isEnabled(); };
    const qint64 orange = controller.assets()->idAt(0);
    const qint64 green = controller.assets()->idAt(1);

    // --- Toolbar: the view switch and the detail panel's button always show ---
    {
        setLibrary("paneDragging", true); // No sliding panels while measuring.
        int bad = 0;
        QString firstBad;
        for (int panes = 0; panes < 2; ++panes) {
            setLibrary("sidebarWidth", panes ? 340 : 236);
            setLibrary("detailWidth", panes ? 400 : 300);
            for (int width = 1040; width <= 1700; width += 12) {
                window->resize(width, 700);
                for (int state = 0; state < 8; ++state) {
                    if (state & 1)
                        controller.setMatchColor(QColor("#5b9bea"));
                    else
                        controller.clearMatchColor();
                    setLibrary("listMode", bool(state & 2));
                    setLibrary("detailOpen", !(state & 4));
                    bench.wait(8);
                    if (toolbarFits(detailToggle->parentItem()) && detailToggle->isVisible() && viewSwitch->isVisible())
                        continue;
                    if (bad++ == 0)
                        firstBad = QString("width %1, state %2, panes %3").arg(width).arg(state).arg(panes);
                }
            }
        }
        bench.check(bad == 0, QString("the toolbar fits at every width (%1 layouts do not, first: %2)").arg(bad).arg(firstBad));
        controller.clearMatchColor();
        setLibrary("listMode", false);
        setLibrary("detailOpen", true);
        setLibrary("sidebarWidth", 236);
        setLibrary("detailWidth", 300);
        setLibrary("paneDragging", false);
        window->resize(1440, 860);
        bench.wait(400);
        if (QQuickItem *slider = bench.item("sizeSlider")) {
            const bool beforeColor = slider->isVisible();
            controller.setMatchColor(QColor("#5b9bea"));
            bench.wait(30);
            const bool withColor = slider->isVisible();
            controller.clearMatchColor();
            bench.wait(30);
            check(beforeColor && withColor, "the thumbnail size slider stays visible when colour sorting turns on at 1440 px");
        }
    }

    checkNarrowLibrary(bench, controller);

    // --- The star on a thumbnail takes plain clicks and nothing else ---
    {
        QQuickItem *star = nullptr;
        for (QQuickItem *candidate : bench.items("favoriteStar")) {
            if (Bench::read(candidate->parentItem(), "index").toInt() == 1)
                star = candidate;
        }
        check(star, "the second thumbnail has a star");
        if (star) {
            const QPointF at = Bench::centre(star);
            const auto isFavorite = [&] { return controller.library()->asset(green)->favorite; };
            controller.assets()->select(0);
            bench.click(at);
            bench.wait(350); // Past the double-click interval.
            check(isFavorite() && controller.assets()->currentId() == orange && controller.assets()->selectionCount() == 1,
                  "a click on the star makes a favourite and leaves the selection alone");
            check(Bench::read(toast, "active").toBool(), "and says so");
            bench.wait(450);
            bench.click(at);
            bench.wait(450);
            check(!isFavorite(), "another click takes it back");

            bench.click(at, Qt::ShiftModifier);
            bench.wait(450);
            check(!isFavorite() && controller.assets()->selectionCount() == 2, "Shift + click on the star extends the selection");

            controller.assets()->select(0);
            bench.click(at);
            bench.click(at);
            bench.wait(400);
            check(previewShowing() && !isFavorite(), "a double-click on the star opens the preview and changes no favourite");
            QMetaObject::invokeMethod(window, "closePreview");
            bench.wait(400);

            bench.press(at);
            bench.move(at + QPointF(-20, 12));
            bench.move(at + QPointF(-40, 24));
            bench.release(at + QPointF(-40, 24));
            bench.wait(100);
            check(files.dragsForTest() == 1 && !isFavorite(), "a drag that starts on the star takes the file along");

            // Another connection holds the database: the change cannot be saved.
            bench.wait(1800); // The toast of an earlier click is gone.
            {
                QSqlDatabase other = QSqlDatabase::addDatabase("QSQLITE", "interface-test-lock");
                other.setDatabaseName(data.path() + "/library.sqlite");
                check(other.open() && QSqlQuery(other).exec("BEGIN IMMEDIATE"), "a second connection takes the write lock");
                bench.click(at);
                bench.wait(450);
                check(!isFavorite() && !Bench::read(toast, "active").toBool(), "a favourite that was not saved is not announced");
                QSqlQuery(other).exec("ROLLBACK");
                other.close();
            }
            QSqlDatabase::removeDatabase("interface-test-lock");
        }
    }

    // --- The colour picker gives the keyboard back without taking it again ---
    {
        const auto pickerOpen = [&] { return Bench::read(picker, "opened").toBool(); };
        bench.click(Bench::centre(colorButton));
        check(bench.waitUntil(pickerOpen, 2000), "a click opens the colour picker");
        bench.click(Bench::centre(search));
        bench.wait(400); // Longer than the picker's fade-out.
        bench.key(Qt::Key_A, {}, "a");
        bench.key(Qt::Key_B, {}, "b");
        check(Bench::read(search, "text").toString() == "ab", "a click on the search box while the picker is open lets one type there");
        controller.setSearch({});

        bench.click(Bench::centre(colorButton));
        check(bench.waitUntil(pickerOpen, 2000), "the picker opens again");
        bench.wait(200);
        bench.key(Qt::Key_Escape);
        bench.key(Qt::Key_Tab);
        bench.wait(400);
        check(!pickerOpen() && !bench.focusIsIn(colorButton), "Esc and then Tab moves on from the colour button");

        bench.click(Bench::centre(colorButton));
        check(bench.waitUntil(pickerOpen, 2000), "the picker opens a third time");
        bench.wait(200);
        bench.key(Qt::Key_Tab);
        bench.key(Qt::Key_Return);
        bench.wait(400);
        check(controller.matchingColor() && controller.matchColor() == QColor("#1f3f7a") && !pickerOpen(),
              "Tab and Enter pick the second colour");
        check(bench.focusIsIn(colorButton), "and the keyboard is back on the colour button");
        controller.clearMatchColor();
    }

    checkCustomColor(bench, controller, picker);

    // --- Panel widths are saved the moment the drag ends ---
    {
        QQuickItem *sidebarHandle = bench.item("sidebarHandle");
        QQuickItem *detailHandle = bench.item("detailHandle");
        check(sidebarHandle && detailHandle, "both dividers are there");
        if (sidebarHandle && detailHandle) {
            QPointF at = Bench::centre(sidebarHandle);
            bench.press(at);
            bench.move(at + QPointF(20, 0));
            bench.move(at + QPointF(40, 0));
            bench.release(at + QPointF(40, 0));
            check(controller.preference("sidebarWidth", "") == "276", "the sidebar's width is saved on release");

            at = Bench::centre(detailHandle);
            bench.press(at);
            bench.move(at + QPointF(-30, 0));
            bench.key(Qt::Key_I, Qt::ControlModifier); // Folds the panel away mid-drag.
            bench.release(at + QPointF(-30, 0));
            bench.wait(300);
            check(!libraryValue("detailOpen").toBool() && !libraryValue("paneDragging").toBool(),
                  "folding the panel away during a drag ends the drag");
            bench.key(Qt::Key_I, Qt::ControlModifier);
            bench.wait(300);
            check(libraryValue("detailOpen").toBool(), "Ctrl+I brings the panel back");
        }
    }

    // --- Opening and leaving the preview ---
    {
        QMetaObject::invokeMethod(window, "openAsset", Q_ARG(QVariant, orange));
        bench.key(Qt::Key_I, Qt::ControlModifier); // While the preview still fades in.
        bench.wait(400);
        check(libraryValue("detailOpen").toBool(), "Ctrl+I belongs to the library, not to the preview fading in");
        bench.key(Qt::Key_H);
        check(Bench::read(preview, "hudHidden").toBool(), "H hides the preview's controls");
        checkCleanMode(bench);
        bench.key(Qt::Key_Escape);
        check(!previewShowing(), "Esc leaves the preview");
        QMetaObject::invokeMethod(window, "openAsset", Q_ARG(QVariant, green)); // Before the fade-out ends.
        bench.wait(400);
        check(previewShowing() && !Bench::read(preview, "hudHidden").toBool(), "the next preview starts with its controls showing");
        bench.key(Qt::Key_Escape);
        bench.wait(400);
    }

    // --- The duplicates dialog steps aside for the preview ---
    {
        const auto dialogOpen = [&] { return Bench::read(duplicates, "opened").toBool(); };
        QMetaObject::invokeMethod(duplicates, "open");
        files.findDuplicates();
        check(bench.waitUntil([&] { return !files.busy() && files.duplicateGroups().size() == 1 && dialogOpen(); }),
              "the two identical files are found");
        files.markDuplicate(0, 1, true);
        const qint64 copy = files.duplicateGroups().value(0).toMap().value("files").toList().value(0).toMap().value("id").toLongLong();

        QMetaObject::invokeMethod(duplicates, "openRequested", Q_ARG(QVariant, copy));
        bench.wait(500); // The dialog has faded out, the preview has faded in.
        check(previewShowing() && bench.focusIsIn(preview), "the preview has the keyboard once the dialog is gone");
        bench.key(Qt::Key_Escape);
        bench.wait(500);
        check(!previewShowing() && dialogOpen() && files.markedCount() == 1, "Esc returns to the dialog with its results");

        // Back again before the dialog has finished fading out.
        QMetaObject::invokeMethod(duplicates, "openRequested", Q_ARG(QVariant, copy));
        bench.wait(20);
        QMetaObject::invokeMethod(window, "closePreview");
        bench.wait(500);
        check(dialogOpen() && files.duplicateGroups().size() == 1, "a quick return keeps the results too");
        QMetaObject::invokeMethod(duplicates, "close");
        bench.wait(500);
        check(!dialogOpen() && files.duplicateGroups().isEmpty() && files.markedCount() == 0,
              "closing the dialog afterwards clears results and ticks");
    }

    // --- A note that cannot be saved survives looking at other assets ---
    {
        controller.setSearch({});
        controller.clearMatchColor();
        controller.setFavoritesOnly(false);
        controller.showScope("all");
        bench.wait(400);
        QQuickItem *detail = bench.item("detailPanel");
        QQuickItem *noteArea = bench.item("noteArea");
        QObject *closeQuestion = window->findChild<QObject *>("unsavedOnClose");
        check(detail && noteArea && closeQuestion && controller.assets()->count() == 5, "the detail panel and its note box are there");
        if (detail && noteArea && closeQuestion) {
            const auto show = [&](qint64 id) {
                controller.assets()->select(controller.assets()->rowOf(id));
                bench.wait(100);
            };
            const auto noteText = [&] { return Bench::read(noteArea, "text").toString(); };
            const auto unsaved = [&] { return Bench::read(detail, "noteUnsaved").toBool(); };
            const auto savedNote = [&](qint64 id) {
                const Asset *asset = controller.library()->asset(id);
                return asset ? asset->note : QString("<gone>");
            };
            show(orange);
            {
                QSqlDatabase other = QSqlDatabase::addDatabase("QSQLITE", "interface-test-note-lock");
                other.setDatabaseName(data.path() + "/library.sqlite");
                check(other.open() && QSqlQuery(other).exec("BEGIN IMMEDIATE"), "a second connection takes the write lock again");
                noteArea->setProperty("text", "UNSAVED");
                QMetaObject::invokeMethod(detail, "saveNote");
                check(unsaved() && savedNote(orange).isEmpty(), "a note typed while the database is held is reported as not saved");
                show(green);
                check(noteText().isEmpty() && !unsaved() && Bench::read(detail, "hasNoteDrafts").toBool(),
                      "moving on shows the other asset's note and keeps the unsaved one aside");
                show(orange);
                check(noteText() == "UNSAVED" && unsaved(), "coming back brings the unsaved text and the retry button back");
                show(green);

                // Closing the window now would lose it: the window asks first.
                QMetaObject::invokeMethod(window, "close");
                // Software rendering can leave the dialog mid-transition at 300 ms.
                const bool asked = bench.waitUntil([&] {
                    return window->isVisible() && Bench::read(closeQuestion, "opened").toBool();
                }, 2000);
                check(asked && Bench::read(detail, "hasNoteDrafts").toBool(),
                      "the window asks before closing and keeps the unsaved draft");
                QMetaObject::invokeMethod(closeQuestion, "reject");
                bench.wait(400);

                QSqlQuery(other).exec("ROLLBACK");
                other.close();
            }
            QSqlDatabase::removeDatabase("interface-test-note-lock");
            QMetaObject::invokeMethod(detail, "retryNoteDrafts");
            check(savedNote(orange) == "UNSAVED" && savedNote(green).isEmpty() && !Bench::read(detail, "hasNoteDrafts").toBool(),
                  "once the database is free the note is saved, to the asset it was typed for");
            show(orange);
            check(noteText() == "UNSAVED" && !unsaved(), "and it shows as saved");
        }
    }

    // --- Stepping through "最近预览" visits every image once ---
    {
        const qint64 blue = controller.assets()->idAt(2);
        controller.clearRecent(); // Earlier parts of this test opened previews too.
        for (qint64 id : {orange, green, blue}) {
            controller.recordPreview(id);
            bench.wait(30); // Each gets a later time of its own.
        }
        controller.showScope("recent");
        check(bench.waitUntil([&] { return controller.assets()->count() == 3 && controller.assets()->idAt(0) == blue; }, 3000),
              "the recent list starts with what was previewed last");
        const auto shownId = [&] { return Bench::read(preview, "assetId").toLongLong(); };
        QMetaObject::invokeMethod(window, "openAsset", Q_ARG(QVariant, blue));
        bench.wait(600); // Longer than the list takes to move the opened image to the top.
        bench.key(Qt::Key_Right);
        bench.wait(600);
        check(shownId() == green, "the right arrow goes to the second image");
        bench.key(Qt::Key_Right);
        bench.wait(600);
        check(shownId() == orange, "and then on to the third, not back to the first");
        bench.key(Qt::Key_Right);
        bench.wait(300);
        check(shownId() == orange, "the last image is the end");
        bench.key(Qt::Key_Left);
        bench.wait(600);
        check(shownId() == green, "the left arrow walks the same order back");
        bench.key(Qt::Key_Escape);
        bench.wait(500);
        controller.showScope("all");
    }

    // --- The window's close button leaves the preview, it does not quit ---
    {
        QMetaObject::invokeMethod(window, "openAsset", Q_ARG(QVariant, orange));
        bench.wait(400);
        check(preview->isEnabled(), "the preview is open");
        window->close();
        bench.wait(400);
        check(window->isVisible() && !preview->isEnabled() && library->isEnabled(),
              "closing the window from the preview goes back to the library");
    }

    // --- Colour modes: chosen in the settings, applied at once, remembered ---
    {
        const auto dark = [&] { return window->property("darkTheme").toBool(); };
        const auto choose = [&](const char *mode) {
            QQuickItem *choice = bench.item(QString("themeChoice-") + mode);
            if (choice)
                bench.click(Bench::centre(choice));
            bench.wait(100);
            return choice != nullptr;
        };
        const QColor darkCanvas = window->color();
        check(dark(), "the interface starts dark");
        QMetaObject::invokeMethod(window, "showForReview", Q_ARG(QVariant, "settings0"));
        bench.wait(300);
        check(choose("light") && !dark() && window->color() != darkCanvas && window->color().lightness() > 200,
              "choosing the light mode repaints the window at once");
        check(controller.preference("theme") == "light", "and the choice is remembered");
        // No real desktop here, so only that it follows what Qt reports.
        check(choose("system") && controller.preference("theme") == "system"
              && dark() == (QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Light),
              "following the system uses the system's colour scheme");
        check(choose("dark") && dark() && window->color() == darkCanvas, "the dark mode comes back unchanged");
        bench.key(Qt::Key_Escape);
        bench.wait(300);
    }

    // --- Thumbnails are as wide as the size slider says, not a share of the row ---
    {
        QQuickItem *view = bench.item("assetGridView");
        const QVariant before = Bench::read(library, "tileSize");
        const auto cellAt = [&](int size) {
            QQmlProperty::write(library, "tileSize", size);
            bench.wait(50);
            return Bench::read(view, "cellWidth").toInt();
        };
        check(view && cellAt(250) == 250 && cellAt(257) == 257 && cellAt(263) == 263,
              "a small change of the size slider changes the thumbnails by as much");
        check(view && view->x() >= 12 && view->x() + view->width() <= library->width(),
              "and the rows stay inside the page");
        QQmlProperty::write(library, "tileSize", before);
    }

    QTextStream(bench.failures ? stderr : stdout)
        << (bench.failures ? "interface test FAILED\n" : "interface test passed\n");
    Q_UNUSED(app)
    return bench.failures ? 1 : 0;
}

} // namespace hdr
