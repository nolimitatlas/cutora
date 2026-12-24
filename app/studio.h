#pragma once
#include "edit/editor.h"
#include "models.h"
#include "render/player.h"
#include <QJSValue>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantMap>

namespace cutora {

// The open project as the interface sees it: what is on the timeline, what is
// selected, where the playhead is, and every editing command. Times are seconds.
class Studio : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(int valueTick READ valueTick NOTIFY valuesChanged) // parameter values at the playhead may differ
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(double duration READ duration NOTIFY changed)
    Q_PROPERTY(double frame READ frame NOTIFY changed) // length of one frame
    Q_PROPERTY(double fps READ fps NOTIFY changed)
    Q_PROPERTY(int canvasWidth READ canvasWidth NOTIFY changed)
    Q_PROPERTY(int canvasHeight READ canvasHeight NOTIFY changed)
    Q_PROPERTY(QString background READ background WRITE setBackground NOTIFY changed)
    Q_PROPERTY(cutora::ClipModel *clips READ clips CONSTANT)
    Q_PROPERTY(cutora::MediaModel *media READ media CONSTANT)
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY tracksChanged)
    Q_PROPERTY(QVariantList markers READ markers NOTIFY markersChanged)
    Q_PROPERTY(QStringList selection READ selection NOTIFY selectionChanged)
    Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)
    Q_PROPERTY(QVariantList effectStack READ effectStack NOTIFY effectStackChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(QString undoLabel READ undoLabel NOTIFY changed)
    Q_PROPERTY(QString redoLabel READ redoLabel NOTIFY changed)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY clipboardChanged)
    Q_PROPERTY(bool magnet READ magnet WRITE setMagnet NOTIFY optionsChanged)
    Q_PROPERTY(bool linkage READ linkage WRITE setLinkage NOTIFY optionsChanged)
    Q_PROPERTY(bool snapping READ snapping WRITE setSnapping NOTIFY optionsChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(double rate READ rate NOTIFY playingChanged)
    Q_PROPERTY(double level READ level NOTIFY positionChanged)
    Q_PROPERTY(bool loop MEMBER m_loop NOTIFY optionsChanged)

public:
    explicit Studio(QObject *parent); // no default: QML must use create()
    ~Studio() override;
    static Studio *instance();
    static Studio *create(QQmlEngine *, QJSEngine *);

    const Project &project() const { return m_editor.project(); }
    Editor &editor() { return m_editor; }
    Player *player() { return &m_player; }
    void load(const Project &p, bool matchFirstClip = false);
    void setMissing(const QSet<QString> &paths);
    const QSet<QString> &missing() const { return m_missing; }

    int revision() const { return m_revision; }
    int valueTick() const { return m_valueTick; }
    QString name() const { return project().name; }
    double duration() const { return toSeconds(project().duration()); }
    double frame() const { return toSeconds(project().fps.frame()); }
    double fps() const { return project().fps.fps(); }
    int canvasWidth() const { return project().width; }
    int canvasHeight() const { return project().height; }
    QString background() const { return project().background; }
    void setBackground(const QString &c);
    ClipModel *clips() { return &m_clips; }
    MediaModel *media() { return &m_mediaModel; }
    QVariantList tracks() const { return m_tracks; }
    QVariantList markers() const { return m_markers; }
    QStringList selection() const { return m_selection; }
    QVariantMap current() const { return m_current; }
    QVariantList effectStack() const { return m_effectStack; }
    bool canUndo() const { return m_editor.canUndo(); }
    bool canRedo() const { return m_editor.canRedo(); }
    QString undoLabel() const { return m_editor.undoLabel(); }
    QString redoLabel() const { return m_editor.redoLabel(); }
    bool canPaste() const { return !m_clipboard.isEmpty(); }
    bool magnet() const { return m_editor.options.magnet; }
    void setMagnet(bool on);
    bool linkage() const { return m_editor.options.linkage; }
    void setLinkage(bool on);
    bool snapping() const { return m_snapping; }
    void setSnapping(bool on);
    double position() const { return toSeconds(m_position); }
    bool playing() const { return m_player.playing(); }
    double rate() const { return m_player.rate(); }
    double level() const { return m_player.level(); }

    // Playback
    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void play(double rate);
    Q_INVOKABLE void pause();
    Q_INVOKABLE void shuttle(int direction); // J and L: faster with each press
    Q_INVOKABLE void seek(double t);
    Q_INVOKABLE void step(int frames);
    Q_INVOKABLE void toEdit(int direction); // previous or next cut
    Q_INVOKABLE QString timecode(double t) const;

    // Selection
    Q_INVOKABLE void select(const QString &id, bool toggle = false);
    Q_INVOKABLE void selectMany(const QStringList &ids);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void selectArea(double from, double to, int firstTrack, int lastTrack);
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE bool isSelected(const QString &id) const { return m_selection.contains(id); }

    // History
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void beginGesture() { m_editor.beginGesture(); }
    Q_INVOKABLE void endGesture();
    Q_INVOKABLE void cancelGesture();

    // Timeline
    Q_INVOKABLE QString addMedia(const QString &mediaId, double at = -1, int track = -1);
    Q_INVOKABLE void addMediaList(const QStringList &mediaIds, double at = -1);
    Q_INVOKABLE void removeMedia(const QStringList &mediaIds);
    Q_INVOKABLE QString addText(const QVariantMap &style, double at = -1, int track = -1);
    Q_INVOKABLE QString addEffectClip(const QString &type, double at = -1, int track = -1);
    Q_INVOKABLE void split(bool allTracks = false);
    Q_INVOKABLE void splitAt(const QString &id, double t);
    Q_INVOKABLE void remove(bool closeGap = false);
    Q_INVOKABLE void duplicate();
    Q_INVOKABLE void copy();
    Q_INVOKABLE void cut();
    Q_INVOKABLE void paste();
    Q_INVOKABLE void pasteAttributes();
    Q_INVOKABLE void trimToPlayhead(bool left);
    Q_INVOKABLE void dragClips(const QString &leader, double start, int track);
    Q_INVOKABLE void trimClip(const QString &id, bool start, double t);
    Q_INVOKABLE double snap(double t, double tolerance, const QStringList &except = {}) const; // -1: nothing near
    Q_INVOKABLE void freezeFrame();
    Q_INVOKABLE void detachAudio();
    Q_INVOKABLE void group(bool on);
    Q_INVOKABLE void unlink();
    Q_INVOKABLE void replaceMedia(const QString &mediaId);
    Q_INVOKABLE void setSpeed(double speed);
    Q_INVOKABLE void setSpeedCurve(const QVariantList &points);
    Q_INVOKABLE void addMarker(const QString &label = {});
    Q_INVOKABLE void editMarker(double t, const QString &label);
    Q_INVOKABLE void removeMarker(double t);
    Q_INVOKABLE void setTrack(int track, const QString &flag, bool on);
    Q_INVOKABLE void setCanvas(int w, int h);
    Q_INVOKABLE void setFps(int num, int den);
    Q_INVOKABLE void rename(const QString &name);

    // Properties. `id` is a clip parameter, "fx:<effect uid>:<param>" or "tr:<param>".
    Q_INVOKABLE double param(const QString &id) const;
    Q_INVOKABLE void setParam(const QString &id, double value);
    Q_INVOKABLE void setParams(const QVariantMap &values);
    Q_INVOKABLE void resetParams(const QStringList &ids);
    Q_INVOKABLE int keyState(const QString &id) const; // 0: not animated, 1: animated, 2: key at the playhead
    Q_INVOKABLE void toggleKey(const QString &id);
    Q_INVOKABLE void toKey(const QString &id, int direction);
    Q_INVOKABLE QString keyEasing(const QString &id) const;
    Q_INVOKABLE void setKeyEasing(const QString &id, const QString &easing);
    Q_INVOKABLE void clearKeys();
    Q_INVOKABLE void set(const QString &field, const QVariant &value);
    Q_INVOKABLE QVariantList paramSpecs(const QString &group) const;

    // Effects and transitions
    Q_INVOKABLE void addEffect(const QString &type, const QString &clipId = {});
    Q_INVOKABLE void removeEffect(const QString &uid);
    Q_INVOKABLE void moveEffect(const QString &uid, int by);
    Q_INVOKABLE void enableEffect(const QString &uid, bool on);
    Q_INVOKABLE void setEffectColor(const QString &uid, const QString &id, const QString &color); // uid "tr": transition
    Q_INVOKABLE void addTransition(const QString &type, const QString &clipId = {});
    Q_INVOKABLE void transitionToAll();
    Q_INVOKABLE QVariantMap effectInfo(const QString &type, bool transition) const;
    Q_INVOKABLE QVariantList effectCatalog(bool transitions) const;
    Q_INVOKABLE QVariantList animationCatalog(const QString &slot, bool text) const;
    Q_INVOKABLE void applyLook(const QVariantMap &values); // colour settings by id
    Q_INVOKABLE QVariantMap currentLook() const;

    Q_INVOKABLE void addFilter(const QString &label, const QVariantMap &look, const QString &clipId = {});
    Q_INVOKABLE void addFilterClip(const QString &label, const QVariantMap &look, double at = -1);
    Q_INVOKABLE void detectKeyColor();
    static Effect filterEffect(const QString &label, const QVariantMap &look);
    static bool applyField(Project &p, Clip &c, const QString &field, const QVariant &value);

    // Preview
    Q_INVOKABLE double sourceTime(const QString &clipId, double local) const; // seconds into the file
    Q_INVOKABLE QString cutNear(double t, double tolerance, int track) const; // clip that begins there
    Q_INVOKABLE QVariantMap box() const;                 // selected clip on the canvas, as canvas fractions
    Q_INVOKABLE QString clipAt(double x, double y) const; // topmost clip at a canvas position

signals:
    void changed();
    void valuesChanged();
    void tracksChanged();
    void markersChanged();
    void selectionChanged();
    void currentChanged();
    void effectStackChanged();
    void clipboardChanged();
    void optionsChanged();
    void positionChanged();
    void playingChanged();
    void toast(const QString &message);

private:
    void onChanged();
    void refreshSelection();
    void refreshCurrent();
    void tick();
    void setPosition(Ticks t);
    const Clip *currentClip() const;
    Ticks localTime(const Clip &c) const;
    Ticks at(double seconds) const { return seconds < 0 ? m_position : project().fps.snap(fromSeconds(seconds)); }
    void selectNew(const QStringList &ids);
    bool eachSelected(const QString &label, const std::function<void(Project &, Clip &)> &f, const QString &merge = {});
    static const Param *findParam(const Clip &c, const QString &id);
    static Param *makeParam(Clip &c, const QString &id); // null if the clip has no such thing
    static double defaultOf(const Clip &c, const QString &id);
    static void retimeWords(Clip &c);
    void adoptShape(Project &p, const Media &m);
    QSizeF boxSize(const Clip &c) const;

    Editor m_editor;
    Player m_player;
    ClipModel m_clips;
    MediaModel m_mediaModel;
    QVariantList m_tracks, m_markers, m_effectStack;
    QStringList m_selection;
    QVariantMap m_current;
    QList<Clip> m_clipboard;
    QList<TrackKind> m_clipboardKinds;
    QSet<QString> m_missing;
    int m_revision = 0, m_valueTick = 0;
    Ticks m_position = 0;
    bool m_snapping = true, m_loop = false, m_peeking = false, m_autoShape = false;
    QTimer m_timer;
    mutable TextRenderer m_text;
};

} // namespace cutora
