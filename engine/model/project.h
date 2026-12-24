#pragma once
#include "timebase.h"
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QPointF>
#include <QString>
#include <QStringList>

// The project document. Plain values built on Qt's copy-on-write containers:
// copying a Project is cheap, which is what undo and the render threads rely on.
namespace cutora {

enum class Easing { Linear, EaseIn, EaseOut, EaseInOut, Hold };

double ease(Easing e, double t);

struct Keyframe {
    Ticks t = 0; // relative to the start of the clip
    double v = 0;
    Easing easing = Easing::EaseInOut; // from this key to the next
    bool operator==(const Keyframe &) const = default;
};

struct Param {
    double v = 0;
    QList<Keyframe> keys; // sorted by t

    double at(Ticks t) const;
    bool animated() const { return !keys.isEmpty(); }
    int keyIndexNear(Ticks t, Ticks tolerance) const;
    void setKey(Ticks t, double value, Ticks tolerance, Easing e = Easing::EaseInOut);
    bool operator==(const Param &) const = default;
};
using ParamMap = QMap<QString, Param>;

// Describes one numeric property for the interface and supplies its default.
struct ParamSpec {
    QString id, label, group;
    double min = 0, max = 1, def = 0;
    double scale = 1; // shown value = stored value * scale
    QString unit;
    bool keyable = true;
};
const QList<ParamSpec> &clipParamSpecs();
const ParamSpec *clipParamSpec(const QString &id);

struct Effect {
    QString uid;
    QString type;
    bool enabled = true;
    ParamMap params;
    QMap<QString, QString> colors;
    bool operator==(const Effect &) const = default;
};

struct Transition {
    QString type; // empty: none
    Ticks duration = kSecond / 2;
    ParamMap params;
    QMap<QString, QString> colors;
    bool operator==(const Transition &) const = default;
};

struct Word {
    QString text;
    Ticks start = 0, end = 0; // relative to the clip
    bool operator==(const Word &) const = default;
};

struct TextStyle {
    QString text = QStringLiteral("Your text");
    QString font = QStringLiteral("Montserrat");
    double size = 0.07; // cap height box as a fraction of the shorter canvas side
    bool bold = true, italic = false, underline = false, uppercase = false;
    QString color = QStringLiteral("#ffffffff");
    QString color2; // second gradient colour, empty: solid
    double strokeWidth = 0; // fraction of the font size
    QString strokeColor = QStringLiteral("#ff000000");
    double shadowOpacity = 0, shadowDistance = 0.06, shadowBlur = 0.08, shadowAngle = 45;
    QString shadowColor = QStringLiteral("#ff000000");
    double glow = 0;
    QString glowColor = QStringLiteral("#ffffffff");
    double bgOpacity = 0, bgRadius = 0.2, bgPadding = 0.3;
    QString bgColor = QStringLiteral("#ff000000");
    double letterSpacing = 0, lineSpacing = 1.1;
    QString align = QStringLiteral("center");
    double maxWidth = 0.86; // fraction of the canvas width before wrapping
    // Captions
    QList<Word> words;
    QString wordMode; // "", highlight, karaoke, box, reveal
    QString highlightColor = QStringLiteral("#ffffd60a");
    bool operator==(const TextStyle &) const = default;
};

struct Animation {
    QString type; // empty: none
    Ticks duration = kSecond / 2;
    bool operator==(const Animation &) const = default;
};

struct Mask {
    QString type; // "", rect, ellipse, linear, mirror, heart, star
    bool invert = false;
    bool operator==(const Mask &) const = default;
};

enum class ClipType { Media, Text, Effect };

struct Clip {
    QString id;
    ClipType type = ClipType::Media;
    QString name;
    QString mediaId;
    Ticks start = 0, duration = 0;

    // Source mapping
    Ticks srcIn = 0;
    double speed = 1;
    QList<QPointF> speedCurve; // x: 0..1 along the clip, y: speed. Empty: constant speed
    bool reverse = false;
    bool freeze = false; // hold the picture at srcIn
    bool keepPitch = true;

    // Look
    ParamMap params;
    QList<Effect> effects;
    QString blend; // empty: normal
    Mask mask;
    bool flipH = false, flipV = false;
    bool chromaKey = false;
    QString chromaColor = QStringLiteral("#ff00d000");
    QString lut;                   // path to a .cube file
    QMap<QString, QString> curves; // "rgb", "r", "g", "b" -> "x,y;x,y;..."
    TextStyle text;
    Animation animIn, animOut, animLoop;

    Transition transition; // between the previous adjacent clip and this one
    bool muted = false;
    QString groupId;
    QString linkId; // shared by a video and its detached audio

    Ticks end() const { return start + duration; }
    bool contains(Ticks t) const { return t >= start && t < end(); }
    double value(const QString &param, Ticks local) const;
    double averageSpeed() const;
    // Amount of source material played by the time `local` is reached. Works
    // outside 0..duration too, which transitions use to reach into the handles.
    Ticks sourceOffset(Ticks local) const;
    Ticks sourceSpan() const { return sourceOffset(duration); }
    Ticks sourceTime(Ticks local) const;
    bool operator==(const Clip &) const = default;
};

enum class TrackKind { Video, Text, Effect, Audio };

struct Track {
    QString id;
    TrackKind kind = TrackKind::Video;
    bool main = false;
    bool muted = false, hidden = false, locked = false;
    QList<Clip> clips; // sorted by start, never overlapping
    int indexOf(const QString &clipId) const;
    bool operator==(const Track &) const = default;
};

enum class MediaKind { Video, Audio, Image };

struct Media {
    QString id, path, name;
    MediaKind kind = MediaKind::Video;
    Ticks duration = 0;
    int width = 0, height = 0; // as displayed, after rotation
    double fps = 0;
    bool hasAudio = false, hasAlpha = false;
    QString codec;
    qint64 fileSize = 0;
    QString proxy; // path to a low-resolution copy used only while previewing
    bool operator==(const Media &) const = default;
};

struct Marker {
    Ticks t = 0;
    QString label;
    bool beat = false;
    bool operator==(const Marker &) const = default;
};

struct ClipRef {
    int track = -1, clip = -1;
    explicit operator bool() const { return track >= 0; }
};

struct Project {
    static constexpr int kVersion = 1;

    QString id, name = QStringLiteral("Untitled");
    int width = 1920, height = 1080;
    FrameRate fps{30, 1};
    QString background = QStringLiteral("#ff000000");
    QList<Media> media;
    QList<Track> tracks; // first is drawn on top
    QList<Marker> markers;

    Ticks duration() const;
    ClipRef find(const QString &clipId) const;
    const Clip *clip(const QString &clipId) const;
    Clip *clip(const QString &clipId);
    const Media *mediaById(const QString &mediaId) const;
    Media *mediaById(const QString &mediaId);
    int mainTrack() const;

    QJsonObject toJson(const QString &projectDir = {}) const;
    static bool fromJson(const QJsonObject &o, Project *out, QString *error, const QString &projectDir = {});
    static Project create(const QString &name, int w, int h, FrameRate fps);
    bool operator==(const Project &) const = default;
};

// The part of a clip that is needed on screen, widened by its transitions.
// The cut stays where it is; each side reaches into its spare footage.
struct TransitionSpan {
    Ticks from = 0, to = 0, cut = 0; // timeline
    double progress(Ticks t) const { return to > from ? double(t - from) / double(to - from) : 1; }
    bool contains(Ticks t) const { return t >= from && t < to; }
};
bool transitionAt(const Track &track, int clipIndex, TransitionSpan *span);

QString newId();

} // namespace cutora
