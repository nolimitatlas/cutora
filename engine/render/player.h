#pragma once
#include "../audio/device.h"
#include "../audio/mixer.h"
#include "../media/worker.h"
#include "scene.h"
#include <QElapsedTimer>
#include <QObject>
#include <condition_variable>
#include <deque>
#include <mutex>

namespace cutora {

// Plays a project in real time. The sound card is the clock: pictures follow the
// samples that have actually been heard, and late pictures are skipped rather
// than allowed to fall behind. Public functions belong to the interface thread
// except sceneFor(), which the render thread calls.
class Player : public QObject {
    Q_OBJECT
public:
    explicit Player(QObject *parent = nullptr);
    ~Player() override;

    void setProject(const Project &p);
    void setOptions(const SceneBuilder::Options &o);
    void setLoop(Ticks from, Ticks to); // to == 0: off
    void play(double rate = 1); // other rates and backwards play without sound
    void pause();
    void seek(Ticks t);
    bool playing() const { return m_playing; }
    double rate() const { return m_rate; }
    Ticks position() const;
    float level() const { return m_level; }

    ScenePtr sceneFor(); // the picture that should be on screen now
    struct Stats {
        int shown = 0, late = 0;
    };
    Stats takeStats();
    int shownTotal() const { return m_shownTotal; } // pictures shown on time

signals:
    void sceneReady();  // a new picture is available while paused
    void finished();

private:
    void pictureLoop();
    void soundLoop();
    void fillDevice(float *out, int frames);
    void restartAt(Ticks t);

    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::shared_ptr<const Project> m_project;
    SceneBuilder::Options m_options;
    Ticks m_loopFrom = 0, m_loopTo = 0;
    Ticks m_start = 0;     // where the current run began
    std::atomic_bool m_playing = false;
    std::atomic<double> m_rate = 1;
    quint64 m_epoch = 1;   // changes whenever prepared material becomes useless
    bool m_quit = false, m_letGo = false; // letGo: the sound thread should close its files
    std::deque<ScenePtr> m_ready;
    ScenePtr m_shown;
    Stats m_stats;
    std::atomic_int m_shownTotal = 0;

    // Sound waiting for the device.
    std::vector<float> m_ring;
    std::atomic<qint64> m_written = 0, m_played = 0;
    std::atomic<qint64> m_chunkAt = 0; // when the device last took sound,
    std::atomic_int m_chunk = 0;       // and how much
    std::atomic<float> m_level = 0;
    AudioOutput m_device;
    bool m_hasDevice = false;
    std::atomic_bool m_useSound = false;
    QElapsedTimer m_timer;
    Worker m_pictures, m_sound;
};

} // namespace cutora
