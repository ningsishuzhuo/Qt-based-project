
#include "app/game_window.h"
#include "game/game_state.h"

#include <QElapsedTimer>
#include <QSignalSpy>
#include <QtTest>
#include <QImage>

#include <algorithm>
#include <optional>

using namespace QtPort;

namespace QtPort {
struct GameWindowTestAccess {
    static UiContext context(const GameWindow &window, qint64 nowMs) {
        return window.makeUiContext(nowMs);
    }
};
} // namespace QtPort

class GameWindowUiTest final : public QObject {
    Q_OBJECT

private:
    static qint64 waitForStep(GameWindow &window, qint64 minimumMs) {
        QSignalSpy stepSpy(&window, &GameWindow::simulationStep);
        if (!stepSpy.isValid()) {
            return -1;
        }

        QElapsedTimer timeout;
        timeout.start();

        while (timeout.elapsed() < 3000) {
            QCoreApplication::processEvents();

            if (!stepSpy.isEmpty()) {
                const qint64 nowMs =
                    stepSpy.last().at(0).toLongLong();

                if (nowMs >= minimumMs) {
                    return nowMs;
                }
            }

            QTest::qWait(5);
        }

        return -1;
    }

    static bool enterMainMenu(
        GameWindow &window,
        QString *error = nullptr) {

        window.show();
        window.setFocus();

        QElapsedTimer timeout;
        timeout.start();

        while (timeout.elapsed() < 3000) {
            QCoreApplication::processEvents();

            if (window.sceneController().scene() == SceneId::MainMenu) {
                return true;
            }

            QTest::qWait(5);
        }

        if (error) {
            *error = QStringLiteral(
                "Timed out waiting for automatic Logo-to-MainMenu transition."
            );
        }

        return false;
    }

    static qint64 nextRequestTime(GameWindow &window) {
        const qint64 stepTime = waitForStep(window, 0);
        return stepTime < 0 ? -1 : stepTime + 1;
    }

    static void clickLogical(
        GameWindow &window,
        const QPointF &logicalPosition) {

        const QPoint windowPosition =
            window.viewportTransform()
                .logicalToWindow()
                .map(logicalPosition)
                .toPoint();

        QTest::mouseClick(
            &window,
            Qt::LeftButton,
            Qt::NoModifier,
            windowPosition
        );
    }

    static bool clickAndWait(
        GameWindow &window,
        const QPointF &logicalPosition) {

        clickLogical(window, logicalPosition);
        return waitForStep(window, 0) >= 0;
    }

private slots:
    void fullIcefieldStartsAndRestartsForEachCharacter() {
        AssetStore assets;
        for (const auto character : {CharacterId::Moon, CharacterId::Sun, CharacterId::Love}) {
            SceneController controller(LevelId::Icefield, &assets);
            QString error;
            QVERIFY(controller.step({}, 1800, &error));
            QVERIFY(controller.request({SceneRequestKind::OpenCharacterSelect, {}}, 1800, &error));
            QVERIFY2(controller.request({SceneRequestKind::StartGame, character}, 1800, &error),
                     qPrintable(error));
            QVERIFY(controller.step({}, 1830, &error));
            QVERIFY(controller.gameState());
            QCOMPARE(controller.gameState()->player.character, character);
            QCOMPARE(controller.gameState()->levelId, LevelId::Icefield);
            QCOMPARE(controller.gameState()->phase, BattlePhase::NormalFight);
            const auto alive = [](const GameState &state) {
                return std::count_if(state.enemies.begin(), state.enemies.end(),
                                     [](const auto &enemy) { return enemy.alive; });
            };
            QCOMPARE(alive(*controller.gameState()), 6);
            const GameResult result{GameOutcome::Defeat, 1830, 4830};
            QVERIFY(controller.enterResult(result, 1830, &error));
            QVERIFY(!controller.request({SceneRequestKind::Restart, {}}, 4829, &error));
            QCOMPARE(controller.scene(), SceneId::Result);
            QVERIFY2(controller.request({SceneRequestKind::Restart, {}}, 4830, &error), qPrintable(error));
            QCOMPARE(controller.scene(), SceneId::Playing);
            QCOMPARE(controller.result().outcome, GameOutcome::None);
            QVERIFY(controller.gameState());
            QCOMPARE(alive(*controller.gameState()), 6);
            QCOMPARE(controller.gameState()->player.character, character);
        }
    }

    void fullIcefieldDefeatReturnsToMenu() {
        AssetStore assets;
        SceneController controller(LevelId::Icefield, &assets);
        QString error;
        QVERIFY(controller.step({}, 1800, &error));
        QVERIFY(controller.request({SceneRequestKind::OpenCharacterSelect, {}}, 1800, &error));
        QVERIFY2(controller.request({SceneRequestKind::StartGame, CharacterId::Moon}, 1800, &error),
                 qPrintable(error));
        qint64 now = 1830;
        for (; now <= 181800 && controller.scene() == SceneId::Playing; now += 30) {
            QVERIFY2(controller.step({}, now, &error), qPrintable(error));
        }
        QCOMPARE(controller.scene(), SceneId::Result);
        const auto result = controller.result();
        QCOMPARE(result.outcome, GameOutcome::Defeat);
        QVERIFY(result.returnAllowedAtMs.has_value());
        QVERIFY(!controller.request({SceneRequestKind::BackToMenu, {}}, *result.returnAllowedAtMs - 1, &error));
        QVERIFY(controller.request({SceneRequestKind::BackToMenu, {}}, *result.returnAllowedAtMs, &error));
        QCOMPARE(controller.scene(), SceneId::MainMenu);
        QVERIFY(!controller.gameState());
    }

    void fullIcefieldBossVictoryReturnsToMenu() {
        AssetStore assets;
        SceneController controller(LevelId::Icefield, &assets);
        QString error;
        QVERIFY(controller.step({}, 1800, &error));
        QVERIFY(controller.request({SceneRequestKind::OpenCharacterSelect, {}}, 1800, &error));
        QVERIFY2(controller.request({SceneRequestKind::StartGame, CharacterId::Moon}, 1800, &error),
                 qPrintable(error));
        QVERIFY(controller.step({}, 1830, &error));

        // Inject casualties only; normal updates still drive the wave and outcome transitions.
        auto *state = const_cast<GameState *>(controller.gameState());
        int survivors = 0;
        for (auto &enemy : state->enemies) {
            if (enemy.alive && ++survivors > 4) {
                enemy.alive = false;
                enemy.hp = 0;
            }
        }
        QVERIFY2(controller.step({}, 1860, &error), qPrintable(error));
        QCOMPARE(controller.gameState()->phase, BattlePhase::BossFight);
        QCOMPARE(controller.gameState()->enemies.size(), size_t(51));

        state = const_cast<GameState *>(controller.gameState());
        for (auto &enemy : state->enemies) {
            if (enemy.tier == EnemyTier::Boss) {
                enemy.alive = false;
                enemy.hp = 0;
            }
        }
        QVERIFY2(controller.step({}, 1890, &error), qPrintable(error));
        QCOMPARE(controller.scene(), SceneId::Playing);

        state = const_cast<GameState *>(controller.gameState());
        for (auto &enemy : state->enemies) {
            enemy.alive = false;
            enemy.hp = 0;
        }
        QVERIFY2(controller.step({}, 1920, &error), qPrintable(error));
        QCOMPARE(controller.scene(), SceneId::Result);
        QCOMPARE(controller.result().outcome, GameOutcome::Victory);
        QVERIFY(!controller.request({SceneRequestKind::BackToMenu, {}}, 4919, &error));
        QVERIFY(controller.request({SceneRequestKind::BackToMenu, {}}, 4920, &error));
        QCOMPARE(controller.scene(), SceneId::MainMenu);
        QVERIFY(!controller.gameState());
    }

    void minimalCombatThroughSceneController() {
        AssetStore assets;
        SceneController controller(LevelId::IcefieldMinimal, &assets);
        QString error;
        QVERIFY(controller.step({}, 1800, &error));
        QVERIFY(controller.request({SceneRequestKind::OpenCharacterSelect, {}}, 1800, &error));
        QVERIFY2(controller.request({SceneRequestKind::StartGame, CharacterId::Moon}, 1800, &error), qPrintable(error));
        quint64 sequence = 0;
        qint64 now = 1830;
        const auto *initial = controller.gameState();
        const QPointF initialTarget = initial->enemies.front().pose.worldPosition - initial->camera.worldTopLeft;
        const QPointF initialPosition = initial->player.pose.worldPosition;
        InputFrame firstInput;
        firstInput.heldActions.insert(InputAction::Attack);
        firstInput.heldActions.insert(InputAction::MoveRight);
        firstInput.events.push_back({++sequence, InputEventKind::Pressed, InputAction::Attack, false, initialTarget, true});
        QVERIFY2(controller.step(firstInput, now, &error), qPrintable(error));
        QVERIFY(!controller.gameState()->player.charging);
        QCOMPARE(controller.gameState()->player.pose.worldPosition, initialPosition);
        now += 30;
        for (int attack = 0; attack < 3 && controller.gameState()->enemies.front().alive; ++attack) {
            const auto *state = controller.gameState();
            const QPointF target = state->enemies.front().pose.worldPosition - state->camera.worldTopLeft;
            InputFrame press;
            press.heldActions.insert(InputAction::Attack);
            press.events.push_back({++sequence, InputEventKind::Pressed, InputAction::Attack, false, target, true});
            QVERIFY2(controller.step(press, now, &error), qPrintable(error));
            now += 30;
            InputFrame release;
            release.events.push_back({++sequence, InputEventKind::Released, InputAction::Attack, false, target, true});
            QVERIFY2(controller.step(release, now, &error), qPrintable(error));
            now += 30;
        }
        QVERIFY(!controller.gameState()->enemies.front().alive);
        QCOMPARE(controller.gameState()->result.outcome, GameOutcome::None);
        QCOMPARE(controller.scene(), SceneId::Playing);
    }

    void resultIsExposedToUiAndClearedOnReturn() {
        GameWindow window(nullptr, LevelId::IcefieldMinimal);
        QVERIFY(enterMainMenu(window));
        QString error;
        const qint64 now = nextRequestTime(window);
        QVERIFY(window.requestScene({SceneRequestKind::OpenCharacterSelect, {}}, now, &error));
        QVERIFY2(window.requestScene({SceneRequestKind::StartGame, CharacterId::Moon}, now, &error), qPrintable(error));
        auto &controller = const_cast<SceneController &>(window.sceneController());
        const GameResult result{GameOutcome::Defeat, now, now + 3000};
        QVERIFY2(controller.enterResult(result, now, &error), qPrintable(error));
        const UiContext context = GameWindowTestAccess::context(window, now);
        QCOMPARE(context.result.outcome, GameOutcome::Defeat);
        QCOMPARE(context.result.finishedAtMs, result.finishedAtMs);
        QCOMPARE(context.result.returnAllowedAtMs, result.returnAllowedAtMs);
        QVERIFY(window.requestScene({SceneRequestKind::BackToMenu, {}}, now + 3000, &error));
        QCOMPARE(GameWindowTestAccess::context(window, now + 3000).result.outcome, GameOutcome::None);
    }

    void resultScreensRenderCorrectColors() {
        const GameOutcome outcomes[] = {
            GameOutcome::Defeat,
            GameOutcome::Victory
        };

        for (const GameOutcome outcome : outcomes) {
            GameWindow window(nullptr, LevelId::IcefieldMinimal);

            QString error;
            QVERIFY2(enterMainMenu(window, &error), qPrintable(error));

            const qint64 now = nextRequestTime(window);
            QVERIFY(now >= 0);

            QVERIFY2(
                window.requestScene(
                    {SceneRequestKind::OpenCharacterSelect, {}},
                    now,
                    &error
                ),
                qPrintable(error)
            );

            QVERIFY2(
                window.requestScene(
                    {SceneRequestKind::StartGame, CharacterId::Moon},
                    now,
                    &error
                ),
                qPrintable(error)
            );

            auto& controller =
                const_cast<SceneController&>(window.sceneController());

            const GameResult result{outcome, now, now + 3000};

            QVERIFY2(
                controller.enterResult(result, now, &error),
                qPrintable(error)
            );

            QCOMPARE(controller.scene(), SceneId::Result);
            QCOMPARE(
                GameWindowTestAccess::context(window, now).result.outcome,
                outcome
            );

            // C-03 fades the title in over the first 700 ms.
            QVERIFY(waitForStep(window, now + 700) >= 0);
            window.repaint();

            const QImage image = window.grab().toImage();
            QVERIFY2(!image.isNull(), "Result screenshot is empty");

            int titlePixels = 0;

            for (int y = image.height() / 3;
                y < image.height() * 3 / 5;
                ++y) {
                for (int x = image.width() / 8;
                    x < image.width() * 7 / 8;
                    ++x) {
                    const QColor color = image.pixelColor(x, y);

                    if (outcome == GameOutcome::Defeat) {
                        if (color.red() > 210 &&
                            color.green() < 160 &&
                            color.blue() < 160) {
                            ++titlePixels;
                        }
                    } else {
                        if (color.red() > 210 &&
                            color.green() > 170 &&
                            color.blue() < 155) {
                            ++titlePixels;
                        }
                    }
                }
            }

            QVERIFY2(
                titlePixels > 50,
                outcome == GameOutcome::Victory
                    ? "VICTORY title was not rendered"
                    : "DEFEAT title was not rendered"
            );
        }
    }

    void minimalSessionStartsAdvancesAndRestarts() {
        GameWindow window(nullptr, LevelId::IcefieldMinimal);
        QVERIFY(enterMainMenu(window));
        QString error;
        qint64 now = nextRequestTime(window);
        QVERIFY(window.requestScene({SceneRequestKind::OpenCharacterSelect, {}}, now, &error));
        QVERIFY(!window.requestScene({SceneRequestKind::StartGame, CharacterId::Sun}, now, &error));
        QCOMPARE(window.sceneController().scene(), SceneId::CharacterSelect);
        QVERIFY2(window.requestScene({SceneRequestKind::StartGame, CharacterId::Moon}, now, &error), qPrintable(error));
        QCOMPARE(window.sceneController().scene(), SceneId::Playing);
        QVERIFY(window.sceneController().gameState());
        QCOMPARE(window.sceneController().gameState()->enemies.size(), size_t(1));
        QVERIFY(waitForStep(window, now + 30) >= 0);
        QCOMPARE(window.sceneController().gameState()->result.outcome, GameOutcome::None);
        now = nextRequestTime(window);
        QVERIFY(window.requestScene({SceneRequestKind::BackToMenu, {}}, now, &error));
        QVERIFY(!window.sceneController().gameState());
        QVERIFY(window.requestScene({SceneRequestKind::OpenCharacterSelect, {}}, now, &error));
        QVERIFY2(window.requestScene({SceneRequestKind::StartGame, CharacterId::Moon}, now, &error), qPrintable(error));
        QCOMPARE(window.sceneController().gameState()->enemies.size(), size_t(1));
    }

    void successfulRequestClearsPreviousError() {
        GameWindow window;
        QString error;
        QVERIFY(!window.requestScene({SceneRequestKind::OpenSettings, std::nullopt}, 0, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(window.requestScene({SceneRequestKind::BackToMenu, std::nullopt}, 1800, &error));
        QVERIFY(error.isEmpty());
        QCOMPARE(window.sceneController().scene(), SceneId::MainMenu);
    }

    void logoAutomaticallyEntersMainMenu() {
        GameWindow window;

        window.show();
        window.setFocus();

        QVERIFY(
            waitForStep(window, 1800) >= 1800
        );

        QCOMPARE(
            window.sceneController().scene(),
            SceneId::MainMenu
        );
    }

    void mainMenuMouseClickOpensCharacterSelect() {
        GameWindow window;

        QString error;
        QVERIFY2(
            enterMainMenu(window, &error),
            qPrintable(error)
        );

        const QPointF buttonCenter =
            MenuPainter::mainMenuButtonRect(0).center();

        QVERIFY(clickAndWait(window, buttonCenter));

        QCOMPARE(
            window.sceneController().scene(),
            SceneId::CharacterSelect
        );
    }

    void sceneSwitchFrameDoesNotEmitSimulationInput() {
        GameWindow window;

        QString error;
        QVERIFY2(
            enterMainMenu(window, &error),
            qPrintable(error)
        );

        QSignalSpy inputSpy(
            &window,
            &GameWindow::simulationInput
        );
        QVERIFY(inputSpy.isValid());

        qint64 switchStepTime = -1;

        connect(
            &window,
            &GameWindow::simulationStep,
            &window,
            [&window, &switchStepTime](qint64 nowMs) {
                if (switchStepTime < 0 &&
                    window.sceneController().scene() ==
                        SceneId::CharacterSelect) {
                    switchStepTime = nowMs;
                }
            }
        );

        const QPointF buttonCenter =
            MenuPainter::mainMenuButtonRect(0).center();

        clickLogical(window, buttonCenter);

        QVERIFY(waitForStep(window, 0) >= 0);

        QCOMPARE(
            window.sceneController().scene(),
            SceneId::CharacterSelect
        );

        QVERIFY(switchStepTime >= 0);

        for (const QList<QVariant> &arguments : inputSpy) {
            QCOMPARE(arguments.size(), 2);

            const qint64 inputTime =
                arguments.at(1).toLongLong();

            QVERIFY2(
                inputTime != switchStepTime,
                "simulationInput must not be emitted on the scene-switch frame."
            );
        }
    }

    void characterConfirmMouseClickStartsGame() {
        GameWindow window;

        QString error;
        QVERIFY2(
            enterMainMenu(window, &error),
            qPrintable(error)
        );

        QVERIFY(clickAndWait(
            window,
            MenuPainter::mainMenuButtonRect(0).center()
        ));

        QCOMPARE(
            window.sceneController().scene(),
            SceneId::CharacterSelect
        );

        const QPointF confirmCenter =
            MenuPainter::characterActionRect(2).center();

        QVERIFY(clickAndWait(window, confirmCenter));

        QCOMPARE(
            window.sceneController().scene(),
            SceneId::Playing
        );
    }

    void logoEscapeWaitsUntilLogoDurationThenCloses() {
        GameWindow window;

        window.show();
        window.setFocus();

        // Press Escape before the Logo lifecycle reaches 1800 ms.
        const qint64 logoTime = waitForStep(window, 100);
        QVERIFY(logoTime >= 0);
        QVERIFY(logoTime < 1800);
        QVERIFY(window.isVisible());

        QTest::keyClick(&window, Qt::Key_Escape);

        // Verify the next simulation step is still before the quit deadline.
        const qint64 afterEscapeTime = waitForStep(window, logoTime + 1);
        QVERIFY(afterEscapeTime >= 0);
        QVERIFY(afterEscapeTime < 1800);

        QCOMPARE(window.sceneController().scene(), SceneId::Logo);
        QVERIFY(window.isVisible());

        // The A-02 contract requests quit after the Logo duration.
        QTRY_VERIFY_WITH_TIMEOUT(!window.isVisible(), 2500);
    }

    void characterSelectEscapeReturnsToMainMenu() {
        GameWindow window;

        QString error;
        QVERIFY2(
            enterMainMenu(window, &error),
            qPrintable(error)
        );

        const qint64 requestTime = nextRequestTime(window);
        QVERIFY(requestTime >= 0);

        QVERIFY2(
            window.requestScene(
                {SceneRequestKind::OpenCharacterSelect, std::nullopt},
                requestTime,
                &error
            ),
            qPrintable(error)
        );

        QCOMPARE(
            window.sceneController().scene(),
            SceneId::CharacterSelect
        );

        QVERIFY(waitForStep(window, requestTime) >= requestTime);

        window.setFocus();
        QTest::keyClick(&window, Qt::Key_Escape);

        QTRY_COMPARE_WITH_TIMEOUT(
            window.sceneController().scene(),
            SceneId::MainMenu,
            1000
        );
    }

    void settingsEscapeReturnsToMainMenu() {
        GameWindow window;

        QString error;
        QVERIFY2(
            enterMainMenu(window, &error),
            qPrintable(error)
        );

        const qint64 requestTime = nextRequestTime(window);
        QVERIFY(requestTime >= 0);

        QVERIFY2(
            window.requestScene(
                {SceneRequestKind::OpenSettings, std::nullopt},
                requestTime,
                &error
            ),
            qPrintable(error)
        );

        QCOMPARE(
            window.sceneController().scene(),
            SceneId::Settings
        );

        QVERIFY(waitForStep(window, requestTime) >= requestTime);

        window.setFocus();
        QTest::keyClick(&window, Qt::Key_Escape);

        QTRY_COMPARE_WITH_TIMEOUT(
            window.sceneController().scene(),
            SceneId::MainMenu,
            1000
        );
    }

    void failedStartRequestKeepsCharacterSelectAndAllowsRetry() {
        GameWindow window(nullptr, LevelId::IcefieldMinimal);

        QString error;
        QVERIFY2(
            enterMainMenu(window, &error),
            qPrintable(error)
        );

        const qint64 openTime = nextRequestTime(window);
        QVERIFY(openTime >= 0);

        QVERIFY2(
            window.requestScene(
                {SceneRequestKind::OpenCharacterSelect, std::nullopt},
                openTime,
                &error
            ),
            qPrintable(error)
        );

        QCOMPARE(
            window.sceneController().scene(),
            SceneId::CharacterSelect
        );

        QVERIFY(waitForStep(window, openTime) >= openTime);

        // 第一次：最小地图不允许 Sun，应该启动失败。
        QString firstError;
        const qint64 firstRequestTime = nextRequestTime(window);
        QVERIFY(firstRequestTime >= 0);

        QVERIFY(!window.requestScene(
            {SceneRequestKind::StartGame, CharacterId::Sun},
            firstRequestTime,
            &firstError
        ));

        QVERIFY(!firstError.isEmpty());
        QVERIFY(firstError.contains(QStringLiteral("--minimal")));

        // 启动失败后，必须留在角色选择界面。
        QCOMPARE(
            window.sceneController().scene(),
            SceneId::CharacterSelect
        );

        // 第二次：改选 Moon，应该能够成功进入游戏。
        const qint64 retryRequestTime = nextRequestTime(window);
        QVERIFY(retryRequestTime >= 0);

        QString retryError;
        QVERIFY2(window.requestScene(
            {SceneRequestKind::StartGame, CharacterId::Moon},
            retryRequestTime,
            &retryError
        ), qPrintable(retryError));

        QVERIFY(retryError.isEmpty());

        QCOMPARE(
            window.sceneController().scene(),
            SceneId::Playing
        );
    }


    void transformedCenterClickWorksAt1920x1080() {
        GameWindow window;

        QString error;
        QVERIFY2(
            enterMainMenu(window, &error),
            qPrintable(error)
        );

        window.resize(1920, 1080);
        window.show();
        QCoreApplication::processEvents();

        QCOMPARE(
            window.sceneController().scene(),
            SceneId::MainMenu
        );

        const QPointF logicalButtonCenter =
            MenuPainter::mainMenuButtonRect(0).center();

        const QPoint windowButtonCenter =
            window.viewportTransform()
                .logicalToWindow()
                .map(logicalButtonCenter)
                .toPoint();

        // The click is generated in window coordinates after applying
        // the actual viewport transform.
        QTest::mouseClick(
            &window,
            Qt::LeftButton,
            Qt::NoModifier,
            windowButtonCenter
        );

        QVERIFY(waitForStep(window, 0) >= 0);

        QCOMPARE(
            window.sceneController().scene(),
            SceneId::CharacterSelect
        );
    }

    void letterboxMarginClickDoesNotTriggerMenuAction() {
        GameWindow window;

        QString error;
        QVERIFY2(
            enterMainMenu(window, &error),
            qPrintable(error)
        );

        window.resize(1920, 1080);
        window.show();
        QCoreApplication::processEvents();

        QCOMPARE(
            window.sceneController().scene(),
            SceneId::MainMenu
        );

        // At 1920x1080, the 800x600 logical canvas is letterboxed.
        // x = 10 is inside the left margin.
        QTest::mouseClick(
            &window,
            Qt::LeftButton,
            Qt::NoModifier,
            QPoint(10, 540)
        );

        QVERIFY(waitForStep(window, 0) >= 0);

        QCOMPARE(
            window.sceneController().scene(),
            SceneId::MainMenu
        );
    }
};

QTEST_MAIN(GameWindowUiTest)

#include "tst_game_window_ui.moc"