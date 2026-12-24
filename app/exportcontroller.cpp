#include "exportcontroller.h"
#include "studio.h"
#include <QDir>
#include <QStandardPaths>
#ifdef Q_OS_ANDROID
#include <QFileInfo>
#include <QJniObject>
#include <QtCore/qnativeinterface.h>
#include <QCoreApplication>
#endif

namespace cutora {

#ifdef Q_OS_ANDROID
// Hands a finished export to the phone's media store (android/src/org/cutora/Gallery.java), where the
// gallery finds it; the app's own Movies folder is private. Returns the new content:// address or "".
static QString publish(const QString &path)
{
    static const QHash<QString, QString> mime{{"mp4", "video/mp4"}, {"mov", "video/quicktime"}, {"webm", "video/webm"},
                                              {"mp3", "audio/mpeg"}, {"m4a", "audio/mp4"}, {"wav", "audio/wav"}, {"flac", "audio/flac"}};
    const QString type = mime.value(QFileInfo(path).suffix().toLower());
    if (type.isEmpty())
        return {};
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    return QJniObject::callStaticMethod<jstring>("org/cutora/Gallery", "publish", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
                                                 context.object(), QJniObject::fromString(path).object<jstring>(), QJniObject::fromString(type).object<jstring>()).toString();
}
#endif

ExportController *ExportController::instance()
{
    static ExportController c(nullptr);
    return &c;
}
ExportController *ExportController::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership);
    return instance();
}
ExportController::~ExportController() { shutdown(); }
void ExportController::shutdown()
{
    m_cancel = true;
    m_thread.join();
}

QVariantList ExportController::formats() const
{
    QVariantList out;
    for (const ExportFormat &f : exportFormats())
        out.append(QVariantMap{{"id", f.id}, {"label", f.label}, {"extension", f.extension}, {"video", f.video}, {"audio", f.audio}, {"transparent", f.transparent}});
    return out;
}

ExportSettings ExportController::parse(const QVariantMap &m)
{
    ExportSettings s;
    s.path = m["path"].toString();
    s.size = {m["width"].toInt() / 2 * 2, m["height"].toInt() / 2 * 2};
    s.fps = {m["fpsNum"].toInt(), std::max(1, m["fpsDen"].toInt())};
    if (s.fps.num <= 0)
        s.fps = Studio::instance()->project().fps;
    s.video = m["video"].toString();
    s.audio = m["audio"].toString();
    s.videoBitrate = qint64(m["videoMbit"].toDouble() * 1e6);
    s.audioBitrate = m.value("audioKbit", 192).toInt() * 1000;
    s.hardware = m.value("hardware", true).toBool();
    s.transparent = m["transparent"].toBool();
    s.from = fromSeconds(m["from"].toDouble());
    s.to = fromSeconds(m["to"].toDouble());
    return s;
}

double ExportController::estimate(const QVariantMap &m) const
{
    const ExportSettings s = parse(m);
    const Ticks d = Studio::instance()->project().duration();
    return double(estimateBytes(s, (s.to > 0 ? s.to : d) - s.from));
}

void ExportController::start(const QVariantMap &m)
{
    if (m_running)
        return;
    m_thread.join();
    Studio::instance()->pause();
    m_running = true;
    m_cancel = false;
    m_progress = 0;
    m_left = -1;
    m_result.clear();
    m_timer.start();
    emit changed();
    emit progressed();
    m_thread = Worker("export", [this, s = parse(m), p = Studio::instance()->project()] {
        qint64 last = 0;
        const ExportResult r = exportProject(p, s, [&](double done) {
            const qint64 now = m_timer.elapsed();
            if (now - last < 100 && done < 1)
                return;
            last = now;
            QMetaObject::invokeMethod(this, [this, done, now] {
                m_progress = done;
                if (now > 1500 && done > 0.005) {
                    const double left = double(now) / 1000 * (1 - done) / done;
                    m_left = m_left < 0 ? left : m_left * 0.8 + left * 0.2;
                }
                emit progressed();
            }, Qt::QueuedConnection);
        }, &m_cancel);
        QString path = s.path, open = s.path;
#ifdef Q_OS_ANDROID
        if (r.ok)
            if (const QString uri = publish(path); !uri.isEmpty()) {
                open = uri;
                path = (QFileInfo(path).suffix() == "mp4" || QFileInfo(path).suffix() == "mov" || QFileInfo(path).suffix() == "webm" ? QStringLiteral("Movies/Cutora/") : QStringLiteral("Music/Cutora/")) + QFileInfo(path).fileName();
            }
#endif
#ifdef Q_OS_IOS // the app's Documents folder, as the Files app shows it
        const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        if (path.startsWith(docs))
            path = QStringLiteral("Files › On My iPhone › Cutora") + path.mid(docs.size()).replace('/', QStringLiteral(" › "));
#endif
        QMetaObject::invokeMethod(this, [this, r, path, open] {
            m_running = false;
            m_progress = r.ok ? 1 : m_progress;
            m_result = {{"ok", r.ok}, {"cancelled", r.cancelled}, {"error", r.error}, {"encoder", r.encoder}, {"bytes", double(r.bytes)}, {"seconds", r.seconds}, {"path", path}, {"open", open}};
            emit progressed();
            emit changed();
            emit finished(r.ok);
        }, Qt::QueuedConnection);
    });
}

void ExportController::reset()
{
    if (m_running)
        return;
    m_result.clear();
    m_progress = 0;
    emit changed();
    emit progressed();
}

QString ExportController::freeName(const QString &folder, const QString &name, const QString &ext) const
{
    QString p = QStringLiteral("%1/%2.%3").arg(folder, name, ext);
    for (int i = 2; QFile::exists(p); ++i)
        p = QStringLiteral("%1/%2 %3.%4").arg(folder, name).arg(i).arg(ext);
    return p;
}

QString ExportController::defaultFolder() const
{
    const QString home = qEnvironmentVariable("CUTORA_HOME");
    const QString d = (home.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) : home) + "/Cutora exports";
    QDir().mkpath(d);
    return d;
}

} // namespace cutora
