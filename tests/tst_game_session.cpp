#include "game/game_session.h"
#include "game/level/level_controller.h"
#include "platform/input_state.h"

#include <QTest>

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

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

bool startD02Minimal(GameSession &session, LevelController &levels, QString *error,
                     CharacterId character = CharacterId::Moon) {
    const LevelDefinition *definition = levels.definition(LevelId::IcefieldMinimal);
    if (!definition) {
        if (error) {
            *error = QStringLiteral("IcefieldMinimal definition is missing.");
        }
        return false;
    }
    SessionOptions options;
    options.character = character;
    options.randomSeed = 42;
    if (!session.initialize(options, *definition, 0, error)) {
        return false;
    }
    levels.reset(options.randomSeed);
    return levels.start(session, 0, error);
}

bool runD02Step(GameSession &session, LevelController &levels, const InputFrame &input, qint64 nowMs, QString *error) {
    return session.updateActors(input, nowMs, error) && levels.advance(session, nowMs, error) &&
           session.updateCombat(nowMs, error);
}

bool runSessionStep(GameSession &session, const InputFrame &input, qint64 nowMs, QString *error) {
    return session.updateActors(input, nowMs, error) && session.updateCombat(nowMs, error);
}

EnemyState findEnemy(const GameState &state, EnemyKind kind);
InputEvent attackEvent(InputEventKind kind, quint64 sequence, QPointF logicalPosition, bool insideViewport);

bool chargeMoonRainAtEnemyForDuration(GameSession &session, EnemyKind targetKind, qint64 durationMs, qint64 &nowMs,
                                      quint64 &eventSequence, QString *error) {
    if (durationMs < 30 || durationMs % 30 != 0) {
        if (error) {
            *error = QStringLiteral("Moon Rain test duration must be a positive multiple of 30 ms.");
        }
        return false;
    }
    const auto currentTarget = [&session, targetKind]() {
        const EnemyState target = findEnemy(*session.state(), targetKind);
        return target.pose.worldPosition - session.state()->camera.worldTopLeft;
    };
    InputFrame press;
    press.heldActions.insert(InputAction::Attack);
    press.events.push_back(attackEvent(InputEventKind::Pressed, eventSequence++, currentTarget(), true));
    if (!runSessionStep(session, press, nowMs, error)) {
        return false;
    }
    for (qint64 elapsed = 30; elapsed < durationMs; elapsed += 30) {
        nowMs += 30;
        InputFrame held;
        held.heldActions.insert(InputAction::Attack);
        if (!runSessionStep(session, held, nowMs, error)) {
            return false;
        }
    }
    nowMs += 30;
    InputFrame release;
    release.events.push_back(attackEvent(InputEventKind::Released, eventSequence++, currentTarget(), true));
    return runSessionStep(session, release, nowMs, error);
}

bool chargeMoonRainAtEnemy(GameSession &session, EnemyKind targetKind, qint64 &nowMs, quint64 &eventSequence,
                           QString *error) {
    return chargeMoonRainAtEnemyForDuration(session, targetKind, 2520, nowMs, eventSequence, error);
}

bool chargeMoonRainAtBoss(GameSession &session, qint64 &nowMs, quint64 &eventSequence, QString *error) {
    return chargeMoonRainAtEnemy(session, EnemyKind::SnowApeKing, nowMs, eventSequence, error);
}

LevelDefinition combatLevel(int normalCount, int eliteCount, bool bossEnabled) {
    LevelDefinition level = minimalLevel();
    level.id = LevelId::Icefield;
    level.obstacles.clear();
    level.wave.bossEnabled = bossEnabled;
    level.wave.normalEnemyCount = normalCount;
    level.wave.eliteEnemyCount = eliteCount;
    level.wave.spawnGridRows = std::max(1, normalCount + eliteCount);
    level.wave.spawnGridColumns = 1;
    level.wave.bossSwitchAliveThreshold = bossEnabled ? 1 : 0;
    level.wave.normalVisibleLimit = 5;
    level.wave.eliteVisibleLimit = 2;
    level.wave.normalVisibleLimitWithBoss = 4;
    level.wave.eliteVisibleLimitWithBoss = 1;
    return level;
}

bool startCombatSession(GameSession &session, const LevelDefinition &level, const std::vector<EnemySpawn> &spawns,
                        QString *error, quint32 seed = 42) {
    SessionOptions options;
    options.randomSeed = seed;
    if (!session.initialize(options, level, 0, error)) {
        return false;
    }
    StageCommand initial;
    initial.enemies = spawns;
    return session.applyStage(initial, 0, error);
}

bool startCharacterCombatSession(GameSession &session, const LevelDefinition &level,
                                 const std::vector<EnemySpawn> &spawns, CharacterId character, QString *error,
                                 quint32 seed = 42) {
    SessionOptions options;
    options.character = character;
    options.randomSeed = seed;
    if (!session.initialize(options, level, 0, error)) {
        return false;
    }
    StageCommand initial;
    initial.enemies = spawns;
    return session.applyStage(initial, 0, error);
}

bool startBossSession(GameSession &session, const LevelDefinition &level, QPointF bossPosition, QString *error,
                      quint32 seed = 42) {
    if (!startCombatSession(session, level, {{EnemyKind::Miner, EnemyTier::Normal, QPointF(2900.0, 1800.0)}}, error,
                            seed)) {
        return false;
    }
    StageCommand bossStage;
    bossStage.action = StageAction::EnterBoss;
    bossStage.enemies.push_back({EnemyKind::Miner, EnemyTier::Normal, QPointF(2900.0, 1800.0)});
    bossStage.boss = EnemySpawn{EnemyKind::SnowApeKing, EnemyTier::Boss, bossPosition};
    return session.applyStage(bossStage, 0, error);
}

bool startCharacterBossSession(GameSession &session, const LevelDefinition &level, QPointF bossPosition,
                               CharacterId character, const std::vector<EnemySpawn> &normalSpawns, QString *error,
                               quint32 seed = 42) {
    SessionOptions options;
    options.character = character;
    options.randomSeed = seed;
    if (!session.initialize(options, level, 0, error)) {
        return false;
    }
    StageCommand initial;
    initial.enemies = normalSpawns;
    if (!session.applyStage(initial, 0, error)) {
        return false;
    }
    StageCommand bossStage;
    bossStage.action = StageAction::EnterBoss;
    bossStage.enemies = normalSpawns;
    bossStage.boss = EnemySpawn{EnemyKind::SnowApeKing, EnemyTier::Boss, bossPosition};
    return session.applyStage(bossStage, 0, error);
}

bool startEmpoweredShockwaveScenario(GameSession &session, qint64 &nowMs, QString *error) {
    const LevelDefinition level = combatLevel(0, 1, false);
    if (!startCombatSession(session, level, {{EnemyKind::SnowApe, EnemyTier::Elite, QPointF(1710.0, 1200.0)}}, error,
                            13)) {
        return false;
    }
    quint64 eventSequence = 1;
    if (!chargeMoonRainAtEnemyForDuration(session, EnemyKind::SnowApe, 1500, nowMs, eventSequence, error)) {
        return false;
    }
    const EnemyState ape = findEnemy(*session.state(), EnemyKind::SnowApe);
    if (ape.hp != 4 || !ape.breakStateActive) {
        if (error) {
            *error = QStringLiteral("The fixed Moon Rain charge did not break the elite Snow Ape.");
        }
        return false;
    }
    for (int step = 0; step < 300; ++step) {
        nowMs += 30;
        if (!runSessionStep(session, InputFrame{}, nowMs, error)) {
            return false;
        }
        const auto wave =
            std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                         [](const EffectView &effect) { return effect.kind == EffectKind::EmpoweredShockwave; });
        if (wave != session.state()->effects.cend()) {
            return wave->phase == EffectPhase::Telegraph;
        }
    }
    if (error) {
        *error = QStringLiteral("The broken elite Snow Ape did not emit an empowered shockwave.");
    }
    return false;
}

EnemyState findEnemy(const GameState &state, EnemyKind kind) {
    const auto found = std::find_if(state.enemies.cbegin(), state.enemies.cend(),
                                    [kind](const EnemyState &enemy) { return enemy.kind == kind; });
    return found == state.enemies.cend() ? EnemyState{} : *found;
}

InputEvent attackEvent(InputEventKind kind, quint64 sequence, QPointF logicalPosition, bool insideViewport) {
    return {sequence, kind, InputAction::Attack, false, logicalPosition, insideViewport};
}

InputEvent actionEvent(InputAction action, InputEventKind kind, quint64 sequence, bool keyboard = true) {
    return {sequence, kind, action, keyboard, QPointF(), false};
}

QPointF enemyLogicalPosition(const GameState &state) {
    return state.enemies.front().pose.worldPosition - state.camera.worldTopLeft;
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
    void updateMethodsEnforceInitializationAndStepOrder();
    void moonMovementUsesFixedStepAndHorizontalFacing();
    void movementClampsAtMapBoundsAndBlocksObstacles();
    void moonAttackConsumesPressReleaseEdgesAndDamagesOnce();
    void moonRainHonorsOriginalFullChargeCaps();
    void moonAttackMissesAndFocusLossCancelsCharge();
    void releaseThenPressInOneFramePreservesBothMoonAttacks();
    void zeroRadiusMoonRainDoesNotHitButShortCrossStepClickDoes();
    void moonMagicCageUsesOriginalIntegerMovementAndAttackDelay();
    void moonMagicCageRestoresChaseSpeedAfterDuration();
    void moonMagicCagePreservesSnowApeSpecialSlowMovement();
    void allCharactersSupportLogicalUpdates();
    void sunUltimateSlashAndCooldownUseOriginalTiming();
    void sunSlashFollowsPlayerWithoutRepeatingDamage();
    void sunSlashUsesPostMovementOriginAtRangeBoundary();
    void sunUltimateRequiresFiveEnergyForSwordQi();
    void sunUltimateSwordQiHitsAndMissesAtFixedTimes();
    void loveUltimateFiresPairedBulletsAndTracksDuration();
    void loveUltimateRecoversHealthAtOriginalIntervals();
    void ultimateCooldownBlocksReactivationForAllCharacters();
    void sunUltimateSwordQiConsumesCriticalPassiveOnHit();
    void moonUltimateFireballHitsAtImpactAndHonorsCooldown();
    void dashUsesCappedTimeEnergyAndCooldown();
    void dashStopsAtOriginalMaximumDuration();
    void loveProjectilesAreCappedAndRespectEnergyCosts();
    void playerArmorRegeneratesAfterOriginalDelayAndInterval();
    void lovePurifyBoostsMovementForOriginalDuration();
    void sunCriticalPassiveTriggersOnFourthSuccessfulSlash();
    void sunSlashDispelsBossSpikeRowsAlongTheirSegment();
    void bossVictoryRequiresAllEnemiesDeadAndUsesReturnDelay();
    void deathProducesDelayedDefeatAndLocksPlayerInput();
    void reinitializeClearsCombatStateAndNewGameIsIndependent();
    void readOnlyStateQueriesDoNotDependOnRedrawFrequency();
    void minerProjectileHitsAndMissesAtFixedTimes();
    void snowApeShockwaveHitsAndMissesAtFixedTimes();
    void empoweredShockwaveHitsAtFixedTimes();
    void empoweredShockwaveMissesAtFixedTimes();
    void bossSpikeRowHitsAndMissesAtFixedTimes();
    void bossSpikeTelegraphDoesNotDamageBeforeActive();
    void bossCrossRingSpawnsConfiguredProjectiles();
    void bossCrossSpiralEmitsFourProjectileBursts();
    void enemyDeathDropsCanBePickedUp();
    void deadEnemyStopsFiringAndContactCollision();
    void stageTransitionDoesNotRegenerateAfterBossPhase();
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

void GameSessionTest::updateMethodsEnforceInitializationAndStepOrder() {
    GameSession session;
    LevelController levels;
    QString error;
    InputFrame input;
    QVERIFY(!session.updateActors(input, 0, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!session.updateCombat(0, &error));
    QVERIFY(!error.isEmpty());

    QVERIFY2(startD02Minimal(session, levels, &error), qPrintable(error));
    const GameState *before = session.state();
    QVERIFY(before);
    QVERIFY(!session.updateCombat(0, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(session.state()->nowMs, qint64(0));

    QVERIFY2(session.updateActors(input, 0, &error), qPrintable(error));
    QVERIFY(!session.updateActors(input, 0, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!session.updateCombat(30, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(session.state()->nowMs, qint64(0));
    QVERIFY2(session.updateCombat(0, &error), qPrintable(error));
    QVERIFY(!session.updateActors(input, 0, &error));
    QVERIFY(!error.isEmpty());

    QVERIFY2(runD02Step(session, levels, input, 30, &error), qPrintable(error));
    QCOMPARE(session.state()->nowMs, qint64(30));
}

void GameSessionTest::moonMovementUsesFixedStepAndHorizontalFacing() {
    GameSession session;
    LevelController levels;
    QString error;
    QVERIFY2(startD02Minimal(session, levels, &error), qPrintable(error));

    InputFrame diagonal;
    diagonal.heldActions.insert(InputAction::MoveRight);
    diagonal.heldActions.insert(InputAction::MoveDown);
    QVERIFY2(runD02Step(session, levels, diagonal, 0, &error), qPrintable(error));
    QCOMPARE(session.state()->player.pose.worldPosition, QPointF(1608.0, 1208.0));
    QVERIFY(session.state()->player.pose.faceRight);

    InputFrame left;
    left.heldActions.insert(InputAction::MoveLeft);
    QVERIFY2(runD02Step(session, levels, left, 30, &error), qPrintable(error));
    QCOMPARE(session.state()->player.pose.worldPosition, QPointF(1600.0, 1208.0));
    QVERIFY(!session.state()->player.pose.faceRight);

    InputFrame up;
    up.heldActions.insert(InputAction::MoveUp);
    QVERIFY2(runD02Step(session, levels, up, 60, &error), qPrintable(error));
    QCOMPARE(session.state()->player.pose.worldPosition, QPointF(1600.0, 1200.0));
    QVERIFY(!session.state()->player.pose.faceRight);
}

void GameSessionTest::movementClampsAtMapBoundsAndBlocksObstacles() {
    GameSession boundarySession;
    LevelController boundaryLevels;
    QString error;
    const LevelDefinition *boundaryDefinition = boundaryLevels.definition(LevelId::IcefieldMinimal);
    QVERIFY(boundaryDefinition);
    LevelDefinition emptyBattle = *boundaryDefinition;
    emptyBattle.obstacles.clear();
    emptyBattle.wave.normalEnemyCount = 0;
    SessionOptions boundaryOptions;
    QVERIFY2(boundarySession.initialize(boundaryOptions, emptyBattle, 0, &error), qPrintable(error));
    QVERIFY2(boundarySession.applyStage(StageCommand{}, 0, &error), qPrintable(error));
    InputFrame right;
    right.heldActions.insert(InputAction::MoveRight);
    for (qint64 step = 0; step < 190; ++step) {
        QVERIFY2(runD02Step(boundarySession, boundaryLevels, right, step * 30, &error), qPrintable(error));
    }
    QCOMPARE(boundarySession.state()->player.pose.worldPosition.x(), 3082.0);

    LevelController obstacleLevels;
    const LevelDefinition *official = obstacleLevels.definition(LevelId::IcefieldMinimal);
    QVERIFY(official);
    LevelDefinition obstacleLevel = *official;
    obstacleLevel.obstacles.clear();
    obstacleLevel.obstacles.push_back(
        {ObstacleKind::IceWall, QPointF(1700.0, 1200.0), QSizeF(88.0, 88.0), true, false, 9999});

    GameSession obstacleSession;
    SessionOptions options;
    StageCommand command;
    command.enemies.push_back({EnemyKind::Miner, EnemyTier::Normal, QPointF(1800.0, 1200.0)});
    QVERIFY2(obstacleSession.initialize(options, obstacleLevel, 0, &error), qPrintable(error));
    QVERIFY2(obstacleSession.applyStage(command, 0, &error), qPrintable(error));
    for (qint64 step = 0; step < 4; ++step) {
        QVERIFY2(runD02Step(obstacleSession, obstacleLevels, right, step * 30, &error), qPrintable(error));
    }
    QCOMPARE(obstacleSession.state()->player.pose.worldPosition, QPointF(1624.0, 1200.0));
}

void GameSessionTest::moonAttackConsumesPressReleaseEdgesAndDamagesOnce() {
    GameSession session;
    LevelController levels;
    QString error;
    QVERIFY2(startD02Minimal(session, levels, &error), qPrintable(error));
    const QPointF target = enemyLogicalPosition(*session.state());
    const QPointF worldTarget = target + session.state()->camera.worldTopLeft;

    InputFrame press;
    press.heldActions.insert(InputAction::Attack);
    press.events.push_back(attackEvent(InputEventKind::Pressed, 1, target, true));
    QVERIFY2(runD02Step(session, levels, press, 0, &error), qPrintable(error));
    QVERIFY(session.state()->player.charging);
    QCOMPARE(static_cast<int>(session.state()->effects.front().kind), static_cast<int>(EffectKind::MoonCharge));
    QCOMPARE(session.state()->effects.front().worldPosition, worldTarget);

    for (qint64 nowMs = 30; nowMs < 1020; nowMs += 30) {
        InputFrame held;
        held.heldActions.insert(InputAction::Attack);
        QVERIFY2(runD02Step(session, levels, held, nowMs, &error), qPrintable(error));
    }
    InputFrame releaseOutside;
    releaseOutside.events.push_back(attackEvent(InputEventKind::Released, 2, QPointF(-10.0, -10.0), false));
    QVERIFY2(runD02Step(session, levels, releaseOutside, 1020, &error), qPrintable(error));
    QCOMPARE(session.state()->enemies.front().hp, 1);
    QVERIFY(session.state()->enemies.front().alive);
    QCOMPARE(session.state()->player.energy, 147.0F);
    QVERIFY(!session.state()->player.charging);
    QCOMPARE(static_cast<int>(session.state()->effects.front().kind), static_cast<int>(EffectKind::MoonRain));
    QCOMPARE(session.state()->effects.front().worldPosition, worldTarget);
    QVERIFY(std::abs(session.state()->effects.front().radius - 67.32) < 0.01);

    QVERIFY2(runD02Step(session, levels, InputFrame{}, 1050, &error), qPrintable(error));
    QCOMPARE(session.state()->enemies.front().hp, 1);

    InputFrame secondPress;
    secondPress.heldActions.insert(InputAction::Attack);
    secondPress.events.push_back(attackEvent(InputEventKind::Pressed, 3, enemyLogicalPosition(*session.state()), true));
    QVERIFY2(runD02Step(session, levels, secondPress, 1080, &error), qPrintable(error));
    for (qint64 nowMs = 1110; nowMs < 1590; nowMs += 30) {
        InputFrame held;
        held.heldActions.insert(InputAction::Attack);
        QVERIFY2(runD02Step(session, levels, held, nowMs, &error), qPrintable(error));
    }
    InputFrame secondRelease;
    secondRelease.events.push_back(attackEvent(InputEventKind::Released, 4, target, true));
    QVERIFY2(runD02Step(session, levels, secondRelease, 1590, &error), qPrintable(error));
    QCOMPARE(session.state()->enemies.front().hp, 0);
    QVERIFY(!session.state()->enemies.front().alive);
    QCOMPARE(static_cast<int>(session.state()->enemies.front().pose.action), static_cast<int>(ActorAction::Dead));
    QCOMPARE(session.state()->player.energy, 145.0F);
    QCOMPARE(static_cast<int>(session.result().outcome), static_cast<int>(GameOutcome::None));
}

void GameSessionTest::moonRainHonorsOriginalFullChargeCaps() {
    GameSession session;
    LevelController levels;
    QString error;
    QVERIFY2(startD02Minimal(session, levels, &error), qPrintable(error));

    InputFrame press;
    press.heldActions.insert(InputAction::Attack);
    press.events.push_back(attackEvent(InputEventKind::Pressed, 1, enemyLogicalPosition(*session.state()), true));
    QVERIFY2(runD02Step(session, levels, press, 0, &error), qPrintable(error));
    for (qint64 nowMs = 30; nowMs < 2520; nowMs += 30) {
        InputFrame held;
        held.heldActions.insert(InputAction::Attack);
        QVERIFY2(runD02Step(session, levels, held, nowMs, &error), qPrintable(error));
    }
    InputFrame release;
    release.events.push_back(attackEvent(InputEventKind::Released, 2, QPointF(-1.0, -1.0), false));
    QVERIFY2(runD02Step(session, levels, release, 2520, &error), qPrintable(error));
    QCOMPARE(session.state()->enemies.front().hp, 0);
    QVERIFY(!session.state()->enemies.front().alive);
    QCOMPARE(session.state()->player.energy, 145.0F);
    QCOMPARE(static_cast<int>(session.state()->effects.front().kind), static_cast<int>(EffectKind::MoonRain));
    QCOMPARE(session.state()->effects.front().radius, 165.0);

    QVERIFY2(runD02Step(session, levels, InputFrame{}, 3390, &error), qPrintable(error));
    QCOMPARE(session.state()->enemies.front().hp, 0);
    QCOMPARE(session.state()->effects.size(), std::size_t(1));
    QVERIFY2(runD02Step(session, levels, InputFrame{}, 3420, &error), qPrintable(error));
    QVERIFY(session.state()->effects.empty());
    QCOMPARE(static_cast<int>(session.result().outcome), static_cast<int>(GameOutcome::None));
}

void GameSessionTest::moonAttackMissesAndFocusLossCancelsCharge() {
    GameSession missSession;
    LevelController missLevels;
    QString error;
    QVERIFY2(startD02Minimal(missSession, missLevels, &error), qPrintable(error));

    InputFrame completeClick;
    completeClick.events.push_back(attackEvent(InputEventKind::Pressed, 1, QPointF(0.0, 0.0), true));
    completeClick.events.push_back(
        attackEvent(InputEventKind::Released, 2, enemyLogicalPosition(*missSession.state()), true));
    QVERIFY2(runD02Step(missSession, missLevels, completeClick, 0, &error), qPrintable(error));
    QCOMPARE(missSession.state()->enemies.front().hp, 5);
    QVERIFY(missSession.state()->enemies.front().alive);
    QCOMPARE(missSession.state()->player.energy, 148.0F);
    QVERIFY(!missSession.state()->player.charging);
    QVERIFY2(runD02Step(missSession, missLevels, InputFrame{}, 30, &error), qPrintable(error));
    QCOMPARE(missSession.state()->enemies.front().hp, 5);

    GameSession focusSession;
    LevelController focusLevels;
    QVERIFY2(startD02Minimal(focusSession, focusLevels, &error), qPrintable(error));
    InputFrame press;
    press.heldActions.insert(InputAction::Attack);
    press.events.push_back(attackEvent(InputEventKind::Pressed, 1, enemyLogicalPosition(*focusSession.state()), true));
    QVERIFY2(runD02Step(focusSession, focusLevels, press, 0, &error), qPrintable(error));
    InputFrame focusLost;
    focusLost.events.push_back({2, InputEventKind::FocusLost, std::nullopt, false, QPointF(), false});
    QVERIFY2(runD02Step(focusSession, focusLevels, focusLost, 30, &error), qPrintable(error));
    QVERIFY(!focusSession.state()->player.charging);
    QVERIFY(focusSession.state()->effects.empty());
    QCOMPARE(focusSession.state()->player.energy, 150.0F);
    QCOMPARE(focusSession.state()->enemies.front().hp, 5);
}

void GameSessionTest::releaseThenPressInOneFramePreservesBothMoonAttacks() {
    GameSession session;
    LevelController levels;
    QString error;
    QVERIFY2(startD02Minimal(session, levels, &error), qPrintable(error));
    const QPointF target = enemyLogicalPosition(*session.state());

    InputFrame initialPress;
    initialPress.heldActions.insert(InputAction::Attack);
    initialPress.events.push_back(attackEvent(InputEventKind::Pressed, 1, target, true));
    QVERIFY2(runD02Step(session, levels, initialPress, 0, &error), qPrintable(error));

    InputFrame releaseThenPress;
    releaseThenPress.heldActions.insert(InputAction::Attack);
    releaseThenPress.events.push_back(attackEvent(InputEventKind::Released, 2, target, true));
    releaseThenPress.events.push_back(attackEvent(InputEventKind::Pressed, 3, target, true));
    QVERIFY2(runD02Step(session, levels, releaseThenPress, 600, &error), qPrintable(error));

    QCOMPARE(session.state()->enemies.front().hp, 3);
    QCOMPARE(session.state()->player.energy, 148.0F);
    QVERIFY(session.state()->player.charging);
    QCOMPARE(session.state()->player.chargeStartedAtMs.value(), qint64(600));
    QCOMPARE(session.state()->effects.size(), std::size_t(2));
    const auto rain = std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                                   [](const EffectView &effect) { return effect.kind == EffectKind::MoonRain; });
    const auto charge = std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                                     [](const EffectView &effect) { return effect.kind == EffectKind::MoonCharge; });
    QVERIFY(rain != session.state()->effects.cend());
    QVERIFY(charge != session.state()->effects.cend());
    QCOMPARE(rain->radius, 39.6);

    InputFrame continueCharge;
    continueCharge.heldActions.insert(InputAction::Attack);
    QVERIFY2(runD02Step(session, levels, continueCharge, 630, &error), qPrintable(error));
    QCOMPARE(session.state()->enemies.front().hp, 3);
    QVERIFY(session.state()->player.charging);
}

void GameSessionTest::zeroRadiusMoonRainDoesNotHitButShortCrossStepClickDoes() {
    GameSession sameStepSession;
    LevelController sameStepLevels;
    QString error;
    QVERIFY2(startD02Minimal(sameStepSession, sameStepLevels, &error), qPrintable(error));
    const QPointF sameStepTarget = enemyLogicalPosition(*sameStepSession.state());
    InputFrame sameStepClick;
    sameStepClick.events.push_back(attackEvent(InputEventKind::Pressed, 1, sameStepTarget, true));
    sameStepClick.events.push_back(attackEvent(InputEventKind::Released, 2, sameStepTarget, true));
    QVERIFY2(runD02Step(sameStepSession, sameStepLevels, sameStepClick, 0, &error), qPrintable(error));
    QCOMPARE(sameStepSession.state()->enemies.front().hp, 5);
    QCOMPARE(sameStepSession.state()->player.energy, 148.0F);
    QCOMPARE(sameStepSession.state()->effects.size(), std::size_t(1));
    QCOMPARE(static_cast<int>(sameStepSession.state()->effects.front().kind), static_cast<int>(EffectKind::MoonRain));
    QCOMPARE(sameStepSession.state()->effects.front().radius, 0.0);
    QVERIFY2(runD02Step(sameStepSession, sameStepLevels, InputFrame{}, 30, &error), qPrintable(error));
    QCOMPARE(sameStepSession.state()->enemies.front().hp, 5);

    GameSession splitStepSession;
    LevelController splitStepLevels;
    QVERIFY2(startD02Minimal(splitStepSession, splitStepLevels, &error), qPrintable(error));
    const QPointF splitStepTarget = enemyLogicalPosition(*splitStepSession.state());
    InputFrame press;
    press.heldActions.insert(InputAction::Attack);
    press.events.push_back(attackEvent(InputEventKind::Pressed, 1, splitStepTarget, true));
    QVERIFY2(runD02Step(splitStepSession, splitStepLevels, press, 0, &error), qPrintable(error));

    InputFrame release;
    release.events.push_back(attackEvent(InputEventKind::Released, 2, splitStepTarget, true));
    QVERIFY2(runD02Step(splitStepSession, splitStepLevels, release, 30, &error), qPrintable(error));
    QCOMPARE(splitStepSession.state()->enemies.front().hp, 3);
    QCOMPARE(splitStepSession.state()->player.energy, 148.0F);
    QVERIFY(std::abs(splitStepSession.state()->effects.front().radius - 1.98) < 0.001);
}

void GameSessionTest::moonMagicCageUsesOriginalIntegerMovementAndAttackDelay() {
    const LevelDefinition level = combatLevel(1, 0, false);
    const auto hitWithSeed = [&level](GameSession &candidate, quint32 seed, QString *candidateError) {
        if (!startCharacterCombatSession(candidate, level,
                                         {{EnemyKind::Miner, EnemyTier::Normal, QPointF(1700.0, 1200.0)}},
                                         CharacterId::Moon, candidateError, seed)) {
            return false;
        }
        InputFrame attackPress;
        attackPress.heldActions.insert(InputAction::Attack);
        attackPress.events.push_back(
            attackEvent(InputEventKind::Pressed, 1, enemyLogicalPosition(*candidate.state()), true));
        if (!runSessionStep(candidate, attackPress, 0, candidateError)) {
            return false;
        }
        InputFrame attackRelease;
        attackRelease.events.push_back(
            attackEvent(InputEventKind::Released, 2, enemyLogicalPosition(*candidate.state()), true));
        return runSessionStep(candidate, attackRelease, 30, candidateError);
    };

    quint32 cageSeed = 0;
    bool foundCageSeed = false;
    for (quint32 seed = 0; seed < 64 && !foundCageSeed; ++seed) {
        GameSession probe;
        QString probeError;
        QVERIFY2(hitWithSeed(probe, seed, &probeError), qPrintable(probeError));
        foundCageSeed = std::any_of(probe.state()->effects.cbegin(), probe.state()->effects.cend(),
                                    [](const EffectView &effect) { return effect.kind == EffectKind::MoonCage; });
        cageSeed = seed;
    }
    QVERIFY2(foundCageSeed, "The fixed seed range did not trigger the Moon Cage passive.");

    GameSession session;
    QString error;
    QVERIFY2(hitWithSeed(session, cageSeed, &error), qPrintable(error));

    const auto cageAtStart = std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                                          [](const EffectView &effect) { return effect.kind == EffectKind::MoonCage; });
    QVERIFY(cageAtStart != session.state()->effects.cend());
    QCOMPARE(cageAtStart->phase, EffectPhase::Active);
    QCOMPARE(cageAtStart->startedAtMs, qint64(30));
    QCOMPARE(cageAtStart->endsAtMs, qint64(5030));

    GameState *state = const_cast<GameState *>(session.state());
    state->player.pose.worldPosition = QPointF(1600.0, 1200.0);
    state->enemies.front().pose.worldPosition = QPointF(1700.0, 1200.0);
    const QPointF beforeSlowedMove = state->enemies.front().pose.worldPosition;
    QVERIFY2(runSessionStep(session, InputFrame{}, 60, &error), qPrintable(error));
    const QPointF slowedDelta = state->enemies.front().pose.worldPosition - beforeSlowedMove;
    QCOMPARE(std::hypot(slowedDelta.x(), slowedDelta.y()), 1.0);

    for (qint64 nowMs = 90; nowMs <= 1200; nowMs += 30) {
        state->enemies.front().pose.worldPosition = QPointF(1700.0, 1200.0);
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
        QVERIFY2(state->attacks.empty(), "Moon Cage did not double the pending miner attack interval.");
    }
    state->enemies.front().pose.worldPosition = QPointF(1700.0, 1200.0);
    QVERIFY2(runSessionStep(session, InputFrame{}, 1230, &error), qPrintable(error));
    QVERIFY(!state->attacks.empty());
    QCOMPARE(state->attacks.front().startedAtMs, qint64(1230));

    for (qint64 nowMs = 1260; nowMs <= 5000; nowMs += 30) {
        state->enemies.front().pose.worldPosition = QPointF(1700.0, 1200.0);
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
    }
    const auto cageBeforeExpiry =
        std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                     [](const EffectView &effect) { return effect.kind == EffectKind::MoonCage; });
    QVERIFY(cageBeforeExpiry != session.state()->effects.cend());
    QCOMPARE(cageBeforeExpiry->endsAtMs, qint64(5030));

    state->enemies.front().pose.worldPosition = QPointF(1700.0, 1200.0);
    const QPointF beforeNormalMove = state->enemies.front().pose.worldPosition;
    QVERIFY2(runSessionStep(session, InputFrame{}, 5030, &error), qPrintable(error));
    const QPointF normalDelta = state->enemies.front().pose.worldPosition - beforeNormalMove;
    QCOMPARE(std::hypot(normalDelta.x(), normalDelta.y()), 1.0);
    QVERIFY(std::none_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                         [](const EffectView &effect) { return effect.kind == EffectKind::MoonCage; }));
}

void GameSessionTest::moonMagicCageRestoresChaseSpeedAfterDuration() {
    const LevelDefinition level = combatLevel(0, 1, false);
    const auto hitWithSeed = [&level](GameSession &candidate, quint32 seed, QString *candidateError) {
        if (!startCharacterCombatSession(candidate, level,
                                         {{EnemyKind::SnowApe, EnemyTier::Elite, QPointF(1850.0, 1200.0)}},
                                         CharacterId::Moon, candidateError, seed)) {
            return false;
        }
        InputFrame attackPress;
        attackPress.heldActions.insert(InputAction::Attack);
        attackPress.events.push_back(
            attackEvent(InputEventKind::Pressed, 1, enemyLogicalPosition(*candidate.state()), true));
        if (!runSessionStep(candidate, attackPress, 0, candidateError)) {
            return false;
        }
        InputFrame attackRelease;
        attackRelease.events.push_back(
            attackEvent(InputEventKind::Released, 2, enemyLogicalPosition(*candidate.state()), true));
        return runSessionStep(candidate, attackRelease, 30, candidateError);
    };

    quint32 cageSeed = 0;
    bool foundCageSeed = false;
    for (quint32 seed = 0; seed < 64 && !foundCageSeed; ++seed) {
        GameSession probe;
        QString probeError;
        QVERIFY2(hitWithSeed(probe, seed, &probeError), qPrintable(probeError));
        foundCageSeed = std::any_of(probe.state()->effects.cbegin(), probe.state()->effects.cend(),
                                    [](const EffectView &effect) { return effect.kind == EffectKind::MoonCage; });
        cageSeed = seed;
    }
    QVERIFY2(foundCageSeed, "The fixed seed range did not trigger the Moon Cage passive on a Snow Ape.");

    GameSession session;
    QString error;
    QVERIFY2(hitWithSeed(session, cageSeed, &error), qPrintable(error));
    QVERIFY(std::any_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                        [](const EffectView &effect) { return effect.kind == EffectKind::MoonCage; }));

    GameState *state = const_cast<GameState *>(session.state());
    state->player.pose.worldPosition = QPointF(1600.0, 1200.0);
    state->enemies.front().pose.worldPosition = QPointF(1850.0, 1200.0);
    const QPointF beforeSlowedChase = state->enemies.front().pose.worldPosition;
    QVERIFY2(runSessionStep(session, InputFrame{}, 60, &error), qPrintable(error));
    QPointF slowedDelta = state->enemies.front().pose.worldPosition - beforeSlowedChase;
    QCOMPARE(std::hypot(slowedDelta.x(), slowedDelta.y()), 2.0);

    for (qint64 nowMs = 90; nowMs <= 5000; nowMs += 30) {
        state->player.pose.worldPosition = QPointF(1500.0, 1200.0);
        state->enemies.front().pose.worldPosition = QPointF(1850.0, 1200.0);
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
    }
    QVERIFY(std::any_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                        [](const EffectView &effect) { return effect.kind == EffectKind::MoonCage; }));

    state->player.pose.worldPosition = QPointF(1600.0, 1200.0);
    state->enemies.front().pose.worldPosition = QPointF(1850.0, 1200.0);
    const QPointF beforeExpiryChase = state->enemies.front().pose.worldPosition;
    QVERIFY2(runSessionStep(session, InputFrame{}, 5030, &error), qPrintable(error));
    const QPointF normalDelta = state->enemies.front().pose.worldPosition - beforeExpiryChase;
    QCOMPARE(std::hypot(normalDelta.x(), normalDelta.y()), 3.0);
    QVERIFY(std::none_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                         [](const EffectView &effect) { return effect.kind == EffectKind::MoonCage; }));
}

void GameSessionTest::moonMagicCagePreservesSnowApeSpecialSlowMovement() {
    const LevelDefinition level = combatLevel(0, 1, false);
    const auto hitWithSeed = [&level](GameSession &candidate, quint32 seed, QString *candidateError) {
        if (!startCharacterCombatSession(candidate, level,
                                         {{EnemyKind::SnowApe, EnemyTier::Elite, QPointF(1850.0, 1200.0)}},
                                         CharacterId::Moon, candidateError, seed)) {
            return false;
        }
        InputFrame attackPress;
        attackPress.heldActions.insert(InputAction::Attack);
        attackPress.events.push_back(
            attackEvent(InputEventKind::Pressed, 1, enemyLogicalPosition(*candidate.state()), true));
        if (!runSessionStep(candidate, attackPress, 0, candidateError)) {
            return false;
        }
        InputFrame attackRelease;
        attackRelease.events.push_back(
            attackEvent(InputEventKind::Released, 2, enemyLogicalPosition(*candidate.state()), true));
        return runSessionStep(candidate, attackRelease, 30, candidateError);
    };

    quint32 cageSeed = 0;
    bool foundCageSeed = false;
    for (quint32 seed = 0; seed < 64 && !foundCageSeed; ++seed) {
        GameSession probe;
        QString probeError;
        QVERIFY2(hitWithSeed(probe, seed, &probeError), qPrintable(probeError));
        foundCageSeed = std::any_of(probe.state()->effects.cbegin(), probe.state()->effects.cend(),
                                    [](const EffectView &effect) { return effect.kind == EffectKind::MoonCage; });
        cageSeed = seed;
    }
    QVERIFY2(foundCageSeed, "The fixed seed range did not trigger the Moon Cage passive on a Snow Ape.");

    GameSession session;
    QString error;
    QVERIFY2(hitWithSeed(session, cageSeed, &error), qPrintable(error));
    GameState *state = const_cast<GameState *>(session.state());
    QVERIFY(std::any_of(state->effects.cbegin(), state->effects.cend(),
                        [](const EffectView &effect) { return effect.kind == EffectKind::MoonCage; }));
    state->player.hp = state->player.maxHp;
    state->player.pose.worldPosition = state->enemies.front().pose.worldPosition - QPointF(100.0, 0.0);

    qint64 nowMs = 60;
    bool sawWindup = false;
    bool sawSlam = false;
    bool returnedToIdle = false;
    for (; nowMs <= 4000; nowMs += 30) {
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
        sawWindup = sawWindup || state->enemies.front().pose.action == ActorAction::AttackWindup;
        sawSlam = sawSlam || state->enemies.front().pose.action == ActorAction::Slam;
        if (sawSlam && state->enemies.front().pose.action == ActorAction::Idle) {
            returnedToIdle = true;
            break;
        }
    }
    QVERIFY2(sawWindup && returnedToIdle, "The fixed-time Snow Ape attack did not complete before the cage expired.");

    EnemyState &ape = state->enemies.front();
    state->player.pose.worldPosition = ape.pose.worldPosition - QPointF(100.0, 0.0);
    const QPointF beforeNormalSlowStep = ape.pose.worldPosition;
    nowMs += 30;
    QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
    QCOMPARE(std::hypot(ape.pose.worldPosition.x() - beforeNormalSlowStep.x(),
                        ape.pose.worldPosition.y() - beforeNormalSlowStep.y()),
             0.55);

    ape.breakStateActive = true;
    const QPointF beforeBrokenSlowStep = ape.pose.worldPosition;
    nowMs += 30;
    QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
    QCOMPARE(std::hypot(ape.pose.worldPosition.x() - beforeBrokenSlowStep.x(),
                        ape.pose.worldPosition.y() - beforeBrokenSlowStep.y()),
             0.75);
}

void GameSessionTest::allCharactersSupportLogicalUpdates() {
    QString error;
    for (CharacterId character : {CharacterId::Moon, CharacterId::Sun, CharacterId::Love}) {
        GameSession session;
        LevelController levels;
        QVERIFY2(startD02Minimal(session, levels, &error, character), qPrintable(error));
        QVERIFY2(runD02Step(session, levels, InputFrame{}, 0, &error), qPrintable(error));
        QCOMPARE(session.state()->player.character, character);
        QCOMPARE(session.state()->nowMs, qint64(0));
    }
}

void GameSessionTest::sunUltimateSlashAndCooldownUseOriginalTiming() {
    LevelDefinition level = combatLevel(1, 0, false);
    GameSession session;
    QString error;
    QVERIFY2(startCharacterCombatSession(session, level,
                                         {{EnemyKind::Miner, EnemyTier::Normal, QPointF(1700.0, 1200.0)}},
                                         CharacterId::Sun, &error, 19),
             qPrintable(error));

    InputFrame ultimate;
    ultimate.heldActions.insert(InputAction::Ultimate);
    ultimate.events.push_back(actionEvent(InputAction::Ultimate, InputEventKind::Pressed, 1));
    QVERIFY2(runSessionStep(session, ultimate, 0, &error), qPrintable(error));
    QVERIFY(session.state()->player.ultimateActive);
    QCOMPARE(session.state()->player.ultimateEndsAtMs.value(), qint64(10000));
    QCOMPARE(session.state()->player.ultimateReadyAtMs, qint64(30000));

    InputFrame press;
    press.heldActions.insert(InputAction::Attack);
    press.events.push_back(attackEvent(InputEventKind::Pressed, 2, enemyLogicalPosition(*session.state()), true));
    QVERIFY2(runSessionStep(session, press, 30, &error), qPrintable(error));
    QCOMPARE(session.state()->player.energy, 95.0F);
    QCOMPARE(session.state()->player.attackReadyAtMs, qint64(530));
    QVERIFY(std::any_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                        [](const EffectView &effect) { return effect.kind == EffectKind::SunSlash; }));

    InputFrame release;
    release.events.push_back(attackEvent(InputEventKind::Released, 3, QPointF(), false));
    QVERIFY2(runSessionStep(session, release, 60, &error), qPrintable(error));
    InputFrame cooldownPress;
    cooldownPress.heldActions.insert(InputAction::Attack);
    cooldownPress.events.push_back(
        attackEvent(InputEventKind::Pressed, 4, enemyLogicalPosition(*session.state()), true));
    QVERIFY2(runSessionStep(session, cooldownPress, 90, &error), qPrintable(error));
    QCOMPARE(session.state()->player.energy, 95.0F);
    QCOMPARE(std::count_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                           [](const EffectView &effect) { return effect.kind == EffectKind::SunSlash; }),
             std::ptrdiff_t(1));
}

void GameSessionTest::sunSlashFollowsPlayerWithoutRepeatingDamage() {
    const LevelDefinition level = combatLevel(0, 1, false);
    GameSession session;
    QString error;
    QVERIFY2(startCharacterCombatSession(session, level,
                                         {{EnemyKind::SnowApe, EnemyTier::Elite, QPointF(1710.0, 1200.0)}},
                                         CharacterId::Sun, &error, 43),
             qPrintable(error));

    InputFrame press;
    press.events.push_back(attackEvent(InputEventKind::Pressed, 1, enemyLogicalPosition(*session.state()), true));
    QVERIFY2(runSessionStep(session, press, 30, &error), qPrintable(error));
    const auto slashAtStart =
        std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                     [](const EffectView &effect) { return effect.kind == EffectKind::SunSlash; });
    QVERIFY(slashAtStart != session.state()->effects.cend());
    const EffectView slashSnapshot = *slashAtStart;
    const int hpAfterHit = session.state()->enemies.front().hp;
    QVERIFY(hpAfterHit < session.state()->enemies.front().maxHp);

    const QPointF playerBeforeMove = session.state()->player.pose.worldPosition;
    InputFrame move;
    move.heldActions.insert(InputAction::MoveRight);
    QVERIFY2(runSessionStep(session, move, 60, &error), qPrintable(error));
    const auto slashAfterMove =
        std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                     [](const EffectView &effect) { return effect.kind == EffectKind::SunSlash; });
    QVERIFY(slashAfterMove != session.state()->effects.cend());
    QVERIFY(session.state()->player.pose.worldPosition.x() > playerBeforeMove.x());
    QCOMPARE(slashAfterMove->worldPosition,
             session.state()->player.pose.worldPosition + slashSnapshot.direction * 32.0);
    QCOMPARE(slashAfterMove->direction, slashSnapshot.direction);
    QCOMPARE(slashAfterMove->endsAtMs, slashSnapshot.endsAtMs);
    QCOMPARE(session.state()->enemies.front().hp, hpAfterHit);
    QCOMPARE(session.result().outcome, GameOutcome::None);
}

void GameSessionTest::sunSlashUsesPostMovementOriginAtRangeBoundary() {
    const LevelDefinition level = combatLevel(0, 1, false);
    GameSession session;
    QString error;
    QVERIFY2(startCharacterCombatSession(session, level,
                                         {{EnemyKind::SnowApe, EnemyTier::Elite, QPointF(1800.0, 1200.0)}},
                                         CharacterId::Sun, &error, 47),
             qPrintable(error));

    GameState *state = const_cast<GameState *>(session.state());
    const qreal playerMaxX = level.playableBounds.right() - 34.0;
    const QPointF playerBeforeMove(playerMaxX - 4.0, 1200.0);
    state->player.pose.worldPosition = playerBeforeMove;
    state->camera.worldTopLeft = QPointF(level.worldBounds.right() - state->camera.logicalSize.width(), 900.0);
    EnemyState &ape = state->enemies.front();
    const int hpBefore = ape.hp;
    ape.alive = false;

    const QPointF targetWorld = playerBeforeMove - QPointF(200.0, 0.0);
    InputFrame moveAndAttack;
    moveAndAttack.heldActions.insert(InputAction::MoveRight);
    moveAndAttack.events.push_back(
        attackEvent(InputEventKind::Pressed, 1, targetWorld - state->camera.worldTopLeft, true));
    QVERIFY2(session.updateActors(moveAndAttack, 30, &error), qPrintable(error));
    QCOMPARE(state->player.pose.worldPosition.x(), playerMaxX);
    QVERIFY(state->player.pose.worldPosition.x() > playerBeforeMove.x());

    const auto slash = std::find_if(state->effects.cbegin(), state->effects.cend(),
                                    [](const EffectView &effect) { return effect.kind == EffectKind::SunSlash; });
    QVERIFY(slash != state->effects.cend());
    QCOMPARE(slash->worldPosition, state->player.pose.worldPosition + slash->direction * 32.0);

    ape.pose.worldPosition = playerBeforeMove - QPointF(140.0, 0.0);
    ape.hp = ape.maxHp;
    ape.alive = true;
    QVERIFY2(session.updateCombat(30, &error), qPrintable(error));
    QCOMPARE(ape.hp, hpBefore);
}

void GameSessionTest::sunUltimateRequiresFiveEnergyForSwordQi() {
    const LevelDefinition level = combatLevel(0, 0, false);
    GameSession session;
    QString error;
    QVERIFY2(startCharacterCombatSession(session, level, {}, CharacterId::Sun, &error, 17), qPrintable(error));

    InputFrame ultimate;
    ultimate.events.push_back(actionEvent(InputAction::Ultimate, InputEventKind::Pressed, 1));
    QVERIFY2(runSessionStep(session, ultimate, 0, &error), qPrintable(error));
    GameState *state = const_cast<GameState *>(session.state());
    state->player.energy = 4.0F;

    InputFrame attack;
    attack.events.push_back(attackEvent(InputEventKind::Pressed, 2, QPointF(700.0, 300.0), true));
    QVERIFY2(runSessionStep(session, attack, 30, &error), qPrintable(error));
    QCOMPARE(session.state()->player.energy, 4.0F);
    QCOMPARE(session.state()->player.attackReadyAtMs, qint64(0));
    QVERIFY(std::none_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                         [](const EffectView &effect) { return effect.kind == EffectKind::SunSlash; }));
    QVERIFY(std::none_of(session.state()->attacks.cbegin(), session.state()->attacks.cend(),
                         [](const AttackView &attackView) { return attackView.kind == AttackKind::SunSwordQi; }));
}

void GameSessionTest::loveUltimateFiresPairedBulletsAndTracksDuration() {
    const LevelDefinition level = combatLevel(1, 0, false);
    GameSession session;
    QString error;
    QVERIFY2(startCharacterCombatSession(session, level,
                                         {{EnemyKind::Miner, EnemyTier::Normal, QPointF(2200.0, 1200.0)}},
                                         CharacterId::Love, &error, 23),
             qPrintable(error));
    const QPointF target = enemyLogicalPosition(*session.state());
    InputFrame basic;
    basic.heldActions.insert(InputAction::Attack);
    basic.events.push_back(attackEvent(InputEventKind::Pressed, 1, target, true));
    QVERIFY2(runSessionStep(session, basic, 0, &error), qPrintable(error));
    QCOMPARE(session.state()->player.energy, 249.0F);
    QCOMPARE(std::count_if(session.state()->attacks.cbegin(), session.state()->attacks.cend(),
                           [](const AttackView &attack) { return attack.kind == AttackKind::LoveBullet; }),
             std::ptrdiff_t(1));

    InputFrame release;
    release.events.push_back(attackEvent(InputEventKind::Released, 2, QPointF(), false));
    QVERIFY2(runSessionStep(session, release, 30, &error), qPrintable(error));
    InputFrame ultimate;
    ultimate.heldActions.insert(InputAction::Ultimate);
    ultimate.events.push_back(actionEvent(InputAction::Ultimate, InputEventKind::Pressed, 3));
    QVERIFY2(runSessionStep(session, ultimate, 60, &error), qPrintable(error));
    QVERIFY(session.state()->player.ultimateActive);
    QCOMPARE(session.state()->player.ultimateEndsAtMs.value(), qint64(10060));
    QVERIFY(std::any_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                        [](const EffectView &effect) { return effect.kind == EffectKind::LoveRecover; }));

    InputFrame ultimateShot;
    ultimateShot.heldActions.insert(InputAction::Attack);
    ultimateShot.events.push_back(attackEvent(InputEventKind::Pressed, 4, target, true));
    QVERIFY2(runSessionStep(session, ultimateShot, 90, &error), qPrintable(error));
    QCOMPARE(session.state()->player.energy, 247.0F);
    QCOMPARE(std::count_if(session.state()->attacks.cbegin(), session.state()->attacks.cend(),
                           [](const AttackView &attack) { return attack.kind == AttackKind::LoveBullet; }),
             std::ptrdiff_t(1));
    QCOMPARE(std::count_if(session.state()->attacks.cbegin(), session.state()->attacks.cend(),
                           [](const AttackView &attack) { return attack.kind == AttackKind::LoveUltimateBullet; }),
             std::ptrdiff_t(2));
}

void GameSessionTest::sunUltimateSwordQiHitsAndMissesAtFixedTimes() {
    const LevelDefinition level = combatLevel(1, 0, false);
    QString error;
    const auto runScenario = [&level, &error](bool aimAtEnemy) {
        GameSession session;
        if (!startCharacterCombatSession(session, level,
                                         {{EnemyKind::Miner, EnemyTier::Normal, QPointF(1940.0, 1200.0)}},
                                         CharacterId::Sun, &error, 67)) {
            return std::pair<GameSession, bool>(std::move(session), false);
        }
        InputFrame ultimate;
        ultimate.events.push_back(actionEvent(InputAction::Ultimate, InputEventKind::Pressed, 1));
        if (!runSessionStep(session, ultimate, 0, &error)) {
            return std::pair<GameSession, bool>(std::move(session), false);
        }
        InputFrame attack;
        const QPointF aim = aimAtEnemy ? enemyLogicalPosition(*session.state()) : QPointF(100.0, 300.0);
        attack.events.push_back(attackEvent(InputEventKind::Pressed, 2, aim, true));
        if (!runSessionStep(session, attack, 30, &error)) {
            return std::pair<GameSession, bool>(std::move(session), false);
        }
        return std::pair<GameSession, bool>(std::move(session), true);
    };

    auto hitScenario = runScenario(true);
    QVERIFY2(hitScenario.second, qPrintable(error));
    GameSession &hitSession = hitScenario.first;
    QCOMPARE(hitSession.state()->player.energy, 95.0F);
    QVERIFY(std::any_of(hitSession.state()->attacks.cbegin(), hitSession.state()->attacks.cend(),
                        [](const AttackView &attack) { return attack.kind == AttackKind::SunSwordQi; }));
    const int hitHpBefore = hitSession.state()->enemies.front().hp;
    for (qint64 nowMs = 60; nowMs <= 900 && hitSession.state()->enemies.front().alive; nowMs += 30) {
        QVERIFY2(runSessionStep(hitSession, InputFrame{}, nowMs, &error), qPrintable(error));
    }
    QVERIFY(hitSession.state()->enemies.front().hp < hitHpBefore);

    auto missScenario = runScenario(false);
    QVERIFY2(missScenario.second, qPrintable(error));
    GameSession &missSession = missScenario.first;
    const int missHpBefore = missSession.state()->enemies.front().hp;
    for (qint64 nowMs = 60; nowMs <= 900; nowMs += 30) {
        QVERIFY2(runSessionStep(missSession, InputFrame{}, nowMs, &error), qPrintable(error));
    }
    QCOMPARE(missSession.state()->enemies.front().hp, missHpBefore);
}

void GameSessionTest::loveUltimateRecoversHealthAtOriginalIntervals() {
    const LevelDefinition level = combatLevel(0, 0, false);
    GameSession session;
    QString error;
    QVERIFY2(startCharacterCombatSession(session, level, {}, CharacterId::Love, &error, 71), qPrintable(error));
    GameState *state = const_cast<GameState *>(session.state());
    state->player.hp = state->player.maxHp - 2;

    InputFrame ultimate;
    ultimate.events.push_back(actionEvent(InputAction::Ultimate, InputEventKind::Pressed, 1));
    QVERIFY2(runSessionStep(session, ultimate, 0, &error), qPrintable(error));
    QVERIFY(session.state()->player.ultimateActive);

    for (qint64 nowMs = 30; nowMs <= 5010; nowMs += 30) {
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
    }
    QCOMPARE(session.state()->player.hp, session.state()->player.maxHp - 1);
    for (qint64 nowMs = 5040; nowMs <= 10020; nowMs += 30) {
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
    }
    QCOMPARE(session.state()->player.hp, session.state()->player.maxHp);
    QVERIFY(!session.state()->player.ultimateActive);
    QVERIFY(std::none_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                         [](const EffectView &effect) { return effect.kind == EffectKind::LoveRecover; }));
}

void GameSessionTest::ultimateCooldownBlocksReactivationForAllCharacters() {
    const LevelDefinition level = combatLevel(0, 0, false);
    QString error;
    quint64 sequence = 1;
    for (CharacterId character : {CharacterId::Moon, CharacterId::Sun, CharacterId::Love}) {
        GameSession session;
        QVERIFY2(startCharacterCombatSession(session, level, {}, character, &error, 79), qPrintable(error));
        InputFrame press;
        press.events.push_back(actionEvent(InputAction::Ultimate, InputEventKind::Pressed, sequence++));
        QVERIFY2(runSessionStep(session, press, 0, &error), qPrintable(error));
        QVERIFY(session.state()->player.ultimateActive);
        InputFrame release;
        release.events.push_back(actionEvent(InputAction::Ultimate, InputEventKind::Released, sequence++));
        QVERIFY2(runSessionStep(session, release, 30, &error), qPrintable(error));
        for (qint64 nowMs = 60; nowMs <= 10020; nowMs += 30) {
            QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
        }
        QVERIFY(!session.state()->player.ultimateActive);
        QCOMPARE(session.state()->player.ultimateReadyAtMs, qint64(30000));
        press.events.clear();
        press.events.push_back(actionEvent(InputAction::Ultimate, InputEventKind::Pressed, sequence++));
        QVERIFY2(runSessionStep(session, press, 10050, &error), qPrintable(error));
        QVERIFY(!session.state()->player.ultimateActive);
    }
}

void GameSessionTest::sunUltimateSwordQiConsumesCriticalPassiveOnHit() {
    const LevelDefinition level = combatLevel(0, 0, true);
    GameSession session;
    QString error;
    QVERIFY2(startCharacterBossSession(session, level, QPointF(1940.0, 1200.0), CharacterId::Sun, {}, &error, 73),
             qPrintable(error));
    GameState *state = const_cast<GameState *>(session.state());
    state->player.sunCriticalHitCount = 3;

    InputFrame ultimate;
    ultimate.events.push_back(actionEvent(InputAction::Ultimate, InputEventKind::Pressed, 1));
    QVERIFY2(runSessionStep(session, ultimate, 0, &error), qPrintable(error));
    InputFrame attack;
    const EnemyState boss = findEnemy(*session.state(), EnemyKind::SnowApeKing);
    attack.events.push_back(
        attackEvent(InputEventKind::Pressed, 2, boss.pose.worldPosition - session.state()->camera.worldTopLeft, true));
    QVERIFY2(runSessionStep(session, attack, 30, &error), qPrintable(error));
    QCOMPARE(session.state()->player.energy, 95.0F);
    QCOMPARE(findEnemy(*session.state(), EnemyKind::SnowApeKing).hp, 250);

    for (qint64 nowMs = 60; nowMs <= 900 && findEnemy(*session.state(), EnemyKind::SnowApeKing).hp == 250;
         nowMs += 30) {
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
    }
    QCOMPARE(findEnemy(*session.state(), EnemyKind::SnowApeKing).hp, 240);
    QCOMPARE(session.state()->player.energy, 93.0F);
    QCOMPARE(session.state()->player.sunCriticalHitCount, 0);
}

void GameSessionTest::moonUltimateFireballHitsAtImpactAndHonorsCooldown() {
    const LevelDefinition level = combatLevel(1, 0, false);
    GameSession session;
    QString error;
    QVERIFY2(startCharacterCombatSession(session, level,
                                         {{EnemyKind::Miner, EnemyTier::Normal, QPointF(1700.0, 1200.0)}},
                                         CharacterId::Moon, &error, 29),
             qPrintable(error));
    InputFrame ultimate;
    ultimate.heldActions.insert(InputAction::Ultimate);
    ultimate.events.push_back(actionEvent(InputAction::Ultimate, InputEventKind::Pressed, 1));
    QVERIFY2(runSessionStep(session, ultimate, 0, &error), qPrintable(error));
    QVERIFY(session.state()->player.ultimateActive);

    const QPointF target = enemyLogicalPosition(*session.state());
    InputFrame press;
    press.heldActions.insert(InputAction::Attack);
    press.events.push_back(attackEvent(InputEventKind::Pressed, 2, target, true));
    QVERIFY2(runSessionStep(session, press, 30, &error), qPrintable(error));
    QCOMPARE(session.state()->player.skillReadyAtMs, qint64(530));
    QVERIFY(std::any_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                        [](const EffectView &effect) { return effect.kind == EffectKind::MoonFireball; }));

    InputFrame release;
    release.events.push_back(attackEvent(InputEventKind::Released, 3, QPointF(), false));
    QVERIFY2(runSessionStep(session, release, 60, &error), qPrintable(error));
    InputFrame cooldownPress;
    cooldownPress.heldActions.insert(InputAction::Attack);
    cooldownPress.events.push_back(attackEvent(InputEventKind::Pressed, 4, target, true));
    QVERIFY2(runSessionStep(session, cooldownPress, 90, &error), qPrintable(error));
    QCOMPARE(std::count_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                           [](const EffectView &effect) { return effect.kind == EffectKind::MoonFireball; }),
             std::ptrdiff_t(1));
    release.events.clear();
    release.events.push_back(attackEvent(InputEventKind::Released, 5, QPointF(), false));
    QVERIFY2(runSessionStep(session, release, 120, &error), qPrintable(error));

    for (qint64 nowMs = 150; nowMs <= 570; nowMs += 30) {
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
    }
    QCOMPARE(session.state()->enemies.front().hp, 0);
    QVERIFY(!session.state()->enemies.front().alive);
    QCOMPARE(static_cast<int>(session.result().outcome), static_cast<int>(GameOutcome::None));
}

void GameSessionTest::dashUsesCappedTimeEnergyAndCooldown() {
    const LevelDefinition level = combatLevel(0, 0, false);
    GameSession session;
    QString error;
    QVERIFY2(startCharacterCombatSession(session, level, {}, CharacterId::Moon, &error, 31), qPrintable(error));
    InputFrame dash;
    dash.heldActions.insert(InputAction::MoveRight);
    dash.heldActions.insert(InputAction::Dash);
    QVERIFY2(runSessionStep(session, dash, 0, &error), qPrintable(error));
    QCOMPARE(session.state()->player.pose.worldPosition, QPointF(1616.0, 1200.0));
    QVERIFY(session.state()->player.dashing);
    QCOMPARE(session.state()->player.pose.action, ActorAction::Dash);
    QCOMPARE(session.state()->player.energy, 150.0F);
    const auto afterimage =
        std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                     [](const EffectView &effect) { return effect.kind == EffectKind::DashAfterimage; });
    QVERIFY(afterimage != session.state()->effects.cend());
    QVERIFY(afterimage->actorPose.has_value());
    QCOMPARE(afterimage->actorPose->action, ActorAction::Dash);

    QVERIFY2(runSessionStep(session, dash, 30, &error), qPrintable(error));
    QCOMPARE(std::count_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                           [](const EffectView &effect) { return effect.kind == EffectKind::DashAfterimage; }),
             std::ptrdiff_t(1));
    QVERIFY2(runSessionStep(session, dash, 60, &error), qPrintable(error));
    QVERIFY(std::abs(session.state()->player.energy - 149.88F) < 0.001F);
    InputFrame released;
    released.heldActions.insert(InputAction::MoveRight);
    QVERIFY2(runSessionStep(session, released, 90, &error), qPrintable(error));
    QVERIFY(!session.state()->player.dashing);
    QCOMPARE(session.state()->player.dashReadyAtMs, qint64(1590));
    InputFrame cooldownDash = dash;
    QVERIFY2(runSessionStep(session, cooldownDash, 120, &error), qPrintable(error));
    QVERIFY(!session.state()->player.dashing);
}

void GameSessionTest::dashStopsAtOriginalMaximumDuration() {
    const LevelDefinition level = combatLevel(0, 0, false);
    GameSession session;
    QString error;
    QVERIFY2(startCharacterCombatSession(session, level, {}, CharacterId::Moon, &error, 41), qPrintable(error));
    InputFrame dash;
    dash.heldActions.insert(InputAction::MoveRight);
    dash.heldActions.insert(InputAction::Dash);
    QVERIFY2(runSessionStep(session, dash, 0, &error), qPrintable(error));
    for (qint64 nowMs = 30; nowMs < 3000; nowMs += 30) {
        QVERIFY2(runSessionStep(session, dash, nowMs, &error), qPrintable(error));
    }
    QVERIFY(session.state()->player.dashing);
    QVERIFY(std::abs(session.state()->player.energy - 144.06F) < 0.01F);
    QVERIFY2(runSessionStep(session, dash, 3000, &error), qPrintable(error));
    QVERIFY(!session.state()->player.dashing);
    QCOMPARE(session.state()->player.dashReadyAtMs, qint64(4500));
}

void GameSessionTest::loveProjectilesAreCappedAndRespectEnergyCosts() {
    const LevelDefinition emptyLevel = combatLevel(0, 0, false);
    GameSession energySession;
    QString error;
    QVERIFY2(startCharacterCombatSession(energySession, emptyLevel, {}, CharacterId::Love, &error, 43),
             qPrintable(error));

    quint64 sequence = 1;
    qint64 nowMs = 0;
    for (int shot = 0; shot < 249; ++shot, nowMs += 30) {
        InputFrame click;
        click.events.push_back(attackEvent(InputEventKind::Pressed, sequence++, QPointF(700.0, 300.0), true));
        click.events.push_back(attackEvent(InputEventKind::Released, sequence++, QPointF(), false));
        QVERIFY2(runSessionStep(energySession, click, nowMs, &error), qPrintable(error));
    }
    QCOMPARE(energySession.state()->player.energy, 1.0F);

    InputFrame ultimate;
    ultimate.heldActions.insert(InputAction::Ultimate);
    ultimate.events.push_back(actionEvent(InputAction::Ultimate, InputEventKind::Pressed, sequence++));
    QVERIFY2(runSessionStep(energySession, ultimate, nowMs, &error), qPrintable(error));
    QVERIFY(energySession.state()->player.ultimateActive);
    nowMs += 30;

    InputFrame insufficientUltimateShot;
    insufficientUltimateShot.events.push_back(actionEvent(InputAction::Ultimate, InputEventKind::Released, sequence++));
    insufficientUltimateShot.events.push_back(
        attackEvent(InputEventKind::Pressed, sequence++, QPointF(700.0, 300.0), true));
    insufficientUltimateShot.events.push_back(attackEvent(InputEventKind::Released, sequence++, QPointF(), false));
    QVERIFY2(runSessionStep(energySession, insufficientUltimateShot, nowMs, &error), qPrintable(error));
    QCOMPARE(energySession.state()->player.energy, 1.0F);

    nowMs += 30;
    for (; nowMs < 17490; nowMs += 30) {
        QVERIFY2(runSessionStep(energySession, InputFrame{}, nowMs, &error), qPrintable(error));
    }
    InputFrame lastEnergyShot;
    lastEnergyShot.events.push_back(attackEvent(InputEventKind::Pressed, sequence++, QPointF(700.0, 300.0), true));
    lastEnergyShot.events.push_back(attackEvent(InputEventKind::Released, sequence++, QPointF(), false));
    QVERIFY2(runSessionStep(energySession, lastEnergyShot, nowMs, &error), qPrintable(error));
    QCOMPARE(energySession.state()->player.energy, 0.0F);
    nowMs += 30;
    const auto bulletsBeforeEmptyShot =
        std::count_if(energySession.state()->attacks.cbegin(), energySession.state()->attacks.cend(),
                      [](const AttackView &attack) { return attack.kind == AttackKind::LoveBullet; });
    InputFrame emptyShot;
    emptyShot.events.push_back(attackEvent(InputEventKind::Pressed, sequence++, QPointF(700.0, 300.0), true));
    emptyShot.events.push_back(attackEvent(InputEventKind::Released, sequence++, QPointF(), false));
    QVERIFY2(runSessionStep(energySession, emptyShot, nowMs, &error), qPrintable(error));
    QCOMPARE(energySession.state()->player.energy, 0.0F);
    QCOMPARE(std::count_if(energySession.state()->attacks.cbegin(), energySession.state()->attacks.cend(),
                           [](const AttackView &attack) { return attack.kind == AttackKind::LoveBullet; }),
             bulletsBeforeEmptyShot);

    GameSession cappedSession;
    QVERIFY2(startCharacterCombatSession(cappedSession, emptyLevel, {}, CharacterId::Love, &error, 47),
             qPrintable(error));
    InputFrame capUltimate;
    capUltimate.heldActions.insert(InputAction::Ultimate);
    capUltimate.events.push_back(actionEvent(InputAction::Ultimate, InputEventKind::Pressed, 1));
    QVERIFY2(runSessionStep(cappedSession, capUltimate, 0, &error), qPrintable(error));
    sequence = 2;
    for (qint64 step = 1; step <= 65; ++step) {
        InputFrame click;
        click.events.push_back(attackEvent(InputEventKind::Pressed, sequence++, QPointF(700.0, 300.0), true));
        click.events.push_back(attackEvent(InputEventKind::Released, sequence++, QPointF(), false));
        QVERIFY2(runSessionStep(cappedSession, click, step * 30, &error), qPrintable(error));
    }
    QCOMPARE(std::count_if(cappedSession.state()->attacks.cbegin(), cappedSession.state()->attacks.cend(),
                           [](const AttackView &attack) { return attack.kind == AttackKind::LoveUltimateBullet; }),
             std::ptrdiff_t(128));
}

void GameSessionTest::playerArmorRegeneratesAfterOriginalDelayAndInterval() {
    const LevelDefinition level = combatLevel(1, 0, false);
    GameSession session;
    QString error;
    QVERIFY2(startCharacterCombatSession(session, level,
                                         {{EnemyKind::Miner, EnemyTier::Normal, QPointF(1800.0, 1200.0)}},
                                         CharacterId::Moon, &error, 53),
             qPrintable(error));

    qint64 damagedAtMs = -1;
    for (qint64 nowMs = 0; nowMs <= 30000; nowMs += 30) {
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
        if (session.state()->player.armor < session.state()->player.maxArmor) {
            damagedAtMs = nowMs;
            break;
        }
    }
    QVERIFY(damagedAtMs >= 0);
    const int armorAfterHit = session.state()->player.armor;

    // Freeze the attacking actor after recording a real projectile hit so only the player's
    // fixed-time armor recovery is under test.
    GameState *state = const_cast<GameState *>(session.state());
    for (EnemyState &enemy : state->enemies) {
        enemy.alive = false;
        enemy.hp = 0;
    }
    state->attacks.clear();
    state->effects.clear();
    for (qint64 nowMs = damagedAtMs + 30; nowMs <= damagedAtMs + 10980; nowMs += 30) {
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
    }
    QCOMPARE(session.state()->player.armor, armorAfterHit);
    QVERIFY2(runSessionStep(session, InputFrame{}, damagedAtMs + 11010, &error), qPrintable(error));
    QCOMPARE(session.state()->player.armor, armorAfterHit + 1);
}

void GameSessionTest::lovePurifyBoostsMovementForOriginalDuration() {
    const LevelDefinition level = combatLevel(0, 1, false);
    GameSession session;
    QString error;
    qint64 triggerAtMs = -1;
    quint32 successfulSeed = 0;
    for (quint32 seed = 0; seed < 64 && triggerAtMs < 0; ++seed) {
        QVERIFY2(startCharacterCombatSession(session, level,
                                             {{EnemyKind::SnowApe, EnemyTier::Elite, QPointF(1660.0, 1200.0)}},
                                             CharacterId::Love, &error, seed),
                 qPrintable(error));
        GameState *state = const_cast<GameState *>(session.state());
        state->player.armor = 0;
        for (qint64 nowMs = 0; nowMs <= 60000; nowMs += 30) {
            QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
            const auto purify =
                std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                             [](const EffectView &effect) { return effect.kind == EffectKind::LovePurify; });
            if (purify != session.state()->effects.cend()) {
                triggerAtMs = purify->startedAtMs;
                successfulSeed = seed;
                break;
            }
            if (session.state()->player.hp <= 0) {
                break;
            }
        }
    }
    QVERIFY2(triggerAtMs >= 0, qPrintable(QStringLiteral("No Love Purify proc for seeds 0 through 63.")));
    Q_UNUSED(successfulSeed);

    GameState *state = const_cast<GameState *>(session.state());
    for (EnemyState &enemy : state->enemies) {
        enemy.alive = false;
        enemy.hp = 0;
    }
    state->attacks.clear();
    const QPointF beforeBoost = session.state()->player.pose.worldPosition;
    InputFrame move;
    move.heldActions.insert(InputAction::MoveRight);
    QVERIFY2(runSessionStep(session, move, triggerAtMs + 30, &error), qPrintable(error));
    QCOMPARE(session.state()->player.pose.worldPosition.x(), beforeBoost.x() + 12.0);
    QVERIFY(std::any_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                        [](const EffectView &effect) { return effect.kind == EffectKind::LovePurify; }));

    for (qint64 nowMs = triggerAtMs + 60; nowMs <= triggerAtMs + 4980; nowMs += 30) {
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
    }
    QVERIFY(std::any_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                        [](const EffectView &effect) { return effect.kind == EffectKind::LovePurify; }));
    const qreal beforeExpiryMoveX = session.state()->player.pose.worldPosition.x();
    QVERIFY2(runSessionStep(session, move, triggerAtMs + 5010, &error), qPrintable(error));
    QCOMPARE(session.state()->player.pose.worldPosition.x(), beforeExpiryMoveX + 8.0);
    QVERIFY(std::none_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                         [](const EffectView &effect) { return effect.kind == EffectKind::LovePurify; }));
}

void GameSessionTest::sunCriticalPassiveTriggersOnFourthSuccessfulSlash() {
    const LevelDefinition level = combatLevel(0, 0, true);
    GameSession session;
    QString error;
    QVERIFY2(startCharacterBossSession(session, level, QPointF(1725.0, 1200.0), CharacterId::Sun, {}, &error, 59),
             qPrintable(error));

    quint64 sequence = 1;
    qint64 nextSlashAtMs = 0;
    for (int slash = 0; slash < 4; ++slash) {
        for (qint64 nowMs = session.state()->nowMs + 30; nowMs < nextSlashAtMs; nowMs += 30) {
            QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
        }
        const EnemyState boss = findEnemy(*session.state(), EnemyKind::SnowApeKing);
        const QPointF target = boss.pose.worldPosition - session.state()->camera.worldTopLeft;
        const int hpBefore = boss.hp;
        if (slash == 3) {
            const_cast<GameState *>(session.state())->player.energy = 1.0F;
        }
        InputFrame press;
        press.events.push_back(attackEvent(InputEventKind::Pressed, sequence++, target, true));
        QVERIFY2(session.updateActors(press, nextSlashAtMs, &error), qPrintable(error));
        GameState *state = const_cast<GameState *>(session.state());
        const auto slashView =
            std::find_if(state->effects.cbegin(), state->effects.cend(),
                         [](const EffectView &effect) { return effect.kind == EffectKind::SunSlash; });
        QVERIFY(slashView != state->effects.cend());
        auto bossState = std::find_if(state->enemies.begin(), state->enemies.end(),
                                      [](const EnemyState &enemy) { return enemy.kind == EnemyKind::SnowApeKing; });
        QVERIFY(bossState != state->enemies.end());
        bossState->pose.worldPosition = state->player.pose.worldPosition + slashView->direction * 120.0;
        bossState->hp = hpBefore;
        bossState->alive = true;
        QVERIFY2(session.updateCombat(nextSlashAtMs, &error), qPrintable(error));
        const EnemyState afterSlash = findEnemy(*session.state(), EnemyKind::SnowApeKing);
        QVERIFY(afterSlash.hp < hpBefore);
        if (slash < 3) {
            QCOMPARE(session.state()->player.sunCriticalHitCount, slash + 1);
            QCOMPARE(session.state()->player.energy, 100.0F);
        } else {
            QCOMPARE(session.state()->player.sunCriticalHitCount, 0);
            QCOMPARE(session.state()->player.energy, 0.0F);
        }

        InputFrame release;
        release.events.push_back(attackEvent(InputEventKind::Released, sequence++, QPointF(), false));
        QVERIFY2(runSessionStep(session, release, nextSlashAtMs + 30, &error), qPrintable(error));
        nextSlashAtMs += 510;
    }
}

void GameSessionTest::sunSlashDispelsBossSpikeRowsAlongTheirSegment() {
    const LevelDefinition level = combatLevel(1, 0, true);
    const std::vector<EnemySpawn> normalSpawns = {{EnemyKind::Miner, EnemyTier::Normal, QPointF(2900.0, 1800.0)}};
    GameSession session;
    QString error;
    QVERIFY2(
        startCharacterBossSession(session, level, QPointF(1600.0, 1080.0), CharacterId::Sun, normalSpawns, &error, 2),
        qPrintable(error));

    qint64 nowMs = 30;
    EntityId rowId = 0;
    for (; nowMs <= 30000; nowMs += 30) {
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
        const auto row = std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                                      [](const EffectView &effect) { return effect.kind == EffectKind::IceSpikeRow; });
        if (row != session.state()->effects.cend()) {
            rowId = row->id;
            break;
        }
    }
    QVERIFY(rowId != 0);

    const QPointF player = session.state()->player.pose.worldPosition;
    const auto rowBeforeSlash = std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                                             [rowId](const EffectView &effect) { return effect.id == rowId; });
    QVERIFY(rowBeforeSlash != session.state()->effects.cend());
    const EffectView rowSnapshot = *rowBeforeSlash;
    const QPointF segment = rowSnapshot.direction * rowSnapshot.worldSize.width();
    const qreal segmentLengthSquared = segment.x() * segment.x() + segment.y() * segment.y();
    const QPointF toPlayer = player - rowSnapshot.worldPosition;
    const qreal projection =
        segmentLengthSquared > 0.0
            ? std::clamp((toPlayer.x() * segment.x() + toPlayer.y() * segment.y()) / segmentLengthSquared, 0.0, 1.0)
            : 0.0;
    const QPointF nearestRowPoint = rowSnapshot.worldPosition + segment * projection;
    QPointF aimPoint = nearestRowPoint;
    if (std::hypot(player.x() - aimPoint.x(), player.y() - aimPoint.y()) < 1.0) {
        aimPoint = player + rowSnapshot.direction * 100.0;
    }
    const QPointF target = aimPoint - session.state()->camera.worldTopLeft;
    InputFrame slash;
    slash.events.push_back(attackEvent(InputEventKind::Pressed, 1, target, true));
    QVERIFY2(runSessionStep(session, slash, nowMs + 30, &error), qPrintable(error));
    QVERIFY(std::none_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                         [rowId](const EffectView &effect) { return effect.id == rowId; }));
}

void GameSessionTest::bossVictoryRequiresAllEnemiesDeadAndUsesReturnDelay() {
    const LevelDefinition level = combatLevel(1, 0, true);
    const std::vector<EnemySpawn> normalSpawns = {{EnemyKind::Miner, EnemyTier::Normal, QPointF(2900.0, 1800.0)}};
    GameSession session;
    QString error;
    QVERIFY2(
        startCharacterBossSession(session, level, QPointF(1800.0, 900.0), CharacterId::Moon, normalSpawns, &error, 61),
        qPrintable(error));

    GameState *state = const_cast<GameState *>(session.state());
    for (EnemyState &enemy : state->enemies) {
        if (enemy.tier == EnemyTier::Boss) {
            enemy.alive = false;
            enemy.hp = 0;
        }
    }
    QVERIFY2(runSessionStep(session, InputFrame{}, 30, &error), qPrintable(error));
    QCOMPARE(session.result().outcome, GameOutcome::None);

    state = const_cast<GameState *>(session.state());
    for (EnemyState &enemy : state->enemies) {
        enemy.alive = false;
        enemy.hp = 0;
    }
    QVERIFY2(runSessionStep(session, InputFrame{}, 60, &error), qPrintable(error));
    QCOMPARE(session.result().outcome, GameOutcome::Victory);
    QCOMPARE(session.result().finishedAtMs.value(), qint64(60));
    QCOMPARE(session.result().returnAllowedAtMs.value(), qint64(3060));
}

void GameSessionTest::deathProducesDelayedDefeatAndLocksPlayerInput() {
    const LevelDefinition level = combatLevel(0, 1, true);
    GameSession session;
    QString error;
    QVERIFY2(startCharacterCombatSession(session, level,
                                         {{EnemyKind::SnowApe, EnemyTier::Elite, QPointF(1660.0, 1200.0)}},
                                         CharacterId::Moon, &error, 37),
             qPrintable(error));

    qint64 finishAtMs = -1;
    for (qint64 nowMs = 0; nowMs <= 180000; nowMs += 30) {
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
        if (session.result().outcome != GameOutcome::None) {
            finishAtMs = nowMs;
            break;
        }
    }
    QVERIFY2(finishAtMs >= 0,
             qPrintable(QStringLiteral("Player was not defeated: hp=%1 armor=%2 attacks=%3 enemy=(%4,%5) visible=%6")
                            .arg(session.state()->player.hp)
                            .arg(session.state()->player.armor)
                            .arg(session.state()->attacks.size())
                            .arg(session.state()->enemies.front().pose.worldPosition.x())
                            .arg(session.state()->enemies.front().pose.worldPosition.y())
                            .arg(session.state()->enemies.front().visible)));
    QCOMPARE(static_cast<int>(session.result().outcome), static_cast<int>(GameOutcome::Defeat));
    QCOMPARE(session.result().finishedAtMs.value(), finishAtMs);
    QCOMPARE(session.result().returnAllowedAtMs.value(), finishAtMs + 3000);
    QVERIFY(session.state()->player.hp <= 0);
    const QPointF deathPosition = session.state()->player.pose.worldPosition;

    StageCommand lateBossStage;
    lateBossStage.action = StageAction::EnterBoss;
    lateBossStage.enemies.push_back({EnemyKind::SnowApe, EnemyTier::Elite, QPointF(1700.0, 1200.0)});
    lateBossStage.boss = EnemySpawn{EnemyKind::SnowApeKing, EnemyTier::Boss, QPointF(1800.0, 900.0)};
    QVERIFY(!session.applyStage(lateBossStage, finishAtMs + 30, &error));
    QCOMPARE(session.state()->phase, BattlePhase::NormalFight);
    QCOMPARE(session.state()->enemies.size(), std::size_t(1));
    QCOMPARE(session.result().outcome, GameOutcome::Defeat);

    InputFrame movement;
    movement.heldActions.insert(InputAction::MoveRight);
    QVERIFY2(runSessionStep(session, movement, finishAtMs + 30, &error), qPrintable(error));
    QCOMPARE(session.state()->player.pose.worldPosition, deathPosition);
    QCOMPARE(session.result().returnAllowedAtMs.value(), finishAtMs + 3000);
}

void GameSessionTest::reinitializeClearsCombatStateAndNewGameIsIndependent() {
    GameSession session;
    LevelController levels;
    QString error;
    QVERIFY2(startD02Minimal(session, levels, &error), qPrintable(error));
    InputFrame press;
    press.heldActions.insert(InputAction::Attack);
    press.events.push_back(attackEvent(InputEventKind::Pressed, 1, enemyLogicalPosition(*session.state()), true));
    QVERIFY2(runD02Step(session, levels, press, 0, &error), qPrintable(error));
    QVERIFY(session.state()->player.charging);
    QVERIFY(!session.state()->effects.empty());

    const LevelDefinition *definition = levels.definition(LevelId::IcefieldMinimal);
    QVERIFY(definition);

    const auto injectTransientViewState = [&session](EntityId firstId) {
        GameState *state = const_cast<GameState *>(session.state());
        AttackView projectile;
        projectile.id = firstId;
        projectile.kind = AttackKind::LoveBullet;
        projectile.worldPosition = QPointF(1700.0, 1200.0);
        projectile.worldVelocity = QPointF(18.0, 0.0);
        projectile.startedAtMs = state->nowMs;
        projectile.damage = 1;
        state->attacks.push_back(projectile);

        DropState drop;
        drop.id = firstId + 1;
        drop.kind = DropKind::Energy;
        drop.worldPosition = QPointF(1700.0, 1200.0);
        drop.active = true;
        state->drops.push_back(drop);
    };

    injectTransientViewState(9000);
    const_cast<GameState *>(session.state())->player.hp = 0;
    QVERIFY2(runD02Step(session, levels, InputFrame{}, 30, &error), qPrintable(error));
    QCOMPARE(session.result().outcome, GameOutcome::Defeat);

    const std::vector<CharacterId> restartCharacters = {CharacterId::Moon, CharacterId::Sun, CharacterId::Love};
    quint64 eventSequence = 2;
    for (std::size_t index = 0; index < restartCharacters.size(); ++index) {
        SessionOptions options;
        options.character = restartCharacters[index];
        options.randomSeed = static_cast<quint32>(91 + index);
        const qint64 restartAtMs = 1000 + static_cast<qint64>(index) * 1000;
        QVERIFY2(session.initialize(options, *definition, restartAtMs, &error), qPrintable(error));
        levels.reset(options.randomSeed);
        QVERIFY2(levels.start(session, restartAtMs, &error), qPrintable(error));

        const CharacterDefinition *character = characterDefinition(options.character);
        QVERIFY(character);
        QCOMPARE(session.state()->nowMs, restartAtMs);
        QCOMPARE(session.state()->player.character, options.character);
        QCOMPARE(session.state()->player.hp, character->maxHp);
        QCOMPARE(session.state()->player.energy, static_cast<float>(character->maxEnergy));
        QVERIFY(!session.state()->player.charging);
        QVERIFY(!session.state()->player.chargeStartedAtMs.has_value());
        QVERIFY(session.state()->effects.empty());
        QVERIFY(session.state()->attacks.empty());
        QVERIFY(session.state()->drops.empty());
        QCOMPARE(session.state()->enemies.size(), std::size_t(1));
        QCOMPARE(session.state()->enemies.front().hp, 5);
        QVERIFY(session.state()->enemies.front().alive);

        QCOMPARE(session.result().outcome, GameOutcome::None);

        InputFrame freshPress;
        freshPress.heldActions.insert(InputAction::Attack);
        freshPress.events.push_back(
            attackEvent(InputEventKind::Pressed, eventSequence++, enemyLogicalPosition(*session.state()), true));
        QVERIFY2(runD02Step(session, levels, freshPress, restartAtMs, &error), qPrintable(error));
        switch (options.character) {
        case CharacterId::Moon:
            QVERIFY(session.state()->player.charging);
            QVERIFY(std::any_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                                [](const EffectView &effect) { return effect.kind == EffectKind::MoonCharge; }));
            break;
        case CharacterId::Sun:
            QVERIFY(session.state()->player.attackReadyAtMs > restartAtMs);
            QVERIFY(std::any_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                                [](const EffectView &effect) { return effect.kind == EffectKind::SunSlash; }));
            break;
        case CharacterId::Love:
            QVERIFY(session.state()->player.energy < static_cast<float>(session.state()->player.maxEnergy));
            QVERIFY(std::any_of(session.state()->attacks.cbegin(), session.state()->attacks.cend(),
                                [](const AttackView &attack) { return attack.kind == AttackKind::LoveBullet; }));
            break;
        }

        if (index + 1 < restartCharacters.size()) {
            injectTransientViewState(static_cast<EntityId>(9100 + index * 2));
        }
    }
}

void GameSessionTest::readOnlyStateQueriesDoNotDependOnRedrawFrequency() {
    GameSession baseline;
    GameSession frequentlyRead;
    LevelController baselineLevels;
    LevelController frequentlyReadLevels;
    QString error;
    QVERIFY2(startD02Minimal(baseline, baselineLevels, &error), qPrintable(error));
    QVERIFY2(startD02Minimal(frequentlyRead, frequentlyReadLevels, &error), qPrintable(error));

    for (qint64 step = 0; step < 50; ++step) {
        InputFrame input;
        if (step < 10) {
            input.heldActions.insert(InputAction::MoveRight);
            input.heldActions.insert(InputAction::MoveDown);
        }
        const qint64 nowMs = step * 30;
        QVERIFY2(runD02Step(baseline, baselineLevels, input, nowMs, &error), qPrintable(error));
        for (int draw = 0; draw < 100; ++draw) {
            const GameState *snapshot = frequentlyRead.state();
            QVERIFY(snapshot);
            QVERIFY(snapshot->nowMs <= nowMs);
        }
        QVERIFY2(runD02Step(frequentlyRead, frequentlyReadLevels, input, nowMs, &error), qPrintable(error));
    }

    const GameState *left = baseline.state();
    const GameState *right = frequentlyRead.state();
    QVERIFY(left);
    QVERIFY(right);
    QCOMPARE(left->nowMs, right->nowMs);
    QCOMPARE(left->player.pose.worldPosition, right->player.pose.worldPosition);
    QCOMPARE(left->player.pose.faceRight, right->player.pose.faceRight);
    QCOMPARE(left->player.energy, right->player.energy);
    QCOMPARE(left->enemies.front().hp, right->enemies.front().hp);
    QCOMPARE(left->enemies.front().alive, right->enemies.front().alive);
    QCOMPARE(left->effects.size(), right->effects.size());
}

void GameSessionTest::minerProjectileHitsAndMissesAtFixedTimes() {
    const LevelDefinition level = combatLevel(1, 0, false);
    QString error;

    GameSession hitSession;
    QVERIFY2(startCombatSession(hitSession, level, {{EnemyKind::Miner, EnemyTier::Normal, QPointF(1900.0, 1200.0)}},
                                &error, 83),
             qPrintable(error));
    for (qint64 nowMs = 30; nowMs <= 3600; nowMs += 30) {
        QVERIFY2(runSessionStep(hitSession, InputFrame{}, nowMs, &error), qPrintable(error));
    }
    QVERIFY(hitSession.state()->player.armor < hitSession.state()->player.maxArmor ||
            hitSession.state()->player.hp < hitSession.state()->player.maxHp);

    GameSession missSession;
    QVERIFY2(startCombatSession(missSession, level, {{EnemyKind::Miner, EnemyTier::Normal, QPointF(1900.0, 1200.0)}},
                                &error, 83),
             qPrintable(error));
    qint64 nowMs = 30;
    bool projectileSpawned = false;
    for (; nowMs <= 1800; nowMs += 30) {
        QVERIFY2(runSessionStep(missSession, InputFrame{}, nowMs, &error), qPrintable(error));
        projectileSpawned =
            std::any_of(missSession.state()->attacks.cbegin(), missSession.state()->attacks.cend(),
                        [](const AttackView &attack) { return attack.kind == AttackKind::MinerBullet; });
        if (projectileSpawned) {
            break;
        }
    }
    QVERIFY(projectileSpawned);
    nowMs += 30;
    InputFrame evade;
    evade.heldActions.insert(InputAction::MoveUp);
    for (int step = 0; step < 60; ++step, nowMs += 30) {
        QVERIFY2(runSessionStep(missSession, evade, nowMs, &error), qPrintable(error));
    }
    QCOMPARE(missSession.state()->player.armor, missSession.state()->player.maxArmor);
    QCOMPARE(missSession.state()->player.hp, missSession.state()->player.maxHp);
}

void GameSessionTest::snowApeShockwaveHitsAndMissesAtFixedTimes() {
    const LevelDefinition level = combatLevel(0, 1, false);
    const std::vector<EnemySpawn> spawns = {{EnemyKind::SnowApe, EnemyTier::Elite, QPointF(1710.0, 1200.0)}};
    QString error;

    GameSession hitSession;
    QVERIFY2(startCombatSession(hitSession, level, spawns, &error, 13), qPrintable(error));
    for (qint64 nowMs = 30; nowMs <= 4200; nowMs += 30) {
        QVERIFY2(runSessionStep(hitSession, InputFrame{}, nowMs, &error), qPrintable(error));
    }
    QVERIFY(hitSession.state()->player.armor < hitSession.state()->player.maxArmor ||
            hitSession.state()->player.hp < hitSession.state()->player.maxHp);

    GameSession missSession;
    QVERIFY2(startCombatSession(missSession, level, spawns, &error, 13), qPrintable(error));
    qint64 nowMs = 30;
    bool shockwaveSpawned = false;
    for (; nowMs <= 4200; nowMs += 30) {
        QVERIFY2(runSessionStep(missSession, InputFrame{}, nowMs, &error), qPrintable(error));
        shockwaveSpawned = std::any_of(
            missSession.state()->effects.cbegin(), missSession.state()->effects.cend(), [](const EffectView &effect) {
                return effect.kind == EffectKind::Shockwave || effect.kind == EffectKind::EmpoweredShockwave;
            });
        if (shockwaveSpawned) {
            break;
        }
    }
    QVERIFY(shockwaveSpawned);
    nowMs += 30;
    InputFrame evade;
    evade.heldActions.insert(InputAction::MoveUp);
    for (int step = 0; step < 36; ++step, nowMs += 30) {
        QVERIFY2(runSessionStep(missSession, evade, nowMs, &error), qPrintable(error));
    }
    QCOMPARE(missSession.state()->player.armor, missSession.state()->player.maxArmor);
    QCOMPARE(missSession.state()->player.hp, missSession.state()->player.maxHp);
}

void GameSessionTest::empoweredShockwaveHitsAtFixedTimes() {
    GameSession session;
    QString error;
    qint64 nowMs = 0;
    QVERIFY2(startEmpoweredShockwaveScenario(session, nowMs, &error), qPrintable(error));

    const auto initialWave =
        std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                     [](const EffectView &effect) { return effect.kind == EffectKind::EmpoweredShockwave; });
    QVERIFY(initialWave != session.state()->effects.cend());
    QCOMPARE(static_cast<int>(initialWave->phase), static_cast<int>(EffectPhase::Telegraph));
    const EntityId waveId = initialWave->id;
    const int hpBeforeWave = session.state()->player.hp;
    const int armorBeforeWave = session.state()->player.armor;

    bool hit = false;
    for (int step = 0; step < 40 && !hit; ++step) {
        const auto waveBeforeStep = std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                                                 [waveId](const EffectView &effect) { return effect.id == waveId; });
        QVERIFY(waveBeforeStep != session.state()->effects.cend());
        const qreal radiusBeforeStep = waveBeforeStep->radius;
        const int hpBeforeStep = session.state()->player.hp;
        const int armorBeforeStep = session.state()->player.armor;

        nowMs += 30;
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
        const auto wave = std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                                       [waveId](const EffectView &effect) { return effect.id == waveId; });
        const bool damaged =
            session.state()->player.hp < hpBeforeStep || session.state()->player.armor < armorBeforeStep;
        if (damaged) {
            QVERIFY(wave != session.state()->effects.cend());
            QCOMPARE(static_cast<int>(wave->phase), static_cast<int>(EffectPhase::Active));
            const QPointF delta = session.state()->player.pose.worldPosition - wave->worldPosition;
            const qreal distance = std::hypot(delta.x(), delta.y());
            QVERIFY(distance >= std::max(0.0, radiusBeforeStep - 20.0));
            QVERIFY(distance <= wave->radius + 20.0);
        } else if (wave != session.state()->effects.cend() && wave->phase == EffectPhase::Telegraph) {
            QCOMPARE(session.state()->player.hp, hpBeforeWave);
            QCOMPARE(session.state()->player.armor, armorBeforeWave);
        }
        hit = damaged;
    }
    QVERIFY(hit);
}

void GameSessionTest::empoweredShockwaveMissesAtFixedTimes() {
    GameSession session;
    QString error;
    qint64 nowMs = 0;
    QVERIFY2(startEmpoweredShockwaveScenario(session, nowMs, &error), qPrintable(error));

    const auto initialWave =
        std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                     [](const EffectView &effect) { return effect.kind == EffectKind::EmpoweredShockwave; });
    QVERIFY(initialWave != session.state()->effects.cend());
    QCOMPARE(static_cast<int>(initialWave->phase), static_cast<int>(EffectPhase::Telegraph));
    const EntityId waveId = initialWave->id;
    const int hpBeforeWave = session.state()->player.hp;
    const int armorBeforeWave = session.state()->player.armor;
    InputFrame evade;
    evade.heldActions.insert(InputAction::MoveUp);

    for (int step = 0; step < 40; ++step) {
        nowMs += 30;
        QVERIFY2(runSessionStep(session, evade, nowMs, &error), qPrintable(error));
    }
    QVERIFY(std::none_of(session.state()->effects.cbegin(), session.state()->effects.cend(),
                         [waveId](const EffectView &effect) { return effect.id == waveId; }));
    QCOMPARE(session.state()->player.hp, hpBeforeWave);
    QCOMPARE(session.state()->player.armor, armorBeforeWave);
}

void GameSessionTest::bossSpikeRowHitsAndMissesAtFixedTimes() {
    const LevelDefinition level = combatLevel(1, 0, true);
    QString error;
    const QPointF bossPosition(1600.0, 900.0);

    GameSession hitSession;
    QVERIFY2(startBossSession(hitSession, level, bossPosition, &error, 6), qPrintable(error));
    qint64 nowMs = 30;
    bool rowSpawned = false;
    for (; nowMs <= 30000; nowMs += 30) {
        QVERIFY2(runSessionStep(hitSession, InputFrame{}, nowMs, &error), qPrintable(error));
        rowSpawned = std::any_of(hitSession.state()->effects.cbegin(), hitSession.state()->effects.cend(),
                                 [](const EffectView &effect) { return effect.kind == EffectKind::IceSpikeRow; });
        if (rowSpawned) {
            break;
        }
    }
    QVERIFY(rowSpawned);
    nowMs += 30;
    for (int step = 0; step < 40 && hitSession.state()->player.armor == hitSession.state()->player.maxArmor;
         ++step, nowMs += 30) {
        QVERIFY2(runSessionStep(hitSession, InputFrame{}, nowMs, &error), qPrintable(error));
    }
    QVERIFY(hitSession.state()->player.armor < hitSession.state()->player.maxArmor ||
            hitSession.state()->player.hp < hitSession.state()->player.maxHp);

    GameSession missSession;
    QVERIFY2(startBossSession(missSession, level, bossPosition, &error, 6), qPrintable(error));
    nowMs = 30;
    rowSpawned = false;
    bool roarStarted = false;
    for (; nowMs <= 30000; nowMs += 30) {
        InputFrame input;
        if (findEnemy(*missSession.state(), EnemyKind::SnowApeKing).pose.action == ActorAction::Roar) {
            roarStarted = true;
            input.heldActions.insert(InputAction::MoveLeft);
        }
        QVERIFY2(runSessionStep(missSession, input, nowMs, &error), qPrintable(error));
        const auto found =
            std::find_if(missSession.state()->effects.cbegin(), missSession.state()->effects.cend(),
                         [](const EffectView &effect) { return effect.kind == EffectKind::IceSpikeRow; });
        if (found != missSession.state()->effects.cend()) {
            rowSpawned = true;
            break;
        }
    }
    QVERIFY(rowSpawned);
    QVERIFY(roarStarted);
    nowMs += 30;
    InputFrame evade;
    evade.heldActions.insert(InputAction::MoveLeft);
    for (int step = 0; step < 30; ++step, nowMs += 30) {
        QVERIFY2(runSessionStep(missSession, evade, nowMs, &error), qPrintable(error));
    }
    QCOMPARE(missSession.state()->player.armor, missSession.state()->player.maxArmor);
    QCOMPARE(missSession.state()->player.hp, missSession.state()->player.maxHp);
}

void GameSessionTest::bossSpikeTelegraphDoesNotDamageBeforeActive() {
    const LevelDefinition level = combatLevel(1, 0, true);
    QString error;
    GameSession session;
    QVERIFY2(startBossSession(session, level, QPointF(1600.0, 1080.0), &error, 2), qPrintable(error));

    qint64 nowMs = 30;
    bool verified = false;
    for (; nowMs <= 30000; nowMs += 30) {
        const int hpBeforeStep = session.state()->player.hp;
        const int armorBeforeStep = session.state()->player.armor;
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
        const auto row = std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                                      [](const EffectView &effect) { return effect.kind == EffectKind::IceSpikeRow; });
        if (row == session.state()->effects.cend()) {
            continue;
        }

        // Place the player on the portion already revealed by the actual row.
        // The Boss may be close enough to push the player out of the row on the
        // next actor update, so separate it from this spike-phase test scenario.
        const qreal revealedLength = std::min(row->worldSize.width(), static_cast<qreal>(row->revealedCount) * 86.0);
        GameState *controlledState = const_cast<GameState *>(session.state());
        controlledState->player.pose.worldPosition = row->worldPosition + row->direction * (revealedLength * 0.5);
        auto boss = std::find_if(controlledState->enemies.begin(), controlledState->enemies.end(),
                                 [](const EnemyState &enemy) { return enemy.kind == EnemyKind::SnowApeKing; });
        QVERIFY(boss != controlledState->enemies.end());
        boss->pose.worldPosition = level.playableBounds.topLeft() + QPointF(200.0, 200.0);

        const QPointF relative = session.state()->player.pose.worldPosition - row->worldPosition;
        const qreal projection = relative.x() * row->direction.x() + relative.y() * row->direction.y();
        const QPointF nearest = row->worldPosition + row->direction * std::clamp(projection, 0.0, revealedLength);
        const QPointF distance = session.state()->player.pose.worldPosition - nearest;
        const qreal distanceSquared = distance.x() * distance.x() + distance.y() * distance.y();
        QVERIFY2(distanceSquared <= 34.0 * 34.0,
                 qPrintable(QStringLiteral("Controlled player placement missed the telegraph segment: %1 px")
                                .arg(std::sqrt(distanceSquared))));

        QCOMPARE(static_cast<int>(row->phase), static_cast<int>(EffectPhase::Telegraph));
        QCOMPARE(session.state()->player.hp, hpBeforeStep);
        QCOMPARE(session.state()->player.armor, armorBeforeStep);

        const EntityId rowId = row->id;
        const int hpBeforeActive = session.state()->player.hp;
        const int armorBeforeActive = session.state()->player.armor;
        for (int telegraphStep = 0; telegraphStep < 2; ++telegraphStep) {
            nowMs += 30;
            QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
            const auto currentRow = std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                                                 [rowId](const EffectView &effect) { return effect.id == rowId; });
            QVERIFY(currentRow != session.state()->effects.cend());
            QCOMPARE(static_cast<int>(currentRow->phase), static_cast<int>(EffectPhase::Telegraph));
            QCOMPARE(session.state()->player.hp, hpBeforeActive);
            QCOMPARE(session.state()->player.armor, armorBeforeActive);
        }

        nowMs += 30;
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
        const auto activeRow = std::find_if(session.state()->effects.cbegin(), session.state()->effects.cend(),
                                            [rowId](const EffectView &effect) { return effect.id == rowId; });
        QVERIFY(activeRow != session.state()->effects.cend());
        QCOMPARE(static_cast<int>(activeRow->phase), static_cast<int>(EffectPhase::Active));
        QVERIFY(session.state()->player.hp < hpBeforeActive || session.state()->player.armor < armorBeforeActive);
        verified = true;
        break;
    }
    QVERIFY(verified);
}

void GameSessionTest::bossCrossRingSpawnsConfiguredProjectiles() {
    const LevelDefinition level = combatLevel(1, 0, true);
    QString error;
    const auto startRing = [&level, &error](GameSession &session, qint64 &nowMs, quint64 &eventSequence) {
        if (!startBossSession(session, level, QPointF(1600.0, 900.0), &error, 6)) {
            return false;
        }
        // Re-aim short Moon Rain casts at the Boss' current position. A single
        // 2520 ms cast aimed at its initial position relies on the Boss taking
        // the same random roaming path on every standard library.
        for (int attempt = 0; attempt < 12 &&
                              findEnemy(*session.state(), EnemyKind::SnowApeKing).hp > 240;
             ++attempt) {
            if (attempt > 0) {
                nowMs += 30;
            }
            if (!chargeMoonRainAtEnemyForDuration(session, EnemyKind::SnowApeKing, 510, nowMs, eventSequence,
                                                  &error)) {
                return false;
            }
        }
        if (findEnemy(*session.state(), EnemyKind::SnowApeKing).hp > 240) {
            error = QStringLiteral("Moon Rain did not reach the Boss' first 10-HP barrage threshold.");
            return false;
        }
        for (int step = 0; step < 30; ++step) {
            nowMs += 30;
            if (!runSessionStep(session, InputFrame{}, nowMs, &error)) {
                return false;
            }
            const auto count =
                std::count_if(session.state()->attacks.cbegin(), session.state()->attacks.cend(),
                              [](const AttackView &attack) { return attack.kind == AttackKind::BossCrossBullet; });
            if (count > 0) {
                return count == 24;
            }
        }
        error = QStringLiteral("Boss cross ring did not spawn within its fixed windup.");
        return false;
    };

    GameSession hitSession;
    qint64 nowMs = 0;
    quint64 eventSequence = 1;
    QVERIFY2(startRing(hitSession, nowMs, eventSequence), qPrintable(error));
    const auto hitBullet = std::find_if(hitSession.state()->attacks.cbegin(),
                                        hitSession.state()->attacks.cend(),
                                        [](const AttackView &attack) {
                                            return attack.kind == AttackKind::BossCrossBullet;
                                        });
    QVERIFY(hitBullet != hitSession.state()->attacks.cend());
    const EntityId hitBulletId = hitBullet->id;
    const QPointF hitPosition = hitBullet->worldPosition + hitBullet->worldVelocity * 24.0;
    QVERIFY(level.playableBounds.contains(hitPosition));
    GameState *controlledHitState = const_cast<GameState *>(hitSession.state());
    controlledHitState->player.pose.worldPosition = hitPosition;
    const int hpBeforeHit = hitSession.state()->player.hp;
    const int armorBeforeHit = hitSession.state()->player.armor;
    for (int step = 0; step < 40; ++step) {
        nowMs += 30;
        QVERIFY2(runSessionStep(hitSession, InputFrame{}, nowMs, &error), qPrintable(error));
        if (std::none_of(hitSession.state()->attacks.cbegin(), hitSession.state()->attacks.cend(),
                         [hitBulletId](const AttackView &attack) { return attack.id == hitBulletId; })) {
            break;
        }
    }
    QVERIFY(std::none_of(hitSession.state()->attacks.cbegin(), hitSession.state()->attacks.cend(),
                         [hitBulletId](const AttackView &attack) { return attack.id == hitBulletId; }));
    QVERIFY(hitSession.state()->player.armor < armorBeforeHit || hitSession.state()->player.hp < hpBeforeHit);

    GameSession missSession;
    nowMs = 0;
    eventSequence = 1;
    QVERIFY2(startRing(missSession, nowMs, eventSequence), qPrintable(error));
    const EnemyState boss = findEnemy(*missSession.state(), EnemyKind::SnowApeKing);
    const QPointF away = missSession.state()->player.pose.worldPosition - boss.pose.worldPosition;
    InputFrame evade;
    if (std::abs(away.x()) >= std::abs(away.y())) {
        evade.heldActions.insert(away.x() < 0.0 ? InputAction::MoveLeft : InputAction::MoveRight);
    } else {
        evade.heldActions.insert(away.y() < 0.0 ? InputAction::MoveUp : InputAction::MoveDown);
    }
    const int hpBeforeEvade = missSession.state()->player.hp;
    const int armorBeforeEvade = missSession.state()->player.armor;
    for (int step = 0; step < 40; ++step) {
        nowMs += 30;
        QVERIFY2(runSessionStep(missSession, evade, nowMs, &error), qPrintable(error));
    }
    QCOMPARE(missSession.state()->player.armor, armorBeforeEvade);
    QCOMPARE(missSession.state()->player.hp, hpBeforeEvade);
}

void GameSessionTest::bossCrossSpiralEmitsFourProjectileBursts() {
    const LevelDefinition level = combatLevel(1, 0, true);
    QString error;
    const auto startSpiral = [&level, &error](GameSession &session, qint64 &nowMs, quint64 &eventSequence,
                                              EntityId &targetBulletId) {
        if (!startBossSession(session, level, QPointF(1600.0, 900.0), &error, 6)) {
            return false;
        }
        for (int attack = 0; attack < 5; ++attack) {
            if (attack > 0) {
                nowMs += 30;
            }
            if (!chargeMoonRainAtBoss(session, nowMs, eventSequence, &error)) {
                return false;
            }
        }
        if (findEnemy(*session.state(), EnemyKind::SnowApeKing).hp > 200) {
            error = QStringLiteral("Fixed Moon Rain inputs did not reach the Boss spiral threshold.");
            return false;
        }

        for (int step = 0; step < 300; ++step) {
            nowMs += 30;
            if (!runSessionStep(session, InputFrame{}, nowMs, &error)) {
                return false;
            }
            for (const AttackView &attack : session.state()->attacks) {
                if (attack.kind != AttackKind::BossCrossBullet) {
                    continue;
                }
                const auto burstCount =
                    std::count_if(session.state()->attacks.cbegin(), session.state()->attacks.cend(),
                                  [&attack](const AttackView &candidate) {
                                      return candidate.kind == AttackKind::BossCrossBullet &&
                                             candidate.startedAtMs == attack.startedAtMs;
                                  });
                if (burstCount != 4) {
                    continue;
                }
                const EnemyState boss = findEnemy(*session.state(), EnemyKind::SnowApeKing);
                QPointF towardPlayer = session.state()->player.pose.worldPosition - boss.pose.worldPosition;
                const qreal length = std::hypot(towardPlayer.x(), towardPlayer.y());
                if (length <= 0.001) {
                    error = QStringLiteral("Boss and player overlapped at the spiral burst.");
                    return false;
                }
                towardPlayer /= length;
                const auto target =
                    std::max_element(session.state()->attacks.cbegin(), session.state()->attacks.cend(),
                                     [&attack, &towardPlayer](const AttackView &left, const AttackView &right) {
                                         const auto alignment = [&attack, &towardPlayer](const AttackView &candidate) {
                                             if (candidate.kind != AttackKind::BossCrossBullet ||
                                                 candidate.startedAtMs != attack.startedAtMs) {
                                                 return -2.0;
                                             }
                                             const qreal speed =
                                                 std::hypot(candidate.worldVelocity.x(), candidate.worldVelocity.y());
                                             return (candidate.worldVelocity.x() * towardPlayer.x() +
                                                     candidate.worldVelocity.y() * towardPlayer.y()) /
                                                    speed;
                                         };
                                         return alignment(left) < alignment(right);
                                     });
                const qreal speed = std::hypot(target->worldVelocity.x(), target->worldVelocity.y());
                const qreal alignment =
                    (target->worldVelocity.x() * towardPlayer.x() + target->worldVelocity.y() * towardPlayer.y()) /
                    speed;
                if (target->kind != AttackKind::BossCrossBullet || target->startedAtMs != attack.startedAtMs ||
                    alignment < 0.999) {
                    error = QStringLiteral("Boss spiral did not include its aimed projectile.");
                    return false;
                }
                targetBulletId = target->id;
                return true;
            }
        }
        error = QStringLiteral("Boss cross spiral did not emit within the fixed simulation window.");
        return false;
    };

    GameSession hitSession;
    qint64 nowMs = 0;
    quint64 eventSequence = 1;
    EntityId hitTargetId = 0;
    QVERIFY2(startSpiral(hitSession, nowMs, eventSequence, hitTargetId), qPrintable(error));
    const int hpBeforeHit = hitSession.state()->player.hp;
    const int armorBeforeHit = hitSession.state()->player.armor;
    for (int step = 0; step < 40; ++step) {
        nowMs += 30;
        QVERIFY2(runSessionStep(hitSession, InputFrame{}, nowMs, &error), qPrintable(error));
        const bool targetRemains =
            std::any_of(hitSession.state()->attacks.cbegin(), hitSession.state()->attacks.cend(),
                        [hitTargetId](const AttackView &attack) { return attack.id == hitTargetId; });
        if (!targetRemains) {
            break;
        }
    }
    QVERIFY(std::none_of(hitSession.state()->attacks.cbegin(), hitSession.state()->attacks.cend(),
                         [hitTargetId](const AttackView &attack) { return attack.id == hitTargetId; }));
    QVERIFY(hitSession.state()->player.hp < hpBeforeHit || hitSession.state()->player.armor < armorBeforeHit);

    GameSession missSession;
    nowMs = 0;
    eventSequence = 1;
    EntityId missTargetId = 0;
    QVERIFY2(startSpiral(missSession, nowMs, eventSequence, missTargetId), qPrintable(error));
    const auto target = std::find_if(missSession.state()->attacks.cbegin(), missSession.state()->attacks.cend(),
                                     [missTargetId](const AttackView &attack) { return attack.id == missTargetId; });
    QVERIFY(target != missSession.state()->attacks.cend());
    InputFrame evade;
    if (std::abs(target->worldVelocity.y()) >= std::abs(target->worldVelocity.x())) {
        evade.heldActions.insert(target->worldVelocity.x() >= 0.0 ? InputAction::MoveLeft : InputAction::MoveRight);
    } else {
        evade.heldActions.insert(target->worldVelocity.y() >= 0.0 ? InputAction::MoveUp : InputAction::MoveDown);
    }
    for (int step = 0; step < 40; ++step) {
        nowMs += 30;
        QVERIFY2(runSessionStep(missSession, evade, nowMs, &error), qPrintable(error));
    }
    QVERIFY(std::any_of(missSession.state()->attacks.cbegin(), missSession.state()->attacks.cend(),
                        [missTargetId](const AttackView &attack) { return attack.id == missTargetId; }));
}

void GameSessionTest::enemyDeathDropsCanBePickedUp() {
    const LevelDefinition level = combatLevel(1, 0, false);
    GameSession session;
    QString error;
    QVERIFY2(startCombatSession(session, level, {{EnemyKind::Miner, EnemyTier::Normal, QPointF(1700.0, 1200.0)}},
                                &error, 42),
             qPrintable(error));
    qint64 nowMs = 0;
    quint64 eventSequence = 1;
    QVERIFY2(chargeMoonRainAtEnemy(session, EnemyKind::Miner, nowMs, eventSequence, &error), qPrintable(error));
    QVERIFY(!session.state()->enemies.front().alive);
    QVERIFY(!session.state()->drops.empty());
    const std::size_t initialDropCount = session.state()->drops.size();

    for (int step = 0; step < 90 && session.state()->drops.size() == initialDropCount; ++step) {
        const QPointF target = session.state()->drops.front().worldPosition;
        const QPointF player = session.state()->player.pose.worldPosition;
        InputFrame input;
        if (std::abs(target.x() - player.x()) >= std::abs(target.y() - player.y())) {
            input.heldActions.insert(target.x() < player.x() ? InputAction::MoveLeft : InputAction::MoveRight);
        } else {
            input.heldActions.insert(target.y() < player.y() ? InputAction::MoveUp : InputAction::MoveDown);
        }
        nowMs += 30;
        QVERIFY2(runSessionStep(session, input, nowMs, &error), qPrintable(error));
    }
    QVERIFY(session.state()->drops.size() < initialDropCount);
}

void GameSessionTest::deadEnemyStopsFiringAndContactCollision() {
    const LevelDefinition level = combatLevel(1, 0, false);
    GameSession session;
    QString error;
    QVERIFY2(
        startCombatSession(session, level, {{EnemyKind::Miner, EnemyTier::Normal, QPointF(1700.0, 1200.0)}}, &error, 7),
        qPrintable(error));

    qint64 nowMs = 0;
    quint64 eventSequence = 1;
    QVERIFY2(chargeMoonRainAtEnemy(session, EnemyKind::Miner, nowMs, eventSequence, &error), qPrintable(error));
    const EnemyState deadMiner = findEnemy(*session.state(), EnemyKind::Miner);
    QCOMPARE(deadMiner.hp, 0);
    QVERIFY(!deadMiner.alive);
    QCOMPARE(static_cast<int>(deadMiner.pose.action), static_cast<int>(ActorAction::Dead));

    EntityId lastExistingId = 0;
    const auto updateLastId = [&lastExistingId](EntityId id) { lastExistingId = std::max(lastExistingId, id); };
    for (const EnemyState &enemy : session.state()->enemies) {
        updateLastId(enemy.id);
    }
    for (const AttackView &attack : session.state()->attacks) {
        updateLastId(attack.id);
    }
    for (const EffectView &effect : session.state()->effects) {
        updateLastId(effect.id);
    }
    for (const DropState &drop : session.state()->drops) {
        updateLastId(drop.id);
    }
    for (const ObstacleState &obstacle : session.state()->obstacles) {
        updateLastId(obstacle.id);
    }

    InputFrame approach;
    approach.heldActions.insert(InputAction::MoveRight);
    for (int step = 0; step < 12; ++step) {
        nowMs += 30;
        QVERIFY2(runSessionStep(session, approach, nowMs, &error), qPrintable(error));
    }
    QCOMPARE(session.state()->player.pose.worldPosition, QPointF(1696.0, 1200.0));

    for (int step = 0; step < 100; ++step) {
        nowMs += 30;
        QVERIFY2(runSessionStep(session, InputFrame{}, nowMs, &error), qPrintable(error));
        QCOMPARE(session.state()->player.pose.worldPosition, QPointF(1696.0, 1200.0));
        QVERIFY(std::none_of(session.state()->attacks.cbegin(), session.state()->attacks.cend(),
                             [lastExistingId](const AttackView &attack) {
                                 return attack.kind == AttackKind::MinerBullet && attack.id > lastExistingId;
                             }));
    }
}

void GameSessionTest::stageTransitionDoesNotRegenerateAfterBossPhase() {
    LevelController levels;
    const LevelDefinition *level = levels.definition(LevelId::Icefield);
    QVERIFY(level);
    GameSession session;
    SessionOptions options;
    options.randomSeed = 212;
    QString error;
    QVERIFY2(session.initialize(options, *level, 0, &error), qPrintable(error));
    levels.reset(options.randomSeed);
    QVERIFY2(levels.start(session, 0, &error), qPrintable(error));
    QVERIFY(session.state());
    QCOMPARE(session.state()->enemies.size(), std::size_t(50));

    StageCommand bossStage;
    for (const EnemyState &enemy : session.state()->enemies) {
        bossStage.enemies.push_back({enemy.kind, enemy.tier, enemy.pose.worldPosition});
    }
    bossStage.action = StageAction::EnterBoss;
    bossStage.boss = EnemySpawn{EnemyKind::SnowApeKing, EnemyTier::Boss, QPointF(1800.0, 1200.0)};
    QVERIFY2(session.applyStage(bossStage, 0, &error), qPrintable(error));
    QCOMPARE(session.state()->phase, BattlePhase::BossFight);
    QCOMPARE(session.state()->enemies.size(), std::size_t(51));
    std::set<EntityId> ids;
    for (const EnemyState &enemy : session.state()->enemies) {
        QVERIFY(ids.insert(enemy.id).second);
    }

    for (qint64 nowMs = 30; nowMs <= 600; nowMs += 30) {
        QVERIFY2(runD02Step(session, levels, InputFrame{}, nowMs, &error), qPrintable(error));
        QCOMPARE(session.state()->phase, BattlePhase::BossFight);
        QCOMPARE(session.state()->enemies.size(), std::size_t(51));
        QCOMPARE(std::count_if(session.state()->enemies.cbegin(), session.state()->enemies.cend(),
                               [](const EnemyState &enemy) { return enemy.kind == EnemyKind::SnowApeKing; }),
                 1);
    }
}

QTEST_GUILESS_MAIN(GameSessionTest)

#include "tst_game_session.moc"
