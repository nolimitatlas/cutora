#pragma once
#include "analysis/flow.h"
#include "media/worker.h"
#include "model/project.h"
#include <QObject>
#include <QRectF>
#include <QSet>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <atomic>
#include <deque>

namespace cutora {

class Studio;

// Tools that study a file in the background and then edit the project: one task
// at a time, with progress, and always undoable in one step.
class Smart : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString label READ label NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    Q_PROPERTY(bool aiming READ aiming WRITE setAiming NOTIFY changed) // choosing what to follow on the picture
public:
    Smart(Studio *studio, QObject *parent);
    ~Smart() override;

    bool busy() const { return m_busy; }
    QString label() const { return m_label; }
    double progress() const { return m_progress; }
    bool aiming() const { return m_aiming; }
    void setAiming(bool on);

    Q_INVOKABLE void splitAtCuts(double sensitivity = 0.5);
    Q_INVOKABLE void removeSilence(double threshold, double least); // dB, seconds
    Q_INVOKABLE void markBeats(int every = 1);
    Q_INVOKABLE void lineUp(); // two selected clips, by their sound
    // The selected clip will follow what is inside `box` (fractions of the canvas).
    Q_INVOKABLE void follow(const QRectF &box, bool size, bool turn);
    Q_INVOKABLE void cancel();

signals:
    void changed();
    void message(const QString &text, bool error);

private:
    using Finish = std::function<void()>; // runs on the interface thread; empty: nothing to do
    struct Task {
        QString label;
        std::function<Finish(const Watch &)> work;
    };
    void start(const QString &label, std::function<Finish(const Watch &)> work);
    void next();
    void measureCameras(); // for clips that are to be stabilised
    const Clip *selected(bool needsSound, const Media **m);
    static QString pictures(const Media &m) { return m.proxy.isEmpty() ? m.path : m.proxy; }

    Studio *m_studio;
    Worker m_worker;
    std::deque<Task> m_tasks;
    std::atomic_bool m_cancel = false;
    bool m_busy = false, m_aiming = false;
    QString m_label;
    double m_progress = 0;
    QTimer m_timer;
    QSet<QString> m_measured; // files that were tried, successfully or not
};

} // namespace cutora
