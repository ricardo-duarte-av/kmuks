// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/SearchQuery.h"

#include <QTest>

using namespace Qt::StringLiterals;
using namespace kmuks;

class SearchQueryTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void localParams_data()
    {
        QTest::addColumn<QString>("query");
        QTest::addColumn<QString>("term");
        QTest::addColumn<QString>("like");

        QTest::newRow("empty") << u"  "_s << QString() << QString();
        QTest::newRow("word") << u"hello"_s << u"body : (\"hello\"*)"_s << QString();
        QTest::newRow("words") << u" hello  world "_s << u"body : (\"hello\" \"world\"*)"_s << QString();
        QTest::newRow("path") << u"/robots.txt"_s << u"body : (\"/robots.txt\"*)"_s << QString();
        QTest::newRow("syntax") << u"NOT (a:b* AND"_s << u"body : (\"NOT\" \"(a:b*\" \"AND\"*)"_s << QString();
        QTest::newRow("phrase") << u"\"hello world\""_s << u"body : (\"hello world\")"_s << QString();
        QTest::newRow("phrase and word") << u"\"hello world\" foo"_s << u"body : (\"hello world\" \"foo\"*)"_s << QString();
        QTest::newRow("open quote") << u"\"hello wor"_s << u"body : (\"hello wor\")"_s << QString();
        QTest::newRow("quote in a word") << u"5\"3"_s << u"body : (\"5\"\"3\"*)"_s << QString();
        QTest::newRow("symbol among words") << u"this / that"_s << u"body : (\"this\" \"that\"*)"_s << QString();
        QTest::newRow("other scripts") << u"olá 日本"_s << u"body : (\"olá\" \"日本\"*)"_s << QString();
        QTest::newRow("emoji") << u"🎉"_s << QString() << u"\"body\":%🎉"_s;
        QTest::newRow("emoji and ASCII") << u"->🎉"_s << QString() << u"\"body\":%->🎉"_s;
        QTest::newRow("symbols") << u" %_ "_s << QString() << u"\"body\":%\\%\\_"_s;
        QTest::newRow("json escapes") << u"\"\\"_s << QString() << u"\"body\":%\\\\\"\\\\\\\\"_s;
    }

    void localParams()
    {
        QFETCH(QString, query);
        QFETCH(QString, term);
        QFETCH(QString, like);
        const QList<QJsonObject> requests = SearchQuery::localParams(query);
        const QJsonObject params = requests.value(0);
        QCOMPARE(params.value(u"search_term"_s).toString(), term);
        QCOMPARE(params.value(u"raw_like"_s).toString(), like);
        QCOMPARE(SearchQuery::isLiteral(query), !like.isEmpty());
    }

    void escapedInJson()
    {
        const QList<QJsonObject> requests = SearchQuery::localParams(u"!🎉"_s);
        QCOMPARE(requests.size(), 2);
        QCOMPARE(requests[1].value(u"raw_like"_s).toString(), u"\"body\":%!\\\\ud83c\\\\udf89"_s);
        // Nothing to escape: once is enough.
        QCOMPARE(SearchQuery::localParams(u"->"_s).size(), 1);
        QVERIFY(SearchQuery::localParams(u" "_s).isEmpty());
    }

    void matchesLiterally()
    {
        // "raw_like" also finds what follows the text in the JSON.
        const QJsonObject content{{u"body"_s, u"no dots"_s}, {u"msgtype"_s, u"m.text"_s}};
        QVERIFY(!SearchQuery::matchesLiterally(u"."_s, content));
        QVERIFY(SearchQuery::matchesLiterally(u" 🎉 "_s, {{u"body"_s, u"party 🎉!"_s}}));
    }

    void marked_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("query");
        QTest::addColumn<QString>("html");

        QTest::newRow("nothing") << u"a < b\nc"_s << QString() << u"a &lt; b<br>c"_s;
        QTest::newRow("word") << u"Hello world"_s << u"hello"_s << u"<b>Hello</b> world"_s;
        QTest::newRow("path") << u"get /robots.txt"_s << u"/robots.txt"_s << u"get <b>/robots.txt</b>"_s;
        QTest::newRow("path's words") << u"robots.txt"_s << u"/robots.txt"_s << u"<b>robots</b>.<b>txt</b>"_s;
        QTest::newRow("not in the markup") << u"a & b\nbr amp"_s << u"amp br"_s << u"a &amp; b<br><b>br</b> <b>amp</b>"_s;
        QTest::newRow("escaped") << u"<b>x"_s << u"<b>"_s << u"<b>&lt;b&gt;</b>x"_s;
        QTest::newRow("symbol") << u"party 🎉"_s << u"🎉"_s << u"party <b>🎉</b>"_s;
        QTest::newRow("phrase") << u"hello world"_s << u"\"hello world\""_s << u"<b>hello world</b>"_s;
    }

    void marked()
    {
        QFETCH(QString, text);
        QFETCH(QString, query);
        QFETCH(QString, html);
        QCOMPARE(SearchQuery::marked(text, query), html);
    }
};

QTEST_GUILESS_MAIN(SearchQueryTest)
#include "SearchQueryTest.moc"
