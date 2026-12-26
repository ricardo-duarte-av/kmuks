// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>

namespace kmuks::SearchQuery
{
/**
 * What is typed in the search field, for gomuks' search_local. gomuks passes "search_term" to
 * SQLite's full-text search as is, where most punctuation is syntax ("/robots.txt" is an error):
 * here every word is quoted, so it is only ever text. All the words must be in a message; the
 * last one may be the start of a word; "words in quotes" must follow each other.
 *
 * The index has only letters and digits. A search without any ("🎉", "->") looks in the
 * messages themselves instead ("raw_like"): slower, and the answer has to be checked with
 * matchesLiterally(). Such a search can take two requests, whose answers go together: homeservers
 * may send "🎉" as "\ud83c\udf89", and gomuks stores events as they came.
 *
 * Empty if there is nothing to look for.
 */
QList<QJsonObject> localParams(const QString &query);

/** Whether @p query has nothing the index knows, so that it is looked for as it is. */
bool isLiteral(const QString &query);

/** For a literal @p query: whether @p content (of an event) really has it in its text. */
bool matchesLiterally(const QString &query, const QJsonObject &content);

/** @p text as HTML (Text.StyledText), with what @p query looks for in bold. */
QString marked(const QString &text, const QString &query);
}
