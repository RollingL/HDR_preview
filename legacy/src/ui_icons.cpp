#include "ui_icons.h"
#include "ui_tokens.h"
#include <QFile>
#include <QCryptographicHash>
#include <QIconEngine>
#include <QHash>
#include <QPainter>
#include <QPixmap>
#include <QPixmapCache>
#include <QSvgRenderer>

// Explicit initialization retains this resource object when hdr_gallery is static.
static void initializeIconResources() { Q_INIT_RESOURCE(icons); }

namespace hdr::ui {
namespace {
class VectorIconEngine final : public QIconEngine {
public:
    VectorIconEngine(QByteArray svg, QColor color, int size)
        : svg_(std::move(svg)), color_(std::move(color)), size_(size),
          sourceKey_(QString::fromLatin1(QCryptographicHash::hash(svg_, QCryptographicHash::Sha256).toHex())) {}
    QIconEngine *clone() const override { return new VectorIconEngine(svg_, color_, size_); }
    QString key() const override { return QStringLiteral("HDRShelfLucide"); }
    QSize actualSize(const QSize &size, QIcon::Mode, QIcon::State) override { return size; }
    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override {
        const qreal scale = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
        painter->drawPixmap(rect.topLeft(), scaledPixmap(rect.size(), mode, state, scale));
    }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override {
        return scaledPixmap(size, mode, state, 1.0);
    }
    QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
        const QSize logical = size.isEmpty() ? QSize(size_, size_) : size;
        const QColor color = mode == QIcon::Disabled ? QColor(TextMuted)
            : (color_.isValid() ? color_ : (mode == QIcon::Selected ? QColor(Qt::white) : QColor(TextSecondary)));
        const QString key = QStringLiteral("hdr-lucide:%1:%2:%3x%4:%5:%6:%7")
            .arg(sourceKey_, color.name(QColor::HexArgb))
            .arg(logical.width()).arg(logical.height()).arg(scale, 0, 'g', 12)
            .arg(static_cast<int>(mode)).arg(static_cast<int>(state));
        QPixmap image;
        if (QPixmapCache::find(key, &image)) return image;
        image = QPixmap((logical * scale).expandedTo(QSize(1, 1)));
        image.setDevicePixelRatio(scale);
        image.fill(Qt::transparent);
        QByteArray source = svg_;
        source.replace("currentColor", color.name().toUtf8());
        QSvgRenderer renderer(source);
        {
            QPainter painter(&image);
            if (mode == QIcon::Disabled) painter.setOpacity(.55);
            renderer.render(&painter, QRect(QPoint(), logical));
        }
        QPixmapCache::insert(key, image);
        return image;
    }

private:
    QByteArray svg_;
    QColor color_;
    int size_;
    QString sourceKey_;
};
}
QIcon icon(QStringView name, QColor color, int size) {
    static const bool initialized = [] { initializeIconResources(); return true; }();
    Q_UNUSED(initialized);
    QString asset = name.toString();
    if (asset == QStringLiteral("more-horizontal")) asset = QStringLiteral("ellipsis");
    // GUI-thread-only icons share engines across toolbar and delegate repaints.
    static QHash<QString, QIcon> cache;
    const QString key = asset + (color.isValid() ? color.name(QColor::HexArgb) : QStringLiteral("auto")) + QString::number(size);
    const auto cached = cache.constFind(key);
    if (cached != cache.cend()) return *cached;
    QFile file(QStringLiteral(":/icons/%1.svg").arg(asset));
    if (!file.open(QIODevice::ReadOnly)) return {};
    QIcon result(new VectorIconEngine(file.readAll(), std::move(color), size));
    cache.insert(key, result);
    return result;
}
}
