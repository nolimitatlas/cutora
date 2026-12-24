#include "appdriver.h"
#include "media/proxy.h"
#include <QJsonDocument>
#include "media/probe.h"
#include "media/videoreader.h"
#include <QGuiApplication>
#include <QtQml/qqmlextensionplugin.h>
Q_IMPORT_QML_PLUGIN(CutoraPlugin)

using namespace cutora;

static QStringList s_warnings;
static QtMessageHandler s_previous;
static void collect(QtMsgType t, const QMessageLogContext &c, const QString &m)
{
    if (t == QtWarningMsg && m.contains(".qml"))
        s_warnings.append(m);
    s_previous(t, c, m);
}

// The way from an empty start to a finished video, through the real interface.
class TestApp : public QObject {
    Q_OBJECT
    AppDriver d;
    Project kept;
    QString path;
    const Track &main() { return d.studio().project().tracks[d.studio().project().mainTrack()]; }

private slots:
    void initTestCase()
    {
        s_previous = qInstallMessageHandler(collect);
        QDir(AppDriver::home("app")).removeRecursively();
        QVERIFY(d.start());
    }
    void createProject()
    {
        d.shot("01-start");
        QVERIFY(d.click("newProject"));
        d.shot("02-new-project");
        QVERIFY(d.item("projectName"));
        QVERIFY(d.click("createProject"));
        QVERIFY(d.item("editor"));
        QVERIFY(d.app->app.projectOpen());
        path = d.app->app.projectPath();
        QVERIFY(QFile::exists(path));
    }
    void import()
    {
        QSignalSpy done(&d.app->app, &AppController::imported);
        d.app->app.importFiles({QUrl::fromLocalFile(fixture("h264_2997.mp4")), QUrl::fromLocalFile(fixture("bframes.mp4")), QUrl::fromLocalFile(fixture("tone.wav")), QUrl::fromLocalFile(fixture("scene_a.png"))});
        QVERIFY(done.wait(10000));
        QCOMPARE(d.studio().project().media.size(), 4);
        d.shot("03-imported");
    }
    void addToTimeline()
    {
        // Double-click in the library
        d.doubleClick(d.at(d.item("media:bframes.mp4"), .5, .3));
        QTRY_COMPARE(main().clips.size(), 1);
        // The project takes the shape of its first clip.
        QCOMPARE(d.studio().canvasWidth(), d.studio().project().media[0].name == "bframes.mp4" ? d.studio().project().media[0].width : d.studio().project().media[1].width);
        // Drag from the library, right behind the first clip
        QQuickItem *tracks = d.item("tracks");
        QQuickItem *first = d.item("clip:" + main().clips[0].id);
        QVERIFY(first);
        d.drag(d.at(d.item("media:h264_2997.mp4"), .3, .3), d.at(first, .98, .5) + QPoint(20, 0));
        QTRY_COMPARE(main().clips.size(), 2);
        QCOMPARE(main().clips[0].end(), main().clips[1].start);
        // Sound finds a track of its own
        d.drag(d.at(d.item("media:tone.wav"), .3, .3), tracks->mapToScene({120, 40}).toPoint());
        QTRY_COMPARE(d.studio().project().tracks.last().kind, TrackKind::Audio);
        d.key(Qt::Key_Z, Qt::ShiftModifier); // fit
        d.shot("04-timeline");
    }
    void splitTrimMove()
    {
        const Ticks before = d.studio().project().duration();
        // Scrub, then split with the keyboard
        d.click("ruler", {}, .2, .5);
        const double at = d.studio().position();
        QVERIFY(at > 0.3);
        d.studio().clearSelection();
        d.key(Qt::Key_B, Qt::ControlModifier);
        QCOMPARE(main().clips.size(), 3);
        QCOMPARE(toSeconds(main().clips[1].start), at);
        // Drag the right edge of the first clip to the left; the magnet closes the gap
        QQuickItem *c = d.item("clip:" + main().clips[0].id);
        const Ticks was = main().clips[0].duration;
        const QPoint edge = c->mapToScene({c->width() - 2, c->height() / 2}).toPoint();
        d.drag(edge, edge - QPoint(30, 0));
        QVERIFY(main().clips[0].duration < was);
        QCOMPARE(main().clips[0].end(), main().clips[1].start);
        QCOMPARE(d.studio().undoLabel(), QString("Trim end"));
        // Move the last clip to the front
        const QString last = main().clips[2].id;
        c = d.item("clip:" + last);
        d.drag(d.at(c), d.item("tracks")->mapToScene({4, 0}).toPoint() + QPoint(0, int(c->mapToItem(d.item("tracks"), QPointF(0, c->height() / 2)).y())));
        QCOMPARE(main().clips[0].id, last);
        // Every step can be taken back
        d.key(Qt::Key_Z, Qt::ControlModifier);
        d.key(Qt::Key_Z, Qt::ControlModifier);
        d.key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(main().clips.size(), 2);
        QCOMPARE(d.studio().project().duration(), before);
        for (int i = 0; i < 3; ++i)
            d.key(Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(main().clips.size(), 3);
        QCOMPARE(main().clips[0].id, last);
        d.shot("05-edited");
    }
    void overlayAndText()
    {
        d.studio().seek(0.5);
        d.key(Qt::Key_T, Qt::ControlModifier);
        QCOMPARE(d.studio().current()["kind"].toString(), QString("text"));
        d.studio().set("text.text", "Hello Cutora");
        // Drag the text on the picture
        QQuickItem *stage = d.item("stage");
        const double y0 = d.studio().param("y");
        d.drag(d.at(stage), d.at(stage) + QPoint(0, 60));
        QVERIFY(d.studio().param("y") > y0 + 0.05);
        d.shot("06-text");
        // Picture in picture, above the main track
        d.drag(d.at(d.item("media:scene_a.png"), .3, .3), d.item("tracks")->mapToScene({200, 6}).toPoint());
        QCOMPARE(d.studio().current()["kind"].toString(), QString("image"));
        QVERIFY(!d.studio().current()["mainTrack"].toBool());
        d.studio().seek(d.studio().current()["start"].toDouble() + 0.2);
        QQuickItem *corner = d.item("corner3");
        QVERIFY(corner);
        d.drag(d.at(corner), d.at(corner) - QPoint(120, 70));
        QVERIFY2(d.studio().param("scale") < 0.8, qPrintable(QString::number(d.studio().param("scale"))));
        d.shot("07-overlay");
    }
    void panels()
    {
        for (const char *t : {"audio", "text", "effects", "transitions", "filters"}) {
            QVERIFY(d.click(QStringLiteral("tab:") + t));
            QTest::qWait(700);
            d.shot(qPrintable(QStringLiteral("08-%1").arg(QLatin1String(t))));
        }
        d.click("tab:media");
        for (const char *t : {"picture", "colour", "speed", "motion", "effects"}) {
            d.studio().select(main().clips[0].id);
            d.item("inspector")->setProperty("wanted", t);
            d.shot(qPrintable(QStringLiteral("09-%1").arg(QLatin1String(t))));
        }
    }
    void playback()
    {
        d.studio().seek(0);
        d.key(Qt::Key_Space);
        QVERIFY(d.studio().playing());
        QTRY_VERIFY(d.studio().position() > 0.8);
        d.key(Qt::Key_Space);
        QVERIFY(!d.studio().playing());
        d.key(Qt::Key_Right);
        const double p = d.studio().position();
        QCOMPARE(p, toSeconds(d.studio().project().fps.snap(fromSeconds(p))));
    }
    void saveAndReopen()
    {
        d.key(Qt::Key_S, Qt::ControlModifier);
        QCOMPARE(d.app->app.saveState(), QString("saved"));
        kept = d.studio().project();
        QVERIFY(d.click("home"));
        QVERIFY(!d.app->app.projectOpen());
        QTRY_VERIFY(d.app->app.projects().value(0).toMap()["cover"].toString() != "");
        d.shot("10-dashboard");
        d.stop(); // a complete restart
        QVERIFY(d.start());
        QCOMPARE(d.app->app.projects().size(), 1);
        QVERIFY(d.app->app.openProject(path));
        QVERIFY(d.item("editor"));
        QVERIFY(d.studio().project() == kept);
    }
    void exportVideo()
    {
        QVERIFY(d.click("export"));
        QVERIFY(d.item("exportName"));
        d.shot("11-export");
        QSignalSpy done(ExportController::instance(), &ExportController::finished);
        QVERIFY(d.click("startExport"));
        QTest::qWait(300);
        d.shot("12-exporting");
        QVERIFY(done.size() || done.wait(60000));
        const QVariantMap r = ExportController::instance()->result();
        QVERIFY2(r["ok"].toBool(), qPrintable(r["error"].toString()));
        d.shot("13-exported");
        QString error;
        const auto m = probeMedia(r["path"].toString(), &error);
        QVERIFY2(m, qPrintable(error));
        QVERIFY(std::abs(toSeconds(m->duration - kept.duration())) < 0.1);
        QVERIFY(m->hasAudio);
        // Every checked frame shows the number the project says it should
        auto reader = VideoReader::open(r["path"].toString(), {});
        QVERIFY(reader);
        SceneBuilder builder;
        for (int i : {0, 7, 12}) {
            const Ticks t = kept.fps.at(i);
            const ScenePtr s = builder.build(kept, t, {});
            QVERIFY(!s->items.isEmpty());
            QCOMPARE(frameNumber(reader->frameAt(t)), frameNumber(s->items[0].a.picture));
        }
    }
    void lightTheme()
    {
        d.key(Qt::Key_Escape);
        d.app->app.setSetting("dark", false);
        d.studio().select(main().clips[0].id);
        d.shot("14-light");
        d.app->app.setSetting("dark", true);
    }
    void recoveryAfterCrash()
    {
        d.studio().seek(0);
        d.studio().split();
        d.app->app.save();
        // As if the process had been killed: the marker stays behind.
        const QString p = d.app->app.projectPath();
        d.stop();
        QSettings(AppController::dataDir("settings") + "/cutora.ini", QSettings::IniFormat).setValue("session/open", p);
        QVERIFY(d.start());
        QCOMPARE(d.app->app.recovery()["path"].toString(), p);
        d.shot("15-recovery");
    }
    // Large videos get a small copy in the background, which the user can delete.
    void previewCopies()
    {
        AppController &a = d.app->app;
        QFile::remove(proxyPath(fixture("uhd.mp4")));
        a.newProject("copies", 1920, 1080, 30, 1, false);
        QSignalSpy done(&a, &AppController::imported);
        a.importFiles({QUrl::fromLocalFile(fixture("uhd.mp4"))});
        QVERIFY(done.wait(10000));
        QTRY_COMPARE(a.proxies()->waiting(), 1);
        d.shot("20-copy-in-progress");
        const auto media = [&] { return d.studio().project().media.value(0); };
        QTRY_VERIFY_WITH_TIMEOUT(!media().proxy.isEmpty(), 60000);
        QCOMPARE(a.proxies()->waiting(), 0);
        QTRY_VERIFY(!d.studio().editor().dirty()); // the copy is not a change of the project
        QVERIFY(!QJsonDocument(d.studio().project().toJson()).toJson().contains("proxies"));

        d.studio().addMedia(media().id);
        d.studio().seek(2);
        const auto width = [&] { const auto s = d.studio().player()->sceneFor(); return s && s->items.size() ? s->items[0].a.picture->width : 0; };
        QTRY_COMPARE(width(), 3840); // at rest the original
        d.studio().play(1);
        QTRY_COMPARE(width(), 1280);
        d.studio().pause();
        QTRY_COMPARE(width(), 3840);
        a.clearCache("proxies");
        QTRY_VERIFY(media().proxy.isEmpty());
        QTRY_COMPARE(a.cacheSize("proxies"), 0.);
        QTest::qWait(600);
        QCOMPARE(a.proxies()->waiting(), 0); // not made again right away
        d.studio().play(1);
        QTRY_VERIFY(d.studio().position() > 2.3);
        d.studio().pause();
        a.closeProject();
    }
    void noInterfaceErrors()
    {
        s_warnings.removeDuplicates();
        QVERIFY2(s_warnings.isEmpty(), qPrintable("\n" + s_warnings.join('\n')));
    }
    void cleanupTestCase() { d.stop(); }
};
QTEST_MAIN(TestApp)
#include "tst_app.moc"
