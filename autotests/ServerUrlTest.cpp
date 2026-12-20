// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/ServerUrl.h"

#include <QTest>

using namespace Qt::StringLiterals;
using namespace kmuks;

class ServerUrlTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void parse_data()
    {
        QTest::addColumn<QString>("input");
        QTest::addColumn<QString>("expected");
        QTest::newRow("bare host") << u"gomuks.example.com"_s << u"https://gomuks.example.com"_s;
        QTest::newRow("trailing slash") << u"https://gomuks.example.com/"_s << u"https://gomuks.example.com"_s;
        QTest::newRow("prefix") << u" https://example.com/gomuks/ "_s << u"https://example.com/gomuks"_s;
        QTest::newRow("http port") << u"http://127.0.0.1:29325"_s << u"http://127.0.0.1:29325"_s;
        QTest::newRow("empty") << u"  "_s << QString();
        QTest::newRow("other scheme") << u"ftp://example.com"_s << QString();
        QTest::newRow("query") << u"https://example.com/?x=1"_s << QString();
    }
    void parse()
    {
        QFETCH(QString, input);
        QFETCH(QString, expected);
        const auto url = parseServerUrl(input);
        QCOMPARE(url ? url->toString() : QString(), expected);
    }

    void gomuksPaths()
    {
        QCOMPARE(gomuksUrl(QUrl(u"https://example.com"_s), {u"exec"_s, u"get_state"_s}).toString(), u"https://example.com/_gomuks/exec/get_state"_s);
        QCOMPARE(gomuksUrl(QUrl(u"https://example.com/gm/"_s), {u"sse"_s}).toString(), u"https://example.com/gm/_gomuks/sse"_s);
        // Media IDs are opaque path segments.
        QCOMPARE(gomuksUrl(QUrl(u"https://example.com"_s), {u"media"_s, u"matrix.org"_s, u"a/b"_s}).toString(QUrl::FullyEncoded),
                 u"https://example.com/_gomuks/media/matrix.org/a%2Fb"_s);
    }

    void passwordPolicy()
    {
        QVERIFY(mayCarryPassword(QUrl(u"https://gomuks.example.com"_s)));
        QVERIFY(mayCarryPassword(QUrl(u"http://localhost:29325"_s)));
        QVERIFY(mayCarryPassword(QUrl(u"http://127.0.0.1:29325"_s)));
        QVERIFY(mayCarryPassword(QUrl(u"http://[::1]:29325"_s)));
        QVERIFY(!mayCarryPassword(QUrl(u"http://192.168.1.10:29325"_s)));
        QVERIFY(!mayCarryPassword(QUrl(u"http://gomuks.example.com"_s)));
    }

    void sameOrigin()
    {
        const QUrl server(u"https://example.com/gm"_s);
        QVERIFY(isSameOrigin(QUrl(u"https://example.com:443/gm/_gomuks/sse"_s), server));
        QVERIFY(isSameOrigin(QUrl(u"https://EXAMPLE.com/other"_s), server));
        QVERIFY(!isSameOrigin(QUrl(u"http://example.com/gm"_s), server));
        QVERIFY(!isSameOrigin(QUrl(u"https://example.com:8443/gm"_s), server));
        QVERIFY(!isSameOrigin(QUrl(u"https://tiles.example.org/"_s), server));
    }
};

QTEST_GUILESS_MAIN(ServerUrlTest)
#include "ServerUrlTest.moc"
