#pragma once
#include "../media/videoreader.h"
#include "../model/project.h"
#include "textrender.h"
#include <QCache>
#include <QColor>
#include <QSet>
#include <map>

namespace cutora {

struct SceneLayer {
    Clip clip;
    Ticks local = 0; // time within the clip
    PicturePtr picture;
    QSizeF size;     // on the canvas at scale 1, in project pixels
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
};
using ScenePtr = std::shared_ptr<const Scene>;

// Collects the pictures for any moment of a project. Preview and export both use
// this class, which is what keeps them identical. Not thread safe.
class SceneBuilder {
public:
    struct Options {
        bool useProxies = false;
        double textScale = 1; // output pixels per project pixel
        bool hardwareDecoding = true;
    };
    ScenePtr build(const Project &p, Ticks t, const Options &o);
    void forget(); // closes all files

    // Size of a clip on the canvas at scale 1.
    static QSizeF layerSize(const Project &p, const Clip &c);

private:
    struct Source {
        QString path;
        std::unique_ptr<VideoReader> reader;
        bool failed = false;
        quint64 lastUse = 0;
    };
    bool fill(SceneLayer &l, const Project &p, const Clip &c, Ticks t, const Options &o, Scene &scene);

    std::map<QString, Source> m_sources; // by clip id
    QCache<QString, PicturePtr> m_stills{256}; // cost in MB
    TextRenderer m_text;
    quint64 m_tick = 0;
};

} // namespace cutora
