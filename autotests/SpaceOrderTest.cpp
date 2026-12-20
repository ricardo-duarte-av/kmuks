// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/SpaceOrder.h"

#include <QRandomGenerator>
#include <QTest>

using namespace kmuks;
using namespace Qt::StringLiterals;

class SpaceOrderTest : public QObject
{
    Q_OBJECT

    /** The ids as they would sort with @p orders: ordered first, by order, then the rest by id. */
    static QStringList sorted(QStringList ids, const QHash<QString, QString> &orders)
    {
        std::sort(ids.begin(), ids.end(), [&](const QString &a, const QString &b) {
            const bool hasA = orders.contains(a);
            const bool hasB = orders.contains(b);
            if (hasA != hasB) {
                return hasA;
            }
            if (hasA && orders.value(a) != orders.value(b)) {
                return orders.value(a) < orders.value(b);
            }
            return a < b;
        });
        return ids;
    }

private Q_SLOTS:
    void between_data()
    {
        QTest::addColumn<QString>("lower");
        QTest::addColumn<QString>("upper");
        QTest::addColumn<bool>("hasUpper");
        QTest::newRow("empty") << QString() << QString() << false;
        QTest::newRow("after") << u"a"_s << QString() << false;
        QTest::newRow("gap") << u"a"_s << u"z"_s << true;
        QTest::newRow("adjacent") << u"a"_s << u"b"_s << true;
        QTest::newRow("prefix") << u"a"_s << u"a!"_s << true;
        QTest::newRow("start") << QString() << u"a"_s << true;
        QTest::newRow("tilde") << u"~"_s << QString() << false;
        QTest::newRow("long") << u"ab~~~"_s << u"ac"_s << true;
    }
    void between()
    {
        QFETCH(QString, lower);
        QFETCH(QString, upper);
        QFETCH(bool, hasUpper);
        const QString result = SpaceOrder::between(lower, hasUpper ? std::optional(upper) : std::nullopt);
        QVERIFY2(result > lower, qPrintable(result));
        if (hasUpper) {
            QVERIFY2(result < upper, qPrintable(result));
        }
        QVERIFY(!result.endsWith(u' '));
        for (const QChar c : result) {
            QVERIFY(c.unicode() >= 0x20 && c.unicode() <= 0x7E);
        }
    }

    void move_data()
    {
        QTest::addColumn<QStringList>("ids");
        QTest::addColumn<QStringList>("orderStrings");
        QTest::addColumn<QString>("moved");
        QTest::addColumn<int>("to");
        QTest::addColumn<int>("maxChanges");
        // orderStrings: one per id, empty for none.
        const QStringList abcd{u"!a"_s, u"!b"_s, u"!c"_s, u"!d"_s};
        QTest::newRow("unordered, to top") << abcd << QStringList{{}, {}, {}, {}} << u"!c"_s << 0 << 1;
        QTest::newRow("unordered, to middle") << abcd << QStringList{{}, {}, {}, {}} << u"!d"_s << 1 << 2;
        QTest::newRow("ordered, between") << abcd << QStringList{u"a"_s, u"b"_s, u"c"_s, u"d"_s} << u"!d"_s << 1 << 1;
        QTest::newRow("ordered, to end") << abcd << QStringList{u"a"_s, u"b"_s, u"c"_s, u"d"_s} << u"!a"_s << 3 << 1;
        QTest::newRow("some ordered") << abcd << QStringList{u"m"_s, u"n"_s, {}, {}} << u"!d"_s << 3 << 2;
        QTest::newRow("ties") << abcd << QStringList{u"a"_s, u"a"_s, u"a"_s, u"a"_s} << u"!d"_s << 1 << 4;
    }
    void move()
    {
        QFETCH(QStringList, ids);
        QFETCH(QStringList, orderStrings);
        QFETCH(QString, moved);
        QFETCH(int, to);
        QFETCH(int, maxChanges);
        QHash<QString, QString> orders;
        for (int i = 0; i < ids.size(); ++i) {
            if (!orderStrings.at(i).isEmpty()) {
                orders.insert(ids.at(i), orderStrings.at(i));
            }
        }
        const QStringList before = sorted(ids, orders);
        QStringList expected = before;
        expected.removeAll(moved);
        expected.insert(to, moved);
        const QHash<QString, QString> changes = SpaceOrder::reorder(expected, orders);
        QVERIFY(changes.size() <= maxChanges);
        for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
            orders.insert(it.key(), it.value());
        }
        QCOMPARE(sorted(ids, orders), expected);
    }

    void reorderKeepsWhatItCan()
    {
        // Ten spaces in order a..j; one moved from the end to the front changes only that one.
        QStringList ids;
        QHash<QString, QString> orders;
        for (int i = 0; i < 10; ++i) {
            ids << u"!%1"_s.arg(i);
            orders.insert(ids.last(), QString(QChar(u'a' + i)));
        }
        QStringList wanted = ids;
        wanted.move(9, 0);
        const auto changes = SpaceOrder::reorder(wanted, orders);
        QCOMPARE(changes.size(), 1);
        QVERIFY(changes.contains(u"!9"_s));
        auto after = orders;
        after.insert(changes);
        QCOMPARE(sorted(ids, after), wanted);
    }

    void reorderUnorderedTail()
    {
        // None has an order: the ones left at the end, by ID, need none.
        const QStringList ids{u"!a"_s, u"!b"_s, u"!c"_s, u"!d"_s};
        const QStringList wanted{u"!c"_s, u"!a"_s, u"!b"_s, u"!d"_s};
        const auto changes = SpaceOrder::reorder(wanted, {});
        QCOMPARE(changes.size(), 1);
        QCOMPARE(sorted(ids, changes), wanted);
    }

    void reorderRandom()
    {
        // Thirty spaces, some with orders (ties too), shuffled again and again.
        QRandomGenerator random(1383);
        for (int round = 0; round < 300; ++round) {
            QStringList ids;
            QHash<QString, QString> orders;
            for (int i = 0; i < 30; ++i) {
                ids << u"!space%1"_s.arg(i, 2, 10, QChar(u'0'));
                if (random.bounded(3) != 0) {
                    QString order;
                    const int length = 1 + random.bounded(3);
                    for (int c = 0; c < length; ++c) {
                        order += QChar(0x21 + random.bounded(0x7E - 0x21));
                    }
                    orders.insert(ids.last(), order);
                }
            }
            QStringList wanted = ids;
            for (int i = wanted.size() - 1; i > 0; --i) {
                wanted.swapItemsAt(i, random.bounded(i + 1));
            }
            const auto changes = SpaceOrder::reorder(wanted, orders);
            auto after = orders;
            after.insert(changes);
            QCOMPARE(sorted(ids, after), wanted);
            for (const QString &order : changes) {
                QVERIFY(order.size() <= 50);
            }
            // Asked again with the order now set, nothing more changes.
            QVERIFY(SpaceOrder::reorder(wanted, after).isEmpty());
        }
    }
};

QTEST_GUILESS_MAIN(SpaceOrderTest)
#include "SpaceOrderTest.moc"
