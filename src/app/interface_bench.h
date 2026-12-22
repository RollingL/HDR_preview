#pragma once
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTextStream>
#include <QTimer>
#include <QWheelEvent>
#include <functional>
#include <qpa/qwindowsysteminterface.h>

// Shared by the parts of --interface-test.
namespace hdr {

class AppController;
class FileController;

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

inline void writeFile(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.write(contents);
}

// A tiny Radiance picture of one colour; rows this narrow are stored unpacked.
inline void writePicture(const QString &path, char red, char green, char blue)
{
    QByteArray contents("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 4\n");
    for (int pixel = 0; pixel < 8; ++pixel)
        contents.append(red).append(green).append(blue).append(char(128));
    writeFile(path, contents);
}

// The asset list and the duplicates dialog with enough in them to scroll.
// Adds pictures to `folder`, which belongs to the library.
void checkLongLists(Bench &bench, AppController &controller, FileController &files, const QString &folder);

} // namespace hdr
