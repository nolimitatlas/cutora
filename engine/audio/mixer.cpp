#include "mixer.h"
#include <algorithm>
#include <cmath>

namespace cutora {

namespace {

// Reads a file along any path through time. Plain playback is a straight copy.
// Otherwise short overlapping grains are laid out at the position the speed curve
// demands, each shifted by a few milliseconds to where it continues the previous
// one best (WSOLA). Because every grain starts from the curve, sound cannot drift
// away from the picture, whatever the speed does.
class Stretcher {
public:
    static constexpr int kHop = 720, kGrain = 2 * kHop, kSearch = 380;

    void reset() { m_grain = -1; }

    void read(PcmReader &r, const Clip &c, qint64 local, int frames, float *out)
    {
        const double pitch = std::pow(2, c.value("pitch", 0) / 12);
        if (c.speed == 1 && c.speedCurve.size() < 2 && !c.reverse && pitch == 1) {
            r.read(c.srcIn / kTicksPerSample + local, frames, out);
            return;
        }
        if (!c.keepPitch) {
            varispeed(r, c, local, frames, out);
            return;
        }
        while (frames > 0) {
            const qint64 g = local >= 0 ? local / kHop : -((-local + kHop - 1) / kHop);
            const int off = int(local - g * kHop), n = std::min(frames, kHop - off);
            if (g != m_grain)
                advance(r, c, g, pitch);
            std::copy_n(m_ready.data() + off * 2, n * 2, out);
            out += n * 2;
            local += n;
            frames -= n;
        }
    }

private:
    static double source(const Clip &c, qint64 local) { return double(c.sourceTime(local * kTicksPerSample)) / double(kTicksPerSample); }

    // One grain: kGrain output samples read at `rate` from position `at`.
    static void grain(PcmReader &r, double at, double rate, int frames, std::vector<float> &out, std::vector<float> &tmp)
    {
        out.resize(size_t(frames) * 2);
        const double end = at + rate * (frames - 1);
        const qint64 lo = qint64(std::floor(std::min(at, end))) - 1;
        const int need = int(std::ceil(std::abs(end - at))) + 4;
        tmp.resize(size_t(need) * 2);
        r.read(lo, need, tmp.data());
        for (int i = 0; i < frames; ++i) {
            const double x = at + rate * i - double(lo);
            const int j = std::clamp(int(x), 1, need - 3);
            const float f = float(x - j);
            for (int k = 0; k < 2; ++k) { // cubic interpolation
                const float a = tmp[(j - 1) * 2 + k], b = tmp[j * 2 + k], c = tmp[(j + 1) * 2 + k], d = tmp[(j + 2) * 2 + k];
                out[i * 2 + k] = b + 0.5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - d + f * (3 * (b - c) + d - a)));
            }
        }
    }

    void advance(PcmReader &r, const Clip &c, qint64 g, double pitch)
    {
        const double rate = c.reverse ? -pitch : pitch;
        if (g != m_grain + 1 || m_grain < 0) { // jumped here: start the overlap from silence-free material
            grain(r, source(c, (g - 1) * kHop), rate, kGrain + kSearch * 2, m_prev, m_tmp);
            m_prevOffset = 0;
        }
        // m_prev[m_prevOffset + kHop ...] is how the last grain would carry on.
        std::vector<float> next;
        const double at = source(c, g * kHop) - rate * kSearch;
        grain(r, at, rate, kGrain + kSearch * 2, next, m_tmp);
        const float *tail = m_prev.data() + (m_prevOffset + kHop) * 2;
        int best = kSearch;
        double bestScore = -1e30;
        const auto score = [&](int s, int step) {
            double dot = 0, energy = 1e-6;
            for (int i = 0; i < kHop; i += step) {
                const double a = tail[i * 2] + tail[i * 2 + 1], b = next[(s + i) * 2] + next[(s + i) * 2 + 1];
                dot += a * b;
                energy += b * b;
            }
            return dot / std::sqrt(energy);
        };
        for (int s = 0; s <= 2 * kSearch; s += 6)
            if (const double v = score(s, 6); v > bestScore) {
                bestScore = v;
                best = s;
            }
        bestScore = -1e30;
        for (int s = std::max(0, best - 5), e = std::min(2 * kSearch, best + 5); s <= e; ++s)
            if (const double v = score(s, 3); v > bestScore) {
                bestScore = v;
                best = s;
            }
        m_ready.resize(size_t(kHop) * 2);
        for (int i = 0; i < kHop; ++i) {
            const float w = float(0.5 - 0.5 * std::cos(M_PI * (i + 0.5) / kHop));
            for (int k = 0; k < 2; ++k)
                m_ready[i * 2 + k] = tail[i * 2 + k] * (1 - w) + next[(best + i) * 2 + k] * w;
        }
        m_prev.swap(next);
        m_prevOffset = best;
        m_grain = g;
    }

    // Like a tape: pitch follows speed.
    void varispeed(PcmReader &r, const Clip &c, qint64 local, int frames, float *out)
    {
        std::vector<float> part;
        for (int done = 0; done < frames;) {
            const int n = std::min(frames - done, 256);
            const double a = source(c, local + done), b = source(c, local + done + n);
            grain(r, a, (b - a) / n, n, part, m_tmp);
            std::copy_n(part.data(), n * 2, out + done * 2);
            done += n;
        }
    }

    std::vector<float> m_prev, m_ready, m_tmp;
    int m_prevOffset = 0;
    qint64 m_grain = -1;
};

} // namespace

struct AudioMixer::Voice {
    QString path;
    std::unique_ptr<PcmReader> reader;
    Stretcher stretch;
    dsp::NoiseReducer denoise;
    dsp::Biquad low, mid, high, rumble, presence;
    dsp::Compressor comp, leveller;
    double eq[3] = {1e9, 1e9, 1e9};
    double enhance = -1;
    qint64 next = -1; // local sample that continues the filters' state
    int latency = 0;
    quint64 lastUse = 0;
};

AudioMixer::AudioMixer() = default;
AudioMixer::~AudioMixer() = default;

void AudioMixer::reset()
{
    m_voices.clear();
    m_next = -1;
}

// Sound of one clip, written to m_buf. Samples outside the clip's reach are zero.
void AudioMixer::renderVoice(Voice &v, const Track &track, int index, qint64 start, int frames)
{
    const Clip &c = track.clips[index];
    const qint64 clipStart = c.start / kTicksPerSample, local0 = start - clipStart;

    const double denoise = c.value("denoise", 0), enhance = c.value("enhance", 0), compress = c.value("compress", 0);
    const int latency = denoise > 0 ? dsp::NoiseReducer::kLatency : 0;
    const auto produce = [&](qint64 local, int n, float *x) {
        // Everything in here runs `latency` samples ahead of what is heard.
        v.stretch.read(*v.reader, c, local, n, x);
        if (denoise > 0)
            v.denoise.run(x, n, denoise);
    };
    if (v.next != local0 || v.latency != latency) {
        v.stretch.reset();
        v.denoise.reset();
        for (dsp::Biquad *b : {&v.low, &v.mid, &v.high, &v.rumble, &v.presence})
            b->reset();
        v.comp.reset();
        v.leveller.reset();
        v.latency = latency;
        if (latency > 0) { // let the noise estimate settle and swallow the delay
            const int lead = latency + dsp::NoiseReducer::kSize * 12;
            std::vector<float> skip(size_t(lead) * 2);
            produce(local0 - lead + latency, lead, skip.data());
        }
    }
    produce(local0 + latency, frames, m_buf.data());
    v.next = local0 + frames;

    float *x = m_buf.data();
    const double eq[3] = {c.value("eqLow", 0), c.value("eqMid", 0), c.value("eqHigh", 0)};
    if (!std::equal(eq, eq + 3, v.eq)) {
        std::copy(eq, eq + 3, v.eq);
        v.low.lowShelf(180, eq[0]);
        v.mid.peak(1100, 0.8, eq[1]);
        v.high.highShelf(5500, eq[2]);
    }
    if (eq[0] != 0) v.low.run(x, frames);
    if (eq[1] != 0) v.mid.run(x, frames);
    if (eq[2] != 0) v.high.run(x, frames);
    if (enhance > 0) { // clear, even speech: less rumble, more presence, steadier level
        if (enhance != v.enhance) {
            v.enhance = enhance;
            v.rumble.highPass(85);
            v.presence.peak(3400, 0.7, 5 * enhance);
        }
        v.rumble.run(x, frames);
        v.presence.run(x, frames);
        v.leveller.run(x, frames, enhance * 0.6);
    }
    if (compress > 0)
        v.comp.run(x, frames, compress);

    // Transitions cross-fade the sound with constant power.
    TransitionSpan in, out;
    const bool hasIn = transitionAt(track, index, &in), hasOut = transitionAt(track, index + 1, &out);
    const Ticks from = hasIn ? in.from : c.start, to = hasOut ? out.to : c.end();
    const double fadeIn = c.value("fadeIn", 0), fadeOut = c.value("fadeOut", 0);
    const bool animated = (c.params.contains("volume") && c.params["volume"].animated()) || (c.params.contains("pan") && c.params["pan"].animated());
    double vol = 0, pan = 0;
    for (int i = 0; i < frames; ++i) {
        const Ticks t = (start + i) * kTicksPerSample;
        if (t < from || t >= to) {
            x[i * 2] = x[i * 2 + 1] = 0;
            continue;
        }
        if (animated ? i % 32 == 0 || (vol == 0 && pan == 0) : vol == 0 && pan == 0) {
            vol = c.value("volume", t - c.start);
            pan = c.value("pan", t - c.start);
        }
        double g = vol;
        const double s = toSeconds(t - c.start), left = toSeconds(c.end() - t);
        if (fadeIn > 0 && s < fadeIn) g *= std::sin(std::clamp(s / fadeIn, 0.0, 1.0) * M_PI / 2);
        if (fadeOut > 0 && left < fadeOut) g *= std::sin(std::clamp(left / fadeOut, 0.0, 1.0) * M_PI / 2);
        if (hasIn && t < in.to) g *= std::sin(in.progress(t) * M_PI / 2);
        if (hasOut && t >= out.from) g *= std::cos(out.progress(t) * M_PI / 2);
        // A few samples of ramp at hard edges prevent clicks.
        const double edge = double(std::min(t - from, to - t)) / double(kTicksPerSample * 64);
        if (edge < 1) g *= edge;
        x[i * 2] *= float(g * std::min(1.0, 1 - pan));
        x[i * 2 + 1] *= float(g * std::min(1.0, 1 + pan));
    }
}

void AudioMixer::render(const Project &p, qint64 start, int frames, float *out)
{
    ++m_tick;
    std::fill_n(out, size_t(frames) * 2, 0.f);
    // The limiter is late by a fixed amount, so the mix is made that much ahead.
    const auto mix = [&](qint64 at, int n, float *dst) {
        m_buf.resize(size_t(n) * 2);
        const Ticks a = at * kTicksPerSample, b = (at + n) * kTicksPerSample;
        for (const Track &t : p.tracks) {
            if (t.muted || t.kind == TrackKind::Text || t.kind == TrackKind::Effect)
                continue;
            for (int i = 0; i < t.clips.size(); ++i) {
                const Clip &c = t.clips[i];
                TransitionSpan in, o;
                const Ticks from = transitionAt(t, i, &in) ? in.from : c.start, to = transitionAt(t, i + 1, &o) ? o.to : c.end();
                if (to <= a || from >= b || c.muted || c.freeze || c.type != ClipType::Media)
                    continue;
                const Media *m = p.mediaById(c.mediaId);
                if (!m || !m->hasAudio)
                    continue;
                auto &v = m_voices[c.id];
                if (!v)
                    v = std::make_unique<Voice>();
                v->lastUse = m_tick;
                if (v->path != m->path) {
                    v->path = m->path;
                    v->reader = PcmReader::open(m->path);
                    v->next = -1;
                }
                if (!v->reader)
                    continue;
                renderVoice(*v, t, i, at, n);
                for (int k = 0; k < n * 2; ++k)
                    dst[k] += m_buf[k];
            }
        }
    };
    if (start != m_next) {
        m_limiter.reset();
        std::vector<float> lead(size_t(dsp::Limiter::kDelay) * 2, 0.f);
        mix(start, dsp::Limiter::kDelay, lead.data());
        m_limiter.run(lead.data(), dsp::Limiter::kDelay);
    }
    mix(start + dsp::Limiter::kDelay, frames, out);
    m_limiter.run(out, frames);
    m_next = start + frames;
    std::erase_if(m_voices, [&](const auto &v) { return m_tick - v.second->lastUse > 200; });
}

} // namespace cutora
