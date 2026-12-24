#include "samples.h"
#include "render/compositor.h"
#include "studio.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QUrl>
#include <atomic>

namespace cutora {

namespace {
constexpr QSize kSize(256, 160);

QImage landscape(bool evening)
{
    QImage img(kSize * 2, QImage::Format_RGBA8888);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    const double w = img.width(), h = img.height();
    QLinearGradient sky(0, 0, 0, h * .7);
    sky.setColorAt(0, evening ? QColor("#3b2a63") : QColor("#3f8fd2"));
    sky.setColorAt(.6, evening ? QColor("#d9607a") : QColor("#a8d8f0"));
    sky.setColorAt(1, evening ? QColor("#ffc27a") : QColor("#f3ead2"));
    p.fillRect(img.rect(), sky);
    p.setPen(Qt::NoPen);
    p.setBrush(evening ? QColor("#ffe6b0") : QColor("#fffbe6"));
    p.drawEllipse(QPointF(evening ? w * .3 : w * .72, h * .34), 30, 30);
    const auto hills = [&](QColor c, double base, double height, double phase) {
        QPainterPath path(QPointF(0, h));
        for (int x = 0; x <= int(w); x += 4)
            path.lineTo(x, h * base - height * (std::sin(x * .013 + phase) + .5 * std::sin(x * .031 + phase * 2)));
        path.lineTo(w, h);
        p.setBrush(c);
        p.drawPath(path);
    };
    hills(evening ? QColor("#7a4a78") : QColor("#7ea7b8"), .62, 26, 1);
    hills(evening ? QColor("#4b3059") : QColor("#4f8a62"), .74, 20, 3);
    hills(evening ? QColor("#2a1d3a") : QColor("#2f6b43"), .88, 14, 5);
    // a red boat gives skin-to-red tones something to act on
    p.setBrush(evening ? QColor("#e8564a") : QColor("#d8432f"));
    p.drawPolygon(QPolygonF({{w * .3, h * .8}, {w * .46, h * .8}, {w * .43, h * .87}, {w * .33, h * .87}}));
    p.setBrush(QColor("#f5efe2"));
    p.drawPolygon(QPolygonF({{w * .375, h * .5}, {w * .375, h * .78}, {w * .46, h * .78}}));
    return img;
}

class Response : public QQuickImageResponse {
public:
    QImage image;
    std::shared_ptr<std::atomic_bool> cancelled = std::make_shared<std::atomic_bool>(false);
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(image); }
    void cancel() override { *cancelled = true; }
};

QImage draw(OffscreenRenderer &gpu, const QString &kind, const QString &what)
{
    static const PicturePtr day = Picture::fromImage(landscape(false)), evening = Picture::fromImage(landscape(true));
    Scene s;
    s.canvas = {1280, 800};
    s.fps = {30, 1};
    s.background = Qt::black;
    Project project = Project::create("sample", 1280, 800, s.fps);
    const auto layer = [&](const PicturePtr &p) {
        SceneLayer l;
        l.clip.id = "sample";
        l.clip.duration = 3 * kSecond;
        l.local = kSecond;
        l.picture = p;
        l.size = s.canvas;
        return l;
    };
    SceneItem item;
    item.a = layer(day);
    const QString id = what.section('/', 0, 0);
    const double phase = what.section('/', 1).toDouble() / 10;
    if (kind == "effect") {
        const EffectSpec *spec = effectSpec(id);
        if (!spec)
            return {};
        item.a.clip.effects.append(makeEffect(*spec));
        item.a.local = Ticks(double(kSecond) * (0.5 + phase));
        item.a.clip.duration = 2 * kSecond;
    } else if (kind == "transition") {
        const EffectSpec *spec = effectSpec(id, true);
        if (!spec)
            return {};
        item.kind = SceneItem::Transition;
        item.b = layer(evening);
        item.b.clip.transition = makeTransition(*spec, kSecond);
        item.progress = phase;
        item.seconds = phase;
    } else {
        const QVariantMap values = QJsonDocument::fromJson(what.toUtf8()).object().toVariantMap();
        if (kind == "look") {
            item.a.clip.effects.append(Studio::filterEffect({}, values));
        } else {
            s.background = QColor("#2b2b31");
            Clip c;
            c.id = "text";
            c.type = ClipType::Text;
            c.duration = 3 * kSecond;
            for (auto it = values.begin(); it != values.end(); ++it)
                if (!it.key().startsWith("anim") && it.key() != "x" && it.key() != "y")
                    Studio::applyField(project, c, it.key(), it.value());
            c.text.size *= 3;
            TextRenderer text;
            const TextPicture t = text.render(c, kSecond, s.canvas, 0.4);
            item.a.clip = c;
            // Long samples are made smaller so that all of them fit the tile.
            item.a.clip.params["scale"].v = std::min({1.0, 1080 / std::max(1., t.textBox.width()), 560 / std::max(1., t.textBox.height())});
            item.a.picture = t.picture;
            item.a.size = t.size;
        }
    }
    s.items.append(item);
    return gpu.renderImage(s, kSize);
}
} // namespace

SampleProvider::SampleProvider()
{
    m_pool.setMaxThreadCount(1);
    m_pool.setExpiryTimeout(-1);
}
SampleProvider::~SampleProvider()
{
    m_pool.clear();
    // Released by a job rather than when the thread ends: Windows holds a lock at
    // that point which graphics drivers need too.
    m_pool.start([this] { m_gpu.reset(); });
    m_pool.waitForDone();
}

QQuickImageResponse *SampleProvider::requestImageResponse(const QString &id, const QSize &)
{
    auto *r = new Response;
    m_pool.start([this, r, id = QUrl::fromPercentEncoding(id.toUtf8()), cancelled = r->cancelled] {
        if (!std::exchange(m_tried, true))
            m_gpu = OffscreenRenderer::create();
        if (!*cancelled && m_gpu)
            r->image = draw(*m_gpu, id.section('/', 0, 0), id.section('/', 1));
        emit r->finished();
    });
    return r;
}

} // namespace cutora
