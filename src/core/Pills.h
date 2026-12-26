// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "MatrixUri.h"

#include <QString>
#include <QStringList>

#include <functional>

namespace kmuks
{
/**
 * Links to users and rooms in gomuks' sanitized HTML (a.hicli-matrix-uri) as pills. Each becomes
 * <a class="kmuks-pill">, with the character before it in <span class="kmuks-pill-before"> and its
 * last one in <span class="kmuks-pill-end">: MessageDelegate widens those two, for the pill's
 * padding, without adding characters that would be copied with the text.
 *
 * The sender's text for the link is kept, unless it is only the ID or the link itself: then
 * @p name gives the name to show (empty: none known, the ID is shown). Links to an event are only
 * pills in that second case, and only with a name.
 */
QString markPills(const QString &html, const std::function<QString(const MatrixUri &)> &name);

/** Users linked to in @p html without a name of their own: markPills will ask for one. */
QStringList unnamedMentions(const QString &html);
}
