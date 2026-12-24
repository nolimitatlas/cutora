#pragma once
#include "flow.h"

namespace cutora {

// How the camera moved in a video, measured once per file and kept in the cache.
struct CameraPath {
    struct Step {
        Ticks t = 0;
        // Movement since the picture before, in picture heights around the centre.
        float dx = 0, dy = 0, angle = 0, zoom = 0; // zoom: logarithm
        bool cut = false; // nothing in common with the picture before
    };
    std::vector<Step> steps; // one per picture
    double aspect = 16. / 9;

    static CameraPath compute(const QString &path, const Watch &w = {});
    static std::shared_ptr<const CameraPath> load(const QString &original); // from the cache; null if not measured yet
    static bool measure(const QString &original, const QString &readFrom, const Watch &w = {}); // compute and store
};

// The correction that turns a shaky path into a smooth one, for one stretch of a file.
class Steady {
public:
    Steady(std::shared_ptr<const CameraPath> path, Ticks from, Ticks to, double strength);
    // For the picture at `t`: where each point of the steady picture is found in the
    // original, in picture heights around the centre. Includes the enlargement that
    // keeps the edges out of sight.
    Similarity at(Ticks t) const;
    double zoom() const { return m_zoom; }

private:
    std::vector<std::pair<Ticks, Similarity>> m_fix; // steady picture -> original
    double m_zoom = 1;
};

// Follows whatever is inside `box` (fractions of the picture as displayed) from
// `at` in both directions, within from..to (times in the file).
struct ObjectTrack {
    struct Spot {
        Ticks t = 0;
        QPointF centre; // fractions of the picture
        double scale = 1, angle = 0; // relative to the start; clockwise, radians
    };
    std::vector<Spot> spots; // in order of time; ends early where the object was lost
    bool lost = false;
};
ObjectTrack followObject(const QString &path, QRectF box, Ticks at, Ticks from, Ticks to, const Watch &w = {});

// Moments at which a new shot begins.
std::vector<Ticks> findCuts(const QString &path, Ticks from, Ticks to, double sensitivity, const Watch &w = {});

} // namespace cutora
