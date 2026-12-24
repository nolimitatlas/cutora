#pragma once
#include <QImage>
#include <memory>

namespace cutora {

// A decoded picture ready for upload to the GPU. Immutable and shared.
struct Picture {
    enum class Format { Rgba, Yuv420, Nv12 };
    enum class Transfer { Sdr, Pq, Hlg };

    Format format = Format::Rgba;
    int width = 0, height = 0;   // stored pixels, before rotation
    int rotation = 0;            // clockwise turn needed for display
    int bytesPerSample = 1;
    float sampleScale = 1;       // brings 10-bit values stored in 16 bits to 0..1
    int matrix = 1;              // 0: BT.601, 1: BT.709, 2: BT.2020
    bool fullRange = false;
    bool premultiplied = false;
    Transfer transfer = Transfer::Sdr;
    const uchar *data[3] = {};
    int stride[3] = {};
    quint64 serial = 0;          // unique per picture; lets the GPU side skip re-uploads
    std::shared_ptr<const void> owner;

    int displayWidth() const { return rotation % 180 ? height : width; }
    int displayHeight() const { return rotation % 180 ? width : height; }
    qint64 bytes() const;

    static std::shared_ptr<const Picture> fromImage(const QImage &image);
    static quint64 nextSerial();
};
using PicturePtr = std::shared_ptr<const Picture>;

} // namespace cutora
