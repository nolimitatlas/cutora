#pragma once
#include <QHash>
#include <QQuickAsyncImageProvider>
#include <QQuickItem>
#include <QQuickRhiItem>
#include <QThreadPool>
#include <QtQml/qqmlregistration.h>

namespace cutora {

// Shows the player's current picture, drawn by the same compositor as exports.
class PreviewItem : public QQuickRhiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Preview)
    Q_PROPERTY(double quality MEMBER m_quality NOTIFY qualityChanged) // share of the full size; 0: automatic
    Q_PROPERTY(QColor outside MEMBER m_outside NOTIFY qualityChanged)
public:
    explicit PreviewItem(QQuickItem *parent = nullptr);
    QQuickRhiItemRenderer *createRenderer() override;
    double effectiveQuality() const { return m_quality > 0 ? m_quality : m_auto; }
    QColor outside() const { return m_outside; }

signals:
    void qualityChanged();

private:
    void watchSpeed();
    double m_quality = 0, m_auto = 1;
    int m_calm = 0;
    QColor m_outside = Qt::black;
};

// The loudness outline of a clip. Covers only the part of the clip that is in
// view: `offset` seconds after its start, at `scale` pixels per second.
class WaveformItem : public QQuickItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Waveform)
    Q_PROPERTY(QString clipId MEMBER m_clip NOTIFY changed)
    Q_PROPERTY(QString path MEMBER m_path NOTIFY changed)
    Q_PROPERTY(QString sourceKey MEMBER m_key NOTIFY changed)
    Q_PROPERTY(double offset MEMBER m_offset NOTIFY changed)
    Q_PROPERTY(double scale MEMBER m_scale NOTIFY changed)
    Q_PROPERTY(double gain MEMBER m_gain NOTIFY changed)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)
public:
    explicit WaveformItem(QQuickItem *parent = nullptr);

signals:
    void changed();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &n, const QRectF &o) override;

private:
    QString m_clip, m_path, m_key;
    double m_offset = 0, m_scale = 100, m_gain = 1;
    QColor m_color = Qt::white;
};

// Loudness outlines by file, computed once in the background.
class WaveStore : public QObject {
    Q_OBJECT
public:
    static WaveStore *instance();
    QByteArray get(const QString &path); // empty while not ready
signals:
    void ready(const QString &path);

private:
    QHash<QString, QByteArray> m_waves;
    QSet<QString> m_pending;
    QThreadPool m_pool;
};

// image://thumb/<encoded path>|<video or still>|<milliseconds>
class ThumbProvider : public QQuickAsyncImageProvider {
public:
    ThumbProvider();
    ~ThumbProvider() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requested) override;

private:
    QThreadPool m_pool;
};

} // namespace cutora
