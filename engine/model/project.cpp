#include "project.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QUuid>
#include <algorithm>

namespace cutora {

QString newId() { return QUuid::createUuid().toString(QUuid::Id128).left(12); }

double ease(Easing e, double t)
{
    t = std::clamp(t, 0.0, 1.0);
    switch (e) {
    case Easing::Linear: return t;
    case Easing::EaseIn: return t * t * t;
    case Easing::EaseOut: return 1 - std::pow(1 - t, 3);
    case Easing::EaseInOut: return t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2;
    case Easing::Hold: return 0;
    }
    return t;
}

double Param::at(Ticks t) const
{
    if (keys.isEmpty())
        return v;
    if (t <= keys.first().t)
        return keys.first().v;
    if (t >= keys.last().t)
        return keys.last().v;
    auto next = std::upper_bound(keys.begin(), keys.end(), t, [](Ticks a, const Keyframe &k) { return a < k.t; });
    const Keyframe &b = *next, &a = *(next - 1);
    return a.v + (b.v - a.v) * ease(a.easing, double(t - a.t) / double(b.t - a.t));
}

int Param::keyIndexNear(Ticks t, Ticks tolerance) const
{
    int best = -1;
    Ticks bestDist = tolerance + 1;
    for (int i = 0; i < keys.size(); ++i) {
        const Ticks d = std::abs(keys[i].t - t);
        if (d < bestDist) {
            best = i;
            bestDist = d;
        }
    }
    return best;
}

void Param::setKey(Ticks t, double value, Ticks tolerance, Easing e)
{
    if (int i = keyIndexNear(t, tolerance); i >= 0) {
        keys[i].v = value;
        return;
    }
    auto it = std::lower_bound(keys.begin(), keys.end(), t, [](const Keyframe &k, Ticks a) { return k.t < a; });
    keys.insert(it, Keyframe{t, value, e});
}

const QList<ParamSpec> &clipParamSpecs()
{
    static const QList<ParamSpec> specs = [] {
        QList<ParamSpec> s{
            {"x", "Position X", "transform", -2, 2, 0, 100, "%"},
            {"y", "Position Y", "transform", -2, 2, 0, 100, "%"},
            {"scale", "Scale", "transform", 0.01, 5, 1, 100, "%"},
            {"rotation", "Rotation", "transform", -360, 360, 0, 1, "°"},
            {"opacity", "Opacity", "transform", 0, 1, 1, 100, "%"},
            {"motionBlur", "Motion blur", "transform", 0, 1, 0, 100, "%"},
            {"cropL", "Left", "crop", 0, 0.95, 0, 100, "%"},
            {"cropR", "Right", "crop", 0, 0.95, 0, 100, "%"},
            {"cropT", "Top", "crop", 0, 0.95, 0, 100, "%"},
            {"cropB", "Bottom", "crop", 0, 0.95, 0, 100, "%"},
            {"maskX", "Mask X", "mask", -1, 1, 0, 100, "%"},
            {"maskY", "Mask Y", "mask", -1, 1, 0, 100, "%"},
            {"maskW", "Width", "mask", 0.01, 2, 0.5, 100, "%"},
            {"maskH", "Height", "mask", 0.01, 2, 0.5, 100, "%"},
            {"maskRotation", "Rotation", "mask", -180, 180, 0, 1, "°"},
            {"maskFeather", "Feather", "mask", 0, 1, 0.02, 100, "%"},
            {"maskRound", "Corners", "mask", 0, 1, 0, 100, "%"},
            {"keySimilarity", "Strength", "chroma", 0, 1, 0.35, 100, "%"},
            {"keySmooth", "Edge softness", "chroma", 0, 1, 0.12, 100, "%"},
            {"keySpill", "Spill removal", "chroma", 0, 1, 0.5, 100, "%"},
            {"exposure", "Exposure", "color", -1, 1, 0, 100, ""},
            {"brightness", "Brightness", "color", -1, 1, 0, 100, ""},
            {"contrast", "Contrast", "color", -1, 1, 0, 100, ""},
            {"highlights", "Highlights", "color", -1, 1, 0, 100, ""},
            {"shadows", "Shadows", "color", -1, 1, 0, 100, ""},
            {"saturation", "Saturation", "color", -1, 1, 0, 100, ""},
            {"vibrance", "Vibrance", "color", -1, 1, 0, 100, ""},
            {"temperature", "Temperature", "color", -1, 1, 0, 100, ""},
            {"tint", "Tint", "color", -1, 1, 0, 100, ""},
            {"hue", "Hue", "color", -180, 180, 0, 1, "°"},
            {"fade", "Fade", "color", 0, 1, 0, 100, ""},
            {"sharpness", "Sharpness", "color", 0, 1, 0, 100, ""},
            {"vignette", "Vignette", "color", -1, 1, 0, 100, ""},
            {"grain", "Grain", "color", 0, 1, 0, 100, ""},
            {"lutAmount", "LUT strength", "lut", 0, 1, 1, 100, "%"},
            {"stabilise", "Stabilise", "stabilise", 0, 1, 0, 100, "%", false},
            {"volume", "Volume", "audio", 0, 4, 1, 100, "%"},
            {"pan", "Balance", "audio", -1, 1, 0, 100, ""},
            {"fadeIn", "Fade in", "audio", 0, 10, 0, 1, "s", false},
            {"fadeOut", "Fade out", "audio", 0, 10, 0, 1, "s", false},
            {"pitch", "Pitch", "audio", -12, 12, 0, 1, "st", false},
            {"denoise", "Reduce noise", "audio", 0, 1, 0, 100, "%", false},
            {"enhance", "Enhance voice", "audio", 0, 1, 0, 100, "%", false},
            {"compress", "Compressor", "audio", 0, 1, 0, 100, "%", false},
            {"eqLow", "Bass", "audio", -18, 18, 0, 1, "dB", false},
            {"eqMid", "Mid", "audio", -18, 18, 0, 1, "dB", false},
            {"eqHigh", "Treble", "audio", -18, 18, 0, 1, "dB", false},
        };
        for (const char *w : {"lift", "gamma", "gain"})
            for (const char *c : {"R", "G", "B"})
                s.append({QString::fromLatin1(w) + QLatin1String(c), QLatin1String(c), QLatin1String(w), -1, 1, 0, 100, ""});
        static const char *bands[] = {"Red", "Orange", "Yellow", "Green", "Aqua", "Blue", "Purple", "Magenta"};
        for (const char *b : bands)
            for (const char *c : {"Hue", "Sat", "Lum"})
                s.append({QStringLiteral("hsl") + QLatin1String(b) + QLatin1String(c), QLatin1String(c), QStringLiteral("hsl"), -1, 1, 0, 100, ""});
        return s;
    }();
    return specs;
}

const ParamSpec *clipParamSpec(const QString &id)
{
    static const QHash<QString, const ParamSpec *> index = [] {
        QHash<QString, const ParamSpec *> h;
        for (const ParamSpec &s : clipParamSpecs())
            h.insert(s.id, &s);
        return h;
    }();
    return index.value(id);
}

double Clip::value(const QString &param, Ticks local) const
{
    if (auto it = params.constFind(param); it != params.constEnd())
        return it->at(local);
    const ParamSpec *s = clipParamSpec(param);
    return s ? s->def : 0;
}

namespace {
// Integral of the piecewise linear speed curve from 0 to x (both 0..1).
double curveIntegral(const QList<QPointF> &c, double x)
{
    double sum = 0;
    if (c.first().x() > 0) // flat before the first point
        sum += std::min(x, c.first().x()) * c.first().y();
    for (int i = 0; i + 1 < c.size() && x > c[i].x(); ++i) {
        const double w = c[i + 1].x() - c[i].x();
        if (w <= 0)
            continue;
        const double u = std::min(x, c[i + 1].x()) - c[i].x();
        sum += u * c[i].y() + (c[i + 1].y() - c[i].y()) * u * u / (2 * w);
    }
    if (x > c.last().x())
        sum += (x - c.last().x()) * c.last().y();
    return sum;
}
} // namespace

double Clip::averageSpeed() const { return speedCurve.size() < 2 ? speed : curveIntegral(speedCurve, 1.0); }

Ticks Clip::sourceOffset(Ticks local) const
{
    if (speedCurve.size() < 2 || duration <= 0)
        return speed == 1 ? local : Ticks(std::llround(double(local) * speed));
    const double x = double(local) / double(duration);
    if (x < 0)
        return Ticks(std::llround(double(local) * speedCurve.first().y()));
    if (x > 1)
        return Ticks(std::llround(double(duration) * curveIntegral(speedCurve, 1) + double(local - duration) * speedCurve.last().y()));
    return Ticks(std::llround(double(duration) * curveIntegral(speedCurve, x)));
}

Ticks Clip::sourceTime(Ticks local) const
{
    if (freeze)
        return srcIn;
    return reverse ? srcIn + sourceSpan() - sourceOffset(local) : srcIn + sourceOffset(local);
}

int Track::indexOf(const QString &clipId) const
{
    for (int i = 0; i < clips.size(); ++i)
        if (clips[i].id == clipId)
            return i;
    return -1;
}

Ticks Project::duration() const
{
    Ticks d = 0;
    for (const Track &t : tracks)
        if (!t.clips.isEmpty())
            d = std::max(d, t.clips.last().end());
    return d;
}

ClipRef Project::find(const QString &clipId) const
{
    for (int t = 0; t < tracks.size(); ++t)
        if (int c = tracks[t].indexOf(clipId); c >= 0)
            return {t, c};
    return {};
}

const Clip *Project::clip(const QString &clipId) const
{
    const ClipRef r = find(clipId);
    return r ? &tracks[r.track].clips[r.clip] : nullptr;
}

Clip *Project::clip(const QString &clipId)
{
    const ClipRef r = find(clipId);
    return r ? &tracks[r.track].clips[r.clip] : nullptr;
}

const Media *Project::mediaById(const QString &mediaId) const
{
    for (const Media &m : media)
        if (m.id == mediaId)
            return &m;
    return nullptr;
}

Media *Project::mediaById(const QString &mediaId)
{
    for (Media &m : media)
        if (m.id == mediaId)
            return &m;
    return nullptr;
}

int Project::mainTrack() const
{
    for (int i = 0; i < tracks.size(); ++i)
        if (tracks[i].main)
            return i;
    return -1;
}

Project Project::create(const QString &name, int w, int h, FrameRate fps)
{
    Project p;
    p.id = newId();
    p.name = name;
    p.width = w;
    p.height = h;
    p.fps = fps;
    Track main;
    main.id = newId();
    main.main = true;
    p.tracks.append(main);
    return p;
}

bool transitionAt(const Track &track, int i, TransitionSpan *span)
{
    if (i <= 0 || i >= track.clips.size())
        return false;
    const Clip &b = track.clips[i], &a = track.clips[i - 1];
    if (b.transition.type.isEmpty() || a.end() != b.start)
        return false;
    // Never let a transition swallow more than half of either clip.
    const Ticks half = std::min({b.transition.duration / 2, a.duration / 2, b.duration / 2});
    if (half <= 0)
        return false;
    *span = {b.start - half, b.start + half, b.start};
    return true;
}

// ---- JSON -----------------------------------------------------------------
// Only values that differ from the defaults are written, which keeps files
// small and lets newer versions add fields without breaking older projects.
namespace {

template<class T> struct Names {
    T value;
    const char *name;
};
constexpr Names<Easing> kEasings[] = {{Easing::Linear, "linear"}, {Easing::EaseIn, "in"}, {Easing::EaseOut, "out"}, {Easing::EaseInOut, "inout"}, {Easing::Hold, "hold"}};
constexpr Names<ClipType> kClipTypes[] = {{ClipType::Media, "media"}, {ClipType::Text, "text"}, {ClipType::Effect, "effect"}};
constexpr Names<TrackKind> kTrackKinds[] = {{TrackKind::Video, "video"}, {TrackKind::Text, "text"}, {TrackKind::Effect, "effect"}, {TrackKind::Audio, "audio"}};
constexpr Names<MediaKind> kMediaKinds[] = {{MediaKind::Video, "video"}, {MediaKind::Audio, "audio"}, {MediaKind::Image, "image"}};

template<class T, size_t N> QString nameOf(const Names<T> (&table)[N], T v)
{
    for (const auto &e : table)
        if (e.value == v)
            return QLatin1String(e.name);
    return {};
}
template<class T, size_t N> T valueOf(const Names<T> (&table)[N], const QString &s, T def)
{
    for (const auto &e : table)
        if (s == QLatin1String(e.name))
            return e.value;
    return def;
}

struct Writer {
    QJsonObject o;
    template<class T> void put(const char *k, const T &v, const T &def)
    {
        if (v != def)
            o[QLatin1String(k)] = QJsonValue(v);
    }
    void put(const char *k, const QJsonObject &v) { if (!v.isEmpty()) o[QLatin1String(k)] = v; }
    void put(const char *k, const QJsonArray &v) { if (!v.isEmpty()) o[QLatin1String(k)] = v; }
};

struct Reader {
    const QJsonObject &o;
    QJsonValue at(const char *k) const { return o.value(QLatin1String(k)); }
    void get(const char *k, QString &v) const { v = at(k).toString(v); }
    void get(const char *k, bool &v) const { v = at(k).toBool(v); }
    void get(const char *k, double &v) const { v = at(k).toDouble(v); if (!std::isfinite(v)) v = 0; }
    void get(const char *k, int &v) const { v = at(k).toInt(v); }
    void get(const char *k, qint64 &v) const { v = at(k).toInteger(v); }
};

QJsonObject paramsToJson(const ParamMap &m)
{
    QJsonObject o;
    for (auto it = m.begin(); it != m.end(); ++it) {
        if (!it->animated()) {
            o[it.key()] = it->v;
            continue;
        }
        QJsonArray keys;
        for (const Keyframe &k : it->keys)
            keys.append(QJsonArray{k.t, k.v, nameOf(kEasings, k.easing)});
        o[it.key()] = QJsonObject{{"v", it->v}, {"keys", keys}};
    }
    return o;
}

ParamMap paramsFromJson(const QJsonObject &o)
{
    ParamMap m;
    for (auto it = o.begin(); it != o.end(); ++it) {
        Param p;
        if (it->isObject()) {
            const QJsonObject po = it->toObject();
            p.v = po["v"].toDouble();
            for (const QJsonValue &kv : po["keys"].toArray()) {
                const QJsonArray a = kv.toArray();
                p.keys.append({a.at(0).toInteger(), a.at(1).toDouble(), valueOf(kEasings, a.at(2).toString(), Easing::EaseInOut)});
            }
            std::sort(p.keys.begin(), p.keys.end(), [](auto &a, auto &b) { return a.t < b.t; });
        } else {
            p.v = it->toDouble();
        }
        m.insert(it.key(), p);
    }
    return m;
}

QJsonObject stringsToJson(const QMap<QString, QString> &m)
{
    QJsonObject o;
    for (auto it = m.begin(); it != m.end(); ++it)
        o[it.key()] = it.value();
    return o;
}

QMap<QString, QString> stringsFromJson(const QJsonObject &o)
{
    QMap<QString, QString> m;
    for (auto it = o.begin(); it != o.end(); ++it)
        m.insert(it.key(), it->toString());
    return m;
}

// Lists each scalar field once for both directions.
template<class IO, class S> void textFields(IO &&f, S &t, const TextStyle &d)
{
    f("text", t.text, d.text); f("font", t.font, d.font); f("size", t.size, d.size);
    f("bold", t.bold, d.bold); f("italic", t.italic, d.italic); f("underline", t.underline, d.underline);
    f("uppercase", t.uppercase, d.uppercase); f("color", t.color, d.color); f("color2", t.color2, d.color2);
    f("strokeWidth", t.strokeWidth, d.strokeWidth); f("strokeColor", t.strokeColor, d.strokeColor);
    f("shadowOpacity", t.shadowOpacity, d.shadowOpacity); f("shadowDistance", t.shadowDistance, d.shadowDistance);
    f("shadowBlur", t.shadowBlur, d.shadowBlur); f("shadowAngle", t.shadowAngle, d.shadowAngle);
    f("shadowColor", t.shadowColor, d.shadowColor); f("glow", t.glow, d.glow); f("glowColor", t.glowColor, d.glowColor);
    f("bgOpacity", t.bgOpacity, d.bgOpacity); f("bgRadius", t.bgRadius, d.bgRadius);
    f("bgPadding", t.bgPadding, d.bgPadding); f("bgColor", t.bgColor, d.bgColor);
    f("letterSpacing", t.letterSpacing, d.letterSpacing); f("lineSpacing", t.lineSpacing, d.lineSpacing);
    f("align", t.align, d.align); f("maxWidth", t.maxWidth, d.maxWidth);
    f("wordMode", t.wordMode, d.wordMode); f("highlightColor", t.highlightColor, d.highlightColor);
}

QJsonObject textToJson(const TextStyle &t)
{
    Writer w;
    textFields([&](const char *k, const auto &v, const auto &def) { w.put(k, v, def); }, t, TextStyle{});
    w.o["text"] = t.text;
    QJsonArray words;
    for (const Word &x : t.words)
        words.append(QJsonArray{x.text, x.start, x.end});
    w.put("words", words);
    return w.o;
}

TextStyle textFromJson(const QJsonObject &o)
{
    TextStyle t;
    Reader r{o};
    textFields([&](const char *k, auto &v, const auto &) { r.get(k, v); }, t, TextStyle{});
    for (const QJsonValue &v : o["words"].toArray()) {
        const QJsonArray a = v.toArray();
        t.words.append({a.at(0).toString(), a.at(1).toInteger(), a.at(2).toInteger()});
    }
    return t;
}

QJsonObject animToJson(const Animation &a)
{
    return a.type.isEmpty() ? QJsonObject{} : QJsonObject{{"type", a.type}, {"duration", a.duration}};
}
Animation animFromJson(const QJsonObject &o)
{
    Animation a;
    Reader r{o};
    r.get("type", a.type);
    r.get("duration", a.duration);
    return a;
}

template<class IO, class S> void clipFields(IO &&f, S &c, const Clip &d)
{
    f("id", c.id, d.id); f("name", c.name, d.name); f("media", c.mediaId, d.mediaId);
    f("start", c.start, d.start); f("duration", c.duration, d.duration); f("srcIn", c.srcIn, d.srcIn);
    f("speed", c.speed, d.speed); f("reverse", c.reverse, d.reverse); f("freeze", c.freeze, d.freeze);
    f("keepPitch", c.keepPitch, d.keepPitch); f("blend", c.blend, d.blend);
    f("flipH", c.flipH, d.flipH); f("flipV", c.flipV, d.flipV);
    f("mask", c.mask.type, d.mask.type); f("maskInvert", c.mask.invert, d.mask.invert);
    f("chromaKey", c.chromaKey, d.chromaKey); f("chromaColor", c.chromaColor, d.chromaColor);
    f("lut", c.lut, d.lut); f("muted", c.muted, d.muted); f("group", c.groupId, d.groupId); f("link", c.linkId, d.linkId);
}

} // namespace

QJsonObject effectToJson(const Effect &e)
{
    QJsonObject o{{"uid", e.uid}, {"type", e.type}, {"params", paramsToJson(e.params)}};
    if (!e.enabled)
        o["enabled"] = false;
    if (!e.colors.isEmpty())
        o["colors"] = stringsToJson(e.colors);
    return o;
}

Effect effectFromJson(const QJsonObject &o)
{
    return {o["uid"].toString(newId()), o["type"].toString(), o["enabled"].toBool(true),
            paramsFromJson(o["params"].toObject()), stringsFromJson(o["colors"].toObject())};
}

QJsonObject clipToJson(const Clip &c)
{
    Writer w;
    clipFields([&](const char *k, const auto &v, const auto &def) { w.put(k, v, def); }, c, Clip{});
    w.o["type"] = nameOf(kClipTypes, c.type);
    w.put("params", paramsToJson(c.params));
    w.put("curves", stringsToJson(c.curves));
    QJsonArray fx, sc;
    for (const Effect &e : c.effects)
        fx.append(effectToJson(e));
    for (const QPointF &p : c.speedCurve)
        sc.append(QJsonArray{p.x(), p.y()});
    w.put("effects", fx);
    w.put("speedCurve", sc);
    if (c.type == ClipType::Text)
        w.put("text", textToJson(c.text));
    w.put("animIn", animToJson(c.animIn));
    w.put("animOut", animToJson(c.animOut));
    w.put("animLoop", animToJson(c.animLoop));
    if (!c.transition.type.isEmpty())
        w.o["transition"] = QJsonObject{{"type", c.transition.type}, {"duration", c.transition.duration},
                                        {"params", paramsToJson(c.transition.params)}, {"colors", stringsToJson(c.transition.colors)}};
    return w.o;
}

Clip clipFromJson(const QJsonObject &o)
{
    Clip c;
    Reader r{o};
    clipFields([&](const char *k, auto &v, const auto &) { r.get(k, v); }, c, Clip{});
    c.type = valueOf(kClipTypes, o["type"].toString(), ClipType::Media);
    c.params = paramsFromJson(o["params"].toObject());
    c.curves = stringsFromJson(o["curves"].toObject());
    for (const QJsonValue &v : o["effects"].toArray())
        c.effects.append(effectFromJson(v.toObject()));
    for (const QJsonValue &v : o["speedCurve"].toArray())
        c.speedCurve.append({v.toArray().at(0).toDouble(), std::clamp(v.toArray().at(1).toDouble(), 0.05, 100.0)});
    c.speed = std::clamp(c.speed, 0.05, 100.0);
    if (c.type == ClipType::Text)
        c.text = textFromJson(o["text"].toObject());
    c.animIn = animFromJson(o["animIn"].toObject());
    c.animOut = animFromJson(o["animOut"].toObject());
    c.animLoop = animFromJson(o["animLoop"].toObject());
    const QJsonObject tr = o["transition"].toObject();
    c.transition.type = tr["type"].toString();
    c.transition.duration = tr["duration"].toInteger(kSecond / 2);
    c.transition.params = paramsFromJson(tr["params"].toObject());
    c.transition.colors = stringsFromJson(tr["colors"].toObject());
    if (c.id.isEmpty())
        c.id = newId();
    return c;
}

QJsonObject Project::toJson(const QString &projectDir) const
{
    QJsonArray jm, jt, jk;
    for (const Media &m : media) {
        QJsonObject o{{"id", m.id}, {"path", m.path}, {"name", m.name}, {"kind", nameOf(kMediaKinds, m.kind)},
                      {"duration", m.duration}, {"width", m.width}, {"height", m.height}, {"fps", m.fps},
                      {"hasAudio", m.hasAudio}, {"hasAlpha", m.hasAlpha}, {"codec", m.codec}, {"fileSize", m.fileSize}};
        if (!projectDir.isEmpty()) // lets a folder be moved between computers
            if (!m.path.startsWith(QLatin1String("content:"))) // an Android address is not a place on disk
                o["relative"] = QDir(projectDir).relativeFilePath(m.path);
        jm.append(o);
    }
    for (const Track &t : tracks) {
        QJsonArray jc;
        for (const Clip &c : t.clips)
        {
            QJsonObject jo = clipToJson(c);
            if (!projectDir.isEmpty() && !c.lut.isEmpty())
                jo["lutRelative"] = QDir(projectDir).relativeFilePath(c.lut);
            jc.append(jo);
        }
        QJsonObject o{{"id", t.id}, {"kind", nameOf(kTrackKinds, t.kind)}, {"clips", jc}};
        for (auto [k, v] : {std::pair{"main", t.main}, {"muted", t.muted}, {"hidden", t.hidden}, {"locked", t.locked}})
            if (v)
                o[QLatin1String(k)] = true;
        jt.append(o);
    }
    for (const Marker &m : markers)
        jk.append(QJsonObject{{"t", m.t}, {"label", m.label}, {"beat", m.beat}});
    return {{"format", "cutora-project"}, {"version", kVersion}, {"id", id}, {"name", name},
            {"width", width}, {"height", height}, {"fps", QJsonArray{fps.num, fps.den}},
            {"background", background}, {"media", jm}, {"tracks", jt}, {"markers", jk}};
}

bool Project::fromJson(const QJsonObject &o, Project *out, QString *error, const QString &projectDir)
{
    auto fail = [&](const QString &m) {
        if (error)
            *error = m;
        return false;
    };
    if (o["format"].toString() != QLatin1String("cutora-project"))
        return fail(QStringLiteral("This is not a Cutora project."));
    if (o["version"].toInt() > kVersion)
        return fail(QStringLiteral("This project was made with a newer version of Cutora."));

    Project p;
    p.id = o["id"].toString(newId());
    p.name = o["name"].toString(p.name);
    p.width = std::clamp(o["width"].toInt(1920), 16, 16384);
    p.height = std::clamp(o["height"].toInt(1080), 16, 16384);
    const QJsonArray f = o["fps"].toArray();
    p.fps = {f.at(0).toInt(30), f.at(1).toInt(1)};
    if (p.fps.num <= 0 || p.fps.den <= 0)
        p.fps = {30, 1};
    p.background = o["background"].toString(p.background);
    for (const QJsonValue &v : o["media"].toArray()) {
        const QJsonObject mo = v.toObject();
        Media m;
        m.id = mo["id"].toString();
        m.path = mo["path"].toString();
        m.name = mo["name"].toString();
        m.kind = valueOf(kMediaKinds, mo["kind"].toString(), MediaKind::Video);
        m.duration = mo["duration"].toInteger();
        m.width = mo["width"].toInt();
        m.height = mo["height"].toInt();
        m.fps = mo["fps"].toDouble();
        m.hasAudio = mo["hasAudio"].toBool();
        m.hasAlpha = mo["hasAlpha"].toBool();
        m.codec = mo["codec"].toString();
        m.fileSize = mo["fileSize"].toInteger();
        if (!projectDir.isEmpty() && !QFileInfo::exists(m.path) && mo.contains("relative")) {
            const QString moved = QDir::cleanPath(QDir(projectDir).filePath(mo["relative"].toString()));
            if (QFileInfo::exists(moved))
                m.path = moved;
        }
        p.media.append(m);
    }
    for (const QJsonValue &v : o["tracks"].toArray()) {
        const QJsonObject to = v.toObject();
        Track t;
        t.id = to["id"].toString(newId());
        t.kind = valueOf(kTrackKinds, to["kind"].toString(), TrackKind::Video);
        t.main = to["main"].toBool() && p.mainTrack() < 0;
        t.muted = to["muted"].toBool();
        t.hidden = to["hidden"].toBool();
        t.locked = to["locked"].toBool();
        for (const QJsonValue &c : to["clips"].toArray()) {
            Clip clip = clipFromJson(c.toObject());
            if (const QString near = c.toObject()["lutRelative"].toString(); !projectDir.isEmpty() && !near.isEmpty() && !QFileInfo::exists(clip.lut))
                if (const QString moved = QDir::cleanPath(QDir(projectDir).filePath(near)); QFileInfo::exists(moved))
                    clip.lut = moved;
            if (clip.duration > 0)
                t.clips.append(clip);
        }
        std::stable_sort(t.clips.begin(), t.clips.end(), [](auto &a, auto &b) { return a.start < b.start; });
        p.tracks.append(t);
    }
    if (p.mainTrack() < 0) {
        Track t;
        t.id = newId();
        t.main = true;
        p.tracks.append(t);
    }
    for (const QJsonValue &v : o["markers"].toArray())
        p.markers.append({v["t"].toInteger(), v["label"].toString(), v["beat"].toBool()});
    *out = p;
    return true;
}

} // namespace cutora
