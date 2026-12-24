#include "fixtures.h"
#include "media/cache.h"
#include "media/pcmreader.h"
#include "media/probe.h"
#include "media/proxy.h"
#include "media/videoreader.h"
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QtTest>
using namespace cutora;

class TestMedia : public QObject {
    Q_OBJECT
private slots:
    void probing()
    {
        auto m = probeMedia(fixture("bframes.mp4"));
        QVERIFY(m && m->kind == MediaKind::Video && m->hasAudio);
        QCOMPARE(m->width, 320);
        QCOMPARE(m->fps, 30.0);
        QVERIFY(std::abs(toSeconds(m->duration) - 10) < 0.05);
        m = probeMedia(fixture("rotated.mp4"));
        QVERIFY(m && m->width == 360 && m->height == 640);
        m = probeMedia(fixture("tone.mp3"));
        QVERIFY(m && m->kind == MediaKind::Audio);
        m = probeMedia(fixture("still.png"));
        QVERIFY(m && m->kind == MediaKind::Image && m->width == 8);
        m = probeMedia(fixture("alpha.mov"));
        QVERIFY(m && m->hasAlpha);
        QString err;
        QVERIFY(!probeMedia(fixture("broken.mp4"), &err));
        QVERIFY(!err.isEmpty());
        QVERIFY(!probeMedia("C:/none.mp4", &err));
    }
    void exactFrames_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<int>("num");
        QTest::addColumn<int>("den");
        QTest::addColumn<int>("count");
        QTest::newRow("mpeg4 with b-frames") << "bframes.mp4" << 30 << 1 << 300;
        QTest::newRow("h264 29.97") << "h264_2997.mp4" << 30000 << 1001 << 180;
        QTest::newRow("vp9 webm 60") << "vp9_60.webm" << 60 << 1 << 240;
        QTest::newRow("10 bit mkv") << "ten_bit.mkv" << 25 << 1 << 100;
    }
    void exactFrames()
    {
        QFETCH(QString, file);
        QFETCH(int, num);
        QFETCH(int, den);
        QFETCH(int, count);
        const FrameRate r{num, den};
        auto v = VideoReader::open(fixture(qPrintable(file)), {});
        QVERIFY(v);
        for (int i = 0; i < count; ++i)
            QCOMPARE(frameNumber(v->frameAt(r.at(i))), i);
        QRandomGenerator rng(7);
        for (int k = 0; k < 60; ++k) {
            const int i = rng.bounded(count);
            QCOMPARE(frameNumber(v->frameAt(r.at(i) + r.frame() / 3)), i);
        }
        for (int i = count - 1; i >= 0; --i)
            QCOMPARE(frameNumber(v->frameAt(r.at(i), true)), i);
        QCOMPARE(frameNumber(v->frameAt(r.at(count + 500))), count - 1); // holds the last picture
        QCOMPARE(frameNumber(v->frameAt(-kSecond)), 0);
    }
    // The small copy shows the same picture as the original at every moment.
    void proxyMatchesOriginal_data() { exactFrames_data(); }
    void proxyMatchesOriginal()
    {
        QFETCH(QString, file);
        QFETCH(int, num);
        QFETCH(int, den);
        QFETCH(int, count);
        const FrameRate r{num, den};
        QTemporaryDir dir;
        double progress = 0;
        QString error;
        ProxyJob job;
        job.progress = [&](double p) { progress = p; };
        QVERIFY2(makeProxy(fixture(qPrintable(file)), dir.filePath("p.mp4"), job, &error), qPrintable(error));
        QVERIFY(progress > 0.8);
        auto v = VideoReader::open(dir.filePath("p.mp4"), {});
        QVERIFY(v);
        for (int i = 0; i < count; ++i)
            QCOMPARE(frameNumber(v->frameAt(r.at(i))), i);
        QRandomGenerator rng(9);
        for (int k = 0; k < 30; ++k) {
            const int i = rng.bounded(count);
            QCOMPARE(frameNumber(v->frameAt(r.at(i) + r.frame() / 3)), i);
        }
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files).size(), 1); // nothing left behind
    }
    void proxyOfLargeAndRotated()
    {
        QTemporaryDir dir;
        const auto big = probeMedia(fixture("uhd.mp4"));
        QVERIFY(big && needsProxy(*big));
        QVERIFY(!needsProxy(*probeMedia(fixture("bframes.mp4"))));
        QVERIFY(makeProxy(fixture("uhd.mp4"), dir.filePath("p.mp4"), {}));
        auto v = VideoReader::open(dir.filePath("p.mp4"), {});
        PicturePtr p = v->frameAt(kSecond);
        QCOMPARE(QSize(p->width, p->height), QSize(1280, 720));
        QCOMPARE(frameNumber(p), 30);
        QVERIFY(makeProxy(fixture("rotated.mp4"), dir.filePath("r.mp4"), {}));
        auto a = VideoReader::open(fixture("rotated.mp4"), {}), b = VideoReader::open(dir.filePath("r.mp4"), {});
        QCOMPARE(b->frameAt(0)->rotation, a->frameAt(0)->rotation);
        std::atomic_bool stop = true;
        ProxyJob job;
        job.cancel = &stop;
        QVERIFY(!makeProxy(fixture("uhd.mp4"), dir.filePath("c.mp4"), job));
        QVERIFY(!QFile::exists(dir.filePath("c.mp4")));
        QVERIFY(!QFile::exists(dir.filePath("c.mp4.part")));
    }
    // Hurrying may show older pictures for a while, but never goes back and always arrives.
    void catchingUp()
    {
        auto v = VideoReader::open(fixture("uhd.mp4"), {});
        QCOMPARE(frameNumber(v->frameAt(0)), 0);
        int last = 0, rounds = 0;
        const Ticks t = kSecond * 4;
        do {
            const int n = frameNumber(v->frameAt(t, false, 10));
            QVERIFY(n >= last);
            last = n;
        } while (v->behind() && ++rounds < 500);
        QVERIFY(rounds > 1);
        QVERIFY(!v->behind());
        QVERIFY(last >= 119 && last <= 120);
        QCOMPARE(frameNumber(v->frameAt(t + kSecond / 30)), 121); // exact again
    }
    void toneIsSampleExact_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<double>("tolerance");
        QTest::newRow("wav") << "tone.wav" << 1e-3;
        QTest::newRow("mp3") << "tone.mp3" << 0.02;
        QTest::newRow("m4a") << "tone.m4a" << 0.2;
    }
    void toneIsSampleExact()
    {
        QFETCH(QString, file);
        QFETCH(double, tolerance);
        auto r = PcmReader::open(fixture(qPrintable(file)));
        QVERIFY(r);
        QRandomGenerator rng(3);
        std::vector<float> b(2000);
        for (int k = 0; k < 40; ++k) {
            const qint64 at = k < 10 ? 5000 + k * 1000 : rng.bounded(48000, 48000 * 19);
            r->read(at, 1000, b.data());
            double worst = 0, best = 1e9;
            int lag = 99;
            for (int shift = -4; shift <= 4; ++shift) {
                double sum = 0, peak = 0;
                for (int i = 0; i < 1000; ++i) {
                    const double t = double(at + i + shift) / 48000;
                    const double l = b[i * 2] - 0.5 * std::sin(2 * M_PI * 440 * t), r = b[i * 2 + 1] - 0.25 * std::sin(2 * M_PI * 660 * t);
                    sum += l * l + r * r;
                    peak = std::max({peak, std::abs(l), std::abs(r)});
                }
                if (sum < best) {
                    best = sum;
                    lag = shift;
                }
                if (shift == 0)
                    worst = peak;
            }
            QCOMPARE(lag, 0);
            QVERIFY2(worst < tolerance, qPrintable(QString("at %1: %2").arg(at).arg(worst)));
        }
        r->read(48000ll * 100, 10, b.data());
        QCOMPARE(b[0], 0.f);
    }
    // Compressed sound must match FFmpeg's own decode of the whole file,
    // wherever reading starts.
    void compressedSoundMatchesReference_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<QString>("reference");
        QTest::newRow("mp3") << "tone.mp3" << "tone_mp3.wav";
        QTest::newRow("m4a") << "tone.m4a" << "tone_m4a.wav";
    }
    void compressedSoundMatchesReference()
    {
        QFETCH(QString, file);
        QFETCH(QString, reference);
        auto a = PcmReader::open(fixture(qPrintable(file))), b = PcmReader::open(fixture(qPrintable(reference)));
        QVERIFY(a && b);
        QRandomGenerator rng(5);
        std::vector<float> x(4000), y(4000);
        for (int k = 0; k < 40; ++k) {
            const qint64 at = k < 10 ? k * 2000 : rng.bounded(48000 * 19);
            a->read(at, 2000, x.data());
            b->read(at, 2000, y.data());
            float worst = 0;
            for (int i = 0; i < 4000; ++i)
                worst = std::max(worst, std::abs(x[i] - y[i]));
            QVERIFY2(worst < 1e-3f, qPrintable(QString("at %1: %2").arg(at).arg(worst)));
        }
    }
    void waveform()
    {
        const Waveform w = Waveform::compute(fixture("bframes.mp4"));
        QVERIFY(w.peaks.size() >= 1000);
        for (int s = 1; s < 9; ++s) {
            QVERIFY(uchar(w.peaks[s * 100]) > 100);     // the click
            QVERIFY(uchar(w.peaks[s * 100 + 50]) < 20); // the silence between
        }
    }
    void thumbnails()
    {
        const QImage a = makeThumbnail(fixture("rotated.mp4"), false, kSecond, 64);
        QCOMPARE(a.size(), QSize(36, 64));
        QVERIFY(!makeThumbnail(fixture("still.png"), true, 0, 64).isNull());
        QVERIFY(makeThumbnail(fixture("broken.mp4"), false, 0, 64).isNull());
    }
};
QTEST_GUILESS_MAIN(TestMedia)
#include "tst_media.moc"
