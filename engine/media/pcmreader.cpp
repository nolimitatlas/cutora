#include "pcmreader.h"
#include <algorithm>
#include <cstring>

namespace cutora {

static constexpr AVRational kSampleBase{1, kSampleRate};

std::unique_ptr<PcmReader> PcmReader::open(const QString &path, QString *error)
{
    std::unique_ptr<PcmReader> r(new PcmReader);
    r->m_fmt = ff::openInput(path, error);
    if (!r->m_fmt)
        return nullptr;
    const AVCodec *dec = nullptr;
    r->m_stream = av_find_best_stream(r->m_fmt.get(), AVMEDIA_TYPE_AUDIO, -1, -1, &dec, 0);
    if (r->m_stream < 0 || !dec) {
        if (error)
            *error = QStringLiteral("There is no readable sound in %1.").arg(path);
        return nullptr;
    }
    for (unsigned i = 0; i < r->m_fmt->nb_streams; ++i)
        if (int(i) != r->m_stream)
            r->m_fmt->streams[i]->discard = AVDISCARD_ALL;
    if (r->m_fmt->start_time != AV_NOPTS_VALUE)
        r->m_origin = av_rescale_q(r->m_fmt->start_time, AVRational{1, AV_TIME_BASE}, kSampleBase);
    r->m_codec.reset(avcodec_alloc_context3(dec));
    avcodec_parameters_to_context(r->m_codec.get(), r->m_fmt->streams[r->m_stream]->codecpar);
    r->m_codec->pkt_timebase = r->m_fmt->streams[r->m_stream]->time_base;
    if (const int e = avcodec_open2(r->m_codec.get(), dec, nullptr); e < 0) {
        if (error)
            *error = QStringLiteral("The audio decoder could not be started (%1).").arg(ff::errorText(e));
        return nullptr;
    }
    r->m_packet.reset(av_packet_alloc());
    r->m_frame.reset(av_frame_alloc());
    return r;
}

void PcmReader::seek(qint64 sample)
{
    const AVStream *s = m_fmt->streams[m_stream];
    // Start a little early: lossy codecs need a run-up before they are exact.
    // At the beginning that means going below zero, where AAC keeps its priming.
    const int64_t ts = av_rescale_q(sample - kSampleRate / 5 + m_origin, kSampleBase, s->time_base);
    if (avformat_seek_file(m_fmt.get(), m_stream, INT64_MIN, ts, ts, 0) < 0)
        av_seek_frame(m_fmt.get(), -1, m_fmt->start_time == AV_NOPTS_VALUE ? 0 : m_fmt->start_time, AVSEEK_FLAG_BACKWARD);
    avcodec_flush_buffers(m_codec.get());
    m_swr.reset();
    m_fifo.clear();
    m_eof = m_flushed = false;
    m_fresh = true;
}

// Appends the next decoded block to the fifo; false at the end of the file.
bool PcmReader::decodeMore()
{
    for (;;) {
        const int r = avcodec_receive_frame(m_codec.get(), m_frame.get());
        if (r == 0) {
            AVFrame *f = m_frame.get();
            if (!m_swr) {
                AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO, in = {};
                if (f->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC)
                    av_channel_layout_default(&in, f->ch_layout.nb_channels);
                else
                    av_channel_layout_copy(&in, &f->ch_layout);
                SwrContext *raw = nullptr;
                swr_alloc_set_opts2(&raw, &stereo, AV_SAMPLE_FMT_FLT, kSampleRate, &in, AVSampleFormat(f->format), f->sample_rate, 0, nullptr);
                av_channel_layout_uninit(&in);
                m_swr.reset(raw);
                if (!raw || swr_init(raw) < 0)
                    return false;
            }
            const int cap = swr_get_out_samples(m_swr.get(), f->nb_samples);
            std::vector<float> block(size_t(std::max(cap, 0)) * 2);
            uint8_t *dst[] = {reinterpret_cast<uint8_t *>(block.data())};
            const int got = swr_convert(m_swr.get(), dst, cap, const_cast<const uint8_t **>(f->extended_data), f->nb_samples);
            if (got <= 0)
                continue;
            block.resize(size_t(got) * 2);

            const int64_t pts = f->best_effort_timestamp;
            const qint64 end = m_fifoStart + qint64(m_fifo.size() / 2);
            if (m_fresh) {
                m_fifoStart = pts != AV_NOPTS_VALUE ? av_rescale_q(pts, m_fmt->streams[m_stream]->time_base, kSampleBase) - m_origin : 0;
                m_fresh = false;
            } else if (pts != AV_NOPTS_VALUE) {
                // Fill real gaps with silence so later sound stays in place.
                const qint64 gap = av_rescale_q(pts, m_fmt->streams[m_stream]->time_base, kSampleBase) - m_origin - end;
                if (gap > kSampleRate / 20 && gap < qint64(kSampleRate) * 600)
                    m_fifo.resize(m_fifo.size() + size_t(gap) * 2, 0.f);
            }
            m_fifo.insert(m_fifo.end(), block.begin(), block.end());
            return true;
        }
        if (r != AVERROR(EAGAIN))
            return false;
        for (;;) {
            if (m_eof) {
                if (m_flushed)
                    return false;
                m_flushed = true;
                avcodec_send_packet(m_codec.get(), nullptr);
                break;
            }
            if (av_read_frame(m_fmt.get(), m_packet.get()) < 0) {
                m_eof = true;
                continue;
            }
            const bool ours = m_packet->stream_index == m_stream;
            if (ours)
                avcodec_send_packet(m_codec.get(), m_packet.get());
            av_packet_unref(m_packet.get());
            if (ours)
                break;
        }
    }
}

const PcmReader::Chunk *PcmReader::chunk(qint64 index)
{
    if (const Chunk *c = m_cache.object(index))
        return c;
    const qint64 start = index * kChunk, end = start + kChunk;
    const qint64 have = m_fifoStart + qint64(m_fifo.size() / 2);
    if (m_fresh || start < m_fifoStart || start > have + kSampleRate)
        seek(start);
    auto *c = new Chunk(size_t(kChunk) * 2, 0.f);
    while (m_fresh || m_fifoStart + qint64(m_fifo.size() / 2) < end) {
        if (!decodeMore())
            break;
        // Drop what lies before the chunk to keep the fifo short.
        const qint64 drop = std::min<qint64>(start - m_fifoStart, qint64(m_fifo.size() / 2));
        if (drop > 0) {
            m_fifo.erase(m_fifo.begin(), m_fifo.begin() + drop * 2);
            m_fifoStart += drop;
        }
    }
    const qint64 from = std::max(start, m_fifoStart), to = std::min(end, m_fifoStart + qint64(m_fifo.size() / 2));
    if (to > from && !m_fresh)
        std::memcpy(c->data() + (from - start) * 2, m_fifo.data() + (from - m_fifoStart) * 2, size_t(to - from) * 2 * sizeof(float));
    m_cache.insert(index, c);
    return m_cache.object(index);
}

void PcmReader::read(qint64 start, int frames, float *out)
{
    while (frames > 0) {
        if (start < 0) {
            const int n = int(std::min<qint64>(frames, -start));
            std::memset(out, 0, size_t(n) * 2 * sizeof(float));
            out += n * 2;
            start += n;
            frames -= n;
            continue;
        }
        const qint64 index = start / kChunk;
        const int offset = int(start % kChunk), n = std::min(frames, kChunk - offset);
        std::memcpy(out, chunk(index)->data() + size_t(offset) * 2, size_t(n) * 2 * sizeof(float));
        out += n * 2;
        start += n;
        frames -= n;
    }
}

} // namespace cutora
