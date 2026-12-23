// SPDX-License-Identifier: GPL-3.0-or-later
#include "MovingListModel.h"

#include <QSet>
#include <QTimer>

namespace kmuks
{
MovingListModel::MovingListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

void MovingListModel::setSourceModel(QAbstractItemModel *model)
{
    if (m_source == model) {
        return;
    }
    if (m_source) {
        disconnect(m_source, nullptr, this, nullptr);
    }
    m_source = model;
    if (m_source) {
        // Every change of rows or order is worked out again from the keys.
        connect(m_source, &QAbstractItemModel::layoutChanged, this, &MovingListModel::scheduleSync);
        connect(m_source, &QAbstractItemModel::rowsInserted, this, &MovingListModel::scheduleSync);
        connect(m_source, &QAbstractItemModel::rowsRemoved, this, &MovingListModel::scheduleSync);
        connect(m_source, &QAbstractItemModel::rowsMoved, this, &MovingListModel::scheduleSync);
        connect(m_source, &QAbstractItemModel::modelReset, this, &MovingListModel::reset);
        connect(m_source, &QAbstractItemModel::dataChanged, this, &MovingListModel::sourceDataChanged);
    }
    reset();
    Q_EMIT sourceModelChanged();
}

void MovingListModel::setKeyRole(const QString &role)
{
    if (m_keyRoleName == role) {
        return;
    }
    m_keyRoleName = role;
    reset();
    Q_EMIT keyRoleChanged();
}

QStringList MovingListModel::sourceKeys() const
{
    QStringList keys;
    if (!m_source || m_keyRole < 0) {
        return keys;
    }
    const int rows = m_source->rowCount();
    keys.reserve(rows);
    for (int row = 0; row < rows; ++row) {
        keys << m_source->data(m_source->index(row, 0), m_keyRole).toString();
    }
    return keys;
}

void MovingListModel::reset()
{
    m_syncPending = false;
    const int before = count();
    beginResetModel();
    m_keyRole = -1;
    if (m_source) {
        m_keyRole = m_source->roleNames().key(m_keyRoleName.toUtf8(), -1);
    }
    m_keys = sourceKeys();
    m_sourceRows.clear();
    for (int row = 0; row < m_keys.size(); ++row) {
        m_sourceRows.insert(m_keys[row], row);
    }
    endResetModel();
    if (count() != before) {
        Q_EMIT countChanged();
    }
}

void MovingListModel::scheduleSync()
{
    // The rows shown keep reading the right source rows meanwhile (gone ones read nothing).
    const QStringList keys = sourceKeys();
    m_sourceRows.clear();
    for (int row = 0; row < keys.size(); ++row) {
        m_sourceRows.insert(keys[row], row);
    }
    if (!m_syncPending) {
        m_syncPending = true;
        QTimer::singleShot(0, this, [this] {
            if (m_syncPending) {
                sync();
            }
        });
    }
}

void MovingListModel::sync()
{
    m_syncPending = false;
    const QStringList target = sourceKeys();
    const int before = count();
    m_sourceRows.clear();
    for (int row = 0; row < target.size(); ++row) {
        m_sourceRows.insert(target[row], row);
    }
    const QSet<QString> wanted(target.cbegin(), target.cend());
    const QSet<QString> have(m_keys.cbegin(), m_keys.cend());

    // Many changes at once (a search typed, another space): not worth animating one by one.
    int removals = 0;
    for (const QString &key : std::as_const(m_keys)) {
        removals += wanted.contains(key) ? 0 : 1;
    }
    const int insertions = int(target.size()) - (int(m_keys.size()) - removals);
    // And the moves the walk below would make, counted first on a copy: all animated, or none.
    int moves = 0;
    if (removals + insertions <= MaxSteps) {
        QStringList keys = m_keys;
        keys.removeIf([&wanted](const QString &key) {
            return !wanted.contains(key);
        });
        for (int row = 0; row < target.size() && removals + insertions + moves <= MaxSteps; ++row) {
            if (row < keys.size() && keys[row] == target[row]) {
                continue;
            }
            const int from = have.contains(target[row]) ? int(keys.indexOf(target[row], row)) : -1;
            if (from >= 0) {
                keys.move(from, row);
                ++moves;
            } else {
                keys.insert(row, target[row]);
            }
        }
    }
    if (removals + insertions + moves > MaxSteps) {
        beginResetModel();
        m_keys = target;
        endResetModel();
        if (count() != before) {
            Q_EMIT countChanged();
        }
        return;
    }

    // Rows gone, from the bottom up.
    for (int row = int(m_keys.size()) - 1; row >= 0; --row) {
        if (!wanted.contains(m_keys[row])) {
            beginRemoveRows({}, row, row);
            m_keys.removeAt(row);
            endRemoveRows();
        }
    }
    // Then each row into place, top down: a new one inserted, a known one moved up to it.
    for (int row = 0; row < target.size(); ++row) {
        const QString &key = target[row];
        if (row < m_keys.size() && m_keys[row] == key) {
            continue;
        }
        if (!have.contains(key)) {
            beginInsertRows({}, row, row);
            m_keys.insert(row, key);
            endInsertRows();
            continue;
        }
        const int from = int(m_keys.indexOf(key, row));
        if (from < 0) {
            continue; // can't happen: kept keys are all in m_keys
        }
        beginMoveRows({}, from, from, {}, row);
        m_keys.move(from, row);
        endMoveRows();
    }
    if (count() != before) {
        Q_EMIT countChanged();
    }
}

void MovingListModel::sourceDataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles)
{
    if (!m_source || m_keyRole < 0) {
        return;
    }
    for (int sourceRow = topLeft.row(); sourceRow <= bottomRight.row(); ++sourceRow) {
        const QString key = m_source->data(m_source->index(sourceRow, 0), m_keyRole).toString();
        const int row = int(m_keys.indexOf(key));
        if (row >= 0) {
            Q_EMIT dataChanged(index(row), index(row), roles);
        }
    }
}

int MovingListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_keys.size());
}

QVariant MovingListModel::data(const QModelIndex &index, int role) const
{
    if (!m_source || !index.isValid() || index.row() >= m_keys.size()) {
        return {};
    }
    const int sourceRow = m_sourceRows.value(m_keys[index.row()], -1);
    if (sourceRow < 0) {
        return {};
    }
    return m_source->data(m_source->index(sourceRow, 0), role);
}

QHash<int, QByteArray> MovingListModel::roleNames() const
{
    return m_source ? m_source->roleNames() : QHash<int, QByteArray>();
}
}
