#include "app/scene_controller.h"
#include "platform/input_state.h"
#include "platform/viewport_transform.h"

#include "game/game_state.h"

#include <QtTest>

namespace QtPort {
// D-02 is not available yet. Place the controller in Playing so that the
// production result transition can be exercised without inventing a game.
struct SceneControllerTestAccess {
    static void playing(SceneController &controller) {
        controller.m_scene = SceneId::Playing;
    }

    static void logoEnteredAt(SceneController &controller, qint64 nowMs) {
        controller.m_scene = SceneId::Logo;
        controller.m_sceneEnteredAtMs = nowMs;
    }
};
} // namespace QtPort

class InputAndSceneTest final : public QObject {
    Q_OBJECT

  private slots:
    void preservesCompleteMouseClickBetweenSteps() {
        QtPort::InputState input;
        const QtPort::LogicalPoint point{{300.0, 200.0}, true};

        input.mousePressed(Qt::LeftButton, point);
        input.mouseReleased(Qt::LeftButton, point);

        const QtPort::InputFrame frame = input.takeFrame();
        QVERIFY(!frame.heldActions.contains(QtPort::InputAction::Attack));
        QCOMPARE(static_cast<int>(frame.events.size()), 2);
        QCOMPARE(frame.events[0].kind, QtPort::InputEventKind::Pressed);
        QVERIFY(frame.events[0].action == std::optional(QtPort::InputAction::Attack));
        QCOMPARE(frame.events[1].kind, QtPort::InputEventKind::Released);
        QVERIFY(frame.events[1].action == std::optional(QtPort::InputAction::Attack));
        QVERIFY(frame.events[0].sequence < frame.events[1].sequence);
    }

    void combinesUltimateKeysUntilBothRelease() {
        QtPort::InputState input;

        input.keyPressed(Qt::Key_Q);
        input.keyPressed(Qt::Key_Shift);
        input.keyReleased(Qt::Key_Q);
        input.keyReleased(Qt::Key_Shift);

        const QtPort::InputFrame frame = input.takeFrame();
        QCOMPARE(static_cast<int>(frame.events.size()), 4);
        QVERIFY(frame.events[0].action == std::optional(QtPort::InputAction::Ultimate));
        QVERIFY(!frame.events[1].action.has_value());
        QVERIFY(!frame.events[2].action.has_value());
        QVERIFY(frame.events[3].action == std::optional(QtPort::InputAction::Ultimate));
        QCOMPARE(frame.events[3].kind, QtPort::InputEventKind::Released);
        QVERIFY(!frame.heldActions.contains(QtPort::InputAction::Ultimate));
    }

    void focusLossClearsHeldStateBeforeItsEvent() {
        QtPort::InputState input;
        input.keyPressed(Qt::Key_W);
        input.mousePressed(Qt::LeftButton, {{10.0, 20.0}, true});

        input.focusLost();

        const QtPort::InputFrame frame = input.takeFrame();
        QVERIFY(frame.heldActions.isEmpty());
        QVERIFY(!input.isDown(Qt::Key_W));
        QCOMPARE(input.heldMouseButtons, Qt::MouseButtons(Qt::NoButton));
        QCOMPARE(static_cast<int>(frame.events.size()), 1);
        QCOMPARE(frame.events.front().kind, QtPort::InputEventKind::FocusLost);
    }

    void transformSharesLetterboxedInputAndPaintingCoordinates() {
        QtPort::ViewportTransform viewport;
        viewport.resize({1920.0, 1080.0});

        QCOMPARE(viewport.scale(), 1.8);
        const QtPort::LogicalPoint center = viewport.toLogical({960.0, 540.0});
        QVERIFY(center.insideViewport);
        QCOMPARE(center.position, QPointF(400.0, 300.0));

        const QtPort::LogicalPoint letterbox = viewport.toLogical({10.0, 540.0});
        QVERIFY(!letterbox.insideViewport);

        QtPort::CameraState camera;
        camera.worldTopLeft = {1200.0, 900.0};
        QCOMPARE(QtPort::worldToLogical({1600.0, 1200.0}, camera), QPointF(400.0, 300.0));
        QCOMPARE(QtPort::logicalToWorld({400.0, 300.0}, camera), QPointF(1600.0, 1200.0));
    }

    void sceneRequestsValidateStateAndKeepUnavailableGameStartOnSelection() {
        QtPort::SceneController scenes;
        QString error;

        QVERIFY(!scenes.request({QtPort::SceneRequestKind::OpenCharacterSelect, std::nullopt}, 0, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(scenes.request({QtPort::SceneRequestKind::BackToMenu, std::nullopt}, 1800, &error));
        QCOMPARE(scenes.scene(), QtPort::SceneId::MainMenu);
        QVERIFY(scenes.request({QtPort::SceneRequestKind::OpenCharacterSelect, std::nullopt}, 1830, &error));
        QCOMPARE(scenes.scene(), QtPort::SceneId::CharacterSelect);

        QVERIFY(!scenes.request({QtPort::SceneRequestKind::StartGame, QtPort::CharacterId::Moon}, 1860, &error));
        QVERIFY(error.contains(QStringLiteral("A-04")));
        QCOMPARE(scenes.scene(), QtPort::SceneId::CharacterSelect);
    }

    void logoEscapeDelayUsesSceneEntryTime() {
        using namespace QtPort;

        SceneController scenes;
        SceneControllerTestAccess::logoEnteredAt(scenes, 5000);

        QString error;
        InputFrame escape;
        escape.events.push_back({
            1,
            InputEventKind::Pressed,
            InputAction::Back,
            true,
            {},
            true
        });

        QVERIFY(scenes.step(escape, 5100, &error));
        QVERIFY(!scenes.quitRequested());

        QVERIFY(scenes.step({}, 6799, &error));
        QVERIFY(!scenes.quitRequested());

        QVERIFY(scenes.step({}, 6800, &error));
        QVERIFY(scenes.quitRequested());
    }

    void sceneStepAppliesEscAndF4Priority() {
        QtPort::SceneController scenes;
        QString error;
        QVERIFY(scenes.request({QtPort::SceneRequestKind::BackToMenu, std::nullopt}, 1800, &error));

        QtPort::InputFrame unknownThenEsc;
        unknownThenEsc.events = {{1, QtPort::InputEventKind::Pressed, std::nullopt, true, {}, true},
                                 {2, QtPort::InputEventKind::Pressed, QtPort::InputAction::Back, true, {}, true}};
        QVERIFY(scenes.step(unknownThenEsc, 1830, &error));
        QVERIFY(scenes.quitRequested());

        QtPort::SceneController f4Scenes;
        QVERIFY(f4Scenes.request({QtPort::SceneRequestKind::BackToMenu, std::nullopt}, 1800, &error));
        QtPort::InputFrame f4;
        f4.events = {{1, QtPort::InputEventKind::Pressed, QtPort::InputAction::Quit, true, {}, true}};
        QVERIFY(f4Scenes.step(f4, 1830, &error));
        QVERIFY(f4Scenes.quitRequested());
    }

    void resultTimingAndKeyboardPriority() {
        using namespace QtPort;
        const GameResult result{GameOutcome::Victory, 0, 3000};
        QString error;
        auto makeKey = [](std::optional<InputAction> action) {
            InputFrame input;
            input.events.push_back({1, InputEventKind::Pressed, action, true, {}, true});
            return input;
        };
        SceneController early;
        SceneControllerTestAccess::playing(early);
        QVERIFY(early.enterResult(result, 0, &error));
        QVERIFY(!early.request({SceneRequestKind::BackToMenu, std::nullopt}, 2999, &error));
        QVERIFY(!early.request({SceneRequestKind::Restart, std::nullopt}, 2999, &error));
        QVERIFY(early.step(makeKey(std::nullopt), 2999, &error));
        QCOMPARE(early.scene(), SceneId::Result);
        QVERIFY(early.step(makeKey(InputAction::Back), 3000, &error));
        QCOMPARE(early.scene(), SceneId::MainMenu);

        SceneController escape;
        SceneControllerTestAccess::playing(escape);
        QVERIFY(escape.enterResult(result, 0, &error));
        QVERIFY(escape.step(makeKey(InputAction::Back), 1, &error));
        QCOMPARE(escape.scene(), SceneId::MainMenu);
        SceneController f4Early;
        SceneControllerTestAccess::playing(f4Early);
        QVERIFY(f4Early.enterResult(result, 0, &error));
        QVERIFY(f4Early.step(makeKey(InputAction::Quit), 2999, &error));
        QVERIFY(f4Early.quitRequested());
        for (const auto key : {std::optional<InputAction>{}, std::optional<InputAction>{InputAction::Back},
                               std::optional<InputAction>{InputAction::Quit}}) {
            SceneController due;
            SceneControllerTestAccess::playing(due);
            QVERIFY(due.enterResult(result, 0, &error));
            QVERIFY(due.step(makeKey(key), 3000, &error));
            QCOMPARE(due.scene(), SceneId::MainMenu);
            QVERIFY(!due.quitRequested());
        }
        SceneController request;
        SceneControllerTestAccess::playing(request);
        QVERIFY(request.enterResult(result, 0, &error));
        QVERIFY(request.request({SceneRequestKind::BackToMenu, std::nullopt}, 3000, &error));
        QCOMPARE(request.scene(), SceneId::MainMenu);

        SceneController invalid;
        QVERIFY(!invalid.enterResult(result, 0, &error));
        QCOMPARE(invalid.scene(), SceneId::Logo);
        SceneControllerTestAccess::playing(invalid);
        QVERIFY(!invalid.enterResult(GameResult{}, 0, &error));
        QCOMPARE(invalid.scene(), SceneId::Playing);
        QVERIFY(invalid.enterResult(result, 0, &error));
        InputFrame mouse;
        mouse.events.push_back({1, InputEventKind::Pressed, InputAction::Attack, false, {}, true});
        QVERIFY(invalid.step(mouse, 3000, &error));
        QCOMPARE(invalid.scene(), SceneId::Result);
        QVERIFY(!invalid.request({SceneRequestKind::Restart, std::nullopt}, 3000, &error));
        QVERIFY(error.contains(QStringLiteral("A-04")));
    }
};

QTEST_APPLESS_MAIN(InputAndSceneTest)
#include "tst_input_scene.moc"
