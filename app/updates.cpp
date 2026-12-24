#include "updates.h"
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>

namespace cutora {

static constexpr qint64 kLargest = 256 * 1024;

// Encrypted connections only. A server on this very computer is for tests.
static bool trustworthy(const QUrl &u) { return u.isValid() && !u.host().isEmpty() && (u.scheme() == "https" || (u.scheme() == "http" && u.host() == "127.0.0.1")); }

std::optional<Updates::Release> Updates::parse(const QByteArray &json)
{
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    Release r;
    QString version = o["version"].toString(o["tag_name"].toString()).trimmed();
    if (version.startsWith('v', Qt::CaseInsensitive))
        version.remove(0, 1);
    qsizetype rest = 0;
    r.version = QVersionNumber::fromString(version, &rest);
    r.page = QUrl(o["page"].toString(o["html_url"].toString()), QUrl::StrictMode);
    // "1.2.0-beta" is a trial version; those are not offered to everyone.
    if (r.version.isNull() || rest != version.size() || o["prerelease"].toBool() || o["draft"].toBool() || !trustworthy(r.page))
        return {};
    QStringList lines;
    if (o["notes"].isArray()) {
        for (const QJsonValue &v : o["notes"].toArray())
            lines.append(QStringLiteral("•  ") + v.toString());
    } else {
        static const QRegularExpression bullet("^\\s*[-*]\\s+"), heading("^#+\\s*");
        for (QString l : o["notes"].toString(o["body"].toString()).split('\n')) {
            l = l.remove('\r').remove("**");
            l.replace(bullet, QStringLiteral("•  ")).remove(heading);
            lines.append(l);
        }
    }
    r.notes = lines.join('\n').trimmed().left(4000);
    return r;
}

Updates::Updates(QSettings *settings, const QString &current, const QUrl &feed, QObject *parent)
    : QObject(parent), m_settings(settings), m_current(QVersionNumber::fromString(current)), m_feed(trustworthy(feed) ? feed : QUrl())
{
    m_net.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
}

void Updates::setAutomatic(bool on)
{
    m_settings->setValue("updates/automatic", on);
    emit changed();
}

void Updates::checkIfDue()
{
    const QDateTime last = m_settings->value("updates/checked").toDateTime(), now = QDateTime::currentDateTimeUtc();
    // A clock that was set back must not switch the check off.
    if (possible() && automatic() && (!last.isValid() || last > now || last.secsTo(now) >= 24 * 3600))
        request(false);
}

void Updates::check()
{
    if (possible())
        request(true);
}

void Updates::request(bool asked)
{
    m_asked |= asked;
    if (m_checking)
        return;
    m_checking = true;
    emit changed();
    QNetworkRequest r(m_feed);
    r.setHeader(QNetworkRequest::UserAgentHeader, "Cutora");
    r.setRawHeader("Accept", "application/json");
    r.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    r.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    r.setTransferTimeout(10000);
    QNetworkReply *reply = m_net.get(r);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 got) {
        if (got > kLargest)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const bool asked = std::exchange(m_asked, false);
        m_checking = false;
        const auto found = reply->error() == QNetworkReply::NoError ? parse(reply->readAll()) : std::nullopt;
        if (!found) {
            // Tried again at the next start.
            if (asked)
                emit message(tr("The check for updates did not work. Are you connected to the internet?"), true);
            emit changed();
            return;
        }
        m_settings->setValue("updates/checked", QDateTime::currentDateTimeUtc());
        const bool newer = found->version > m_current;
        const bool skipped = m_settings->value("updates/skipped").toString() == found->version.toString();
        m_found = newer && (asked || !skipped) ? found : std::nullopt;
        if (asked && !newer)
            emit message(tr("You have the newest version."), false);
        emit changed();
    });
}

void Updates::openPage()
{
    if (m_found)
        emit pageWanted(m_found->page);
}

void Updates::later()
{
    m_found.reset();
    m_settings->remove("updates/checked"); // mentioned again at the next start
    emit changed();
}

void Updates::skip()
{
    m_settings->setValue("updates/skipped", version());
    m_found.reset();
    emit changed();
}

} // namespace cutora
