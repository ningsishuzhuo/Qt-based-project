#include "app/game_window.h"
#include "platform/resource_paths.h"
#include "render/asset_store.h"
#include "render/sprite_draw.h"

#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QFocusEvent>
#include <QFontDatabase>
#include <QImageReader>
#include <QKeyEvent>
#include <QPainter>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class PlatformTest final : public QObject {
    Q_OBJECT

  private slots:
    void assetStoreLoadsImageAndCaches() {
        QtPort::AssetStore assets;
        QString error;

        const QImage *first =
            assets.loadImage(QStringLiteral("character/月神/月相.png"), QtPort::Transparency::Alpha, &error);

        QVERIFY2(first != nullptr, qPrintable(error));
        QVERIFY(!first->isNull());

        const QImage *second =
            assets.loadImage(QStringLiteral("character/月神/月相.png"), QtPort::Transparency::Alpha, &error);

        QVERIFY2(second != nullptr, qPrintable(error));
        QCOMPARE(first, second);
    }

    void assetStoreLoadsGifFramesAndAdvances() {
        QtPort::AssetStore assets;
        QString error;

        const QtPort::GifClip *clip = assets.loadGif(QStringLiteral("state/破防.gif"), &error);

        QVERIFY2(clip != nullptr, qPrintable(error));
        QVERIFY2(clip->frames.size() > 1, "The animated test GIF must contain more than one frame.");

        QCOMPARE(clip->frames.size(), clip->delaysMs.size());

        qint64 totalDuration = 0;
        for (const int delay : clip->delaysMs) {
            QVERIFY(delay > 0);
            totalDuration += delay;
        }
        QVERIFY(totalDuration > 0);

        const qint64 start = 1000;

        QCOMPARE(&QtPort::frameAt(*clip, start, start), &clip->frames.front());

        QCOMPARE(&QtPort::frameAt(*clip, start + clip->delaysMs.front(), start), &clip->frames[1]);

        QCOMPARE(&QtPort::frameAt(*clip, start + totalDuration, start), &clip->frames.front());
    }

    void frameAtHandlesEmptyAndInvalidClips() {
        const QtPort::GifClip emptyClip;
        QVERIFY(QtPort::frameAt(emptyClip, 1000, 0).isNull());

        QtPort::GifClip clip;
        clip.frames.push_back(QImage(2, 2, QImage::Format_ARGB32));
        QVERIFY(&QtPort::frameAt(clip, 1000, 0) == &clip.frames.front());
    }

    void assetStoreAppliesTransparencyModes() {
        const QString root = QtPort::ResourcePaths::root();
        QVERIFY(QDir().mkpath(root));

        // Create a deterministic PNG in the deployed assets directory so
        // the test exercises AssetStore through its public resource-path API.
        QTemporaryDir temporaryDirectory(QDir(root).filePath(QStringLiteral("b01-transparency-XXXXXX")));
        QVERIFY(temporaryDirectory.isValid());

        const QString imagePath = QDir(temporaryDirectory.path()).filePath(QStringLiteral("transparency-test.png"));

        QImage source(2, 1, QImage::Format_ARGB32);
        source.setPixelColor(0, 0, QColor(0, 0, 0, 255));
        source.setPixelColor(1, 0, QColor(40, 80, 120, 128));
        QVERIFY2(source.save(imagePath, "PNG"), "Could not create test PNG.");

        const QString relativePath = QDir(root).relativeFilePath(imagePath);

        QtPort::AssetStore assets;
        QString error;

        const QImage *alpha = assets.loadImage(relativePath, QtPort::Transparency::Alpha, &error);
        QVERIFY2(alpha != nullptr, qPrintable(error));
        QCOMPARE(alpha->pixelColor(0, 0).alpha(), 255);
        QCOMPARE(alpha->pixelColor(1, 0).alpha(), 128);

        const QImage *blackKey = assets.loadImage(relativePath, QtPort::Transparency::BlackKey, &error);
        QVERIFY2(blackKey != nullptr, qPrintable(error));
        QCOMPARE(blackKey->pixelColor(0, 0).alpha(), 0);
        QCOMPARE(blackKey->pixelColor(1, 0).alpha(), 128);

        const QImage *opaque = assets.loadImage(relativePath, QtPort::Transparency::Opaque, &error);
        QVERIFY2(opaque != nullptr, qPrintable(error));
        QCOMPARE(opaque->pixelColor(0, 0).alpha(), 255);
        QCOMPARE(opaque->pixelColor(1, 0).alpha(), 255);
        QCOMPARE(opaque->pixelColor(1, 0).red(), 40);
        QCOMPARE(opaque->pixelColor(1, 0).green(), 80);
        QCOMPARE(opaque->pixelColor(1, 0).blue(), 120);
    }

    void assetStoreLoadsAndCachesFont() {
        QtPort::AssetStore assets;
        QString error;

        const int firstFontId = assets.loadFont(QStringLiteral("Type.ttf"), &error);
        QVERIFY2(firstFontId >= 0, qPrintable(error));

        const QStringList families = QFontDatabase::applicationFontFamilies(firstFontId);
        QVERIFY2(!families.isEmpty(), "The loaded font has no family names.");

        const int secondFontId = assets.loadFont(QStringLiteral("Type.ttf"), &error);
        QVERIFY2(secondFontId >= 0, qPrintable(error));
        QCOMPARE(secondFontId, firstFontId);
    }

    void spriteDrawCropsAndScalesImage() {
        QImage source(2, 1, QImage::Format_ARGB32);
        source.setPixelColor(0, 0, Qt::red);
        source.setPixelColor(1, 0, Qt::blue);

        QImage target(8, 6, QImage::Format_ARGB32);
        target.fill(Qt::transparent);

        QtPort::SpriteDraw draw;
        draw.sourcePixels = QRect(1, 0, 1, 1);
        draw.destinationLogical = QRectF(1, 1, 4, 2);

        QPainter painter(&target);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
        QtPort::drawSprite(painter, source, draw);
        painter.end();

        int paintedPixels = 0;
        for (int y = 0; y < target.height(); ++y) {
            for (int x = 0; x < target.width(); ++x) {
                const QColor pixel = target.pixelColor(x, y);
                if (pixel.alpha() > 0) {
                    ++paintedPixels;
                    QCOMPARE(pixel.red(), 0);
                    QCOMPARE(pixel.green(), 0);
                    QCOMPARE(pixel.blue(), 255);
                }
            }
        }
        QVERIFY(paintedPixels > 0);
    }

    void spriteDrawMirrorsAndAppliesOpacity() {
        QImage source(2, 1, QImage::Format_ARGB32);
        source.setPixelColor(0, 0, Qt::red);
        source.setPixelColor(1, 0, Qt::blue);

        QImage target(8, 6, QImage::Format_ARGB32);
        target.fill(Qt::transparent);

        QtPort::SpriteDraw draw;
        draw.destinationLogical = QRectF(2, 2, 4, 2);
        draw.mirrorX = true;
        draw.opacity = 0.5;

        QPainter painter(&target);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
        QtPort::drawSprite(painter, source, draw);
        painter.end();

        const QColor left = target.pixelColor(2, 2);
        const QColor right = target.pixelColor(5, 2);

        QVERIFY(left.alpha() >= 120 && left.alpha() <= 136);
        QVERIFY(right.alpha() >= 120 && right.alpha() <= 136);
        QCOMPARE(left.blue(), 255);
        QCOMPARE(left.red(), 0);
        QCOMPARE(right.red(), 255);
        QCOMPARE(right.blue(), 0);
    }

    void spriteDrawRotatesAroundDestinationCenter() {
        QImage source(2, 1, QImage::Format_ARGB32);
        source.fill(Qt::green);

        QImage target(8, 8, QImage::Format_ARGB32);
        target.fill(Qt::transparent);

        QtPort::SpriteDraw draw;
        draw.destinationLogical = QRectF(2, 3, 4, 2);
        draw.rotationDegrees = 90.0;

        QPainter painter(&target);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
        QtPort::drawSprite(painter, source, draw);
        painter.end();

        int minX = target.width();
        int minY = target.height();
        int maxX = -1;
        int maxY = -1;

        for (int y = 0; y < target.height(); ++y) {
            for (int x = 0; x < target.width(); ++x) {
                if (target.pixelColor(x, y).alpha() > 0) {
                    minX = qMin(minX, x);
                    minY = qMin(minY, y);
                    maxX = qMax(maxX, x);
                    maxY = qMax(maxY, y);
                }
            }
        }

        QVERIFY(maxX >= minX);
        QVERIFY(maxY >= minY);
        QVERIFY2((maxY - minY) > (maxX - minX), "A 90-degree rotation should produce a vertically oriented sprite.");
    }

    void resourcesLoadOutsideWorkingDirectory() {
        const QString original = QDir::currentPath();
        QTemporaryDir elsewhere;
        QVERIFY(elsewhere.isValid());

        const bool changed = QDir::setCurrent(elsewhere.path());
        QImageReader logo(QtPort::ResourcePaths::file(QStringLiteral("logo/logo1.png")));
        const bool readable = !logo.read().isNull();
        const bool unicodeAsset = QFileInfo::exists(QtPort::ResourcePaths::file(QStringLiteral("music/大厅.mp3")));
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

        QKeyEvent repeatRelease(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier, QString(), true);
        QApplication::sendEvent(&window, &repeatRelease);

        QVERIFY(window.inputState().isDown(Qt::Key_Space));
        QTest::keyRelease(&window, Qt::Key_Space);
        QVERIFY(!window.inputState().isDown(Qt::Key_Space));
    }

    void inputFrameReachesStepConsumer() {
        QtPort::GameWindow window;
        std::vector<QtPort::InputFrame> frames;
        std::vector<qint64> times;
        connect(&window, &QtPort::GameWindow::simulationInput, &window, [&](QtPort::InputFrame frame, qint64 nowMs) {
            frames.push_back(std::move(frame));
            times.push_back(nowMs);
        });
        window.show();
        QTest::keyPress(&window, Qt::Key_W);
        QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, QPoint(20, 30));
        QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, QPoint(20, 30));
        QTRY_VERIFY(!frames.empty());
        QVERIFY(frames.front().heldActions.contains(QtPort::InputAction::MoveUp));
        int presses = 0;
        int releases = 0;
        for (const auto &event : frames.front().events) {
            if (event.action == QtPort::InputAction::Attack) {
                presses += event.kind == QtPort::InputEventKind::Pressed;
                releases += event.kind == QtPort::InputEventKind::Released;
            }
        }
        QCOMPARE(presses, 1);
        QCOMPARE(releases, 1);
        QTRY_VERIFY(frames.size() >= 2);
        QVERIFY(frames[1].heldActions.contains(QtPort::InputAction::MoveUp));
        QVERIFY(frames[1].events.empty());
        QVERIFY(times[1] > times[0]);
    }

        void requestsUseWindowControllerAndSceneChangesClearInput() {
        QtPort::GameWindow window;
        qint64 latestStep = 0;
        connect(&window, &QtPort::GameWindow::simulationStep, &window, [&latestStep](qint64 nowMs) {
            latestStep = nowMs;
        });
        window.show();
        QTRY_VERIFY_WITH_TIMEOUT(latestStep >= 1800, 4000);
        QString error;

        QVERIFY(window.requestScene({QtPort::SceneRequestKind::OpenSettings, std::nullopt}, latestStep, &error));
        QCOMPARE(window.sceneController().scene(), QtPort::SceneId::Settings);

        QTest::keyPress(&window, Qt::Key_W);
        QVERIFY(window.requestScene({QtPort::SceneRequestKind::BackToMenu, std::nullopt}, latestStep, &error));
        QCOMPARE(window.sceneController().scene(), QtPort::SceneId::MainMenu);
        QVERIFY(!window.inputState().isDown(Qt::Key_W));

        QVERIFY(window.requestScene({QtPort::SceneRequestKind::OpenSettings, std::nullopt}, latestStep, &error));
        QCOMPARE(window.sceneController().scene(), QtPort::SceneId::Settings);
        std::vector<QtPort::InputFrame> frames;
        connect(&window, &QtPort::GameWindow::simulationInput, &window,
                [&](QtPort::InputFrame frame, qint64) { frames.push_back(std::move(frame)); });
        QTest::keyPress(&window, Qt::Key_W);
        QVERIFY(!window.requestScene({QtPort::SceneRequestKind::OpenSettings, std::nullopt}, latestStep, &error));
        QVERIFY(window.inputState().isDown(Qt::Key_W));
        QTest::keyPress(&window, Qt::Key_Escape);
        QTRY_COMPARE(window.sceneController().scene(), QtPort::SceneId::MainMenu);
        QVERIFY(!window.inputState().isDown(Qt::Key_W));
        QTRY_VERIFY(!frames.empty());
        QVERIFY(!frames.back().heldActions.contains(QtPort::InputAction::MoveUp));
        QVERIFY(frames.back().events.empty());
    }
};

QTEST_MAIN(PlatformTest)
#include "tst_platform.moc"
