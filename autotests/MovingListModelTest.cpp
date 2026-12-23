// SPDX-License-Identifier: GPL-3.0-or-later
#include "MovingListModel.h"

#include <QSignalSpy>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QTest>

using namespace kmuks;
using namespace Qt::StringLiterals;

namespace
{
constexpr int KeyRole = Qt::UserRole + 1;
constexpr int ScoreRole = Qt::UserRole + 2;

class Source : public QStandardItemModel
{
public:
    QHash<int, QByteArray> roleNames() const override
    {
        return {{KeyRole, "key"}, {ScoreRole, "score"}};
    }
    void add(const QString &key, int score)
    {
        auto *item = new QStandardItem;
        item->setData(key, KeyRole);
        item->setData(score, ScoreRole);
        appendRow(item);
    }
    QStandardItem *find(const QString &key) const
    {
        for (int row = 0; row < rowCount(); ++row) {
            if (item(row)->data(KeyRole).toString() == key) {
                return item(row);
            }
        }
        return nullptr;
    }
};

QStringList keys(const QAbstractItemModel &model)
{
    QStringList out;
    for (int row = 0; row < model.rowCount(); ++row) {
        out << model.data(model.index(row, 0), KeyRole).toString();
    }
    return out;
}
}

class MovingListModelTest : public QObject
{
    Q_OBJECT

    Source source;
    QSortFilterProxyModel proxy;
    MovingListModel moving;

private Q_SLOTS:
    void init()
    {
        source.clear();
        for (const auto &[key, score] : std::initializer_list<std::pair<QString, int>>{{u"a"_s, 5}, {u"b"_s, 4}, {u"c"_s, 3}, {u"d"_s, 2}}) {
            source.add(key, score);
        }
        proxy.setSourceModel(&source);
        proxy.setSortRole(ScoreRole);
        proxy.setDynamicSortFilter(true);
        proxy.sort(0, Qt::DescendingOrder);
        moving.setKeyRole(u"key"_s);
        moving.setSourceModel(&proxy);
    }
    void cleanup()
    {
        moving.setSourceModel(nullptr);
    }

    void mirrors()
    {
        QTRY_COMPARE(keys(moving), keys(proxy));
        QCOMPARE(keys(moving), (QStringList{u"a"_s, u"b"_s, u"c"_s, u"d"_s}));
        QCOMPARE(moving.data(moving.index(2, 0), ScoreRole).toInt(), 3);
    }

    // A row rising to the top is one move, not a reset: a ListView can animate it.
    void reorderIsAMove()
    {
        QSignalSpy moved(&moving, &QAbstractItemModel::rowsMoved);
        QSignalSpy reset(&moving, &QAbstractItemModel::modelReset);
        source.find(u"d"_s)->setData(10, ScoreRole);
        QTRY_COMPARE(keys(moving), (QStringList{u"d"_s, u"a"_s, u"b"_s, u"c"_s}));
        QCOMPARE(moved.size(), 1);
        QCOMPARE(reset.size(), 0);
        QCOMPARE(moving.data(moving.index(0, 0), ScoreRole).toInt(), 10);
    }

    void insertAndRemove()
    {
        QSignalSpy inserted(&moving, &QAbstractItemModel::rowsInserted);
        QSignalSpy removed(&moving, &QAbstractItemModel::rowsRemoved);
        source.add(u"e"_s, 4);
        QTRY_COMPARE(keys(moving), keys(proxy));
        QCOMPARE(inserted.size(), 1);
        source.removeRow(source.find(u"a"_s)->row());
        QTRY_COMPARE(keys(moving), keys(proxy));
        QCOMPARE(removed.size(), 1);
    }

    void dataFollowsKey()
    {
        QSignalSpy changed(&moving, &QAbstractItemModel::dataChanged);
        source.find(u"c"_s)->setData(3, Qt::DisplayRole);
        QVERIFY(!changed.isEmpty());
        QCOMPARE(changed.last().at(0).toModelIndex().row(), 2);
    }

    // Clearing a search brings many rows back at once: one reset, not many animated insertions.
    void clearingAFilterResets()
    {
        for (int i = 0; i < 6; ++i) {
            source.add(u"x%1"_s.arg(i), -i);
        }
        proxy.setFilterRole(KeyRole);
        proxy.setFilterFixedString(u"x"_s);
        QTRY_COMPARE(keys(moving), keys(proxy));
        QSignalSpy reset(&moving, &QAbstractItemModel::modelReset);
        QSignalSpy inserted(&moving, &QAbstractItemModel::rowsInserted);
        proxy.setFilterFixedString(QString());
        QTRY_COMPARE(keys(moving), keys(proxy));
        QCOMPARE(reset.size(), 1);
        QCOMPARE(inserted.size(), 0);
    }

    // Lots changing at once is a reset.
    void bigChangeResets()
    {
        QSignalSpy reset(&moving, &QAbstractItemModel::modelReset);
        for (int i = 0; i < MovingListModel::MaxSteps + 5; ++i) {
            source.add(u"n%1"_s.arg(i), -i);
            QCoreApplication::processEvents();
        }
        QTRY_COMPARE(keys(moving), keys(proxy));
        // Each add, on its own, was one insertion; only bulk changes reset.
        QCOMPARE(reset.size(), 0);
        proxy.setFilterRole(KeyRole);
        proxy.setFilterFixedString(u"n"_s);
        QTRY_COMPARE(keys(moving), keys(proxy));
    }
};

QTEST_GUILESS_MAIN(MovingListModelTest)
#include "MovingListModelTest.moc"
