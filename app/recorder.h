#pragma once
#include "audio/device.h"
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

namespace cutora {

// Voice-over: records the microphone while the timeline plays, then places the
// recording where it began.
class Recorder : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool recording READ recording NOTIFY changed)
    Q_PROPERTY(double seconds READ seconds NOTIFY changed)
public:
    explicit Recorder(QObject *parent = nullptr);
    bool recording() const { return m_recording; }
    double seconds() const { return m_recording ? double(m_time.elapsed()) / 1000 : 0; }
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
signals:
    void changed();

private:
    AudioRecorder m_recorder;
    QString m_path;
    double m_at = 0;
    bool m_recording = false;
    QElapsedTimer m_time;
    QTimer m_tick;
};

} // namespace cutora
