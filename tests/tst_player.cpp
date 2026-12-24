#include "edit/operations.h"
#include "fixtures.h"
#include "media/probe.h"
#include "render/player.h"
#include <QSignalSpy>
#include <QTest>

using namespace cutora;

// Runs against miniaudio's null device, which consumes sound in real time.
class TestPlayer : public QObject {
    Q_OBJECT
    Project p;
    static int number(const ScenePtr &s) { return s && !s->items.isEmpty() ? frameNumber(s->items.last().a.picture) : -1; }

private slots:
    void initTestCase()
    {
        QString error;
        auto m = probeMedia(fixture("h264_2997.mp4"), &error);
        QVERIFY2(m, qPrintable(error));
        p = Project::create("t", 640, 360, {30000, 1001});
        m->id = "m";
        p.media.append(*m);
        ops::addClip(p, ops::clipFromMedia(p, p.media[0]), p.mainTrack(), 0, {});
    }

    void seekShowsExactFrame()
    {
        Player pl;
        QSignalSpy ready(&pl, &Player::sceneReady);
        pl.setProject(p);
        for (int n : {0, 17, 3, 60, 59}) {
            pl.seek(p.fps.at(n));
            QTRY_COMPARE_WITH_TIMEOUT(number(pl.sceneFor()), n, 3000);
            QCOMPARE(pl.position(), p.fps.at(n));
        }
        QVERIFY(!ready.isEmpty());
    }

    void playsInRealTime()
    {
        Player pl;
        pl.setProject(p);
        pl.seek(p.fps.at(10));
        QElapsedTimer t;
        t.start();
        pl.play();
        int last = -1, count = 0, worst = 0;
        while (t.elapsed() < 2000) {
            QTest::qWait(5);
            const Ticks now = pl.position();
            const int n = number(pl.sceneFor());
            if (n < 0)
                continue;
            QVERIFY(n >= last);
            count += n != last;
            last = n;
            if (t.elapsed() > 500)
                worst = std::max(worst, int(std::abs(p.fps.indexAt(now) - n)));
        }
        const double played = toSeconds(pl.position()) - toSeconds(p.fps.at(10));
        QVERIFY2(played > 1.6 && played < 2.1, qPrintable(QString::number(played)));
        QVERIFY2(count > 40, qPrintable(QString::number(count)));
        QVERIFY2(worst <= 1, qPrintable(QString::number(worst))); // picture follows sound
        pl.pause();
        const Ticks at = pl.position();
        QCOMPARE(at, p.fps.snap(at));
        QTRY_COMPARE(number(pl.sceneFor()), int(p.fps.indexAt(at)));
    }

    void otherSpeeds_data()
    {
        QTest::addColumn<double>("rate");
        QTest::newRow("double") << 2.0;
        QTest::newRow("back") << -1.0;
    }
    void otherSpeeds()
    {
        QFETCH(double, rate);
        Player pl;
        pl.setProject(p);
        pl.seek(p.fps.at(80));
        pl.play(rate);
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < 800) {
            QTest::qWait(5);
            pl.sceneFor();
        }
        const double moved = toSeconds(pl.position() - p.fps.at(80));
        QVERIFY2(std::abs(moved - t.elapsed() / 1000. * rate) < 0.1, qPrintable(QString::number(moved)));
        QVERIFY(std::abs(number(pl.sceneFor()) - int(p.fps.indexAt(pl.position()))) <= 3);
    }

    void stopsAtEnd()
    {
        Player pl;
        pl.setProject(p);
        QSignalSpy done(&pl, &Player::finished);
        const Ticks last = p.duration() - p.fps.frame();
        pl.seek(last - kSecond / 3);
        pl.play();
        for (int i = 0; i < 300 && done.isEmpty(); ++i) {
            QTest::qWait(8);
            pl.sceneFor();
        }
        QCOMPARE(done.size(), 1);
        QVERIFY(!pl.playing());
        QCOMPARE(pl.position(), last);
        pl.play(); // from the end: starts over
        QVERIFY(pl.position() < kSecond / 2);
    }

    void editingWhilePlaying()
    {
        Player pl;
        pl.setProject(p);
        pl.play();
        Project q = p;
        for (int i = 0; i < 60; ++i) {
            q.tracks[q.mainTrack()].clips[0].params["scale"].v = 1 + i * .01;
            pl.setProject(q);
            QTest::qWait(10);
            pl.sceneFor();
        }
        QVERIFY(pl.playing());
        QTRY_VERIFY(pl.sceneFor() && pl.sceneFor()->items[0].a.clip.value("scale", 0) > 1.58);
    }
};
QTEST_GUILESS_MAIN(TestPlayer)
#include "tst_player.moc"
