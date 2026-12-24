#pragma once
#include "../media/videoreader.h"
#include "../model/project.h"
#include "textrender.h"
#include "../analysis/motion.h"
#include <QCache>
#include <QColor>
#include <QSemaphore>
#include <QSet>
#include <QThreadPool>
#include <map>

namespace cutora {

struct SceneLayer {
    Clip clip;
    Ticks local = 0; // time within the clip
    PicturePtr picture;
    QSizeF size;     // on the canvas at scale 1, in project pixels
    Similarity steady; // stabilisation: where the picture is read from, see Steady::at
};

struct SceneItem {
    enum Kind { Layer, Transition, Effects };
    Kind kind = Layer;
    SceneLayer a, b;     // b: incoming side of a transition
    double progress = 0; // of the transition
    double seconds = 0;
};

// Everything needed to draw one moment, with no reference back to the project.
struct Scene {
    Ticks t = 0;
    QSize canvas;
    FrameRate fps;
    QColor background;
    QList<SceneItem> items; // bottom to top
    QStringList missing;    // files that could not be shown
    bool unsteady = false;  // stabilisation is wanted but not measured yet
    bool behind = false;    // some picture is older than it should be
    bool proxies = false;   // some picture comes from a small copy
    qint64 bytes = 0;       // memory held by video pictures
};
using ScenePtr = std::shared_ptr<const Scene>;

// Collects the pictures for any moment of a project. Preview and export both use
// this class, which is what keeps them identical. Not thread safe.
class SceneBuilder {
public:
    SceneBuilder() { m_pool.setMaxThreadCount(2); }
    ~SceneBuilder() { m_pool.waitForDone(); }
    struct Options {
        bool useProxies = false;
        double textScale = 1; // output pixels per project pixel
        bool hardwareDecoding = true;
        bool measure = false;     // measure missing camera paths on the spot (export)
        int patience = 0;         // ms per video before an older picture will do; 0: always exact
        bool operator==(const Options &) const = default;
    };
    ScenePtr build(const Project &p, Ticks t, const Options &o);
    // Opens videos that are about to appear, so that playback does not stop at cuts.
    void prepare(const Project &p, Ticks t, const Options &o);
    void forget(); // closes all files

    // Size of a clip on the canvas at scale 1.
    static QSizeF layerSize(const Project &p, const Clip &c);

private:
    struct Opening {
        QSemaphore done;
        std::unique_ptr<VideoReader> reader;
    };
    struct Source {
        QString path;
        std::unique_ptr<VideoReader> reader;
        bool failed = false;
        quint64 lastUse = 0;
        std::shared_ptr<Opening> opening; // being opened in the background
    };
    Source &source(const Media &m, const Clip &c, const Options &o, bool background, Ticks first);
    bool fill(SceneLayer &l, const Project &p, const Clip &c, Ticks t, const Options &o, Scene &scene);

    std::map<QString, Source> m_sources; // by clip id, separately for proxies
    struct Steadied {
        QString path;
        Ticks from = 0, to = 0;
        double strength = 0;
        std::shared_ptr<const CameraPath> camera;
        std::unique_ptr<Steady> steady;
    };
    std::map<QString, Steadied> m_steady; // by clip id
    const Steady *steady(const Media &m, const Clip &c, const Options &o);
    QCache<QString, PicturePtr> m_stills{256}; // cost in MB
    TextRenderer m_text;
    quint64 m_tick = 0;
    QThreadPool m_pool;
};

} // namespace cutora
