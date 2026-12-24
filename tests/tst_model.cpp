#include "model/project.h"
#include <QJsonDocument>
#include <QtTest>
using namespace cutora;

class TestModel : public QObject {
    Q_OBJECT
private slots:
    void frameRatesAreExact()
    {
        for (FrameRate r : {FrameRate{24, 1}, {25, 1}, {30, 1}, {60, 1}, {24000, 1001}, {30000, 1001}, {60000, 1001}, {120, 1}}) {
            QCOMPARE(r.at(r.num), kSecond * r.den);
            for (qint64 i : {0ll, 1ll, 7ll, 1234567ll}) {
                QCOMPARE(r.at(i), i * r.frame());
                QCOMPARE(r.indexAt(r.at(i)), i);
                QCOMPARE(r.indexAt(r.at(i) + r.frame() - 1000), i);
            }
        }
    }
    void keyframes()
    {
        Param p{5, {}};
        QCOMPARE(p.at(123), 5.0);
        p.setKey(100, 1, 0, Easing::Linear);
        p.setKey(200, 3, 0, Easing::Hold);
        p.setKey(300, 9, 0);
        QCOMPARE(p.at(0), 1.0);
        QCOMPARE(p.at(150), 2.0);
        QCOMPARE(p.at(299), 3.0);
        QCOMPARE(p.at(300), 9.0);
        QCOMPARE(p.at(999), 9.0);
        p.setKey(201, 4, 5);
        QCOMPARE(p.keys.size(), 3);
        QCOMPARE(p.keys[1].v, 4.0);
    }
    void speedCurveMatchesNumericIntegral()
    {
        Clip c;
        c.duration = 4 * kSecond;
        c.srcIn = kSecond;
        c.speedCurve = {{0, 1}, {0.3, 4}, {0.6, 0.5}, {1, 2}};
        double sum = 0;
        const int n = 40000;
        for (int i = 0; i < n; ++i) {
            const double x = (i + 0.5) / n;
            double y = 0;
            for (int k = 0; k + 1 < c.speedCurve.size(); ++k) {
                const QPointF a = c.speedCurve[k], b = c.speedCurve[k + 1];
                if (x >= a.x() && x <= b.x())
                    y = a.y() + (b.y() - a.y()) * (x - a.x()) / (b.x() - a.x());
            }
            sum += y / n;
            if (i % 5000 == 4999)
                QVERIFY(std::abs(toSeconds(c.sourceOffset(Ticks(double(c.duration) * (i + 1) / n))) - sum * 4) < 1e-4);
        }
        QVERIFY(std::abs(c.averageSpeed() - sum) < 1e-5);
        const Ticks forward = c.sourceTime(kSecond);
        c.reverse = true;
        QCOMPARE(c.sourceTime(0), c.srcIn + c.sourceSpan());
        QCOMPARE(c.sourceTime(kSecond) - c.srcIn, c.sourceSpan() - (forward - c.srcIn));
    }
    void jsonRoundTrip()
    {
        Project p = Project::create("Tëst ☃", 1080, 1920, {30000, 1001});
        p.media.append({"m1", "C:/v/a b.mp4", "a b.mp4", MediaKind::Video, 10 * kSecond, 1920, 1080, 29.97, true, false, "h264", 123456789012, {}});
        Clip c;
        c.id = "c1"; c.mediaId = "m1"; c.duration = 3 * kSecond; c.srcIn = 7; c.speedCurve = {{0, 1}, {1, 3}};
        c.reverse = c.flipH = c.chromaKey = true; c.keepPitch = false;
        c.params["scale"].setKey(0, 1, 0, Easing::Linear);
        c.params["scale"].setKey(kSecond, 2.5, 0, Easing::Hold);
        c.params["volume"].v = 0.3;
        c.curves["rgb"] = "0,0;0.5,0.7;1,1";
        c.mask = {"heart", true};
        c.effects.append({"e1", "glitch", false, {{"amount", Param{0.4, {}}}}, {{"color", "#ff112233"}}});
        c.transition = {"fade", kSecond / 3};
        c.animIn = {"pop", kSecond / 4};
        p.tracks[0].clips.append(c);
        Clip t;
        t.id = "t1"; t.type = ClipType::Text; t.duration = kSecond;
        t.text.text = "Line 1\nLine 2"; t.text.words = {{"Line", 0, 100}, {"1", 100, 200}}; t.text.wordMode = "karaoke"; t.text.strokeWidth = 0.1;
        Track tt; tt.id = "tt"; tt.kind = TrackKind::Text; tt.hidden = true; tt.clips.append(t);
        p.tracks.prepend(tt);
        p.markers = {{kSecond, "beat", true}};

        Project q;
        QString err;
        const QByteArray bytes = QJsonDocument(p.toJson()).toJson();
        QVERIFY2(Project::fromJson(QJsonDocument::fromJson(bytes).object(), &q, &err), qPrintable(err));
        QVERIFY(p == q);
    }
    void rejectsForeignAndNewerFiles()
    {
        Project q;
        QString err;
        QVERIFY(!Project::fromJson({}, &q, &err));
        QVERIFY(!err.isEmpty());
        QJsonObject o = Project::create("x", 100, 100, {30, 1}).toJson();
        o["version"] = 99;
        QVERIFY(!Project::fromJson(o, &q, &err));
    }
};
QTEST_APPLESS_MAIN(TestModel)
#include "tst_model.moc"
