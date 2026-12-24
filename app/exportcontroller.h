#pragma once
#include "export/exporter.h"
#include "media/worker.h"
#include <QElapsedTimer>
#include <QQmlEngine>
#include <QVariantMap>

namespace cutora {

class ExportController : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Exporter)
    QML_SINGLETON
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY progressed)
    Q_PROPERTY(double secondsLeft READ secondsLeft NOTIFY progressed) // -1: not known yet
    Q_PROPERTY(QVariantMap result READ result NOTIFY changed)
public:
    explicit ExportController(QObject *parent) : QObject(parent) {} // no default: QML must use create()
    ~ExportController() override;
    static ExportController *create(QQmlEngine *, QJSEngine *);
    static ExportController *instance();
    void shutdown(); // stops a running export and waits for it

    bool running() const { return m_running; }
    double progress() const { return m_progress; }
    double secondsLeft() const { return m_left; }
    QVariantMap result() const { return m_result; }

    Q_INVOKABLE QVariantList formats() const;
    Q_INVOKABLE void start(const QVariantMap &settings);
    Q_INVOKABLE void cancel() { m_cancel = true; }
    Q_INVOKABLE void reset();
    Q_INVOKABLE double estimate(const QVariantMap &settings) const; // bytes
    Q_INVOKABLE double suggestedMbit(int w, int h, double fps, const QString &codec) const { return double(suggestedBitrate({w, h}, fps, codec)) / 1e6; }
    Q_INVOKABLE QString freeName(const QString &folder, const QString &name, const QString &extension) const;
    Q_INVOKABLE QString defaultFolder() const;

signals:
    void changed();
    void progressed();
    void finished(bool ok);

private:
    static ExportSettings parse(const QVariantMap &m);
    Worker m_thread;
    std::atomic_bool m_cancel = false;
    bool m_running = false;
    double m_progress = 0, m_left = -1;
    QVariantMap m_result;
    QElapsedTimer m_timer;
};

} // namespace cutora
