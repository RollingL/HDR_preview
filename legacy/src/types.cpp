#include "types.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QTimeZone>
#include <QFile>
#include <cmath>
#include <algorithm>
#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <sys/stat.h>
#endif
namespace hdr {
QString normalizedPath(const QString &path) {
    QFileInfo f(path);
    QString p = f.canonicalFilePath();
    if (p.isEmpty()) p = f.absoluteFilePath();
    p = QDir::cleanPath(QDir::fromNativeSeparators(p));
#ifdef Q_OS_WIN
    p = p.toCaseFolded();
#endif
    return p;
}
QString displayPathForFile(const QString &path) {
    QString result;
#ifdef Q_OS_WIN
    const auto native = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
    HANDLE handle = CreateFileW(reinterpret_cast<LPCWSTR>(native.utf16()), 0,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle != INVALID_HANDLE_VALUE) {
        const DWORD length = GetFinalPathNameByHandleW(handle, nullptr, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
        if (length) {
            std::wstring buffer(length, L'\0');
            const DWORD written = GetFinalPathNameByHandleW(handle, buffer.data(), length, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
            if (written && written < length) result = QString::fromWCharArray(buffer.data(), written);
        }
        CloseHandle(handle);
    }
    result = QDir::fromNativeSeparators(result);
    if (result.startsWith("//?/UNC/")) result = "//" + result.mid(8);
    else if (result.startsWith("//?/")) result = result.mid(4);
#else
    result = QFileInfo(path).canonicalFilePath();
#endif
    if (result.isEmpty()) result = QFileInfo(path).absoluteFilePath();
    return QDir::cleanPath(QDir::fromNativeSeparators(result));
}
bool inside(const QString &path, const QString &root) {
    return path == root || path.startsWith(root.endsWith('/') ? root : root + '/');
}
QString physicalIdentity(const QString &path) {
#ifdef Q_OS_WIN
    HANDLE h = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), 0,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    BY_HANDLE_FILE_INFORMATION info{};
    bool ok = GetFileInformationByHandle(h, &info);
    CloseHandle(h);
    if (!ok) return {};
    return QString::number(info.dwVolumeSerialNumber) + ':' + QString::number((quint64(info.nFileIndexHigh) << 32) | info.nFileIndexLow);
#else
    struct stat s{};
    if (::stat(QFile::encodeName(path).constData(), &s)) return {};
    return QString::number(quint64(s.st_dev)) + ':' + QString::number(quint64(s.st_ino));
#endif
}
QString fileVersion(const QString &path) {
    QFileInfo f(path);
    if (!f.exists() || !f.isFile()) return {};
    QString stamp = QString::number(f.size()) + ':' + QString::number(f.lastModified(QTimeZone::UTC).toMSecsSinceEpoch());
#ifdef Q_OS_WIN
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if(GetFileAttributesExW(reinterpret_cast<LPCWSTR>(path.utf16()),GetFileExInfoStandard,&data)) {
        stamp += ':' + QString::number((quint64(data.ftLastWriteTime.dwHighDateTime)<<32)|data.ftLastWriteTime.dwLowDateTime);
    }
#else
    struct stat s{};
    if (::stat(QFile::encodeName(path).constData(), &s) == 0) {
#ifdef Q_OS_MACOS
        stamp += ':' + QString::number(s.st_mtimespec.tv_nsec) + ':' + QString::number(s.st_ctimespec.tv_sec) + ':' + QString::number(s.st_ctimespec.tv_nsec);
#else
        stamp += ':' + QString::number(s.st_mtim.tv_nsec) + ':' + QString::number(s.st_ctim.tv_sec) + ':' + QString::number(s.st_ctim.tv_nsec);
#endif
    }
#endif
    return stamp + ':' + physicalIdentity(path);
}
QString cacheKey(const QString &path, const QString &version) {
    return QString::fromLatin1(QCryptographicHash::hash((path + '\n' + version + "\ndecode-v1:reinhard:srgb").toUtf8(), QCryptographicHash::Sha256).toHex());
}
static float clean(float v) { return std::isfinite(v) ? std::max(0.f, v) : 0.f; }
void toneMapRow(const float *rgba, uchar *destination, int width, float gain, bool reinhard) {
    for (int x = 0; x < width; ++x, rgba += 4, destination += 4) {
        for (int c = 0; c < 3; ++c) {
            double v = double(clean(rgba[c])) * gain;
            v = reinhard ? v / (1. + v) : std::min(1., v);
            v = v <= .0031308 ? 12.92 * v : 1.055 * std::pow(v, 1. / 2.4) - .055;
            destination[c] = uchar(std::clamp(std::lround(v * 255.), 0L, 255L));
        }
        destination[3] = uchar(std::clamp(clean(rgba[3]), 0.f, 1.f) * 255.f + .5f);
    }
}
QImage toneMap(const FloatImage &src, double ev, bool reinhard, const Cancel &cancel) {
    if (src.width <= 0 || src.height <= 0 || src.pixels.size() != qint64(src.width) * src.height * 4) return {};
    QImage out(src.width, src.height, QImage::Format_RGBA8888);
    if(out.isNull()) return {};
    const float gain = float(std::exp2(std::clamp(ev, -10., 10.)));
    for (int y = 0; y < src.height; ++y) {
        if(cancel && cancel->load(std::memory_order_relaxed)) return {};
        toneMapRow(src.pixels.constData() + qint64(y) * src.width * 4, out.scanLine(y), src.width, gain, reinhard);
    }
    return out;
}
double autoExposure(const FloatImage &src) {
    double sum = 0; qint64 count = 0;
    for (qsizetype i = 0; i + 3 < src.pixels.size(); i += 4) {
        if (src.pixels[i+3] <= 0) continue;
        double lum = .2126 * clean(src.pixels[i]) + .7152 * clean(src.pixels[i+1]) + .0722 * clean(src.pixels[i+2]);
        sum += std::log(std::max(lum, 1e-6)); ++count;
    }
    return count ? std::clamp(std::log2(.18 / std::exp(sum / count)), -10., 10.) : 0.;
}
QString humanSize(qint64 n) {
    if (n < 1024) return QString::number(n) + " B";
    if (n < 1024*1024) return QString::number(n / 1024., 'f', 1) + " KB";
    if (n < 1024LL*1024*1024) return QString::number(n / (1024.*1024), 'f', 1) + " MB";
    return QString::number(n / (1024.*1024*1024), 'f', 2) + " GB";
}
}
