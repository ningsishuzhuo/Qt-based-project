
#include "render/asset_store.h"
#include "ui/menu_painter.h"
#include "render/sprite_draw.h"

#include <QPainter>
#include <QtMath>
#include <QDir>

#include <QPointF>
#include <QRectF>
#include <QtTest>

class MenuPainterTest final : public QObject {
    Q_OBJECT

private slots:
    void buttonBackgroundConnectivity() {
        const QRgb bg = qRgb(254, 254, 254);
        QImage source(7, 7, QImage::Format_ARGB32);
        source.fill(bg);
        for (int y = 1; y < 6; ++y)
            for (int x = 1; x < 6; ++x)
                source.setPixel(x, y, qRgb(80, 100, 120));
        source.setPixel(3, 3, bg);
        const QImage result = QtPort::detail::removeMenuButtonBackground(source);
        QCOMPARE(qAlpha(result.pixel(0, 0)), 0);
        QCOMPARE(result.pixel(3, 3), bg);
        QCOMPARE(result.pixel(2, 2), source.pixel(2, 2));
        QCOMPARE(source.pixel(0, 0), bg);
    }

    void realButtonImages() {
        const QString root = QFINDTESTDATA("../assets");
        QVERIFY(!root.isEmpty());
        QtPort::AssetStore assets(root);
        for (const QString& name : {QStringLiteral("start"), QStringLiteral("settings"),
                                    QStringLiteral("character")}) {
            for (int state = 1; state <= 2; ++state) {
                const QString path = QStringLiteral("UI/%1_%2.png").arg(name).arg(state);
                const QImage* original = assets.loadImage(path, QtPort::Transparency::Alpha);
                QVERIFY(original);
                const QImage before = original->copy();
                const QImage result = state == 1 ? QtPort::detail::removeMenuButtonBackground(*original) : *original;
                for (const QPoint point : {QPoint(0, 0), QPoint(result.width() - 1, 0),
                                           QPoint(0, result.height() - 1),
                                           QPoint(result.width() - 1, result.height() - 1)})
                    QCOMPARE(result.pixel(point), state == 1 ? qRgba(qRed(before.pixel(point)), qGreen(before.pixel(point)), qBlue(before.pixel(point)), 0) : before.pixel(point));
                int preserved = 0;
                for (int y = result.height() / 3; y < result.height() * 2 / 3; ++y)
                    for (int x = result.width() / 3; x < result.width() * 2 / 3; ++x)
                        if (qAlpha(result.pixel(x, y)) > 0 && result.pixel(x, y) == before.pixel(x, y))
                            ++preserved;
                QVERIFY(preserved > 100);
                QCOMPARE(*original, before);
                QCOMPARE(assets.loadImage(path, QtPort::Transparency::Alpha), original);
            }
        }
    }

    void loadedMenuDrawsProcessedButtons() {
        const QString root = QFINDTESTDATA("../assets");
        QVERIFY(!root.isEmpty());
        QtPort::AssetStore assets(root);
        QtPort::MenuPainter menu(assets);
        QString error;
        QVERIFY2(menu.load(&error), qPrintable(error));
        const QImage* background = assets.loadImage(QStringLiteral("UI/UI1.png"), QtPort::Transparency::Alpha);
        QVERIFY(background);
        const QImage* settingsHover = assets.loadImage(QStringLiteral("UI/settings_2.png"), QtPort::Transparency::Alpha);
        QVERIFY(settingsHover);
        for (const QPoint p : {QPoint(82, 100), QPoint(234, 100), QPoint(82, 101)})
            QCOMPARE(settingsHover->pixel(p), qRgba(0, 0, 0, 255));
        // Inspect the actual rendered result at sufficient resolution to sample
        // the original black strokes independently of the background-removal helper.
        QImage enlarged(6400, 4800, QImage::Format_ARGB32_Premultiplied);
        enlarged.fill(Qt::transparent);
        QRectF hoverRect = QtPort::MenuPainter::mainMenuButtonRect(1);
        {
            QPainter painter(&enlarged);
            painter.scale(8, 8);
            menu.drawMainMenu(painter, hoverRect.center());
        }
        hoverRect = hoverRect.adjusted(-hoverRect.width() * 0.02, -hoverRect.height() * 0.02,
                                       hoverRect.width() * 0.02, hoverRect.height() * 0.02);
        for (const QPoint p : {QPoint(82, 100), QPoint(234, 100), QPoint(82, 101)}) {
            const int x = qFloor(8 * (hoverRect.left() + (p.x() + 0.5) * hoverRect.width() / settingsHover->width()));
            const int y = qFloor(8 * (hoverRect.top() + (p.y() + 0.5) * hoverRect.height() / settingsHover->height()));
            QCOMPARE(enlarged.pixel(x, y), qRgba(0, 0, 0, 255));
        }
        const QString names[] = {QStringLiteral("start"), QStringLiteral("settings"), QStringLiteral("character")};
        for (int hovered = -1; hovered < 3; ++hovered) {
            QImage actual(800, 600, QImage::Format_ARGB32_Premultiplied);
            actual.fill(Qt::transparent);
            {
                QPainter painter(&actual);
                menu.drawMainMenu(painter, hovered < 0 ? QPointF(-1, -1) :
                    QtPort::MenuPainter::mainMenuButtonRect(hovered).center());
            }
            QImage expected(800, 600, QImage::Format_ARGB32_Premultiplied);
            expected.fill(Qt::transparent);
            {
                QPainter painter(&expected);
                painter.fillRect(QRectF(0, 0, 800, 600), QColor(32, 36, 48));
                QtPort::drawSprite(painter, *background, QtPort::SpriteDraw{{}, QRectF(0, 0, 800, 600)});
                for (int i = 0; i < 3; ++i) {
                    const int state = i == hovered ? 2 : 1;
                    const QImage* source = assets.loadImage(
                        QStringLiteral("UI/%1_%2.png").arg(names[i]).arg(state), QtPort::Transparency::Alpha);
                    QVERIFY(source);
                    const QImage processed = state == 1 ? QtPort::detail::removeMenuButtonBackground(*source) : *source;
                    QRectF rect = QtPort::MenuPainter::mainMenuButtonRect(i);
                    if (state == 2)
                        rect = rect.adjusted(-rect.width() * 0.02, -rect.height() * 0.02,
                                             rect.width() * 0.02, rect.height() * 0.02);
                    QtPort::drawSprite(painter, processed, QtPort::SpriteDraw{{}, rect});
                }
            }
            QCOMPARE(actual, expected);
            const QByteArray output = qgetenv("MENU_SCREENSHOT_DIR");
            if (!output.isEmpty())
                QVERIFY(actual.save(QDir(QString::fromLocal8Bit(output)).filePath(
                    QStringLiteral("menu_%1.png").arg(hovered < 0 ? QStringLiteral("normal") : names[hovered]))));
        }
    }

    void mainMenuHitTargets() {
        QtPort::AssetStore assets;
        QtPort::MenuPainter menu(assets);

        const QtPort::MenuHit expected[] = {
            QtPort::MenuHit::OpenCharacterSelect,
            QtPort::MenuHit::OpenSettings,
            QtPort::MenuHit::OpenCharacterSelect
        };

        for (int i = 0; i < 3; ++i) {
            const QRectF rect =
                QtPort::MenuPainter::mainMenuButtonRect(i);

            QVERIFY(!rect.isEmpty());

            // 按钮内部应当命中对应目标。
            QVERIFY(
                menu.hitTestMainMenu(rect.center()) == expected[i]);

            // 按钮右侧边界之外不应命中。
            const QPointF outside(
                rect.right() + 1.0,
                rect.center().y());

            QVERIFY(
                menu.hitTestMainMenu(outside) == QtPort::MenuHit::None);
        }

        QVERIFY(
            menu.hitTestMainMenu(QPointF(-10.0, -10.0)) ==
            QtPort::MenuHit::None);
    }

    void characterSelectHitTargets() {
        QtPort::AssetStore assets;
        QtPort::MenuPainter menu(assets);

        const QtPort::MenuHit expected[] = {
            QtPort::MenuHit::PreviousCharacter,
            QtPort::MenuHit::NextCharacter,
            QtPort::MenuHit::ConfirmCharacter
        };

        for (int i = 0; i < 3; ++i) {
            const QRectF rect =
                QtPort::MenuPainter::characterActionRect(i);

            QVERIFY(!rect.isEmpty());

            QVERIFY(
                menu.hitTestCharacterSelect(rect.center()) ==
                expected[i]);

            const QPointF outside(
                rect.right() + 1.0,
                rect.center().y());

            QVERIFY(
                menu.hitTestCharacterSelect(outside) ==
                QtPort::MenuHit::None);
        }

        QVERIFY(
            menu.hitTestCharacterSelect(QPointF(-10.0, -10.0)) ==
            QtPort::MenuHit::None);
    }

    void settingsActionHitTargets() {
        QtPort::AssetStore assets;
        QtPort::MenuPainter menu(assets);

        const QtPort::MenuHit expected[] = {
            QtPort::MenuHit::SettingsBack,
            QtPort::MenuHit::SettingsPreviousPage,
            QtPort::MenuHit::SettingsNextPage
        };

        for (int i = 0; i < 3; ++i) {
            const QRectF rect =
                QtPort::MenuPainter::settingsActionRect(i);

            QVERIFY(!rect.isEmpty());

            // 两种设置面板都应当识别相同的通用操作按钮。
            QVERIFY(
                menu.hitTestSettings(
                    rect.center(),
                    QtPort::SettingsPanel::Controls) == expected[i]);

            QVERIFY(
                menu.hitTestSettings(
                    rect.center(),
                    QtPort::SettingsPanel::Volume) == expected[i]);

            const QPointF outside(
                rect.right() + 1.0,
                rect.center().y());

            QVERIFY(
                menu.hitTestSettings(
                    outside,
                    QtPort::SettingsPanel::Controls) ==
                QtPort::MenuHit::None);
        }
    }

    void settingsVolumeHitTargets() {
        QtPort::AssetStore assets;
        QtPort::MenuPainter menu(assets);

        const QtPort::MenuHit expected[] = {
            QtPort::MenuHit::BackgroundVolumeDown,
            QtPort::MenuHit::BackgroundVolumeUp,
            QtPort::MenuHit::GameVolumeDown,
            QtPort::MenuHit::GameVolumeUp
        };

        for (int i = 0; i < 4; ++i) {
            const QRectF rect =
                QtPort::MenuPainter::settingsVolumeButtonRect(i);

            QVERIFY(!rect.isEmpty());

            // 音量面板中，四个按钮分别对应正确的操作。
            QVERIFY(
                menu.hitTestSettings(
                    rect.center(),
                    QtPort::SettingsPanel::Volume) == expected[i]);

            // 控制说明面板中，音量按钮不应响应。
            QVERIFY(
                menu.hitTestSettings(
                    rect.center(),
                    QtPort::SettingsPanel::Controls) ==
                QtPort::MenuHit::None);

            const QPointF outside(
                rect.right() + 1.0,
                rect.center().y());

            QVERIFY(
                menu.hitTestSettings(
                    outside,
                    QtPort::SettingsPanel::Volume) ==
                QtPort::MenuHit::None);
        }
    }

    void invalidRectIndexesAreEmpty() {
        QVERIFY(
            QtPort::MenuPainter::mainMenuButtonRect(-1).isEmpty());
        QVERIFY(
            QtPort::MenuPainter::mainMenuButtonRect(3).isEmpty());

        QVERIFY(
            QtPort::MenuPainter::characterActionRect(-1).isEmpty());
        QVERIFY(
            QtPort::MenuPainter::characterActionRect(3).isEmpty());

        QVERIFY(
            QtPort::MenuPainter::settingsActionRect(-1).isEmpty());
        QVERIFY(
            QtPort::MenuPainter::settingsActionRect(3).isEmpty());
    }
};

QTEST_MAIN(MenuPainterTest)

#include "tst_menu_painter.moc"
