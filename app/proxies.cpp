#include "proxies.h"
#include "media/cache.h"
#include "media/proxy.h"
#include "studio.h"
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QStorageInfo>

namespace cutora {

ProxyKeeper::ProxyKeeper(Studio *studio, QObject *parent) : QObject(parent), m_studio(studio)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(400); // after a burst of changes, not during it
    connect(&m_timer, &QTimer::timeout, this, &ProxyKeeper::refresh);
    connect(&studio->editor(), &Editor::changed, this, [this] {
        if (!m_timer.isActive())
            m_timer.start();
    });
}

ProxyKeeper::~ProxyKeeper()
{
    m_cancel = true;
    m_worker.join();
}

void ProxyKeeper::setLimits(bool enabled, qint64 cacheBytes)
{
    if (enabled == m_enabled && cacheBytes == m_cacheBytes)
        return;
    m_enabled = enabled;
    m_cacheBytes = cacheBytes;
    m_timer.start();
}

// Compares what the project needs with what exists.
void ProxyKeeper::refresh()
{
    QHash<QString, QString> found; // original -> copy ("" where there is none)
    QStringList wanted;
    bool differs = false;
    for (const Media &m : m_studio->project().media) {
        QString copy;
        if (m_enabled && needsProxy(m) && QFile::exists(m.path)) {
            const QString p = proxyPath(m.path);
            if (QFile::exists(p) && !m_skip.contains(m.path))
                copy = p;
            else if (!m_skip.contains(m.path) && !wanted.contains(m.path))
                wanted.append(m.path);
        }
        found.insert(m.path, copy);
        differs |= m.proxy != copy;
        if (!copy.isEmpty() && m.proxy != copy) // the least recently used copies are removed first
            if (QFile f(copy); f.open(QIODevice::ReadWrite))
                f.setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);
    }
    if (differs)
        m_studio->editor().amend([&](Project &p) {
            for (Media &m : p.media)
                m.proxy = found.value(m.path);
        }, false);

    if (!m_current.isEmpty() && !wanted.contains(m_current))
        m_cancel = true;
    if (m_current.isEmpty() && !wanted.isEmpty())
        begin(wanted.first());
    if (m_waiting != wanted.size()) {
        m_waiting = int(wanted.size());
        emit changed();
    }
}

void ProxyKeeper::begin(const QString &original)
{
    const Media *media = nullptr;
    for (const Media &m : m_studio->project().media)
        if (m.path == original)
            media = &m;
    const qint64 need = qint64(toSeconds(media->duration) * 1e6); // about 5 Mbit/s, generously
    const QString to = proxyPath(original);
    if (cache::size() + need > m_cacheBytes || QStorageInfo(QFileInfo(to).path()).bytesAvailable() < need + (1ll << 30)) {
        m_skip.insert(original); // playback works without, only less smoothly
        m_timer.start();
        return;
    }
    m_current = original;
    m_progress = 0;
    m_cancel = false;
    m_worker.join();
    m_worker = Worker("preview copy", [this, original, to] {
        QThread::currentThread()->setPriority(QThread::LowestPriority);
        ProxyJob job;
        job.cancel = &m_cancel;
        job.hold = [this] { return m_studio->player()->playing() || m_exporting; };
        job.progress = [this](double p) {
            QMetaObject::invokeMethod(this, [this, p] { m_progress = p; emit changed(); }, Qt::QueuedConnection);
        };
        QString error;
        const bool ok = makeProxy(original, to, job, &error);
        QMetaObject::invokeMethod(this, [this, original, ok, error] { done(original, ok, error); }, Qt::QueuedConnection);
    });
}

void ProxyKeeper::done(const QString &original, bool ok, const QString &error)
{
    if (!ok && !error.isEmpty()) {
        qWarning("No preview copy of %s: %s", qPrintable(original), qPrintable(error));
        m_skip.insert(original);
    }
    m_current.clear();
    refresh();
}

void ProxyKeeper::removeAll()
{
    for (const Media &m : m_studio->project().media)
        if (needsProxy(m))
            m_skip.insert(m.path);
    refresh();
    // The preview lets go of the files a moment after it is told about the change.
    QTimer::singleShot(500, this, [this] {
        cache::clear("proxies");
        emit changed();
    });
}

} // namespace cutora
