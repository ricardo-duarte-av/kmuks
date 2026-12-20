// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QString>
#include <QStringList>
#include <optional>

namespace kmuks::SpaceOrder
{
/**
 * An MSC3230 order string (printable ASCII, compared as text) sorting after @p lower and before
 * @p upper (after everything if none). @p lower may be empty: the start.
 */
QString between(const QString &lower, const std::optional<QString> &upper);

/**
 * The order strings to set so the spaces sort as @p wanted (spaces without an order sort after
 * all that have one, by ID): those already in the right relative order are kept, so as few
 * change as possible.
 */
QHash<QString, QString> reorder(const QStringList &wanted, const QHash<QString, QString> &orders);
}
