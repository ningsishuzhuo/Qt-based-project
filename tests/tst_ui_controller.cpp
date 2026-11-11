
#include "render/asset_store.h"
#include "ui/ui_controller.h"

#include <QtTest>

namespace {

QtPort::InputFrame click(
    const QPointF& pressPosition,
    const QPointF& releasePosition) {

    QtPort::InputFrame input;
    input.pointerLogical = releasePosition;
    input.pointerInside = true;

    input.events = {
        {1, QtPort::InputEventKind::Pressed,
         QtPort::InputAction::Attack, false, pressPosition, true},
        {2, QtPort::InputEventKind::Released,
         QtPort::InputAction::Attack, false, releasePosition, true}
    };

    return input;
}

QtPort::UiContext contextFor(
    QtPort::SceneId scene,
    qint64 nowMs = 100) {

    QtPort::UiContext context;
    context.scene = scene;
    context.sceneEnteredAtMs = 0;
    context.nowMs = nowMs;
    return context;
}

} // namespace

class UiControllerTest final : public QObject {
    Q_OBJECT

private slots:
    void characterSelectionCyclesAndConfirms() {
        QtPort::AssetStore assets;
        QtPort::UiController ui(assets);
        const auto context =
            contextFor(QtPort::SceneId::CharacterSelect);

        QCOMPARE(ui.selectedCharacter(), QtPort::CharacterId::Moon);

        const QRectF nextRect =
            QtPort::MenuPainter::characterActionRect(1);

        ui.handleInput(click(nextRect.center(), nextRect.center()), context);
        QCOMPARE(ui.selectedCharacter(), QtPort::CharacterId::Sun);

        ui.handleInput(click(nextRect.center(), nextRect.center()), context);
        QCOMPARE(ui.selectedCharacter(), QtPort::CharacterId::Love);

        ui.handleInput(click(nextRect.center(), nextRect.center()), context);
        QCOMPARE(ui.selectedCharacter(), QtPort::CharacterId::Moon);

        const QRectF previousRect =
            QtPort::MenuPainter::characterActionRect(0);

        ui.handleInput(
            click(previousRect.center(), previousRect.center()),
            context);

        QCOMPARE(ui.selectedCharacter(), QtPort::CharacterId::Love);

        const QRectF confirmRect =
            QtPort::MenuPainter::characterActionRect(2);

        const auto requests = ui.handleInput(
            click(confirmRect.center(), confirmRect.center()),
            context);

        QCOMPARE(static_cast<int>(requests.size()), 1);
        QCOMPARE(
            requests.front().kind,
            QtPort::SceneRequestKind::StartGame);

        QVERIFY(requests.front().character.has_value());
        QCOMPARE(
            *requests.front().character,
            QtPort::CharacterId::Love);
    }

    void failedStartCanBeRetried() {
        QtPort::AssetStore assets;
        QtPort::UiController ui(assets);
        const auto context =
            contextFor(QtPort::SceneId::CharacterSelect);

        QVERIFY(ui.errorMessage().isEmpty());

        const QRectF confirmRect =
            QtPort::MenuPainter::characterActionRect(2);

        // First attempt: the UI emits a StartGame request.
        const auto firstRequests = ui.handleInput(
            click(confirmRect.center(), confirmRect.center()),
            context);

        QCOMPARE(static_cast<int>(firstRequests.size()), 1);
        QCOMPARE(
            firstRequests.front().kind,
            QtPort::SceneRequestKind::StartGame);

        // Simulate GameWindow receiving a failed start request.
        const QString failure =
            QStringLiteral("A-04 is not ready.");
        ui.setRequestError(failure);

        QCOMPARE(ui.errorMessage(), failure);

        // Retry: the UI must emit another StartGame request.
        const auto retryRequests = ui.handleInput(
            click(confirmRect.center(), confirmRect.center()),
            context);

        QCOMPARE(static_cast<int>(retryRequests.size()), 1);
        QCOMPARE(
            retryRequests.front().kind,
            QtPort::SceneRequestKind::StartGame);

        QVERIFY(ui.errorMessage().isEmpty());
    }
    void pressAndReleaseMustHitSameButton() {
        QtPort::AssetStore assets;
        QtPort::UiController ui(assets);
        const auto context =
            contextFor(QtPort::SceneId::CharacterSelect);

        const QRectF previousRect =
            QtPort::MenuPainter::characterActionRect(0);
        const QRectF nextRect =
            QtPort::MenuPainter::characterActionRect(1);

        const auto requests = ui.handleInput(
            click(previousRect.center(), nextRect.center()),
            context);

        QVERIFY(requests.empty());
        QCOMPARE(ui.selectedCharacter(), QtPort::CharacterId::Moon);
    }

    void settingsPagesAndBackRequest() {
        QtPort::AssetStore assets;
        QtPort::UiController ui(assets);
        const auto context =
            contextFor(QtPort::SceneId::Settings);

        QCOMPARE(
            ui.settingsPanel(),
            QtPort::SettingsPanel::Controls);

        const QRectF nextPageRect =
            QtPort::MenuPainter::settingsActionRect(2);

        ui.handleInput(
            click(nextPageRect.center(), nextPageRect.center()),
            context);

        QCOMPARE(
            ui.settingsPanel(),
            QtPort::SettingsPanel::Volume);

        const QRectF backRect =
            QtPort::MenuPainter::settingsActionRect(0);

        const auto requests = ui.handleInput(
            click(backRect.center(), backRect.center()),
            context);

        QCOMPARE(static_cast<int>(requests.size()), 1);
        QCOMPARE(
            requests.front().kind,
            QtPort::SceneRequestKind::BackToMenu);
        QVERIFY(!requests.front().character.has_value());
    }

    void volumeAdjustmentsRespectLimits() {
        QtPort::AssetStore assets;

        int callbackCount = 0;
        QtPort::VolumeChannel lastChannel =
            QtPort::VolumeChannel::Background;
        int lastDelta = 0;

        QtPort::UiController ui(
            assets,
            [&](QtPort::VolumeChannel channel, int delta) {
                ++callbackCount;
                lastChannel = channel;
                lastDelta = delta;
            });

        auto context = contextFor(QtPort::SceneId::Settings);
        context.volumes.background = 10;
        context.volumes.battle = 0;

        ui.update(context);

        const QRectF nextPageRect =
            QtPort::MenuPainter::settingsActionRect(2);

        ui.handleInput(
            click(nextPageRect.center(), nextPageRect.center()),
            context);

        const QRectF backgroundUpRect =
            QtPort::MenuPainter::settingsVolumeButtonRect(1);

        ui.handleInput(
            click(backgroundUpRect.center(), backgroundUpRect.center()),
            context);

        QCOMPARE(ui.displayedVolumes().background, 10);
        QCOMPARE(callbackCount, 1);
        QCOMPARE(lastChannel, QtPort::VolumeChannel::Background);
        QCOMPARE(lastDelta, 1);

        const QRectF gameDownRect =
            QtPort::MenuPainter::settingsVolumeButtonRect(2);

        ui.handleInput(
            click(gameDownRect.center(), gameDownRect.center()),
            context);

        QCOMPARE(ui.displayedVolumes().battle, 0);
        QCOMPARE(callbackCount, 2);
        QCOMPARE(lastChannel, QtPort::VolumeChannel::Battle);
        QCOMPARE(lastDelta, -1);
    }
};

QTEST_APPLESS_MAIN(UiControllerTest)

#include "tst_ui_controller.moc"
