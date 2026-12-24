#include "proxy.h"
#include "cache.h"
#include "videoreader.h"
#include <QDir>
#include <QFile>
#include <QThread>
#include <cmath>

namespace cutora {

static constexpr int kShortSide = 720;
static constexpr int kGop = 12; // short, so that scrubbing is immediate

bool needsProxy(const Media &m)
{
    if (m.kind != MediaKind::Video || m.hasAlpha || m.duration < kSecond / 2)
        return false;
    const double px = double(m.width) * m.height, hd = 1920. * 1088;
    return px > hd || px * m.fps > hd * 61 || (px > 1280. * 736 && m.codec != "h264");
}

QString proxyPath(const QString &original) { return cache::dir("proxies") + '/' + cache::key(original) + ".mp4"; }

namespace {
struct Output {
    AVFormatContext *fmt = nullptr;
    ~Output()
    {
        if (fmt) {
            avio_closep(&fmt->pb);
            avformat_free_context(fmt);
        }
    }
};

ff::Codec openEncoder(QSize size, double fps, const Picture &like)
{
    struct { const char *name; AVPixelFormat format; } const candidates[] = {
        {"h264_nvenc", AV_PIX_FMT_NV12}, {"h264_qsv", AV_PIX_FMT_NV12}, {"h264_amf", AV_PIX_FMT_NV12}, {"h264_videotoolbox", AV_PIX_FMT_NV12},
        {"h264_mediacodec", AV_PIX_FMT_NV12}, {"libopenh264", AV_PIX_FMT_YUV420P}, {"h264_mf", AV_PIX_FMT_NV12}};
    for (const auto &k : candidates) {
        const AVCodec *enc = avcodec_find_encoder_by_name(k.name);
        if (!enc)
            continue;
        ff::Codec c(avcodec_alloc_context3(enc));
        c->width = size.width();
        c->height = size.height();
        c->pix_fmt = k.format;
        c->time_base = {1, 90000}; // keeps the moments of files with a varying frame rate
        c->framerate = av_d2q(fps, 60000);
        c->sample_aspect_ratio = {1, 1};
        c->gop_size = kGop;
        c->max_b_frames = 0;
        c->bit_rate = qint64(5e6 * std::pow(std::max(fps, 1.) / 30, 0.6));
        c->rc_max_rate = c->bit_rate * 2;
        c->rc_buffer_size = int(c->bit_rate * 2);
        c->colorspace = like.matrix == 2 ? AVCOL_SPC_BT2020_NCL : like.matrix == 1 ? AVCOL_SPC_BT709 : AVCOL_SPC_SMPTE170M;
        c->color_primaries = like.matrix == 2 ? AVCOL_PRI_BT2020 : like.matrix == 1 ? AVCOL_PRI_BT709 : AVCOL_PRI_SMPTE170M;
        c->color_trc = like.transfer == Picture::Transfer::Pq ? AVCOL_TRC_SMPTE2084 : like.transfer == Picture::Transfer::Hlg ? AVCOL_TRC_ARIB_STD_B67 : AVCOL_TRC_BT709;
        c->color_range = AVCOL_RANGE_MPEG;
        c->thread_count = 2;
        c->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        AVDictionary *o = nullptr;
        if (QByteArray(k.name) == "h264_qsv")
            av_dict_set(&o, "preset", "veryfast", 0);
        else if (QByteArray(k.name) == "h264_nvenc")
            av_dict_set(&o, "preset", "p2", 0);
        const int level = av_log_get_level();
        av_log_set_level(AV_LOG_QUIET);
        const int r = avcodec_open2(c.get(), enc, &o);
        av_log_set_level(level);
        av_dict_free(&o);
        if (r >= 0)
            return c;
    }
    return nullptr;
}
} // namespace

bool makeProxy(const QString &original, const QString &to, const ProxyJob &job, QString *error)
{
    const auto fail = [&](const QString &m) {
        if (error)
            *error = m;
        return false;
    };
    VideoReader::Options ro;
    ro.threads = 3;
    const auto reader = VideoReader::open(original, ro, error);
    if (!reader)
        return false;
    Ticks at = 0;
    PicturePtr p = reader->next(&at);
    if (!p)
        return fail(QStringLiteral("The video cannot be read."));

    const double k = std::min(1., double(kShortSide) / std::min(p->width, p->height));
    const QSize size(std::max(2, int(std::lround(p->width * k / 2)) * 2), std::max(2, int(std::lround(p->height * k / 2)) * 2));
    ff::Codec enc = openEncoder(size, reader->fps(), *p);
    if (!enc)
        return fail(QStringLiteral("No video encoder is available."));

    const QString temp = to + QStringLiteral(".part");
    struct Cleanup {
        QString path;
        ~Cleanup() { QFile::remove(path); }
    } cleanup{temp};
    {
        Output out;
        avformat_alloc_output_context2(&out.fmt, nullptr, "mp4", nullptr);
        AVStream *s = avformat_new_stream(out.fmt, nullptr);
        avcodec_parameters_from_context(s->codecpar, enc.get());
        s->time_base = enc->time_base;
        s->avg_frame_rate = enc->framerate;
        if (p->rotation) {
            auto *sd = av_packet_side_data_new(&s->codecpar->coded_side_data, &s->codecpar->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX, 9 * sizeof(int32_t), 0);
            if (sd)
                av_display_rotation_set(reinterpret_cast<int32_t *>(sd->data), p->rotation);
        }
        int r = avio_open(&out.fmt->pb, temp.toUtf8().constData(), AVIO_FLAG_WRITE);
        if (r >= 0)
            r = avformat_write_header(out.fmt, nullptr);
        if (r < 0)
            return fail(ff::errorText(r));

        ff::Frame f(av_frame_alloc());
        ff::Packet pkt(av_packet_alloc());
        ff::Sws sws;
        const auto send = [&](AVFrame *frame) {
            int e = avcodec_send_frame(enc.get(), frame);
            while (e >= 0 && (e = avcodec_receive_packet(enc.get(), pkt.get())) >= 0) {
                av_packet_rescale_ts(pkt.get(), enc->time_base, s->time_base);
                pkt->stream_index = 0;
                e = av_interleaved_write_frame(out.fmt, pkt.get());
            }
            return e == AVERROR(EAGAIN) || e == AVERROR_EOF ? 0 : e;
        };
        const double total = std::max(1., double(reader->duration()));
        int64_t last = -1;
        for (int n = 0; p; p = reader->next(&at), ++n) {
            while (job.hold && job.hold() && !(job.cancel && *job.cancel))
                QThread::msleep(50);
            if (job.cancel && *job.cancel)
                return false;
            // The first picture also stands for whatever comes before it.
            const int64_t pts = n == 0 ? 0 : av_rescale_q(at, ff::kTickBase, enc->time_base);
            if (pts <= last)
                continue;
            last = pts;
            const AVPixelFormat src = pixelFormat(*p);
            sws.reset(sws_getCachedContext(sws.release(), p->width, p->height, src, size.width(), size.height(), enc->pix_fmt, SWS_AREA, nullptr, nullptr, nullptr));
            av_frame_unref(f.get());
            f->format = enc->pix_fmt;
            f->width = size.width();
            f->height = size.height();
            if (!sws || (r = av_frame_get_buffer(f.get(), 0)) < 0)
                return fail(QStringLiteral("Not enough memory."));
            const int *coeff = sws_getCoefficients(p->matrix == 2 ? SWS_CS_BT2020 : p->matrix == 1 ? SWS_CS_ITU709 : SWS_CS_ITU601);
            sws_setColorspaceDetails(sws.get(), coeff, p->fullRange, coeff, 0, 0, 1 << 16, 1 << 16);
            sws_scale(sws.get(), p->data, p->stride, 0, p->height, f->data, f->linesize);
            f->pts = pts;
            f->colorspace = enc->colorspace;
            f->color_primaries = enc->color_primaries;
            f->color_trc = enc->color_trc;
            f->color_range = enc->color_range;
            if ((r = send(f.get())) < 0)
                return fail(ff::errorText(r));
            if (job.progress && n % 15 == 0)
                job.progress(std::min(1., double(at) / total));
        }
        if ((r = send(nullptr)) < 0 || (r = av_write_trailer(out.fmt)) < 0)
            return fail(ff::errorText(r));
    }
    QFile::remove(to);
    if (!QFile::rename(temp, to))
        return fail(QStringLiteral("The preview copy cannot be saved."));
    return true;
}

} // namespace cutora
