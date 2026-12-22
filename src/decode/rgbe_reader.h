#pragma once
#include <QFile>
#include <QString>
#include <future>
#include <memory>
#include <vector>

namespace hdr {

// Reads the pixels of a Radiance .hdr file on several CPU cores. The general
// reader (OpenImageIO) fetches them two bytes at a time on a single core,
// which made .hdr files several times slower to open than EXR.
//
// It only knows the ordinary layout. Whenever anything looks different it
// says no, and the caller goes on with the general reader, which also words
// the error when the file really is damaged.
class RgbeReader {
public:
    ~RgbeReader();

    // `width` and `height` as the general reader found them.
    bool open(const QString &path, int width, int height);

    // Decodes the next `rows` rows into `rgb` (three floats per pixel).
    // After a failure nothing more can be read.
    bool readRows(int rows, float *rgb);

private:
    bool fetch();
    void startFetching();

    // A stretch of the file. The room in front of it takes the beginning of a
    // row that was cut off at the end of the stretch before.
    struct Stretch {
        std::unique_ptr<uchar[]> bytes;
        size_t begin = 0; // the first byte not decoded yet
        size_t end = 0;
    };

    QFile file_;
    int width_ = 0;
    size_t room_ = 0;
    qint64 fetchBytes_ = 0;
    Stretch current_;
    Stretch next_; // filled in the background while current_ is decoded
    std::future<qint64> coming_;
    std::vector<size_t> starts_;
};

} // namespace hdr
