// SPDX-License-Identifier: GPL-3.0-or-later

#include <QApplication>
#include <QFile>
#include <QTimer>
#include <QWheelEvent>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>

#include <KAboutData>
#include <KConfigGroup>
#include <KSharedConfig>
#include <KDBusService>
#include <KIconTheme>
#include <KLocalizedQmlContext>
#include <KLocalizedString>
#include <KStyleManager>
#include <KWindowSystem>

#include "app/Account.h"
#include "app/AccountManager.h"
#include "app/MediaTransfers.h"
#include "app/BlurhashImageProvider.h"
#include "app/MediaImageProvider.h"
#include "app/Notifier.h"
#include "app/TrayIcon.h"
#include "kmuks-version.h"

using namespace Qt::StringLiterals;

namespace
{
void raiseWindow(QQmlApplicationEngine &engine)
{
    const auto roots = engine.rootObjects();
    if (roots.isEmpty()) {
        return;
    }
    auto *window = qobject_cast<QQuickWindow *>(roots.first());
    if (!window) {
        return;
    }
    // On Wayland KDBusService has put the caller's XDG activation token into the environment;
    // updateStartupId() hands it to the compositor so it lets us take focus.
    KWindowSystem::updateStartupId(window);
    window->show();
    window->raise();
    KWindowSystem::activateWindow(window);
}
} // namespace

int main(int argc, char *argv[])
{
    // Must run before the application object exists: makes Breeze icons available
    // (and follow the Plasma icon theme) even when not running inside Plasma.
    KIconTheme::initTheme();

    QApplication app(argc, argv);

    KLocalizedString::setApplicationDomain("kmuks");

    KAboutData about(u"kmuks"_s,
                     i18nc("@title", "kmuks"),
                     QStringLiteral(KMUKS_VERSION_STRING),
                     i18n("A native client for gomuks, the always-on Matrix client"),
                     KAboutLicense::GPL_V3,
                     i18n("© 2026 the kmuks authors"));
    about.setOrganizationDomain("aguiarvieira.pt");
    about.setDesktopFileName(QStringLiteral(KMUKS_APP_ID));
    about.setHomepage(u"https://github.com/ricardo-duarte-av/kmuks"_s);
    about.setBugAddress("https://github.com/ricardo-duarte-av/kmuks/issues");
    about.addAuthor(u"Ricardo Duarte"_s);
    KAboutData::setApplicationData(about);

    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral(KMUKS_APP_ID), QIcon(u":/icons/" KMUKS_APP_ID ".svg"_s)));

    // Follow the Plasma widget style and colour scheme; fall back to Breeze/Fusion elsewhere.
    KStyleManager::initStyle();
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(u"org.kde.desktop"_s);
    }

    // One instance per user session; a second launch focuses the first one.
    KDBusService service(KDBusService::Unique);

    kmuks::AccountManager accounts(nullptr);

    QQmlApplicationEngine engine;
    KLocalization::setupLocalizedContext(&engine);
    engine.addImageProvider(u"kmuks"_s, new kmuks::MediaImageProvider(&accounts));
    engine.addImageProvider(u"blurhash"_s, new kmuks::BlurhashImageProvider);
    accounts.load();

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] {
        QCoreApplication::exit(1);
    }, Qt::QueuedConnection);
    engine.loadFromModule("pt.aguiarvieira.kmuks", "Main");

    // Development aid: with KMUKS_DEV_GRAB=<dir>, creating <dir>/request makes kmuks render its
    // window to <dir>/window.png, even when the window is covered by others; <dir>/wheel scrolls;
    // <dir>/sendfile holding "<room ID> <path>" sends that file as if picked in the file dialog.
    if (const QString grabDir = qEnvironmentVariable("KMUKS_DEV_GRAB"); !grabDir.isEmpty()) {
        auto *poll = new QTimer(&app);
        QObject::connect(poll, &QTimer::timeout, &app, [&engine, &accounts, grabDir] {
            if (engine.rootObjects().isEmpty()) {
                return;
            }
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            if (!window) {
                return;
            }
            // <dir>/wheel holding "x y steps" scrolls there like a mouse wheel (steps > 0: up).
            QFile wheel(grabDir + u"/wheel"_s);
            if (wheel.open(QIODevice::ReadOnly)) {
                const QList<QByteArray> parts = wheel.readAll().simplified().split(' ');
                wheel.remove();
                if (parts.size() == 3) {
                    const QPointF at(parts[0].toDouble(), parts[1].toDouble());
                    const int steps = parts[2].toInt();
                    for (int i = 0; i < std::abs(steps); ++i) {
                        QWheelEvent event(at, window->mapToGlobal(at), QPoint(), QPoint(0, steps > 0 ? 120 : -120), Qt::NoButton, Qt::NoModifier,
                                          Qt::NoScrollPhase, false);
                        QCoreApplication::sendEvent(window, &event);
                    }
                }
            }
            QFile sendFile(grabDir + u"/sendfile"_s);
            if (sendFile.open(QIODevice::ReadOnly)) {
                const QString line = QString::fromUtf8(sendFile.readAll()).trimmed();
                sendFile.remove();
                const qsizetype space = line.indexOf(u' ');
                if (space > 0 && !accounts.accounts().isEmpty()) {
                    accounts.accounts().first()->transfers()->sendFile(line.left(space), QUrl::fromLocalFile(line.mid(space + 1)));
                }
            }
            if (QFile::remove(grabDir + u"/request"_s)) {
                window->grabWindow().save(grabDir + u"/window.png"_s);
            }
        });
        poll->start(250);
    }

    kmuks::Notifier notifier(&accounts);

    // With a tray icon, closing the window keeps kmuks running, and notifying.
    const bool closeToTray = KSharedConfig::openConfig()->group(u"General"_s).readEntry("CloseToTray", true);
    std::unique_ptr<kmuks::TrayIcon> tray;
    if (closeToTray && !engine.rootObjects().isEmpty()) {
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first())) {
            tray = std::make_unique<kmuks::TrayIcon>(&accounts, window);
            app.setQuitOnLastWindowClosed(false);
        }
    }

    QObject::connect(&service, &KDBusService::activateRequested, &app, [&engine](const QStringList &, const QString &) {
        raiseWindow(engine);
    });

    return app.exec();
}
