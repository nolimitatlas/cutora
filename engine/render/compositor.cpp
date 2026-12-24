#include "compositor.h"
#include "animation.h"
#include <QFile>
#include <QTransform>
#include <algorithm>
#include <cstring>
#include <qfloat16.h>

namespace cutora {

// Matches the 512-byte uniform block that every shader declares a prefix of.
struct Compositor::Uniforms {
    float f[128] = {};
    float *operator[](int vec4) { return f + vec4 * 4; }
    void set(int vec4, double x, double y = 0, double z = 0, double w = 0)
    {
        float *p = f + vec4 * 4;
        p[0] = float(x); p[1] = float(y); p[2] = float(z); p[3] = float(w);
    }
};

struct Compositor::Target {
    QSize size;
    std::unique_ptr<QRhiTexture> tex;
    std::unique_ptr<QRhiTextureRenderTarget> rt, keep; // keep: draws on top of what is there
    std::unique_ptr<QRhiRenderPassDescriptor> rp, rpKeep;
    quint64 lastUse = 0;
};

struct Compositor::Slot {
    std::unique_ptr<QRhiBuffer> buffer;
    std::unique_ptr<QRhiShaderResourceBindings> bindings;
    QRhiTexture *tex[3] = {};
    QRhiSampler *sampler = nullptr;
};

struct Compositor::Planes {
    std::unique_ptr<QRhiTexture> tex[3];
    quint64 serial = 0, lastUse = 0;
};

static const char *kBlendModes[] = {"", "multiply", "screen", "overlay", "soft_light", "hard_light", "add", "darken", "lighten",
                                    "color_dodge", "color_burn", "difference", "exclusion", "color", "luminosity"};

Compositor::Compositor(QRhi *rhi) : m_rhi(rhi)
{
    // Half floats keep gradients smooth through a chain of effects.
    m_format = rhi->isTextureFormatSupported(QRhiTexture::RGBA16F, QRhiTexture::RenderTarget) ? QRhiTexture::RGBA16F : QRhiTexture::RGBA8;
    m_clamp.reset(rhi->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::None, QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge));
    m_mirror.reset(rhi->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::None, QRhiSampler::Mirror, QRhiSampler::Mirror));
    m_clamp->create();
    m_mirror->create();
    m_white.reset(rhi->newTexture(QRhiTexture::RGBA8, {1, 1}));
    m_white->create();
}

Compositor::~Compositor()
{
    if (m_updates)
        m_updates->release();
}

std::shared_ptr<Compositor::Target> Compositor::acquire(QSize size)
{
    size = size.expandedTo({1, 1}).boundedTo(QSize(1, 1) * m_rhi->resourceLimit(QRhi::TextureSizeMax));
    for (auto &t : m_targets)
        if (t.use_count() == 1 && t->size == size) {
            t->lastUse = m_frame;
            return t;
        }
    auto t = std::make_shared<Target>();
    t->size = size;
    t->lastUse = m_frame;
    t->tex.reset(m_rhi->newTexture(m_format, size, 1, QRhiTexture::RenderTarget));
    t->tex->create();
    const auto make = [&](QRhiTextureRenderTarget::Flags flags, auto &rt, auto &rp) {
        rt.reset(m_rhi->newTextureRenderTarget({QRhiColorAttachment(t->tex.get())}, flags));
        rp.reset(rt->newCompatibleRenderPassDescriptor());
        rt->setRenderPassDescriptor(rp.get());
        rt->create();
    };
    make({}, t->rt, t->rp);
    make(QRhiTextureRenderTarget::PreserveColorContents, t->keep, t->rpKeep);
    m_targets.push_back(t);
    return t;
}

QRhiGraphicsPipeline *Compositor::pipeline(const QString &shader, bool blend, QRhiRenderTarget *rt)
{
    QString key = shader + (blend ? QLatin1String("+") : QLatin1String("-"));
    for (const quint32 v : rt->renderPassDescriptor()->serializedFormat())
        key += QString::number(v, 36);
    auto &p = m_pipelines[key];
    if (p)
        return p.get();
    const auto load = [](const QString &name) {
        QFile f(QStringLiteral(":/cutora/shaders/") + name + QStringLiteral(".qsb"));
        if (!f.open(QIODevice::ReadOnly))
            qFatal("shader %s is missing from the program", qPrintable(name));
        return QShader::fromSerialized(f.readAll());
    };
    p.reset(m_rhi->newGraphicsPipeline());
    p->setShaderStages({{QRhiShaderStage::Vertex, load(QStringLiteral("full.vert"))}, {QRhiShaderStage::Fragment, load(shader + QStringLiteral(".frag"))}});
    if (blend) {
        QRhiGraphicsPipeline::TargetBlend b;
        b.enable = true; // premultiplied source over destination
        b.srcColor = b.srcAlpha = QRhiGraphicsPipeline::One;
        b.dstColor = b.dstAlpha = QRhiGraphicsPipeline::OneMinusSrcAlpha;
        p->setTargetBlends({b});
    }
    p->setVertexInputLayout({});
    p->setShaderResourceBindings(m_slots[m_slot]->bindings.get());
    p->setRenderPassDescriptor(rt->renderPassDescriptor());
    if (!p->create())
        qWarning("pipeline for %s could not be created", qPrintable(shader));
    return p.get();
}

void Compositor::draw(QRhiCommandBuffer *cb, Target &dst, bool keep, const QString &shader, std::initializer_list<QRhiTexture *> tex, Uniforms &u, bool blend, bool mirror)
{
    dst.lastUse = m_frame;
    u[1][3] = m_rhi->isYUpInNDC() != m_rhi->isYUpInFramebuffer() ? 1.f : -1.f;
    draw(cb, keep ? dst.keep.get() : dst.rt.get(), !keep, shader, tex, u, blend, mirror);
}

void Compositor::draw(QRhiCommandBuffer *cb, QRhiRenderTarget *rt, bool, const QString &shader, std::initializer_list<QRhiTexture *> tex, Uniforms &u, bool blend, bool mirror)
{
    if (m_slot == m_slots.size()) {
        auto s = std::make_unique<Slot>();
        s->buffer.reset(m_rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(Uniforms)));
        s->buffer->create();
        s->bindings.reset(m_rhi->newShaderResourceBindings());
        m_slots.push_back(std::move(s));
    }
    Slot &s = *m_slots[m_slot];
    QRhiTexture *want[3] = {m_white.get(), m_white.get(), m_white.get()};
    std::copy(tex.begin(), tex.end(), want);
    QRhiSampler *sampler = mirror ? m_mirror.get() : m_clamp.get();
    if (!std::equal(want, want + 3, s.tex) || s.sampler != sampler) {
        std::copy(want, want + 3, s.tex);
        s.sampler = sampler;
        const auto both = QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage;
        s.bindings->setBindings({QRhiShaderResourceBinding::uniformBuffer(0, both, s.buffer.get()),
                                 QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, want[0], sampler),
                                 QRhiShaderResourceBinding::sampledTexture(2, QRhiShaderResourceBinding::FragmentStage, want[1], sampler),
                                 QRhiShaderResourceBinding::sampledTexture(3, QRhiShaderResourceBinding::FragmentStage, want[2], sampler)});
        s.bindings->create();
    }
    if (!m_updates)
        m_updates = m_rhi->nextResourceUpdateBatch();
    m_updates->updateDynamicBuffer(s.buffer.get(), 0, sizeof(Uniforms), u.f);
    QRhiGraphicsPipeline *p = pipeline(shader, blend, rt);
    cb->beginPass(rt, Qt::transparent, {1.f, 0}, m_updates);
    m_updates = nullptr;
    cb->setGraphicsPipeline(p);
    const QSize px = rt->pixelSize();
    cb->setViewport({0, 0, float(px.width()), float(px.height())});
    cb->setShaderResources(s.bindings.get());
    cb->draw(3);
    cb->endPass();
    ++m_slot;
}

void Compositor::clear(QRhiCommandBuffer *cb, Target &t, const QColor &c)
{
    t.lastUse = m_frame;
    cb->beginPass(t.rt.get(), c, {1.f, 0}, m_updates);
    m_updates = nullptr;
    cb->endPass();
}

QRhiTexture *Compositor::floatTexture(const QString &key, QSize size, const std::function<std::vector<float>()> &make)
{
    auto &t = m_tables[key];
    if (t)
        return t.get();
    const std::vector<float> v = make();
    QByteArray half(qsizetype(v.size() * sizeof(qfloat16)), Qt::Uninitialized);
    qFloatToFloat16(reinterpret_cast<qfloat16 *>(half.data()), v.data(), qsizetype(v.size()));
    t.reset(m_rhi->newTexture(QRhiTexture::RGBA16F, size));
    t->create();
    m_updates->uploadTexture(t.get(), QRhiTextureUploadDescription({0, 0, QRhiTextureSubresourceUploadDescription(half)}));
    return t.get();
}

Compositor::Planes &Compositor::upload(const QString &key, const PicturePtr &p)
{
    auto &slot = m_planes[key];
    if (!slot)
        slot = std::make_unique<Planes>();
    Planes &pl = *slot;
    pl.lastUse = m_frame;
    if (pl.serial == p->serial)
        return pl;
    pl.serial = p->serial;
    m_inFlight.push_back(p);
    const bool wide = p->bytesPerSample == 2;
    const int planes = p->format == Picture::Format::Rgba ? 1 : p->format == Picture::Format::Nv12 ? 2 : 3;
    for (int i = 0; i < planes; ++i) {
        const QSize size = i == 0 ? QSize(p->width, p->height) : QSize((p->width + 1) / 2, (p->height + 1) / 2);
        const auto fmt = p->format == Picture::Format::Rgba ? QRhiTexture::RGBA8
            : p->format == Picture::Format::Nv12 && i == 1 ? (wide ? QRhiTexture::RG16 : QRhiTexture::RG8) : (wide ? QRhiTexture::R16 : QRhiTexture::R8);
        auto &t = pl.tex[i];
        if (!t || t->pixelSize() != size || t->format() != fmt) {
            t.reset(m_rhi->newTexture(fmt, size));
            t->create();
        }
        // References the decoder's memory directly; m_inFlight keeps it valid.
        QRhiTextureSubresourceUploadDescription d(QByteArray::fromRawData(reinterpret_cast<const char *>(p->data[i]), qsizetype(p->stride[i]) * size.height()));
        d.setDataStride(quint32(p->stride[i]));
        m_updates->uploadTexture(t.get(), QRhiTextureUploadDescription({0, 0, d}));
    }
    return pl;
}

std::shared_ptr<Compositor::Target> Compositor::adjust(QRhiCommandBuffer *cb, std::shared_ptr<Target> in, const std::function<double(const char *)> &v,
                                                       const QMap<QString, QString> &curves, const QString &lut, double seconds, double strength)
{
    Uniforms u;
    u.set(0, in->size.width(), in->size.height(), double(in->size.width()) / in->size.height());
    u.set(1, seconds);
    u.set(2, v("exposure"), v("brightness"), v("contrast"), v("saturation"));
    u.set(3, v("vibrance"), v("temperature"), v("tint"), v("hue") * M_PI / 180);
    u.set(4, v("highlights"), v("shadows"), v("fade"), v("sharpness"));
    u.set(5, v("vignette"), v("grain"));
    u.set(6, v("liftR"), v("liftG"), v("liftB"));
    u.set(7, v("gammaR"), v("gammaG"), v("gammaB"));
    u.set(8, v("gainR"), v("gainG"), v("gainB"));
    static const char *hsl[8][3] = {
        {"hslRedHue", "hslRedSat", "hslRedLum"}, {"hslOrangeHue", "hslOrangeSat", "hslOrangeLum"}, {"hslYellowHue", "hslYellowSat", "hslYellowLum"},
        {"hslGreenHue", "hslGreenSat", "hslGreenLum"}, {"hslAquaHue", "hslAquaSat", "hslAquaLum"}, {"hslBlueHue", "hslBlueSat", "hslBlueLum"},
        {"hslPurpleHue", "hslPurpleSat", "hslPurpleLum"}, {"hslMagentaHue", "hslMagentaSat", "hslMagentaLum"}};
    bool hasHsl = false;
    for (int i = 0; i < 8; ++i) {
        u.set(9 + i, v(hsl[i][0]), v(hsl[i][1]), v(hsl[i][2]));
        hasHsl |= u[9 + i][0] != 0 || u[9 + i][1] != 0 || u[9 + i][2] != 0;
    }
    const bool plain = std::all_of(u.f + 8, u.f + 17 * 4, [](float x) { return x == 0; });
    QString curveKey;
    for (auto it = curves.begin(); it != curves.end(); ++it)
        if (parseCurve(it.value()).size() >= 2)
            curveKey += it.key() + '=' + it.value() + '|';
    const double lutAmount = lut.isEmpty() ? 0 : v("lutAmount");
    if ((plain && curveKey.isEmpty() && lutAmount <= 0) || strength <= 0)
        return in;

    if (!m_updates)
        m_updates = m_rhi->nextResourceUpdateBatch();
    QRhiTexture *curveTex = m_white.get(), *lutTex = m_white.get();
    if (!curveKey.isEmpty()) {
        curveTex = floatTexture(curveKey, {256, 1}, [&] {
            const auto all = bakeCurve(curves.value("rgb"));
            const std::array<float, 256> ch[3] = {bakeCurve(curves.value("r")), bakeCurve(curves.value("g")), bakeCurve(curves.value("b"))};
            std::vector<float> out(256 * 4, 1.f);
            for (int i = 0; i < 256; ++i)
                for (int k = 0; k < 3; ++k) {
                    const float x = all[i] * 255;
                    const int j = std::min(254, int(x));
                    out[i * 4 + k] = ch[k][j] + (ch[k][j + 1] - ch[k][j]) * (x - j);
                }
            return out;
        });
        u[6][3] = 1;
    }
    if (lutAmount > 0) {
        const Lut l = m_tables.contains(lut) ? Lut{} : loadCube(lut);
        if (l.size > 0)
            floatTexture(lut, {l.size * l.size, l.size}, [&] { return l.rgba; });
        if (auto it = m_tables.find(lut); it != m_tables.end() && it->second) {
            lutTex = it->second.get();
            u[5][2] = float(lutAmount);
            u[5][3] = float(lutTex->pixelSize().height());
        }
    }
    u[7][3] = hasHsl ? 1 : 0;
    u[8][3] = float(strength);
    auto out = acquire(in->size);
    draw(cb, *out, false, QStringLiteral("adjust"), {in->tex.get(), curveTex, lutTex}, u);
    return out;
}

static void fillEffect(float *f, const EffectSpec &spec, const ParamMap &params, const QMap<QString, QString> &colors, Ticks local)
{
    for (int i = 0; i < spec.params.size() && i < 24; ++i) {
        const auto it = params.constFind(spec.params[i].id);
        f[8 + i] = float(it != params.constEnd() ? it->at(local) : spec.params[i].def);
    }
    for (int i = 0; i < spec.colors.size() && i < 2; ++i) {
        const QColor c(colors.value(spec.colors[i].id, spec.colors[i].def));
        float *p = f + 8 + 24 + i * 4;
        p[0] = c.redF(); p[1] = c.greenF(); p[2] = c.blueF(); p[3] = c.alphaF();
    }
}

// The random pattern of an effect, fixed for all time: FNV-1a. Qt's own hash
// changes with every start of the program.
static float seedOf(const QString &id)
{
    quint32 h = 2166136261u;
    for (const QChar c : id)
        h = (h ^ c.unicode()) * 16777619u;
    return float((h >> 8) % 1000) / 1000.f;
}

std::shared_ptr<Compositor::Target> Compositor::effects(QRhiCommandBuffer *cb, std::shared_ptr<Target> in, const Clip &c, Ticks local)
{
    for (const Effect &e : c.effects) {
        if (!e.enabled)
            continue;
        if (e.type == QLatin1String("filter")) {
            const auto v = [&](const char *k) { return e.params.value(QLatin1String(k)).at(local); };
            QMap<QString, QString> curves;
            for (auto it = e.colors.begin(); it != e.colors.end(); ++it)
                if (it.key().startsWith(QLatin1String("curve.")))
                    curves[it.key().mid(6)] = it.value();
            in = adjust(cb, in, v, curves, e.colors.value("lut"), toSeconds(local), e.params.value("intensity", Param{1, {}}).at(local));
            continue;
        }
        const EffectSpec *spec = effectSpec(e.type);
        if (!spec)
            continue; // from a newer version; leave the picture alone
        const std::shared_ptr<Target> original = in;
        for (int pass = 0; pass < spec->passes; ++pass) {
            const double k = spec->passScale.value(pass, 1);
            auto out = acquire(k == 1 ? original->size : QSize(int(std::ceil(original->size.width() * k)), int(std::ceil(original->size.height() * k))));
            Uniforms u;
            u.set(0, out->size.width(), out->size.height(), double(original->size.width()) / original->size.height(), seedOf(e.uid));
            u.set(1, toSeconds(local), c.duration > 0 ? double(local) / c.duration : 0, pass);
            fillEffect(u.f, *spec, e.params, e.colors, local);
            draw(cb, *out, false, spec->shader(), {in->tex.get(), original->tex.get()}, u, false, true);
            in = out;
        }
    }
    return in;
}

std::shared_ptr<Compositor::Target> Compositor::layerContent(QRhiCommandBuffer *cb, const Scene &, const SceneLayer &l, double scale)
{
    const Picture &p = *l.picture;
    const Clip &c = l.clip;
    const bool text = c.type == ClipType::Text;
    const double cl = text ? 0 : c.value("cropL", l.local), cr = text ? 0 : c.value("cropR", l.local);
    const double ct = text ? 0 : c.value("cropT", l.local), cb_ = text ? 0 : c.value("cropB", l.local);
    const double cw = std::max(0.01, 1 - cl - cr), ch = std::max(0.01, 1 - ct - cb_);

    // Work at the size the layer is seen at, but never above its own resolution.
    // The largest key counts, so an animated zoom does not reallocate every frame.
    QSize size(p.displayWidth(), p.displayHeight());
    if (!text) {
        double zoom = c.value("scale", l.local);
        if (const auto it = c.params.constFind("scale"); it != c.params.constEnd())
            for (const Keyframe &k : it->keys)
                zoom = std::max(zoom, k.v);
        const double srcW = p.displayWidth() * cw, k = std::min(1.0, l.size.width() * std::max(zoom, 0.02) * scale / srcW);
        size = QSize(std::max(2, int(std::lround(srcW * k))), std::max(2, int(std::lround(p.displayHeight() * ch * k))));
        const int cap = std::min(4096, m_rhi->resourceLimit(QRhi::TextureSizeMax));
        if (std::max(size.width(), size.height()) > cap)
            size.scale(cap, cap, Qt::KeepAspectRatio);
    }

    if (!m_updates)
        m_updates = m_rhi->nextResourceUpdateBatch();
    Planes &pl = upload(c.id, l.picture);
    Uniforms u;
    u.set(0, size.width(), size.height(), p.displayWidth(), p.displayHeight());
    u.set(2, cl, ct, cw, ch);
    u.set(3, int(p.format), p.sampleScale, p.fullRange ? 1 : 0, p.matrix);
    u.set(4, p.rotation / 90, c.flipH ? 1 : 0, c.flipV ? 1 : 0, int(p.transfer));
    const QColor key(c.chromaColor);
    u.set(5, key.redF(), key.greenF(), key.blueF(), c.chromaKey ? 1 : 0);
    u.set(6, c.value("keySimilarity", l.local), c.value("keySmooth", l.local), c.value("keySpill", l.local), p.premultiplied ? 1 : 0);
    u.set(7, l.steady.a, l.steady.b, l.steady.tx, l.steady.ty);
    u.set(8, double(p.displayWidth()) / p.displayHeight());
    auto out = acquire(size);
    draw(cb, *out, false, QStringLiteral("source"), {pl.tex[0].get(), pl.tex[1] ? pl.tex[1].get() : m_white.get(), pl.tex[2] ? pl.tex[2].get() : m_white.get()}, u);
    out = adjust(cb, out, [&](const char *k) { return c.value(QLatin1String(k), l.local); }, c.curves, c.lut, toSeconds(l.local), 1);
    return effects(cb, out, c, l.local);
}

// Maps the unit square of the layer onto the canvas.
static QTransform layerTransform(const Scene &s, const SceneLayer &l, Ticks local)
{
    const Clip &c = l.clip;
    const AnimState a = evalAnimation(c, local);
    const double z = c.value("scale", local) * a.scale;
    QTransform t;
    t.translate(s.canvas.width() * (0.5 + c.value("x", local) + a.dx), s.canvas.height() * (0.5 + c.value("y", local) + a.dy));
    t.rotate(c.value("rotation", local) + a.rotation);
    t.scale(std::max(z, 1e-5), std::max(z, 1e-5));
    t.translate(-l.size.width() / 2, -l.size.height() / 2);
    t.scale(l.size.width(), l.size.height());
    return t;
}

void Compositor::place(QRhiCommandBuffer *cb, std::shared_ptr<Target> &canvas, const Scene &s, const SceneLayer &l, double scale)
{
    if (!l.picture)
        return;
    const Clip &c = l.clip;
    const double opacity = std::clamp(c.value("opacity", l.local) * evalAnimation(c, l.local).opacity, 0.0, 1.0);
    if (opacity <= 0)
        return;
    const auto content = layerContent(cb, s, l, scale);

    const QTransform now = layerTransform(s, l, l.local).inverted();
    QTransform before = now;
    int samples = 1;
    if (const double mb = c.value("motionBlur", l.local); mb > 0) {
        before = layerTransform(s, l, l.local - Ticks(double(s.fps.frame()) * mb * 1.5)).inverted();
        if (before != now)
            samples = 16;
    }
    int mode = 0;
    for (int i = 1; i < int(std::size(kBlendModes)); ++i)
        if (c.blend == QLatin1String(kBlendModes[i]))
            mode = i;
    static const char *masks[] = {"", "rect", "ellipse", "linear", "mirror", "heart", "star"};
    int mask = 0;
    for (int i = 1; i < int(std::size(masks)); ++i)
        if (c.mask.type == QLatin1String(masks[i]))
            mask = i;

    Uniforms u;
    u.set(0, s.canvas.width(), s.canvas.height(), l.size.width(), l.size.height());
    u.set(1, 0, 0, canvas->size.height());
    u.set(2, now.m11(), now.m21(), now.m12(), now.m22());
    u.set(3, now.dx(), now.dy(), before.dx(), before.dy());
    u.set(4, before.m11(), before.m21(), before.m12(), before.m22());
    u.set(5, opacity, mode, samples, mode > 0 ? 1 : 0);
    const double aspect = l.size.width() / l.size.height(), ang = c.value("maskRotation", l.local) * M_PI / 180;
    u.set(6, mask, c.mask.invert ? 1 : 0, c.value("maskFeather", l.local), c.value("maskRound", l.local));
    u.set(7, c.value("maskX", l.local) * aspect / 2, c.value("maskY", l.local) / 2, c.value("maskW", l.local) * aspect / 2, c.value("maskH", l.local) / 2);
    u.set(8, std::cos(ang), std::sin(ang));
    if (mode == 0) {
        draw(cb, *canvas, true, QStringLiteral("composite"), {content->tex.get()}, u, true);
    } else { // needs to read what is below
        auto next = acquire(canvas->size);
        draw(cb, *next, false, QStringLiteral("composite"), {content->tex.get(), canvas->tex.get()}, u);
        canvas = next;
    }
}

QRhiTexture *Compositor::render(QRhiCommandBuffer *cb, const Scene &s, QSize output, bool transparent)
{
    ++m_frame;
    m_slot = 0;
    m_result.reset();
    m_inFlight.clear();
    if (!m_updates)
        m_updates = m_rhi->nextResourceUpdateBatch();
    if (m_frame == 1)
        m_updates->uploadTexture(m_white.get(), [] { QImage i(1, 1, QImage::Format_RGBA8888); i.fill(Qt::white); return i; }());

    const double scale = double(output.height()) / s.canvas.height();
    auto canvas = acquire(output);
    clear(cb, *canvas, transparent ? QColor(Qt::transparent) : s.background);
    for (const SceneItem &item : s.items) {
        if (item.kind == SceneItem::Effects) {
            canvas = effects(cb, canvas, item.a.clip, item.a.local);
        } else if (item.kind == SceneItem::Layer) {
            place(cb, canvas, s, item.a, scale);
        } else {
            auto from = acquire(output), to = std::shared_ptr<Target>();
            clear(cb, *from, Qt::transparent);
            to = acquire(output);
            clear(cb, *to, Qt::transparent);
            place(cb, from, s, item.a, scale);
            place(cb, to, s, item.b, scale);
            const Transition &tr = item.b.clip.transition;
            const EffectSpec *spec = effectSpec(tr.type, true);
            if (!spec)
                spec = effectSpec(QStringLiteral("fade"), true);
            Uniforms u;
            u.set(0, output.width(), output.height(), double(output.width()) / output.height(), seedOf(item.b.clip.id));
            u.set(1, item.seconds, item.progress);
            fillEffect(u.f, *spec, tr.params, tr.colors, 0);
            auto mixed = acquire(output);
            draw(cb, *mixed, false, spec->shader(), {from->tex.get(), to->tex.get()}, u, false, true);
            Uniforms w; // lay the result over the canvas
            w.set(0, 1, 1, 1, 1);
            w.set(1, 0, 0, output.height());
            w.set(2, 1, 0, 0, 1);
            w.set(4, 1, 0, 0, 1);
            w.set(5, 1, 0, 1);
            draw(cb, *canvas, true, QStringLiteral("composite"), {mixed->tex.get()}, w, true);
        }
    }
    m_result = canvas;

    // Give back memory that has not been needed for a while.
    std::erase_if(m_targets, [&](const auto &t) { return t.use_count() == 1 && m_frame - t->lastUse > 60; });
    std::erase_if(m_planes, [&](const auto &p) { return m_frame - p.second->lastUse > 60; });
    if (m_tables.size() > 64)
        m_tables.clear();
    return m_result->tex.get();
}

void Compositor::present(QRhiCommandBuffer *cb, QRhiRenderTarget *rt, QRhiTexture *canvas, const Present &o)
{
    Uniforms u;
    u.set(0, o.targetSize.width(), o.targetSize.height());
    // Qt shows render targets the natural way up; read-back wants row 0 on top.
    const bool up = o.toScreen ? m_rhi->isYUpInNDC() : m_rhi->isYUpInNDC() != m_rhi->isYUpInFramebuffer();
    u.set(1, 0, 0, 0, up ? 1 : -1);
    u.set(2, o.rect.x(), o.rect.y(), o.rect.width(), o.rect.height());
    u.set(3, o.outside.redF(), o.outside.greenF(), o.outside.blueF(), o.outside.alphaF());
    u.set(4, o.straightAlpha ? 1 : 0, 1);
    draw(cb, rt, true, QStringLiteral("present"), {canvas}, u, false, false);
}

// ---------------------------------------------------------------------------

OffscreenRenderer::~OffscreenRenderer()
{
    m_rt.reset();
    m_rp.reset();
    m_out.reset();
    m_compositor.reset();
}

std::unique_ptr<OffscreenRenderer> OffscreenRenderer::create(QString *error)
{
    std::unique_ptr<OffscreenRenderer> r(new OffscreenRenderer);
#if defined(Q_OS_WIN)
    QRhiD3D11InitParams params;
    r->m_rhi.reset(QRhi::create(QRhi::D3D11, &params));
    if (!r->m_rhi) // no usable graphics driver: Windows' software renderer still works
        r->m_rhi.reset(QRhi::create(QRhi::D3D11, &params, QRhi::PreferSoftwareRenderer));
#elif defined(Q_OS_DARWIN)
    QRhiMetalInitParams params;
    r->m_rhi.reset(QRhi::create(QRhi::Metal, &params));
#endif
    if (!r->m_rhi) {
        if (error)
            *error = QStringLiteral("No graphics device is available for rendering.");
        return nullptr;
    }
    r->m_compositor = std::make_unique<Compositor>(r->m_rhi.get());
    return r;
}

QString OffscreenRenderer::deviceName() const { return QString::fromUtf8(m_rhi->driverInfo().deviceName); }

QByteArray OffscreenRenderer::render(const Scene &scene, QSize output, bool transparent)
{
    if (!m_out || m_out->pixelSize() != output) {
        m_rt.reset();
        m_rp.reset();
        m_out.reset(m_rhi->newTexture(QRhiTexture::RGBA8, output, 1, QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
        m_out->create();
        m_rt.reset(m_rhi->newTextureRenderTarget({QRhiColorAttachment(m_out.get())}));
        m_rp.reset(m_rt->newCompatibleRenderPassDescriptor());
        m_rt->setRenderPassDescriptor(m_rp.get());
        m_rt->create();
    }
    QRhiCommandBuffer *cb = nullptr;
    if (m_rhi->beginOffscreenFrame(&cb) != QRhi::FrameOpSuccess)
        return {};
    QRhiTexture *canvas = m_compositor->render(cb, scene, output, transparent);
    Compositor::Present p;
    p.targetSize = output;
    p.straightAlpha = transparent;
    m_compositor->present(cb, m_rt.get(), canvas, p);
    QRhiReadbackResult result;
    QRhiResourceUpdateBatch *u = m_rhi->nextResourceUpdateBatch();
    u->readBackTexture(QRhiReadbackDescription(m_out.get()), &result);
    cb->resourceUpdate(u);
    if (m_rhi->endOffscreenFrame() != QRhi::FrameOpSuccess)
        return {};
    return result.data;
}

QImage OffscreenRenderer::renderImage(const Scene &scene, QSize output, bool transparent)
{
    const QByteArray d = render(scene, output, transparent);
    if (d.size() < qsizetype(output.width()) * output.height() * 4)
        return {};
    return QImage(reinterpret_cast<const uchar *>(d.constData()), output.width(), output.height(), output.width() * 4, QImage::Format_RGBA8888).copy();
}

} // namespace cutora
