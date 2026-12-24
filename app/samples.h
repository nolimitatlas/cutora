#pragma once
#include <QQuickAsyncImageProvider>
#include <QThreadPool>
#include <memory>

namespace cutora {

class OffscreenRenderer;

// Small previews of effects, transitions, looks and text styles, drawn by the
// real compositor on a sample picture.
//   image://fx/effect/<id>/<phase 0..10>     image://fx/transition/<id>/<phase>
//   image://fx/look/<json>                   image://fx/text/<json>
class SampleProvider : public QQuickAsyncImageProvider {
public:
    SampleProvider();
    ~SampleProvider() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requested) override;

private:
    QThreadPool m_pool;                       // one thread, which alone uses the device
    std::unique_ptr<OffscreenRenderer> m_gpu;
    bool m_tried = false;
};

} // namespace cutora
