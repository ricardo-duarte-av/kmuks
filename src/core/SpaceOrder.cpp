// SPDX-License-Identifier: GPL-3.0-or-later
#include "SpaceOrder.h"

#include <QSet>

namespace kmuks::SpaceOrder
{
namespace
{
constexpr int First = 0x20;
constexpr int Base = 0x7F - First; // ' ' to '~'
}

QString between(const QString &lower, const std::optional<QString> &upperIn)
{
    std::optional<QString> upper = upperIn;
    QString out;
    for (qsizetype i = 0; i < 50; ++i) {
        const int low = i < lower.size() ? lower.at(i).unicode() - First : 0;
        const int high = upper ? (i < upper->size() ? upper->at(i).unicode() - First : 0) : Base;
        if (low == high) {
            out += QChar(low + First);
            continue;
        }
        const int middle = (low + high) / 2;
        if (middle > low) {
            out += QChar(middle + First);
            return out;
        }
        // Next to each other: keep the lower digit, then anything above the rest of lower.
        out += QChar(low + First);
        upper.reset();
    }
    return out;
}

QHash<QString, QString> reorder(const QStringList &wanted, const QHash<QString, QString> &orders)
{
    // Spaces at the end without an order, already by ID, can stay without one.
    qsizetype tail = wanted.size();
    while (tail > 0 && !orders.contains(wanted.at(tail - 1)) && (tail == wanted.size() || wanted.at(tail - 1) < wanted.at(tail))) {
        --tail;
    }
    // Of the rest, the longest run whose orders already increase is kept (longest increasing
    // subsequence, patience style).
    QList<qsizetype> candidates; // indices into wanted, of the ordered ones
    for (qsizetype i = 0; i < tail; ++i) {
        if (orders.contains(wanted.at(i))) {
            candidates << i;
        }
    }
    QList<qsizetype> tails; // positions in candidates: the smallest end of a run of each length
    QList<qsizetype> previous(candidates.size(), -1);
    for (qsizetype c = 0; c < candidates.size(); ++c) {
        const QString &order = orders.value(wanted.at(candidates.at(c)));
        qsizetype low = 0;
        qsizetype high = tails.size();
        while (low < high) {
            const qsizetype middle = (low + high) / 2;
            if (orders.value(wanted.at(candidates.at(tails.at(middle)))) < order) {
                low = middle + 1;
            } else {
                high = middle;
            }
        }
        previous[c] = low > 0 ? tails.at(low - 1) : -1;
        if (low == tails.size()) {
            tails << c;
        } else {
            tails[low] = c;
        }
    }
    QSet<qsizetype> keep;
    for (qsizetype c = tails.isEmpty() ? -1 : tails.last(); c >= 0; c = previous.at(c)) {
        keep.insert(candidates.at(c));
    }

    QHash<QString, QString> changes;
    QString last;
    for (qsizetype i = 0; i < tail; ++i) {
        const QString &id = wanted.at(i);
        if (keep.contains(i)) {
            last = orders.value(id);
            continue;
        }
        // Below the next kept one, if any.
        std::optional<QString> upper;
        for (qsizetype j = i + 1; j < tail; ++j) {
            if (keep.contains(j)) {
                upper = orders.value(wanted.at(j));
                break;
            }
        }
        last = between(last, upper);
        changes.insert(id, last);
    }
    return changes;
}
}
