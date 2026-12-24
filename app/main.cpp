#include "startup.h"
#include <QCommandLineParser>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QtQml/qqmlextensionplugin.h>
Q_IMPORT_QML_PLUGIN(CutoraPlugin)

int main(int argc, char **argv)
{
    QGuiApplication::setApplicationName("Cutora");
    QGuiApplication::setApplicationVersion(CUTORA_VERSION);
    QGuiApplication q(argc, argv);
    QCommandLineParser p;
    p.addHelpOption();
    p.addVersionOption();
    p.addPositionalArgument("files", "A project to open, or media files to start a new one with.");
    p.process(q);

    cutora::Application app;
    if (!app.show())
        return 1;
    QList<QUrl> media;
    for (const QString &f : p.positionalArguments()) {
        const QString path = QFileInfo(f).absoluteFilePath();
        if (path.endsWith(".cutora", Qt::CaseInsensitive)) {
            app.app.openProject(path);
            return q.exec();
        }
        media.append(QUrl::fromLocalFile(path));
    }
    if (!media.isEmpty() && app.app.newProject("Untitled", 1920, 1080, 30, 1, true))
        app.app.importFiles(media, true, 0);
    return q.exec();
}
