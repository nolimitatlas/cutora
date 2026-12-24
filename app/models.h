#pragma once
#include "model/project.h"
#include <QAbstractListModel>
#include <QSet>
#include <QtQml/qqmlregistration.h>

namespace cutora {

// All clips of all tracks as one flat list. Rows are matched by clip id, so an
// item on screen lives on while its clip moves, even to another track.
class ClipModel : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
public:
    struct Row {
        QString id, kind, name, path, text, transition, sourceKey;
        int track = 0;
        double start = 0, duration = 0, transitionDuration = 0, speed = 1;
        bool selected = false, muted = false, missing = false, reverse = false, grouped = false, still = false, audible = false;
        int effects = 0;
        double aspect = 1;
        QVariantList keys;
        bool operator==(const Row &) const = default;
    };
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void update(const Project &p, const QSet<QString> &selection, const QSet<QString> &missingFiles);

private:
    QList<Row> m_rows;
};

class MediaModel : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
public:
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void update(const Project &p, const QSet<QString> &missingFiles);

private:
    struct Row {
        Media media;
        bool used = false, missing = false;
        bool operator==(const Row &) const = default;
    };
    QList<Row> m_rows;
};

} // namespace cutora
