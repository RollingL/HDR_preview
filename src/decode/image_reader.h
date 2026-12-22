#pragma once
#include <QString>
#include <functional>
#include <memory>
#include <vector>

namespace hdr {

struct SourceInfo {
    int width = 0;
    int height = 0;
    int channels = 0;
    QString format;      // "hdr" or "exr"
    QString pixelType;   // e.g. "half", "float", "rgbe"
    qint64 pixelBytes() const { return qint64(width) * height * 4 * qint64(sizeof(float)); }
};

struct ReadError {
    QString code;    // missing, permission, corrupt, unsupported, interrupted, cancelled
    QString message; // shown to the user
};

inline constexpr int MaxImageEdge = 65536;
inline constexpr qint64 MaxPixelBytes = 16LL * 1024 * 1024 * 1024;

// Reads Radiance HDR and plain OpenEXR (RGB, RGBA or single channel; one part;
// not deep). Output is linear RGBA float with premultiplied alpha.
class ImageReader {
public:
    ImageReader();
    ~ImageReader();

    // Opens and validates the file. `threads` caps the codec's worker threads.
    bool open(const QString &path, int threads, ReadError *error);
    const SourceInfo &info() const { return info_; }

    // Decodes the whole image into `rgba` (info().pixelBytes() bytes).
    // `progress` receives the number of finished rows and returns false to stop.
    bool read(float *rgba, const std::function<bool(int rows)> &progress, ReadError *error);

    // Decodes straight into a smaller picture, at most `maximumWidth` wide, by
    // averaging whole blocks of pixels. Never holds the full image in memory,
    // so it suits thumbnails of very large files.
    bool readReduced(int maximumWidth, std::vector<float> *rgba, int *width, int *height, ReadError *error);

private:
    // Hands out the image band by band in the file's own channel layout.
    bool readBands(const std::function<bool(const float *band, int firstRow, int lastRow)> &consume, bool passing, ReadError *error);

    struct Private;
    std::unique_ptr<Private> d;
    SourceInfo info_;
};

// Whether the plain bytes of the file can be read from start to end. To the
// image codecs a network drive that goes away half way looks like a damaged
// file; this tells the two apart.
bool readableToTheEnd(const QString &path);
// The error for a file that is not.
ReadError interruptedError();

} // namespace hdr
