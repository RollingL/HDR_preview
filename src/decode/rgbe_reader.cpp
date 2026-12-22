#include "rgbe_reader.h"
#include "parallel.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace hdr {

namespace {

constexpr qint64 FetchBytes = 16LL * 1024 * 1024;
constexpr qint64 LongestHeader = 64 * 1024;

// What an exponent byte multiplies the three colour bytes with.
const std::array<float, 256> &exponentScale()
{
    static const std::array<float, 256> table = [] {
        std::array<float, 256> values{};
        for (int exponent = 1; exponent < 256; ++exponent)
            values[size_t(exponent)] = std::ldexp(1.f, exponent - (128 + 8));
        return values;
    }();
    return table;
}

enum class Row { Complete, Unfinished, Broken };

bool isPacked(const uchar *row, int width)
{
    return width >= 8 && width <= 0x7fff && row[0] == 2 && row[1] == 2 && !(row[2] & 0x80);
}

// Finds out how many bytes a row takes, without decoding it.
Row measureRow(const uchar *row, size_t available, int width, size_t *length)
{
    if (available < 4)
        return Row::Unfinished;
    if (!isPacked(row, width)) {
        *length = size_t(width) * 4;
        return available < *length ? Row::Unfinished : Row::Complete;
    }
    if ((row[2] << 8 | row[3]) != width)
        return Row::Broken;
    size_t at = 4;
    for (int channel = 0; channel < 4; ++channel) {
        for (int x = 0; x < width;) {
            if (at + 2 > available)
                return Row::Unfinished;
            const int code = row[at];
            const int count = code > 128 ? code - 128 : code;
            if (count == 0 || count > width - x)
                return Row::Broken;
            at += code > 128 ? 2 : size_t(count) + 1;
            x += count;
        }
    }
    *length = at;
    return at > available ? Row::Unfinished : Row::Complete;
}

// `planes` holds the four channels one after the other.
void unpackRow(const uchar *row, int width, uchar *planes)
{
    const uchar *source = row + 4;
    for (int channel = 0; channel < 4; ++channel) {
        for (int x = 0; x < width;) {
            const int code = *source++;
            if (code > 128) {
                std::memset(planes + x, *source++, size_t(code - 128));
                x += code - 128;
            } else {
                std::memcpy(planes + x, source, size_t(code));
                source += code;
                x += code;
            }
        }
        planes += width;
    }
}

} // namespace

RgbeReader::~RgbeReader()
{
    if (coming_.valid())
        coming_.wait(); // It reads from file_.
}

bool RgbeReader::open(const QString &path, int width, int height)
{
    width_ = width;
    file_.setFileName(path);
    if (!file_.open(QIODevice::ReadOnly | QIODevice::Unbuffered))
        return false;
    const QByteArray start = file_.read(LongestHeader);
    // The header is text and ends with an empty line; the size follows.
    qsizetype line = start.indexOf('\n') + 1;
    while (line > 0 && line < start.size()) {
        const qsizetype end = start.indexOf('\n', line);
        if (end < 0)
            return false;
        const bool empty = end == line || (end == line + 1 && start[line] == '\r');
        line = end + 1;
        if (empty)
            break;
    }
    const qsizetype end = start.indexOf('\n', line);
    if (line <= 0 || end < 0)
        return false;
    int rows = 0, columns = 0;
    const QByteArray size = start.mid(line, end - line);
    if (std::sscanf(size.constData(), "-Y %d +X %d", &rows, &columns) != 2 || columns != width || rows != height)
        return false;
    // No row takes more: two bytes per value, when nothing repeats and it was
    // packed badly.
    room_ = size_t(width) * 8 + 4;
    // No more than the file needs: thumbnails are made of thousands of files,
    // and most are not that large.
    fetchBytes_ = std::clamp(file_.size() - start.size(), LongestHeader, FetchBytes);
    for (Stretch *stretch : {&current_, &next_})
        stretch->bytes = std::unique_ptr<uchar[]>(new uchar[room_ + size_t(fetchBytes_)]);
    current_.begin = room_;
    current_.end = room_ + size_t(start.size() - end - 1);
    std::copy(start.begin() + end + 1, start.end(), current_.bytes.get() + room_);
    startFetching();
    return true;
}

void RgbeReader::startFetching()
{
    coming_ = std::async(std::launch::async, [this] {
        return file_.read(reinterpret_cast<char *>(next_.bytes.get() + room_), fetchBytes_);
    });
}

// Moves on to the next stretch of the file. False at its end.
bool RgbeReader::fetch()
{
    if (!coming_.valid())
        return false;
    const qint64 count = coming_.get();
    const size_t left = current_.end - current_.begin;
    if (count <= 0 || left > room_)
        return false;
    next_.begin = room_ - left;
    next_.end = room_ + size_t(count);
    std::memcpy(next_.bytes.get() + next_.begin, current_.bytes.get() + current_.begin, left);
    std::swap(current_, next_);
    startFetching();
    return true;
}

bool RgbeReader::readRows(int rows, float *rgb)
{
    // Where each row starts has to be found one after the other; that only
    // looks at the lengths and is quick. The unpacking is shared out.
    int ready = 0;
    while (ready < rows) {
        starts_.clear();
        Row state = Row::Unfinished;
        size_t at = current_.begin;
        while (ready + int(starts_.size()) < rows) {
            size_t length = 0;
            state = measureRow(current_.bytes.get() + at, current_.end - at, width_, &length);
            if (state != Row::Complete)
                break;
            starts_.push_back(at);
            at += length;
        }
        if (state == Row::Broken)
            return false;
        parallelRows(int(starts_.size()), [&](int first, int last) {
            const std::array<float, 256> &scales = exponentScale();
            std::vector<uchar> planes(size_t(width_) * 4);
            for (int index = first; index < last; ++index) {
                const uchar *row = current_.bytes.get() + starts_[size_t(index)];
                float *target = rgb + (size_t(ready) + size_t(index)) * size_t(width_) * 3;
                const bool packed = isPacked(row, width_);
                if (packed)
                    unpackRow(row, width_, planes.data());
                const uchar *red = packed ? planes.data() : row;
                const size_t channel = packed ? size_t(width_) : 1;
                const size_t step = packed ? 1 : 4;
                for (int x = 0; x < width_; ++x, red += step, target += 3) {
                    const float scale = scales[red[channel * 3]];
                    target[0] = red[0] * scale;
                    target[1] = red[channel] * scale;
                    target[2] = red[channel * 2] * scale;
                }
            }
        }, 1);
        ready += int(starts_.size());
        current_.begin = at;
        if (ready < rows && !fetch())
            return false;
    }
    return true;
}

} // namespace hdr
