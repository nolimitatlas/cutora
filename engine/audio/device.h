#pragma once
#include <QByteArray>
#include <QString>
#include <atomic>
#include <functional>
#include <memory>

namespace cutora {

// The sound card, 48 kHz stereo float. The callback runs on a real-time thread.
class AudioOutput {
public:
    using Fill = std::function<void(float *out, int frames)>;
    AudioOutput();
    ~AudioOutput();
    bool open(Fill fill); // false when there is no usable device
    void start();
    void stop();
    int latencyFrames() const;

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

// Records the microphone to a WAV file.
class AudioRecorder {
public:
    AudioRecorder();
    ~AudioRecorder();
    bool start(const QString &path, QString *error);
    double stop(); // length in seconds
    float level() const;

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

} // namespace cutora
