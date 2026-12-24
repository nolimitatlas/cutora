#define MA_NO_ENCODING
#define MA_NO_DECODING
#define MA_NO_GENERATION
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_RESOURCE_MANAGER
#include "../../third_party/miniaudio/miniaudio.h"
#include "../model/timebase.h"
#include "device.h"
#include <QDataStream>
#include <QFile>
#include <mutex>
#include <vector>

namespace cutora {

struct AudioOutput::Impl {
    ma_context context;
    ma_device device;
    bool hasContext = false, ready = false;
    Fill fill;
};
AudioOutput::AudioOutput() : d(new Impl) {}
AudioOutput::~AudioOutput()
{
    if (d->ready)
        ma_device_uninit(&d->device);
    if (d->hasContext)
        ma_context_uninit(&d->context);
}
bool AudioOutput::open(Fill fill)
{
    d->fill = std::move(fill);
    ma_device_config c = ma_device_config_init(ma_device_type_playback);
    c.playback.format = ma_format_f32;
    c.playback.channels = 2;
    c.sampleRate = kSampleRate;
    c.periodSizeInMilliseconds = 10;
    c.pUserData = d.get();
    c.dataCallback = [](ma_device *dev, void *out, const void *, ma_uint32 n) { static_cast<Impl *>(dev->pUserData)->fill(static_cast<float *>(out), int(n)); };
    // CUTORA_AUDIO=null plays into the void at the right speed, for tests.
    const ma_backend silent = ma_backend_null;
    const bool null = qEnvironmentVariable("CUTORA_AUDIO") == QLatin1String("null");
    d->hasContext = ma_context_init(null ? &silent : nullptr, null ? 1 : 0, nullptr, &d->context) == MA_SUCCESS;
    d->ready = d->hasContext && ma_device_init(&d->context, &c, &d->device) == MA_SUCCESS;
    return d->ready;
}
void AudioOutput::start() { if (d->ready) ma_device_start(&d->device); }
void AudioOutput::stop() { if (d->ready) ma_device_stop(&d->device); }
int AudioOutput::latencyFrames() const
{
    if (!d->ready || !d->device.playback.internalSampleRate)
        return 0;
    return int(quint64(d->device.playback.internalPeriodSizeInFrames) * d->device.playback.internalPeriods * kSampleRate / d->device.playback.internalSampleRate);
}

struct AudioRecorder::Impl {
    ma_device device;
    bool ready = false;
    std::mutex lock;
    QFile file;
    qint64 frames = 0;
    std::atomic<float> level = 0;

    void header()
    {
        file.seek(0);
        QDataStream s(&file);
        s.setByteOrder(QDataStream::LittleEndian);
        const quint32 bytes = quint32(frames * 2);
        s.writeRawData("RIFF", 4); s << quint32(36 + bytes);
        s.writeRawData("WAVEfmt ", 8); s << quint32(16) << quint16(1) << quint16(1) << quint32(kSampleRate) << quint32(kSampleRate * 2) << quint16(2) << quint16(16);
        s.writeRawData("data", 4); s << bytes;
    }
};
AudioRecorder::AudioRecorder() : d(new Impl) {}
AudioRecorder::~AudioRecorder() { stop(); }
bool AudioRecorder::start(const QString &path, QString *error)
{
    stop();
    d->file.setFileName(path);
    if (!d->file.open(QIODevice::WriteOnly)) {
        *error = QStringLiteral("The recording cannot be saved to %1.").arg(path);
        return false;
    }
    d->frames = 0;
    d->header();
    ma_device_config c = ma_device_config_init(ma_device_type_capture);
    c.capture.format = ma_format_s16;
    c.capture.channels = 1;
    c.sampleRate = kSampleRate;
    c.pUserData = d.get();
    c.dataCallback = [](ma_device *dev, void *, const void *in, ma_uint32 n) {
        auto *self = static_cast<Impl *>(dev->pUserData);
        const auto *x = static_cast<const qint16 *>(in);
        int peak = 0;
        for (ma_uint32 i = 0; i < n; ++i)
            peak = std::max(peak, std::abs(int(x[i])));
        self->level = float(peak) / 32768.f;
        std::lock_guard l(self->lock);
        self->file.write(static_cast<const char *>(in), qint64(n) * 2);
        self->frames += n;
    };
    if (ma_device_init(nullptr, &c, &d->device) != MA_SUCCESS || ma_device_start(&d->device) != MA_SUCCESS) {
        d->file.close();
        QFile::remove(path);
        *error = QStringLiteral("No microphone is available, or Windows does not allow Cutora to use it.");
        return false;
    }
    d->ready = true;
    return true;
}
double AudioRecorder::stop()
{
    if (!d->ready)
        return 0;
    ma_device_uninit(&d->device);
    d->ready = false;
    d->header();
    d->file.close();
    return double(d->frames) / kSampleRate;
}
float AudioRecorder::level() const { return d->level; }

} // namespace cutora
