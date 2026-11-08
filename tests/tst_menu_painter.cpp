
#include "render/asset_store.h"
#include "ui/menu_painter.h"

#include <QPointF>
#include <QRectF>
#include <QtTest>

class MenuPainterTest final : public QObject {
    Q_OBJECT

private slots:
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

QTEST_APPLESS_MAIN(MenuPainterTest)

#include "tst_menu_painter.moc"
