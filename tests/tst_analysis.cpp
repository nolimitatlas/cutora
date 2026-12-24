#include "analysis/motion.h"
#include "analysis/sounds.h"
#include "edit/operations.h"
#include "edit/smart.h"
#include "fixtures.h"
#include "media/cache.h"
#include "media/probe.h"
#include "render/compositor.h"
#include <QtTest>
using namespace cutora;

class TestAnalysis : public QObject {
    Q_OBJECT
private slots:
    void similarity()
    {
        const Similarity s = Similarity::make(3, -2, .3, 1.2);
        const QPointF p(5, 7), q = (s.inverted() * s).map(p);
        QVERIFY(std::hypot(q.x() - 5, q.y() - 7) < 1e-9);
        QVERIFY(std::abs(s.angle() - .3) < 1e-9 && std::abs(s.scale() - 1.2) < 1e-9);
        const Similarity t = Similarity::make(1, 1, -.1, .9);
        const QPointF a = (t * s).map(p), b = t.map(s.map(p));
        QVERIFY(std::hypot(a.x() - b.x(), a.y() - b.y()) < 1e-9);
    }
    // The measured movement is the one the test video was made with.
    void cameraPath()
    {
        const CameraPath c = CameraPath::compute(fixture("shaky.mp4"));
        QCOMPARE(int(c.steps.size()), 150);
        QVERIFY(std::abs(c.aspect - 16. / 9) < 1e-3);
        const auto x = [](double t) { return 400 + 60 * t + 24 * std::sin(2 * M_PI * 3 * t); };
        const auto y = [](double t) { return 270 + 16 * std::sin(2 * M_PI * 4.1 * t); };
        const auto turn = [](double t) { return 0.02 * std::sin(2 * M_PI * 2.3 * t); };
        double worst = 0, worstTurn = 0, sum = 0;
        for (int i = 1; i < 150; ++i) {
            const double a = (i - 1) / 30., b = i / 30.;
            const auto &s = c.steps[size_t(i)];
            QVERIFY(!s.cut);
            // The source turns around its own middle (800, 450), away from the middle of the crop.
            const double da = turn(b) - turn(a), rx = x(a) + 320 - 800, ry = y(a) + 180 - 450;
            const double ex = -(x(b) - x(a)) - da * ry, ey = -(y(b) - y(a)) + da * rx;
            worst = std::max({worst, std::abs(s.dx * 360 - ex), std::abs(s.dy * 360 - ey)});
            sum += std::hypot(s.dx * 360 - ex, s.dy * 360 - ey) / 149;
            worstTurn = std::max(worstTurn, std::abs(s.angle - da));
        }
        // Pixels of 360. The source itself was rounded to whole pixels in both pictures of a pair.
        QVERIFY2(worst < 2 && sum < 0.8, qPrintable(QString("%1 %2").arg(worst).arg(sum)));
        QVERIFY2(worstTurn < 0.002, qPrintable(QString::number(worstTurn)));
    }
    // End to end: the finished pictures shake far less, keep the pan and show no edges.
    void stabilisedPicture()
    {
        QFile::remove(cache::dir("motion") + '/' + cache::key(fixture("shaky.mp4")));
        Project p = Project::create("s", 640, 360, {30, 1});
        Media m = *probeMedia(fixture("shaky.mp4"));
        m.id = "m";
        p.media.append(m);
        const QString id = ops::addClip(p, ops::clipFromMedia(p, m), p.mainTrack(), 0, {});
        auto gpu = OffscreenRenderer::create();
        QVERIFY(gpu);
        const auto shake = [&](double strength, double *pan) {
            p.clip(id)->params["stabilise"].v = strength;
            SceneBuilder b;
            SceneBuilder::Options o;
            o.measure = true;
            Pyramid last;
            std::vector<QPointF> d;
            for (int i = 20; i < 130; ++i) {
                const ScenePtr s = b.build(p, p.fps.at(i), o);
                const QImage img = gpu->renderImage(*s, {640, 360});
                Pyramid now(Gray::from(*Picture::fromImage(img), 360));
                if (i > 20) {
                    Similarity k;
                    double share = 0;
                    if (!flow::agree(flow::follow(last, now, flow::features(last.base(), {0, 0, 640, 360}, 120)), 1, &k, &share))
                        qFatal("nothing to follow");
                    d.push_back(k.map({320, 180}) - QPointF(320, 180));
                }
                last = std::move(now);
            }
            double sum = 0;
            *pan = 0;
            for (size_t i = 1; i < d.size(); ++i) {
                const QPointF j = d[i] - d[i - 1];
                sum += j.x() * j.x() + j.y() * j.y();
                *pan += d[i].x() / double(d.size() - 1);
            }
            return std::sqrt(sum / double(d.size() - 1));
        };
        double pan0 = 0, pan1 = 0;
        const double before = shake(0, &pan0), after = shake(0.5, &pan1);
        QVERIFY2(after < before / 6, qPrintable(QString("%1 -> %2").arg(before).arg(after)));
        QVERIFY2(std::abs(pan1 / pan0 - 1.1) < 0.25, qPrintable(QString("%1 -> %2").arg(pan0).arg(pan1))); // still pans, a little faster because enlarged
        // The corners of the finished picture always lie within the original.
        for (double strength : {0.1, 0.5, 1.}) {
            const Steady st(CameraPath::load(m.path), 0, m.duration, strength);
            QVERIFY(st.zoom() > 1 && st.zoom() <= 1.4);
            for (int i = 0; i < 150; ++i)
                for (const QPointF c : {QPointF(-8. / 9, -.5), QPointF(8. / 9, -.5), QPointF(-8. / 9, .5), QPointF(8. / 9, .5)}) {
                    const QPointF q = st.at(p.fps.at(i)).map(c);
                    QVERIFY(std::abs(q.x()) < 8. / 9 + 1e-6 && std::abs(q.y()) < .5 + 1e-6);
                }
        }
        // Without measuring, the preview says that something is missing instead of guessing.
        QFile::remove(cache::dir("motion") + '/' + cache::key(fixture("shaky.mp4")));
        SceneBuilder b;
        QVERIFY(b.build(p, kSecond, {})->unsteady);
    }
    void followsAnObject()
    {
        // The patch starts at (60, 120), is 120 wide and moves 80 px/s to the right.
        const auto centre = [](double t) { return QPointF((60 + 80 * t + 60) / 640, (120 + 60 * std::sin(t * 1.5) + 60) / 360); };
        const double at = 2;
        const QPointF c = centre(at);
        const ObjectTrack k = followObject(fixture("object.mp4"), {c.x() - .08, c.y() - .14, .16, .28}, 2 * kSecond, 0, 5 * kSecond);
        QVERIFY(!k.lost);
        QVERIFY2(k.spots.size() >= 148, qPrintable(QString::number(k.spots.size())));
        double worst = 0;
        for (const auto &s : k.spots) {
            const QPointF e = centre(toSeconds(s.t));
            worst = std::max({worst, std::abs(e.x() - s.centre.x()) * 640, std::abs(e.y() - s.centre.y()) * 360});
            QVERIFY(std::abs(s.scale - 1) < 0.05);
        }
        QVERIFY2(worst < 3, qPrintable(QString::number(worst))); // pixels, over five seconds
    }
    void losesWhatIsGone()
    {
        const ObjectTrack k = followObject(fixture("cuts.mp4"), {.3, .3, .3, .3}, kSecond / 2, 0, 5 * kSecond);
        QVERIFY(k.lost);
        QVERIFY(k.spots.back().t < kSecond * 1.6);
    }
    void cuts()
    {
        const auto c = findCuts(fixture("cuts.mp4"), 0, 7 * kSecond, 0.5);
        QStringList s;
        for (Ticks t : c)
            s << QString::number(toSeconds(t), 'f', 3);
        QCOMPARE(s.join(' '), QString("1.500 3.700 4.700"));
        QVERIFY(findCuts(fixture("shaky.mp4"), 0, 5 * kSecond, 0.5).empty()); // shaking is not a cut
        QCOMPARE(int(findCuts(fixture("cuts.mp4"), 2 * kSecond, 4 * kSecond, 0.5).size()), 1);
    }
    void silence()
    {
        const auto s = findSilence(fixture("gaps.wav"), 0, 9 * kSecond, -40, kSecond / 2, kSecond / 10);
        // Sound at 1–2.5, 4–4.4 and 6–8 s; a tenth of a second is left around it.
        QCOMPARE(int(s.size()), 4);
        const double expect[][2] = {{0, .9}, {2.6, 3.9}, {4.5, 5.9}, {8.1, 9}};
        for (int i = 0; i < 4; ++i) {
            QVERIFY2(std::abs(toSeconds(s[size_t(i)].from) - expect[i][0]) < .02, qPrintable(QString::number(toSeconds(s[size_t(i)].from))));
            QVERIFY2(std::abs(toSeconds(s[size_t(i)].to) - expect[i][1]) < .02, qPrintable(QString::number(toSeconds(s[size_t(i)].to))));
        }
        QCOMPARE(int(findSilence(fixture("gaps.wav"), 0, 9 * kSecond, -40, 3 * kSecond / 2, kSecond / 10).size()), 2);
    }
    void beats()
    {
        const Beats b = findBeats(fixture("beat128.wav"), 0, 20 * kSecond);
        QVERIFY2(std::abs(b.tempo - 128) < 1, qPrintable(QString::number(b.tempo)));
        double worst = 0;
        for (Ticks t : b.at) {
            const double k = (toSeconds(t) - 0.7) / 0.46875;
            worst = std::max(worst, std::abs(k - std::round(k)) * 0.46875);
        }
        QVERIFY2(worst < 0.03, qPrintable(QString::number(worst)));
        QVERIFY2(b.at.size() >= 39 && b.at.size() <= 42, qPrintable(QString::number(b.at.size())));
        QVERIFY(findBeats(fixture("tone.wav"), 0, 10 * kSecond).at.empty()); // a steady tone has no beat
    }
    void recordingsLineUp()
    {
        const Offset o = soundOffset(fixture("talk.wav"), fixture("talk2.wav"));
        QVERIFY2(o.certainty > 0.4, qPrintable(QString::number(o.certainty)));
        QVERIFY2(std::abs(toSeconds(o.shift) + 2.3456) < 0.001, qPrintable(QString::number(toSeconds(o.shift), 'f', 5)));
        const Offset r = soundOffset(fixture("talk2.wav"), fixture("talk.wav"));
        QVERIFY(std::abs(toSeconds(r.shift) - 2.3456) < 0.001);
        const Offset none = soundOffset(fixture("talk.wav"), fixture("beat128.wav"));
        QVERIFY2(none.certainty < o.certainty * 0.7, qPrintable(QString::number(none.certainty)));
    }
    // --- From findings to changes of the project
    void timesInClips()
    {
        Clip c;
        c.duration = 4 * kSecond;
        c.srcIn = 10 * kSecond;
        c.speed = 2;
        QCOMPARE(ops::localAt(c, 14 * kSecond), 2 * kSecond);
        QCOMPARE(ops::localAt(c, 9 * kSecond), -1);
        QCOMPARE(ops::localAt(c, 19 * kSecond), -1);
        c.reverse = true;
        QCOMPARE(ops::localAt(c, 14 * kSecond), 2 * kSecond);
        QCOMPARE(ops::localAt(c, 18 * kSecond), 0);
        c.speedCurve = {{0, 1}, {.5, 4}, {1, 1}};
        for (Ticks l : {kSecond / 3, kSecond, 3 * kSecond})
            QVERIFY(std::abs(ops::localAt(c, c.sourceTime(l)) - l) < kSecond / 10000);
    }
    void silenceIsCutOut()
    {
        Project p = Project::create("s", 640, 360, {30, 1});
        Media m = *probeMedia(fixture("gaps.wav"));
        m.id = "m";
        m.kind = MediaKind::Video; // so that it goes on the main track
        m.width = 640;
        m.height = 360;
        p.media.append(m);
        Clip video = ops::clipFromMedia(p, m);
        video.linkId = "pair";
        const QString id = ops::addClip(p, video, p.mainTrack(), 0, {});
        // The same sound once more on its own track, linked, as after "Separate audio"
        Clip sound = *p.clip(id);
        sound.id = newId();
        Track t = ops::newTrack(TrackKind::Audio);
        t.clips.append(sound);
        p.tracks.append(t);
        const auto quiet = findSilence(m.path, 0, m.duration, -40, kSecond / 2, kSecond / 10);
        const Ticks saved = ops::removeSource(p, id, quiet, {});
        QVERIFY2(std::abs(toSeconds(saved) - 4.5) < .15, qPrintable(QString::number(toSeconds(saved))));
        const QList<Clip> a = p.tracks[p.mainTrack()].clips, b = p.tracks.last().clips;
        QCOMPARE(a.size(), 3);
        QCOMPARE(b.size(), 3);
        for (int i = 0; i < 3; ++i) { // picture and sound stay together, without gaps
            QCOMPARE(a[i].start, b[i].start);
            QCOMPARE(a[i].duration, b[i].duration);
            QCOMPARE(a[i].srcIn, b[i].srcIn);
            QCOMPARE(a[i].linkId, b[i].linkId);
            QCOMPARE(a[i].start, i ? a[i - 1].end() : 0);
        }
        QVERIFY(a[0].linkId != a[1].linkId);
        QVERIFY(std::abs(toSeconds(a[1].srcIn) - 3.9) < .05);
        QCOMPARE(ops::removeSource(p, a[0].id, {{0, 9 * kSecond}}, {}), 0); // never everything
    }
    void splitAtCutsAndBeats()
    {
        Project p = Project::create("s", 640, 360, {30, 1});
        Media m = *probeMedia(fixture("cuts.mp4"));
        m.id = "m";
        p.media.append(m);
        const QString id = ops::addClip(p, ops::clipFromMedia(p, m), p.mainTrack(), 0, {});
        QCOMPARE(ops::splitAtSource(p, id, {kSecond * 3 / 2, kSecond * 37 / 10, 100 * kSecond}), 2);
        const auto &clips = p.tracks[p.mainTrack()].clips;
        QCOMPARE(clips.size(), 3);
        QCOMPARE(clips[1].start, p.fps.at(45));
        QCOMPARE(clips[2].start, p.fps.at(111));
        std::vector<Ticks> beats;
        for (int i = 0; i < 12; ++i)
            beats.push_back(i * kSecond / 2);
        QCOMPARE(ops::markBeats(p, clips[1].id, beats, 1), 5); // 1.5 … 3.5 s
        QCOMPARE(ops::markBeats(p, clips[1].id, beats, 1), 5); // replaces, does not double
        QCOMPARE(p.markers.size(), 5);
        QCOMPARE(p.markers[0].t, p.fps.at(45));
    }
    void clipsLineUp()
    {
        Project p = Project::create("s", 640, 360, {30, 1});
        for (const char *f : {"talk.wav", "talk2.wav"}) {
            Media m = *probeMedia(fixture(f));
            m.id = f;
            p.media.append(m);
        }
        const QString a = ops::addClip(p, ops::clipFromMedia(p, p.media[0]), -1, 3 * kSecond, {});
        const QString b = ops::addClip(p, ops::clipFromMedia(p, p.media[1]), -1, 0, {});
        const Offset o = soundOffset(p.media[0].path, p.media[1].path);
        QVERIFY(ops::lineUp(p, a, b, o.shift));
        QVERIFY2(std::abs(toSeconds(p.clip(b)->start) - 5.3456) < 1. / 60 + 1e-3, qPrintable(QString::number(toSeconds(p.clip(b)->start))));
        const Offset back = soundOffset(p.media[1].path, p.media[0].path);
        p.tracks[p.find(b).track].clips[0].start = 0; // now the other must begin before the project does
        QVERIFY(ops::lineUp(p, b, a, back.shift));
        QCOMPARE(p.clip(a)->start, 0);
        QVERIFY2(std::abs(toSeconds(p.clip(a)->srcIn) - 2.3456) < 1. / 30, qPrintable(QString::number(toSeconds(p.clip(a)->srcIn))));
    }
    // A title attached to the moving object stays on it in the finished picture.
    void titleFollowsObject()
    {
        Project p = Project::create("s", 1280, 720, {30, 1});
        Media m = *probeMedia(fixture("object.mp4"));
        m.id = "m";
        p.media.append(m);
        const QString base = ops::addClip(p, ops::clipFromMedia(p, m), p.mainTrack(), 0, {});
        p.clip(base)->params["scale"].v = 1.5;
        p.clip(base)->params["x"].v = 0.1;
        p.clip(base)->flipH = true;
        Clip title;
        title.type = ClipType::Text;
        title.duration = 3 * kSecond;
        title.params["y"].v = -0.2;
        const QString id = ops::addClip(p, title, -1, kSecond, {});
        const ObjectTrack k = followObject(m.path, {(60 + 80. * 2) / 640, (120 + 60 * std::sin(3.)) / 360, 120. / 640, 120. / 360}, 2 * kSecond, 0, m.duration);
        QVERIFY(ops::follow(p, id, base, k, 2 * kSecond, {}));
        const Clip *c = p.clip(id);
        QVERIFY2(c->params["x"].keys.size() >= 2 && c->params["x"].keys.size() < 40, qPrintable(QString::number(c->params["x"].keys.size()))); // not one per picture
        const auto expected = [](double t) { // centre of the object on the canvas
            const double u = (120 + 80 * t) / 640, v = (180 + 60 * std::sin(t * 1.5)) / 360;
            return QPointF(((1 - u) - 0.5) * 1.5 + 0.1, (v - 0.5) * 1.5);
        };
        QVERIFY(std::abs(c->value("y", kSecond) + 0.2) < 1e-9); // unchanged where it was attached
        const QPointF e0 = expected(2);
        for (double t = 1; t < 3.95; t += 0.1) {
            const Ticks l = fromSeconds(t) - c->start;
            const QPointF moved = expected(t) - e0;
            QVERIFY2(std::abs(c->value("x", l) - moved.x()) < 0.012 && std::abs(c->value("y", l) + 0.2 - moved.y()) < 0.016,
                     qPrintable(QString("%1: %2 %3 / %4 %5").arg(t).arg(c->value("x", l)).arg(c->value("y", l) + .2).arg(moved.x()).arg(moved.y())));
        }
    }
};
QTEST_MAIN(TestAnalysis)
#include "tst_analysis.moc"
