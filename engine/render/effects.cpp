#include "effects.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>
#include <numeric>

namespace cutora {

const QList<EffectSpec> &effectSpecs()
{
    static const QList<EffectSpec> specs = [] {
        QList<EffectSpec> out;
        QFile f(QStringLiteral(":/cutora/effects.json"));
        if (!f.open(QIODevice::ReadOnly))
            qFatal("effects.json is missing from the program");
        for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll())["effects"].toArray()) {
            EffectSpec s;
            s.id = v["id"].toString();
            s.label = v["label"].toString();
            s.category = v["category"].toString();
            s.transition = v["kind"].toString() == "transition";
            s.passes = v["passes"].toInt(1);
            for (const QJsonValue &p : v["params"].toArray())
                s.params.append({p["id"].toString(), p["label"].toString(), QStringLiteral("effect"), p["min"].toDouble(), p["max"].toDouble(),
                                 p["default"].toDouble(), p["scale"].toDouble(1), p["unit"].toString()});
            for (const QJsonValue &c : v["colors"].toArray())
                s.colors.append({c["id"].toString(), c["label"].toString(), c["default"].toString()});
            for (const QJsonValue &p : v["passScale"].toArray())
                s.passScale.append(p.toDouble());
            out.append(s);
        }
        return out;
    }();
    return specs;
}

const EffectSpec *effectSpec(const QString &id, bool transition)
{
    for (const EffectSpec &s : effectSpecs())
        if (s.id == id && s.transition == transition)
            return &s;
    return nullptr;
}

Effect makeEffect(const EffectSpec &spec)
{
    Effect e;
    e.uid = newId();
    e.type = spec.id;
    for (const ParamSpec &p : spec.params)
        e.params.insert(p.id, Param{p.def, {}});
    for (const auto &c : spec.colors)
        e.colors.insert(c.id, c.def);
    return e;
}

Transition makeTransition(const EffectSpec &spec, Ticks duration)
{
    const Effect e = makeEffect(spec);
    return {spec.id, duration, e.params, e.colors};
}

Lut loadCube(const QString &path, QString *error)
{
    auto fail = [&](const QString &m) {
        if (error)
            *error = m;
        return Lut{};
    };
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return fail(QStringLiteral("The LUT file cannot be opened."));
    int n = 0;
    float lo[3] = {0, 0, 0}, hi[3] = {1, 1, 1};
    std::vector<float> v;
    while (!f.atEnd()) {
        const QList<QByteArray> w = f.readLine().simplified().split(' ');
        if (w.first().isEmpty() || w.first().startsWith('#') || w.first() == "TITLE")
            continue;
        if (w.first() == "LUT_3D_SIZE") {
            n = w.value(1).toInt();
            if (n < 2 || n > 64)
                return fail(QStringLiteral("LUT sizes from 2 to 64 are supported."));
            v.reserve(size_t(n) * n * n * 3);
        } else if (w.first() == "LUT_1D_SIZE") {
            return fail(QStringLiteral("One-dimensional LUTs are not supported. Choose a 3D LUT."));
        } else if (w.first() == "DOMAIN_MIN" && w.size() > 3) {
            for (int i = 0; i < 3; ++i) lo[i] = w[i + 1].toFloat();
        } else if (w.first() == "DOMAIN_MAX" && w.size() > 3) {
            for (int i = 0; i < 3; ++i) hi[i] = w[i + 1].toFloat();
        } else if (w.size() >= 3) {
            bool ok[3];
            const float c[3] = {w[0].toFloat(&ok[0]), w[1].toFloat(&ok[1]), w[2].toFloat(&ok[2])};
            if (ok[0] && ok[1] && ok[2])
                v.insert(v.end(), c, c + 3);
        }
    }
    if (n == 0 || v.size() != size_t(n) * n * n * 3)
        return fail(QStringLiteral("This is not a complete .cube LUT."));
    if (lo[0] != 0 || lo[1] != 0 || lo[2] != 0 || hi[0] != 1 || hi[1] != 1 || hi[2] != 1)
        return fail(QStringLiteral("LUTs with a custom input range are not supported."));
    Lut l{n, std::vector<float>(size_t(n) * n * n * 4, 1.f)};
    for (int b = 0; b < n; ++b)
        for (int g = 0; g < n; ++g)
            for (int r = 0; r < n; ++r)
                std::copy_n(&v[(size_t(b) * n * n + g * n + r) * 3], 3, &l.rgba[(size_t(g) * n * n + b * n + r) * 4]);
    return l;
}

QList<QPointF> parseCurve(const QString &s)
{
    QList<QPointF> p;
    for (const QString &part : s.split(';', Qt::SkipEmptyParts)) {
        const QStringList xy = part.split(',');
        if (xy.size() == 2)
            p.append({std::clamp(xy[0].toDouble(), 0.0, 1.0), std::clamp(xy[1].toDouble(), 0.0, 1.0)});
    }
    std::sort(p.begin(), p.end(), [](QPointF a, QPointF b) { return a.x() < b.x(); });
    return p;
}

std::array<float, 256> bakeCurve(const QString &s)
{
    std::array<float, 256> out;
    const QList<QPointF> p = parseCurve(s);
    if (p.size() < 2) {
        for (int i = 0; i < 256; ++i)
            out[i] = float(i) / 255;
        return out;
    }
    // Monotone cubic interpolation (Fritsch-Carlson).
    const int n = p.size();
    std::vector<double> d(n - 1), m(n);
    for (int i = 0; i < n - 1; ++i)
        d[i] = (p[i + 1].y() - p[i].y()) / std::max(p[i + 1].x() - p[i].x(), 1e-6);
    m[0] = d[0];
    m[n - 1] = d[n - 2];
    for (int i = 1; i < n - 1; ++i)
        m[i] = d[i - 1] * d[i] <= 0 ? 0 : 2 * d[i - 1] * d[i] / (d[i - 1] + d[i]);
    for (int i = 0; i < 256; ++i) {
        const double x = i / 255.0;
        if (x <= p.first().x()) {
            out[i] = float(p.first().y());
        } else if (x >= p.last().x()) {
            out[i] = float(p.last().y());
        } else {
            int k = 0;
            while (x > p[k + 1].x())
                ++k;
            const double h = std::max(p[k + 1].x() - p[k].x(), 1e-6), t = (x - p[k].x()) / h, t2 = t * t, t3 = t2 * t;
            out[i] = float(std::clamp((2 * t3 - 3 * t2 + 1) * p[k].y() + (t3 - 2 * t2 + t) * h * m[k] + (-2 * t3 + 3 * t2) * p[k + 1].y() + (t3 - t2) * h * m[k + 1], 0.0, 1.0));
        }
    }
    return out;
}

} // namespace cutora
