// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QUrl>

class QNetworkReply;

namespace kmuks
{
class Account;

/**
 * Files going to and from gomuks for one account: attachments opened or saved (gomuks decrypts
 * end-to-end encrypted ones), and files uploaded to be sent. Progress is reported per transfer ID.
 */
class MediaTransfers : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Each Account has one")

    Q_PROPERTY(bool uploading READ uploading NOTIFY uploadsChanged)
    Q_PROPERTY(double uploadProgress READ uploadProgress NOTIFY uploadsChanged)

public:
    explicit MediaTransfers(Account *account);

    /** Downloads an attachment to the cache and opens it with the default application. */
    Q_INVOKABLE QString open(const QString &mxc, bool encrypted, const QString &fileName);
    /** Downloads an attachment to @p target (a local file URL). */
    Q_INVOKABLE QString save(const QString &mxc, bool encrypted, const QUrl &target);
    /** Uploads @p file and sends it to @p roomId, with an optional caption. */
    Q_INVOKABLE QString sendFile(const QString &roomId, const QUrl &file, const QString &caption = {});
    Q_INVOKABLE void cancel(const QString &transferId);

    bool uploading() const;
    double uploadProgress() const;

Q_SIGNALS:
    void progress(const QString &transferId, qint64 done, qint64 total);
    /** @p error is empty on success. */
    void finished(const QString &transferId, const QString &error);
    void uploadsChanged();

private:
    struct Transfer {
        QPointer<QNetworkReply> reply;
        bool upload = false;
        qint64 done = 0;
        qint64 total = 0;
    };
    QString download(const QString &mxc, bool encrypted, const QString &path, bool openWhenDone);
    QUrl mediaUrl(const QString &mxc, bool encrypted) const;
    void finish(const QString &id, const QString &error);

    Account *m_account;
    QHash<QString, Transfer> m_transfers;
};
}
