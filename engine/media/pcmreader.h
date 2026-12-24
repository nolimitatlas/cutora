#pragma once
#include "ffmpeg.h"
#include <QCache>
#include <vector>

namespace cutora {

// Random access to the sound of a file as 48 kHz stereo float, exact to the
// sample and lined up with the picture. Not thread safe.
class PcmReader {
public:
    static std::unique_ptr<PcmReader> open(const QString &path, QString *error = nullptr);
    // Interleaved stereo. Positions outside the file read as silence.
    void read(qint64 start, int frames, float *out);

private:
    static constexpr int kChunk = kSampleRate / 2;
    using Chunk = std::vector<float>;
    PcmReader() : m_cache(48) {}
    const Chunk *chunk(qint64 index);
    void seek(qint64 sample);
    bool decodeMore();

    ff::Format m_fmt;
    ff::Codec m_codec;
    ff::Swr m_swr;
    ff::Packet m_packet;
    ff::Frame m_frame;
    int m_stream = -1;
    int64_t m_origin = 0; // in 48 kHz samples
    bool m_eof = false, m_flushed = false, m_fresh = true;
    std::vector<float> m_fifo;
    qint64 m_fifoStart = 0;
    QCache<qint64, Chunk> m_cache;
};

} // namespace cutora
