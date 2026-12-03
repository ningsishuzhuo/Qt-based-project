#include "game/game_session.h"
#include "game/level/level_controller.h"
#include <QtTest>
#include <algorithm>
using namespace QtPort;

class LevelTest : public QObject {
    Q_OBJECT
  private slots:
    void definitionsAndMinimal();
    void schedulingAndReset();
    void defaultFlagsKeepFormalIcefieldPopulation();
    void manySeedsAndFailureRollback();
    void bossSpawnRespectsViewportAndMapEdges();
    void endedGameDoesNotAdvance();
    void tooSmallViewportPreservesStateAndRandomness();
};
void LevelTest::definitionsAndMinimal() {
    LevelController controller;
    auto level = controller.definition(LevelId::Icefield);
    QVERIFY(level);
    QCOMPARE(level->worldBounds, QRectF(0, 0, 3200, 2400));
    QCOMPARE(level->wave.normalEnemyCount, 40);
    QCOMPARE(level->wave.eliteEnemyCount, 10);
    QVERIFY(!level->obstacles.empty());
    QVERIFY(!controller.definition(static_cast<LevelId>(999)));
    const auto *minimal = controller.definition(LevelId::IcefieldMinimal);
    QCOMPARE(minimal->obstacles.size(), level->obstacles.size());
    GameSession game;
    QString error;
    QVERIFY2(game.initialize(SessionOptions{}, *minimal, 0, &error), qPrintable(error));
    QVERIFY2(controller.start(game, 0, &error), qPrintable(error));
    QCOMPARE(game.state()->enemies.size(), std::size_t(1));
    QCOMPARE(game.state()->enemies[0].pose.worldPosition, QPointF(1800, 1200));
    QVERIFY(controller.advance(game, 1, &error));
    QCOMPARE(game.state()->phase, BattlePhase::NormalFight);
    game.end();
    QVERIFY(!controller.advance(game, 1, &error));
}
void LevelTest::schedulingAndReset() {
    LevelController controller;
    GameSession a, b;
    QString error;
    SessionOptions options;
    options.flags.startNormalBattleWithSixEnemies = true;
    const auto *level = controller.definition(LevelId::Icefield);
    controller.reset(42);
    QVERIFY2(a.initialize(options, *level, 0, &error), qPrintable(error));
    QVERIFY2(controller.start(a, 0, &error), qPrintable(error));
    QCOMPARE(a.state()->enemies.size(), std::size_t(50));
    QCOMPARE(std::count_if(a.state()->enemies.begin(), a.state()->enemies.end(),
                           [](const EnemyState &e) { return e.alive; }),
             6);
    controller.reset(42);
    QVERIFY2(b.initialize(options, *level, 0, &error), qPrintable(error));
    QVERIFY2(controller.start(b, 0, &error), qPrintable(error));
    for (std::size_t i = 0; i < a.state()->enemies.size(); ++i)
        QCOMPARE(a.state()->enemies[i].pose.worldPosition, b.state()->enemies[i].pose.worldPosition);
    QVERIFY(controller.advance(a, 1, &error));
    QCOMPARE(a.state()->phase, BattlePhase::NormalFight);
    // D-02 is not yet implemented; simulate its updates to test the scheduler
    // boundary.
    auto *mutableState = const_cast<GameState *>(a.state());
    int alive = 0;
    for (auto &e : mutableState->enemies)
        if (e.alive && ++alive > 5) {
            e.alive = false;
            e.hp = 0;
        }
    QVERIFY(controller.advance(a, 2, &error));
    QCOMPARE(a.state()->phase, BattlePhase::NormalFight);
    mutableState = const_cast<GameState *>(a.state());
    for (auto &e : mutableState->enemies)
        if (e.alive) {
            e.alive = false;
            e.hp = 0;
            break;
        }
    QVERIFY2(controller.advance(a, 3, &error), qPrintable(error));
    QCOMPARE(a.state()->phase, BattlePhase::BossFight);
    QCOMPARE(a.state()->enemies.size(), std::size_t(51));
    QCOMPARE(std::count_if(a.state()->enemies.begin(), a.state()->enemies.end(),
                           [](const EnemyState &enemy) {
                               return enemy.kind == EnemyKind::Miner && enemy.tier == EnemyTier::Normal && enemy.alive;
                           }),
             40);
    QCOMPARE(std::count_if(a.state()->enemies.begin(), a.state()->enemies.end(),
                           [](const EnemyState &enemy) {
                               return enemy.kind == EnemyKind::SnowApe && enemy.tier == EnemyTier::Elite && enemy.alive;
                           }),
             10);
    QCOMPARE(std::count_if(a.state()->enemies.begin(), a.state()->enemies.end(),
                           [](const EnemyState &enemy) {
                               return enemy.kind == EnemyKind::SnowApeKing && enemy.tier == EnemyTier::Boss &&
                                      enemy.alive;
                           }),
             1);
    QVERIFY(controller.advance(a, 4, &error));
    QCOMPARE(a.state()->enemies.size(), std::size_t(51));
}
void LevelTest::defaultFlagsKeepFormalIcefieldPopulation() {
    LevelController controller;
    GameSession game;
    SessionOptions options;
    QVERIFY(!options.flags.startNormalBattleWithSixEnemies);
    QString error;
    const auto *level = controller.definition(LevelId::Icefield);
    QVERIFY(level);
    QVERIFY2(game.initialize(options, *level, 0, &error), qPrintable(error));
    QVERIFY2(controller.start(game, 0, &error), qPrintable(error));

    QCOMPARE(game.state()->enemies.size(), std::size_t(50));
    const auto &enemies = game.state()->enemies;
    QCOMPARE(std::count_if(enemies.begin(), enemies.end(), [](const EnemyState &enemy) {
        return enemy.alive && enemy.kind == EnemyKind::Miner && enemy.tier == EnemyTier::Normal;
    }), 40);
    QCOMPARE(std::count_if(enemies.begin(), enemies.end(), [](const EnemyState &enemy) {
        return enemy.alive && enemy.kind == EnemyKind::SnowApe && enemy.tier == EnemyTier::Elite;
    }), 10);
}
void LevelTest::manySeedsAndFailureRollback() {
    LevelController c;
    QString error;
    for (quint32 seed = 0; seed < 200; ++seed) {
        GameSession game;
        c.reset(seed);
        QVERIFY(game.initialize(SessionOptions{}, *c.definition(LevelId::Icefield), 100, &error));
        QVERIFY2(!c.start(game, 99, &error), "Past stage time must be rejected");
        QVERIFY2(c.start(game, 100, &error), qPrintable(error));
        GameSession reference;
        c.reset(seed);
        QVERIFY(reference.initialize(SessionOptions{}, *c.definition(LevelId::Icefield), 100, &error));
        QVERIFY2(c.start(reference, 100, &error), qPrintable(error));
        for (std::size_t i = 0; i < game.state()->enemies.size(); ++i)
            QCOMPARE(game.state()->enemies[i].pose.worldPosition, reference.state()->enemies[i].pose.worldPosition);
        auto *state = const_cast<GameState *>(game.state());
        int retained = 0;
        for (auto &enemy : state->enemies) {
            if (enemy.alive && ++retained > 4) {
                enemy.alive = false;
                enemy.hp = 0;
            }
        }
        QVERIFY2(c.advance(game, 101, &error), qPrintable(error));
        QCOMPARE(game.state()->phase, BattlePhase::BossFight);
    }
}

void LevelTest::bossSpawnRespectsViewportAndMapEdges() {
    // Each camera overlaps one or two playable edges; interior placement is also checked.
    const std::vector<QPointF> cameraPositions = {{0, 900},  {2400, 900}, {1200, 0},    {1200, 1800}, {0, 0},
                                                  {2400, 0}, {0, 1800},   {2400, 1800}, {1200, 900}};
    for (const QPointF &camera : cameraPositions) {
        for (quint32 seed = 0; seed < 20; ++seed) {
            LevelController controller;
            controller.reset(seed);
            GameSession game;
            QString error;
            const auto *level = controller.definition(LevelId::Icefield);
            QVERIFY2(game.initialize(SessionOptions{}, *level, 0, &error), qPrintable(error));
            QVERIFY2(controller.start(game, 0, &error), qPrintable(error));
            // D-02 is pending; simulate its updates and camera for this interface test.
            auto *state = const_cast<GameState *>(game.state());
            state->camera.worldTopLeft = camera;
            for (auto &enemy : state->enemies) {
                enemy.alive = false;
                enemy.hp = 0;
            }
            const QRectF intersection = QRectF(camera, state->camera.logicalSize).intersected(level->playableBounds);
            QVERIFY2(controller.advance(game, 1, &error), qPrintable(error));
            const auto it = std::find_if(game.state()->enemies.begin(), game.state()->enemies.end(),
                                         [](const EnemyState &e) { return e.tier == EnemyTier::Boss; });
            QVERIFY(it != game.state()->enemies.end());
            const QPointF position = it->pose.worldPosition;
            // 90 is half the visual size; another 64 preserves the original region padding.
            QVERIFY(position.x() - intersection.left() >= 154.0);
            QVERIFY(intersection.right() - position.x() >= 154.0);
            QVERIFY(position.y() - intersection.top() >= 154.0);
            QVERIFY(intersection.bottom() - position.y() >= 154.0);
        }
    }
}

void LevelTest::endedGameDoesNotAdvance() {
    for (const GameOutcome outcome : {GameOutcome::Defeat, GameOutcome::Victory}) {
        LevelController controller;
        GameSession game;
        QString error;
        QVERIFY(game.initialize(SessionOptions{}, *controller.definition(LevelId::Icefield), 0, &error));
        QVERIFY2(controller.start(game, 0, &error), qPrintable(error));
        auto *state = const_cast<GameState *>(game.state());
        for (auto &enemy : state->enemies) {
            enemy.alive = false;
            enemy.hp = 0;
        }
        state->result = {outcome, 1, 3001};
        const auto oldCount = state->enemies.size();
        const auto oldFirstId = state->enemies.front().id;
        QVERIFY2(controller.advance(game, 2, &error), qPrintable(error));
        QCOMPARE(game.state()->phase, BattlePhase::NormalFight);
        QCOMPARE(game.state()->enemies.size(), oldCount);
        QCOMPARE(game.state()->enemies.front().id, oldFirstId);
        QCOMPARE(game.state()->result.outcome, outcome);
    }
}

void LevelTest::tooSmallViewportPreservesStateAndRandomness() {
    LevelController controller;
    GameSession game;
    QString error;
    controller.reset(41);
    QVERIFY(game.initialize(SessionOptions{}, *controller.definition(LevelId::Icefield), 0, &error));
    QVERIFY2(controller.start(game, 0, &error), qPrintable(error));
    auto *state = const_cast<GameState *>(game.state());
    for (auto &enemy : state->enemies) {
        enemy.alive = false;
        enemy.hp = 0;
    }
    state->camera.worldTopLeft = QPointF(1200, 900);
    state->camera.logicalSize = QSizeF(308, 308);
    const auto oldFirstId = state->enemies.front().id;
    QVERIFY(!controller.advance(game, 1, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(game.state()->phase, BattlePhase::NormalFight);
    QCOMPARE(game.state()->enemies.front().id, oldFirstId);

    state = const_cast<GameState *>(game.state());
    state->camera.logicalSize = QSizeF(800, 600);
    QVERIFY2(controller.advance(game, 1, &error), qPrintable(error));
    const QPointF actual = game.state()->enemies.back().pose.worldPosition;

    LevelController reference;
    reference.reset(41);
    GameSession other;
    QVERIFY(other.initialize(SessionOptions{}, *reference.definition(LevelId::Icefield), 0, &error));
    QVERIFY2(reference.start(other, 0, &error), qPrintable(error));
    auto *otherState = const_cast<GameState *>(other.state());
    for (auto &enemy : otherState->enemies) {
        enemy.alive = false;
        enemy.hp = 0;
    }
    QVERIFY2(reference.advance(other, 1, &error), qPrintable(error));
    QCOMPARE(actual, other.state()->enemies.back().pose.worldPosition);
}
QTEST_GUILESS_MAIN(LevelTest)
#include "tst_level_controller.moc"
