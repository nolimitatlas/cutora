#include "cache.h"
#include "pcmreader.h"
#include "probe.h"
#include "videoreader.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QPainter>
#include <QSaveFile>

namespace cutora {

namespace cache {

static QString root()
{
    const QString o = qEnvironmentVariable("CUTORA_CACHE");
    return o.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::CacheLocation) : o;
}

QString dir(const QString &kind)
{
    const QString d = root() + '/' + kind;
    QDir().mkpath(d);
    return d;
}

QString key(const QString &path)
{
    const QFileInfo fi(path);
    const QByteArray id = fi.absoluteFilePath().toUtf8() + QByteArray::number(fi.size()) + QByteArray::number(fi.lastModified().toMSecsSinceEpoch());
    return QString::fromLatin1(QCryptographicHash::hash(id, QCryptographicHash::Sha1).toHex().left(20));
}

static const QStringList kKinds{"thumbs", "waves", "proxies"};

qint64 size(const QString &kind)
{
    qint64 n = 0;
    for (const QString &k : kind.isEmpty() ? kKinds : QStringList{kind})
        for (QDirIterator it(root() + '/' + k, QDir::Files); it.hasNext();)
            n += it.nextFileInfo().size();
    return n;
}

void clear(const QString &kind)
{
    // Only ever our own named subfolders, never the root itself.
    for (const QString &k : kind.isEmpty() ? kKinds : QStringList{kind})
        if (kKinds.contains(k))
            for (QDirIterator it(root() + '/' + k, QDir::Files); it.hasNext();)
                QFile::remove(it.next());
}

void trim(qint64 maxBytes)
{
    QFileInfoList all;
    qint64 total = 0;
    for (const QString &k : kKinds)
        for (QDirIterator it(root() + '/' + k, QDir::Files); it.hasNext();) {
            all.append(it.nextFileInfo());
            total += all.last().size();
        }
    std::sort(all.begin(), all.end(), [](const QFileInfo &a, const QFileInfo &b) { return a.lastModified() < b.lastModified(); });
    for (const QFileInfo &f : all) {
        if (total <= maxBytes)
            break;
        if (QFile::remove(f.filePath()))
            total -= f.size();
    }
}

} // namespace cache

Waveform Waveform::compute(const QString &path, const std::atomic_bool *cancel)
{
    Waveform w;
    auto r = PcmReader::open(path);
    const auto m = probeMedia(path);
    if (!r || !m)
        return w;
    constexpr int step = kSampleRate / kPerSecond;
    const qint64 n = m->duration / (kSecond / kPerSecond) + 1;
    w.peaks.resize(n);
    std::vector<float> buf(step * 2);
    for (qint64 i = 0; i < n; ++i) {
        if (cancel && *cancel)
            return {};
        r->read(i * step, step, buf.data());
        float peak = 0;
        for (float s : buf)
            peak = std::max(peak, std::abs(s));
        w.peaks[i] = char(std::clamp(int(std::lround(peak * 255)), 0, 255));
    }
    return w;
}

Waveform Waveform::cached(const QString &path)
{
    const QString file = cache::dir("waves") + '/' + cache::key(path);
    if (QFile f(file); f.open(QIODevice::ReadOnly) && f.size() > 0)
        return {f.readAll()};
    Waveform w = compute(path);
    if (QSaveFile f(file); !w.peaks.isEmpty() && f.open(QIODevice::WriteOnly)) {
        f.write(w.peaks);
        f.commit();
    }
    return w;
}

QImage makeThumbnail(const QString &path, bool still, Ticks at, int height)
{
    if (still) {
        const QImage img = loadStill(path, 1024);
        return img.isNull() ? img : img.scaledToHeight(height, Qt::SmoothTransformation);
    }
    // A strip asks for many pictures of the same file in a row.
    thread_local QString openPath;
    thread_local std::unique_ptr<VideoReader> r;
    if (openPath != path || !r) {
        VideoReader::Options o;
        o.hardware = false;
        o.keyframesOnly = true;
        o.threads = 1;
        r = VideoReader::open(path, o);
        openPath = path;
    }
    const PicturePtr p = r ? r->frameAt(at) : nullptr;
    if (!p)
        return {};
    const AVPixelFormat src = p->format == Picture::Format::Rgba ? AV_PIX_FMT_RGBA
        : p->format == Picture::Format::Nv12 ? (p->bytesPerSample == 2 ? AV_PIX_FMT_P010LE : AV_PIX_FMT_NV12)
        : p->bytesPerSample == 2 ? AV_PIX_FMT_YUV420P10LE : AV_PIX_FMT_YUV420P;
    const bool turned = p->rotation % 180;
    const double aspect = double(p->displayWidth()) / p->displayHeight();
    const int dw = std::max(1, int(height * aspect));
    const int w = turned ? height : dw, h = turned ? dw : height;
    QImage img(w, h, QImage::Format_RGBA8888);
    ff::Sws sws(sws_getContext(p->width, p->height, src, w, h, AV_PIX_FMT_RGBA, SWS_AREA, nullptr, nullptr, nullptr));
    if (!sws)
        return {};
    const int *c = sws_getCoefficients(p->matrix == 2 ? SWS_CS_BT2020 : p->matrix == 1 ? SWS_CS_ITU709 : SWS_CS_ITU601);
    sws_setColorspaceDetails(sws.get(), c, p->fullRange, c, 1, 0, 1 << 16, 1 << 16);
    uint8_t *dst[] = {img.bits()};
    const int stride[] = {int(img.bytesPerLine())};
    sws_scale(sws.get(), p->data, p->stride, 0, p->height, dst, stride);
    return p->rotation ? img.transformed(QTransform().rotate(p->rotation)) : img;
}

} // namespace cutora
