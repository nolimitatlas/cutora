#pragma once
#include "media/worker.h"
#include "model/project.h"
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <atomic>

namespace cutora {

class Studio;

// Makes small preview copies of demanding videos in the background, one after
// another, and tells the project about them. Rests during playback and export.
class ProxyKeeper : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int waiting READ waiting NOTIFY changed) // copies still to be made
    Q_PROPERTY(double progress READ progress NOTIFY changed) // of the current one
public:
    ProxyKeeper(Studio *studio, QObject *parent);
    ~ProxyKeeper() override;

    int waiting() const { return m_waiting; }
    double progress() const { return m_progress; }
    void setLimits(bool enabled, qint64 cacheBytes);
    void removeAll(); // deletes every copy; none are made again until a project is opened
    void reopened() { m_skip.clear(); }
    void setExporting(bool on) { m_exporting = on; }

signals:
    void changed();

private:
    void refresh();
    void begin(const QString &original);
    void done(const QString &original, bool ok, const QString &error);

    Studio *m_studio;
    QTimer m_timer;
    Worker m_worker;
    std::atomic_bool m_cancel = false, m_exporting = false;
    QString m_current;
    QSet<QString> m_skip; // cannot be made, or not wanted
    bool m_enabled = true;
    qint64 m_cacheBytes = 2ll << 30;
    int m_waiting = 0;
    double m_progress = 0;
};

} // namespace cutora
