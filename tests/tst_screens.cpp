#include "appdriver.h"
#include "media/probe.h"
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

// The interface on phone and tablet screens, in touch mode: everything that matters can be seen and
// reached, and dialogs fit. Sizes are Android's density-independent pixels, as Qt uses them there.
class TestScreens : public QObject {
    Q_OBJECT
    AppDriver d;

    // `i` lies inside the window, so it is not cut off.
    void inside(QQuickItem *i, const char *what)
    {
        QVERIFY2(i, what);
        const QRectF r = i->mapRectToScene(QRectF(0, 0, i->width(), i->height()));
        const QRectF w(0, 0, d.win->width(), d.win->height());
        QVERIFY2(w.adjusted(-0.5, -0.5, 0.5, 0.5).contains(r),
                 qPrintable(QStringLiteral("%1 at %2,%3 %4x%5 is outside the %6x%7 window").arg(what).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()).arg(w.width()).arg(w.height())));
    }
    // Every open dialog fits in the window.
    void dialogsFit()
    {
        for (QObject *o : d.win->findChildren<QObject *>()) {
            auto *popup = o->inherits("QQuickPopup") ? o : nullptr;
            if (!popup || !popup->property("visible").toBool())
                continue;
            if (auto *item = qvariant_cast<QQuickItem *>(popup->property("popupItem")))
                inside(item, "a dialog");
            else if (auto *bg = qvariant_cast<QQuickItem *>(popup->property("background")))
                inside(bg, "a dialog");
        }
    }
    void resize(int w, int h)
    {
        d.win->setGeometry(-3000, 100, w, h);
        QTRY_COMPARE(d.win->width(), w);
        QTRY_COMPARE(d.win->height(), h);
        QTest::qWait(150);
    }

public:
    // Drawn at half size, so that phones and tablets taller than this computer's screen fit on it.
    static void initMain() { qputenv("QT_SCALE_FACTOR", "0.5"); }

private slots:
    void initTestCase()
    {
        s_previous = qInstallMessageHandler(collect);
        qputenv("CUTORA_TOUCH", "1");
        QDir(AppDriver::home("screens")).removeRecursively();
        QVERIFY(d.start());
        QVERIFY(d.app->app.newProject("Screens", 1920, 1080, 30, 1, false));
        QSignalSpy done(&d.app->app, &AppController::imported);
        d.app->app.importFiles({QUrl::fromLocalFile(fixture("h264_2997.mp4")), QUrl::fromLocalFile(fixture("tone.wav")), QUrl::fromLocalFile(fixture("scene_a.png"))});
        QVERIFY(done.wait(10000));
        for (const Media &m : d.studio().project().media)
            d.studio().addMedia(m.id);
        QTRY_VERIFY(d.studio().duration() > 1);
    }

    void editor_data()
    {
        QTest::addColumn<int>("w");
        QTest::addColumn<int>("h");
        QTest::addColumn<bool>("phoneLayout");
        QTest::newRow("small-phone") << 360 << 640 << true;
        QTest::newRow("phone") << 412 << 892 << true;
        QTest::newRow("phone-sideways") << 892 << 412 << true;
        QTest::newRow("small-phone-sideways") << 640 << 360 << true;
        QTest::newRow("tablet-upright") << 800 << 1100 << true;
        QTest::newRow("tablet-sideways") << 1280 << 800 << false;
    }
    void editor()
    {
        QFETCH(int, w);
        QFETCH(int, h);
        QFETCH(bool, phoneLayout);
        const QByteArray tag = QTest::currentDataTag();
        resize(w, h);
        d.studio().clearSelection();
        QTest::qWait(100);
        QCOMPARE(d.find(d.win->contentItem(), "phone") != nullptr, phoneLayout);
        for (const char *name : {"home", "undo", "export", "playButton", "tracks", "split"})
            inside(d.item(name), name);
        d.shot(tag + "-1-editor");
        if (!phoneLayout)
            return;
        inside(d.item("toolbar"), "toolbar");

        // Media slides up; its tiles can be reached.
        QVERIFY(d.click("tool:Media"));
        QTest::qWait(300);
        inside(d.item("tray"), "tray");
        inside(d.item("closeTray"), "close button");
        QQuickItem *tile = d.item("media:h264_2997.mp4");
        QVERIFY(tile);
        QVERIFY(tile->mapRectToScene(QRectF(0, 0, tile->width(), tile->height())).intersects(QRectF(0, 0, w, h)));
        d.shot(tag + "-2-media");
        QVERIFY(d.click("closeTray"));
        QTest::qWait(300);

        // A selected clip offers its tools; Edit opens the inspector.
        const Project &p = d.studio().project();
        d.studio().select(p.tracks[p.mainTrack()].clips[0].id);
        QVERIFY(d.click("tool:Edit"));
        QTest::qWait(300);
        inside(d.item("inspector"), "inspector");
        d.shot(tag + "-3-edit");
        QVERIFY(d.click("tool:Done"));
        QTest::qWait(300);
        QVERIFY(d.studio().selection().isEmpty());

        // Dialogs fit.
        QVERIFY(d.click("export"));
        QTest::qWait(300);
        QQuickItem *start = d.item("startExport");
        d.reveal(start); // scrolled to, as a finger would
        inside(start, "export button in the export dialog");
        dialogsFit();
        d.shot(tag + "-4-export");
        d.key(Qt::Key_Escape);
        QTest::qWait(250);
    }

    void dashboard()
    {
        d.app->app.closeProject();
        for (auto [w, h] : {std::pair{360, 640}, std::pair{892, 412}}) {
            resize(w, h);
            inside(d.item("newProject"), "new project button");
            d.shot(QByteArray("dashboard-") + QByteArray::number(w) + "x" + QByteArray::number(h));
            QVERIFY(d.click("newProject"));
            QTest::qWait(300);
            QQuickItem *create = d.item("createProject");
            d.reveal(create);
            inside(create, "create button");
            dialogsFit();
            d.shot(QByteArray("new-project-") + QByteArray::number(w) + "x" + QByteArray::number(h));
            d.key(Qt::Key_Escape);
            QTest::qWait(250);
        }
    }

    void noInterfaceErrors()
    {
        s_warnings.removeDuplicates();
        QVERIFY2(s_warnings.isEmpty(), qPrintable("\n" + s_warnings.join('\n')));
    }
    void cleanupTestCase() { d.stop(); }
};
QTEST_MAIN(TestScreens)
#include "tst_screens.moc"
