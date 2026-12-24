#include "updates.h"
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
using namespace cutora;

// Answers every request with `reply` and remembers what was asked.
struct Server : QTcpServer {
    QByteArray reply, status = "200 OK", asked;
    int requests = 0;
    Server()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *s = nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, s, [this, s] {
                asked = s->readAll();
                ++requests;
                s->write("HTTP/1.1 " + status + "\r\nConnection: close\r\nContent-Length: " + QByteArray::number(reply.size()) + "\r\n\r\n" + reply);
                s->disconnectFromHost();
            });
        });
    }
    QUrl url() const { return QUrl(QStringLiteral("http://127.0.0.1:%1/latest").arg(serverPort())); }
};

class TestUpdates : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    static QByteArray release(const char *version) { return QByteArray("{\"version\":\"") + version + "\",\"notes\":[\"A\"],\"page\":\"https://example.com/get\"}"; }
    static void finish(Updates &u)
    {
        QTRY_VERIFY(!u.checking());
    }

private slots:
    void parsing()
    {
        auto r = Updates::parse(release("1.10.2"));
        QVERIFY(r);
        QCOMPARE(r->version, QVersionNumber(1, 10, 2));
        QCOMPARE(r->page, QUrl("https://example.com/get"));
        r = Updates::parse("{\"tag_name\":\"v2.0\",\"html_url\":\"https://example.com/r\",\"body\":\"## New\\r\\n* **One**\\r\\n- Two\",\"prerelease\":false}");
        QVERIFY(r);
        QCOMPARE(r->version, QVersionNumber(2, 0));
        QCOMPARE(r->notes, QString::fromUtf8("New\n•  One\n•  Two"));
        QVERIFY(!Updates::parse("not json"));
        QVERIFY(!Updates::parse("{}"));
        QVERIFY(!Updates::parse(release("2.0-beta")));
        QVERIFY(!Updates::parse("{\"tag_name\":\"v2.0\",\"html_url\":\"https://example.com/r\",\"prerelease\":true}"));
        QVERIFY(!Updates::parse("{\"version\":\"2.0\",\"page\":\"http://example.com\"}"));      // not encrypted
        QVERIFY(!Updates::parse("{\"version\":\"2.0\",\"page\":\"file:///C:/run.exe\"}"));
    }
    void onlyTrustworthyAddresses()
    {
        QSettings s(dir.filePath("a.ini"), QSettings::IniFormat);
        QVERIFY(!Updates(&s, "0.1.0", QUrl(), nullptr).possible());
        QVERIFY(!Updates(&s, "0.1.0", QUrl("http://example.com/x"), nullptr).possible());
        QVERIFY(Updates(&s, "0.1.0", QUrl("https://example.com/x"), nullptr).possible());
    }
    void findsNewVersionOncePerDay()
    {
        Server server;
        server.reply = release("0.2.0");
        QSettings s(dir.filePath("b.ini"), QSettings::IniFormat);
        Updates u(&s, "0.1.9", server.url(), nullptr);
        u.checkIfDue();
        finish(u);
        QCOMPARE(u.version(), QString("0.2.0"));
        QVERIFY(server.asked.contains("User-Agent: Cutora\r\n"));
        QVERIFY(!server.asked.contains("Cookie") && !server.asked.contains("0.1.9"));
        u.checkIfDue(); // not again today
        QTest::qWait(100);
        QCOMPARE(server.requests, 1);
        s.setValue("updates/checked", QDateTime::currentDateTimeUtc().addDays(-2));
        u.checkIfDue();
        finish(u);
        QCOMPARE(server.requests, 2);
        s.setValue("updates/checked", QDateTime::currentDateTimeUtc().addYears(5)); // wrong clock
        u.checkIfDue();
        finish(u);
        QCOMPARE(server.requests, 3);
    }
    void laterAndSkip()
    {
        Server server;
        server.reply = release("0.2.0");
        QSettings s(dir.filePath("c.ini"), QSettings::IniFormat);
        Updates u(&s, "0.1.0", server.url(), nullptr);
        u.checkIfDue();
        finish(u);
        u.later();
        QCOMPARE(u.version(), QString());
        u.checkIfDue(); // as at the next start
        finish(u);
        QCOMPARE(u.version(), QString("0.2.0"));
        u.skip();
        s.remove("updates/checked");
        u.checkIfDue();
        finish(u);
        QCOMPARE(u.version(), QString());
        u.check(); // asked for: the answer is honest even about a skipped version
        finish(u);
        QCOMPARE(u.version(), QString("0.2.0"));
        server.reply = release("0.3.0"); // the next one is mentioned again
        s.remove("updates/checked");
        u.checkIfDue();
        finish(u);
        QCOMPARE(u.version(), QString("0.3.0"));
    }
    void quietWhenNothingIsNew()
    {
        Server server;
        QSettings s(dir.filePath("d.ini"), QSettings::IniFormat);
        Updates u(&s, "0.10.0", server.url(), nullptr);
        QSignalSpy said(&u, &Updates::message);
        server.reply = release("0.9.0"); // older, although "9" looks larger
        u.checkIfDue();
        finish(u);
        QCOMPARE(u.version(), QString());
        QCOMPARE(said.size(), 0);
        u.check();
        finish(u);
        QCOMPARE(said.size(), 1);
        QCOMPARE(said[0][1].toBool(), false);
        // Trouble is only mentioned to those who asked, and tried again next time.
        s.remove("updates/checked");
        server.status = "500 Oops";
        u.checkIfDue();
        finish(u);
        QCOMPARE(said.size(), 1);
        QVERIFY(!s.contains("updates/checked"));
        server.status = "200 OK";
        server.reply = QByteArray(2 << 20, 'x');
        u.check();
        finish(u);
        QCOMPARE(said.size(), 2);
        QCOMPARE(said[1][1].toBool(), true);
        server.close(); // offline
        u.check();
        finish(u);
        QCOMPARE(said.size(), 3);
        u.setAutomatic(false);
        const int before = server.requests;
        u.checkIfDue();
        QVERIFY(!u.checking());
        QCOMPARE(server.requests, before);
    }
};
QTEST_GUILESS_MAIN(TestUpdates)
#include "tst_updates.moc"
