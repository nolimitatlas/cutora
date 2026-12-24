#pragma once
#include "../model/project.h"
#include <QObject>
#include <QSize>
#include <QStringList>
#include <atomic>
#include <functional>

namespace cutora {

struct ExportSettings {
    QString path;
    QSize size{1920, 1080};
    FrameRate fps{30, 1};
    QString video = "h264"; // h264, hevc, vp9, av1, prores, none
    QString audio = "aac";  // aac, opus, mp3, pcm, flac, none
    qint64 videoBitrate = 0; // bits per second, 0: chosen from size and frame rate
    int audioBitrate = 192'000;
    bool hardware = true;
    bool transparent = false; // prores and vp9 only
    Ticks from = 0, to = 0;   // to == 0: end of the project
};

struct ExportFormat {
    QString id, label, extension;
    QStringList video, audio;
    bool transparent = false;
};
const QList<ExportFormat> &exportFormats();
qint64 suggestedBitrate(QSize size, double fps, const QString &codec);
qint64 estimateBytes(const ExportSettings &s, Ticks duration);

struct ExportResult {
    bool ok = false, cancelled = false;
    QString error, encoder;
    qint64 bytes = 0;
    double seconds = 0;
};

// Renders a project to a file. Blocks; run it on a thread of its own. `progress`
// is called from that thread with the finished share (0..1).
ExportResult exportProject(const Project &project, ExportSettings s, const std::function<void(double)> &progress = {}, const std::atomic_bool *cancel = nullptr);

} // namespace cutora
