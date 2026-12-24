#include "probe.h"
#include "ffmpeg.h"
#include "picture.h"
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <atomic>

namespace cutora {

namespace ff {

namespace {
int readFile(void *opaque, uint8_t *buf, int size)
{
    const qint64 n = static_cast<QFile *>(opaque)->read(reinterpret_cast<char *>(buf), size);
    return n > 0 ? int(n) : n == 0 ? AVERROR_EOF : AVERROR(EIO);
}
int64_t seekFile(void *opaque, int64_t offset, int whence)
{
    auto *f = static_cast<QFile *>(opaque);
    switch (whence & ~AVSEEK_FORCE) {
    case AVSEEK_SIZE: return f->size();
    case SEEK_SET: break;
    case SEEK_CUR: offset += f->pos(); break;
    case SEEK_END: offset += f->size(); break;
    default: return AVERROR(EINVAL);
    }
    return f->seek(offset) ? offset : AVERROR(EIO);
}
} // namespace

void closeInput(AVFormatContext *f)
{
    if (!f)
        return;
    AVIOContext *own = (f->flags & AVFMT_FLAG_CUSTOM_IO) ? f->pb : nullptr;
    avformat_close_input(&f);
    if (own) {
        delete static_cast<QFile *>(own->opaque);
        av_freep(&own->buffer);
        avio_context_free(&own);
    }
}

Format openInput(const QString &path, QString *error)
{
    AVFormatContext *raw = nullptr;
    int r = 0;
    if (path.startsWith(QLatin1String("content:"))) {
        auto *file = new QFile(path);
        raw = avformat_alloc_context();
        if (!file->open(QIODevice::ReadOnly) || !raw) {
            delete file;
            avformat_free_context(raw);
            if (error)
                *error = QStringLiteral("%1 cannot be opened.").arg(path);
            return nullptr;
        }
        const int size = 1 << 16;
        auto *buffer = static_cast<unsigned char *>(av_malloc(size));
        raw->pb = avio_alloc_context(buffer, size, 0, file, readFile, nullptr, seekFile);
        raw->flags |= AVFMT_FLAG_CUSTOM_IO;
        AVIOContext *pb = raw->pb;
        r = avformat_open_input(&raw, nullptr, nullptr, nullptr);
        if (r < 0) { // FFmpeg has freed the format context, not our reader
            delete file;
            av_freep(&pb->buffer);
            avio_context_free(&pb);
        }
    } else {
        r = avformat_open_input(&raw, path.toUtf8().constData(), nullptr, nullptr);
    }
    Format fmt(raw);
    if (r >= 0)
        r = avformat_find_stream_info(fmt.get(), nullptr);
    if (r < 0) {
        if (error)
            *error = QStringLiteral("%1 cannot be read (%2).").arg(QFileInfo(path).fileName(), errorText(r));
        return nullptr;
    }
    return fmt;
}

int displayRotation(const AVStream *s)
{
    const AVPacketSideData *sd = av_packet_side_data_get(s->codecpar->coded_side_data, s->codecpar->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX);
    if (!sd || sd->size < 9 * sizeof(int32_t))
        return 0;
    const double ccw = av_display_rotation_get(reinterpret_cast<const int32_t *>(sd->data));
    if (std::isnan(ccw))
        return 0;
    return ((int(std::lround(-ccw / 90.0)) * 90) % 360 + 360) % 360;
}

} // namespace ff

quint64 Picture::nextSerial()
{
    static std::atomic<quint64> n{1};
    return n++;
}

qint64 Picture::bytes() const
{
    if (format == Format::Rgba)
        return qint64(stride[0]) * height;
    return qint64(stride[0]) * height + qint64(stride[1] + stride[2]) * ((height + 1) / 2);
}

PicturePtr Picture::fromImage(const QImage &source)
{
    auto img = std::make_shared<QImage>(source.convertToFormat(QImage::Format_RGBA8888_Premultiplied));
    if (img->isNull())
        return nullptr;
    auto p = std::make_shared<Picture>();
    p->width = img->width();
    p->height = img->height();
    p->premultiplied = p->fullRange = true;
    p->data[0] = img->constBits();
    p->stride[0] = int(img->bytesPerLine());
    p->serial = nextSerial();
    p->owner = img;
    return p;
}

static const QStringList kImages{"png", "jpg", "jpeg", "webp", "bmp", "gif", "tif", "tiff", "svg", "ico"};
static const QStringList kAudio{"mp3", "wav", "m4a", "aac", "flac", "ogg", "oga", "opus", "wma", "aif", "aiff"};
static const QStringList kVideo{"mp4", "mov", "m4v", "mkv", "webm", "avi", "wmv", "flv", "mpg", "mpeg", "ts", "mts", "m2ts", "3gp", "ogv", "mxf"};

QStringList mediaExtensions() { return kVideo + kAudio + kImages; }
bool looksLikeMedia(const QString &path) { return mediaExtensions().contains(QFileInfo(path).suffix().toLower()); }

QImage loadStill(const QString &path, int maxSide)
{
    QImageReader r(path);
    r.setAutoTransform(true);
    r.setAllocationLimit(1024);
    const QSize s = r.size();
    if (s.isValid() && std::max(s.width(), s.height()) > maxSide)
        r.setScaledSize(s.scaled(maxSide, maxSide, Qt::KeepAspectRatio));
    return r.read();
}

std::optional<Media> probeMedia(const QString &path, QString *error)
{
    const QFileInfo fi(path);
    auto fail = [&](const QString &m) {
        if (error)
            *error = m;
        return std::nullopt;
    };
    if (!fi.isFile())
        return fail(QStringLiteral("%1 was not found.").arg(fi.fileName()));

    // Android's content:// addresses stay as they are; QFileInfo gives their display name and size.
    const bool content = path.startsWith(QLatin1String("content:"));
    Media m;
    m.id = newId();
    m.path = content ? path : fi.absoluteFilePath();
    m.name = fi.fileName();
    m.fileSize = fi.size();

    // Animated GIFs are treated as video; everything else Qt can read is a still.
    const QString ext = fi.suffix().toLower();
    const bool still = kImages.contains(ext) || (ext.isEmpty() && content && QImageReader(path).canRead()); // no name to go by
    if (still && !(ext == "gif" && QImageReader(path).imageCount() > 1)) {
        QImageReader r(path);
        QSize s = r.size();
        if (r.transformation() & QImageIOHandler::TransformationRotate90)
            s.transpose();
        if (!r.canRead() || s.isEmpty())
            return fail(QStringLiteral("%1 is not a readable image.").arg(m.name));
        m.kind = MediaKind::Image;
        m.width = s.width();
        m.height = s.height();
        m.hasAlpha = ext != "jpg" && ext != "jpeg";
        m.codec = ext;
        return m;
    }

    ff::Format fmt = ff::openInput(path, error);
    if (!fmt)
        return std::nullopt;
    const int v = av_find_best_stream(fmt.get(), AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    const int a = av_find_best_stream(fmt.get(), AVMEDIA_TYPE_AUDIO, -1, v, nullptr, 0);
    const bool cover = v >= 0 && (fmt->streams[v]->disposition & AV_DISPOSITION_ATTACHED_PIC);
    m.hasAudio = a >= 0;
    if (fmt->duration > 0)
        m.duration = av_rescale_q(fmt->duration, AVRational{1, AV_TIME_BASE}, ff::kTickBase);

    if (v >= 0 && !cover) {
        const AVStream *s = fmt->streams[v];
        const int rot = ff::displayRotation(s);
        m.width = s->codecpar->width;
        m.height = s->codecpar->height;
        if (const AVRational sar = av_guess_sample_aspect_ratio(fmt.get(), const_cast<AVStream *>(s), nullptr); sar.num > 0 && sar.den > 0)
            m.width = int(av_rescale(m.width, sar.num, sar.den));
        if (rot % 180)
            std::swap(m.width, m.height);
        m.fps = av_q2d(av_guess_frame_rate(fmt.get(), const_cast<AVStream *>(s), nullptr));
        m.codec = QString::fromLatin1(avcodec_get_name(s->codecpar->codec_id));
        const AVPixFmtDescriptor *d = av_pix_fmt_desc_get(AVPixelFormat(s->codecpar->format));
        const AVDictionaryEntry *am = av_dict_get(s->metadata, "alpha_mode", nullptr, 0);
        m.hasAlpha = (d && (d->flags & AV_PIX_FMT_FLAG_ALPHA)) || (am && am->value[0] == '1');
        // The picture may end before the audio does; the container value covers both.
        if (m.duration <= 0 && s->duration > 0)
            m.duration = ff::toTicks(s->duration, s->time_base);
        if (m.width <= 0 || m.height <= 0)
            return fail(QStringLiteral("%1 has no usable picture.").arg(m.name));
    } else if (a >= 0) {
        m.kind = MediaKind::Audio;
        m.codec = QString::fromLatin1(avcodec_get_name(fmt->streams[a]->codecpar->codec_id));
        if (m.duration <= 0 && fmt->streams[a]->duration > 0)
            m.duration = ff::toTicks(fmt->streams[a]->duration, fmt->streams[a]->time_base);
    } else {
        return fail(QStringLiteral("%1 contains neither video nor audio.").arg(m.name));
    }
    if (m.duration <= 0)
        return fail(QStringLiteral("The length of %1 cannot be determined.").arg(m.name));
    return m;
}

} // namespace cutora
