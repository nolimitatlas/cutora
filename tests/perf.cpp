// Measures playback in the real window: perf [scenario]. Not part of the test run.
#include "appdriver.h"
#include "edit/operations.h"
#include "media/probe.h"
#include "media/proxy.h"
#include "render/effects.h"
#include <QtQml/qqmlextensionplugin.h>
#include <windows.h>
#include <psapi.h>
Q_IMPORT_QML_PLUGIN(CutoraPlugin)
using namespace cutora;

static double cpuSeconds()
{
    FILETIME a, b, k, u;
    GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u);
    const auto s = [](FILETIME f) { return double((quint64(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 1e7; };
    return s(k) + s(u);
}

int main(int argc, char **argv)
{
    QGuiApplication q(argc, argv);
    QDir(AppDriver::home("perf")).removeRecursively();
    AppDriver d;
    if (!d.start())
        return 1;
    const QString only = q.arguments().value(1);
    const QString dir = QStringLiteral(CUTORA_OUT "/perf/");
    const auto run = [&](const QString &name, const QString &file, int w, int h, const std::function<void(Project &, QString)> &more) {
        if (!only.isEmpty() && !name.startsWith(only))
            return;
        d.app->app.newProject("perf", w, h, 30, 1, false);
        d.studio().editor().edit("x", [&](Project &p) {
            Media m = *probeMedia(dir + file);
            m.id = "m";
            p.media.append(m);
            const QString id = ops::addClip(p, ops::clipFromMedia(p, m), p.mainTrack(), 0, {});
            more(p, id);
        });
        QTest::qWait(700);
        d.studio().play(1);
        QTest::qWait(1200);
        const int n0 = d.studio().player()->shownTotal();
        const double c0 = cpuSeconds(), p0 = d.studio().position();
        QElapsedTimer t;
        t.start();
        QTest::qWait(4000);
        const double s = t.elapsed() / 1000., c = cpuSeconds() - c0;
        const double clock = (d.studio().position() - p0) / s;
        const int n = d.studio().player()->shownTotal() - n0;
        d.studio().pause();
        PROCESS_MEMORY_COUNTERS_EX mem{};
        mem.cb = sizeof mem;
        GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&mem), sizeof mem);
        std::fprintf(stderr, "%-26s %5.1f fps of 30   clock %.2f   cpu %3.0f %% of 8 threads   memory %4d MB\n", qPrintable(name), n / s, clock, c / s / 8 * 100, int(mem.PrivateUsage >> 20));
    };
    const auto decorate = [](Project &p, QString id) {
        Clip *c = p.clip(id);
        c->params["saturation"].v = .2;
        c->params["contrast"].v = .1;
        c->effects.append(makeEffect(*effectSpec("glow")));
        Clip pip = *c;
        pip.id = newId();
        pip.effects.clear();
        pip.srcIn = 2 * kSecond;
        pip.duration -= 2 * kSecond;
        pip.params["scale"].v = .35;
        pip.params["x"].v = .25;
        ops::addClip(p, pip, -1, 0, {});
        Clip t;
        t.type = ClipType::Text;
        t.duration = 7 * kSecond;
        t.text.text = "Moving title";
        t.animLoop.type = "letters_wave";
        ops::addClip(p, t, -1, 0, {});
    };
    // First as it is right after importing, then with the preview copies made.
    d.app->app.setSetting("proxies", false);
    run("hd", "hd.mp4", 1920, 1080, [](Project &, QString) {});
    run("hd-layers", "hd.mp4", 1920, 1080, decorate);
    run("uhd", "uhd.mp4", 3840, 2160, [](Project &, QString) {});
    run("uhd-layers", "uhd.mp4", 3840, 2160, decorate);
    d.app->app.setSetting("proxies", true);
    if (only.isEmpty() || only == "copies") {
        QFile::remove(proxyPath(dir + "uhd.mp4"));
        QElapsedTimer t;
        t.start();
        const auto ready = [&] { return QFile::exists(proxyPath(dir + "uhd.mp4")); };
        (void)QTest::qWaitFor(ready, 60000);
        std::fprintf(stderr, "copy of 8 s of 4K made in %.1f s\n", t.elapsed() / 1000.);
    }
    run("copies uhd", "uhd.mp4", 3840, 2160, [](Project &, QString) {});
    run("copies uhd-layers", "uhd.mp4", 3840, 2160, decorate);
    d.stop();
    return 0;
}
