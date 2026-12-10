#include "self_test.h"
#include "decode_client.h"
#include "pixel_math.h"
#include "preview_item.h"
#include <OpenImageIO/imageio.h>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QImage>
#include <cmath>
#include <functional>

namespace hdr {

namespace {

QTextStream &out()
{
    static QTextStream stream(stdout);
    return stream;
}

// Four quadrants with distinct, partly very bright colours.
struct Quadrant {
    float r, g, b;
};
constexpr Quadrant Quadrants[4] = {
    {0.50f, 0.25f, 2.00f}, // top left
    {4.00f, 0.10f, 0.00f}, // top right
    {0.02f, 0.80f, 0.30f}, // bottom left
    {1.00f, 1.00f, 1.00f}, // bottom right
};

std::vector<float> quadrantImage(int width, int height, int channels)
{
    std::vector<float> pixels(size_t(width) * height * channels);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const Quadrant &q = Quadrants[(y >= height / 2 ? 2 : 0) + (x >= width / 2 ? 1 : 0)];
            float *p = pixels.data() + (size_t(y) * width + x) * channels;
            p[0] = q.r;
            p[1] = q.g;
            p[2] = q.b;
            if (channels == 4)
                p[3] = 1.f;
        }
    }
    return pixels;
}

bool writeImage(const QString &path, int width, int height, int channels, OIIO::TypeDesc type)
{
    auto output = OIIO::ImageOutput::create(path.toStdString());
    if (!output)
        return false;
    const auto pixels = quadrantImage(width, height, channels);
    const OIIO::ImageSpec spec(width, height, channels, type);
    return output->open(path.toStdString(), spec)
        && output->write_image(OIIO::TypeFloat, pixels.data())
        && output->close();
}

bool decodeAndCheck(const QString &path, float tolerance)
{
    DecodeClient client;
    std::shared_ptr<DecodedImage> image;
    QString failure;
    QEventLoop loop;
    QObject::connect(&client, &DecodeClient::finished, &loop, [&](std::shared_ptr<DecodedImage> result) {
        image = std::move(result);
        loop.quit();
    });
    QObject::connect(&client, &DecodeClient::failed, &loop, [&](const QString &code, const QString &message) {
        failure = code + ": " + message;
        loop.quit();
    });
    QTimer::singleShot(30000, &loop, &QEventLoop::quit);
    client.start(path);
    loop.exec();
    if (!image) {
        out() << "FAIL " << path << " " << (failure.isEmpty() ? "timeout" : failure) << Qt::endl;
        return false;
    }
    const int width = image->info.width, height = image->info.height;
    for (int index = 0; index < 4; ++index) {
        const int x = width / 4 + (index % 2) * width / 2;
        const int y = height / 4 + (index / 2) * height / 2;
        const float *pixel = image->pixels() + (size_t(y) * width + x) * 4;
        const Quadrant &expected = Quadrants[index];
        const float reference[4] = {expected.r, expected.g, expected.b, 1.f};
        for (int c = 0; c < 4; ++c) {
            if (std::abs(pixel[c] - reference[c]) > tolerance * std::max(1.f, reference[c])) {
                out() << "FAIL " << path << " quadrant " << index << " channel " << c << ": " << pixel[c]
                      << " expected " << reference[c] << Qt::endl;
                return false;
            }
        }
    }
    out() << "ok   decode " << image->info.format << " " << width << "x" << height << Qt::endl;
    return true;
}

bool closeTo(QRgb actual, const Quadrant &linear, double ev, ToneMapping mapping, const QString &label)
{
    const double gain = exposureGain(ev);
    const int expected[3] = {
        int(std::lround(displayValue(linear.r * gain, mapping) * 255)),
        int(std::lround(displayValue(linear.g * gain, mapping) * 255)),
        int(std::lround(displayValue(linear.b * gain, mapping) * 255)),
    };
    const int got[3] = {qRed(actual), qGreen(actual), qBlue(actual)};
    for (int c = 0; c < 3; ++c) {
        if (std::abs(got[c] - expected[c]) > 4) {
            out() << "FAIL " << label << ": got " << got[0] << "," << got[1] << "," << got[2] << " expected "
                  << expected[0] << "," << expected[1] << "," << expected[2] << Qt::endl;
            return false;
        }
    }
    out() << "ok   " << label << Qt::endl;
    return true;
}

// Waits until `condition` holds and a few more frames reached the screen.
bool waitFor(QQuickWindow &window, const std::function<bool()> &condition, int timeoutMs = 20000)
{
    QEventLoop loop;
    int framesAfter = 0;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    const auto connection = QObject::connect(&window, &QQuickWindow::frameSwapped, &loop, [&] {
        if (condition() && ++framesAfter >= 3)
            loop.quit();
        else
            window.requestUpdate();
    }, Qt::QueuedConnection);
    timeout.start(timeoutMs);
    window.requestUpdate();
    loop.exec();
    QObject::disconnect(connection);
    return timeout.isActive();
}

} // namespace

int runDecodeSelfTest()
{
    QTemporaryDir directory;
    if (!directory.isValid()) {
        out() << "FAIL cannot create a temporary folder" << Qt::endl;
        return 1;
    }
    const QString hdrPath = directory.filePath("自检 test.hdr");
    const QString exrPath = directory.filePath("自检 test.exr");
    if (!writeImage(hdrPath, 64, 32, 3, OIIO::TypeFloat) || !writeImage(exrPath, 64, 32, 4, OIIO::TypeHalf)) {
        out() << "FAIL cannot write test images: " << QString::fromStdString(OIIO::geterror()) << Qt::endl;
        return 1;
    }
    // RGBE stores an 8-bit mantissa, so allow about 1% there.
    const bool ok = decodeAndCheck(hdrPath, 0.02f) && decodeAndCheck(exrPath, 0.002f);
    return ok ? 0 : 1;
}

// A pattern in which every pixel differs strongly from its neighbours, so a
// reduced copy of the image can never pass for the original.
Quadrant patternPixel(int x, int y)
{
    const float checker = (x + y) % 2 == 0 ? 0.15f : 1.6f;
    return {checker, 0.1f + 0.05f * float(x % 7), 0.1f + 0.08f * float(y % 5)};
}

// Shows a small image under pretend texture limits that force it to be cut
// into pieces, then checks single pixels, pixels next to piece borders and
// the wrap-around seam of a panorama.
bool runTileChecks(QQuickWindow &window, PreviewItem &item)
{
    const int width = 64, height = 32;
    std::vector<float> pixels(size_t(width) * height * 4);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const Quadrant value = patternPixel(x, y);
            float *p = pixels.data() + (size_t(y) * width + x) * 4;
            p[0] = value.r;
            p[1] = value.g;
            p[2] = value.b;
            p[3] = 1.f;
        }
    }
    item.setPanorama(false);
    item.setExposure(0);
    item.setTextureLimitsForTesting(32, 16); // overview 32 x 16, eight pieces of 16 x 16
    item.setPixels(std::move(pixels), width, height);
    if (!waitFor(window, [&] { return item.sharp(); })) {
        out() << "FAIL the image in pieces never reached the screen" << Qt::endl;
        return false;
    }
    bool ok = true;
    if (!item.textureDescription().contains("分 8 块")) {
        out() << "FAIL expected 8 pieces, got: " << item.textureDescription() << Qt::endl;
        ok = false;
    }
    // The 64 x 32 image fills the 640 x 320 window: every image pixel covers 10 x 10.
    const QImage frame = window.grabWindow();
    const double ratio = frame.width() / 640.0;
    for (const QPoint pixel : {QPoint(3, 5), QPoint(15, 15), QPoint(16, 15), QPoint(15, 16), QPoint(16, 16),
                               QPoint(47, 8), QPoint(48, 24), QPoint(0, 0), QPoint(63, 31)}) {
        const QRgb actual = frame.pixel(int((pixel.x() * 10 + 5) * ratio), int((pixel.y() * 10 + 5) * ratio));
        // The centre of a screen pixel sits half a screen pixel past the centre
        // of the image pixel, so smooth sampling mixes in a little of the
        // neighbours to the right and below.
        const float shift = float(0.5 / (10.0 * ratio));
        const int nextX = std::min(pixel.x() + 1, width - 1), nextY = std::min(pixel.y() + 1, height - 1);
        const Quadrant corners[4] = {patternPixel(pixel.x(), pixel.y()), patternPixel(nextX, pixel.y()),
                                     patternPixel(pixel.x(), nextY), patternPixel(nextX, nextY)};
        const float weights[4] = {(1 - shift) * (1 - shift), shift * (1 - shift), (1 - shift) * shift, shift * shift};
        Quadrant expected{0, 0, 0};
        for (int corner = 0; corner < 4; ++corner) {
            expected.r += corners[corner].r * weights[corner];
            expected.g += corners[corner].g * weights[corner];
            expected.b += corners[corner].b * weights[corner];
        }
        ok &= closeTo(actual, expected, 0, ToneMapping::Reinhard,
                      QString("pieces, pixel %1,%2").arg(pixel.x()).arg(pixel.y()));
    }

    // Looking straight back in a panorama lands exactly on the seam between
    // the last and the first column; row 16 is just below the horizon.
    item.setPanorama(true);
    item.setFieldOfView(20);
    item.setYaw(180);
    item.setPitch(-(16.5 / 32.0 * 180.0 - 90.0));
    waitFor(window, [] { return true; });
    const QImage seam = window.grabWindow();
    const Quadrant left = patternPixel(63, 16), right = patternPixel(0, 16);
    const Quadrant blend{(left.r + right.r) / 2, (left.g + right.g) / 2, (left.b + right.b) / 2};
    ok &= closeTo(seam.pixel(seam.width() / 2, seam.height() / 2), blend, 0, ToneMapping::Reinhard,
                  "pieces, panorama seam");
    item.setTextureLimitsForTesting(0, 0);
    return ok;
}

int runRenderSelfTest(QGuiApplication &)
{
    QQuickWindow window;
    window.resize(640, 320);
    PreviewItem item(window.contentItem());
    item.setSize(QSizeF(640, 320));
    window.show();

    const int width = 64, height = 32;
    item.setPixels(quadrantImage(width, height, 4), width, height);
    if (!waitFor(window, [&] { return item.sharp(); })) {
        out() << "FAIL the image never reached the screen (no GPU rendering?)" << Qt::endl;
        return 1;
    }

    const auto sample = [&](double fx, double fy) {
        const QImage frame = window.grabWindow();
        return frame.pixel(int(frame.width() * fx), int(frame.height() * fy));
    };
    bool ok = true;
    const char *names[4] = {"top left", "top right", "bottom left", "bottom right"};
    for (int index = 0; index < 4; ++index) {
        ok &= closeTo(sample(0.25 + 0.5 * (index % 2), 0.25 + 0.5 * (index / 2)), Quadrants[index], 0,
                      ToneMapping::Reinhard, QString("flat, Reinhard, %1").arg(names[index]));
    }

    item.setExposure(-1.5);
    item.setToneMapping(PreviewItem::Linear);
    waitFor(window, [] { return true; });
    ok &= closeTo(sample(0.25, 0.25), Quadrants[0], -1.5, ToneMapping::Linear, "flat, linear, -1.5 EV");

    // In a panorama the left half of the image is behind-left, the right half behind-right.
    item.setExposure(0);
    item.setToneMapping(PreviewItem::Reinhard);
    item.setPanorama(true);
    item.setPitch(45);
    item.setYaw(-90);
    waitFor(window, [] { return true; });
    ok &= closeTo(sample(0.5, 0.5), Quadrants[0], 0, ToneMapping::Reinhard, "panorama, looking left and up");
    item.setYaw(90);
    item.setPitch(-45);
    waitFor(window, [] { return true; });
    ok &= closeTo(sample(0.5, 0.5), Quadrants[3], 0, ToneMapping::Reinhard, "panorama, looking right and down");

    ok &= runTileChecks(window, item);

    out() << (ok ? "render self-test passed" : "render self-test FAILED") << " · " << item.textureDescription()
          << Qt::endl;
    return ok ? 0 : 1;
}

int runLoadTest(QGuiApplication &, const QString &path, const QString &screenshot)
{
    QQuickWindow window;
    window.resize(1280, 640);
    PreviewItem item(window.contentItem());
    item.setSize(QSizeF(1280, 640));
    window.show();
    waitFor(window, [] { return true; });

    QElapsedTimer timer;
    timer.start();
    qint64 headerMs = -1, proxyMs = -1;
    QObject::connect(&item, &PreviewItem::imageInfoChanged, &item, [&] {
        if (headerMs < 0 && !item.imageSize().isEmpty())
            headerMs = timer.elapsed();
    });
    QObject::connect(&item, &PreviewItem::statusChanged, &item, [&] {
        if (proxyMs < 0 && item.status() == PreviewItem::Ready)
            proxyMs = timer.elapsed();
    });
    // --texture-edge <n>: pretend the device only takes textures this large,
    // to try the in-pieces path with images this machine has memory for.
    const QStringList arguments = QCoreApplication::arguments();
    if (const qsizetype index = arguments.indexOf("--texture-edge"); index > 0 && index + 1 < arguments.size())
        item.setTextureLimitsForTesting(arguments.at(index + 1).toInt(), arguments.at(index + 1).toInt() / 2);
    item.setSource(QUrl::fromLocalFile(path));
    const bool finished = waitFor(window, [&] { return item.sharp() || item.status() == PreviewItem::Error; }, 600000);
    if (!finished || item.status() == PreviewItem::Error) {
        out() << "FAIL " << path << " " << item.errorString() << Qt::endl;
        return 1;
    }
    out() << item.imageDescription() << Qt::endl
          << "  header read     " << headerMs << " ms" << Qt::endl
          << "  first picture   " << proxyMs << " ms" << Qt::endl
          << "  sharp picture   " << item.loadMilliseconds() << " ms" << Qt::endl
          << "  texture         " << item.textureDescription() << Qt::endl
          << "  auto exposure   " << item.autoExposureValue() << " EV" << Qt::endl;
    if (!screenshot.isEmpty()) {
        item.setExposure(item.autoExposureValue());
        waitFor(window, [] { return true; });
        window.grabWindow().save(screenshot);
    }
    return 0;
}

} // namespace hdr
