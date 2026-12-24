// cutora-cli: uses the engine without a window. Handy for scripts and for measuring.
#include "export/exporter.h"
#include "media/probe.h"
#include "render/compositor.h"
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <cstdio>
using namespace cutora;

static int fail(const QString &m)
{
    std::fprintf(stderr, "%s\n", qPrintable(m));
    return 1;
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", qgetenv("QT_QPA_PLATFORM").isEmpty() ? "minimal" : qgetenv("QT_QPA_PLATFORM"));
    QGuiApplication app(argc, argv);
    registerFonts();
    QCommandLineParser p;
    p.setApplicationDescription("Cutora command line\n\n  probe FILE                 show what a media file contains\n  render PROJECT OUTPUT      export a project\n  still PROJECT OUTPUT.png   save one frame");
    p.addHelpOption();
    p.addOption({"height", "Picture height.", "pixels"});
    p.addOption({"fps", "Frames per second.", "n"});
    p.addOption({"codec", "h264, hevc, vp9, av1 or prores.", "name"});
    p.addOption({"software", "Do not use hardware encoders."});
    p.addOption({"transparent", "Keep transparency (prores, vp9)."});
    p.addOption({"at", "Time of the frame to save.", "seconds", "0"});
    p.addPositionalArgument("command", "probe, render or still");
    p.process(app);
    const QStringList a = p.positionalArguments();

    if (a.value(0) == "probe" && a.size() == 2) {
        QString err;
        const auto m = probeMedia(a[1], &err);
        if (!m)
            return fail(err);
        std::printf("%s  %dx%d  %.3f fps  %.3f s  codec %s  audio %s  alpha %s\n", qPrintable(m->name), m->width, m->height, m->fps, toSeconds(m->duration),
                    qPrintable(m->codec), m->hasAudio ? "yes" : "no", m->hasAlpha ? "yes" : "no");
        return 0;
    }
    if ((a.value(0) != "render" && a.value(0) != "still") || a.size() != 3)
        p.showHelp(1);

    QFile f(a[1]);
    if (!f.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("%1 cannot be opened.").arg(a[1]));
    Project project;
    QString err;
    if (!Project::fromJson(QJsonDocument::fromJson(f.readAll()).object(), &project, &err, QFileInfo(a[1]).absolutePath()))
        return fail(err);
    const int h = p.isSet("height") ? p.value("height").toInt() : project.height;
    const QSize size(int(std::lround(double(project.width) * h / project.height)), h);

    if (a[0] == "still") {
        auto gpu = OffscreenRenderer::create(&err);
        if (!gpu)
            return fail(err);
        SceneBuilder b;
        SceneBuilder::Options o;
        o.measure = true;
        o.textScale = double(h) / project.height;
        return gpu->renderImage(*b.build(project, fromSeconds(p.value("at").toDouble()), o), size, p.isSet("transparent")).save(a[2]) ? 0 : fail("The picture could not be saved.");
    }
    ExportSettings s;
    s.path = QFileInfo(a[2]).absoluteFilePath();
    s.size = size;
    s.fps = p.isSet("fps") ? FrameRate{p.value("fps").toInt(), 1} : project.fps;
    s.hardware = !p.isSet("software");
    s.transparent = p.isSet("transparent");
    for (const ExportFormat &e : exportFormats())
        if (e.extension == QFileInfo(s.path).suffix().toLower()) {
            s.video = p.isSet("codec") ? p.value("codec") : e.video.first();
            s.audio = e.audio.first();
        }
    const ExportResult r = exportProject(project, s, [](double v) { std::fprintf(stderr, "\r%3d%%", int(v * 100)); });
    std::fprintf(stderr, "\r");
    if (!r.ok)
        return fail(r.error);
    std::printf("%s  %.1f MB  %.2f s  (%.2fx real time, %s)\n", qPrintable(s.path), double(r.bytes) / 1e6, r.seconds, toSeconds(project.duration()) / r.seconds, qPrintable(r.encoder));
    return 0;
}
