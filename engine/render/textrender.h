#pragma once
#include "../media/picture.h"
#include "../model/project.h"
#include <QSizeF>

namespace cutora {

struct TextPicture {
    PicturePtr picture;
    QSizeF size;    // in project pixels at scale 1, including room for shadows
    QSizeF textBox; // the text itself, for selection handles
};

// Makes the bundled fonts available, and those in `extraDir`.
void registerFonts(const QString &extraDir = {});
QStringList bundledFamilies();

// Draws text clips. Remembers the last pictures, so text that is standing still
// costs nothing. Not thread safe.
class TextRenderer {
public:
    // `pixelScale`: output pixels per project pixel.
    TextPicture render(const Clip &c, Ticks local, QSize canvas, double pixelScale);

private:
    QHash<QString, std::pair<size_t, TextPicture>> m_last; // by clip id
};

} // namespace cutora
