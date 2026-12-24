#include "appcontroller.h"
#include "edit/subtitles.h"
#include "exportcontroller.h"
#include "media/cache.h"
#include "media/probe.h"
#include "render/compositor.h"
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QKeySequence>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QStorageInfo>
#include <algorithm>

namespace cutora {

static AppController *s_app = nullptr;
AppController *AppController::instance() { return s_app; }
AppController *AppController::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(s_app, QJSEngine::CppOwnership);
    return s_app;
}

QString AppController::dataDir(const QString &kind)
{
    const QString home = qEnvironmentVariable("CUTORA_HOME"); // keeps tests away from real projects
    const QString d = (home.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) : home + "/data") + '/' + kind;
    QDir().mkpath(d);
    return d;
}

QString AppController::projectsDir() const
{
    const QString home = qEnvironmentVariable("CUTORA_HOME");
    const QString d = home.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/Cutora" : home + "/projects";
    QDir().mkpath(d);
    return d;
}

AppController::AppController(Studio *studio, QObject *parent) : QObject(parent), m_studio(studio)
{
    s_app = this;
    m_settings = std::make_unique<QSettings>(dataDir("settings") + "/cutora.ini", QSettings::IniFormat);
    m_pool.setMaxThreadCount(2);
    m_autosave.setSingleShot(true);
    m_autosave.setInterval(1500);
    connect(&m_autosave, &QTimer::timeout, this, &AppController::save);
    m_coverTimer.setInterval(30000);
    connect(&m_coverTimer, &QTimer::timeout, this, [this] {
        if (m_coverStale && !m_studio->playing())
            makeCover();
    });
    connect(&m_studio->editor(), &Editor::changed, this, [this] {
        if (m_path.isEmpty() || !m_studio->editor().dirty())
            return;
        m_coverStale = true;
        setSaveState("changed");
        // Restarting on each change would never save during a long drag.
        if (!m_autosave.isActive())
            m_autosave.start();
    });
    // A project that is still marked as open was not closed properly.
    if (const QString left = m_settings->value("session/open").toString(); !left.isEmpty() && QFile::exists(left))
        m_recovery = {{"path", left}, {"name", QFileInfo(left).completeBaseName()}, {"when", ago(QFileInfo(left).lastModified())}};
    m_settings->remove("session/open");
    const QVariantMap keep = m_settings->value("options").toMap();
    m_studio->setMagnet(keep.value("magnet", true).toBool());
    m_studio->setLinkage(keep.value("linkage", true).toBool());
    m_studio->setSnapping(keep.value("snapping", true).toBool());
    connect(m_studio, &Studio::optionsChanged, this, [this] {
        m_settings->setValue("options", QVariantMap{{"magnet", m_studio->magnet()}, {"linkage", m_studio->linkage()}, {"snapping", m_studio->snapping()}});
    });
    m_proxies = new ProxyKeeper(m_studio, this);
    connect(ExportController::instance(), &ExportController::changed, this, [this] { m_proxies->setExporting(ExportController::instance()->running()); });
    const auto options = [this] {
        m_studio->player()->setOptions({.useProxies = true, .hardwareDecoding = setting("hardwareDecoding", true).toBool()});
        m_proxies->setLimits(setting("proxies", true).toBool(), qint64(setting("cacheLimit", 2.0).toDouble() * (1 << 30)));
    };
    options();
    connect(this, &AppController::settingsChanged, this, options);
    m_smart = new Smart(m_studio, this);
    connect(m_smart, &Smart::message, this, &AppController::toast);
    m_updates = new Updates(m_settings.get(), version(), QUrl(QStringLiteral(CUTORA_UPDATE_URL)), this);
    connect(m_updates, &Updates::message, this, &AppController::toast);
    connect(m_updates, &Updates::pageWanted, this, [](const QUrl &page) { QDesktopServices::openUrl(page); });
    QTimer::singleShot(4000, m_updates, &Updates::checkIfDue); // starting up comes first
    refreshProjects();
    m_pool.start([limit = qint64(setting("cacheLimit", 2.0).toDouble() * (1 << 30))] { cache::trim(limit); });
}

AppController::~AppController()
{
    closeProject();
    m_pool.clear();
    m_pool.waitForDone();
    s_app = nullptr;
}

QString AppController::version() const { return QStringLiteral(CUTORA_VERSION); }

// --- Project library ----------------------------------------------------------

static QString hashed(const QString &path) { return QString::fromLatin1(QCryptographicHash::hash(QFileInfo(path).absoluteFilePath().toLower().toUtf8(), QCryptographicHash::Sha1).toHex().left(20)); }
QString AppController::coverPath(const QString &path) { return dataDir("covers") + '/' + hashed(path) + ".jpg"; }
QString AppController::backupDir(const QString &path) { return dataDir("backups") + '/' + hashed(path); }

bool AppController::read(const QString &path, Project *out, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = tr("%1 cannot be opened: %2").arg(QDir::toNativeSeparators(path), f.errorString());
        return false;
    }
    QJsonParseError parse;
    const QJsonDocument d = QJsonDocument::fromJson(f.readAll(), &parse);
    if (!d.isObject()) {
        *error = tr("%1 is damaged (%2).").arg(QFileInfo(path).fileName(), parse.errorString());
        return false;
    }
    return Project::fromJson(d.object(), out, error, QFileInfo(path).absolutePath());
}

void AppController::refreshProjects()
{
    QStringList paths;
    for (const QFileInfo &f : QDir(projectsDir()).entryInfoList({"*.cutora"}, QDir::Files))
        paths.append(f.absoluteFilePath());
    for (const QString &p : m_settings->value("recent").toStringList()) // projects kept elsewhere
        if (!paths.contains(p) && QFile::exists(p))
            paths.append(p);
    QVariantList list;
    for (const QString &path : std::as_const(paths)) {
        const QFileInfo f(path);
        Project p;
        QString error;
        const bool ok = read(path, &p, &error);
        const QString cover = coverPath(path);
        list.append(QVariantMap{{"path", path}, {"name", f.completeBaseName()}, {"modified", f.lastModified()}, {"when", ago(f.lastModified())},
                                {"duration", toSeconds(p.duration())}, {"size", QStringLiteral("%1 × %2").arg(p.width).arg(p.height)}, {"damaged", !ok}, {"aspect", double(p.width) / p.height},
                                {"cover", QFile::exists(cover) ? QUrl::fromLocalFile(cover).toString() + "?" + QString::number(QFileInfo(cover).lastModified().toMSecsSinceEpoch()) : QString()}});
    }
    std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) { return a.toMap()["modified"].toDateTime() > b.toMap()["modified"].toDateTime(); });
    m_projects = list;
    emit projectsChanged();
}

static QString cleanName(QString name)
{
    static const QRegularExpression bad(QStringLiteral("[\\\\/:*?\"<>|\\x00-\\x1f]"));
    name = name.replace(bad, " ").simplified().left(100);
    while (name.endsWith('.'))
        name.chop(1);
    return name.isEmpty() ? QStringLiteral("Untitled") : name;
}

QString AppController::freePath(const QString &name) const
{
    const QString base = projectsDir() + '/' + cleanName(name);
    QString p = base + ".cutora";
    for (int i = 2; QFile::exists(p); ++i)
        p = QStringLiteral("%1 %2.cutora").arg(base).arg(i);
    return p;
}

bool AppController::newProject(const QString &name, int w, int h, int num, int den, bool matchFirstClip)
{
    closeProject();
    const QString path = freePath(name);
    Project p = Project::create(QFileInfo(path).completeBaseName(), w, h, {num, den});
    m_studio->editor().reset(p);
    QString error;
    if (!write(path, &error)) {
        emit toast(error, true);
        return false;
    }
    opened(p, path, matchFirstClip);
    return true;
}

void AppController::opened(const Project &p, const QString &path, bool matchFirstClip)
{
    m_path = path;
    m_proxies->reopened();
    m_studio->load(p, matchFirstClip);
    m_settings->setValue("session/open", path);
    m_settings->sync();
    remember(path);
    m_recovery.clear();
    m_coverStale = !QFile::exists(coverPath(path));
    m_coverTimer.start();
    setSaveState("saved");
    checkMissing();
    emit recoveryChanged();
    emit projectChanged();
}

bool AppController::openProject(const QString &pathOrUrl)
{
    const QString path = QFileInfo(pathOrUrl.startsWith("file:") ? QUrl(pathOrUrl).toLocalFile() : pathOrUrl).absoluteFilePath();
    Project p;
    QString error;
    if (!read(path, &p, &error)) {
        // The newest backup that can still be read takes its place.
        const QFileInfoList saved = QDir(backupDir(path)).entryInfoList({"*.cutora"}, QDir::Files, QDir::Name | QDir::Reversed);
        bool found = false;
        for (const QFileInfo &b : saved)
            if (QString e; !found && read(b.filePath(), &p, &e)) {
                found = true;
                QFile::copy(path, path + ".damaged");
                emit toast(tr("%1 was damaged. A backup from %2 was opened instead.").arg(QFileInfo(path).fileName(), ago(b.lastModified())), true);
            }
        if (!found) {
            emit toast(error, true);
            return false;
        }
    }
    closeProject();
    p.name = QFileInfo(path).completeBaseName();
    opened(p, path, false);
    return true;
}

void AppController::closeProject()
{
    if (m_path.isEmpty())
        return;
    m_studio->pause();
    m_smart->cancel();
    m_autosave.stop();
    if (m_studio->editor().dirty())
        save();
    if (m_coverStale)
        makeCover();
    m_coverTimer.stop();
    m_path.clear();
    m_settings->remove("session/open");
    m_studio->load(Project::create(QStringLiteral("Untitled"), 1920, 1080, {30, 1}));
    emit projectChanged();
    refreshProjects();
}

void AppController::remember(const QString &path, bool forget)
{
    QStringList r = m_settings->value("recent").toStringList();
    r.removeAll(path);
    if (!forget)
        r.prepend(path);
    m_settings->setValue("recent", r.mid(0, 50));
}

// --- Saving -------------------------------------------------------------------

void AppController::setSaveState(const QString &s)
{
    if (s == m_saveState)
        return;
    m_saveState = s;
    emit saveStateChanged();
}

void AppController::backup(const QString &path)
{
    if (!QFile::exists(path))
        return;
    const QDir dir(backupDir(path));
    dir.mkpath(".");
    const QStringList have = dir.entryList({"*.cutora"}, QDir::Files, QDir::Name);
    const QDateTime now = QDateTime::currentDateTime();
    if (!have.isEmpty() && QDateTime::fromString(have.last().left(15), "yyyyMMdd-HHmmss").secsTo(now) < 180)
        return;
    QFile::copy(path, dir.filePath(now.toString("yyyyMMdd-HHmmss") + ".cutora"));
    for (int i = 0; i + 20 < have.size(); ++i)
        QFile::remove(dir.filePath(have[i]));
}

bool AppController::write(const QString &path, QString *error)
{
    backup(path);
    QSaveFile f(path); // replaces the old file only when everything is written
    const QByteArray json = QJsonDocument(m_studio->project().toJson(QFileInfo(path).absolutePath())).toJson(QJsonDocument::Compact);
    if (!f.open(QIODevice::WriteOnly) || f.write(json) != json.size() || !f.commit()) {
        *error = tr("The project cannot be saved: %1").arg(f.errorString());
        return false;
    }
    return true;
}

bool AppController::save()
{
    if (m_path.isEmpty())
        return false;
    QString error;
    if (!write(m_path, &error)) {
        if (m_saveState != "error")
            emit toast(error, true);
        setSaveState("error");
        QTimer::singleShot(10000, this, [this] { // the disk may come back
            if (m_saveState == "error")
                save();
        });
        return false;
    }
    m_studio->editor().markSaved();
    setSaveState("saved");
    return true;
}

bool AppController::saveAs(const QUrl &url)
{
    QString path = url.toLocalFile();
    if (path.isEmpty())
        return false;
    if (!path.endsWith(".cutora", Qt::CaseInsensitive))
        path += ".cutora";
    QString error;
    if (!write(path, &error)) {
        emit toast(error, true);
        return false;
    }
    Project p = m_studio->project();
    p.name = QFileInfo(path).completeBaseName();
    save();
    opened(p, path, false);
    return true;
}

bool AppController::renameProject(const QString &path, const QString &name)
{
    const QString clean = cleanName(name);
    const QFileInfo f(path);
    if (clean == f.completeBaseName())
        return true;
    const QString to = f.absolutePath() + '/' + clean + ".cutora";
    if (QFile::exists(to) && to.compare(path, Qt::CaseInsensitive) != 0) {
        emit toast(tr("There is already a project called %1.").arg(clean), true);
        return false;
    }
    if (path == m_path)
        save();
    if (!QFile::rename(path, to)) {
        emit toast(tr("The project cannot be renamed."), true);
        return false;
    }
    QFile::rename(coverPath(path), coverPath(to));
    QDir().rename(backupDir(path), backupDir(to));
    remember(path, true);
    remember(to);
    if (path == m_path) {
        m_path = to;
        m_settings->setValue("session/open", to);
        m_studio->editor().amend([&](Project &p) { p.name = clean; });
        emit projectChanged();
    }
    refreshProjects();
    return true;
}

bool AppController::duplicateProject(const QString &path)
{
    Project p;
    QString error;
    const QString to = freePath(tr("%1 copy").arg(QFileInfo(path).completeBaseName()));
    QSaveFile f(to);
    if (!read(path, &p, &error) || !f.open(QIODevice::WriteOnly)) {
        emit toast(error.isEmpty() ? f.errorString() : error, true);
        return false;
    }
    p.id = newId();
    f.write(QJsonDocument(p.toJson(QFileInfo(to).absolutePath())).toJson(QJsonDocument::Compact)); // media paths fit the new place
    f.commit();
    QFile::copy(coverPath(path), coverPath(to));
    refreshProjects();
    return true;
}

bool AppController::deleteProject(const QString &path)
{
    if (path == m_path || !QFile::moveToTrash(path)) {
        emit toast(tr("The project cannot be deleted."), true);
        return false;
    }
    QFile::remove(coverPath(path));
    remember(path, true);
    refreshProjects();
    emit toast(tr("Project moved to the recycle bin. Your media files were not touched."));
    return true;
}

void AppController::exportPackage(const QUrl &folder)
{
    save();
    Project p = m_studio->project();
    QString base = folder.toLocalFile() + '/' + cleanName(p.name) + " package", dir = base;
    for (int i = 2; QFile::exists(dir); ++i)
        dir = QStringLiteral("%1 %2").arg(base).arg(i);
    qint64 need = 0;
    for (const Media &m : std::as_const(p.media))
        need += QFileInfo(m.path).size();
    if (QStorageInfo(folder.toLocalFile()).bytesAvailable() < need + (10 << 20)) {
        emit toast(tr("There is not enough free space: %1 are needed.").arg(fileSize(double(need))), true);
        return;
    }
    emit toast(tr("Collecting files…"));
    m_pool.start([this, p, dir]() mutable {
        QString error;
        QDir().mkpath(dir + "/media");
        QHash<QString, QString> copied;
        const auto take = [&](QString &path) {
            if (path.isEmpty() || !QFile::exists(path))
                return;
            if (!copied.contains(path)) {
                const QFileInfo f(path);
                QString to = dir + "/media/" + f.fileName();
                for (int i = 2; QFile::exists(to); ++i)
                    to = QStringLiteral("%1/media/%2 %3.%4").arg(dir, f.completeBaseName()).arg(i).arg(f.suffix());
                if (!QFile::copy(path, to)) {
                    error = tr("%1 cannot be copied.").arg(f.fileName());
                    return;
                }
                copied.insert(path, to);
            }
            path = copied.value(path);
        };
        for (Media &m : p.media) {
            take(m.path);
            m.proxy.clear();
        }
        for (Track &t : p.tracks)
            for (Clip &c : t.clips)
                take(c.lut);
        QSaveFile f(dir + '/' + cleanName(p.name) + ".cutora");
        if (error.isEmpty() && (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(p.toJson(dir)).toJson()) < 0 || !f.commit()))
            error = f.errorString();
        QMetaObject::invokeMethod(this, [this, error, dir] {
            emit toast(error.isEmpty() ? tr("Package saved in %1").arg(QDir::toNativeSeparators(dir)) : error, !error.isEmpty());
        }, Qt::QueuedConnection);
    });
}

QVariantList AppController::backups() const
{
    QVariantList out;
    for (const QFileInfo &f : QDir(backupDir(m_path)).entryInfoList({"*.cutora"}, QDir::Files, QDir::Name | QDir::Reversed)) {
        const QDateTime t = QDateTime::fromString(f.fileName().left(15), "yyyyMMdd-HHmmss");
        out.append(QVariantMap{{"file", f.absoluteFilePath()}, {"when", QLocale().toString(t, QLocale::ShortFormat)}, {"ago", ago(t)}});
    }
    return out;
}

bool AppController::restoreBackup(const QString &file)
{
    Project p;
    QString error;
    if (!read(file, &p, &error)) {
        emit toast(error, true);
        return false;
    }
    p.name = m_studio->project().name;
    // Restoring is an ordinary change, so it can be undone.
    m_studio->editor().edit(tr("Restore backup"), [&](Project &now) { now = p; });
    checkMissing();
    return true;
}

void AppController::dismissRecovery()
{
    m_recovery.clear();
    emit recoveryChanged();
}

void AppController::showInFolder(const QString &path) const
{
#ifdef Q_OS_WIN
    QProcess::startDetached("explorer.exe", {"/select,", QDir::toNativeSeparators(path)});
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}

void AppController::makeCover()
{
    m_coverStale = false;
    const Project p = m_studio->project();
    const QString file = coverPath(m_path);
    if (p.duration() <= 0) {
        QFile::remove(file);
        return;
    }
    m_pool.start([this, p, file] {
        const auto gpu = OffscreenRenderer::create();
        if (!gpu)
            return;
        SceneBuilder b;
        const Ticks t = p.fps.snap(std::min(p.duration() / 4, 3 * kSecond));
        const QSize size = QSize(p.width, p.height).scaled(480, 480, Qt::KeepAspectRatio);
        const QImage img = gpu->renderImage(*b.build(p, t, {true, double(size.height()) / p.height, false}), size);
        if (!img.isNull())
            img.convertToFormat(QImage::Format_RGB888).save(file, "jpg", 85);
        QMetaObject::invokeMethod(this, [this] {
            if (m_path.isEmpty())
                refreshProjects();
        }, Qt::QueuedConnection);
    });
}

// --- Media --------------------------------------------------------------------

QStringList AppController::mediaFilters() const
{
    QStringList e;
    for (const QString &x : mediaExtensions())
        e.append("*." + x);
    return {tr("Media files (%1)").arg(e.join(' ')), tr("All files (*)")};
}

void AppController::importFiles(const QList<QUrl> &urls, bool addToTimeline, double at)
{
    QStringList files;
    for (const QUrl &u : urls) {
        if (u.scheme() == QLatin1String("content")) { // what Android's file picker gives
            files.append(u.toString());
            continue;
        }
        const QString path = u.toLocalFile();
        if (QFileInfo(path).isDir()) {
            for (QDirIterator it(path, QDir::Files, QDirIterator::Subdirectories); it.hasNext();)
                if (const QString f = it.next(); looksLikeMedia(f))
                    files.append(QDir::cleanPath(f));
        } else if (!path.isEmpty()) {
            files.append(QDir::cleanPath(path));
        }
    }
    files.removeDuplicates();
    if (files.isEmpty())
        return;
    m_importing += int(files.size());
    emit importingChanged();
    m_pool.start([this, files, addToTimeline, at, project = m_path] {
        QList<Media> found;
        QStringList errors;
        for (QString f : files) {
            QString error;
#ifdef Q_OS_IOS
            // The file picker lends files for a while, or hands over a copy iOS may later clear away: keep a
            // copy of our own so the project does not lose its media. The original is left as it was.
            const QString keep = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/Cutora/Media";
            if (!f.startsWith(keep)) {
                QDir().mkpath(keep);
                QString to = keep + "/" + QFileInfo(f).fileName();
                for (int i = 2; QFile::exists(to); ++i)
                    to = keep + "/" + QFileInfo(f).completeBaseName() + " " + QString::number(i) + "." + QFileInfo(f).suffix();
                if (QFile::copy(f, to))
                    f = to;
            }
#endif
            if (auto m = probeMedia(f, &error))
                found.append(*m);
            else
                errors.append(tr("%1: %2").arg(QFileInfo(f).fileName(), error));
        }
        QMetaObject::invokeMethod(this, [this, found, errors, addToTimeline, at, project, n = int(files.size())] {
            m_importing -= n;
            emit importingChanged();
            if (m_path != project)
                return;
            QStringList ids;
            QList<Media> fresh;
            for (const Media &m : found) {
                const auto &have = m_studio->project().media;
                const auto same = std::find_if(have.begin(), have.end(), [&](const Media &h) { return h.path == m.path; });
                if (same != have.end()) {
                    ids.append(same->id);
                    continue;
                }
                fresh.append(m);
                if (fresh.last().id.isEmpty())
                    fresh.last().id = newId();
                ids.append(fresh.last().id);
            }
            if (!fresh.isEmpty())
                m_studio->editor().edit(tr("Import"), [&](Project &p) { p.media += fresh; });
            if (addToTimeline && !ids.isEmpty())
                m_studio->addMediaList(ids, at);
            if (!errors.isEmpty())
                emit toast(errors.size() == 1 ? errors.first() : tr("%1 files could not be imported. %2").arg(errors.size()).arg(errors.first()), true);
            emit imported(ids);
        }, Qt::QueuedConnection);
    });
}

void AppController::checkMissing()
{
    QSet<QString> missing;
    for (const Media &m : m_studio->project().media)
        if (!QFile::exists(m.path))
            missing.insert(m.path);
    m_studio->setMissing(missing);
    emit missingChanged();
}

void AppController::relink(const QString &mediaId, const QUrl &file)
{
    const QString path = QDir::cleanPath(file.toLocalFile());
    QString error;
    const auto probed = probeMedia(path, &error);
    const Media *old = m_studio->project().mediaById(mediaId);
    if (!probed || !old) {
        emit toast(error, true);
        return;
    }
    if (probed->kind != old->kind) {
        emit toast(tr("%1 is a different kind of file.").arg(QFileInfo(path).fileName()), true);
        return;
    }
    if (old->kind != MediaKind::Image && probed->duration < old->duration - kSecond / 2)
        emit toast(tr("The chosen file is shorter than the original; some clips may end early."), true);
    m_studio->editor().amend([&](Project &p) {
        if (Media *m = p.mediaById(mediaId)) {
            const QString id = m->id;
            *m = *probed;
            m->id = id;
        }
    });
    checkMissing();
    if (missingCount())
        relinkFolder(QUrl::fromLocalFile(QFileInfo(path).absolutePath())); // the others are probably next to it
}

void AppController::relinkFolder(const QUrl &folder)
{
    QHash<QString, QString> byName;
    int seen = 0;
    for (QDirIterator it(folder.toLocalFile(), QDir::Files, QDirIterator::Subdirectories); it.hasNext() && seen < 50000; ++seen) {
        const QString f = it.next();
        byName.insert(it.fileName().toLower(), QDir::cleanPath(f));
    }
    int n = 0;
    m_studio->editor().amend([&](Project &p) {
        for (Media &m : p.media)
            if (const QString to = byName.value(QFileInfo(m.path).fileName().toLower()); m_studio->missing().contains(m.path) && !to.isEmpty() && QFileInfo(to).size() == m.fileSize) {
                m.path = to;
                ++n;
            }
    });
    checkMissing();
    if (missingCount())
        emit toast(tr("%1 files are still missing.").arg(missingCount()), true);
    else
        emit toast(tr("All media found."));
}

// --- Settings -----------------------------------------------------------------

QVariant AppController::setting(const QString &key, const QVariant &fallback) const
{
    const QVariant v = m_settings->value("app/" + key, fallback);
    // The file stores text; give back the type the caller works with.
    if (fallback.isValid() && v.typeId() == QMetaType::QString && fallback.typeId() != QMetaType::QString) {
        QVariant c = v;
        if (c.convert(fallback.metaType()))
            return c;
    }
    return v;
}

void AppController::setSetting(const QString &key, const QVariant &value)
{
    m_settings->setValue("app/" + key, value.metaType() == QMetaType::fromType<QJSValue>() ? value.value<QJSValue>().toVariant() : value);
    ++m_settingsTick;
    emit settingsChanged();
}

namespace {
struct Action {
    const char *id, *label, *group, *keys;
};
const Action kActions[] = {
    {"play", QT_TR_NOOP("Play or pause"), "Playback", "Space"},
    {"shuttleBack", QT_TR_NOOP("Play backwards, faster"), "Playback", "J"},
    {"pause", QT_TR_NOOP("Pause"), "Playback", "K"},
    {"shuttleForward", QT_TR_NOOP("Play forwards, faster"), "Playback", "L"},
    {"frameBack", QT_TR_NOOP("One frame back"), "Playback", "Left"},
    {"frameForward", QT_TR_NOOP("One frame forward"), "Playback", "Right"},
    {"tenBack", QT_TR_NOOP("Ten frames back"), "Playback", "Shift+Left"},
    {"tenForward", QT_TR_NOOP("Ten frames forward"), "Playback", "Shift+Right"},
    {"previousEdit", QT_TR_NOOP("Previous cut"), "Playback", "Up"},
    {"nextEdit", QT_TR_NOOP("Next cut"), "Playback", "Down"},
    {"toStart", QT_TR_NOOP("Go to start"), "Playback", "Home"},
    {"toEnd", QT_TR_NOOP("Go to end"), "Playback", "End"},
    {"fullscreen", QT_TR_NOOP("Full-screen preview"), "Playback", "Ctrl+F"},
    {"split", QT_TR_NOOP("Split at playhead"), "Editing", "Ctrl+B"},
    {"splitAll", QT_TR_NOOP("Split all tracks"), "Editing", "Ctrl+Shift+B"},
    {"trimLeft", QT_TR_NOOP("Trim start to playhead"), "Editing", "Q"},
    {"trimRight", QT_TR_NOOP("Trim end to playhead"), "Editing", "W"},
    {"delete", QT_TR_NOOP("Delete"), "Editing", "Del"},
    {"rippleDelete", QT_TR_NOOP("Delete and close gap"), "Editing", "Ctrl+Shift+D"},
    {"duplicate", QT_TR_NOOP("Duplicate"), "Editing", "Ctrl+D"},
    {"copy", QT_TR_NOOP("Copy"), "Editing", "Ctrl+C"},
    {"cut", QT_TR_NOOP("Cut"), "Editing", "Ctrl+X"},
    {"paste", QT_TR_NOOP("Paste"), "Editing", "Ctrl+V"},
    {"pasteLook", QT_TR_NOOP("Paste look"), "Editing", "Ctrl+Shift+V"},
    {"selectAll", QT_TR_NOOP("Select all"), "Editing", "Ctrl+A"},
    {"deselect", QT_TR_NOOP("Deselect"), "Editing", "Escape"},
    {"group", QT_TR_NOOP("Group"), "Editing", "Ctrl+G"},
    {"ungroup", QT_TR_NOOP("Ungroup"), "Editing", "Ctrl+Shift+G"},
    {"freeze", QT_TR_NOOP("Freeze frame"), "Editing", "Shift+F"},
    {"detachAudio", QT_TR_NOOP("Separate audio"), "Editing", "Ctrl+Shift+S"},
    {"marker", QT_TR_NOOP("Add or remove marker"), "Editing", "M"},
    {"text", QT_TR_NOOP("Add text"), "Editing", "Ctrl+T"},
    {"undo", QT_TR_NOOP("Undo"), "Editing", "Ctrl+Z"},
    {"redo", QT_TR_NOOP("Redo"), "Editing", "Ctrl+Shift+Z"},
    {"magnet", QT_TR_NOOP("Main track magnet"), "Timeline", "P"},
    {"snapping", QT_TR_NOOP("Snapping"), "Timeline", "N"},
    {"linkage", QT_TR_NOOP("Attach overlays to main clips"), "Timeline", "~"},
    {"zoomIn", QT_TR_NOOP("Zoom in"), "Timeline", "Ctrl+="},
    {"zoomOut", QT_TR_NOOP("Zoom out"), "Timeline", "Ctrl+-"},
    {"zoomFit", QT_TR_NOOP("Fit timeline"), "Timeline", "Shift+Z"},
    {"import", QT_TR_NOOP("Import media"), "Project", "Ctrl+I"},
    {"export", QT_TR_NOOP("Export"), "Project", "Ctrl+E"},
    {"save", QT_TR_NOOP("Save now"), "Project", "Ctrl+S"},
    {"shortcuts", QT_TR_NOOP("Keyboard shortcuts"), "Project", "F1"},
};
} // namespace

QString AppController::shortcutFor(const QString &action) const
{
    for (const Action &a : kActions)
        if (action == QLatin1String(a.id))
            return m_settings->value("shortcuts/" + action, QString::fromLatin1(a.keys)).toString();
    return {};
}

QVariantList AppController::shortcuts() const
{
    QVariantList out;
    for (const Action &a : kActions) {
        const QString keys = shortcutFor(a.id);
        out.append(QVariantMap{{"id", a.id}, {"label", tr(a.label)}, {"group", tr(a.group)}, {"keys", keys}, {"shown", QKeySequence(keys).toString(QKeySequence::NativeText)}, {"custom", keys != QLatin1String(a.keys)}});
    }
    return out;
}

void AppController::setShortcut(const QString &action, const QString &keys)
{
    // One key, one action: whoever had it before loses it.
    if (!keys.isEmpty())
        for (const Action &a : kActions)
            if (action != QLatin1String(a.id) && shortcutFor(a.id) == keys) {
                m_settings->setValue(QStringLiteral("shortcuts/") + a.id, QString());
                emit toast(tr("%1 no longer has a shortcut.").arg(tr(a.label)));
            }
    m_settings->setValue("shortcuts/" + action, keys);
    emit shortcutsChanged();
}

void AppController::resetShortcuts()
{
    m_settings->remove("shortcuts");
    emit shortcutsChanged();
}

QString AppController::keyName(int key, int modifiers)
{
    // Shift is part of a symbol such as "~", but kept for letters and named keys.
    return QKeySequence(QKeyCombination(Qt::KeyboardModifiers(modifiers) & ~Qt::KeypadModifier, Qt::Key(key))).toString(QKeySequence::PortableText);
}

// --- Fonts, colour tables, subtitles --------------------------------------------

QStringList AppController::fonts() const
{
    QStringList all = bundledFamilies();
    for (const QString &f : QFontDatabase::families())
        if (!all.contains(f) && !QFontDatabase::isPrivateFamily(f) && !f.startsWith('@') && f != "lucide")
            all.append(f);
    return all;
}

QString AppController::addFont(const QUrl &file)
{
    const QString from = file.toLocalFile(), to = dataDir("fonts") + '/' + QFileInfo(from).fileName();
    const QStringList families = QFontDatabase::applicationFontFamilies(QFontDatabase::addApplicationFont(from));
    if (families.isEmpty()) {
        emit toast(tr("%1 is not a usable font.").arg(QFileInfo(from).fileName()), true);
        return {};
    }
    QFile::copy(from, to);
    registerFonts(dataDir("fonts"));
    ++m_settingsTick;
    emit settingsChanged();
    return families.first();
}

void AppController::loadLut(const QUrl &file)
{
    const QString path = QDir::cleanPath(file.toLocalFile());
    QString error;
    if (loadCube(path, &error).size <= 0) {
        emit toast(error, true);
        return;
    }
    m_studio->set("lut", path);
}

void AppController::importSubtitles(const QUrl &file)
{
    QFile f(file.toLocalFile());
    if (!f.open(QIODevice::ReadOnly) || f.size() > (20 << 20)) {
        emit toast(tr("The file cannot be read."), true);
        return;
    }
    const QByteArray raw = f.readAll();
    QStringDecoder utf8(QStringDecoder::Utf8);
    QString text = utf8(raw);
    if (utf8.hasError()) // older files use a Western code page
        text = QString::fromLatin1(raw);
    const QList<Cue> cues = parseSubtitles(text);
    if (cues.isEmpty()) {
        emit toast(tr("No subtitles were found in this file."), true);
        return;
    }
    Clip style;
    style.text.font = "Poppins";
    style.text.size = 0.05;
    style.text.strokeWidth = 0.12;
    style.params["y"].v = 0.36;
    m_studio->editor().edit(tr("Import subtitles"), [&](Project &p) { addCues(p, cues, style); });
    emit toast(tr("Subtitles added: %1").arg(cues.size()));
}

void AppController::exportSubtitles(const QUrl &file)
{
    const QList<Cue> cues = collectCues(m_studio->project());
    QSaveFile f(file.toLocalFile());
    if (cues.isEmpty())
        emit toast(tr("There is no text on the timeline."), true);
    else if (!f.open(QIODevice::WriteOnly) || f.write(writeSrt(cues).toUtf8()) < 0 || !f.commit())
        emit toast(f.errorString(), true);
    else
        emit toast(tr("Subtitles saved: %1").arg(cues.size()));
}

double AppController::cacheSize(const QString &kind) const { return double(cache::size(kind)); }

void AppController::clearCache(const QString &kind)
{
    if (kind.isEmpty() || kind == "proxies")
        m_proxies->removeAll();
    if (kind != "proxies")
        cache::clear(kind);
    emit toast(tr("Cache cleared."));
}

QString AppController::fileSize(double bytes)
{
    return bytes < 1024 * 1024 ? tr("%1 KB").arg(qRound(bytes / 1024)) : bytes < 1e9 ? tr("%1 MB").arg(bytes / 1048576, 0, 'f', bytes < 1e8 ? 1 : 0) : tr("%1 GB").arg(bytes / 1073741824, 0, 'f', 2);
}

QString AppController::ago(const QDateTime &t)
{
    const qint64 s = t.secsTo(QDateTime::currentDateTime());
    if (s < 60)
        return tr("just now");
    if (s < 3600)
        return tr("%1 min ago").arg(s / 60);
    if (t.date() == QDate::currentDate())
        return tr("today, %1").arg(QLocale().toString(t.time(), QLocale::ShortFormat));
    if (t.date().daysTo(QDate::currentDate()) == 1)
        return tr("yesterday");
    return QLocale().toString(t.date(), QLocale::ShortFormat);
}

} // namespace cutora
