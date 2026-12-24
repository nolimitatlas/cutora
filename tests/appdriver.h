#pragma once
#include "fixtures.h"
#include "startup.h"
#include <QDir>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>
#include <qpa/qwindowsysteminterface.h>

// Drives the real application with mouse and keyboard, in a window placed
// outside the visible desktop.
struct AppDriver {
    std::unique_ptr<cutora::Application> app;
    QQuickWindow *win = nullptr;

    static QString home(const char *name)
    {
        const QString h = QStringLiteral(CUTORA_OUT "/home-") + name;
        qputenv("CUTORA_HOME", h.toUtf8());
        return h;
    }
    bool start()
    {
        app = std::make_unique<cutora::Application>();
        // Never takes the keyboard away from whoever is using the computer.
        if (!app->show({{"flags", int(Qt::Window | Qt::WindowDoesNotAcceptFocus)}, {"x", -1340}, {"y", 100}, {"width", 1360}, {"height", 768}}))
            return false;
        win = qobject_cast<QQuickWindow *>(app->engine().rootObjects().value(0));
        if (!win)
            return false;
        // Windows only starts drawing a window of which something can be seen, so a
        // narrow strip shows for a moment.
        const bool shown = QTest::qWaitForWindowExposed(win);
        win->setGeometry(-3000, 100, 1360, 768);
        return shown;
    }
    void stop()
    {
        win->close();
        app.reset();
    }
    cutora::Studio &studio() { return app->studio; }

    static QQuickItem *find(QQuickItem *from, const QString &name)
    {
        if (!from || !from->isVisible())
            return nullptr;
        if (from->objectName() == name)
            return from;
        for (QQuickItem *c : from->childItems())
            if (QQuickItem *f = find(c, name))
                return f;
        return nullptr;
    }
    QQuickItem *item(const QString &name, int timeout = 5000)
    {
        QQuickItem *f = nullptr;
        (void)QTest::qWaitFor([&] { return (f = find(win->contentItem(), name)) != nullptr && f->width() > 0; }, timeout);
        if (!f)
            qWarning("no item called %s", qPrintable(name));
        return f;
    }
    QPoint at(QQuickItem *i, double fx = .5, double fy = .5) { return i->mapToScene(QPointF(i->width() * fx, i->height() * fy)).toPoint(); }
    bool click(const QString &name, Qt::KeyboardModifiers m = {}, double fx = .5, double fy = .5)
    {
        QQuickItem *i = item(name);
        if (!i)
            return false;
        QTest::qWait(30); // let animations and layouts settle
        QTest::mouseMove(win, at(i, fx, fy));
        QTest::mouseClick(win, Qt::LeftButton, m, at(i, fx, fy));
        QTest::qWait(30);
        return true;
    }
    // Scrolls the panel around an item until the item can be seen.
    void reveal(QQuickItem *i)
    {
        for (QQuickItem *p = i->parentItem(); p; p = p->parentItem())
            if (p->inherits("QQuickFlickable")) {
                const double y = i->mapToItem(p, QPointF(0, 0)).y() + p->property("contentY").toDouble();
                const double most = std::max(0., p->property("contentHeight").toDouble() - p->height());
                p->setProperty("contentY", std::clamp(y - 30, 0., most));
                QTest::qWait(60);
                return;
            }
    }
    void rightClick(const QPoint &p)
    {
        QTest::mouseMove(win, p);
        QTest::mouseClick(win, Qt::RightButton, {}, p);
        QTest::qWait(250);
    }
    void doubleClick(const QPoint &p)
    {
        QTest::mouseMove(win, p);
        QTest::mouseClick(win, Qt::LeftButton, {}, p);
        QTest::mouseDClick(win, Qt::LeftButton, {}, p);
        QTest::qWait(30);
    }
    void drag(QPoint a, QPoint b, int steps = 12, bool drop = true)
    {
        QTest::mouseMove(win, a);
        QTest::mousePress(win, Qt::LeftButton, {}, a);
        for (int i = 1; i <= steps; ++i) {
            QTest::mouseMove(win, a + (b - a) * i / steps);
            QTest::qWait(8);
        }
        if (drop) {
            QTest::mouseRelease(win, Qt::LeftButton, {}, b);
            QTest::qWait(30);
        }
    }
    void key(Qt::Key k, Qt::KeyboardModifiers m = {})
    {
        if (QGuiApplication::focusWindow() != win)
            QWindowSystemInterface::handleFocusWindowChanged<QWindowSystemInterface::SynchronousDelivery>(win);
        QTest::keyClick(win, k, m);
        QTest::qWait(20);
    }
    QImage shot(const char *name)
    {
        QTest::qWait(350);
        const QImage i = win->grabWindow();
        QDir().mkpath(CUTORA_OUT "/shots");
        i.save(QStringLiteral(CUTORA_OUT "/shots/%1.png").arg(QLatin1String(name)));
        return i;
    }
};
