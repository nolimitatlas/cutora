#include "edit/operations.h"
#include "export/exporter.h"
#include "fixtures.h"
#include "media/pcmreader.h"
#include "media/probe.h"
#include "media/videoreader.h"
#include "render/effects.h"
#include <QtTest>
#include <thread>
using namespace cutora;

class TestExport : public QObject {
    Q_OBJECT
    static QString add(Project &p, const char *file, double from, double dur, int track, double at)
    {
        p.media.append(*probeMedia(fixture(file)));
        Clip c = ops::clipFromMedia(p, p.media.last(), fromSeconds(dur));
        c.srcIn = fromSeconds(from);
        return ops::addClip(p, c, track, fromSeconds(at), {});
    }
    static QString out(const QString &name) { return QStringLiteral(CUTORA_OUT "/export_") + name; }

private slots:
    // Frame n of the output must show the frame the timeline says, and the
    // clicks in the sound must sit at the same moments.
    void everyFormat_data()
    {
        QTest::addColumn<QString>("ext");
        QTest::addColumn<QString>("video");
        QTest::addColumn<QString>("audio");
        QTest::addColumn<bool>("hardware");
        QTest::newRow("h264 hardware") << "mp4" << "h264" << "aac" << true;
        QTest::newRow("h264 software") << "mp4" << "h264" << "aac" << false;
        QTest::newRow("hevc") << "mp4" << "hevc" << "aac" << true;
        QTest::newRow("av1") << "mp4" << "av1" << "aac" << false;
        QTest::newRow("vp9") << "webm" << "vp9" << "opus" << false;
        QTest::newRow("prores") << "mov" << "prores" << "pcm" << false;
    }
    void everyFormat()
    {
        QFETCH(QString, ext);
        QFETCH(QString, video);
        QFETCH(QString, audio);
        QFETCH(bool, hardware);
        Project p = Project::create("t", 640, 360, {30, 1});
        add(p, "bframes.mp4", 0, 2, 0, 0);
        add(p, "bframes.mp4", 5, 2, 0, 9);
        ExportSettings s;
        s.path = out(video + (hardware ? "_hw." : ".") + ext);
        s.size = {640, 360};
        s.video = video;
        s.audio = audio;
        s.hardware = hardware;
        double last = 0;
        const ExportResult r = exportProject(p, s, [&](double v) { last = v; });
        QVERIFY2(r.ok, qPrintable(r.error));
        qInfo() << r.encoder << r.bytes / 1000 << "kB" << r.seconds << "s";
        QCOMPARE(last, 1.0);
        const auto m = probeMedia(s.path);
        QVERIFY(m && m->hasAudio);
        QVERIFY(std::abs(toSeconds(m->duration) - 4) < 0.08);
        QCOMPARE(m->fps, 30.0);
        auto v = VideoReader::open(s.path, {});
        for (int i : {0, 1, 2, 30, 59, 60, 61, 90, 119})
            QCOMPARE(frameNumber(v->frameAt(p.fps.at(i))), i < 60 ? i : 150 + i - 60);
        auto a = PcmReader::open(s.path);
        std::vector<float> x(48000 * 4 * 2);
        a->read(0, 48000 * 4, x.data());
        for (int sec : {1, 2, 3}) {
            int first = -1;
            for (int i = sec * 48000 - 4800; i < sec * 48000 + 4800 && first < 0; ++i)
                if (std::abs(x[i * 2]) > 0.3)
                    first = i;
            QVERIFY2(first >= 0 && std::abs(first - sec * 48000) < 240, qPrintable(QString("click %1 at %2").arg(sec).arg(first)));
        }
    }
    void audioOnly_data()
    {
        QTest::addColumn<QString>("ext");
        QTest::addColumn<QString>("codec");
        for (const ExportFormat &f : exportFormats())
            if (f.video.contains("none"))
                QTest::newRow(qPrintable(f.id)) << f.extension << f.audio.first();
    }
    void audioOnly()
    {
        QFETCH(QString, ext);
        QFETCH(QString, codec);
        Project p = Project::create("t", 640, 360, {30, 1});
        add(p, "tone.wav", 0, 3, -1, 0);
        ExportSettings s;
        s.path = out("sound." + ext);
        s.video = "none";
        s.audio = codec;
        const ExportResult r = exportProject(p, s);
        QVERIFY2(r.ok, qPrintable(r.error));
        const auto m = probeMedia(s.path);
        QVERIFY(m && m->kind == MediaKind::Audio && std::abs(toSeconds(m->duration) - 3) < 0.08);
    }
    void transparentVideo_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<QString>("codec");
        QTest::newRow("prores 4444") << "alpha.mov" << "prores";
        QTest::newRow("vp9") << "alpha.webm" << "vp9";
    }
    void transparentVideo()
    {
        QFETCH(QString, file);
        QFETCH(QString, codec);
        Project p = Project::create("t", 320, 180, {30, 1});
        add(p, "alpha.mov", 0, 1, 0, 0);
        ExportSettings s;
        s.path = out(file);
        s.size = {320, 180};
        s.video = codec;
        s.audio = "none";
        s.transparent = true;
        const ExportResult r = exportProject(p, s);
        QVERIFY2(r.ok, qPrintable(r.error));
        auto v = VideoReader::open(s.path, {});
        const PicturePtr f = v->frameAt(kSecond / 2);
        QVERIFY(f && f->format == Picture::Format::Rgba);
        const uchar *row = f->data[0] + f->stride[0] * 90;
        QVERIFY(row[40 * 4 + 3] > 245 && row[280 * 4 + 3] < 10);
    }
    void problemsAreReported()
    {
        Project p = Project::create("t", 640, 360, {30, 1});
        ExportSettings s;
        s.path = out("none.mp4");
        QVERIFY(!exportProject(p, s).ok);
        const QString id = add(p, "bframes.mp4", 0, 5, 0, 0);
        s.path = "C:/no/such/folder/x.mp4";
        QVERIFY(exportProject(p, s).error.contains("folder"));
        Project q = p;
        q.media[0].path = "C:/gone.mp4";
        s.path = out("none.mp4");
        QVERIFY(exportProject(q, s).error.contains("missing"));

        // Cancelling leaves an existing file alone and no rubbish behind.
        QFile keep(s.path);
        QVERIFY(keep.open(QIODevice::WriteOnly));
        keep.write("precious");
        keep.close();
        std::atomic_bool cancel = false;
        const ExportResult r = exportProject(p, s, [&](double v) { if (v > 0.2) cancel = true; }, &cancel);
        QVERIFY(r.cancelled && !r.ok);
        QVERIFY(keep.open(QIODevice::ReadOnly));
        QCOMPARE(keep.readAll(), "precious");
        QVERIFY(QDir(CUTORA_OUT).entryList({"*.part.*"}, QDir::Files | QDir::Hidden).isEmpty());
    }
};
QTEST_MAIN(TestExport)
#include "tst_export.moc"
