#pragma once
#include <QImage>
#include <QObject>
#include <QStandardPaths>
#include <QThreadPool>
#include "../model/timebase.h"
#include <atomic>

namespace cutora {

// Where derived files live. Everything in here can be deleted at any time.
namespace cache {
QString dir(const QString &kind); // "thumbs", "waves", "proxies", "motion"; created on demand
QString key(const QString &path); // changes when the file does
qint64 size(const QString &kind = {});
void clear(const QString &kind = {});
void trim(qint64 maxBytes); // removes the least recently used files
}

// Loudness outline of a file: one peak (0..255) per 1/100 s.
struct Waveform {
    static constexpr int kPerSecond = 100;
    QByteArray peaks;
    static Waveform compute(const QString &path, const std::atomic_bool *cancel = nullptr);
    static Waveform cached(const QString &path); // from disk, or computed and stored
};

// Small pictures for the timeline and the media library, made in the background.
QImage makeThumbnail(const QString &path, bool still, Ticks at, int height);

} // namespace cutora
