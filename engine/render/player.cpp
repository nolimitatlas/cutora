#include "player.h"
#include <algorithm>

namespace cutora {

static constexpr int kRing = kSampleRate / 2;      // frames
static constexpr int kAhead = kSampleRate * 3 / 10; // sound prepared in advance
static constexpr size_t kPicturesAhead = 6, kFewestAhead = 3;
static constexpr qint64 kQueueBytes = 96ll << 20;
static constexpr int kPatience = 25; // ms spent on catching up before an older picture is shown

static qint64 steadyNow() { return std::chrono::steady_clock::now().time_since_epoch() / std::chrono::nanoseconds(1); }

Player::Player(QObject *parent) : QObject(parent), m_project(std::make_shared<Project>()), m_ring(size_t(kRing) * 2)
{
    m_hasDevice = m_device.open([this](float *out, int n) { fillDevice(out, n); });
    m_pictures = Worker("preview pictures", [this] { pictureLoop(); });
    m_sound = Worker("preview sound", [this] { soundLoop(); });
}

Player::~Player()
{
    m_device.stop();
    {
        std::lock_guard l(m_mutex);
        m_quit = true;
    }
    m_wake.notify_all();
    m_pictures.join();
    m_sound.join();
}

void Player::setProject(const Project &p)
{
    const Ticks now = position();
    {
        std::lock_guard l(m_mutex);
        m_project = std::make_shared<const Project>(p);
        m_letGo = p.media.isEmpty(); // an open file cannot be moved or renamed on Windows
    }
    restartAt(now);
}

void Player::setOptions(const SceneBuilder::Options &o)
{
    std::lock_guard l(m_mutex);
    if (o == m_options)
        return;
    m_options = o;
    if (!m_playing)
        ++m_epoch;
    m_wake.notify_all();
}

void Player::setLoop(Ticks from, Ticks to)
{
    std::lock_guard l(m_mutex);
    m_loopFrom = from;
    m_loopTo = to;
}

// Drops everything prepared and continues from `t`, playing or not.
void Player::restartAt(Ticks t)
{
    const bool sound = m_playing && m_useSound;
    if (sound)
        m_device.stop(); // returns only once the callback is no longer running
    {
        std::lock_guard l(m_mutex);
        m_start = std::max<Ticks>(0, t);
        m_stats = {};
        ++m_epoch;
        m_ready.clear();
        m_written = m_played = 0;
        m_chunk = 0;
        m_timer.start();
    }
    m_wake.notify_all();
    if (sound)
        m_device.start();
}

void Player::play(double rate)
{
    pause();
    Ticks t = m_start;
    const Ticks end = m_project->duration();
    if (end <= 0)
        return;
    if (rate > 0 && t >= end - m_project->fps.frame())
        t = 0;
    if (rate < 0 && t <= 0)
        t = end;
    m_rate = rate;
    m_useSound = m_hasDevice && rate == 1;
    m_playing = true;
    restartAt(t);
}

void Player::pause()
{
    if (!m_playing)
        return;
    const Ticks t = position();
    m_device.stop();
    m_playing = false;
    m_level = 0;
    const FrameRate fps = m_project->fps;
    restartAt(fps.at(fps.indexAt(t)));
}

void Player::seek(Ticks t) { restartAt(std::clamp<Ticks>(t, 0, m_project->duration())); }

Ticks Player::position() const
{
    std::lock_guard l(m_mutex);
    if (!m_playing)
        return m_start;
    if (m_useSound) {
        // What was handed over is heard a little later. The device takes whole
        // chunks; in between the clock runs on evenly.
        const qint64 since = (steadyNow() - m_chunkAt.load(std::memory_order_acquire)) * kSampleRate / 1'000'000'000, chunk = m_chunk;
        const qint64 heard = std::max<qint64>(0, m_played - chunk + std::clamp<qint64>(since, 0, chunk) - m_device.latencyFrames());
        return m_start + heard * kTicksPerSample;
    }
    return std::max<Ticks>(0, m_start + Ticks(double(m_timer.nsecsElapsed()) * 1e-9 * m_rate * double(kSecond)));
}

// Real-time thread: no locks, no allocation.
void Player::fillDevice(float *out, int frames)
{
    const qint64 at = m_played.load(std::memory_order_relaxed);
    const int have = int(std::clamp<qint64>(m_written.load(std::memory_order_acquire) - at, 0, frames));
    float peak = 0;
    for (int i = 0; i < have; ++i)
        for (int k = 0; k < 2; ++k) {
            out[i * 2 + k] = m_ring[size_t((at + i) % kRing) * 2 + k];
            peak = std::max(peak, std::abs(out[i * 2 + k]));
        }
    std::fill(out + have * 2, out + frames * 2, 0.f);
    // If sound is not ready in time the clock waits, so the picture stays in step.
    m_chunk.store(have, std::memory_order_relaxed);
    m_chunkAt.store(steadyNow(), std::memory_order_release);
    m_played.store(at + have, std::memory_order_release);
    m_level = std::max(peak, m_level * 0.85f);
}

void Player::soundLoop()
{
    AudioMixer mixer;
    std::vector<float> block(1024 * 2);
    for (;;) {
        std::shared_ptr<const Project> project;
        quint64 epoch;
        qint64 first, written;
        {
            std::unique_lock l(m_mutex);
            if (m_playing && m_useSound) // the device cannot wake us, so look now and then
                m_wake.wait_for(l, std::chrono::milliseconds(8), [&] { return m_quit || m_written - m_played < kAhead; });
            else
                m_wake.wait(l, [&] { return m_quit || m_letGo || (m_playing && m_useSound); });
            if (m_quit)
                return;
            if (std::exchange(m_letGo, false))
                mixer.reset();
            if (!m_playing || !m_useSound || m_written - m_played >= kAhead)
                continue;
            project = m_project;
            epoch = m_epoch;
            written = m_written;
            first = m_start / kTicksPerSample + written;
        }
        mixer.render(*project, first, 1024, block.data());
        std::lock_guard l(m_mutex);
        if (epoch != m_epoch)
            continue;
        for (int i = 0; i < 1024; ++i)
            std::copy_n(&block[size_t(i) * 2], 2, &m_ring[size_t((written + i) % kRing) * 2]);
        m_written.store(written + 1024, std::memory_order_release);
    }
}

void Player::pictureLoop()
{
    SceneBuilder builder;
    quint64 epoch = 0;
    qint64 next = 0;
    Ticks exact = -1; // the moment last shown at rest from the originals
    const auto room = [this] {
        if (m_ready.size() < kFewestAhead)
            return true;
        qint64 bytes = 0;
        for (const ScenePtr &s : m_ready)
            bytes += s->bytes;
        return m_ready.size() < kPicturesAhead && bytes < kQueueBytes;
    };
    for (;;) {
        std::shared_ptr<const Project> project;
        SceneBuilder::Options options;
        Ticks t;
        bool playing;
        {
            std::unique_lock l(m_mutex);
            m_wake.wait(l, [&] { return m_quit || epoch != m_epoch || (m_playing && room()); });
            if (m_quit)
                return;
            project = m_project;
            options = m_options;
            playing = m_playing;
            const bool fresh = epoch != m_epoch;
            epoch = m_epoch;
            if (fresh)
                next = project->fps.indexAt(m_start);
            t = m_start;
        }
        if (playing) {
            const int step = m_rate < 0 ? -1 : 1;
            const qint64 now = project->fps.indexAt(position());
            // Too slow for every frame: jump to where the clock will be shortly.
            if ((next - now) * step < 0)
                next = now + step * std::max<qint64>(1, qint64(std::abs(m_rate)));
            else if (std::abs(m_rate) > 1)
                next = std::max(next, now);
            t = project->fps.at(std::max<qint64>(0, next));
            next += step * std::max<qint64>(1, qint64(std::abs(m_rate)));
            if (t >= project->duration() || t < 0) { // nothing more to prepare
                std::unique_lock l(m_mutex);
                m_wake.wait_for(l, std::chrono::milliseconds(20), [&] { return m_quit || epoch != m_epoch; });
                continue;
            }
        }
        if (playing) {
            exact = -1;
            if (m_rate == 1)
                builder.prepare(*project, t, options);
            options.patience = kPatience;
        } else if (t == exact) {
            options.useProxies = false; // the originals are already open at this place
        }
        ScenePtr scene = builder.build(*project, t, options);
        {
            std::lock_guard l(m_mutex);
            if (epoch != m_epoch)
                continue; // the user has moved on
            m_ready.push_back(scene);
        }
        if (playing)
            continue;
        emit sceneReady();
        if (scene->proxies) { // now that the user has stopped, show the real thing
            {
                std::unique_lock l(m_mutex);
                if (m_wake.wait_for(l, std::chrono::milliseconds(150), [&] { return m_quit || epoch != m_epoch; }))
                    continue;
            }
            options.useProxies = false;
            scene = builder.build(*project, t, options);
            {
                std::lock_guard l(m_mutex);
                if (epoch != m_epoch)
                    continue;
                m_ready.push_back(scene);
            }
            emit sceneReady();
        }
        exact = t;
    }
}

ScenePtr Player::sceneFor()
{
    const Ticks now = position();
    ScenePtr result;
    bool ended = false;
    {
        std::lock_guard l(m_mutex);
        const Ticks half = m_project->fps.frame() / 2;
        bool took = false;
        while (!m_ready.empty() && (!m_playing || (m_rate > 0 ? m_ready.front()->t <= now + half / 4 : m_ready.front()->t >= now - half / 4))) {
            if (took)
                ++m_stats.late; // skipped without being seen
            m_shown = m_ready.front();
            m_ready.pop_front();
            took = true;
        }
        if (took) {
            ++m_stats.shown;
            if (!m_shown->behind)
                ++m_shownTotal;
            m_wake.notify_all();
        }
        result = m_shown;
        const Ticks end = m_loopTo > 0 ? m_loopTo : m_project->duration();
        ended = m_playing && (m_rate > 0 ? now >= end : now <= 0);
    }
    if (ended)
        QMetaObject::invokeMethod(this, [this] {
            if (!m_playing)
                return;
            if (m_loopTo > 0) {
                restartAt(m_loopFrom);
                return;
            }
            const bool forward = m_rate > 0;
            pause();
            restartAt(forward ? std::max<Ticks>(0, m_project->duration() - m_project->fps.frame()) : 0);
            emit finished();
        }, Qt::QueuedConnection);
    return result;
}

Player::Stats Player::takeStats()
{
    std::lock_guard l(m_mutex);
    return std::exchange(m_stats, {});
}

} // namespace cutora
