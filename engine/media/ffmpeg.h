#pragma once
// Owning wrappers for the FFmpeg types the engine uses.
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libavutil/tx.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}
#include "../model/timebase.h"
#include <QString>
#include <memory>

namespace cutora::ff {

template<auto Fn> struct FreePtr {
    template<class T> void operator()(T *p) const { Fn(&p); }
};
template<auto Fn> struct FreeVal {
    template<class T> void operator()(T *p) const { Fn(p); }
};

using Format = std::unique_ptr<AVFormatContext, FreePtr<avformat_close_input>>;
using Codec = std::unique_ptr<AVCodecContext, FreePtr<avcodec_free_context>>;
using Frame = std::unique_ptr<AVFrame, FreePtr<av_frame_free>>;
using Packet = std::unique_ptr<AVPacket, FreePtr<av_packet_free>>;
using Swr = std::unique_ptr<SwrContext, FreePtr<swr_free>>;
using Sws = std::unique_ptr<SwsContext, FreeVal<sws_freeContext>>;
using Buffer = std::unique_ptr<AVBufferRef, FreePtr<av_buffer_unref>>;

inline constexpr AVRational kTickBase{1, int(kSecond)};
inline Ticks toTicks(int64_t pts, AVRational tb) { return av_rescale_q(pts, tb, kTickBase); }

inline QString errorText(int code)
{
    char buf[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(code, buf, sizeof buf);
    return QString::fromUtf8(buf);
}

// Opens a file and reads its stream information; null on failure.
Format openInput(const QString &path, QString *error = nullptr);
int displayRotation(const AVStream *s); // clockwise: 0, 90, 180, 270

} // namespace cutora::ff
