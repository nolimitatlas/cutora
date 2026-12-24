#include "startup.h"
#include <QCommandLineParser>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QtQml/qqmlextensionplugin.h>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
extern "C" {
#include <libavcodec/jni.h>
}
#endif
Q_IMPORT_QML_PLUGIN(CutoraPlugin)

#ifdef Q_OS_WIN
// Started from inside the zip, Windows copies only the program and not the folders
// it needs. Qt's own message about a "platform plugin" would mean nothing to most people.
static bool complete()
{
    wchar_t self[MAX_PATH * 2];
    const DWORD n = GetModuleFileNameW(nullptr, self, MAX_PATH * 2);
    std::wstring dir(self, n);
    dir.resize(dir.find_last_of(L"\\/") + 1);
    if (GetFileAttributesW((dir + L"platforms\\qwindows.dll").c_str()) != INVALID_FILE_ATTRIBUTES || GetFileAttributesW((dir + L"Qt6Core.dll").c_str()) == INVALID_FILE_ATTRIBUTES)
        return true; // complete, or a development build that finds Qt elsewhere
    MessageBoxW(nullptr, L"Cutora cannot start from inside the zip file.\n\nRight-click the zip, choose \"Extract All...\", then open the extracted folder and start cutora.exe from there.",
                L"Cutora", MB_ICONINFORMATION | MB_OK);
    return false;
}
#endif

int main(int argc, char **argv)
{
#ifdef Q_OS_WIN
    if (!complete())
        return 1;
#endif
    QGuiApplication::setApplicationName("Cutora");
    QGuiApplication::setApplicationVersion(CUTORA_VERSION);
    QGuiApplication q(argc, argv);
#ifdef Q_OS_ANDROID
    // FFmpeg reaches the phone's video encoder and decoder (MediaCodec) through Java.
    av_jni_set_java_vm(QJniEnvironment::javaVM(), nullptr);
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    av_jni_set_android_app_ctx(context.object(), nullptr);
#endif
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
