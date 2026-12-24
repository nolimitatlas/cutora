#include "views.h"
#include "media/cache.h"
#include "render/compositor.h"
#include "render/player.h"
#include "studio.h"
#include <QCoreApplication>
#include <QFile>
#include <QQuickWindow>
#include <QSGFlatColorMaterial>
#include <QSGGeometryNode>
#include <QTimer>
#include <QUrl>

namespace cutora {

namespace {
class PreviewRenderer : public QQuickRhiItemRenderer {
public:
    void initialize(QRhiCommandBuffer *) override
    {
        if (m_rhi != rhi()) {
            m_compositor.reset();
            m_rhi = rhi();
            m_compositor = std::make_unique<Compositor>(m_rhi);
        }
    }
    void synchronize(QQuickRhiItem *item) override
    {
        auto *v = static_cast<PreviewItem *>(item);
        m_player = Studio::instance()->player();
        m_quality = v->effectiveQuality();
        m_outside = v->outside();
    }
    void render(QRhiCommandBuffer *cb) override
    {
        const QSize target = renderTarget()->pixelSize();
        const ScenePtr s = m_player ? m_player->sceneFor() : nullptr;
        if (!s || s->canvas.isEmpty()) {
            cb->beginPass(renderTarget(), m_outside, {1.0f, 0});
            cb->endPass();
            return;
        }
        // No point in drawing more pixels than are shown or than the project has.
        const QSizeF fit = QSizeF(s->canvas).scaled(target, Qt::KeepAspectRatio);
        const double scale = std::min(fit.height(), double(s->canvas.height())) / s->canvas.height() * m_quality;
        const QSize out(std::max(2, qRound(s->canvas.width() * scale)), std::max(2, qRound(s->canvas.height() * scale)));
        if (s != m_scene || out != m_size || !m_canvas) {
            m_canvas = m_compositor->render(cb, *s, out);
            m_scene = s;
            m_size = out;
        }
        Compositor::Present p;
        p.targetSize = target;
        p.rect = QRectF((1 - fit.width() / target.width()) / 2, (1 - fit.height() / target.height()) / 2, fit.width() / target.width(), fit.height() / target.height());
        p.outside = m_outside;
        p.toScreen = true;
        m_compositor->present(cb, renderTarget(), m_canvas, p);
        if (m_player->playing())
            update(); // follow the display, not a timer
    }

private:
    QRhi *m_rhi = nullptr;
    std::unique_ptr<Compositor> m_compositor;
    QRhiTexture *m_canvas = nullptr;
    ScenePtr m_scene;
    QSize m_size;
    Player *m_player = nullptr;
    double m_quality = 1;
    QColor m_outside;
};
} // namespace

PreviewItem::PreviewItem(QQuickItem *parent) : QQuickRhiItem(parent)
{
    auto *studio = Studio::instance();
    connect(studio->player(), &Player::sceneReady, this, [this] { update(); });
    connect(studio, &Studio::positionChanged, this, [this] { update(); });
    connect(this, &PreviewItem::qualityChanged, this, [this] { update(); });
    auto *t = new QTimer(this);
    connect(t, &QTimer::timeout, this, &PreviewItem::watchSpeed);
    t->start(1000);
}

QQuickRhiItemRenderer *PreviewItem::createRenderer() { return new PreviewRenderer; }

// Automatic quality: fewer pixels when pictures arrive too late, more once
// playback has been smooth for a while.
void PreviewItem::watchSpeed()
{
    Studio *st = Studio::instance();
    const Player::Stats s = st->player()->takeStats();
    if (m_quality > 0 || !st->playing() || st->player()->rate() != 1 || s.shown + s.late < 5)
        return;
    const double late = double(s.late) / (s.shown + s.late);
    if (late > 0.15 && m_auto > 0.3) {
        m_auto *= 0.7;
        m_calm = 0;
    } else if (late < 0.02 && m_auto < 1 && ++m_calm > 8) {
        m_auto = std::min(1.0, m_auto / 0.7);
        m_calm = 0;
    }
}

// ---------------------------------------------------------------------------

WaveformItem::WaveformItem(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    connect(this, &WaveformItem::changed, this, &QQuickItem::update);
    connect(WaveStore::instance(), &WaveStore::ready, this, [this](const QString &p) {
        if (p == m_path)
            update();
    });
}

void WaveformItem::geometryChange(const QRectF &n, const QRectF &o)
{
    QQuickItem::geometryChange(n, o);
    update();
}

// The interface thread is blocked while this runs, so the project can be read.
QSGNode *WaveformItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    const QByteArray peaks = m_path.isEmpty() ? QByteArray() : WaveStore::instance()->get(m_path);
    const Clip *clip = Studio::instance()->project().clip(m_clip);
    const int columns = int(std::ceil(width() / 2));
    if (peaks.isEmpty() || !clip || columns < 1 || m_scale <= 0) {
        delete old;
        return nullptr;
    }
    auto *node = static_cast<QSGGeometryNode *>(old);
    if (!node) {
        node = new QSGGeometryNode;
        auto *g = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), 0);
        g->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        node->setGeometry(g);
        node->setFlag(QSGNode::OwnsGeometry);
        node->setMaterial(new QSGFlatColorMaterial);
        node->setFlag(QSGNode::OwnsMaterial);
    }
    auto *material = static_cast<QSGFlatColorMaterial *>(node->material());
    material->setColor(m_color);
    QSGGeometry *g = node->geometry();
    g->allocate(columns * 2);
    auto *v = g->vertexDataAsPoint2D();
    const auto index = [&](double seconds) { return toSeconds(clip->sourceTime(fromSeconds(seconds))) * Waveform::kPerSecond; };
    double a = index(m_offset);
    for (int i = 0; i < columns; ++i) {
        const double b = index(m_offset + (i + 1) * 2 / m_scale);
        const qint64 lo = std::max<qint64>(0, qint64(std::min(a, b))), hi = std::min<qint64>(peaks.size() - 1, std::max<qint64>(lo, qint64(std::max(a, b))));
        int peak = 0;
        const qint64 step = std::max<qint64>(1, (hi - lo) / 32);
        for (qint64 k = lo; k <= hi; k += step)
            peak = std::max(peak, int(uchar(peaks[k])));
        // Quiet passages stay visible: the outline follows loudness, not raw amplitude.
        const double h = std::clamp(std::pow(peak / 255., 0.7) * m_gain, 0., 1.);
        const float top = float(height() * (1 - h));
        v[i * 2].set(float(i * 2), std::min(top, float(height() - 1)));
        v[i * 2 + 1].set(float(i * 2), float(height()));
        a = b;
    }
    node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
    return node;
}

WaveStore *WaveStore::instance()
{
    static WaveStore *s = [] {
        auto *w = new WaveStore;
        w->m_pool.setMaxThreadCount(1);
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, w, [w] { w->m_pool.clear(); w->m_pool.waitForDone(); });
        return w;
    }();
    return s;
}

QByteArray WaveStore::get(const QString &path)
{
    if (auto it = m_waves.constFind(path); it != m_waves.constEnd())
        return *it;
    if (!m_pending.contains(path)) {
        m_pending.insert(path);
        m_pool.start([this, path] {
            const QByteArray peaks = Waveform::cached(path).peaks;
            QMetaObject::invokeMethod(this, [this, path, peaks] {
                m_pending.remove(path);
                m_waves.insert(path, peaks);
                emit ready(path);
            }, Qt::QueuedConnection);
        });
    }
    return {};
}

// ---------------------------------------------------------------------------

namespace {
class ThumbResponse : public QQuickImageResponse {
public:
    QImage image;
    std::shared_ptr<std::atomic_bool> cancelled = std::make_shared<std::atomic_bool>(false);
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(image); }
    QString errorString() const override { return image.isNull() ? QStringLiteral("no picture") : QString(); }
    void cancel() override { *cancelled = true; }
};
} // namespace

ThumbProvider::ThumbProvider()
{
    m_pool.setMaxThreadCount(2);
    m_pool.setExpiryTimeout(3000); // also closes the files the threads hold open
}
ThumbProvider::~ThumbProvider()
{
    m_pool.clear();
    m_pool.waitForDone();
}

QQuickImageResponse *ThumbProvider::requestImageResponse(const QString &id, const QSize &requested)
{
    auto *r = new ThumbResponse;
    const QStringList part = QUrl::fromPercentEncoding(id.toUtf8()).split('|');
    const int height = requested.height() > 0 ? requested.height() : 96;
    m_pool.start([r, part, height, cancelled = r->cancelled] {
        if (!*cancelled && part.size() == 3) {
            const bool still = part[1] == QLatin1String("still");
            const QString file = QStringLiteral("%1/%2_%3_%4.jpg").arg(cache::dir("thumbs"), cache::key(part[0]), part[2]).arg(height);
            if (!still)
                r->image.load(file);
            if (r->image.isNull()) {
                r->image = makeThumbnail(part[0], still, fromSeconds(part[2].toDouble() / 1000), height);
                if (!still && !r->image.isNull())
                    r->image.save(file, "jpg", 80);
            }
        }
        emit r->finished();
    });
    return r;
}

} // namespace cutora
