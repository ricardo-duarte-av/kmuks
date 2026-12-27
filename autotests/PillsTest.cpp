// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Pills.h"

#include <QTest>

using namespace Qt::StringLiterals;
using namespace kmuks;

namespace
{
QString link(const QString &kind, const QString &href, const QString &label)
{
    return u"<a class=\"hicli-matrix-uri hicli-matrix-uri-"_s + kind + u"\" href=\""_s + href + u"\">"_s + label + u"</a>"_s;
}

QString pill(const QString &href, const QString &start, const QString &end)
{
    return u"<a class=\"kmuks-pill\" href=\""_s + href + u"\">"_s + start + u"<span class=\"kmuks-pill-end\">"_s + end + u"</span></a>"_s;
}

QString before(const QString &c)
{
    return u"<span class=\"kmuks-pill-before\">"_s + c + u"</span>"_s;
}

QString mark(const QString &html, const QString &name = {})
{
    return markPills(html, [&](const MatrixUri &) {
        return name;
    });
}

const QString Penny = u"matrix:u/plate:starstruck.systems"_s;
}

class PillsTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void sendersName()
    {
        // The name in the message wins over the member's.
        const QString html = u"ping "_s + link(u"user"_s, Penny, u"penny"_s) + u"!"_s;
        QCOMPARE(mark(html, u"Other"_s), u"ping"_s + before(u" "_s) + pill(Penny, u"penn"_s, u"y"_s) + u"!"_s);
        QVERIFY(unnamedMentions(html).isEmpty());
    }

    void membersName()
    {
        // gomuks puts the class after the link when it makes the link itself.
        const QString html = u"<a href=\""_s + Penny + u"\" class=\"hicli-matrix-uri hicli-matrix-uri-user hicli-matrix-uri-plaintext\">@plate:starstruck.systems</a>"_s;
        QCOMPARE(unnamedMentions(html), QStringList{u"@plate:starstruck.systems"_s});
        QCOMPARE(mark(html, u"A <b> c"_s), pill(Penny, u"A\u00a0&lt;b&gt;\u00a0"_s, u"c"_s));
        QCOMPARE(mark(html), pill(Penny, u"@plate:starstruck.system"_s, u"s"_s));
        const QString url = link(u"user"_s, Penny, u"https://matrix.to/#/@plate:starstruck.systems"_s);
        QCOMPARE(mark(url, u"Penny"_s), pill(Penny, u"Penn"_s, u"y"_s));
    }

    void rooms()
    {
        const QString alias = u"matrix:r/room:example.org"_s;
        QCOMPARE(mark(link(u"room-alias"_s, alias, u"#room:example.org"_s), u"The Room"_s), pill(alias, u"The\u00a0Roo"_s, u"m"_s));
        QCOMPARE(mark(link(u"room-alias"_s, alias, u"#room:example.org"_s)), pill(alias, u"#room:example.or"_s, u"g"_s));
        const QString event = u"matrix:roomid/abc:example.org/e/def?via=a.org&amp;via=b.org"_s;
        // Links to a message: the sender's words stay a link.
        const QString words = link(u"event-id"_s, event, u"see this"_s);
        QCOMPARE(mark(words, u"Name"_s), words);
        const QString bare = link(u"event-id"_s, event, u"https://matrix.to/#/!abc:example.org/$def"_s);
        QCOMPARE(mark(bare), bare);
        QCOMPARE(mark(bare, u"In X"_s), pill(event, u"In\u00a0"_s, u"X"_s));
    }

    void plainText()
    {
        QCOMPARE(plainToRich(u"a <b>\nc"_s, true), u"a &lt;b&gt;<br>c"_s);
        const auto user = [](const QString &label) {
            return u"<a class=\"hicli-matrix-uri hicli-matrix-uri-user\" href=\"matrix:u/al:a.org\">"_s + label + u"</a>"_s;
        };
        QCOMPARE(plainToRich(u"By @al:a.org."_s, true), u"By "_s + user(u"@al:a.org"_s) + u"."_s);
        QCOMPARE(plainToRich(u"By @al:a.org."_s), u"By @al:a.org."_s);
        QCOMPARE(plainToRich(u"https:/"_s + u"/matrix.to/#/@al:a.org, x"_s, true), user(u"https:/"_s + u"/matrix.to/#/@al:a.org"_s) + u", x"_s);
        QCOMPARE(plainToRich(u"(#r:a.org:8448)"_s, true),
                 u"(<a class=\"hicli-matrix-uri hicli-matrix-uri-room\" href=\"matrix:r/r:a.org:8448\">#r:a.org:8448</a>)"_s);
        // Neither e-mail addresses nor parts of other links.
        QCOMPARE(plainToRich(u"me@al:a.org"_s, true), u"me@al:a.org"_s);
        const QString page = u"https:/"_s + u"/a.org/@al:a.org"_s;
        QCOMPARE(plainToRich(page, true), u"<a href=\""_s + page + u"\">"_s + page + u"</a>"_s);
        QCOMPARE(mark(plainToRich(u"@al:a.org"_s, true), u"Al"_s), pill(u"matrix:u/al:a.org"_s, u"A"_s, u"l"_s));
    }

    void edges()
    {
        const QString p = pill(Penny, u"penn"_s, u"y"_s);
        const QString a = link(u"user"_s, Penny, u"penny"_s);
        QCOMPARE(mark(u"<p>"_s + a + u"</p>"_s), u"<p>"_s + p + u"</p>"_s);
        QCOMPARE(mark(u"it&#39;"_s + a), u"it"_s + before(u"&#39;"_s) + p);
        QCOMPARE(mark(u"\U0001F600"_s + a), before(u"\U0001F600"_s) + p);
        // Whole graphemes; long names cut.
        QCOMPARE(mark(link(u"user"_s, Penny, u"a\U0001F600"_s)), pill(Penny, u"a"_s, u"\U0001F600"_s));
        QCOMPARE(mark(link(u"user"_s, Penny, QString(60, u'x'))), pill(Penny, QString(40, u'x'), u"…"_s));
        const QString other = u"<a href=\"https://example.org\">x</a>"_s;
        QCOMPARE(mark(other + a), other + p);
    }
};

QTEST_GUILESS_MAIN(PillsTest)
#include "PillsTest.moc"
