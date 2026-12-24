#include "recorder.h"
#include "appcontroller.h"
#include <QDateTime>
#include <QDir>

namespace cutora {

Recorder::Recorder(QObject *parent) : QObject(parent)
{
    connect(&m_tick, &QTimer::timeout, this, &Recorder::changed);
    connect(AppController::instance(), &AppController::projectChanged, this, [this] {
        if (m_recording) { // the project was closed; keep the file, but there is nowhere to put it
            m_recorder.stop();
            m_recording = false;
            m_tick.stop();
            emit changed();
        }
    });
}

void Recorder::start()
{
    if (m_recording)
        return;
    const QString dir = AppController::instance()->projectsDir() + "/Recordings";
    QDir().mkpath(dir);
    m_path = dir + "/Voice " + QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss") + ".wav";
    QString error;
    if (!m_recorder.start(m_path, &error)) {
        emit AppController::instance()->toast(error, true);
        return;
    }
    m_recording = true;
    m_time.start();
    m_tick.start(250);
    Studio *s = Studio::instance();
    m_at = s->position();
    if (m_at < s->duration() - s->frame())
        s->play(1);
    emit changed();
}

void Recorder::stop()
{
    if (!m_recording)
        return;
    const double length = m_recorder.stop();
    m_recording = false;
    m_tick.stop();
    Studio::instance()->pause();
    emit changed();
    if (length > 0.05)
        AppController::instance()->importFiles({QUrl::fromLocalFile(m_path)}, true, m_at);
}

} // namespace cutora
