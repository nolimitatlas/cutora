#include "appdriver.h"
#include "edit/operations.h"
#include "edit/subtitles.h"
#include "media/cache.h"
#include "media/probe.h"
#include "render/compositor.h"
#include <QGuiApplication>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtQml/qqmlextensionplugin.h>
Q_IMPORT_QML_PLUGIN(CutoraPlugin)
using namespace cutora;

static QStringList s_warnings, s_toasts;
static QtMessageHandler s_previous;
static void collect(QtMsgType t, const QMessageLogContext &c, const QString &m)
{
    if (t == QtWarningMsg && m.contains(".qml"))
        s_warnings.append(m);
    s_previous(t, c, m);
}

// Files that go in and out of a project, menus, dragging from the browsers,
// curve and colour editors and shortcuts, all in the real window.
#ifdef Q_OS_WIN
#include <windows.h>
// The files below `folder` that this program holds open.
static QStringList openFiles(const QString &folder)
{
    QStringList out;
    const QString name = QFileInfo(folder).fileName();
    for (quintptr h = 4; h < 20000; h += 4) {
        wchar_t buf[1024];
        if (GetFileType(HANDLE(h)) != FILE_TYPE_DISK)
            continue;
        const DWORD n = GetFinalPathNameByHandleW(HANDLE(h), buf, 1024, 0);
        if (const QString p = QString::fromWCharArray(buf, int(n)); p.contains(name))
            out.append(p.section(name, 1));
    }
    return out;
}
#else
static QStringList openFiles(const QString &) { return {}; }
#endif

class TestProject : public QObject {
    Q_OBJECT
    AppDriver d;
    QTemporaryDir dir;
    AppController &app() { return d.app->app; }
    Studio &st() { return d.studio(); }
    const Track &main() { return st().project().tracks[st().project().mainTrack()]; }
    QString first() { return main().clips.value(0).id; }
    QImage picture(double t)
    {
        static auto gpu = OffscreenRenderer::create();
        SceneBuilder b;
        return gpu->renderImage(*b.build(st().project(), fromSeconds(t), {}), {320, 180});
    }
    // A fresh project showing one file.
    void beginWith(const char *name, const char *file)
    {
        QVERIFY(app().newProject(name, 640, 360, 30, 1, false));
        QSignalSpy done(&app(), &AppController::imported);
        app().importFiles({QUrl::fromLocalFile(fixture(file))}, true);
        QVERIFY(done.wait(10000));
        QTRY_VERIFY(!st().selection().isEmpty());
        QTest::qWait(300);
        s_toasts.clear();
    }
    void openSection(const char *title)
    {
        QQuickItem *i = d.item(QStringLiteral("section:") + title);
        QVERIFY(i);
        d.reveal(i);
        QVERIFY(d.click(i->objectName(), {}, .4));
        QTest::qWait(100);
    }
    // A fresh project with two clips.
    void begin(const char *name)
    {
        QVERIFY(app().newProject(name, 640, 360, 30, 1, false));
        QSignalSpy done(&app(), &AppController::imported);
        app().importFiles({QUrl::fromLocalFile(dir.filePath("in/corner.mp4")), QUrl::fromLocalFile(dir.filePath("in/bframes.mp4"))}, true);
        QVERIFY(done.wait(10000));
        QTRY_COMPARE(main().clips.size(), 2);
        QTest::qWait(300);
    }

private slots:
    void initTestCase()
    {
        s_previous = qInstallMessageHandler(collect);
        QDir(AppDriver::home("project")).removeRecursively();
        QDir(dir.path()).mkdir("in");
        for (const char *f : {"corner.mp4", "bframes.mp4"})
            QVERIFY(QFile::copy(fixture(f), dir.filePath(QStringLiteral("in/") + f)));
        QVERIFY(d.start());
        connect(&app(), &AppController::toast, this, [](const QString &t) { s_toasts.append(t); });
    }
    void subtitleFiles()
    {
        // Windows line ends, a byte order mark, tags, two lines, a missing number, WebVTT's dot
        const QByteArray srt = "\xEF\xBB\xBF" "1\r\n00:00:00,500 --> 00:00:01,250\r\n<i>Hello</i> there\r\n\r\n"
                               "2\r\n00:00:01,500 --> 00:00:02,000\r\nTwo\r\nlines \xC3\xA9\r\n\r\n"
                               "00:00:02.500 --> 00:00:03.000 align:start\r\nLast";
        begin("Subtitles");
        QFile f(dir.filePath("a.srt"));
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(srt) == srt.size());
        f.close();
        app().importSubtitles(QUrl::fromLocalFile(f.fileName()));
        const QList<Cue> cues = collectCues(st().project());
        QCOMPARE(cues.size(), 3);
        QCOMPARE(cues[0].text, QString("Hello there"));
        QCOMPARE(cues[1].text, QString::fromUtf8("Two\nlines é"));
        QCOMPARE(cues[2].text, QString("Last"));
        QVERIFY(std::abs(toSeconds(cues[0].start) - .5) < .02 && std::abs(toSeconds(cues[0].end) - 1.25) < .02);
        QVERIFY(std::abs(toSeconds(cues[2].start) - 2.5) < .02);
        app().exportSubtitles(QUrl::fromLocalFile(dir.filePath("b.srt")));
        QFile g(dir.filePath("b.srt"));
        QVERIFY(g.open(QIODevice::ReadOnly));
        const QList<Cue> back = parseSubtitles(QString::fromUtf8(g.readAll()));
        QCOMPARE(back.size(), 3);
        QCOMPARE(back[1].text, cues[1].text);
        QVERIFY(std::abs(back[1].start - cues[1].start) < kSecond / 500);
        QCOMPARE(st().project().tracks.size(), 2); // all on one track
        st().undo();
        QCOMPARE(collectCues(st().project()).size(), 0);
        QVERIFY(parseSubtitles("no subtitles in here").isEmpty());
    }
    void colourTable()
    {
        begin("Table");
        const QImage before = picture(0.5);
        QFile f(dir.filePath("swap.cube")); // exchanges red and blue
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("TITLE \"swap\"\nLUT_3D_SIZE 2\n");
        for (int b = 0; b < 2; ++b)
            for (int g = 0; g < 2; ++g)
                for (int r = 0; r < 2; ++r)
                    f.write(QStringLiteral("%1 %2 %3\n").arg(b).arg(g).arg(r).toUtf8());
        f.close();
        st().select(first());
        app().loadLut(QUrl::fromLocalFile(f.fileName()));
        QCOMPARE(main().clips[0].lut, QDir::cleanPath(f.fileName()));
        const QColor a = before.pixelColor(240, 140), b = picture(0.5).pixelColor(240, 140);
        QVERIFY2(std::abs(a.red() - b.blue()) < 8 && std::abs(a.blue() - b.red()) < 8 && std::abs(a.green() - b.green()) < 8, qPrintable(a.name() + b.name()));
        s_toasts.clear();
        app().loadLut(QUrl::fromLocalFile(fixture("broken.mp4")));
        QCOMPARE(s_toasts.size(), 1);
        QVERIFY(!main().clips[0].lut.isEmpty());
    }
    // A collected project works after moving to another place without the originals.
    void packageMovesElsewhere()
    {
        begin("Collected");
        st().select(first());
        app().loadLut(QUrl::fromLocalFile(dir.filePath("swap.cube")));
        const Project kept = st().project();
        QDir(dir.path()).mkdir("out");
        s_toasts.clear();
        app().exportPackage(QUrl::fromLocalFile(dir.filePath("out")));
        QTRY_VERIFY(!s_toasts.isEmpty() && s_toasts.last().contains("Package saved"));
        app().closeProject();
        QVERIFY(QDir(dir.path()).rename("out", "moved"));
        QTRY_COMPARE(openFiles(dir.path()), QStringList()); // so that they can be moved
        QVERIFY(QDir(dir.path()).rename("in", "gone"));
        const QString package = dir.filePath("moved/Collected package");
        const QStringList files = QDir(package).entryList({"*.cutora"});
        QCOMPARE(files.size(), 1);
        QVERIFY(app().openProject(package + '/' + files[0]));
        QCOMPARE(app().missingCount(), 0);
        for (const Media &m : st().project().media)
            QVERIFY2(m.path.startsWith(package), qPrintable(m.path));
        QVERIFY(main().clips[0].lut.startsWith(package));
        QCOMPARE(main().clips.size(), kept.tracks[kept.mainTrack()].clips.size());
        QVERIFY(!picture(0.5).isNull());
        app().closeProject();
        QVERIFY(QDir(dir.path()).rename("gone", "in"));
    }
    void missingFilesAreFound()
    {
        begin("Lost");
        const QString path = app().projectPath();
        app().closeProject();
        QTRY_COMPARE(openFiles(dir.path()), QStringList());
        QVERIFY(QDir(dir.path()).rename("in", "elsewhere"));
        QVERIFY(app().openProject(path));
        QCOMPARE(app().missingCount(), 2);
        d.shot("30-missing");
        s_toasts.clear();
        app().relink(st().project().media[0].id, QUrl::fromLocalFile(dir.filePath("elsewhere/") + st().project().media[0].name)); // brings the other one along
        QCOMPARE(app().missingCount(), 0);
        QVERIFY(st().project().media[1].path.contains("elsewhere"));
        QVERIFY(app().save());
        app().closeProject();
        QVERIFY(app().openProject(path));
        QCOMPARE(app().missingCount(), 0);
        app().closeProject();
        QTRY_COMPARE(openFiles(dir.path()), QStringList());
        QVERIFY(QDir(dir.path()).rename("elsewhere", "in"));
    }
    void shortcutsCanBeChanged()
    {
        begin("Keys");
        app().setShortcut("split", "Ctrl+Shift+Y");
        st().seek(1);
        d.key(Qt::Key_Y, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(main().clips.size(), 3);
        app().setShortcut("duplicate", "Ctrl+Shift+Y"); // taken from "split"
        QCOMPARE(app().shortcutFor("split"), QString());
        // By hand in the settings
        d.key(Qt::Key_F1);
        d.shot("31-shortcuts");
        d.key(Qt::Key_Escape);
        QTest::qWait(250);
        app().resetShortcuts();
        QVERIFY(!app().shortcutFor("split").isEmpty());
        st().undo();
        QCOMPARE(main().clips.size(), 2);
    }
    void menus()
    {
        begin("Menus");
        st().select(first()); // importing selected both
        d.rightClick(d.at(d.item("clip:" + first())));
        d.shot("32-clip-menu");
        QVERIFY(d.click("item:Duplicate"));
        QCOMPARE(main().clips.size(), 3);
        QTest::qWait(250);
        d.rightClick(d.at(d.item("clip:" + first())));
        QVERIFY(d.click("item:Delete"));
        QCOMPARE(main().clips.size(), 2);
        QTest::qWait(250);
        d.click("media:corner.mp4", {}, .3, .3); // both are still selected from importing
        d.rightClick(d.at(d.item("media:corner.mp4"), .3, .3));
        d.shot("36-media-menu");
        QVERIFY(d.click("item:Add to timeline"));
        d.shot("37-added");
        QCOMPARE(main().clips.size(), 3);
    }
    void dropEffectAndTransition()
    {
        begin("Drops");
        QVERIFY(d.click("tab:effects"));
        QTest::qWait(500);
        const QVariantMap effect = st().effectCatalog(false).value(0).toMap(), change = st().effectCatalog(true).value(0).toMap();
        QQuickItem *tile = d.item("tile:" + effect["label"].toString()), *clip = d.item("clip:" + first());
        QVERIFY(tile && clip);
        d.drag(d.at(tile, .3, .3), d.at(clip));
        QTRY_COMPARE(main().clips[0].effects.size(), 1);
        QCOMPARE(main().clips[0].effects[0].type, effect["id"].toString());
        // On an empty part of the timeline it becomes a clip of its own.
        QVERIFY(d.click("tab:transitions"));
        QTest::qWait(500);
        tile = d.item("tile:" + change["label"].toString());
        clip = d.item("clip:" + main().clips[1].id);
        QVERIFY(tile && clip);
        d.drag(d.at(tile, .3, .3), d.at(clip, 0, .5) + QPoint(4, 0));
        QTRY_COMPARE(main().clips[1].transition.type, change["id"].toString());
        d.shot("33-dropped");
    }
    void colourAndSpeedEditors()
    {
        begin("Editors");
        st().select(first());
        QQuickItem *ins = d.item("inspector");
        ins->setProperty("wanted", "colour");
        QTest::qWait(300);
        QQuickItem *wheel = d.item("wheel:gain", 1000);
        if (!wheel) { // the section may be folded
            d.reveal(d.item("section:Colour wheels"));
            QVERIFY(d.click("section:Colour wheels", {}, .4));
            wheel = d.item("wheel:gain");
        }
        QVERIFY(wheel);
        d.reveal(wheel);
        d.drag(d.at(wheel), d.at(wheel, .85, .5));
        QVERIFY2(st().param("gainR") > .1 && st().param("gainB") < 0, qPrintable(QString::number(st().param("gainR"))));
        st().undo(); // one drag, one step
        QCOMPARE(st().param("gainR"), 0.);
        QQuickItem *curve = d.item("colourCurve", 1000);
        if (!curve) {
            d.reveal(d.item("section:Curves"));
            QVERIFY(d.click("section:Curves", {}, .4));
            curve = d.item("colourCurve");
        }
        QVERIFY(curve);
        d.reveal(curve);
        const int bright = qGray(picture(.5).pixel(240, 140));
        d.drag(d.at(curve, .5, .5), d.at(curve, .5, .2));
        d.shot("34-curve");
        QVERIFY2(qGray(picture(.5).pixel(240, 140)) > bright + 10, qPrintable(main().clips[0].curves.value("rgb") + QString::number(bright)));
        st().undo();
        QCOMPARE(qGray(picture(.5).pixel(240, 140)), bright);

        ins->setProperty("wanted", "speed");
        st().setSpeedCurve({QPointF(0, 1), QPointF(1, 1)});
        const Ticks length = main().clips[0].duration;
        QTest::qWait(300);
        curve = d.item("speedCurve");
        QVERIFY(curve);
        d.drag(d.at(curve, .5, .5), d.at(curve, .5, .1)); // faster in the middle
        QCOMPARE(main().clips[0].speedCurve.size(), 3);
        QVERIFY(main().clips[0].duration < length);
        d.shot("35-speed");
    }
    void smartSplitAndUndo()
    {
        beginWith("Cuts", "cuts.mp4");
        d.rightClick(d.at(d.item("clip:" + first())));
        QTest::mouseMove(d.win, d.at(d.item("item:Smart tools")));
        QVERIFY(d.click("item:Smart tools"));
        QTest::qWait(300);
        d.shot("40-smart-menu");
        QVERIFY(d.click("item:Split at scene changes"));
        QTRY_COMPARE_WITH_TIMEOUT(main().clips.size(), 4, 30000);
        QVERIFY(s_toasts.last().contains("Scene changes found: 3"));
        st().undo(); // one step
        QCOMPARE(main().clips.size(), 1);
    }
    void smartSound()
    {
        beginWith("Beat", "beat128.wav");
        d.item("inspector")->setProperty("wanted", "audio");
        QTest::qWait(300);
        openSection("Beat and pauses");
        QQuickItem *b = d.item("beats");
        QVERIFY(b);
        d.reveal(b);
        QVERIFY(d.click("beats"));
        QTRY_VERIFY_WITH_TIMEOUT(st().project().markers.size() > 30, 30000);
        d.shot("41-beats");
        beginWith("Pauses", "gaps.wav");
        d.item("inspector")->setProperty("wanted", "audio");
        QTest::qWait(300);
        const double before = st().duration();
        if (!d.item("pauses", 500))
            openSection("Beat and pauses");
        d.reveal(d.item("pauses"));
        QVERIFY(d.click("pauses"));
        QTRY_VERIFY_WITH_TIMEOUT(st().duration() < before - 3, 30000);
    }
    void smartStabilise()
    {
        cache::clear("motion");
        beginWith("Shaky", "shaky.mp4");
        st().seek(1);
        d.item("inspector")->setProperty("wanted", "picture");
        st().setParam("stabilise", 0.5);
        QTRY_VERIFY(app().smart()->busy());
        QVERIFY(d.item("smartBusy"));
        d.shot("42-measuring");
        QTRY_VERIFY_WITH_TIMEOUT(!app().smart()->busy(), 60000);
        // The preview now shows the corrected picture without any further step.
        const auto fixed = [&] { const ScenePtr s = st().player()->sceneFor(); return s && !s->unsteady && s->items.size() && s->items[0].a.steady.a < 0.999; };
        QTRY_VERIFY(fixed());
        d.shot("43-steady");
    }
    void smartFollow()
    {
        beginWith("Follow", "object.mp4");
        st().seek(1);
        const QString title = st().addText({}, 0);
        QVERIFY(!title.isEmpty());
        st().editor().edit("longer", [&](Project &p) { p.clip(title)->duration = 5 * kSecond; });
        st().setParam("y", -.3);
        d.item("inspector")->setProperty("wantedText", "picture");
        QTest::qWait(300);
        if (!d.item("aim", 500))
            openSection("Follow an object");
        d.reveal(d.item("aim"));
        QVERIFY(d.click("aim"));
        QQuickItem *box = d.item("aimBox"), *stage = d.item("stage");
        QVERIFY(box && stage);
        // The object's centre after one second, on the preview
        const double cw = std::min(stage->width(), stage->height() * 16 / 9), ch = cw * 9 / 16;
        const QPoint target = stage->mapToScene(QPointF((stage->width() - cw) / 2 + cw * 200 / 640, (stage->height() - ch) / 2 + ch * (180 + 60 * std::sin(1.5)) / 360)).toPoint();
        d.drag(d.at(box), target);
        d.shot("44-aim");
        QVERIFY(d.click("follow"));
        QTRY_VERIFY_WITH_TIMEOUT(!app().smart()->busy() && st().project().clip(title)->params["x"].animated(), 60000);
        const Clip *c = st().project().clip(title);
        const double moved = c->value("x", 4 * kSecond) - c->value("x", kSecond);
        QVERIFY2(std::abs(moved - 80. * 3 / 640) < 0.02, qPrintable(QString::number(moved)));
        st().seek(4);
        d.shot("45-followed");
        st().undo();
        QVERIFY(!st().project().clip(title)->params["x"].animated());
    }
    void updateNotice()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const QUrl feed(QStringLiteral("http://127.0.0.1:%1/latest.json").arg(server.serverPort()));
        connect(&server, &QTcpServer::newConnection, this, [&] {
            QTcpSocket *s = server.nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, s, [s, feed] {
                const QByteArray body = "{\"version\":\"9.1.0\",\"notes\":[\"Captions in more languages\",\"<b>Not</b> markup\",\"Faster export\"],\"page\":\"" + feed.toEncoded() + "\"}";
                s->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                s->disconnectFromHost();
            });
        });
        Updates *u = app().updates();
        u->setFeed(feed);
        disconnect(u, &Updates::pageWanted, nullptr, nullptr); // no browser during tests
        QSignalSpy page(u, &Updates::pageWanted);
        u->checkIfDue();
        QVERIFY(d.item("updateNotice"));
        QTest::qWait(300);
        QVERIFY(d.click("updateNotes"));
        d.shot("38-update");
        QVERIFY(d.click("updateGet"));
        QCOMPARE(page.size(), 1);
        QVERIFY(d.click("updateSkip"));
        QCOMPARE(u->version(), QString());
        QVERIFY(!AppDriver::find(d.win->contentItem(), "updateNotice"));
        u->setFeed({});
    }
    void noInterfaceErrors()
    {
        s_warnings.removeDuplicates();
        QVERIFY2(s_warnings.isEmpty(), qPrintable("\n" + s_warnings.join('\n')));
    }
    void cleanupTestCase() { d.stop(); }
};
QTEST_MAIN(TestProject)
#include "tst_project.moc"
