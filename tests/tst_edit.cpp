#include "edit/editor.h"
#include <QRandomGenerator>
#include <QtTest>
using namespace cutora;

static const Ticks F = FrameRate{30, 1}.frame();

class TestEdit : public QObject {
    Q_OBJECT
    ops::Options on, off{false, false};

    Project base()
    {
        Project p = Project::create("t", 1920, 1080, {30, 1});
        p.media.append({"v", "v.mp4", "v", MediaKind::Video, 10 * kSecond, 1920, 1080, 30, true, false, "h264", 1, {}});
        p.media.append({"a", "a.mp3", "a", MediaKind::Audio, 60 * kSecond, 0, 0, 0, true, false, "mp3", 1, {}});
        p.media.append({"i", "i.png", "i", MediaKind::Image, 0, 800, 600, 0, false, true, "png", 1, {}});
        return p;
    }
    QString add(Project &p, const QString &media, double at, double dur, int track, const ops::Options &o)
    {
        return ops::addClip(p, ops::clipFromMedia(p, *p.mediaById(media), fromSeconds(dur)), track, fromSeconds(at), o);
    }
    static void checkInvariants(const Project &p)
    {
        int mains = 0;
        QSet<QString> ids;
        for (const Track &t : p.tracks) {
            mains += t.main;
            for (int i = 0; i < t.clips.size(); ++i) {
                const Clip &c = t.clips[i];
                QVERIFY(!ids.contains(c.id));
                ids.insert(c.id);
                QVERIFY(c.start >= 0);
                QVERIFY(c.duration >= F);
                QCOMPARE(c.start % F, 0);
                QCOMPARE(c.duration % F, 0);
                if (i)
                    QVERIFY(t.clips[i - 1].end() <= c.start);
                const Media *m = p.mediaById(c.mediaId);
                if (m && m->kind != MediaKind::Image && !c.freeze) {
                    QVERIFY2(c.srcIn >= -200, qPrintable(QString::number(c.srcIn)));
                    QVERIFY2(c.srcIn + c.sourceSpan() <= m->duration + 200, qPrintable(QString::number(c.srcIn + c.sourceSpan() - m->duration)));
                }
            }
        }
        QCOMPARE(mains, 1);
    }

private slots:
    void magnetKeepsMainTight()
    {
        Project p = base();
        const QString a = add(p, "v", 0, 2, 0, on), b = add(p, "v", 9, 3, 0, on), c = add(p, "v", 2, 1, 0, on);
        QCOMPARE(p.clip(a)->start, 0);
        QCOMPARE(p.clip(c)->start, 2 * kSecond);
        QCOMPARE(p.clip(b)->start, 3 * kSecond);
        ops::remove(p, {a}, false, on);
        QCOMPARE(p.clip(c)->start, 0);
        QCOMPARE(p.clip(b)->start, kSecond);
        ops::move(p, {b}, b, 0, 0, on);
        QCOMPARE(p.clip(b)->start, 0);
        checkInvariants(p);
    }
    void linkageCarriesOverlays()
    {
        Project p = base();
        const QString a = add(p, "v", 0, 2, 0, on), b = add(p, "v", 9, 3, 0, on);
        const QString o = add(p, "i", 2.5, 1, -1, on);
        QCOMPARE(p.clip(o)->start, fromSeconds(2.5));
        ops::trimEnd(p, a, kSecond, on);
        QCOMPARE(p.clip(b)->start, kSecond);
        QCOMPARE(p.clip(o)->start, fromSeconds(1.5));
        checkInvariants(p);
    }
    void overlapGoesToAnotherTrack()
    {
        Project p = base();
        add(p, "v", 0, 2, 0, off);
        add(p, "i", 0, 2, -1, off);
        add(p, "i", 1, 2, -1, off);
        add(p, "a", 0, 5, -1, off);
        add(p, "a", 1, 5, -1, off);
        QCOMPARE(p.tracks.size(), 5);
        QCOMPARE(p.mainTrack(), 2);
        QCOMPARE(p.tracks.last().kind, TrackKind::Audio);
        checkInvariants(p);
    }
    void splitKeepsPictureContinuous_data()
    {
        QTest::addColumn<bool>("reverse");
        QTest::addColumn<bool>("curve");
        QTest::newRow("plain") << false << false;
        QTest::newRow("reverse") << true << false;
        QTest::newRow("curve") << false << true;
        QTest::newRow("reverse curve") << true << true;
    }
    void splitKeepsPictureContinuous()
    {
        QFETCH(bool, reverse);
        QFETCH(bool, curve);
        Project p = base();
        const QString id = add(p, "v", 0, 6, 0, on);
        p.clip(id)->srcIn = kSecond;
        p.clip(id)->reverse = reverse;
        if (curve)
            ops::setSpeedCurve(p, id, {{0, 1}, {0.4, 3}, {0.7, 0.5}, {1, 1}}, on);
        p.clip(id)->params["x"].setKey(0, 0, 0, Easing::Linear);
        p.clip(id)->params["x"].setKey(3 * kSecond, 1, 0, Easing::Linear);
        const Clip whole = *p.clip(id);
        const Ticks at = 47 * F;
        const QString right = ops::split(p, id, at);
        QVERIFY(!right.isEmpty());
        const Clip l = *p.clip(id), r = *p.clip(right);
        QCOMPARE(l.duration + r.duration, whole.duration);
        for (Ticks t = 0; t < whole.duration; t += 5 * F) {
            const Clip &c = t < at ? l : r;
            QVERIFY2(std::abs(c.sourceTime(t - c.start) - whole.sourceTime(t)) < 100, qPrintable(QString::number(toSeconds(t))));
            QVERIFY(std::abs(c.value("x", t - c.start) - whole.value("x", t)) < 1e-6);
        }
        QVERIFY(ops::split(p, id, 0).isEmpty());
        checkInvariants(p);
    }
    void trimStopsAtSourceAndNeighbours()
    {
        Project p = base();
        const QString a = add(p, "v", 1, 2, 0, off);
        p.clip(a)->srcIn = kSecond / 2;
        ops::trimStart(p, a, 0, off);
        QCOMPARE(p.clip(a)->srcIn, 0);
        QCOMPARE(p.clip(a)->start, kSecond / 2);
        const QString b = add(p, "v", 5, 1, 0, off);
        ops::trimEnd(p, a, 99 * kSecond, off);
        QCOMPARE(p.clip(a)->end(), p.clip(b)->start);
        ops::trimEnd(p, b, 99 * kSecond, off);
        QCOMPARE(p.clip(b)->duration, 10 * kSecond);
        ops::trimEnd(p, b, 0, off);
        QCOMPARE(p.clip(b)->duration, F);
        checkInvariants(p);
    }
    void speedKeepsMaterialAndPushesNeighbours()
    {
        Project p = base();
        const QString a = add(p, "v", 0, 4, 0, off), b = add(p, "v", 4, 1, 0, off);
        ops::setSpeed(p, a, 0.5, off);
        QCOMPARE(p.clip(a)->duration, 8 * kSecond);
        QCOMPARE(p.clip(b)->start, 8 * kSecond);
        ops::setSpeed(p, a, 2, on);
        QCOMPARE(p.clip(a)->duration, 2 * kSecond);
        QCOMPARE(p.clip(b)->start, 2 * kSecond);
        checkInvariants(p);
    }
    void detachedAudioStaysInStep()
    {
        Project p = base();
        const QString v = add(p, "v", 0, 4, 0, off);
        p.clip(v)->params["volume"].v = 0.5;
        const QString a = ops::detachAudio(p, v);
        QVERIFY(p.clip(v)->muted);
        QCOMPARE(p.clip(a)->value("volume", 0), 0.5);
        ops::trimStart(p, v, kSecond, off);
        QCOMPARE(p.clip(a)->srcIn, kSecond);
        QCOMPARE(p.clip(a)->start, kSecond);
        ops::move(p, {v}, v, 3 * kSecond, 0, off);
        QCOMPARE(p.clip(a)->start, 3 * kSecond);
        QCOMPARE(p.find(a).track, p.tracks.size() - 1);
        checkInvariants(p);
    }
    void freezeFrameSplicesStill()
    {
        Project p = base();
        const QString v = add(p, "v", 0, 4, 0, on);
        const QString s = ops::freezeFrame(p, v, kSecond, 2 * kSecond, on);
        QCOMPARE(p.tracks[0].clips.size(), 3);
        QCOMPARE(p.clip(s)->start, kSecond);
        QCOMPARE(p.clip(s)->sourceTime(kSecond), kSecond);
        QCOMPARE(p.duration(), 6 * kSecond);
        checkInvariants(p);
    }
    void transitionNeverMovesTheCut()
    {
        Project p = base();
        add(p, "v", 0, 2, 0, on);
        const QString b = add(p, "v", 9, 2, 0, on);
        p.clip(b)->transition = {"fade", 10 * kSecond};
        TransitionSpan s;
        QVERIFY(transitionAt(p.tracks[0], 1, &s));
        QCOMPARE(s.cut, 2 * kSecond);
        QCOMPARE(s.to - s.from, 2 * kSecond);
        QCOMPARE(p.duration(), 4 * kSecond);
        ops::remove(p, {p.tracks[0].clips[0].id}, false, on);
        QVERIFY(p.clip(b)->transition.type.isEmpty());
    }
    void undoIsOneStepPerGesture()
    {
        Editor e;
        Project p = base();
        const QString a = add(p, "v", 0, 4, 0, on);
        e.reset(p);
        e.beginGesture();
        for (int i = 1; i < 20; ++i)
            e.edit("Scale", [&](Project &p) { p.clip(a)->params["scale"].v = i; }, "scale");
        e.endGesture();
        e.beginGesture();
        for (int i = 1; i < 20; ++i)
            e.preview("Trim", [&](Project &p) { ops::trimEnd(p, a, (100 - i) * F, on); });
        e.endGesture();
        QCOMPARE(e.project().clip(a)->duration, 81 * F);
        e.undo();
        QCOMPARE(e.project().clip(a)->duration, 4 * kSecond);
        QCOMPARE(e.project().clip(a)->value("scale", 0), 19.0);
        e.undo();
        QVERIFY(e.project() == p);
        QVERIFY(!e.canUndo());
        e.redo();
        e.redo();
        QCOMPARE(e.project().clip(a)->duration, 81 * F);
    }
    // Thousands of random edits must never break the document or its history.
    void randomEditing_data()
    {
        QTest::addColumn<int>("seed");
        for (int i = 1; i <= 200; ++i)
            QTest::addRow("%d", i) << i;
    }
    void randomEditing()
    {
        QFETCH(int, seed);
        QRandomGenerator rng(seed);
        Editor e;
        e.reset(base());
        QList<Project> states{e.project()};
        for (int step = 0; step < 250; ++step) {
            const ops::Options o{rng.bounded(3) > 0, rng.bounded(3) > 0};
            QStringList ids;
            for (const Track &t : e.project().tracks)
                for (const Clip &c : t.clips)
                    ids << c.id;
            const QString id = ids.isEmpty() ? QString() : ids[rng.bounded(int(ids.size()))];
            const Ticks at = fromSeconds(rng.generateDouble() * 20);
            const int track = rng.bounded(int(e.project().tracks.size()) + 1) - 1;
            const int kind = ids.size() < 4 ? 0 : rng.bounded(12);
            const bool changed = e.edit(QString::number(kind), [&](Project &p) {
                switch (kind) {
                case 0: case 1: {
                    static const char *m[] = {"v", "a", "i"};
                    ops::addClip(p, ops::clipFromMedia(p, *p.mediaById(QLatin1String(m[rng.bounded(3)])), fromSeconds(0.2 + rng.generateDouble() * 6)), track, at, o);
                    break;
                }
                case 2: ops::split(p, id, p.clip(id)->start + p.clip(id)->duration / 3); break;
                case 3: ops::remove(p, {id}, rng.bounded(2), o); break;
                case 4: case 5: ops::move(p, {id}, id, at, track, o); break;
                case 6: ops::trimStart(p, id, at, o); break;
                case 7: ops::trimEnd(p, id, at, o); break;
                case 8: ops::setSpeed(p, id, 0.25 + rng.generateDouble() * 4, o); break;
                case 9: ops::duplicate(p, {id}, o); break;
                case 10: rng.bounded(2) ? (void)ops::detachAudio(p, id) : (void)(p.clip(id)->reverse ^= true); break;
                case 11: ops::setSpeedCurve(p, id, {{0, 1}, {0.5, 0.3 + rng.generateDouble() * 5}, {1, 1}}, o); break;
                }
            });
            checkInvariants(e.project());
            if (QTest::currentTestFailed()) {
                qWarning("operation %d at step %d", kind, step);
                return;
            }
            if (changed)
                states.append(e.project());
        }
        for (int i = states.size() - 2; i >= 0; --i) {
            e.undo();
            QVERIFY(e.project() == states[i]);
        }
        QVERIFY(!e.canUndo());
    }
};
QTEST_APPLESS_MAIN(TestEdit)
#include "tst_edit.moc"
