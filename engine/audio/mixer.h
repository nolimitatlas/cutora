#pragma once
#include "../media/pcmreader.h"
#include "../model/project.h"
#include "dsp.h"
#include <map>

namespace cutora {

// Produces the sound of a project for any stretch of time as 48 kHz stereo.
// Used by both preview and export. Not thread safe.
class AudioMixer {
public:
    AudioMixer();
    ~AudioMixer();
    // `start` in samples from the beginning of the project. Consecutive calls are
    // seamless; a jump simply starts afresh.
    void render(const Project &p, qint64 start, int frames, float *out);
    void reset();

private:
    struct Voice;
    void renderVoice(Voice &v, const Track &t, int clip, qint64 start, int frames);
    std::map<QString, std::unique_ptr<Voice>> m_voices; // by clip id
    dsp::Limiter m_limiter;
    qint64 m_next = -1;
    std::vector<float> m_buf;
    quint64 m_tick = 0;
};

} // namespace cutora
