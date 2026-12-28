// SPDX-License-Identifier: GPL-3.0-or-later

#include <QApplication>
#include <QFile>
#include <QTimer>
#include <QKeyEvent>
#include <QQuickItem>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QFileInfo>
#include <QDir>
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
#include "app/AppSettings.h"
#include "app/MediaTransfers.h"
#include "app/BlurhashImageProvider.h"
#include "app/MapTileProvider.h"
#include "app/MediaImageProvider.h"
#include "app/Notifier.h"
#include "app/TrayIcon.h"
#include "kmuks-version.h"

using namespace Qt::StringLiterals;

namespace
{
void raiseWindow(QQmlApplicationEngine &engine, const QString &xdgActivationToken = {})
{
    const auto roots = engine.rootObjects();
    if (roots.isEmpty()) {
        return;
    }
    auto *window = qobject_cast<QQuickWindow *>(roots.first());
    if (!window) {
        return;
    }
    if (!xdgActivationToken.isEmpty()) {
        // From a notification. A hidden window (closed to the tray) takes the token from the
        // environment as it is shown; a shown one through KWindowSystem.
        qputenv("XDG_ACTIVATION_TOKEN", xdgActivationToken.toUtf8());
    }
    // On Wayland KDBusService has put the caller's XDG activation token into the environment;
    // updateStartupId() hands it to the compositor so it lets us take focus.
    const bool wasVisible = window->isVisible();
    if (wasVisible) {
        if (xdgActivationToken.isEmpty()) {
            KWindowSystem::updateStartupId(window);
        } else {
            qunsetenv("XDG_ACTIVATION_TOKEN");
            KWindowSystem::setCurrentXdgActivationToken(xdgActivationToken);
        }
    }
    if (window->visibility() == QWindow::Minimized) {
        window->showNormal();
    } else {
        window->show();
    }
    window->raise();
    if (wasVisible) {
        KWindowSystem::activateWindow(window);
    } else {
        window->requestActivate();
    }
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

    // One instance per user session; a second launch focuses the first one. Development runs
    // (KMUKS_DEV_GRAB, with their own profile) may run beside the user's own kmuks.
    KDBusService service(qEnvironmentVariableIsEmpty("KMUKS_DEV_GRAB") ? KDBusService::Unique : KDBusService::Multiple);

    kmuks::AccountManager accounts(nullptr);

    QQmlApplicationEngine engine;
    KLocalization::setupLocalizedContext(&engine);
    engine.addImageProvider(u"kmuks"_s, new kmuks::MediaImageProvider(&accounts));
    engine.addImageProvider(u"blurhash"_s, new kmuks::BlurhashImageProvider);
    engine.addImageProvider(u"maptile"_s, new kmuks::MapTileProvider);
    accounts.load();

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] {
        QCoreApplication::exit(1);
    }, Qt::QueuedConnection);
    engine.loadFromModule("pt.aguiarvieira.kmuks", "Main");

    if (!engine.rootObjects().isEmpty()) {
        accounts.setWindow(qobject_cast<QQuickWindow *>(engine.rootObjects().first()));
    }

    kmuks::Notifier notifier(&accounts);
    QObject::connect(&notifier, &kmuks::Notifier::raiseRequested, &app, [&engine](const QString &token) {
        raiseWindow(engine, token);
    });

    // Development aid: with KMUKS_DEV_GRAB=<dir>, creating <dir>/request makes kmuks render its
    // window to <dir>/window.png, even when the window is covered by others; <dir>/wheel scrolls;
    // <dir>/drag drags the mouse; <dir>/sendfile holding "<room ID> <path>" sends that file as if picked in the file dialog
    // (more paths, one per line: one gallery).
    if (const QString grabDir = qEnvironmentVariable("KMUKS_DEV_GRAB"); !grabDir.isEmpty()) {
        auto *poll = new QTimer(&app);
        QObject::connect(poll, &QTimer::timeout, &app, [&engine, &accounts, &notifier, grabDir] {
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
            // <dir>/type: its text is typed into the focused item, one key at a time; "\n" is
            // Return, "\t" Tab, "\e" Escape, "\d" Down, "\z" Ctrl+Z.
            QFile type(grabDir + u"/type"_s);
            if (type.open(QIODevice::ReadOnly)) {
                const QString text = QString::fromUtf8(type.readAll());
                type.remove();
                // Through the window, so QML's Keys handlers see them too.
                QObject *target = window;
                auto key = [target](int code, const QString &chars) {
                    QKeyEvent press(QEvent::KeyPress, code, Qt::NoModifier, chars);
                    QCoreApplication::sendEvent(target, &press);
                    QKeyEvent release(QEvent::KeyRelease, code, Qt::NoModifier, chars);
                    QCoreApplication::sendEvent(target, &release);
                };
                for (qsizetype i = 0; i < text.size(); ++i) {
                    if (text[i] == u'\\' && i + 1 < text.size()) {
                        const QChar c = text[++i];
                        if (c == u'z') {
                            QKeyEvent undo(QEvent::KeyPress, Qt::Key_Z, Qt::ControlModifier, u"\x1a"_s);
                            QCoreApplication::sendEvent(target, &undo);
                            continue;
                        }
                        key(c == u'n' ? Qt::Key_Return : c == u't' ? Qt::Key_Tab : c == u'e' ? Qt::Key_Escape : Qt::Key_Down, {});
                    } else {
                        const char16_t upper = text[i].toUpper().unicode();
                        key(upper >= u'A' && upper <= u'Z' ? Qt::Key_A + (upper - u'A') : 0, text.mid(i, 1));
                    }
                }
            }
            // <dir>/drag holding "x1 y1 x2 y2" drags the mouse from one point to the other.
            QFile drag(grabDir + u"/drag"_s);
            if (drag.open(QIODevice::ReadOnly)) {
                const QList<QByteArray> p = drag.readAll().simplified().split(' ');
                drag.remove();
                if (p.size() == 4) {
                    const QPointF from(p[0].toDouble(), p[1].toDouble());
                    const QPointF to(p[2].toDouble(), p[3].toDouble());
                    auto send = [window](QEvent::Type type, QPointF at, Qt::MouseButtons buttons) {
                        QMouseEvent event(type, at, window->mapToGlobal(at), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, buttons, Qt::NoModifier);
                        QCoreApplication::sendEvent(window, &event);
                    };
                    send(QEvent::MouseMove, from, Qt::NoButton);
                    send(QEvent::MouseButtonPress, from, Qt::LeftButton);
                    // The same point twice: a plain click (moves, even nowhere, let a Flickable take it).
                    for (int i = 1; i <= 10 && from != to; ++i) {
                        send(QEvent::MouseMove, from + (to - from) * (i / 10.0), Qt::LeftButton);
                    }
                    send(QEvent::MouseButtonRelease, to, Qt::NoButton);
                }
            }
            // <dir>/rightclick holding "x y" clicks there with the right button.
            QFile rightClick(grabDir + u"/rightclick"_s);
            if (rightClick.open(QIODevice::ReadOnly)) {
                const QList<QByteArray> p = rightClick.readAll().simplified().split(' ');
                rightClick.remove();
                if (p.size() == 2) {
                    const QPointF at(p[0].toDouble(), p[1].toDouble());
                    for (const QEvent::Type type : {QEvent::MouseMove, QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                        const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::RightButton;
                        const Qt::MouseButtons buttons = type == QEvent::MouseButtonPress ? Qt::RightButton : Qt::NoButton;
                        QMouseEvent event(type, at, window->mapToGlobal(at), button, buttons, Qt::NoModifier);
                        QCoreApplication::sendEvent(window, &event);
                    }
                }
            }
            // <dir>/open holding "<account index> <room ID> [event ID]": what opening a notification does.
            QFile openFile(grabDir + u"/open"_s);
            if (openFile.open(QIODevice::ReadOnly)) {
                const QStringList p = QString::fromUtf8(openFile.readAll()).simplified().split(u' ');
                openFile.remove();
                const int index = p.value(0).toInt();
                if (p.size() >= 2 && index >= 0 && index < accounts.accounts().size()) {
                    notifier.open(accounts.accounts().at(index), p[1], p.value(2), {});
                }
            }
            // <dir>/hide hides the window (as closing it to the tray does).
            if (QFile::remove(grabDir + u"/hide"_s)) {
                window->hide();
            }
            QFile sendFile(grabDir + u"/sendfile"_s);
            if (sendFile.open(QIODevice::ReadOnly)) {
                const QString line = QString::fromUtf8(sendFile.readAll()).trimmed();
                sendFile.remove();
                const qsizetype space = line.indexOf(u' ');
                // Several paths (one per line after the room ID): one gallery.
                if (space > 0 && !accounts.accounts().isEmpty() && line.mid(space + 1).startsWith(u"voice:"_s)) {
                    // "voice:<path>": as a recorded voice message.
                    accounts.accounts().first()->transfers()->sendVoice(line.left(space), QUrl::fromLocalFile(line.mid(space + 7).trimmed()), 0, u"audio/ogg"_s);
                } else if (space > 0 && !accounts.accounts().isEmpty()) {
                    QList<QUrl> files;
                    // "spoiler:<path>…": hidden until asked for.
                    const bool spoiler = line.mid(space + 1).startsWith(u"spoiler:"_s);
                    for (const QString &path : line.mid(space + (spoiler ? 9 : 1)).split(u'\n', Qt::SkipEmptyParts)) {
                        files << QUrl::fromLocalFile(path.trimmed());
                    }
                    accounts.accounts().first()->transfers()->sendFiles(line.left(space), files, {}, true, {}, spoiler);
                }
            }
            if (QFile::remove(grabDir + u"/request"_s)) {
                window->grabWindow().save(grabDir + u"/window.png"_s);
                // Other windows (event source…): window-1.png, window-2.png…
                int n = 0;
                for (QWindow *other : QGuiApplication::topLevelWindows()) {
                    auto *quick = qobject_cast<QQuickWindow *>(other);
                    if (quick && quick != window && quick->isVisible()) {
                        quick->grabWindow().save(grabDir + u"/window-%1.png"_s.arg(++n));
                    }
                }
            }
        });
        poll->start(250);
    }

    // With a tray icon, closing the window keeps kmuks running, and notifying. Follows the
    // setting as it changes.
    std::unique_ptr<kmuks::TrayIcon> tray;
    auto applyTray = [&tray, &engine, &accounts, &app] {
        auto *window = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        const bool on = window && kmuks::AppSettings::instance()->closeToTray();
        if (on && !tray) {
            tray = std::make_unique<kmuks::TrayIcon>(&accounts, window);
        } else if (!on) {
            tray.reset();
        }
        app.setQuitOnLastWindowClosed(!on);
    };
    applyTray();
    QObject::connect(kmuks::AppSettings::instance(), &kmuks::AppSettings::closeToTrayChanged, &app, applyTray);

    // Arguments, to this launch or to a later one that only passes them on: matrix: URIs and
    // matrix.to links are followed; files (paths or file: URLs, as "Open With" gives them), other
    // URLs and --share-text <text> are shared, after picking a room.
    auto handleArguments = [&accounts](const QStringList &arguments, const QString &workingDirectory) {
        QList<QUrl> files;
        QStringList texts;
        for (qsizetype i = 1; i < arguments.size(); ++i) {
            const QString &argument = arguments[i];
            if (argument == u"--share-text"_s && i + 1 < arguments.size()) {
                texts << arguments[++i];
            } else if (argument.startsWith(u"-"_s)) {
                continue; // --share, and Qt's own options
            } else if (argument.startsWith(u"matrix:"_s) || argument.contains(u"matrix.to/#/"_s)) {
                accounts.requestLink(argument);
            } else if (const QUrl url(argument); url.isLocalFile()) {
                files << url;
            } else if (url.scheme().size() > 1 && !QFileInfo(argument).isAbsolute()) {
                texts << argument; // a web link, shared as text
            } else if (const QFileInfo file(QDir(workingDirectory).absoluteFilePath(argument)); file.isFile()) {
                files << QUrl::fromLocalFile(file.absoluteFilePath());
            }
        }
        if (!files.isEmpty() || !texts.isEmpty()) {
            accounts.requestShare(files, texts.join(u'\n'));
        }
    };
    handleArguments(app.arguments(), QDir::currentPath());
    QObject::connect(&service, &KDBusService::activateRequested, &app, [&engine, handleArguments](const QStringList &arguments, const QString &workingDirectory) {
        raiseWindow(engine);
        handleArguments(arguments, workingDirectory);
    });

    return app.exec();
}
