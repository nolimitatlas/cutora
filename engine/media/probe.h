#pragma once
#include "../model/project.h"
#include <QImage>
#include <optional>

namespace cutora {

// Reads the facts about a media file. Fills `error` with a readable reason on failure.
std::optional<Media> probeMedia(const QString &path, QString *error = nullptr);
bool looksLikeMedia(const QString &path);
QStringList mediaExtensions();
// Loads a still, honouring its orientation tag, at most `maxSide` pixels long.
QImage loadStill(const QString &path, int maxSide = 4096);

} // namespace cutora
