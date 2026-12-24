#pragma once
#include "ffmpeg.h"
#include "picture.h"
#include <deque>

namespace cutora {

// Returns the picture shown at any moment of a video. Fast when moments are
// asked for in order (either direction), correct when they are not.
// Not thread safe; every user has its own reader.
class VideoReader {
public:
    struct Options {
        bool hardware = true;
        int threads = 0;            // 0: choose
        bool keyframesOnly = false; // rough but quick, for thumbnails
    };
    static std::unique_ptr<VideoReader> open(const QString &path, const Options &o, QString *error = nullptr);
    ~VideoReader();

    // `backwards` keeps recent pictures so that reverse playback need not
    // decode the same stretch once per frame.
    // With `patience` (in ms) it gives up catching up after that long and returns the
    // newest picture it has; behind() then tells that it is not the right one yet.
    PicturePtr frameAt(Ticks t, bool backwards = false, int patience = 0);
    bool behind() const { return m_behind; }
    // Every picture of the file in order; null at the end. Not to be mixed with frameAt().
    PicturePtr next(Ticks *at);
    void start(Ticks t) { seek(t); } // next() goes on from the keyframe before `t`
    double fps() const;
    Ticks duration() const;
    bool usesHardware() const { return m_hwFormat != AV_PIX_FMT_NONE; }

private:
    struct Timed {
        Ticks pts = 0;
        std::shared_ptr<AVFrame> frame;
        PicturePtr picture; // converted on demand
        explicit operator bool() const { return bool(frame); }
    };
    VideoReader() = default;
    bool openCodec(bool hardware, QString *error);
    Timed decodeNext();
    bool seek(Ticks t);
    Ticks keyframeBefore(Ticks t) const; // -1 if the file's index does not reach that far
    PicturePtr convert(Timed &t);
    static AVPixelFormat pickFormat(AVCodecContext *c, const AVPixelFormat *list);

    ff::Format m_fmt;
    ff::Codec m_codec;
    ff::Packet m_packet;
    ff::Sws m_sws;
    ff::Buffer m_hw;
    AVPixelFormat m_hwFormat = AV_PIX_FMT_NONE;
    Options m_options;
    int m_stream = -1, m_rotation = 0;
    Ticks m_origin = 0, m_asked = 0;
    bool m_eof = false, m_flushed = false, m_behind = false;
    Timed m_cur, m_next;
    std::deque<Timed> m_history; // oldest first, only while going backwards
    qint64 m_frameBytes = 0;
};

AVPixelFormat pixelFormat(const Picture &p);

} // namespace cutora
