// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QPointer>
#include <QQmlEngine>

namespace kmuks
{
/**
 * A flat list model shown as its rows move: mirrors @p sourceModel, but where the source changes
 * its order all at once (a QSortFilterProxyModel re-sorting announces a layout change, which a
 * ListView can't animate), this one announces each row moved, inserted or removed, so the view's
 * transitions play. Rows are told apart by @p keyRole (a role name), unique per row.
 */
class MovingListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QAbstractItemModel *sourceModel READ sourceModel WRITE setSourceModel NOTIFY sourceModelChanged)
    Q_PROPERTY(QString keyRole READ keyRole WRITE setKeyRole NOTIFY keyRoleChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    explicit MovingListModel(QObject *parent = nullptr);

    QAbstractItemModel *sourceModel() const
    {
        return m_source;
    }
    void setSourceModel(QAbstractItemModel *model);
    QString keyRole() const
    {
        return m_keyRoleName;
    }
    void setKeyRole(const QString &role);
    int count() const
    {
        return int(m_keys.size());
    }

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    /** Changes past this many rows are shown as a reset instead (a new search, say). */
    static constexpr int MaxSteps = 60;

Q_SIGNALS:
    void sourceModelChanged();
    void keyRoleChanged();
    void countChanged();

private:
    /** Brings the rows in line with the source: removals, insertions, then moves. */
    void sync();
    void reset();
    QStringList sourceKeys() const;
    void sourceDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles);

    QPointer<QAbstractItemModel> m_source;
    QString m_keyRoleName;
    int m_keyRole = -1;
    /** The rows as shown, by key. */
    QStringList m_keys;
    /** Key → the source row it is at now. */
    QHash<QString, int> m_sourceRows;
};
}
