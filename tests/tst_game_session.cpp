#include "game/game_session.h"

#include <QTest>

#include <algorithm>
#include <limits>
#include <set>

using namespace QtPort;

namespace {

constexpr std::size_t kExpectedAliveInitialNormalEnemies = 6;

LevelDefinition minimalLevel() {
    LevelDefinition level;
    level.id = LevelId::IcefieldMinimal;
    level.worldBounds = QRectF(0.0, 0.0, 3200.0, 2400.0);
    level.playableBounds = QRectF(84.0, 84.0, 3032.0, 2232.0);
    level.playerSpawn = QPointF(1600.0, 1200.0);
    level.wave.bossEnabled = false;
    level.wave.normalEnemyCount = 1;
    level.wave.eliteEnemyCount = 0;
    level.wave.spawnGridRows = 1;
    level.wave.spawnGridColumns = 1;
    level.wave.bossSwitchAliveThreshold = 0;
    level.wave.normalVisibleLimit = 1;
    level.wave.eliteVisibleLimit = 0;
    level.wave.normalVisibleLimitWithBoss = 1;
    level.wave.eliteVisibleLimitWithBoss = 0;
    level.obstacles.push_back({ObstacleKind::Crate, QPointF(500.0, 500.0), QSizeF(32.0, 32.0), true, false, 0});
    return level;
}

LevelDefinition bossLevel() {
    LevelDefinition level = minimalLevel();
    level.id = LevelId::Icefield;
    level.wave.bossEnabled = true;
    level.wave.normalEnemyCount = 2;
    level.wave.eliteEnemyCount = 1;
    level.wave.spawnGridRows = 2;
    level.wave.spawnGridColumns = 2;
    level.wave.bossSwitchAliveThreshold = 1;
    level.wave.normalVisibleLimit = 2;
    level.wave.eliteVisibleLimit = 1;
    level.wave.normalVisibleLimitWithBoss = 2;
    level.wave.eliteVisibleLimitWithBoss = 1;
    return level;
}

StageCommand initialCommand(const LevelDefinition &level) {
    StageCommand command;
    command.action = StageAction::InitialNormal;
    for (int index = 0; index < level.wave.normalEnemyCount; ++index) {
        command.enemies.push_back({EnemyKind::Miner, EnemyTier::Normal, QPointF(1300.0 + 50.0 * index, 1200.0)});
    }
    for (int index = 0; index < level.wave.eliteEnemyCount; ++index) {
        command.enemies.push_back({EnemyKind::SnowApe, EnemyTier::Elite, QPointF(1300.0, 1300.0 + 50.0 * index)});
    }
    return command;
}

StageCommand bossCommand(const LevelDefinition &level) {
    StageCommand command = initialCommand(level);
    command.action = StageAction::EnterBoss;
    command.boss = EnemySpawn{EnemyKind::SnowApeKing, EnemyTier::Boss, QPointF(1800.0, 1200.0)};
    return command;
}

bool gameStateCoreMatches(const GameState *state, BattlePhase phase, qint64 nowMs, int hp, std::size_t enemyCount) {
    return state && state->phase == phase && state->nowMs == nowMs && state->player.hp == hp &&
           state->enemies.size() == enemyCount;
}

} // namespace

class GameSessionTest final : public QObject {
    Q_OBJECT

  private slots:
    void definitionsUseRuntimeValuesAndRejectUnknownIds();
    void uninitializedQueriesAndEndAreSafe();
    void initializeBuildsStateAndRejectsInvalidInputsWithoutReplacingIt();
    void initialStageValidatesAndCommitsAtInitializationTime();
    void stageSpawnsAreResolvedOutsideObstacleGeometry();
    void unresolvableStageSpawnsDoNotCommit();
    void sixEnemyRuleKeepsNearestAndMarksTheRestDead();
    void bossStageReplacesNormalGroupAtomically();
    void bossDisabledAndInvalidCommandsLeaveStateUnchanged();
    void endAndReinitializeIsolateSessions();
};

void GameSessionTest::definitionsUseRuntimeValuesAndRejectUnknownIds() {
    const CharacterDefinition *moon = characterDefinition(CharacterId::Moon);
    const CharacterDefinition *sun = characterDefinition(CharacterId::Sun);
    const CharacterDefinition *love = characterDefinition(CharacterId::Love);
    QVERIFY(moon);
    QVERIFY(sun);
    QVERIFY(love);
    QCOMPARE(moon->maxHp, 15);
    QCOMPARE(sun->maxHp, 5);
    QCOMPARE(love->maxHp, 10);
    QCOMPARE(moon->maxArmor, 6);
    QCOMPARE(sun->maxArmor, 8);
    QCOMPARE(love->maxArmor, 6);
    QCOMPARE(moon->maxEnergy, 150);
    QCOMPARE(sun->maxEnergy, 100);
    QCOMPARE(love->maxEnergy, 250);
    QVERIFY(characterDefinition(static_cast<CharacterId>(99)) == nullptr);

    const EnemyDefinition *miner = enemyDefinition(EnemyKind::Miner, EnemyTier::Normal);
    const EnemyDefinition *elite = enemyDefinition(EnemyKind::SnowApe, EnemyTier::Elite);
    const EnemyDefinition *boss = enemyDefinition(EnemyKind::SnowApeKing, EnemyTier::Boss);
    QVERIFY(miner);
    QVERIFY(elite);
    QVERIFY(boss);
    QCOMPARE(miner->maxHp, 5);
    QCOMPARE(elite->maxHp, 10);
    QCOMPARE(boss->maxHp, 250);
    QVERIFY(enemyDefinition(EnemyKind::Miner, EnemyTier::Elite) == nullptr);
    QVERIFY(enemyDefinition(static_cast<EnemyKind>(99), EnemyTier::Normal) == nullptr);
}

void GameSessionTest::uninitializedQueriesAndEndAreSafe() {
    GameSession session;
    QVERIFY(session.state() == nullptr);
    QCOMPARE(static_cast<int>(session.result().outcome), static_cast<int>(GameOutcome::None));
    QVERIFY(!session.result().finishedAtMs.has_value());
    QVERIFY(!session.result().returnAllowedAtMs.has_value());

    QString error;
    const StageCommand command = initialCommand(minimalLevel());
    QVERIFY(!session.applyStage(command, 10, &error));
    QVERIFY(!error.isEmpty());
    session.end();
    session.end();
    QVERIFY(session.state() == nullptr);
}

void GameSessionTest::initializeBuildsStateAndRejectsInvalidInputsWithoutReplacingIt() {
    GameSession session;
    const LevelDefinition level = minimalLevel();
    SessionOptions options;
    options.character = CharacterId::Moon;
    options.randomSeed = 12345;
    QString error;
    QVERIFY2(session.initialize(options, level, 100, &error), qPrintable(error));

    const GameState *state = session.state();
    QVERIFY(state);
    QCOMPARE(state->nowMs, qint64(100));
    QCOMPARE(static_cast<int>(state->levelId), static_cast<int>(LevelId::IcefieldMinimal));
    QCOMPARE(static_cast<int>(state->phase), static_cast<int>(BattlePhase::Ready));
    QCOMPARE(static_cast<int>(state->player.character), static_cast<int>(CharacterId::Moon));
    QCOMPARE(state->player.hp, 15);
    QCOMPARE(state->player.maxHp, 15);
    QCOMPARE(state->player.armor, 6);
    QCOMPARE(state->player.maxArmor, 6);
    QCOMPARE(state->player.maxEnergy, 150);
    QCOMPARE(state->player.energy, 150.0F);
    QCOMPARE(state->player.pose.worldPosition, level.playerSpawn);
    QCOMPARE(state->camera.logicalSize, QSizeF(800.0, 600.0));
    QCOMPARE(state->obstacles.size(), std::size_t(1));
    QCOMPARE(state->obstacles.front().id, EntityId(1));
    QCOMPARE(static_cast<int>(session.result().outcome), static_cast<int>(state->result.outcome));
    QVERIFY(!session.result().finishedAtMs.has_value());
    QVERIFY(!session.result().returnAllowedAtMs.has_value());

    SessionOptions invalidOptions = options;
    invalidOptions.character = static_cast<CharacterId>(99);
    QVERIFY(!session.initialize(invalidOptions, level, 200, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::Ready, 100, 15, 0));

    LevelDefinition invalidLevel = level;
    invalidLevel.playableBounds.setWidth(-1.0);
    QVERIFY(!session.initialize(options, invalidLevel, 200, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::Ready, 100, 15, 0));

    invalidLevel = level;
    invalidLevel.id = static_cast<LevelId>(99);
    QVERIFY(!session.initialize(options, invalidLevel, 200, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::Ready, 100, 15, 0));

    QVERIFY(!session.initialize(options, level, -1, &error));
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::Ready, 100, 15, 0));
}

void GameSessionTest::initialStageValidatesAndCommitsAtInitializationTime() {
    GameSession session;
    const LevelDefinition level = minimalLevel();
    QString error;
    QVERIFY2(session.initialize(SessionOptions{}, level, 100, &error), qPrintable(error));

    StageCommand command = initialCommand(level);
    QVERIFY(!session.applyStage(command, 99, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::Ready, 100, 15, 0));

    StageCommand malformed = command;
    malformed.enemies.front().worldPosition = QPointF(99999.0, 99999.0);
    QVERIFY(!session.applyStage(malformed, 100, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::Ready, 100, 15, 0));

    QVERIFY2(session.applyStage(command, 100, &error), qPrintable(error));
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::NormalFight, 100, 15, 1));
    QCOMPARE(session.state()->enemies.front().hp, 5);
    QVERIFY(session.state()->enemies.front().alive);

    QVERIFY(!session.applyStage(command, 101, &error));
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::NormalFight, 100, 15, 1));
}

void GameSessionTest::stageSpawnsAreResolvedOutsideObstacleGeometry() {
    GameSession session;
    const LevelDefinition level = minimalLevel();
    QString error;
    QVERIFY2(session.initialize(SessionOptions{}, level, 0, &error), qPrintable(error));

    StageCommand command = initialCommand(level);
    command.enemies.front().worldPosition = QPointF(500.0, 500.0);
    QVERIFY2(session.applyStage(command, 0, &error), qPrintable(error));

    const ObstacleState &obstacle = session.state()->obstacles.front();
    const QPointF spawn = session.state()->enemies.front().pose.worldPosition;
    const qreal halfWidth = obstacle.definition.size.width() * 0.92 / 2.0;
    const qreal halfHeight = obstacle.definition.size.height() * 0.92 / 2.0;
    const qreal nearestX = std::clamp(spawn.x(), obstacle.definition.worldPosition.x() - halfWidth,
                                      obstacle.definition.worldPosition.x() + halfWidth);
    const qreal nearestY = std::clamp(spawn.y(), obstacle.definition.worldPosition.y() - halfHeight,
                                      obstacle.definition.worldPosition.y() + halfHeight);
    const QPointF delta = spawn - QPointF(nearestX, nearestY);
    QVERIFY(delta.x() * delta.x() + delta.y() * delta.y() > 40.0 * 40.0);
    QVERIFY(spawn != QPointF(500.0, 500.0));
}

void GameSessionTest::unresolvableStageSpawnsDoNotCommit() {
    LevelDefinition level = minimalLevel();
    level.obstacles.front().worldPosition = QPointF(100.0, 500.0);
    level.obstacles.front().size = QSizeF(64.0, 300.0);

    GameSession session;
    QString error;
    QVERIFY2(session.initialize(SessionOptions{}, level, 0, &error), qPrintable(error));
    StageCommand command = initialCommand(level);
    command.enemies.front().worldPosition = QPointF(100.0, 500.0);
    QVERIFY(!session.applyStage(command, 1, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::Ready, 0, 15, 0));

    command.enemies.front().worldPosition = QPointF(900.0, 900.0);
    QVERIFY2(session.applyStage(command, 1, &error), qPrintable(error));
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::NormalFight, 1, 15, 1));
    QCOMPARE(session.state()->obstacles.front().id, EntityId(1));
    QCOMPARE(session.state()->enemies.front().id, EntityId(2));
}

void GameSessionTest::sixEnemyRuleKeepsNearestAndMarksTheRestDead() {
    LevelDefinition level = bossLevel();
    level.wave.normalEnemyCount = 4;
    level.wave.eliteEnemyCount = 4;
    level.wave.spawnGridRows = 3;
    level.wave.spawnGridColumns = 3;
    level.wave.bossEnabled = false;
    const std::vector<QPointF> positions = {
        {1000.0, 1000.0}, {1590.0, 1200.0}, {1595.0, 1200.0}, {1605.0, 1200.0},
        {2200.0, 1800.0}, {1580.0, 1200.0}, {1620.0, 1200.0}, {1598.0, 1200.0},
    };

    GameSession session;
    SessionOptions options;
    options.flags.startNormalBattleWithSixEnemies = true;
    QString error;
    QVERIFY2(session.initialize(options, level, 0, &error), qPrintable(error));
    StageCommand command;
    command.action = StageAction::InitialNormal;
    for (int index = 0; index < 4; ++index) {
        command.enemies.push_back({EnemyKind::Miner, EnemyTier::Normal, positions[static_cast<std::size_t>(index)]});
    }
    for (int index = 4; index < 8; ++index) {
        command.enemies.push_back({EnemyKind::SnowApe, EnemyTier::Elite, positions[static_cast<std::size_t>(index)]});
    }

    QVERIFY2(session.applyStage(command, 0, &error), qPrintable(error));
    QCOMPARE(session.state()->enemies.size(), std::size_t(8));
    int aliveCount = 0;
    int deadCount = 0;
    for (std::size_t index = 0; index < session.state()->enemies.size(); ++index) {
        const EnemyState &enemy = session.state()->enemies[index];
        const bool shouldBeAlive = index != 0 && index != 4;
        QCOMPARE(enemy.alive, shouldBeAlive);
        QVERIFY(!enemy.visible);
        if (enemy.alive) {
            ++aliveCount;
            QVERIFY(enemy.hp > 0);
        } else {
            ++deadCount;
            QVERIFY(!enemy.visible);
            QCOMPARE(enemy.hp, 0);
        }
    }
    QCOMPARE(aliveCount, static_cast<int>(kExpectedAliveInitialNormalEnemies));
    QCOMPARE(deadCount, 2);
}

void GameSessionTest::bossStageReplacesNormalGroupAtomically() {
    const LevelDefinition level = bossLevel();
    GameSession session;
    QString error;
    QVERIFY2(session.initialize(SessionOptions{}, level, 10, &error), qPrintable(error));
    QVERIFY2(session.applyStage(initialCommand(level), 10, &error), qPrintable(error));

    std::set<EntityId> previousIds;
    for (const EnemyState &enemy : session.state()->enemies) {
        previousIds.insert(enemy.id);
    }
    const QPointF playerPosition = session.state()->player.pose.worldPosition;
    const std::size_t obstacleCount = session.state()->obstacles.size();

    StageCommand transition = bossCommand(level);
    StageCommand malformed = transition;
    malformed.enemies.pop_back();
    QVERIFY(!session.applyStage(malformed, 20, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::NormalFight, 10, 15, 3));
    for (const EnemyState &enemy : session.state()->enemies) {
        QVERIFY(previousIds.find(enemy.id) != previousIds.end());
    }

    QVERIFY2(session.applyStage(transition, 20, &error), qPrintable(error));
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::BossFight, 20, 15, 4));
    QCOMPARE(session.state()->player.pose.worldPosition, playerPosition);
    QCOMPARE(session.state()->obstacles.size(), obstacleCount);

    int bossCount = 0;
    int normalCount = 0;
    int eliteCount = 0;
    std::set<EntityId> allEntityIds{session.state()->obstacles.front().id};
    std::size_t expectedId = 5;
    for (const EnemyState &enemy : session.state()->enemies) {
        QVERIFY(previousIds.find(enemy.id) == previousIds.end());
        QCOMPARE(enemy.id, static_cast<EntityId>(expectedId++));
        QVERIFY(enemy.id != 0);
        QVERIFY(allEntityIds.insert(enemy.id).second);
        QVERIFY(!enemy.visible);
        if (enemy.tier == EnemyTier::Boss) {
            ++bossCount;
            QCOMPARE(enemy.maxHp, 250);
        } else if (enemy.tier == EnemyTier::Normal) {
            ++normalCount;
        } else if (enemy.tier == EnemyTier::Elite) {
            ++eliteCount;
        }
    }
    QCOMPARE(bossCount, 1);
    QCOMPARE(normalCount, 2);
    QCOMPARE(eliteCount, 1);

    QVERIFY(!session.applyStage(transition, 21, &error));
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::BossFight, 20, 15, 4));
}

void GameSessionTest::bossDisabledAndInvalidCommandsLeaveStateUnchanged() {
    const LevelDefinition level = minimalLevel();
    GameSession session;
    QString error;
    QVERIFY2(session.initialize(SessionOptions{}, level, 0, &error), qPrintable(error));
    QVERIFY2(session.applyStage(initialCommand(level), 0, &error), qPrintable(error));

    StageCommand boss = initialCommand(level);
    boss.action = StageAction::EnterBoss;
    boss.boss = EnemySpawn{EnemyKind::SnowApeKing, EnemyTier::Boss, QPointF(1800.0, 1200.0)};
    QVERIFY(!session.applyStage(boss, 1, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::NormalFight, 0, 15, 1));

    GameSession bossSession;
    const LevelDefinition bossConfig = bossLevel();
    QVERIFY2(bossSession.initialize(SessionOptions{}, bossConfig, 0, &error), qPrintable(error));
    QVERIFY2(bossSession.applyStage(initialCommand(bossConfig), 0, &error), qPrintable(error));
    StageCommand unsupportedEnemy = bossCommand(bossConfig);
    unsupportedEnemy.enemies.front().kind = static_cast<EnemyKind>(99);
    QVERIFY(!bossSession.applyStage(unsupportedEnemy, 1, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(gameStateCoreMatches(bossSession.state(), BattlePhase::NormalFight, 0, 15, 3));

    StageCommand malformed = bossCommand(bossConfig);
    malformed.enemies.pop_back();
    QVERIFY(!bossSession.applyStage(malformed, 1, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(gameStateCoreMatches(bossSession.state(), BattlePhase::NormalFight, 0, 15, 3));

    StageCommand outOfBounds = initialCommand(bossConfig);
    outOfBounds.enemies.front().worldPosition = QPointF(std::numeric_limits<double>::quiet_NaN(), 0.0);
    QVERIFY(!bossSession.applyStage(outOfBounds, 1, &error));
    QVERIFY(gameStateCoreMatches(bossSession.state(), BattlePhase::NormalFight, 0, 15, 3));
}

void GameSessionTest::endAndReinitializeIsolateSessions() {
    GameSession session;
    QString error;
    LevelDefinition level = minimalLevel();
    SessionOptions options;
    QVERIFY2(session.initialize(options, level, 10, &error), qPrintable(error));
    QVERIFY2(session.applyStage(initialCommand(level), 10, &error), qPrintable(error));
    QCOMPARE(session.state()->enemies.front().id, EntityId(2));

    session.end();
    session.end();
    QVERIFY(session.state() == nullptr);
    QCOMPARE(static_cast<int>(session.result().outcome), static_cast<int>(GameOutcome::None));

    options.character = CharacterId::Love;
    QVERIFY2(session.initialize(options, level, 50, &error), qPrintable(error));
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::Ready, 50, 10, 0));
    QCOMPARE(static_cast<int>(session.state()->player.character), static_cast<int>(CharacterId::Love));
    QCOMPARE(session.state()->obstacles.front().id, EntityId(1));
    QVERIFY2(session.applyStage(initialCommand(level), 50, &error), qPrintable(error));
    QCOMPARE(session.state()->enemies.front().id, EntityId(2));

    options.character = CharacterId::Sun;
    QVERIFY2(session.initialize(options, level, 75, &error), qPrintable(error));
    QVERIFY(gameStateCoreMatches(session.state(), BattlePhase::Ready, 75, 5, 0));
    QCOMPARE(session.state()->obstacles.front().id, EntityId(1));
    QCOMPARE(static_cast<int>(session.result().outcome), static_cast<int>(GameOutcome::None));
}

QTEST_GUILESS_MAIN(GameSessionTest)

#include "tst_game_session.moc"
