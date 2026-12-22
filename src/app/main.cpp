#include "app_controller.h"
#include "decode_worker.h"
#include "file_controller.h"
#include "preview_item.h"
#include "self_test.h"
#include "single_instance.h"
#include "thumbnail_worker.h"
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <cstring>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

namespace {

bool hasSwitch(int argc, char **argv, const char *name)
{
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], name) == 0)
            return true;
    }
    return false;
}

// Shown when the library is open in a window that does not answer.
void reportAlreadyRunning()
{
    const char16_t text[] = u"HDR Shelf 已经在运行，但它现在没有回应。\n请先关掉它（或在任务管理器里结束 HDRShelf），再重新打开。";
#ifdef Q_OS_WIN
    MessageBoxW(nullptr, reinterpret_cast<const wchar_t *>(text), L"HDR Shelf", MB_OK | MB_ICONINFORMATION);
#else
    qWarning("%s", qPrintable(QString::fromUtf16(text)));
#endif
}

// Tells the window when the application as a whole is asked to quit, which
// reaches it as the same close request as a click on its close button.
class QuitWatcher : public QObject
{
public:
    explicit QuitWatcher(QQuickWindow *window)
        : QObject(window)
        , window_(window)
    {
    }

    void mark() const
    {
        window_->setProperty("quitting", true);
    }

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::Quit)
            mark();
        return false;
    }

private:
    QQuickWindow *window_;
};

#ifdef Q_OS_WIN
// Matches the native Windows 11 title bar to the window's theme (Main.qml's
// darkTheme and captionColor) while keeping native snap layouts, shadows and
// resizing intact. Harmlessly ignored on older Windows builds that do not
// recognise these DWM attributes.
void applyTitleBar(QQuickWindow *window)
{
    if (!window || QGuiApplication::platformName() != QLatin1String("windows"))
        return;
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd)
        return;
    // Also decides whether the caption text and buttons are light or dark.
    const BOOL dark = window->property("darkTheme").toBool() ? TRUE : FALSE;
    constexpr DWORD kImmersiveDarkMode = 20;
    constexpr DWORD kCaptionColor = 35;
    DwmSetWindowAttribute(hwnd, kImmersiveDarkMode, &dark, sizeof(dark));
    const QColor color = window->property("captionColor").value<QColor>();
    const COLORREF caption = RGB(color.red(), color.green(), color.blue());
    DwmSetWindowAttribute(hwnd, kCaptionColor, &caption, sizeof(caption));
}
#endif

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication::setOrganizationName("HDRShelf");
    QCoreApplication::setApplicationName("HDRShelf");
    QCoreApplication::setApplicationVersion(QStringLiteral(HDRSHELF_VERSION));

    // Helper modes that need no window.
    if (hasSwitch(argc, argv, hdr::DecodeWorkerSwitch)) {
        QCoreApplication app(argc, argv);
        return hdr::runDecodeWorker();
    }
    if (hasSwitch(argc, argv, hdr::ThumbnailWorkerSwitch)) {
        QCoreApplication app(argc, argv);
        return hdr::runThumbnailWorker();
    }
    if (hasSwitch(argc, argv, "--self-test")) {
        QCoreApplication app(argc, argv);
        return hdr::runDecodeSelfTest();
    }

    QGuiApplication app(argc, argv);
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/HDRShelf.ico")));
    QQuickStyle::setStyle("Basic");
    // The default theme; Theme.qml switches this when another one is chosen.
    app.styleHints()->setColorScheme(Qt::ColorScheme::Dark);
    // The system's interface font at a fixed size, so layouts match everywhere.
    QFont font = app.font();
#ifdef Q_OS_WIN
    font.setFamilies({"Segoe UI Variable Text", "Segoe UI", "Microsoft YaHei UI"});
#endif
    font.setPixelSize(13);
    app.setFont(font);
    // Automated checks run without a display or GPU; draw with the CPU there.
    if (QGuiApplication::platformName() == "offscreen")
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);

    if (app.arguments().contains("--render-test"))
        return hdr::runRenderSelfTest(app);
    if (app.arguments().contains("--controller-test"))
        return hdr::runControllerSelfTest(app);
    if (app.arguments().contains("--interface-test"))
        return hdr::runInterfaceSelfTest(app);

    if (const qsizetype index = app.arguments().indexOf("--load-test"); index > 0 && index + 1 < app.arguments().size())
        return hdr::runLoadTest(app, app.arguments().at(index + 1), app.arguments().value(index + 2));

    // Opening an image from the file manager starts the app inside the image's
    // folder, and Windows does not let anybody rename or move a folder that is
    // some program's current one. So this moves out of it; paths on the command
    // line still count from where the app was started.
    const QDir startedIn = QDir::current();
    QDir::setCurrent(QCoreApplication::applicationDirPath());

    // The catalogue lives in the user's local app data. Automated runs and
    // --data-dir keep away from it.
    QTemporaryDir scratch;
    // The user may have chosen another place for it in the settings.
    QString dataDirectory = hdr::AppController::defaultDataFolder();
    if (const QString chosen = hdr::AppController::configuredDataFolder(); !chosen.isEmpty())
        dataDirectory = chosen;
    if (const qsizetype index = app.arguments().indexOf("--data-dir"); index > 0 && index + 1 < app.arguments().size())
        dataDirectory = startedIn.absoluteFilePath(app.arguments().at(index + 1));
    else if (app.arguments().contains("--smoke-test"))
        dataDirectory = scratch.path();
    // HDR Shelf 0.5.x kept its data one level up. --import-legacy <dir> names
    // another place, for trying the import with scratch data.
    QString legacyDirectory;
    if (const qsizetype index = app.arguments().indexOf("--import-legacy"); index > 0 && index + 1 < app.arguments().size())
        legacyDirectory = startedIn.absoluteFilePath(app.arguments().at(index + 1));
    else if (!app.arguments().contains("--data-dir") && !app.arguments().contains("--smoke-test"))
        legacyDirectory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QUrl initialSource;
    for (const QString &argument : app.arguments().mid(1)) {
        const QString path = startedIn.absoluteFilePath(argument);
        if (!argument.startsWith("--") && !argument.endsWith(".png") && QFileInfo(path).isFile())
            initialSource = QUrl::fromLocalFile(path);
    }

    // One window per data folder: a second one would work on its own copy of
    // the catalogue and overwrite what the first saves.
    hdr::SingleInstance instance(dataDirectory);
    if (instance.acquire() == hdr::SingleInstance::Result::Taken) {
        if (instance.notifyOwner(initialSource.toLocalFile()))
            return 0;
        // No answer: the owner may be closing right now (a restart). Wait for that.
        if (instance.acquire(5000) == hdr::SingleInstance::Result::Taken) {
            reportAlreadyRunning();
            return 2;
        }
    }

    hdr::AppController controller(dataDirectory);
    if (!legacyDirectory.isEmpty())
        controller.importLegacy(legacyDirectory);
    hdr::FileController files(&controller);
    // --add-folder <dir>: used by scripted runs to fill a scratch library.
    if (const qsizetype index = app.arguments().indexOf("--add-folder"); index > 0 && index + 1 < app.arguments().size())
        controller.addFolder(QUrl::fromLocalFile(startedIn.absoluteFilePath(app.arguments().at(index + 1))));

    // --theme dark|light|system: scripted runs review a colour mode this way.
    if (const qsizetype index = app.arguments().indexOf("--theme"); index > 0 && index + 1 < app.arguments().size())
        controller.setPreference("theme", app.arguments().at(index + 1));

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("app", &controller);
    engine.rootContext()->setContextProperty("files", &files);
    engine.setInitialProperties({{"initialSource", initialSource}});
    engine.loadFromModule("HDRShelf", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;
    if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst())) {
        auto *watcher = new QuitWatcher(window);
        app.installEventFilter(watcher);
        // Signing out or shutting down asks the windows to close as well.
        QObject::connect(&app, &QGuiApplication::commitDataRequest, watcher, [watcher] { watcher->mark(); });
    }
#ifdef Q_OS_WIN
    if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst())) {
        applyTitleBar(window);
        // The window's colour changes with the theme. Its other properties may
        // still be settling at that moment, so they are read one turn later.
        QObject::connect(window, &QQuickWindow::colorChanged, window, [window] {
            QTimer::singleShot(0, window, [window] { applyTitleBar(window); });
        });
    }
#endif
    // Started a second time: come to the front, and open the file it was started with.
    QObject::connect(&instance, &hdr::SingleInstance::activated, &app, [&engine](const QString &file) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        if (!window)
            return;
        if (window->visibility() == QWindow::Minimized)
            window->showNormal();
        window->raise();
        window->requestActivate();
        if (!file.isEmpty())
            QMetaObject::invokeMethod(window, "openFile", Q_ARG(QVariant, QUrl::fromLocalFile(file)));
    });

    // --screenshot <file.png>: save the window once the image is sharp, then quit.
    // Used to review the interface without clicking through it by hand.
    if (const qsizetype index = app.arguments().indexOf("--screenshot"); index > 0 && index + 1 < app.arguments().size()) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        auto *preview = window ? window->findChild<hdr::PreviewItem *>() : nullptr;
        if (!window || !preview)
            return 1;
        const QString target = startedIn.absoluteFilePath(app.arguments().at(index + 1));
        // --window <width>x<height>: review the layout at that window size.
        if (const qsizetype sizeIndex = app.arguments().indexOf("--window"); sizeIndex > 0) {
            const QStringList size = app.arguments().value(sizeIndex + 1).split('x');
            if (size.size() == 2)
                window->resize(size[0].toInt(), size[1].toInt());
        }
        // Optional: --select <row> picks an asset first, --open shows it in the preview,
        // --show menu|name|duplicates opens that menu or dialog before the picture is taken.
        const qsizetype selectIndex = app.arguments().indexOf("--select");
        const int row = selectIndex > 0 ? app.arguments().value(selectIndex + 1).toInt() : 0;
        const bool open = app.arguments().contains("--open");
        const qsizetype showIndex = app.arguments().indexOf("--show");
        const QString show = showIndex > 0 ? app.arguments().value(showIndex + 1) : QString();
        auto *poll = new QTimer(&app);
        auto *prepared = new bool(false);
        QObject::connect(poll, &QTimer::timeout, &app, [=, &app, &controller] {
            if (controller.busy())
                return;
            if (!*prepared) {
                *prepared = true;
                if (preview->source().isEmpty()) {
                    controller.assets()->select(row);
                    if (open)
                        QMetaObject::invokeMethod(window, "openAsset",
                                                  Q_ARG(QVariant, controller.assets()->currentId()));
                }
                return;
            }
            if (preview->source().isEmpty() || preview->sharp() || preview->degraded() || preview->status() == hdr::PreviewItem::Error) {
                poll->stop();
                if (!show.isEmpty())
                    QMetaObject::invokeMethod(window, "showForReview", Q_ARG(QVariant, show));
                QTimer::singleShot(show.isEmpty() ? 400 : 900, &app, [=, &app] {
                    window->grabWindow().save(target);
                    delete prepared;
                    app.quit();
                });
            }
        });
        poll->start(100);
    }

    if (app.arguments().contains("--smoke-test")) {
        // The portable package must include both image format plugins.
        if (app.windowIcon().pixmap(16).isNull() || app.windowIcon().pixmap(256).isNull()
            || QImage(QStringLiteral(":/icons/colorWheel.svg")).isNull()) {
            qWarning("Could not load application or colour icons");
            return 1;
        }
        QTimer::singleShot(500, &app, &QCoreApplication::quit);
    }
    return app.exec();
}
