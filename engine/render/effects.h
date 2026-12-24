#pragma once
#include "../model/project.h"
#include <QColor>
#include <array>
#include <vector>

namespace cutora {

// What effects.json says about one effect or transition.
struct EffectSpec {
    struct Color {
        QString id, label, def;
    };
    QString id, label, category;
    bool transition = false;
    QList<ParamSpec> params;
    QList<Color> colors;
    int passes = 1;
    QList<double> passScale; // size of each pass relative to the picture
    QString shader() const { return (transition ? QStringLiteral("tr_") : QStringLiteral("fx_")) + id; }
};

const QList<EffectSpec> &effectSpecs();
const EffectSpec *effectSpec(const QString &id, bool transition = false);
Effect makeEffect(const EffectSpec &spec);
Transition makeTransition(const EffectSpec &spec, Ticks duration);

// Colour look-up table from a .cube file, laid out as an n*n by n strip (RGBA).
struct Lut {
    int size = 0;
    std::vector<float> rgba;
};
Lut loadCube(const QString &path, QString *error = nullptr);

// "x,y;x,y;..." with values 0..1, evaluated as a smooth curve that never overshoots.
QList<QPointF> parseCurve(const QString &s);
std::array<float, 256> bakeCurve(const QString &s);

} // namespace cutora
