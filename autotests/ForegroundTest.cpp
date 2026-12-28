// SPDX-License-Identifier: GPL-3.0-or-later
#include "Foreground.h"

#include <QSignalSpy>
#include <QTest>

using namespace kmuks;

class ForegroundTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void followsWindowAndLock()
    {
        Foreground foreground;
        QSignalSpy changed(&foreground, &Foreground::activeChanged);
        QVERIFY(!foreground.isActive());

        QWindow window;
        foreground.setWindow(&window);
        QVERIFY(!foreground.isActive());
        window.show();
        window.requestActivate();
        QTRY_VERIFY(foreground.isActive());

        // The window stays the active one under the lock screen.
        foreground.setScreenLocked(true);
        QVERIFY(!foreground.isActive());
        QCOMPARE(QGuiApplication::applicationState(), Qt::ApplicationActive);
        foreground.setScreenLocked(false);
        QVERIFY(foreground.isActive());

        window.showMinimized();
        QTRY_VERIFY(!foreground.isActive());
        window.showNormal();
        window.requestActivate();
        QTRY_VERIFY(foreground.isActive());

        // Closed to the tray.
        window.hide();
        QTRY_VERIFY(!foreground.isActive());
        window.show();
        window.requestActivate();
        QTRY_VERIFY(foreground.isActive());
        QCOMPARE(changed.size(), 7);
    }

    // Another window of ours being used doesn't show the rooms of a hidden main window.
    void otherWindowDoesNotCount()
    {
        Foreground foreground;
        QWindow window;
        foreground.setWindow(&window);
        QWindow other;
        other.show();
        other.requestActivate();
        QTRY_COMPARE(QGuiApplication::applicationState(), Qt::ApplicationActive);
        QVERIFY(!foreground.isActive());
    }
};

QTEST_MAIN(ForegroundTest)
#include "ForegroundTest.moc"
