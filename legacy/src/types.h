#pragma once
#include <QImage>
#include <QJsonObject>
#include <QRect>
#include <QString>
#include <QVector>
#include <atomic>
#include <memory>
namespace hdr {
struct Entry {
    qint64 id = 0, size = 0, modified = 0;
    QString path, displayPath, version, format, error, status = "pending", hash, color;
    int width = 0, height = 0, channels = 0;
    bool favorite = false;
};
using Entries = QVector<Entry>;
struct FloatImage {
    int width = 0, height = 0;
    QRect region;
    QVector<float> pixels; // straight-alpha, linear Rec.709 RGBA
};
struct DecodeResult {
    quint64 id = 0;
    QString path, version, error, code, cacheKey;
    QJsonObject metadata;
    std::shared_ptr<FloatImage> image;
    bool preview = false;
};
using Cancel = std::shared_ptr<std::atomic_bool>;
QString normalizedPath(const QString &path);
QString displayPathForFile(const QString &path);
inline QString entryDisplayPath(const Entry &entry) { return entry.displayPath.isEmpty() ? entry.path : entry.displayPath; }
bool inside(const QString &path, const QString &root);
QString fileVersion(const QString &path);
QString physicalIdentity(const QString &path);
QString cacheKey(const QString &path, const QString &version);
void toneMapRow(const float *rgba, uchar *destination, int width, float gain, bool reinhard);
QImage toneMap(const FloatImage &src, double ev, bool reinhard, const Cancel &cancel = {});
double autoExposure(const FloatImage &src);
QString humanSize(qint64 bytes);
}
Q_DECLARE_METATYPE(hdr::Entries)
Q_DECLARE_METATYPE(hdr::DecodeResult)
