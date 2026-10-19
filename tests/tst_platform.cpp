#include "app/game_window.h"
#include "platform/resource_paths.h"

#include <QDir>
#include <QFileInfo>
#include <QFocusEvent>
#include <QImageReader>
#include <QKeyEvent>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class PlatformTest final : public QObject {
    Q_OBJECT

private slots:
    void resourcesLoadOutsideWorkingDirectory() {
        const QString original = QDir::currentPath();
        QTemporaryDir elsewhere;
        QVERIFY(elsewhere.isValid());
        const bool changed = QDir::setCurrent(elsewhere.path());
        QImageReader logo(QtPort::ResourcePaths::file(QStringLiteral("logo/logo1.png")));
        const bool readable = !logo.read().isNull();
        const bool unicodeAsset = QFileInfo::exists(QtPort::ResourcePaths::file(
            QStringLiteral("music/大厅.mp3")));
        const bool restored = QDir::setCurrent(original);
        QVERIFY(changed);
        QVERIFY(restored);
        QVERIFY(readable);
        QVERIFY(unicodeAsset);
    }

    void windowRendersAndEventLoopAdvancesSimulation() {
        QtPort::GameWindow window;
        QSignalSpy steps(&window, &QtPort::GameWindow::simulationStep);
        window.show();
        QVERIFY(window.hasLogo());
        QTRY_VERIFY(steps.count() >= 3);
        const QImage frame = window.grab().toImage();
        QVERIFY(!frame.isNull());
        QCOMPARE(frame.size(), QSize(800, 600) * window.devicePixelRatio());
        bool hasArtwork = false;
        const QColor background(32, 36, 48);
        for (int y = 0; y < frame.height() && !hasArtwork; y += 4) {
            for (int x = 0; x < frame.width(); x += 4) {
                if (frame.pixelColor(x, y) != background) {
                    hasArtwork = true;
                    break;
                }
            }
        }
        QVERIFY(hasArtwork);
        for (int i = 1; i < steps.count(); ++i) {
            QVERIFY(steps[i][0].toLongLong() > steps[i - 1][0].toLongLong());
        }
    }

    void focusLossReleasesHeldInputs() {
        QtPort::GameWindow window;
        QTest::keyPress(&window, Qt::Key_W);
        QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, QPoint(20, 30));
        QVERIFY(window.inputState().isDown(Qt::Key_W));
        QVERIFY(window.inputState().heldMouseButtons.testFlag(Qt::LeftButton));
        QFocusEvent lostFocus(QEvent::FocusOut);
        QApplication::sendEvent(&window, &lostFocus);
        QVERIFY(!window.inputState().isDown(Qt::Key_W));
        QCOMPARE(window.inputState().heldMouseButtons, Qt::MouseButtons(Qt::NoButton));
    }

    void autoRepeatDoesNotReleaseHeldKey() {
        QtPort::GameWindow window;
        QTest::keyPress(&window, Qt::Key_Space);
        QKeyEvent repeatRelease(QEvent::KeyRelease, Qt::Key_Space,
                                Qt::NoModifier, QString(), true);
        QApplication::sendEvent(&window, &repeatRelease);
        QVERIFY(window.inputState().isDown(Qt::Key_Space));
        QTest::keyRelease(&window, Qt::Key_Space);
        QVERIFY(!window.inputState().isDown(Qt::Key_Space));
    }
};

QTEST_MAIN(PlatformTest)
#include "tst_platform.moc"
