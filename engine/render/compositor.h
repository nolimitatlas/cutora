#pragma once
#include "effects.h"
#include "scene.h"
#include <functional>
#include <map>
#include <rhi/qrhi.h>

namespace cutora {

// Draws scenes on the GPU. Works on any QRhi: the window's own for the preview,
// a private one for exporting. Must be used on that QRhi's thread.
class Compositor {
public:
    explicit Compositor(QRhi *rhi);
    ~Compositor();

    // Records the drawing of `scene` and returns the finished canvas, valid until the
    // next call. Colours are premultiplied. Call inside a frame, outside a pass.
    QRhiTexture *render(QRhiCommandBuffer *cb, const Scene &scene, QSize output, bool transparent = false);

    struct Present {
        QSize targetSize;
        QRectF rect{0, 0, 1, 1}; // where the canvas goes, as fractions of the target
        QColor outside = Qt::black;
        bool straightAlpha = false;
        bool toScreen = false;   // target is shown by Qt rather than read back
    };
    void present(QRhiCommandBuffer *cb, QRhiRenderTarget *rt, QRhiTexture *canvas, const Present &o);

private:
    struct Target;
    struct Uniforms;
    struct Slot;
    struct Planes;

    std::shared_ptr<Target> acquire(QSize size);
    void draw(QRhiCommandBuffer *cb, Target &dst, bool keep, const QString &shader, std::initializer_list<QRhiTexture *> tex, Uniforms &u, bool blend = false, bool mirrorEdges = false);
    void draw(QRhiCommandBuffer *cb, QRhiRenderTarget *rt, bool clear, const QString &shader, std::initializer_list<QRhiTexture *> tex, Uniforms &u, bool blend, bool mirrorEdges);
    QRhiGraphicsPipeline *pipeline(const QString &shader, bool blend, QRhiRenderTarget *rt);

    Planes &upload(const QString &key, const PicturePtr &p);
    std::shared_ptr<Target> layerContent(QRhiCommandBuffer *cb, const Scene &s, const SceneLayer &l, double scale);
    std::shared_ptr<Target> adjust(QRhiCommandBuffer *cb, std::shared_ptr<Target> in, const std::function<double(const char *)> &v,
                                   const QMap<QString, QString> &curves, const QString &lut, double seconds, double strength);
    std::shared_ptr<Target> effects(QRhiCommandBuffer *cb, std::shared_ptr<Target> in, const Clip &c, Ticks local);
    void place(QRhiCommandBuffer *cb, std::shared_ptr<Target> &canvas, const Scene &s, const SceneLayer &l, double scale);
    void clear(QRhiCommandBuffer *cb, Target &t, const QColor &c);
    QRhiTexture *floatTexture(const QString &key, QSize size, const std::function<std::vector<float>()> &make);

    QRhi *m_rhi;
    QRhiTexture::Format m_format;
    QRhiResourceUpdateBatch *m_updates = nullptr;
    std::unique_ptr<QRhiSampler> m_clamp, m_mirror;
    std::unique_ptr<QRhiTexture> m_white;
    std::map<QString, std::unique_ptr<QRhiGraphicsPipeline>> m_pipelines;
    std::vector<std::unique_ptr<Slot>> m_slots;
    size_t m_slot = 0;
    std::vector<std::shared_ptr<Target>> m_targets;
    std::map<QString, std::unique_ptr<Planes>> m_planes;
    std::map<QString, std::unique_ptr<QRhiTexture>> m_tables;
    std::shared_ptr<Target> m_result;
    std::vector<PicturePtr> m_inFlight; // keeps uploaded memory alive for the frame
    quint64 m_frame = 0;
};

// A private GPU device for rendering without a window.
class OffscreenRenderer {
public:
    static std::unique_ptr<OffscreenRenderer> create(QString *error = nullptr);
    ~OffscreenRenderer();
    // Tightly packed RGBA8, or an empty array if the GPU was lost.
    QByteArray render(const Scene &scene, QSize output, bool transparent = false);
    QImage renderImage(const Scene &scene, QSize output, bool transparent = false);
    QString deviceName() const;

private:
    OffscreenRenderer() = default;
    std::unique_ptr<QRhi> m_rhi;
    std::unique_ptr<Compositor> m_compositor;
    std::unique_ptr<QRhiTexture> m_out;
    std::unique_ptr<QRhiTextureRenderTarget> m_rt;
    std::unique_ptr<QRhiRenderPassDescriptor> m_rp;
};

} // namespace cutora
