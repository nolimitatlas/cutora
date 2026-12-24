#include "edit/operations.h"
#include "fixtures.h"
#include "media/probe.h"
#include "render/animation.h"
#include "render/compositor.h"
#include <QPainter>
#include <QtTest>
using namespace cutora;

class TestRender : public QObject {
    Q_OBJECT
    std::unique_ptr<OffscreenRenderer> gpu;
    ops::Options on;

    struct Setup {
        Project p;
        SceneBuilder b;
        explicit Setup(int w = 640, int h = 360) : p(Project::create("t", w, h, {30, 1})) {}
        QString add(const char *file, double dur = 2, int track = -2)
        {
            auto m = probeMedia(fixture(file));
            if (!m)
                qFatal("missing fixture %s", file);
            p.media.append(*m);
            return ops::addClip(p, ops::clipFromMedia(p, *m, fromSeconds(dur)), track == -2 ? p.mainTrack() : track, p.duration(), {});
        }
        Clip &c(const QString &id) { return *p.clip(id); }
        void set(const QString &id, const char *k, double v) { c(id).params[k] = Param{v, {}}; }
    };
    QImage shot(Setup &s, double t, bool alpha = false, QSize out = {})
    {
        SceneBuilder::Options o;
        const QSize size = out.isEmpty() ? QSize(s.p.width, s.p.height) : out;
        o.textScale = double(size.height()) / s.p.height;
        return gpu->renderImage(*s.b.build(s.p, fromSeconds(t), o), size, alpha);
    }
    static bool close(QColor a, QColor b, int tol = 6)
    {
        const bool ok = std::abs(a.red() - b.red()) <= tol && std::abs(a.green() - b.green()) <= tol && std::abs(a.blue() - b.blue()) <= tol && std::abs(a.alpha() - b.alpha()) <= tol;
        if (!ok)
            qWarning() << "got" << a.name(QColor::HexArgb) << "wanted" << b.name(QColor::HexArgb);
        return ok;
    }
    static double difference(const QImage &a, const QImage &b)
    {
        double sum = 0;
        for (int y = 0; y < a.height(); y += 2) {
            const uchar *p = a.constScanLine(y), *q = b.constScanLine(y);
            for (int x = 0; x < a.width() * 4; x += 4)
                for (int k = 0; k < 3; ++k)
                    sum += std::abs(p[x + k] - q[x + k]);
        }
        return sum / (a.width() * (a.height() / 2) * 3);
    }
    const QColor yellow{0xE0, 0xC0, 0x20}, blue{0x20, 0x40, 0x80}, black{0, 0, 0};

private slots:
    void initTestCase()
    {
        QString err;
        gpu = OffscreenRenderer::create(&err);
        QVERIFY2(gpu, qPrintable(err));
        qInfo() << "rendering on" << gpu->deviceName();
    }
    void colourAndOrientation()
    {
        Setup s;
        const QString id = s.add("corner.mp4");
        QImage i = shot(s, 0.5);
        QVERIFY(close(i.pixelColor(50, 50), yellow));
        QVERIFY(close(i.pixelColor(600, 50), blue));
        QVERIFY(close(i.pixelColor(50, 340), blue));
        s.c(id).flipH = true;
        QVERIFY(close(shot(s, 0.5).pixelColor(600, 50), yellow));
        s.c(id).flipH = false;
        s.c(id).flipV = true;
        QVERIFY(close(shot(s, 0.5).pixelColor(50, 340), yellow));
    }
    void rotatedVideoMatchesReference()
    {
        Setup s(360, 640);
        s.add("rotated.mp4");
        const QImage ref = QImage(fixture("rotated_ref.png")).convertToFormat(QImage::Format_RGBA8888);
        QCOMPARE(ref.size(), QSize(360, 640));
        QVERIFY(difference(shot(s, 0), ref) < 2.5);
    }
    void framesMatchTheirNumber()
    {
        Setup s(320, 180);
        s.add("bframes.mp4", 10);
        for (int f : {0, 1, 49, 50, 151, 299}) {
            const QImage i = shot(s, f / 30.0);
            QCOMPARE(readBars([&](double x) { return i.pixelColor(int(x * 320), 90).redF(); }), f);
        }
    }
    void placement()
    {
        Setup s;
        const QString id = s.add("corner.mp4");
        s.set(id, "scale", 0.5);
        s.set(id, "x", 0.25);
        s.set(id, "y", 0.25);
        QImage i = shot(s, 0); // now covers 320..640, 180..360
        QVERIFY(close(i.pixelColor(300, 200), black));
        QVERIFY(close(i.pixelColor(340, 200), yellow));
        QVERIFY(close(i.pixelColor(620, 340), blue));
        QVERIFY(close(i.pixelColor(400, 160), black));
        s.set(id, "rotation", 180);
        i = shot(s, 0);
        QVERIFY(close(i.pixelColor(620, 340), yellow));
        QVERIFY(close(i.pixelColor(340, 200), blue));
        s.set(id, "opacity", 0.5);
        QVERIFY(close(shot(s, 0).pixelColor(620, 340), QColor(0x70, 0x60, 0x10)));
    }
    void sameAtEveryResolution()
    {
        Setup s;
        const QString id = s.add("scene_a.png");
        s.set(id, "scale", 0.8);
        s.set(id, "rotation", 20);
        s.c(id).effects = {makeEffect(*effectSpec("blur")), makeEffect(*effectSpec("rgb_split"))};
        const QImage big = shot(s, 0, false, {1280, 720}).scaled(640, 360, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGBA8888);
        const double d = difference(big, shot(s, 0));
        QVERIFY2(d < 1.5, qPrintable(QString::number(d)));
    }
    void cropMaskAndBlend()
    {
        Setup s;
        const QString id = s.add("corner.mp4");
        s.set(id, "cropR", 0.5);
        QImage i = shot(s, 0); // left half remains, centred
        QVERIFY(close(i.pixelColor(100, 50), black));
        QVERIFY(close(i.pixelColor(320, 50), yellow));
        QVERIFY(close(i.pixelColor(320, 340), blue));
        s.set(id, "cropR", 0);
        s.c(id).mask.type = "rect";
        s.set(id, "maskW", 0.5);
        s.set(id, "maskH", 0.5);
        s.set(id, "maskFeather", 0);
        i = shot(s, 0);
        QVERIFY(close(i.pixelColor(150, 100), black));
        QVERIFY(close(i.pixelColor(170, 100), yellow));
        QVERIFY(close(i.pixelColor(470, 260), blue));
        s.c(id).mask.invert = true;
        QVERIFY(close(shot(s, 0).pixelColor(150, 100), yellow));
        for (const char *m : {"ellipse", "linear", "mirror", "heart", "star"}) {
            s.c(id).mask = {m, false};
            const QImage a = shot(s, 0);
            s.c(id).mask.invert = true;
            const QImage b = shot(s, 0);
            QVERIFY2(difference(a, b) > 20, m);
            // A mask and its inverse add up to the whole picture.
            QVERIFY2(std::abs(a.pixelColor(100, 100).red() + b.pixelColor(100, 100).red() - 0xE0) < 8, m);
        }
        s.c(id).mask = {};
        const QString top = s.add("corner.mp4", 2, -1);
        s.c(top).start = 0;
        s.c(top).blend = "multiply";
        QVERIFY(close(shot(s, 0).pixelColor(50, 50), QColor(0xE0 * 0xE0 / 255, 0xC0 * 0xC0 / 255, 0x20 * 0x20 / 255)));
        s.c(top).blend = "difference";
        QVERIFY(close(shot(s, 0).pixelColor(50, 50), black));
    }
    void transparency()
    {
        Setup s;
        s.add("alpha.mov", 1);
        const QImage i = shot(s, 0.2, true);
        QCOMPARE(i.pixelColor(600, 100).alpha(), 0);
        QVERIFY(close(i.pixelColor(100, 100), QColor(255, 0, 0), 12));
        Setup g;
        const QString id = g.add("green.mkv", 1);
        g.c(id).chromaKey = true;
        const QImage k = shot(g, 0.2, true);
        QCOMPARE(k.pixelColor(20, 20).alpha(), 0);
        QCOMPARE(k.pixelColor(320, 180).alpha(), 255);
        QVERIFY(k.pixelColor(320, 180).red() > 180);
    }
    void colourControls()
    {
        Setup s;
        const QString id = s.add("scene_a.png");
        const QImage plain = shot(s, 0);
        const auto grey = [](QColor c) { return std::max({c.red(), c.green(), c.blue()}) - std::min({c.red(), c.green(), c.blue()}); };
        s.set(id, "saturation", -1);
        QVERIFY(grey(shot(s, 0).pixelColor(350, 120)) < 4);
        for (const ParamSpec &p : clipParamSpecs()) {
            if (p.group != "color" && p.group != "lift" && p.group != "gamma" && p.group != "gain")
                continue;
            s.c(id).params.clear();
            s.set(id, qPrintable(p.id), p.max * 0.6);
            QVERIFY2(difference(shot(s, 0), plain) > 0.4, qPrintable(p.id));
        }
        s.c(id).params.clear();
        s.c(id).curves["rgb"] = "0,1;1,0";
        const QColor a = plain.pixelColor(100, 200), b = shot(s, 0).pixelColor(100, 200);
        QVERIFY(close(b, QColor(255 - a.red(), 255 - a.green(), 255 - a.blue())));
        s.c(id).curves.clear();
        QFile f(CUTORA_OUT "/swap.cube"); // swaps red and blue
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("TITLE \"swap\"\nLUT_3D_SIZE 9\n");
        for (int z = 0; z < 9; ++z)
            for (int y = 0; y < 9; ++y)
                for (int x = 0; x < 9; ++x)
                    f.write(QByteArray::number(z / 8.) + ' ' + QByteArray::number(y / 8.) + ' ' + QByteArray::number(x / 8.) + '\n');
        f.close();
        s.c(id).lut = f.fileName();
        QVERIFY(close(shot(s, 0).pixelColor(100, 200), QColor(a.blue(), a.green(), a.red())));
    }
    void everyEffect()
    {
        Setup s(480, 270);
        const QString id = s.add("scene_a.png");
        const QImage plain = shot(s, 1);
        QStringList bad;
        QList<std::pair<QString, QImage>> sheet;
        for (const EffectSpec &spec : effectSpecs()) {
            if (spec.transition)
                continue;
            s.c(id).effects = {makeEffect(spec)};
            s.c(id).effects[0].uid = spec.id; // the same random pattern every run
            double most = 0, least = 1e9;
            QImage best = plain;
            for (double t : {0.02, 0.1, 0.35, 0.52, 1.03}) { // some only act now and then
                const QImage i = shot(s, t);
                QCOMPARE(i.pixelColor(10, 10).alpha(), 255);
                const double d = difference(i, plain);
                least = std::min(least, d);
                if (d > most) {
                    most = d;
                    best = i;
                }
            }
            if (most <= 0.5 || least >= 200)
                bad << QString("%1: %2").arg(spec.id).arg(most);
            sheet.append({spec.label, best});
        }
        save(sheet, "effects");
        QVERIFY2(bad.isEmpty(), qPrintable(bad.join(", ")));
    }
    void everyTransition()
    {
        Setup s(480, 270);
        s.add("scene_a.png", 2);
        const QString b = s.add("scene_b.png", 2);
        const QImage from = shot(s, 0.5), to = shot(s, 3.5);
        QStringList bad;
        QList<std::pair<QString, QImage>> sheet;
        for (const EffectSpec &spec : effectSpecs()) {
            if (!spec.transition)
                continue;
            s.c(b).transition = makeTransition(spec, kSecond);
            const double first = difference(shot(s, 1.5001), from), last = difference(shot(s, 2.4995), to);
            const QImage mid = shot(s, 1.93);
            if (first >= 3 || last >= 3 || (difference(mid, from) < 3 && difference(mid, to) < 3))
                bad << QString("%1: start %2, end %3").arg(spec.id).arg(first).arg(last);
            sheet.append({spec.label, mid});
        }
        save(sheet, "transitions");
        QVERIFY2(bad.isEmpty(), qPrintable(bad.join(", ")));
    }
    void text()
    {
        Setup s(960, 540);
        s.add("scene_a.png");
        const QImage plain = shot(s, 0.5);
        Clip t;
        t.id = "txt";
        t.type = ClipType::Text;
        t.duration = 2 * kSecond;
        t.text.text = "Make it free";
        t.text.font = "Arial";
        t.text.size = 0.16;
        t.text.strokeWidth = 0.06;
        for (int i = 0; i < 3; ++i)
            t.text.words.append({t.text.text.split(' ')[i], kSecond * i / 2, kSecond * (i + 1) / 2});
        QString id = ops::addClip(s.p, t, -1, 0, {});
        QList<std::pair<QString, QImage>> sheet;
        const auto try1 = [&](const QString &name, double at, const std::function<void(Clip &)> &f) {
            const Clip keep = s.c(id);
            f(s.c(id));
            const QImage i = shot(s, at);
            QVERIFY2(difference(i, plain) > 0.3, qPrintable(name));
            sheet.append({name, i});
            s.c(id) = keep;
        };
        try1("outline", 0.7, [](Clip &) {});
        for (const char *m : {"highlight", "karaoke", "box", "reveal"})
            try1(m, 0.72, [&](Clip &c) { c.text.wordMode = m; });
        try1("shadow", 0.7, [](Clip &c) { c.text.shadowOpacity = 0.8; });
        try1("glow", 0.7, [](Clip &c) { c.text.glow = 0.7; c.text.glowColor = "#ffff2bd6"; });
        try1("background", 0.7, [](Clip &c) { c.text.bgOpacity = 0.8; });
        try1("gradient", 0.7, [](Clip &c) { c.text.color2 = "#ffff7a18"; });
        try1("wrapped, rotated", 0.7, [](Clip &c) { c.text.text = "A longer line that has to wrap"; c.params["rotation"].v = -8; });
        for (const AnimationSpec &a : animationSpecs())
            try1(a.label, a.slots_ & AnimationSpec::Loop ? 0.15 : 0.22, [&](Clip &c) { (a.slots_ & AnimationSpec::Loop ? c.animLoop : c.animIn) = {a.id, kSecond / 2}; });
        // Enlarged text must be drawn larger, not blown up.
        s.set(id, "scale", 2);
        QVERIFY(difference(shot(s, 0.7), plain) > 1);
        save(sheet, "text");
    }
private:
    static void save(const QList<std::pair<QString, QImage>> &sheet, const char *name)
    {
        const int cols = 7, w = 270, h = 170;
        QImage out(cols * w, int((sheet.size() + cols - 1) / cols) * h, QImage::Format_RGB32);
        out.fill(QColor(24, 24, 26));
        QPainter p(&out);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setPen(Qt::white);
        for (int i = 0; i < sheet.size(); ++i) {
            const QRect r(i % cols * w + 4, i / cols * h, w - 8, h);
            p.drawText(r.adjusted(0, 2, 0, 0), sheet[i].first);
            p.drawImage(QRect(r.x(), r.y() + 20, w - 8, (w - 8) * 9 / 16), sheet[i].second.scaled(2 * (w - 8), 2 * (w - 8) * 9 / 16, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        }
        p.end();
        QVERIFY(out.save(QStringLiteral(CUTORA_OUT "/sheet_") + name + ".png"));
    }
};
QTEST_MAIN(TestRender)
#include "tst_render.moc"
