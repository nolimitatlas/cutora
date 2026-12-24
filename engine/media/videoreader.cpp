#include "videoreader.h"
#include <QElapsedTimer>
#include <QThread>
#include <algorithm>

namespace cutora {

static constexpr qint64 kHistoryBytes = 128ll << 20;
static constexpr Ticks kSeekAhead = kSecond * 3 / 2; // decode through shorter gaps

VideoReader::~VideoReader() = default;

std::unique_ptr<VideoReader> VideoReader::open(const QString &path, const Options &o, QString *error)
{
    std::unique_ptr<VideoReader> r(new VideoReader);
    r->m_options = o;
    r->m_fmt = ff::openInput(path, error);
    if (!r->m_fmt)
        return nullptr;
    r->m_stream = av_find_best_stream(r->m_fmt.get(), AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (r->m_stream < 0) {
        if (error)
            *error = QStringLiteral("There is no video in %1.").arg(path);
        return nullptr;
    }
    for (unsigned i = 0; i < r->m_fmt->nb_streams; ++i)
        if (int(i) != r->m_stream)
            r->m_fmt->streams[i]->discard = AVDISCARD_ALL;
    r->m_rotation = ff::displayRotation(r->m_fmt->streams[r->m_stream]);
    if (r->m_fmt->start_time != AV_NOPTS_VALUE)
        r->m_origin = av_rescale_q(r->m_fmt->start_time, AVRational{1, AV_TIME_BASE}, ff::kTickBase);
    r->m_packet.reset(av_packet_alloc());

    // Copying frames back from the GPU costs time, so hardware decoding only
    // pays off for formats that are heavy on the processor.
    const AVCodecParameters *par = r->m_fmt->streams[r->m_stream]->codecpar;
    const bool heavy = par->height * par->width > 1920 * 1088 || (par->codec_id != AV_CODEC_ID_H264 && par->height * par->width >= 1280 * 720);
    if (o.hardware && heavy && !o.keyframesOnly && r->openCodec(true, nullptr))
        return r;
    if (!r->openCodec(false, error))
        return nullptr;
    return r;
}

AVPixelFormat VideoReader::pickFormat(AVCodecContext *c, const AVPixelFormat *list)
{
    auto *self = static_cast<VideoReader *>(c->opaque);
    for (const AVPixelFormat *p = list; *p != AV_PIX_FMT_NONE; ++p)
        if (*p == self->m_hwFormat)
            return *p;
    self->m_hwFormat = AV_PIX_FMT_NONE; // this stream is not supported after all
    return avcodec_default_get_format(c, list);
}

bool VideoReader::openCodec(bool hardware, QString *error)
{
    const AVStream *s = m_fmt->streams[m_stream];
    const AVCodec *dec = nullptr;
    const AVDictionaryEntry *am = av_dict_get(s->metadata, "alpha_mode", nullptr, 0);
    if (am && am->value[0] == '1') { // the built-in VP8/VP9 decoders drop alpha
        dec = avcodec_find_decoder_by_name(s->codecpar->codec_id == AV_CODEC_ID_VP8 ? "libvpx" : "libvpx-vp9");
        if (dec && hardware)
            return false;
    }
    if (!dec)
        dec = avcodec_find_decoder(s->codecpar->codec_id);
    if (!dec) {
        if (error)
            *error = QStringLiteral("The video format %1 is not supported.").arg(QLatin1String(avcodec_get_name(s->codecpar->codec_id)));
        return false;
    }
    if (hardware) {
#if defined(Q_OS_WIN)
        constexpr AVHWDeviceType type = AV_HWDEVICE_TYPE_D3D11VA;
#elif defined(Q_OS_ANDROID)
        constexpr AVHWDeviceType type = AV_HWDEVICE_TYPE_MEDIACODEC;
#elif defined(Q_OS_DARWIN)
        constexpr AVHWDeviceType type = AV_HWDEVICE_TYPE_VIDEOTOOLBOX;
#else
        constexpr AVHWDeviceType type = AV_HWDEVICE_TYPE_VAAPI;
#endif
        m_hwFormat = AV_PIX_FMT_NONE;
        for (int i = 0; const AVCodecHWConfig *cfg = avcodec_get_hw_config(dec, i); ++i)
            if (cfg->device_type == type && (cfg->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX))
                m_hwFormat = cfg->pix_fmt;
        AVBufferRef *dev = nullptr;
        if (m_hwFormat == AV_PIX_FMT_NONE || av_hwdevice_ctx_create(&dev, type, nullptr, nullptr, 0) < 0) {
            m_hwFormat = AV_PIX_FMT_NONE;
            return false;
        }
        m_hw.reset(dev);
    } else {
        m_hwFormat = AV_PIX_FMT_NONE;
        m_hw.reset();
    }

    m_codec.reset(avcodec_alloc_context3(dec));
    avcodec_parameters_to_context(m_codec.get(), s->codecpar);
    m_codec->pkt_timebase = s->time_base;
    m_codec->opaque = this;
    if (hardware) {
        m_codec->hw_device_ctx = av_buffer_ref(m_hw.get());
        m_codec->get_format = &VideoReader::pickFormat;
        m_codec->extra_hw_frames = 4;
    } else {
        m_codec->thread_count = m_options.threads > 0 ? m_options.threads : std::clamp(QThread::idealThreadCount() - 2, 1, 8);
        m_codec->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
    }
    if (m_options.keyframesOnly)
        m_codec->skip_frame = AVDISCARD_NONKEY;
    const int r = avcodec_open2(m_codec.get(), dec, nullptr);
    if (r < 0 && error)
        *error = QStringLiteral("The video decoder could not be started (%1).").arg(ff::errorText(r));
    return r >= 0;
}

VideoReader::Timed VideoReader::decodeNext()
{
    const AVStream *s = m_fmt->streams[m_stream];
    std::shared_ptr<AVFrame> f(av_frame_alloc(), [](AVFrame *p) { av_frame_free(&p); });
    for (;;) {
        int r = avcodec_receive_frame(m_codec.get(), f.get());
        if (r == 0) {
            const int64_t pts = f->best_effort_timestamp != AV_NOPTS_VALUE ? f->best_effort_timestamp : f->pts;
            Timed t;
            t.pts = pts == AV_NOPTS_VALUE ? (m_next ? m_next.pts + 1 : 0) : ff::toTicks(pts, s->time_base) - m_origin;
            t.frame = std::move(f);
            return t;
        }
        if (r == AVERROR_EOF)
            return {};
        if (r != AVERROR(EAGAIN))
            return {};
        // Damaged packets are skipped, as any player would.
        for (;;) {
            if (m_eof) {
                if (m_flushed)
                    return {};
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

bool VideoReader::seek(Ticks t)
{
    const AVStream *s = m_fmt->streams[m_stream];
    const int64_t ts = av_rescale_q(std::max<Ticks>(t, 0) + m_origin, ff::kTickBase, s->time_base);
    m_eof = m_flushed = false;
    int r = av_seek_frame(m_fmt.get(), m_stream, ts, AVSEEK_FLAG_BACKWARD);
    if (r < 0)
        r = avformat_seek_file(m_fmt.get(), -1, INT64_MIN, 0, INT64_MAX, 0);
    avcodec_flush_buffers(m_codec.get());
    m_cur = m_next = {};
    m_history.clear();
    return r >= 0;
}

Ticks VideoReader::keyframeBefore(Ticks t) const
{
    AVStream *s = m_fmt->streams[m_stream];
    const int64_t ts = av_rescale_q(t + m_origin, ff::kTickBase, s->time_base);
    if (!avformat_index_get_entry_from_timestamp(s, ts, AVSEEK_FLAG_ANY))
        return -1;
    const AVIndexEntry *e = avformat_index_get_entry_from_timestamp(s, ts, AVSEEK_FLAG_BACKWARD);
    return e ? ff::toTicks(e->timestamp, s->time_base) - m_origin : -1;
}

double VideoReader::fps() const
{
    const AVRational r = av_guess_frame_rate(m_fmt.get(), m_fmt->streams[m_stream], nullptr);
    return r.num > 0 && r.den > 0 ? av_q2d(r) : 30;
}

Ticks VideoReader::duration() const { return m_fmt->duration > 0 ? av_rescale_q(m_fmt->duration, AVRational{1, AV_TIME_BASE}, ff::kTickBase) : 0; }

PicturePtr VideoReader::next(Ticks *at)
{
    m_cur = decodeNext();
    if (!m_cur)
        return nullptr;
    *at = m_cur.pts;
    return convert(m_cur);
}

PicturePtr VideoReader::frameAt(Ticks t, bool backwards, int patience)
{
    QElapsedTimer clock;
    clock.start();
    const bool wasBehind = std::exchange(m_behind, false);

    // Container times are rounded (often to 1 ms), so a request for exactly the
    // start of a frame could otherwise land on the one before it.
    t += kSecond / 2000;

    if (backwards && !m_history.empty() && t >= m_history.front().pts && (!m_cur || t < m_cur.pts)) {
        for (auto it = m_history.rbegin(); it != m_history.rend(); ++it)
            if (it->pts <= t)
                return convert(*it);
    }
    // Seeking only helps if it lands beyond what is decoded already; otherwise it
    // would start the same stretch again.
    const auto worthGoingOn = [&] {
        if (!m_next || t < m_next.pts + kSecond / 4)
            return true;
        if (const Ticks key = keyframeBefore(t); key >= 0)
            return key <= m_next.pts;
        return t < m_cur.pts + kSeekAhead || (wasBehind && t < m_asked + kSecond / 2);
    };
    const bool reachable = m_cur && t >= m_cur.pts && worthGoingOn();
    m_asked = t;
    if (!reachable) {
        Ticks target = t;
        for (int attempt = 0; attempt < 4; ++attempt) {
            seek(target);
            m_cur = decodeNext();
            // Some files seek to just after the wanted keyframe.
            if (m_cur && m_cur.pts <= t)
                break;
            if (target <= 0)
                break;
            target = attempt == 2 ? 0 : target - kSecond * (1 << (2 * attempt));
        }
        if (!m_cur)
            return nullptr;
        m_next = decodeNext();
    }
    const auto budget = [&] { return size_t(std::clamp<qint64>(kHistoryBytes / std::max<qint64>(m_frameBytes, 1), 4, 90)); };
    if (!backwards)
        m_history.clear();
    const AVDiscard normal = m_options.keyframesOnly ? AVDISCARD_NONKEY : AVDISCARD_DEFAULT;
    while (m_next && t >= m_next.pts) {
        if (patience > 0 && !backwards) {
            if (clock.elapsed() > patience) {
                m_behind = true;
                break;
            }
            // Pictures no other picture depends on can be left out while hurrying.
            m_codec->skip_frame = t - m_next.pts > kSecond / 4 ? AVDISCARD_NONREF : normal;
        }
        if (backwards) {
            if (!m_frameBytes)
                m_frameBytes = av_image_get_buffer_size(m_hwFormat == AV_PIX_FMT_NONE ? AVPixelFormat(m_cur.frame->format) : AV_PIX_FMT_NV12, m_cur.frame->width, m_cur.frame->height, 1);
            if (usesHardware())
                convert(m_cur); // decoder surfaces are few; do not hold on to them
            m_history.push_back(m_cur);
            while (m_history.size() > budget())
                m_history.pop_front();
        }
        m_cur = m_next;
        m_next = decodeNext();
    }
    m_codec->skip_frame = normal;
    return convert(m_cur);
}

PicturePtr VideoReader::convert(Timed &t)
{
    if (t.picture)
        return t.picture;
    std::shared_ptr<AVFrame> f = t.frame;
    auto fresh = [] { return std::shared_ptr<AVFrame>(av_frame_alloc(), [](AVFrame *p) { av_frame_free(&p); }); };

    if (f->hw_frames_ctx) {
        auto cpu = fresh();
        if (av_hwframe_transfer_data(cpu.get(), f.get(), 0) < 0)
            return nullptr;
        av_frame_copy_props(cpu.get(), f.get());
        f = cpu;
    }

    auto p = std::make_shared<Picture>();
    const AVPixFmtDescriptor *d = av_pix_fmt_desc_get(AVPixelFormat(f->format));
    AVPixelFormat target = AVPixelFormat(f->format);
    switch (target) {
    case AV_PIX_FMT_YUV420P: case AV_PIX_FMT_YUVJ420P: case AV_PIX_FMT_NV12:
    case AV_PIX_FMT_P010LE: case AV_PIX_FMT_YUV420P10LE:
        break;
    default:
        target = d && ((d->flags & AV_PIX_FMT_FLAG_ALPHA) || (d->flags & AV_PIX_FMT_FLAG_RGB) || (d->flags & AV_PIX_FMT_FLAG_PAL)) ? AV_PIX_FMT_RGBA
            : d && d->comp[0].depth > 8 ? AV_PIX_FMT_YUV420P10LE : AV_PIX_FMT_YUV420P;
    }
    const bool jpegRange = f->color_range == AVCOL_RANGE_JPEG || f->format == AV_PIX_FMT_YUVJ420P;
    const int matrix = f->colorspace == AVCOL_SPC_BT2020_NCL || f->colorspace == AVCOL_SPC_BT2020_CL ? 2
        : f->colorspace == AVCOL_SPC_BT709 ? 1
        : f->colorspace == AVCOL_SPC_UNSPECIFIED ? (f->height >= 720 ? 1 : 0) : 0;
    if (target != f->format) {
        auto out = fresh();
        out->format = target;
        out->width = f->width;
        out->height = f->height;
        m_sws.reset(sws_getCachedContext(m_sws.release(), f->width, f->height, AVPixelFormat(f->format), f->width, f->height, target, SWS_BILINEAR, nullptr, nullptr, nullptr));
        if (!m_sws || av_frame_get_buffer(out.get(), 0) < 0)
            return nullptr;
        const int *coeff = sws_getCoefficients(matrix == 2 ? SWS_CS_BT2020 : matrix == 1 ? SWS_CS_ITU709 : SWS_CS_ITU601);
        sws_setColorspaceDetails(m_sws.get(), coeff, jpegRange, coeff, target == AV_PIX_FMT_RGBA || jpegRange, 0, 1 << 16, 1 << 16);
        sws_scale(m_sws.get(), f->data, f->linesize, 0, f->height, out->data, out->linesize);
        av_frame_copy_props(out.get(), f.get());
        f = out;
    }

    p->format = target == AV_PIX_FMT_RGBA ? Picture::Format::Rgba
        : target == AV_PIX_FMT_NV12 || target == AV_PIX_FMT_P010LE ? Picture::Format::Nv12 : Picture::Format::Yuv420;
    p->bytesPerSample = target == AV_PIX_FMT_P010LE || target == AV_PIX_FMT_YUV420P10LE ? 2 : 1;
    p->sampleScale = target == AV_PIX_FMT_YUV420P10LE ? 65535.f / 1023.f : target == AV_PIX_FMT_P010LE ? 65535.f / 65472.f : 1.f;
    p->width = f->width;
    p->height = f->height;
    p->rotation = m_rotation;
    p->matrix = matrix;
    p->fullRange = jpegRange || target == AV_PIX_FMT_RGBA;
    p->transfer = f->color_trc == AVCOL_TRC_SMPTE2084 ? Picture::Transfer::Pq : f->color_trc == AVCOL_TRC_ARIB_STD_B67 ? Picture::Transfer::Hlg : Picture::Transfer::Sdr;
    for (int i = 0; i < 3; ++i) {
        p->data[i] = f->data[i];
        p->stride[i] = f->linesize[i];
    }
    p->serial = Picture::nextSerial();
    p->owner = f;
    t.picture = p;
    if (usesHardware())
        t.frame = f; // release the decoder surface
    return p;
}

AVPixelFormat pixelFormat(const Picture &p)
{
    return p.format == Picture::Format::Rgba ? AV_PIX_FMT_RGBA
        : p.format == Picture::Format::Nv12 ? (p.bytesPerSample == 2 ? AV_PIX_FMT_P010LE : AV_PIX_FMT_NV12)
        : p.bytesPerSample == 2 ? AV_PIX_FMT_YUV420P10LE : AV_PIX_FMT_YUV420P;
}

} // namespace cutora
