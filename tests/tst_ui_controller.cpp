#include "ui/ui_controller.h"

#include "render/asset_store.h"

#include <QtTest>

using namespace QtPort;

namespace {

UiContext contextFor(SceneId scene, qint64 nowMs = 100) {
    UiContext context;
    context.scene = scene;
    context.sceneEnteredAtMs = 0;
    context.nowMs = nowMs;
    return context;
}

InputEvent mouseEvent(InputEventKind kind, const QPointF& point, bool inside = true) {
    InputEvent event;
    event.kind = kind;
    event.action = InputAction::Attack;
    event.keyboard = false;
    event.logicalPosition = point;
    event.insideViewport = inside;
    return event;
}

InputFrame clickFrame(const QPointF& point) {
    InputFrame frame;
    frame.pointerLogical = point;
    frame.pointerInside = true;
    frame.events.push_back(mouseEvent(InputEventKind::Pressed, point));
    frame.events.push_back(mouseEvent(InputEventKind::Released, point));
    return frame;
}

QPointF centerOf(const QRectF& rect) {
    return rect.center();
}

} // namespace

class UiControllerTest final : public QObject {
    Q_OBJECT

private slots:
    void mainMenuRequestsCharacterSelect();
    void mainMenuRequestsSettings();
    void pointerMoveUpdatesHoverWithoutClick();
    void characterSelectionCyclesAndConfirms();
    void previousCharacterWrapsAround();
    void moonCharacterConfirmsStartGame();
    void sunCharacterCannotStartGame();
    void loveCharacterCannotStartGame();
    void switchingCharacterClearsError();
    void leavingCharacterSelectClearsError();
    void settingsNavigationAndBack();
    void volumeAdjustmentsAreClampedAndForwarded();
    void clickRequiresPressAndReleaseOnSameTarget();
    void duplicateRequestsAreLimitedToOnePerFrame();
    void focusLossClearsPressedTarget();
    void enterAndLeaveResetTransientPageState();
    void logoRequestsMenuAfterDurationOnlyOnce();
};

void UiControllerTest::mainMenuRequestsCharacterSelect() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::MainMenu, 0);

    const auto requests = ui.handleInput(
        clickFrame(centerOf(MenuPainter::mainMenuButtonRect(0))),
        contextFor(SceneId::MainMenu));

    QCOMPARE(requests.size(), std::size_t(1));
    QVERIFY(requests.front().kind == SceneRequestKind::OpenCharacterSelect);
    QVERIFY(!requests.front().character.has_value());
}

void UiControllerTest::mainMenuRequestsSettings() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::MainMenu, 0);

    const auto requests = ui.handleInput(
        clickFrame(centerOf(MenuPainter::mainMenuButtonRect(1))),
        contextFor(SceneId::MainMenu));

    QCOMPARE(requests.size(), std::size_t(1));
    QVERIFY(requests.front().kind == SceneRequestKind::OpenSettings);
}

void UiControllerTest::pointerMoveUpdatesHoverWithoutClick() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::MainMenu, 0);

    InputFrame frame;
    frame.pointerInside = true;
    frame.pointerLogical = centerOf(MenuPainter::mainMenuButtonRect(1));

    QVERIFY(ui.handleInput(frame, contextFor(SceneId::MainMenu)).empty());
    QVERIFY(ui.hoveredHit() == MenuHit::OpenSettings);

    frame.pointerInside = false;

    QVERIFY(ui.handleInput(frame, contextFor(SceneId::MainMenu)).empty());
    QVERIFY(ui.hoveredHit() == MenuHit::None);
}

void UiControllerTest::characterSelectionCyclesAndConfirms() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::CharacterSelect, 10);

    QVERIFY(ui.selectedCharacter() == CharacterId::Moon);

    const auto next = ui.handleInput(
        clickFrame(centerOf(MenuPainter::characterActionRect(1))),
        contextFor(SceneId::CharacterSelect, 20));

    QVERIFY(next.empty());
    QVERIFY(ui.selectedCharacter() == CharacterId::Sun);

    const auto previous = ui.handleInput(
        clickFrame(centerOf(MenuPainter::characterActionRect(0))),
        contextFor(SceneId::CharacterSelect, 30));

    QVERIFY(previous.empty());
    QVERIFY(ui.selectedCharacter() == CharacterId::Moon);
}

void UiControllerTest::previousCharacterWrapsAround() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::CharacterSelect, 0);

    const auto requests = ui.handleInput(
        clickFrame(centerOf(MenuPainter::characterActionRect(0))),
        contextFor(SceneId::CharacterSelect));

    QVERIFY(requests.empty());
    QVERIFY(ui.selectedCharacter() == CharacterId::Love);
}

void UiControllerTest::moonCharacterConfirmsStartGame() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::CharacterSelect, 0);

    QVERIFY(ui.selectedCharacter() == CharacterId::Moon);

    const auto requests = ui.handleInput(
        clickFrame(centerOf(MenuPainter::characterActionRect(2))),
        contextFor(SceneId::CharacterSelect));

    QCOMPARE(requests.size(), std::size_t(1));
    QVERIFY(requests.front().kind == SceneRequestKind::StartGame);
    QVERIFY(requests.front().character.has_value());
    QVERIFY(*requests.front().character == CharacterId::Moon);
    QVERIFY(ui.errorMessage().isEmpty());
}

void UiControllerTest::sunCharacterCannotStartGame() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::CharacterSelect, 0);

    ui.handleInput(
        clickFrame(centerOf(MenuPainter::characterActionRect(1))),
        contextFor(SceneId::CharacterSelect));

    QVERIFY(ui.selectedCharacter() == CharacterId::Sun);

    const auto requests = ui.handleInput(
        clickFrame(centerOf(MenuPainter::characterActionRect(2))),
        contextFor(SceneId::CharacterSelect));

    QVERIFY(requests.empty());
    QVERIFY(ui.errorMessage().contains(QStringLiteral("Sun")));
    QVERIFY(ui.selectedCharacter() == CharacterId::Sun);
}

void UiControllerTest::loveCharacterCannotStartGame() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::CharacterSelect, 0);

    ui.handleInput(
        clickFrame(centerOf(MenuPainter::characterActionRect(0))),
        contextFor(SceneId::CharacterSelect));

    QVERIFY(ui.selectedCharacter() == CharacterId::Love);

    const auto requests = ui.handleInput(
        clickFrame(centerOf(MenuPainter::characterActionRect(2))),
        contextFor(SceneId::CharacterSelect));

    QVERIFY(requests.empty());
    QVERIFY(ui.errorMessage().contains(QStringLiteral("Love")));
    QVERIFY(ui.selectedCharacter() == CharacterId::Love);
}

void UiControllerTest::switchingCharacterClearsError() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::CharacterSelect, 0);

    ui.handleInput(
        clickFrame(centerOf(MenuPainter::characterActionRect(1))),
        contextFor(SceneId::CharacterSelect));

    ui.handleInput(
        clickFrame(centerOf(MenuPainter::characterActionRect(2))),
        contextFor(SceneId::CharacterSelect));

    QVERIFY(!ui.errorMessage().isEmpty());

    ui.handleInput(
        clickFrame(centerOf(MenuPainter::characterActionRect(0))),
        contextFor(SceneId::CharacterSelect));

    QVERIFY(ui.errorMessage().isEmpty());
    QVERIFY(ui.selectedCharacter() == CharacterId::Moon);
}

void UiControllerTest::leavingCharacterSelectClearsError() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::CharacterSelect, 0);

    ui.handleInput(
        clickFrame(centerOf(MenuPainter::characterActionRect(1))),
        contextFor(SceneId::CharacterSelect));

    ui.handleInput(
        clickFrame(centerOf(MenuPainter::characterActionRect(2))),
        contextFor(SceneId::CharacterSelect));

    QVERIFY(!ui.errorMessage().isEmpty());

    ui.leave(SceneId::CharacterSelect);

    QVERIFY(ui.errorMessage().isEmpty());
    QVERIFY(ui.pressedHit() == MenuHit::None);
    QVERIFY(ui.hoveredHit() == MenuHit::None);
}

void UiControllerTest::settingsNavigationAndBack() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::Settings, 0);

    QVERIFY(ui.settingsPanel() == SettingsPanel::Controls);

    const auto page = ui.handleInput(
        clickFrame(centerOf(MenuPainter::settingsActionRect(2))),
        contextFor(SceneId::Settings));

    QVERIFY(page.empty());
    QVERIFY(ui.settingsPanel() == SettingsPanel::Volume);

    const auto back = ui.handleInput(
        clickFrame(centerOf(MenuPainter::settingsActionRect(0))),
        contextFor(SceneId::Settings));

    QCOMPARE(back.size(), std::size_t(1));
    QVERIFY(back.front().kind == SceneRequestKind::BackToMenu);
}

void UiControllerTest::volumeAdjustmentsAreClampedAndForwarded() {
    AssetStore assets;
    VolumeChannel lastChannel = VolumeChannel::Background;
    int lastDelta = 0;
    int calls = 0;

    UiController ui(assets, [&](VolumeChannel channel, int delta) {
        lastChannel = channel;
        lastDelta = delta;
        ++calls;
    });

    ui.enter(SceneId::Settings, 0);

    ui.handleInput(
        clickFrame(centerOf(MenuPainter::settingsActionRect(2))),
        contextFor(SceneId::Settings));

    UiContext context = contextFor(SceneId::Settings);
    context.volumes.background = 10;
    ui.update(context);

    ui.handleInput(
        clickFrame(centerOf(MenuPainter::settingsVolumeButtonRect(1))),
        context);

    QCOMPARE(calls, 1);
    QVERIFY(lastChannel == VolumeChannel::Background);
    QCOMPARE(lastDelta, 1);
    QCOMPARE(ui.displayedVolumes().background, 10);

    ui.handleInput(
        clickFrame(centerOf(MenuPainter::settingsVolumeButtonRect(2))),
        context);

    QCOMPARE(calls, 2);
    QVERIFY(lastChannel == VolumeChannel::Battle);
    QCOMPARE(lastDelta, -1);
    QCOMPARE(ui.displayedVolumes().battle, 4);
}

void UiControllerTest::clickRequiresPressAndReleaseOnSameTarget() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::MainMenu, 0);

    InputFrame frame;
    frame.events.push_back(mouseEvent(
        InputEventKind::Pressed,
        centerOf(MenuPainter::mainMenuButtonRect(0))));
    frame.events.push_back(mouseEvent(
        InputEventKind::Released,
        centerOf(MenuPainter::mainMenuButtonRect(1))));

    QVERIFY(ui.handleInput(frame, contextFor(SceneId::MainMenu)).empty());
}

void UiControllerTest::duplicateRequestsAreLimitedToOnePerFrame() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::MainMenu, 0);

    InputFrame frame = clickFrame(centerOf(MenuPainter::mainMenuButtonRect(0)));
    const InputFrame second = clickFrame(centerOf(MenuPainter::mainMenuButtonRect(1)));

    frame.events.insert(
        frame.events.end(),
        second.events.begin(),
        second.events.end());

    const auto requests = ui.handleInput(frame, contextFor(SceneId::MainMenu));

    QCOMPARE(requests.size(), std::size_t(1));
    QVERIFY(requests.front().kind == SceneRequestKind::OpenCharacterSelect);
}

void UiControllerTest::focusLossClearsPressedTarget() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::MainMenu, 0);

    InputFrame press;
    press.events.push_back(mouseEvent(
        InputEventKind::Pressed,
        centerOf(MenuPainter::mainMenuButtonRect(0))));

    ui.handleInput(press, contextFor(SceneId::MainMenu));
    QVERIFY(ui.pressedHit() != MenuHit::None);

    InputFrame focusLost;
    InputEvent lost;
    lost.kind = InputEventKind::FocusLost;
    focusLost.events.push_back(lost);

    QVERIFY(ui.handleInput(focusLost, contextFor(SceneId::MainMenu)).empty());
    QVERIFY(ui.pressedHit() == MenuHit::None);
}

void UiControllerTest::enterAndLeaveResetTransientPageState() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::CharacterSelect, 0);

    InputFrame press;
    press.events.push_back(mouseEvent(
        InputEventKind::Pressed,
        centerOf(MenuPainter::characterActionRect(1))));

    ui.handleInput(press, contextFor(SceneId::CharacterSelect));
    QVERIFY(ui.pressedHit() != MenuHit::None);

    ui.leave(SceneId::CharacterSelect);

    QVERIFY(ui.pressedHit() == MenuHit::None);
    QVERIFY(ui.hoveredHit() == MenuHit::None);

    ui.enter(SceneId::Settings, 200);
    QVERIFY(ui.settingsPanel() == SettingsPanel::Controls);
}

void UiControllerTest::logoRequestsMenuAfterDurationOnlyOnce() {
    AssetStore assets;
    UiController ui(assets);
    ui.enter(SceneId::Logo, 0);

    QVERIFY(ui.update(contextFor(SceneId::Logo, 1799)).empty());

    const auto request = ui.update(contextFor(SceneId::Logo, 1800));

    QCOMPARE(request.size(), std::size_t(1));
    QVERIFY(request.front().kind == SceneRequestKind::BackToMenu);
    QVERIFY(ui.update(contextFor(SceneId::Logo, 1830)).empty());
}

QTEST_APPLESS_MAIN(UiControllerTest)

#include "tst_ui_controller.moc"