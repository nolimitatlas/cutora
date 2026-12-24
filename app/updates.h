#pragma once
#include <QNetworkAccessManager>
#include <QObject>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <QVersionNumber>
#include <QtQml/qqmlregistration.h>
#include <optional>

namespace cutora {

// Tells the user when a newer Cutora exists. Reads one small public file and
// sends nothing about the user or the computer. Nothing is downloaded or
// started without the user; being offline is not an error.
class Updates : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool possible READ possible CONSTANT) // this build knows where to look
    Q_PROPERTY(bool automatic READ automatic WRITE setAutomatic NOTIFY changed)
    Q_PROPERTY(bool checking READ checking NOTIFY changed)
    Q_PROPERTY(QString version READ version NOTIFY changed) // the newer version; empty if there is none
    Q_PROPERTY(QString notes READ notes NOTIFY changed)
public:
    struct Release {
        QVersionNumber version;
        QString notes; // plain text
        QUrl page;     // where to get it
    };
    // Understands Cutora's own file ({"version", "notes": [..], "page"}) and the
    // description of a GitHub release. Null if it is neither, or not trustworthy.
    static std::optional<Release> parse(const QByteArray &json);

    Updates(QSettings *settings, const QString &current, const QUrl &feed, QObject *parent);

    bool possible() const { return m_feed.isValid(); }
    bool automatic() const { return m_settings->value("updates/automatic", true).toBool(); }
    void setAutomatic(bool on);
    bool checking() const { return m_checking; }
    QString version() const { return m_found ? m_found->version.toString() : QString(); }
    QString notes() const { return m_found ? m_found->notes : QString(); }

    void checkIfDue(); // at most once a day, silent unless something is found
    void setFeed(const QUrl &feed) { m_feed = feed; }

    Q_INVOKABLE void check(); // asked for by the user, who gets an answer in any case
    Q_INVOKABLE void openPage();
    Q_INVOKABLE void later();
    Q_INVOKABLE void skip(); // never mention this version again

signals:
    void changed();
    void message(const QString &text, bool error);
    void pageWanted(const QUrl &page);

private:
    void request(bool asked);

    QSettings *m_settings;
    QVersionNumber m_current;
    QUrl m_feed;
    QNetworkAccessManager m_net;
    std::optional<Release> m_found;
    bool m_checking = false, m_asked = false;
};

} // namespace cutora
