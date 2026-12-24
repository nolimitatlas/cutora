#pragma once
#include "media/picture.h"
#include <QString>
#include <cmath>

inline QString fixture(const char *name) { return QStringLiteral(CUTORA_FIXTURES "/") + QLatin1String(name); }

// Reads the number painted into a test frame. `luma(x01)` returns brightness 0..1
// at a horizontal position 0..1.
template<class F> int readBars(F &&luma)
{
    int n = 0;
    for (int i = 0; i < 12; ++i)
        if (luma((i + 0.5) / 12) > 0.5)
            n |= 1 << i;
    return n;
}
inline int frameNumber(const cutora::PicturePtr &p)
{
    if (!p)
        return -1;
    return readBars([&](double x) {
        const int px = int(x * p->width), y = p->height / 2;
        const uchar *row = p->data[0] + p->stride[0] * y;
        return p->bytesPerSample == 2 ? reinterpret_cast<const quint16 *>(row)[px] * p->sampleScale / 65535. : row[px] / 255.;
    });
}
