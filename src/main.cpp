// SPDX-License-Identifier: GPL-3.0-or-later

#include <QApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>

#include <KAboutData>
#include <KDBusService>
#include <KIconTheme>
#include <KLocalizedQmlContext>
#include <KLocalizedString>
#include <KStyleManager>
#include <KWindowSystem>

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

    QQmlApplicationEngine engine;
    KLocalization::setupLocalizedContext(&engine);

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] {
        QCoreApplication::exit(1);
    }, Qt::QueuedConnection);
    engine.loadFromModule("pt.aguiarvieira.kmuks", "Main");

    QObject::connect(&service, &KDBusService::activateRequested, &app, [&engine](const QStringList &, const QString &) {
        raiseWindow(engine);
    });

    return app.exec();
}
