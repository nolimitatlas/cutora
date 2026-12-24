#include "exporter.h"
#include "../audio/mixer.h"
#include "../media/worker.h"
#include "../render/compositor.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QStorageInfo>
#include <condition_variable>
#include <deque>
#include <mutex>

namespace cutora {

const QList<ExportFormat> &exportFormats()
{
    static const QList<ExportFormat> f{
        {"mp4", "MP4", "mp4", {"h264", "hevc", "av1"}, {"aac", "none"}},
        {"mov", "MOV", "mov", {"h264", "hevc", "prores"}, {"aac", "pcm", "none"}, true},
        {"webm", "WebM", "webm", {"vp9", "av1"}, {"opus", "none"}, true},
        {"mp3", "MP3 (audio only)", "mp3", {"none"}, {"mp3"}},
        {"m4a", "M4A (audio only)", "m4a", {"none"}, {"aac"}},
        {"wav", "WAV (audio only)", "wav", {"none"}, {"pcm"}},
        {"flac", "FLAC (audio only)", "flac", {"none"}, {"flac"}},
    };
    return f;
}

qint64 suggestedBitrate(QSize size, double fps, const QString &codec)
{
    // About 8 Mbit/s for 1080p30 H.264; larger pictures and higher rates compress better.
    const double px = double(size.width()) * size.height() / (1920. * 1080.);
    double mbit = 8 * std::pow(px, 0.8) * std::pow(std::max(fps, 1.0) / 30, 0.6);
    if (codec == "hevc" || codec == "vp9")
        mbit *= 0.65;
    else if (codec == "av1")
        mbit *= 0.55;
    else if (codec == "prores")
        mbit = 220 * px * fps / 30;
    return qint64(mbit * 1e6);
}

qint64 estimateBytes(const ExportSettings &s, Ticks duration)
{
    const double secs = toSeconds(duration);
    const double v = s.video == "none" ? 0 : double(s.videoBitrate > 0 && s.video != "prores" ? s.videoBitrate : suggestedBitrate(s.size, s.fps.fps(), s.video));
    const double a = s.audio == "none" ? 0 : s.audio == "pcm" ? 1'536'000 : s.audio == "flac" ? 900'000 : s.audioBitrate;
    return qint64(secs * (v + a) / 8 * 1.01);
}

namespace {

// Hands work from one thread to the next without letting it pile up in memory.
template<class T> class Pipe {
public:
    explicit Pipe(size_t limit) : m_limit(limit) {}
    bool push(T v)
    {
        std::unique_lock l(m_mutex);
        m_changed.wait(l, [&] { return m_closed || m_items.size() < m_limit; });
        if (m_closed)
            return false;
        m_items.push_back(std::move(v));
        m_changed.notify_all();
        return true;
    }
    bool pop(T &v)
    {
        std::unique_lock l(m_mutex);
        m_changed.wait(l, [&] { return m_closed || m_done || !m_items.empty(); });
        if (m_closed || m_items.empty())
            return false;
        v = std::move(m_items.front());
        m_items.pop_front();
        m_changed.notify_all();
        return true;
    }
    void finish() { set(m_done); }  // no more input; the rest is still delivered
    void close() { set(m_closed); } // stop now

private:
    void set(bool &flag)
    {
        std::lock_guard l(m_mutex);
        flag = true;
        m_changed.notify_all();
    }
    std::mutex m_mutex;
    std::condition_variable m_changed;
    std::deque<T> m_items;
    size_t m_limit;
    bool m_done = false, m_closed = false;
};

struct Stream {
    ff::Codec codec;
    AVStream *stream = nullptr;
};

struct Candidate {
    const char *name;
    AVPixelFormat format;
    bool hardware;
};

QList<Candidate> videoCandidates(const ExportSettings &s)
{
    if (s.video == "h264")
        return {{"h264_nvenc", AV_PIX_FMT_NV12, true}, {"h264_qsv", AV_PIX_FMT_NV12, true}, {"h264_amf", AV_PIX_FMT_NV12, true},
                {"h264_videotoolbox", AV_PIX_FMT_NV12, true}, {"h264_mediacodec", AV_PIX_FMT_NV12, true}, {"h264_mf", AV_PIX_FMT_NV12, true},
                {"libopenh264", AV_PIX_FMT_YUV420P, false}, {"h264_mf", AV_PIX_FMT_NV12, false}};
    if (s.video == "hevc")
        return {{"hevc_nvenc", AV_PIX_FMT_NV12, true}, {"hevc_qsv", AV_PIX_FMT_NV12, true}, {"hevc_amf", AV_PIX_FMT_NV12, true},
                {"hevc_videotoolbox", AV_PIX_FMT_NV12, true}, {"hevc_mediacodec", AV_PIX_FMT_NV12, true}, {"hevc_mf", AV_PIX_FMT_NV12, true}, {"hevc_mf", AV_PIX_FMT_NV12, false}};
    if (s.video == "av1")
        return {{"av1_nvenc", AV_PIX_FMT_NV12, true}, {"av1_qsv", AV_PIX_FMT_NV12, true}, {"av1_amf", AV_PIX_FMT_NV12, true}, {"libsvtav1", AV_PIX_FMT_YUV420P, false}};
    if (s.video == "vp9")
        return {{"libvpx-vp9", s.transparent ? AV_PIX_FMT_YUVA420P : AV_PIX_FMT_YUV420P, false}};
    if (s.video == "prores")
        return {{"prores_ks", s.transparent ? AV_PIX_FMT_YUVA444P10LE : AV_PIX_FMT_YUV422P10LE, false}};
    return {};
}

bool openVideo(Stream &out, AVFormatContext *fmt, const ExportSettings &s, QString *error)
{
    const int threads = std::max(2, QThread::idealThreadCount() - 2);
    for (const Candidate &k : videoCandidates(s)) {
        if (k.hardware && !s.hardware)
            continue;
        const AVCodec *enc = avcodec_find_encoder_by_name(k.name);
        if (!enc)
            continue;
        ff::Codec c(avcodec_alloc_context3(enc));
        c->width = s.size.width();
        c->height = s.size.height();
        c->pix_fmt = k.format;
        c->time_base = {s.fps.den, s.fps.num};
        c->framerate = {s.fps.num, s.fps.den};
        c->sample_aspect_ratio = {1, 1};
        c->gop_size = int(std::lround(s.fps.fps() * 2));
        c->bit_rate = s.videoBitrate > 0 ? s.videoBitrate : suggestedBitrate(s.size, s.fps.fps(), s.video);
        c->rc_max_rate = c->bit_rate * 3 / 2;
        c->rc_buffer_size = int(std::min<qint64>(c->bit_rate * 2, INT_MAX));
        c->colorspace = AVCOL_SPC_BT709;
        c->color_primaries = AVCOL_PRI_BT709;
        c->color_trc = AVCOL_TRC_BT709;
        c->color_range = AVCOL_RANGE_MPEG;
        c->thread_count = threads;
        if (fmt->oformat->flags & AVFMT_GLOBALHEADER)
            c->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        if (s.video == "hevc")
            c->codec_tag = MKTAG('h', 'v', 'c', '1'); // Apple players insist on it
        AVDictionary *o = nullptr;
        const QByteArray name = k.name;
        if (name.endsWith("_nvenc")) {
            av_dict_set(&o, "preset", "p4", 0);
            av_dict_set(&o, "rc", "vbr", 0);
            c->max_b_frames = 2;
        } else if (name.endsWith("_qsv")) {
            av_dict_set(&o, "preset", "medium", 0);
        } else if (name.endsWith("_mf")) {
            av_dict_set(&o, "hw_encoding", k.hardware ? "1" : "0", 0);
            av_dict_set(&o, "rate_control", "pc_vbr", 0);
        } else if (name == "libvpx-vp9") {
            av_dict_set(&o, "deadline", "good", 0);
            av_dict_set(&o, "cpu-used", "5", 0);
            av_dict_set(&o, "row-mt", "1", 0);
            av_dict_set(&o, "tile-columns", "2", 0);
            if (s.transparent)
                av_dict_set(&o, "auto-alt-ref", "0", 0);
        } else if (name == "libsvtav1") {
            av_dict_set(&o, "preset", "9", 0);
            c->rc_max_rate = 0;
            c->rc_buffer_size = 0;
        } else if (name == "prores_ks") {
            c->bit_rate = c->rc_max_rate = 0;
            c->rc_buffer_size = 0;
            av_dict_set(&o, "profile", s.transparent ? "4444" : "hq", 0);
        } else if (name == "libopenh264") {
            av_dict_set(&o, "profile", "high", 0);
            av_dict_set(&o, "allow_skip_frames", "0", 0);
        }
        // Trying is the only dependable test: a driver can be present yet refuse this size.
        const int level = av_log_get_level();
        av_log_set_level(AV_LOG_QUIET);
        const int r = avcodec_open2(c.get(), enc, &o);
        av_log_set_level(level);
        av_dict_free(&o);
        if (r < 0)
            continue;
        out.codec = std::move(c);
        out.stream = avformat_new_stream(fmt, nullptr);
        avcodec_parameters_from_context(out.stream->codecpar, out.codec.get());
        out.stream->time_base = out.codec->time_base;
        out.stream->avg_frame_rate = out.codec->framerate;
        if (s.transparent && s.video == "vp9")
            av_dict_set(&out.stream->metadata, "alpha_mode", "1", 0);
        return true;
    }
    *error = QStringLiteral("No encoder on this computer accepts %1 at %2 × %3. Try H.264 or a smaller size.").arg(s.video.toUpper()).arg(s.size.width()).arg(s.size.height());
    return false;
}

bool openAudio(Stream &out, AVFormatContext *fmt, const ExportSettings &s, QString *error)
{
    const char *name = s.audio == "aac" ? "aac" : s.audio == "opus" ? "libopus" : s.audio == "mp3" ? "libmp3lame" : s.audio == "flac" ? "flac" : "pcm_s16le";
    const AVCodec *enc = avcodec_find_encoder_by_name(name);
    if (enc) {
        ff::Codec c(avcodec_alloc_context3(enc));
        c->sample_rate = kSampleRate;
        c->ch_layout = AV_CHANNEL_LAYOUT_STEREO;
        c->sample_fmt = s.audio == "aac" || s.audio == "mp3" ? AV_SAMPLE_FMT_FLTP : s.audio == "opus" ? AV_SAMPLE_FMT_FLT : AV_SAMPLE_FMT_S16;
        c->bit_rate = s.audioBitrate;
        c->time_base = {1, kSampleRate};
        if (fmt->oformat->flags & AVFMT_GLOBALHEADER)
            c->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        if (avcodec_open2(c.get(), enc, nullptr) >= 0) {
            out.codec = std::move(c);
            out.stream = avformat_new_stream(fmt, nullptr);
            avcodec_parameters_from_context(out.stream->codecpar, out.codec.get());
            out.stream->time_base = {1, kSampleRate};
            return true;
        }
    }
    *error = QStringLiteral("The audio encoder for %1 could not be started.").arg(s.audio.toUpper());
    return false;
}

struct Output {
    AVFormatContext *fmt = nullptr;
    ~Output()
    {
        if (fmt) {
            if (fmt->pb)
                avio_closep(&fmt->pb);
            avformat_free_context(fmt);
        }
    }
};

// Sends a frame (or null to flush) and writes whatever comes out.
int encode(AVFormatContext *fmt, Stream &s, const AVFrame *frame)
{
    int r = avcodec_send_frame(s.codec.get(), frame);
    if (r < 0 && r != AVERROR_EOF)
        return r;
    ff::Packet pkt(av_packet_alloc());
    while ((r = avcodec_receive_packet(s.codec.get(), pkt.get())) >= 0) {
        av_packet_rescale_ts(pkt.get(), s.codec->time_base, s.stream->time_base);
        if (pkt->duration == 0 && s.codec->codec_type == AVMEDIA_TYPE_VIDEO)
            pkt->duration = av_rescale_q(1, av_inv_q(s.codec->framerate), s.stream->time_base);
        pkt->stream_index = s.stream->index;
        if ((r = av_interleaved_write_frame(fmt, pkt.get())) < 0)
            return r;
    }
    return r == AVERROR(EAGAIN) || r == AVERROR_EOF ? 0 : r;
}

void fillAudioFrame(AVFrame *f, const float *x, int n)
{
    if (f->format == AV_SAMPLE_FMT_FLTP) {
        auto *l = reinterpret_cast<float *>(f->data[0]), *r = reinterpret_cast<float *>(f->data[1]);
        for (int i = 0; i < n; ++i) {
            l[i] = x[i * 2];
            r[i] = x[i * 2 + 1];
        }
    } else if (f->format == AV_SAMPLE_FMT_FLT) {
        std::copy_n(x, n * 2, reinterpret_cast<float *>(f->data[0]));
    } else {
        auto *d = reinterpret_cast<int16_t *>(f->data[0]);
        for (int i = 0; i < n * 2; ++i)
            d[i] = int16_t(std::lround(std::clamp(x[i], -1.f, 1.f) * 32767.f));
    }
}

QString describe(int code)
{
    if (code == AVERROR(ENOSPC))
        return QStringLiteral("The disk is full.");
    if (code == AVERROR(EACCES) || code == AVERROR(EPERM))
        return QStringLiteral("Cutora may not write to this folder.");
    return QStringLiteral("The file could not be written (%1).").arg(ff::errorText(code));
}

} // namespace

ExportResult exportProject(const Project &project, ExportSettings s, const std::function<void(double)> &progress, const std::atomic_bool *cancel)
{
    ExportResult result;
    QElapsedTimer clock;
    clock.start();
    const auto fail = [&](const QString &m) {
        result.ok = false;
        result.error = m;
        return result;
    };

    const Ticks from = std::max<Ticks>(0, s.from), to = s.to > 0 ? std::min(s.to, project.duration()) : project.duration();
    if (to <= from)
        return fail(QStringLiteral("There is nothing on the timeline to export."));
    for (const Track &t : project.tracks)
        for (const Clip &c : t.clips)
            if (const Media *m = project.mediaById(c.mediaId); m && !t.hidden && c.end() > from && c.start < to && !QFileInfo::exists(m->path))
                return fail(QStringLiteral("%1 is missing. Relink it before exporting.").arg(m->name));
    s.size = {s.size.width() & ~1, s.size.height() & ~1}; // 4:2:0 needs even sizes
    if (s.video != "none" && s.size.isEmpty())
        return fail(QStringLiteral("The picture size is not valid."));
    const QFileInfo target(s.path);
    // Originals are never overwritten, whatever the user agreed to.
    for (const Media &m : project.media)
        if (QFileInfo(m.path) == target)
            return fail(QStringLiteral("%1 is used in this project. Choose another name.").arg(target.fileName()));
    if (!target.dir().exists())
        return fail(QStringLiteral("The folder %1 does not exist.").arg(target.dir().path()));
    const QStorageInfo disk(target.dir());
    const qint64 need = estimateBytes(s, to - from);
    if (disk.isValid() && disk.bytesAvailable() < need + (50 << 20))
        return fail(QStringLiteral("Not enough space: about %1 MB needed, %2 MB free.").arg(need >> 20).arg(disk.bytesAvailable() >> 20));

    // An existing file is only replaced once the new one is complete.
    const QString temp = target.dir().filePath(QStringLiteral(".") + target.completeBaseName() + QStringLiteral(".part.") + target.suffix());
    struct Cleanup {
        QString path;
        ~Cleanup() { QFile::remove(path); }
    } cleanup{temp};

    Output out;
    Stream video, audio;
    QString error;
    avformat_alloc_output_context2(&out.fmt, nullptr, target.suffix() == "m4a" ? "ipod" : nullptr, temp.toUtf8().constData());
    if (!out.fmt)
        return fail(QStringLiteral("The file type .%1 is not supported.").arg(target.suffix()));
    if (s.video != "none" && !openVideo(video, out.fmt, s, &error))
        return fail(error);
    if (s.audio != "none" && !openAudio(audio, out.fmt, s, &error))
        return fail(error);
    if (!video.codec && !audio.codec)
        return fail(QStringLiteral("Choose video, audio or both."));
    result.encoder = QString::fromLatin1(video.codec ? video.codec->codec->name : audio.codec->codec->name);
    int r = avio_open(&out.fmt->pb, temp.toUtf8().constData(), AVIO_FLAG_WRITE);
    if (r < 0)
        return fail(describe(r));
    AVDictionary *mux = nullptr;
    av_dict_set(&mux, "movflags", "+faststart", 0); // playback can start while downloading
    r = avformat_write_header(out.fmt, &mux);
    av_dict_free(&mux);
    if (r < 0)
        return fail(describe(r));

    const qint64 frames = video.codec ? std::max<qint64>(1, s.fps.indexAt(to - from + s.fps.frame() / 2)) : 0;
    const qint64 samples = audio.codec ? (to - from) / kTicksPerSample : 0;

    Pipe<ScenePtr> scenes(3);
    Pipe<QByteArray> pictures(3);
    Pipe<std::vector<float>> sound(8);
    const auto stopAll = [&] { scenes.close(); pictures.close(); sound.close(); };
    std::mutex errorLock;
    const auto abort = [&](const QString &m) {
        std::lock_guard l(errorLock);
        if (error.isEmpty())
            error = m;
        stopAll();
    };
    const auto cancelled = [&] { return cancel && *cancel; };

    Worker builder("scenes", [&] {
        SceneBuilder b;
        SceneBuilder::Options o;
        o.measure = true;
        o.textScale = double(s.size.height()) / project.height;
        for (qint64 i = 0; i < frames; ++i) {
            const ScenePtr scene = b.build(project, from + s.fps.at(i), o);
            if (!scene->missing.isEmpty())
                return abort(QStringLiteral("%1 cannot be read.").arg(QFileInfo(scene->missing.first()).fileName()));
            if (!scenes.push(scene))
                return;
        }
        scenes.finish();
    });
    const int block = audio.codec ? (audio.codec->frame_size > 0 ? audio.codec->frame_size : 1024) : 1024;
    Worker mixer("sound", [&] {
        AudioMixer m;
        const qint64 first = from / kTicksPerSample;
        for (qint64 i = 0; i < samples; i += block) {
            std::vector<float> x(size_t(std::min<qint64>(block, samples - i)) * 2);
            m.render(project, first + i, int(x.size() / 2), x.data());
            if (cancelled())
                return stopAll();
            if (!sound.push(std::move(x)))
                return;
        }
        sound.finish();
    });
    Worker encoder("encoder", [&] {
        ff::Frame vf(av_frame_alloc()), af(av_frame_alloc()), src(av_frame_alloc());
        ff::Sws sws;
        if (video.codec) {
            vf->format = video.codec->pix_fmt;
            vf->width = s.size.width();
            vf->height = s.size.height();
            vf->colorspace = AVCOL_SPC_BT709;
            vf->color_range = AVCOL_RANGE_MPEG;
            sws.reset(sws_alloc_context());
            av_opt_set_int(sws.get(), "srcw", vf->width, 0);
            av_opt_set_int(sws.get(), "srch", vf->height, 0);
            av_opt_set_int(sws.get(), "src_format", AV_PIX_FMT_RGBA, 0);
            av_opt_set_int(sws.get(), "dstw", vf->width, 0);
            av_opt_set_int(sws.get(), "dsth", vf->height, 0);
            av_opt_set_int(sws.get(), "dst_format", vf->format, 0);
            av_opt_set_int(sws.get(), "sws_flags", SWS_BILINEAR | SWS_ACCURATE_RND, 0);
            av_opt_set_int(sws.get(), "threads", 3, 0);
            const int *k = sws_getCoefficients(SWS_CS_ITU709);
            sws_setColorspaceDetails(sws.get(), k, 1, k, 0, 0, 1 << 16, 1 << 16);
            if (sws_init_context(sws.get(), nullptr, nullptr) < 0)
                return abort(QStringLiteral("The picture format could not be converted."));
        }
        qint64 vi = 0, ai = 0;
        const auto more = [&] { return vi < frames || ai < samples; };
        while (more()) {
            // Keep both streams level so the muxer never has to buffer much.
            const bool doVideo = vi < frames && (ai >= samples || s.fps.at(vi) <= ai * kTicksPerSample);
            int e = 0;
            if (doVideo) {
                QByteArray px;
                if (!pictures.pop(px))
                    return;
                av_frame_unref(src.get());
                src->format = AV_PIX_FMT_RGBA;
                src->width = vf->width;
                src->height = vf->height;
                src->data[0] = reinterpret_cast<uint8_t *>(px.data());
                src->linesize[0] = vf->width * 4;
                src->buf[0] = av_buffer_create(src->data[0], size_t(px.size()), [](void *, uint8_t *) {}, nullptr, AV_BUFFER_FLAG_READONLY);
                // Encoders may hold on to earlier frames; a fresh buffer is taken if so.
                if (!vf->buf[0])
                    e = av_frame_get_buffer(vf.get(), 0);
                if (e >= 0)
                    e = av_frame_make_writable(vf.get());
                if (e >= 0)
                    e = sws_scale_frame(sws.get(), vf.get(), src.get());
                vf->pts = vi;
                vf->duration = 1;
                if (e >= 0)
                    e = encode(out.fmt, video, vf.get());
                ++vi;
                if (progress && (vi % 4 == 0 || vi == frames))
                    progress(double(vi) / double(frames));
            } else {
                std::vector<float> x;
                if (!sound.pop(x))
                    return;
                const int n = int(x.size() / 2);
                av_frame_unref(af.get());
                af->format = audio.codec->sample_fmt;
                af->sample_rate = kSampleRate;
                af->ch_layout = AV_CHANNEL_LAYOUT_STEREO;
                af->nb_samples = n;
                e = av_frame_get_buffer(af.get(), 0);
                if (e >= 0) {
                    fillAudioFrame(af.get(), x.data(), n);
                    af->pts = ai;
                    e = encode(out.fmt, audio, af.get());
                }
                ai += n;
                if (progress && !video.codec && (ai / n) % 50 == 0)
                    progress(double(ai) / double(samples));
            }
            if (e < 0)
                return abort(describe(e));
        }
        for (Stream *st : {&video, &audio})
            if (st->codec)
                if (const int e = encode(out.fmt, *st, nullptr); e < 0)
                    return abort(describe(e));
    });

    // This thread owns the GPU.
    if (video.codec) {
        QString gpuError;
        auto gpu = OffscreenRenderer::create(&gpuError);
        if (!gpu)
            abort(gpuError);
        ScenePtr scene;
        while (gpu && scenes.pop(scene)) {
            QByteArray px = gpu->render(*scene, s.size, s.transparent);
            if (px.isEmpty()) { // the driver was reset; one fresh start usually helps
                gpu = OffscreenRenderer::create();
                px = gpu ? gpu->render(*scene, s.size, s.transparent) : QByteArray();
            }
            if (px.isEmpty()) {
                abort(QStringLiteral("The graphics driver stopped responding."));
                break;
            }
            if (!pictures.push(px))
                break;
            if (cancelled()) {
                stopAll();
                break;
            }
        }
        pictures.finish();
    }
    encoder.join();
    if (cancelled())
        stopAll();
    builder.join();
    mixer.join();

    if (cancelled()) {
        result.cancelled = true;
        return result;
    }
    if (!error.isEmpty())
        return fail(error);
    if ((r = av_write_trailer(out.fmt)) < 0)
        return fail(describe(r));
    if ((r = avio_closep(&out.fmt->pb)) < 0)
        return fail(describe(r));
    if (QFile::exists(s.path) && !QFile::remove(s.path))
        return fail(QStringLiteral("%1 is in use by another program and cannot be replaced.").arg(target.fileName()));
    if (!QFile::rename(temp, s.path))
        return fail(QStringLiteral("The finished file could not be moved into place."));
    result.ok = true;
    result.bytes = QFileInfo(s.path).size();
    result.seconds = clock.elapsed() / 1000.0;
    return result;
}

} // namespace cutora
