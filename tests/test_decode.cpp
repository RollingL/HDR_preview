#include "decode_client.h"
#include "decode_worker.h"
#include "image_reader.h"
#include "parallel.h"
#include "rgbe_reader.h"
#include "shared_buffer.h"
#include <OpenImageIO/imageio.h>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using namespace hdr;

namespace {

// A horizontal ramp in red, constant green, vertical ramp in blue.
std::vector<float> rampImage(int width, int height, int channels)
{
    std::vector<float> pixels(size_t(width) * height * channels);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            float *p = pixels.data() + (size_t(y) * width + x) * channels;
            if (channels == 1) {
                p[0] = float(x) / width;
                continue;
            }
            p[0] = float(x) / width * 8.f;
            p[1] = 0.25f;
            p[2] = float(y) / height;
            if (channels == 4)
                p[3] = 0.5f;
        }
    }
    return pixels;
}

// Values of every size, with runs of equal ones, as real pictures have them.
std::vector<float> patchyImage(int width, int height)
{
    std::vector<float> pixels(size_t(width) * height * 3);
    quint32 state = 7;
    for (size_t i = 0; i < pixels.size(); ++i) {
        state = state * 1664525u + 1013904223u;
        const bool flat = (i / 90) % 3 == 0;
        pixels[i] = flat ? 0.5f : std::ldexp(float(state >> 8 & 0xffff) / 65536.f, int(state >> 28) * 2 - 12);
    }
    return pixels;
}

void writePatchyHdr(const QString &path, int width, int height)
{
    auto output = OIIO::ImageOutput::create(path.toStdString());
    QVERIFY(output);
    QVERIFY(output->open(path.toStdString(), OIIO::ImageSpec(width, height, 3, OIIO::TypeFloat)));
    QVERIFY(output->write_image(OIIO::TypeFloat, patchyImage(width, height).data()));
    QVERIFY(output->close());
}

// What OpenImageIO makes of the file, without our own reader for .hdr.
std::vector<float> referencePixels(const QString &path, int width, int height)
{
    std::vector<float> pixels(size_t(width) * height * 3);
    auto input = OIIO::ImageInput::open(path.toStdString());
    if (!input || !input->read_image(0, 0, 0, 3, OIIO::TypeFloat, pixels.data()))
        pixels.clear();
    return pixels;
}

void writeImage(const QString &path, int width, int height, int channels, OIIO::TypeDesc type, int tile = 0)
{
    auto output = OIIO::ImageOutput::create(path.toStdString());
    QVERIFY(output);
    OIIO::ImageSpec spec(width, height, channels, type);
    if (tile > 0) {
        spec.tile_width = tile;
        spec.tile_height = tile;
    }
    const auto pixels = rampImage(width, height, channels);
    QVERIFY(output->open(path.toStdString(), spec));
    QVERIFY(output->write_image(OIIO::TypeFloat, pixels.data()));
    QVERIFY(output->close());
}

} // namespace

class DecodeTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QVERIFY(directory.isValid());
        DecodeClient::setWorkerProgram(QCoreApplication::applicationFilePath());
    }

    void readerDecodesHdr()
    {
        const QString path = directory.filePath("ramp.hdr");
        writeImage(path, 96, 48, 3, OIIO::TypeFloat);
        ImageReader reader;
        ReadError error;
        QVERIFY2(reader.open(path, 4, &error), qPrintable(error.message));
        QCOMPARE(reader.info().width, 96);
        QCOMPARE(reader.info().height, 48);
        QCOMPARE(reader.info().format, QString("hdr"));
        std::vector<float> pixels(96 * 48 * 4);
        int reported = 0;
        QVERIFY(reader.read(pixels.data(), [&](int rows) { reported = rows; return true; }, &error));
        QCOMPARE(reported, 48);
        const float *pixel = pixels.data() + (size_t(24) * 96 + 48) * 4;
        QVERIFY(qAbs(pixel[0] - 4.f) < 0.05f);
        QVERIFY(qAbs(pixel[1] - 0.25f) < 0.01f);
        QVERIFY(qAbs(pixel[2] - 0.5f) < 0.01f);
        QCOMPARE(pixel[3], 1.f);
    }

    void fastHdrReaderAgreesWithTheGeneralOne_data()
    {
        QTest::addColumn<int>("width");
        QTest::addColumn<int>("height");
        QTest::newRow("ordinary") << 700 << 350;
        QTest::newRow("too narrow to be packed") << 7 << 40;
        QTest::newRow("too wide to be packed") << 33000 << 3;
        QTest::newRow("larger than one stretch of the file") << 4096 << 2048;
    }

    void fastHdrReaderAgreesWithTheGeneralOne()
    {
        QFETCH(int, width);
        QFETCH(int, height);
        const QString path = directory.filePath("patchy.hdr");
        writePatchyHdr(path, width, height);
        const std::vector<float> expected = referencePixels(path, width, height);
        QVERIFY(!expected.empty());
        for (int threads : {1, 4}) {
            setParallelThreads(threads);
            RgbeReader reader;
            QVERIFY(reader.open(path, width, height));
            std::vector<float> pixels(expected.size());
            // In uneven portions, as the caller likes.
            for (int row = 0; row < height;) {
                const int rows = std::min(height - row, row % 2 ? 100 : 333);
                QVERIFY(reader.readRows(rows, pixels.data() + size_t(row) * width * 3));
                row += rows;
            }
            QVERIFY(pixels == expected);
        }
    }

    void damagedHdrIsReportedAndNotGuessed()
    {
        const QString path = directory.filePath("cut.hdr");
        writePatchyHdr(path, 1024, 512);
        QFile file(path);
        QVERIFY(file.resize(file.size() * 2 / 3));
        RgbeReader fast;
        QVERIFY(fast.open(path, 1024, 512));
        std::vector<float> pixels(1024 * 512 * 4);
        QVERIFY(!fast.readRows(512, pixels.data()));

        ImageReader reader;
        ReadError error;
        QVERIFY(reader.open(path, 2, &error));
        QVERIFY(!reader.read(pixels.data(), {}, &error));
        QCOMPARE(error.code, QString("corrupt"));
        QVERIFY(!error.message.isEmpty());

        // Nonsense in the middle of the pixels must not be followed.
        writePatchyHdr(path, 1024, 512);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.seek(file.size() / 2));
        file.write(QByteArray(4000, '\xff'));
        file.close();
        RgbeReader misled;
        QVERIFY(misled.open(path, 1024, 512));
        QVERIFY(!misled.readRows(512, pixels.data()));
    }

    void sharedMemoryIsFreedAndSeenByBoth()
    {
        QString error;
        QString key;
        {
            const auto ours = SharedBuffer::create(5000, &error);
            QVERIFY2(ours, qPrintable(error));
            key = ours->key();
            const auto theirs = SharedBuffer::attach(key, 5000, &error);
            QVERIFY2(theirs, qPrintable(error));
            static_cast<char *>(theirs->data())[4999] = 42;
            QCOMPARE(static_cast<const char *>(ours->data())[4999], char(42));
            QVERIFY(!SharedBuffer::attach(key, 50'000'000, &error)); // smaller than that
            QVERIFY(!error.isEmpty());
        }
        QVERIFY(!SharedBuffer::attach(key, 5000, &error));
    }

    void readerDecodesExrVariants_data()
    {
        QTest::addColumn<int>("channels");
        QTest::addColumn<int>("tile");
        QTest::newRow("rgb scanline") << 3 << 0;
        QTest::newRow("rgba scanline") << 4 << 0;
        QTest::newRow("grey scanline") << 1 << 0;
        QTest::newRow("rgba tiled") << 4 << 32;
    }

    void readerDecodesExrVariants()
    {
        QFETCH(int, channels);
        QFETCH(int, tile);
        const QString path = directory.filePath(QString("variant-%1-%2.exr").arg(channels).arg(tile));
        writeImage(path, 100, 70, channels, OIIO::TypeHalf, tile);
        ImageReader reader;
        ReadError error;
        QVERIFY2(reader.open(path, 4, &error), qPrintable(error.message));
        std::vector<float> pixels(100 * 70 * 4);
        QVERIFY2(reader.read(pixels.data(), {}, &error), qPrintable(error.message));
        const float *pixel = pixels.data() + (size_t(35) * 100 + 50) * 4;
        if (channels == 1) {
            QVERIFY(qAbs(pixel[0] - 0.5f) < 0.001f);
            QCOMPARE(pixel[1], pixel[0]);
            QCOMPARE(pixel[2], pixel[0]);
        } else {
            QVERIFY(qAbs(pixel[0] - 4.f) < 0.005f);
            QVERIFY(qAbs(pixel[2] - 0.5f) < 0.001f);
        }
        QVERIFY(qAbs(pixel[3] - (channels == 4 ? 0.5f : 1.f)) < 0.001f);
    }

    void readerRejectsMissingAndCorruptFiles()
    {
        ImageReader reader;
        ReadError error;
        QVERIFY(!reader.open(directory.filePath("nothing.exr"), 1, &error));
        QCOMPARE(error.code, QString("missing"));

        const QString text = directory.filePath("text.hdr");
        QFile file(text);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("this is not an image");
        file.close();
        QVERIFY(!reader.open(text, 1, &error));
        QCOMPARE(error.code, QString("corrupt"));
    }

    void readerStopsWhenProgressSaysSo()
    {
        const QString path = directory.filePath("cancel.exr");
        writeImage(path, 64, 64, 3, OIIO::TypeHalf);
        ImageReader reader;
        ReadError error;
        QVERIFY(reader.open(path, 1, &error));
        std::vector<float> pixels(64 * 64 * 4);
        QVERIFY(!reader.read(pixels.data(), [](int) { return false; }, &error));
        QCOMPARE(error.code, QString("cancelled"));
    }

    void clientDecodesThroughWorkerProcess()
    {
        const QString path = directory.filePath("中文 路径.exr");
        writeImage(path, 128, 64, 4, OIIO::TypeHalf);
        DecodeClient client;
        QSignalSpy finished(&client, &DecodeClient::finished);
        QSignalSpy failed(&client, &DecodeClient::failed);
        QSignalSpy header(&client, &DecodeClient::headerReceived);
        client.start(path);
        QVERIFY(client.busy());
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() + failed.count() == 1, 20000);
        QVERIFY2(failed.isEmpty(), failed.isEmpty() ? "" : qPrintable(failed[0][1].toString()));
        QCOMPARE(header.count(), 1);
        QVERIFY(!client.busy());
        const auto image = finished[0][0].value<std::shared_ptr<DecodedImage>>();
        QVERIFY(image);
        QCOMPARE(image->info.width, 128);
        const float *pixel = image->pixels() + (size_t(32) * 128 + 64) * 4;
        QVERIFY(qAbs(pixel[0] - 4.f) < 0.005f);
        QVERIFY(qAbs(pixel[3] - 0.5f) < 0.001f);
    }

    void clientReportsBrokenFiles()
    {
        const QString path = directory.filePath("truncated.exr");
        writeImage(path, 256, 256, 3, OIIO::TypeHalf);
        QFile file(path);
        QVERIFY(file.resize(file.size() / 2));
        DecodeClient client;
        QSignalSpy finished(&client, &DecodeClient::finished);
        QSignalSpy failed(&client, &DecodeClient::failed);
        client.start(path);
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() + failed.count() == 1, 20000);
        QCOMPARE(failed.count(), 1);
        QVERIFY(!failed[0][1].toString().isEmpty());
        QVERIFY(!client.busy());
    }

    void clientCancelsQuietlyAndCanBeReused()
    {
        const QString path = directory.filePath("reuse.hdr");
        writeImage(path, 512, 256, 3, OIIO::TypeFloat);
        DecodeClient client;
        QSignalSpy finished(&client, &DecodeClient::finished);
        QSignalSpy failed(&client, &DecodeClient::failed);
        client.start(path);
        client.cancel();
        QVERIFY(!client.busy());
        client.start(path); // starting again replaces the cancelled job
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() == 1, 20000);
        QCOMPARE(failed.count(), 0);
    }

    void unreadableIsNotTheSameAsDamaged()
    {
        const QString path = directory.filePath("whole.bin");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QByteArray(3'000'000, 'x'));
        file.close();
        QVERIFY(readableToTheEnd(path));
        QVERIFY(!readableToTheEnd(directory.filePath("nothing.bin")));
#ifdef Q_OS_LINUX
        // Opens like any file, but reading its first page is an error.
        QVERIFY(!readableToTheEnd("/proc/self/mem"));
#endif
    }

    void clientUsesTheWorkerThatIsReady()
    {
        const QString path = directory.filePath("spare.hdr");
        writeImage(path, 64, 32, 3, OIIO::TypeFloat);
        DecodeClient client;
        client.keepWorkerReady();
        QVERIFY(!client.busy());
        QSignalSpy finished(&client, &DecodeClient::finished);
        QSignalSpy failed(&client, &DecodeClient::failed);
        for (int round = 1; round <= 3; ++round) {
            client.start(path);
            QVERIFY(client.busy());
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), round, 20000);
            QVERIFY(!client.busy());
        }
        // Stepping through images quickly gives up one after the other.
        for (int i = 0; i < 5; ++i)
            client.start(path);
        QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 4, 20000);
        QCOMPARE(failed.count(), 0);
        const auto image = finished.last()[0].value<std::shared_ptr<DecodedImage>>();
        QVERIFY(image && qAbs(image->pixels()[1] - 0.25f) < 0.01f);
    }

    void clientSaysWhenTheWorkerCannotStart()
    {
        DecodeClient::setWorkerProgram(directory.filePath("no-such-program"));
        {
            DecodeClient client;
            client.keepWorkerReady();
            QSignalSpy failed(&client, &DecodeClient::failed);
            for (int round = 1; round <= 2; ++round) {
                client.start(directory.filePath("any.hdr"));
                QTRY_COMPARE_WITH_TIMEOUT(failed.count(), round, 10000);
                QVERIFY(!client.busy());
            }
        }
        DecodeClient::setWorkerProgram(QCoreApplication::applicationFilePath());
    }

private:
    QTemporaryDir directory;
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().value(1) == DecodeWorkerSwitch)
        return runDecodeWorker();
    DecodeTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "test_decode.moc"
