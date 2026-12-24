#pragma once
#include "proxies.h"
#include "smart.h"
#include "studio.h"
#include "updates.h"
#include <QDateTime>
#include <QFile>
#include <QSettings>
#include <QThreadPool>
#include <QUrl>

namespace cutora {

// Everything around the timeline: the project library, saving, importing,
// settings and shortcuts.
class AppController : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(App)
    QML_SINGLETON
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(bool touch READ touch CONSTANT) // phones and tablets; CUTORA_TOUCH=1 tries it on a desktop
    Q_PROPERTY(bool projectOpen READ projectOpen NOTIFY projectChanged)
    Q_PROPERTY(QString projectPath READ projectPath NOTIFY projectChanged)
    Q_PROPERTY(QString saveState READ saveState NOTIFY saveStateChanged) // saved, changed, error
    Q_PROPERTY(QVariantList projects READ projects NOTIFY projectsChanged)
    Q_PROPERTY(QVariantMap recovery READ recovery NOTIFY recoveryChanged)
    Q_PROPERTY(cutora::ProxyKeeper *proxies READ proxies CONSTANT)
    Q_PROPERTY(cutora::Smart *smart READ smart CONSTANT)
    Q_PROPERTY(cutora::Updates *updates READ updates CONSTANT)
    Q_PROPERTY(int importing READ importing NOTIFY importingChanged)
    Q_PROPERTY(int missingCount READ missingCount NOTIFY missingChanged)
    Q_PROPERTY(QVariantList shortcuts READ shortcuts NOTIFY shortcutsChanged)
    Q_PROPERTY(int settingsTick READ settingsTick NOTIFY settingsChanged)
    Q_PROPERTY(QStringList mediaFilters READ mediaFilters CONSTANT)

public:
    explicit AppController(Studio *studio, QObject *parent = nullptr);
    ~AppController() override;
    static AppController *instance();
    static AppController *create(QQmlEngine *, QJSEngine *);

    QString version() const;
    static bool touch()
    {
    #if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
        return true;
    #else
        return qEnvironmentVariable("CUTORA_TOUCH") == QLatin1String("1");
    #endif
    }
    bool projectOpen() const { return !m_path.isEmpty(); }
    QString projectPath() const { return m_path; }
    QString saveState() const { return m_saveState; }
    QVariantList projects() const { return m_projects; }
    QVariantMap recovery() const { return m_recovery; }
    ProxyKeeper *proxies() const { return m_proxies; }
    Smart *smart() const { return m_smart; }
    Updates *updates() const { return m_updates; }
    int importing() const { return m_importing; }
    int missingCount() const { return int(m_studio->missing().size()); }
    QVariantList shortcuts() const;
    int settingsTick() const { return m_settingsTick; }
    QStringList mediaFilters() const;
    QString projectsDir() const;
    static QString dataDir(const QString &kind); // files Cutora keeps for itself

    // Projects
    Q_INVOKABLE void refreshProjects();
    Q_INVOKABLE bool newProject(const QString &name, int width, int height, int fpsNum, int fpsDen, bool matchFirstClip);
    Q_INVOKABLE bool openProject(const QString &pathOrUrl);
    Q_INVOKABLE void closeProject();
    Q_INVOKABLE bool save();
    Q_INVOKABLE bool saveAs(const QUrl &url);
    Q_INVOKABLE bool renameProject(const QString &path, const QString &name);
    Q_INVOKABLE bool duplicateProject(const QString &path);
    Q_INVOKABLE bool deleteProject(const QString &path); // to the recycle bin
    Q_INVOKABLE void exportPackage(const QUrl &folder);
    Q_INVOKABLE QVariantList backups() const;
    Q_INVOKABLE bool restoreBackup(const QString &file);
    Q_INVOKABLE void dismissRecovery();
    Q_INVOKABLE void showInFolder(const QString &path) const;

    // Media
    Q_INVOKABLE void importFiles(const QList<QUrl> &urls, bool addToTimeline = false, double at = -1);
    Q_INVOKABLE void relink(const QString &mediaId, const QUrl &file);
    Q_INVOKABLE void relinkFolder(const QUrl &folder);

    // Settings
    Q_INVOKABLE QVariant setting(const QString &key, const QVariant &fallback = {}) const;
    Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);
    Q_INVOKABLE void setShortcut(const QString &action, const QString &keys);
    Q_INVOKABLE void resetShortcuts();
    Q_INVOKABLE QString shortcutFor(const QString &action) const;
    Q_INVOKABLE double cacheSize(const QString &kind) const;
    Q_INVOKABLE void clearCache(const QString &kind);
    Q_INVOKABLE static QString fileSize(double bytes);
    Q_INVOKABLE static QString localPath(const QUrl &url) { return url.toLocalFile(); }
    Q_INVOKABLE static QUrl fileUrl(const QString &path) { return QUrl::fromLocalFile(path); }
    Q_INVOKABLE static bool exists(const QString &path) { return QFile::exists(path); }
    Q_INVOKABLE static QString keyName(int key, int modifiers);
    Q_INVOKABLE QStringList fonts() const;
    Q_INVOKABLE QString addFont(const QUrl &file);
    Q_INVOKABLE void loadLut(const QUrl &file);
    Q_INVOKABLE void importSubtitles(const QUrl &file);
    Q_INVOKABLE void exportSubtitles(const QUrl &file);
    Q_INVOKABLE static QString ago(const QDateTime &t);

signals:
    void projectChanged();
    void projectsChanged();
    void saveStateChanged();
    void recoveryChanged();
    void importingChanged();
    void missingChanged();
    void shortcutsChanged();
    void settingsChanged();
    void toast(const QString &message, bool error = false);
    void imported(const QStringList &mediaIds);

private:
    void opened(const Project &p, const QString &path, bool matchFirstClip);
    bool write(const QString &path, QString *error);
    void backup(const QString &path);
    static QString backupDir(const QString &path);
    void setSaveState(const QString &s);
    void checkMissing();
    void makeCover();
    static bool read(const QString &path, Project *out, QString *error);
    static QString coverPath(const QString &path);
    QString freePath(const QString &name) const;
    void remember(const QString &path, bool forget = false);

    Studio *m_studio;
    ProxyKeeper *m_proxies;
    Updates *m_updates;
    Smart *m_smart;
    std::unique_ptr<QSettings> m_settings;
    QString m_path, m_saveState = QStringLiteral("saved");
    QVariantList m_projects;
    QVariantMap m_recovery;
    QTimer m_autosave, m_coverTimer;
    QThreadPool m_pool;
    int m_importing = 0, m_settingsTick = 0;
    bool m_coverStale = false;
};

} // namespace cutora
