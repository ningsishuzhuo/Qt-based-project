#include "game/game_session.h"

#include "platform/input_state.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <iterator>
#include <limits>
#include <new>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

namespace QtPort {

struct PendingMoonRainHit {
    EntityId effectId = 0;
    int damage = 0;
};

enum class EnemyAttackPhase { Idle, Windup, Charging, Slamming };

struct EnemyRuntime {
    EntityId actorId = 0;
    qint64 nextAttackAtMs = 0;
    qint64 nextRepositionAtMs = 0;
    QPointF roamTarget;
    bool sawPlayer = false;
    bool dodging = false;
    QPointF dodgeTarget;
    EnemyAttackPhase attackPhase = EnemyAttackPhase::Idle;
    qint64 attackPhaseEndsAtMs = 0;
    QPointF committedTarget;
    QPointF chargeStop;
    QPointF chargeVelocity;

    bool bossWalkPhase = true;
    bool bossPressureActive = false;
    qint64 bossPhaseEndsAtMs = 0;
    qint64 nextBossFaceFlipAtMs = 0;
    int bossPendingFaceDirection = 0;
    int bossPendingFaceFrames = 0;
    bool bossRoaring = false;
    bool bossSpikePending = false;
    QPointF bossRoarDirection;
    int bossCrossBarrageLastHpLoss = 0;
    std::deque<int> bossBarrageQueue;
    bool bossCrossJumping = false;
    qint64 bossCrossJumpEndsAtMs = 0;
    bool bossCrossSpiralActive = false;
    int bossCrossSpiralBurstsRemaining = 0;
    int bossCrossSpiralCooldownSteps = 0;
    qreal bossCrossSpiralAngleDegrees = 0.0;
    qint64 moonCageEndsAtMs = 0;
    EntityId moonCageEffectId = 0;
};

struct EffectRuntime {
    EntityId effectId = 0;
    qreal previousRadius = 0.0;
    qint64 nextSpawnAtMs = 0;
    bool hitPlayer = false;
    bool hitApplied = false;
    QPointF startWorldPosition;
};

struct PendingSunSlash {
    QPointF origin;
    QPointF direction;
};

struct PlayerRuntime {
    qint64 lastDamageAtMs = 0;
    qint64 armorRegenTickAtMs = 0;
    qint64 loveUltimateNextHealAtMs = 0;
    bool pendingLovePurify = false;
    qint64 lovePurifyTriggeredAtMs = 0;
};

struct GameSession::SessionData {
    GameState state;
    LevelDefinition level;
    RuntimeFlags flags;
    EntityId nextEntityId = 1;
    std::mt19937 randomEngine;
    std::vector<EnemyRuntime> enemyRuntime;
    std::vector<EffectRuntime> effectRuntime;
    bool hasCompletedStep = false;
    bool actorsUpdated = false;
    qint64 activeStepMs = -1;
    bool attackHeld = false;
    bool ultimateHeld = false;
    EntityId moonChargeEffectId = 0;
    std::vector<PendingMoonRainHit> pendingMoonRainHits;
    std::vector<PendingSunSlash> pendingSunSlashes;
    PlayerRuntime playerRuntime;
    qint64 lastPlayerUpdateAtMs = 0;
    qint64 moonFireballReadyAtMs = 0;
    qint64 lastDashAfterimageAtMs = -1;
};

namespace {

constexpr qreal kLogicalWidth = 800.0;
constexpr qreal kLogicalHeight = 600.0;
constexpr std::size_t kMaxAliveNormalBattleEnemies = 6;
// Moon movement and Moon Rain values are from Final-Project@94b4ce9b, level_map_player.cpp and
// level_map_constants.h. Moon Rain damage is applied once at release, as in level_map_moon_attacks.cpp.
constexpr qreal kPlayerSpeed = 8.0;
constexpr qreal kPlayerDashSpeedMultiplier = 2.0;
constexpr qreal kLovePurifyMoveNumerator = 3.0;
constexpr qreal kLovePurifyMoveDenominator = 2.0;
constexpr qreal kPlayerMapCollisionRadius = 34.0;
constexpr qreal kPlayerObstacleCollisionRadius = 28.0;
constexpr qint64 kPlayerArmorRegenDelayMs = 10000;
constexpr qint64 kPlayerArmorRegenIntervalMs = 1000;
constexpr int kPlayerArmorRegenPerTick = 1;
constexpr float kPlayerDashEnergyCostPerSecond = 2.0F;
constexpr qint64 kPlayerDashMaxDurationMs = 3000;
constexpr qint64 kPlayerDashCooldownMs = 1500;
constexpr qint64 kPlayerDashAfterimageLifetimeMs = 240;
constexpr qint64 kPlayerDashAfterimageSpawnIntervalMs = 45;
constexpr qint64 kCharacterUltimateDurationMs = 10000;
constexpr qint64 kCharacterUltimateCooldownMs = 20000;
constexpr qint64 kLoveUltimateHealIntervalMs = 5000;
constexpr int kLoveUltimateHealAmount = 1;
constexpr int kLoveUltimateEnergyCostMultiplier = 2;
constexpr int kLovePurifyChancePercent = 30;
constexpr qint64 kLovePurifyDurationMs = 5000;
constexpr int kPlayerBulletEnergyCost = 1;
constexpr int kPlayerProjectileSpeed = 18;
constexpr std::size_t kPlayerProjectileMaxCount = 128;
constexpr int kLoveUltimateBulletRowOffset = 12;
constexpr int kApolloSlashBaseDamage = 3;
constexpr int kApolloSlashCritChancePercent = 10;
constexpr int kApolloSlashCritMultiplier = 3;
constexpr qreal kApolloSlashRange = 86.0;
constexpr qint64 kApolloSlashDurationMs = 360;
constexpr qint64 kApolloSlashCooldownMs = 500;
constexpr int kSunUltimateSwordQiSpeed = 22;
constexpr int kSunUltimateSwordQiDamage = 5;
constexpr int kSunUltimateSwordQiEnergyCost = 5;
constexpr qreal kSunUltimateSwordQiHitRadius = 40.0;
constexpr std::size_t kSunUltimateSwordQiMaxCount = 64;
constexpr int kSunCriticalReadyHitCount = 3;
constexpr int kSunCriticalMultiplier = 2;
constexpr int kSunCriticalEnergyCost = 2;
constexpr qint64 kMoonUltimateFireballCooldownMs = 500;
constexpr qint64 kMoonUltimateFireballFallDurationMs = 520;
constexpr qint64 kMoonUltimateFireballImpactHoldMs = 220;
constexpr qreal kMoonUltimateFireballRadius = 82.5;
constexpr int kMoonUltimateFireballDamage = 5;
constexpr int kMoonMagicCageChancePercent = 30;
constexpr qint64 kMoonMagicCageDurationMs = 5000;
constexpr int kMoonMagicCageMovePercent = 70;
constexpr int kMoonMagicCageAttackIntervalMultiplier = 2;
// Miner hitRadius comes from the normal ranged EnemyCombatParams in game_data.cpp.
constexpr qreal kMinerHitRadius = 42.0;
constexpr qreal kSnowApeHitRadius = 56.0;
constexpr qreal kSnowApeKingHitRadius = 64.0;
constexpr qreal kPlayerCollisionRadius = 34.0;
constexpr qreal kEnemyCollisionRadius = 42.0;
constexpr qreal kBossCollisionRadius = 86.0;
constexpr qreal kMoonRainMaxRadius = 165.0;
constexpr qreal kMoonRainChargeGrowthPerSecond = 66.0;
constexpr qint64 kMoonRainChargeDurationMs = 2500;
constexpr qint64 kMoonRainDurationMs = 900;
constexpr int kMoonRainChargeScalingMaxSeconds = 5;
constexpr int kMoonRainDamageBonusPerSecond = 2;
constexpr int kMoonRainDamagePerTickCap = 10;
constexpr int kMoonRainEnergyCostBase = 1;
constexpr int kMoonRainEnergyCostBonusPerSecond = 1;
constexpr int kMoonRainEnergyCostCap = 5;
// Ported from the legacy level_map_constants.h collision radii and level_map_obstacle_collision.cpp.
constexpr qreal kMinerObstacleRadius = 40.0;
constexpr qreal kSnowApeObstacleRadius = 56.0;
constexpr qreal kSnowApeKingObstacleRadius = 74.0;
constexpr qreal kSpawnPushOutEpsilon = 1.0;
constexpr int kMaxSpawnPushOutIterations = 10;
constexpr int kEnemyBulletHitRadius = 28;
constexpr qreal kEnemyAcquirePlayerDistance = 900.0;
constexpr qreal kEnemyLosePlayerDistance = 1200.0;
constexpr qreal kSnowApeAttackStartDistance = 132.0;
constexpr qreal kSnowApeAttackStopDistance = 92.0;
constexpr qreal kSnowApeMeleeCommitDistance = 188.0;
constexpr qreal kSnowApeCloseHoldDistance = 116.0;
constexpr qreal kSnowApeAttackAnchorDistance = 90.0;
constexpr qreal kSnowApeProjectileDodgeMinDistance = 220.0;
constexpr qreal kSnowApeBreakSpeedMultiplier = 1.12;
constexpr qint64 kNormalShockwaveLockDelayMs = 920;
constexpr qint64 kEmpoweredShockwaveLockDelayMs = 520;
constexpr qreal kNormalShockwaveTelegraphRadius = 14.0;
constexpr qreal kEmpoweredShockwaveTelegraphRadius = 20.0;
constexpr qreal kNormalShockwaveExpandSpeed = 5.0;
constexpr qreal kEmpoweredShockwaveExpandSpeed = 7.0;
constexpr qreal kNormalShockwaveMaxRadius = 60.0;
constexpr qreal kEmpoweredShockwaveMaxRadius = 92.0;
constexpr qreal kNormalShockwaveHitRadius = 14.0;
constexpr qreal kEmpoweredShockwaveHitRadius = 20.0;
constexpr int kEnemyShockwaveDamage = 2;
constexpr int kBossCrossRingDamage = 2;
constexpr int kBossCrossSpiralDamage = 3;
constexpr int kBossSpikeDamage = 2;
constexpr int kBossCrossRingBulletCount = 24;
constexpr qreal kBossCrossRingSpeedScale = 1.0;
constexpr qreal kBossCrossSpiralSpeedScale = 1.0;
constexpr int kBossCrossSpiralBurstCount = 22;
constexpr int kBossCrossSpiralIntervalSteps = 3;
constexpr qreal kBossCrossSpiralAngleStepDegrees = 12.0;
constexpr qint64 kBossCrossHitDelayMs = 120;
constexpr qint64 kBossCrossJumpWindupMs = 520;
constexpr int kBossCrossBarrageHpStep = 10;
constexpr int kBossCrossSpiralHpStep = 50;
constexpr int kBossCrossBarrageQueueMax = 32;
constexpr qreal kBossSpikeSpacing = 86.0;
constexpr qreal kBossSpikeHitRadius = 34.0;
constexpr qint64 kBossSpikeSpawnIntervalMs = 70;
constexpr qint64 kBossSpikeRowDurationMs = 1050;
constexpr qint64 kBossSpikeRowHoldMs = 850;
constexpr qint64 kBossRoarDurationMs = 900;
constexpr qreal kBossViewChaseThresholdX = 336.0;
constexpr qreal kBossViewChaseThresholdY = 252.0;
constexpr qreal kBossViewReleaseThresholdX = 286.0;
constexpr qreal kBossViewReleaseThresholdY = 206.0;
constexpr qreal kBossViewBiasScale = 1.1;
constexpr qreal kBossRoamDriftScale = 0.82;
constexpr qint64 kBossRoamRefreshMs = 1000;
constexpr qint64 kBossWalkMinMs = 2600;
constexpr qint64 kBossWalkMaxMs = 4300;
constexpr qint64 kBossIdleMinMs = 2200;
constexpr qint64 kBossIdleMaxMs = 3800;
constexpr qint64 kBossPressureWalkMinMs = 1000;
constexpr qint64 kBossFacingFlipCooldownMs = 160;
constexpr int kBossFacingConfirmFrames = 2;
constexpr qreal kBossFacingFlipMinMoveX = 0.55;
constexpr qreal kBossDrawHalfWidth = 90.0;
constexpr qreal kBossDrawHalfHeight = 90.0;
constexpr qint64 kDropPickupRadius = 38;
constexpr qreal kDropCollisionRadius = 12.0;
constexpr int kDropMaxCount = 256;
constexpr int kDropEnergyCountNormal = 6;
constexpr int kDropEnergyCountElite = 12;
constexpr int kDropEnergyCountBoss = 22;
constexpr qreal kDropVelocityDamping = 0.88;
constexpr qreal kDropMinVelocity = 0.04;

void updateSunCriticalHalo(GameState &state, EntityId &nextEntityId, qint64 nowMs);

int applySunCriticalPassive(GameState &state, int damage) {
    if (state.player.character != CharacterId::Sun || damage <= 0) {
        return damage;
    }
    if (state.player.sunCriticalHitCount >= kSunCriticalReadyHitCount) {
        state.player.sunCriticalHitCount = 0;
        state.player.energy = std::clamp(state.player.energy - static_cast<float>(kSunCriticalEnergyCost), 0.0F,
                                         static_cast<float>(state.player.maxEnergy));
        return damage * kSunCriticalMultiplier;
    }
    ++state.player.sunCriticalHitCount;
    return damage;
}

bool isFinite(qreal value) { return std::isfinite(static_cast<double>(value)); }

bool isFinitePoint(const QPointF &point) { return isFinite(point.x()) && isFinite(point.y()); }

struct ObstacleAabb {
    qreal minX = 0.0;
    qreal maxX = 0.0;
    qreal minY = 0.0;
    qreal maxY = 0.0;
};

ObstacleAabb obstacleCollisionBounds(const ObstacleDefinition &obstacle);
bool obstacleBlocks(const ObstacleState &obstacle);
bool takeEntityId(EntityId &nextId, EntityId &id);
qreal enemyObstacleRadius(EnemyKind kind);
bool circleIntersectsObstacle(const QPointF &position, qreal radius, const ObstacleState &obstacle);
bool resolveSpawnOutsideObstacles(QPointF &position, EnemyKind kind, const GameState &state,
                                  const QRectF &playableBounds);

bool fail(QString *error, const QString &message) {
    if (error) {
        *error = message;
    }
    return false;
}

bool isValidInputAction(InputAction action) {
    switch (action) {
    case InputAction::MoveLeft:
    case InputAction::MoveRight:
    case InputAction::MoveUp:
    case InputAction::MoveDown:
    case InputAction::Attack:
    case InputAction::Ultimate:
    case InputAction::Dash:
    case InputAction::Minimap:
    case InputAction::Back:
    case InputAction::Quit:
        return true;
    }
    return false;
}

bool isValidInputEventKind(InputEventKind kind) {
    switch (kind) {
    case InputEventKind::Pressed:
    case InputEventKind::Released:
    case InputEventKind::FocusLost:
        return true;
    }
    return false;
}

qint64 saturatingAdd(qint64 value, qint64 amount) {
    return value > std::numeric_limits<qint64>::max() - amount ? std::numeric_limits<qint64>::max() : value + amount;
}

qint64 elapsedSince(qint64 nowMs, qint64 startMs) { return nowMs >= startMs ? nowMs - startMs : 0; }

qreal moonRainRadius(qint64 elapsedMs) {
    const qint64 clampedElapsed = std::min(elapsedMs, kMoonRainChargeDurationMs);
    const qreal growth = static_cast<qreal>(clampedElapsed) * kMoonRainChargeGrowthPerSecond / 1000.0;
    return std::min(growth, kMoonRainMaxRadius);
}

int moonRainChargeSeconds(qint64 elapsedMs) {
    const qint64 clampedElapsed = std::min(elapsedMs, kMoonRainChargeDurationMs);
    int seconds = static_cast<int>((clampedElapsed * kMoonRainChargeScalingMaxSeconds) / kMoonRainChargeDurationMs);
    if (seconds < 1 && kMoonRainChargeScalingMaxSeconds > 0) {
        seconds = 1;
    }
    return std::min(seconds, kMoonRainChargeScalingMaxSeconds);
}

void clearMoonCharge(GameState &state, EntityId &chargeEffectId) {
    if (chargeEffectId != 0) {
        state.effects.erase(std::remove_if(state.effects.begin(), state.effects.end(),
                                           [chargeEffectId](const EffectView &effect) {
                                               return effect.id == chargeEffectId &&
                                                      effect.kind == EffectKind::MoonCharge;
                                           }),
                            state.effects.end());
    }
    chargeEffectId = 0;
    state.player.charging = false;
    state.player.chargeStartedAtMs.reset();
}

EffectView *findEffect(GameState &state, EntityId id) {
    const auto found = std::find_if(state.effects.begin(), state.effects.end(),
                                    [id](const EffectView &effect) { return effect.id == id; });
    return found == state.effects.end() ? nullptr : &*found;
}

bool intersectsObstacle(const QPointF &position, const ObstacleState &obstacle, qreal radius) {
    if (!obstacleBlocks(obstacle)) {
        return false;
    }
    const ObstacleAabb bounds = obstacleCollisionBounds(obstacle.definition);
    const qreal nearestX = std::clamp(position.x(), bounds.minX, bounds.maxX);
    const qreal nearestY = std::clamp(position.y(), bounds.minY, bounds.maxY);
    const qreal dx = position.x() - nearestX;
    const qreal dy = position.y() - nearestY;
    return dx * dx + dy * dy <= radius * radius;
}

bool playerPositionBlocked(const QPointF &position, const GameState &state) {
    return std::any_of(state.obstacles.cbegin(), state.obstacles.cend(), [&position](const ObstacleState &obstacle) {
        return intersectsObstacle(position, obstacle, kPlayerObstacleCollisionRadius);
    });
}

QPointF clampPlayerToPlayableBounds(QPointF position, const QRectF &playableBounds) {
    qreal minX = playableBounds.left() + kPlayerMapCollisionRadius;
    qreal maxX = playableBounds.right() - kPlayerMapCollisionRadius;
    qreal minY = playableBounds.top() + kPlayerMapCollisionRadius;
    qreal maxY = playableBounds.bottom() - kPlayerMapCollisionRadius;
    if (minX > maxX) {
        minX = maxX = (playableBounds.left() + playableBounds.right()) / 2.0;
    }
    if (minY > maxY) {
        minY = maxY = (playableBounds.top() + playableBounds.bottom()) / 2.0;
    }
    return QPointF(std::clamp(position.x(), minX, maxX), std::clamp(position.y(), minY, maxY));
}

QPointF resolvePlayerObstacleCollision(const QPointF &candidate, const QPointF &previous, const GameState &state) {
    if (!playerPositionBlocked(candidate, state)) {
        return candidate;
    }
    const bool blockXOnly = playerPositionBlocked(QPointF(candidate.x(), previous.y()), state);
    const bool blockYOnly = playerPositionBlocked(QPointF(previous.x(), candidate.y()), state);
    if (!blockXOnly) {
        return QPointF(candidate.x(), previous.y());
    }
    if (!blockYOnly) {
        return QPointF(previous.x(), candidate.y());
    }
    return previous;
}

void setActorAction(ActorPose &pose, ActorAction action, qint64 nowMs) {
    if (pose.action != action) {
        pose.action = action;
        pose.actionStartedAtMs = nowMs;
    }
}

int enemyDrawSize(EnemyKind kind) {
    switch (kind) {
    case EnemyKind::Miner:
        return 96;
    case EnemyKind::SnowApe:
        return 128;
    case EnemyKind::SnowApeKing:
        return 180;
    }
    return 96;
}

int enemyRegionPadding(EnemyKind kind) {
    switch (kind) {
    case EnemyKind::Miner:
        return 36;
    case EnemyKind::SnowApe:
        return 48;
    case EnemyKind::SnowApeKing:
        return 64;
    }
    return 36;
}

qreal enemyAttackHitRadius(EnemyKind kind) {
    switch (kind) {
    case EnemyKind::Miner:
        return kMinerHitRadius;
    case EnemyKind::SnowApe:
        return kSnowApeHitRadius;
    case EnemyKind::SnowApeKing:
        return kSnowApeKingHitRadius;
    }
    return kMinerHitRadius;
}

bool isEnemyInsideCamera(const EnemyState &enemy, const CameraState &camera) {
    const qreal halfSize = static_cast<qreal>(enemyDrawSize(enemy.kind)) / 2.0;
    const QRectF view(camera.worldTopLeft, camera.logicalSize);
    const QRectF body(enemy.pose.worldPosition.x() - halfSize, enemy.pose.worldPosition.y() - halfSize, halfSize * 2.0,
                      halfSize * 2.0);
    return view.intersects(body);
}

qreal enemyCollisionRadius(EnemyKind kind) {
    return kind == EnemyKind::SnowApeKing ? kBossCollisionRadius : kEnemyCollisionRadius;
}

qreal enemyMovementSpeed(const EnemyState &enemy, qreal baseSpeed) {
    return enemy.breakStateActive && enemy.kind == EnemyKind::SnowApe ? baseSpeed * kSnowApeBreakSpeedMultiplier
                                                                      : baseSpeed;
}

qreal enemyMoonCageMovementSpeed(const EnemyRuntime &runtime, qint64 nowMs, int baseSpeed) {
    if (runtime.moonCageEndsAtMs <= nowMs) {
        return static_cast<qreal>(baseSpeed);
    }
    return static_cast<qreal>(std::max(1, baseSpeed * kMoonMagicCageMovePercent / 100));
}

qreal enemyMovementSpeedWithMoonCage(const EnemyState &enemy, const EnemyRuntime &runtime, qint64 nowMs,
                                     int baseSpeed) {
    return enemyMovementSpeed(enemy, enemyMoonCageMovementSpeed(runtime, nowMs, baseSpeed));
}

int enemyAttackIntervalMultiplier(const EnemyRuntime &runtime, qint64 nowMs) {
    return runtime.moonCageEndsAtMs > nowMs ? kMoonMagicCageAttackIntervalMultiplier : 1;
}

QPointF clampEnemyToPlayableBounds(QPointF position, EnemyKind kind, const QRectF &playableBounds) {
    const qreal padding = static_cast<qreal>(enemyRegionPadding(kind));
    qreal minX = playableBounds.left() + padding;
    qreal maxX = playableBounds.right() - padding;
    qreal minY = playableBounds.top() + padding;
    qreal maxY = playableBounds.bottom() - padding;
    if (minX > maxX) {
        minX = maxX = (playableBounds.left() + playableBounds.right()) / 2.0;
    }
    if (minY > maxY) {
        minY = maxY = (playableBounds.top() + playableBounds.bottom()) / 2.0;
    }
    return QPointF(std::clamp(position.x(), minX, maxX), std::clamp(position.y(), minY, maxY));
}

bool enemyPositionBlocked(const QPointF &position, qreal radius, const GameState &state) {
    return std::any_of(state.obstacles.cbegin(), state.obstacles.cend(), [&](const ObstacleState &obstacle) {
        return circleIntersectsObstacle(position, radius, obstacle);
    });
}

QPointF moveEnemyToward(const QPointF &start, const QPointF &target, qreal maxStep, const EnemyState &enemy,
                        const GameState &state, const QRectF &playableBounds) {
    if (maxStep <= 0.0) {
        return start;
    }
    const QPointF delta = target - start;
    const qreal distanceSquared = delta.x() * delta.x() + delta.y() * delta.y();
    if (distanceSquared <= 0.0001) {
        return start;
    }
    const qreal distance = std::sqrt(distanceSquared);
    const qreal step = std::min(distance, maxStep);
    const qreal desiredAngle = std::atan2(delta.y(), delta.x());
    constexpr qreal kPi = 3.14159265358979323846;
    constexpr qreal kAngleOffsets[] = {0.0,    15.0,  -15.0,  30.0,  -30.0,  45.0,  -45.0,  60.0,
                                       -60.0,  75.0,  -75.0,  90.0,  -90.0,  105.0, -105.0, 120.0,
                                       -120.0, 135.0, -135.0, 150.0, -150.0, 165.0, -165.0, 180.0};
    constexpr qreal kStepScales[] = {1.0, 0.72, 0.46, 0.30, 0.18, 0.10};
    const qreal radius = enemyObstacleRadius(enemy.kind);

    for (qreal stepScale : kStepScales) {
        const qreal scaledStep = step * stepScale;
        if (scaledStep <= 0.01) {
            continue;
        }
        bool found = false;
        QPointF best = start;
        qreal bestScore = 0.0;
        for (qreal offset : kAngleOffsets) {
            const qreal radians = desiredAngle + offset * (kPi / 180.0);
            const QPointF candidate = clampEnemyToPlayableBounds(
                start + QPointF(std::cos(radians) * scaledStep, std::sin(radians) * scaledStep), enemy.kind,
                playableBounds);
            if (enemyPositionBlocked(candidate, radius, state)) {
                continue;
            }
            const QPointF remain = target - candidate;
            const qreal remainSquared = remain.x() * remain.x() + remain.y() * remain.y();
            const QPointF move = candidate - start;
            const qreal moveLength = std::hypot(move.x(), move.y());
            if (moveLength <= 0.001) {
                continue;
            }
            const qreal alignment = (move.x() * delta.x() + move.y() * delta.y()) / (moveLength * distance);
            const qreal progress = distanceSquared - remainSquared;
            const qreal score = remainSquared - progress * 0.40 + (1.0 - alignment) * 12.0 + std::abs(offset) * 0.004;
            if (!found || score < bestScore) {
                found = true;
                best = candidate;
                bestScore = score;
            }
        }
        if (found) {
            return best;
        }
    }
    return start;
}

EnemyRuntime makeEnemyRuntime(const EnemyState &enemy, qint64 nowMs, std::mt19937 &randomEngine) {
    EnemyRuntime runtime;
    runtime.actorId = enemy.id;
    runtime.roamTarget = enemy.pose.worldPosition;
    runtime.dodgeTarget = enemy.pose.worldPosition;
    runtime.nextAttackAtMs = nowMs + std::uniform_int_distribution<int>(220, 840)(randomEngine);
    if (enemy.kind == EnemyKind::SnowApeKing) {
        runtime.nextAttackAtMs = nowMs + 800;
        runtime.nextRepositionAtMs = nowMs + 200;
    }
    return runtime;
}

EnemyRuntime *findEnemyRuntime(std::vector<EnemyRuntime> &runtimes, EntityId id) {
    const auto found = std::find_if(runtimes.begin(), runtimes.end(),
                                    [id](const EnemyRuntime &runtime) { return runtime.actorId == id; });
    return found == runtimes.end() ? nullptr : &*found;
}

const EnemyRuntime *findEnemyRuntime(const std::vector<EnemyRuntime> &runtimes, EntityId id) {
    const auto found = std::find_if(runtimes.cbegin(), runtimes.cend(),
                                    [id](const EnemyRuntime &runtime) { return runtime.actorId == id; });
    return found == runtimes.cend() ? nullptr : &*found;
}

std::size_t aliveCountForTier(const GameState &state, EnemyTier tier) {
    return static_cast<std::size_t>(
        std::count_if(state.enemies.cbegin(), state.enemies.cend(),
                      [tier](const EnemyState &enemy) { return enemy.tier == tier && enemy.alive && enemy.hp > 0; }));
}

void updateEnemyVisibility(GameState &state, const LevelDefinition &level) {
    std::vector<std::size_t> visibleNormal;
    std::vector<std::size_t> visibleElite;
    std::optional<std::size_t> visibleBoss;
    for (std::size_t index = 0; index < state.enemies.size(); ++index) {
        EnemyState &enemy = state.enemies[index];
        enemy.visible = enemy.alive && enemy.hp > 0 && isEnemyInsideCamera(enemy, state.camera);
        if (!enemy.visible) {
            continue;
        }
        switch (enemy.tier) {
        case EnemyTier::Normal:
            visibleNormal.push_back(index);
            break;
        case EnemyTier::Elite:
            visibleElite.push_back(index);
            break;
        case EnemyTier::Boss:
            if (!visibleBoss) {
                visibleBoss = index;
            } else {
                enemy.visible = false;
            }
            break;
        }
    }

    const bool bossVisible = visibleBoss.has_value();
    const int normalLimit = bossVisible ? level.wave.normalVisibleLimitWithBoss : level.wave.normalVisibleLimit;
    const int eliteLimit = bossVisible ? level.wave.eliteVisibleLimitWithBoss : level.wave.eliteVisibleLimit;
    const auto retainNearest = [&state](std::vector<std::size_t> &indices, int limit) {
        std::stable_sort(indices.begin(), indices.end(), [&state](std::size_t left, std::size_t right) {
            const QPointF leftDelta = state.enemies[left].pose.worldPosition - state.player.pose.worldPosition;
            const QPointF rightDelta = state.enemies[right].pose.worldPosition - state.player.pose.worldPosition;
            const qreal leftDistance = leftDelta.x() * leftDelta.x() + leftDelta.y() * leftDelta.y();
            const qreal rightDistance = rightDelta.x() * rightDelta.x() + rightDelta.y() * rightDelta.y();
            return leftDistance < rightDistance;
        });
        const std::size_t keep = static_cast<std::size_t>(std::max(0, limit));
        for (std::size_t i = keep; i < indices.size(); ++i) {
            state.enemies[indices[i]].visible = false;
        }
    };
    retainNearest(visibleNormal, normalLimit);
    retainNearest(visibleElite, eliteLimit);
}

QPointF clampDropToLevel(QPointF position, const LevelDefinition &level) {
    return QPointF(std::clamp(position.x(), level.playableBounds.left(), level.playableBounds.right()),
                   std::clamp(position.y(), level.playableBounds.top(), level.playableBounds.bottom()));
}

void resolveDropOutsideObstacles(DropState &drop, const GameState &state, const LevelDefinition &level) {
    QPointF position = drop.worldPosition;
    for (int iteration = 0; iteration < kMaxSpawnPushOutIterations; ++iteration) {
        const ObstacleState *hit = nullptr;
        ObstacleAabb bounds;
        for (const ObstacleState &obstacle : state.obstacles) {
            if (circleIntersectsObstacle(position, kDropCollisionRadius, obstacle)) {
                hit = &obstacle;
                bounds = obstacleCollisionBounds(obstacle.definition);
                break;
            }
        }
        if (!hit) {
            break;
        }
        const qreal nearestX = std::clamp(position.x(), bounds.minX, bounds.maxX);
        const qreal nearestY = std::clamp(position.y(), bounds.minY, bounds.maxY);
        const QPointF outward(position.x() - nearestX, position.y() - nearestY);
        const qreal distance = std::hypot(outward.x(), outward.y());
        if (distance > 0.0001) {
            position += outward / distance * (kDropCollisionRadius - distance + kSpawnPushOutEpsilon);
        } else {
            const qreal left = std::abs(position.x() - bounds.minX);
            const qreal right = std::abs(bounds.maxX - position.x());
            const qreal top = std::abs(position.y() - bounds.minY);
            const qreal bottom = std::abs(bounds.maxY - position.y());
            const qreal minDistance = std::min({left, right, top, bottom});
            const qreal offset = kDropCollisionRadius + kSpawnPushOutEpsilon;
            if (minDistance == left) {
                position.setX(bounds.minX - offset);
            } else if (minDistance == right) {
                position.setX(bounds.maxX + offset);
            } else if (minDistance == top) {
                position.setY(bounds.minY - offset);
            } else {
                position.setY(bounds.maxY + offset);
            }
        }
        position = clampDropToLevel(position, level);
    }
    drop.worldPosition = position;
    if (enemyPositionBlocked(position, kDropCollisionRadius, state)) {
        drop.worldVelocity = QPointF();
    }
}

void spawnSingleDrop(GameState &state, EntityId &nextEntityId, std::mt19937 &randomEngine, const LevelDefinition &level,
                     DropKind kind, QPointF position, int value) {
    if (state.drops.size() >= static_cast<std::size_t>(kDropMaxCount)) {
        const auto inactive =
            std::find_if(state.drops.begin(), state.drops.end(), [](const DropState &drop) { return !drop.active; });
        if (inactive == state.drops.end()) {
            return;
        }
        state.drops.erase(inactive);
    }
    EntityId id = 0;
    if (!takeEntityId(nextEntityId, id)) {
        return;
    }
    constexpr qreal kPi = 3.14159265358979323846;
    const qreal angle = static_cast<qreal>(std::uniform_int_distribution<int>(0, 359)(randomEngine)) * kPi / 180.0;
    const qreal speed = std::uniform_real_distribution<qreal>(1.0, 3.0)(randomEngine);
    DropState drop;
    drop.id = id;
    drop.kind = kind;
    drop.worldPosition = clampDropToLevel(position, level);
    drop.worldVelocity = QPointF(std::cos(angle) * speed, std::sin(angle) * speed);
    drop.value = value;
    drop.settleStepsRemaining = std::uniform_int_distribution<int>(16, 34)(randomEngine);
    drop.active = true;
    resolveDropOutsideObstacles(drop, state, level);
    state.drops.push_back(drop);
}

void spawnDropsOnEnemyDeath(GameState &state, EntityId &nextEntityId, std::mt19937 &randomEngine,
                            const LevelDefinition &level, const EnemyState &enemy) {
    int recoverChance = 0;
    int energyChance = 0;
    int lifeChance = 0;
    switch (enemy.tier) {
    case EnemyTier::Normal:
        recoverChance = 3;
        energyChance = 10;
        lifeChance = 7;
        break;
    case EnemyTier::Elite:
    case EnemyTier::Boss:
        recoverChance = 5;
        energyChance = 10;
        lifeChance = 10;
        break;
    }
    const int roll = std::uniform_int_distribution<int>(0, 99)(randomEngine);
    if (roll < recoverChance) {
        spawnSingleDrop(state, nextEntityId, randomEngine, level, DropKind::RecoverPotion, enemy.pose.worldPosition, 0);
        return;
    }
    if (roll < recoverChance + energyChance) {
        spawnSingleDrop(state, nextEntityId, randomEngine, level, DropKind::EnergyPotion, enemy.pose.worldPosition, 0);
        return;
    }
    if (roll < recoverChance + energyChance + lifeChance) {
        QPointF position = enemy.pose.worldPosition;
        if (enemy.tier == EnemyTier::Boss) {
            QPointF direction = state.player.pose.worldPosition - position;
            const qreal length = std::hypot(direction.x(), direction.y());
            if (length > 0.001) {
                direction /= length;
            } else {
                direction = QPointF(enemy.pose.faceRight ? 1.0 : -1.0, 0.0);
            }
            position += direction * (kBossCollisionRadius + kDropPickupRadius + 24.0);
        }
        spawnSingleDrop(state, nextEntityId, randomEngine, level, DropKind::LifePotion, position, 0);
        return;
    }
    const int count = enemy.tier == EnemyTier::Boss    ? kDropEnergyCountBoss
                      : enemy.tier == EnemyTier::Elite ? kDropEnergyCountElite
                                                       : kDropEnergyCountNormal;
    const int value = enemy.tier == EnemyTier::Boss ? 3 : 1;
    for (int index = 0; index < count; ++index) {
        spawnSingleDrop(state, nextEntityId, randomEngine, level, DropKind::Energy, enemy.pose.worldPosition, value);
    }
}

bool spawnEnemyProjectile(GameState &state, EntityId &nextEntityId, EnemyKind sourceKind, const QPointF &origin,
                          QPointF direction, qreal speedScale, qint64 nowMs, qint64 hitDelayMs, int damage) {
    constexpr std::size_t kEnemyProjectileMaxCount = 1024;
    constexpr qreal kUnitDirectionRoundingTolerance = 1e-9;
    if (state.attacks.size() >= kEnemyProjectileMaxCount || damage <= 0) {
        return true;
    }
    const qreal length = std::hypot(direction.x(), direction.y());
    // Keep the legacy one-unit minimum while tolerating double precision rounding on unit vectors.
    if (length < 1.0 - kUnitDirectionRoundingTolerance) {
        return true;
    }
    const qreal baseSpeed = sourceKind == EnemyKind::SnowApeKing ? 9.0 : 7.0;
    const QPointF velocity = direction / length * (baseSpeed * speedScale);
    EntityId id = 0;
    if (!takeEntityId(nextEntityId, id)) {
        return false;
    }
    AttackView projectile;
    projectile.id = id;
    projectile.kind = sourceKind == EnemyKind::SnowApeKing ? AttackKind::BossCrossBullet : AttackKind::MinerBullet;
    projectile.worldPosition = origin;
    projectile.worldVelocity = velocity;
    projectile.angleDegrees = std::atan2(velocity.y(), velocity.x()) * 180.0 / 3.14159265358979323846;
    projectile.startedAtMs = nowMs;
    projectile.hitArmedAtMs = saturatingAdd(nowMs, hitDelayMs);
    projectile.damage = damage;
    state.attacks.push_back(projectile);
    return true;
}

bool isLoveProjectile(AttackKind kind) {
    return kind == AttackKind::LoveBullet || kind == AttackKind::LoveUltimateBullet;
}

bool isPlayerProjectile(AttackKind kind) {
    return kind == AttackKind::PlayerBullet || isLoveProjectile(kind) || kind == AttackKind::SunSwordQi;
}

bool tryEnemyDodge(EnemyState &enemy, EnemyRuntime &runtime, const GameState &state, const LevelDefinition &level,
                   qint64 nowMs) {
    const qreal dxToPlayer = state.player.pose.worldPosition.x() - enemy.pose.worldPosition.x();
    const qreal dyToPlayer = state.player.pose.worldPosition.y() - enemy.pose.worldPosition.y();
    if (enemy.kind == EnemyKind::SnowApe &&
        dxToPlayer * dxToPlayer + dyToPlayer * dyToPlayer <
            kSnowApeProjectileDodgeMinDistance * kSnowApeProjectileDodgeMinDistance) {
        return false;
    }
    const qreal detectRadius = enemy.kind == EnemyKind::Miner     ? 320.0
                               : enemy.kind == EnemyKind::SnowApe ? 260.0
                                                                  : 380.0;
    const qreal laneHalfWidth = enemy.kind == EnemyKind::Miner ? 30.0 : enemy.kind == EnemyKind::SnowApe ? 26.0 : 34.0;
    const qreal predictionFrames = enemy.kind == EnemyKind::Miner     ? 12.0
                                   : enemy.kind == EnemyKind::SnowApe ? 10.0
                                                                      : 13.0;
    const qreal dodgeStep = enemy.kind == EnemyKind::Miner ? 12.0 : enemy.kind == EnemyKind::SnowApe ? 10.0 : 14.0;
    for (const AttackView &projectile : state.attacks) {
        if (!isPlayerProjectile(projectile.kind)) {
            continue;
        }
        const QPointF relative = enemy.pose.worldPosition - projectile.worldPosition;
        if (relative.x() * relative.x() + relative.y() * relative.y() > detectRadius * detectRadius) {
            continue;
        }
        const qreal speedSquared = projectile.worldVelocity.x() * projectile.worldVelocity.x() +
                                   projectile.worldVelocity.y() * projectile.worldVelocity.y();
        if (speedSquared < 0.01) {
            continue;
        }
        const qreal t =
            (relative.x() * projectile.worldVelocity.x() + relative.y() * projectile.worldVelocity.y()) / speedSquared;
        if (t < 0.0 || t > predictionFrames) {
            continue;
        }
        const QPointF closest = projectile.worldPosition + projectile.worldVelocity * t;
        const QPointF miss = enemy.pose.worldPosition - closest;
        if (miss.x() * miss.x() + miss.y() * miss.y() > laneHalfWidth * laneHalfWidth) {
            continue;
        }
        QPointF perpendicular(-projectile.worldVelocity.y(), projectile.worldVelocity.x());
        const qreal length = std::hypot(perpendicular.x(), perpendicular.y());
        if (length < 0.01) {
            continue;
        }
        perpendicular /= length;
        if (miss.x() * perpendicular.x() + miss.y() * perpendicular.y() < 0.0) {
            perpendicular = -perpendicular;
        }
        QPointF target = enemy.pose.worldPosition + perpendicular * dodgeStep;
        target = clampEnemyToPlayableBounds(target, enemy.kind, level.playableBounds);
        if (std::hypot(target.x() - enemy.pose.worldPosition.x(), target.y() - enemy.pose.worldPosition.y()) < 0.01) {
            continue;
        }
        runtime.dodging = true;
        runtime.dodgeTarget = target;
        enemy.pose.faceRight = perpendicular.x() >= 0.0;
        return true;
    }
    Q_UNUSED(nowMs);
    return false;
}

void applyPlayerDamage(GameState &state, int damage, qint64 nowMs, EntityId &moonChargeEffectId,
                       PlayerRuntime &playerRuntime, std::mt19937 &randomEngine) {
    if (damage <= 0 || state.player.hp <= 0) {
        return;
    }
    int remaining = damage;
    if (state.player.armor > 0) {
        const int absorbed = std::min(state.player.armor, remaining);
        state.player.armor -= absorbed;
        remaining -= absorbed;
    }
    state.player.hp = std::max(0, state.player.hp - remaining);
    playerRuntime.lastDamageAtMs = nowMs;
    playerRuntime.armorRegenTickAtMs = 0;
    if (state.player.character == CharacterId::Love && state.player.hp > 0 && state.player.armor == 0 &&
        !playerRuntime.pendingLovePurify &&
        std::none_of(state.effects.cbegin(), state.effects.cend(),
                     [nowMs](const EffectView &effect) {
                         return effect.kind == EffectKind::LovePurify && effect.endsAtMs > nowMs;
                     }) &&
        std::uniform_int_distribution<int>(0, 99)(randomEngine) < kLovePurifyChancePercent) {
        playerRuntime.pendingLovePurify = true;
        playerRuntime.lovePurifyTriggeredAtMs = nowMs;
    }
    if (state.player.hp == 0) {
        setActorAction(state.player.pose, ActorAction::Dead, nowMs);
        state.player.dashing = false;
        state.player.charging = false;
        state.player.chargeStartedAtMs.reset();
        state.player.ultimateActive = false;
        state.player.ultimateEndsAtMs.reset();
        Q_UNUSED(moonChargeEffectId);
    }
}

void enqueueBossBarrage(EnemyRuntime &runtime, int type) {
    if (runtime.bossBarrageQueue.size() >= static_cast<std::size_t>(kBossCrossBarrageQueueMax)) {
        runtime.bossBarrageQueue.pop_front();
    }
    runtime.bossBarrageQueue.push_back(type);
}

void spawnBossThresholdPotion(GameState &state, EntityId &nextEntityId, std::mt19937 &randomEngine,
                              const LevelDefinition &level, const EnemyState &boss) {
    const int roll = std::uniform_int_distribution<int>(0, 99)(randomEngine);
    const int recoverChance = 5;
    const int energyChance = 10;
    const int lifeChance = 10;
    if (roll < recoverChance) {
        spawnSingleDrop(state, nextEntityId, randomEngine, level, DropKind::RecoverPotion, boss.pose.worldPosition, 0);
    } else if (roll < recoverChance + energyChance) {
        spawnSingleDrop(state, nextEntityId, randomEngine, level, DropKind::EnergyPotion, boss.pose.worldPosition, 0);
    } else if (roll < recoverChance + energyChance + lifeChance) {
        QPointF direction = state.player.pose.worldPosition - boss.pose.worldPosition;
        const qreal length = std::hypot(direction.x(), direction.y());
        if (length > 0.001) {
            direction /= length;
        } else {
            direction = QPointF(boss.pose.faceRight ? 1.0 : -1.0, 0.0);
        }
        const QPointF dropPosition =
            boss.pose.worldPosition + direction * (kBossCollisionRadius + kDropPickupRadius + 24.0);
        spawnSingleDrop(state, nextEntityId, randomEngine, level, DropKind::LifePotion, dropPosition, 0);
    }
}

void applyEnemyDamage(GameState &state, EnemyState &enemy, EnemyRuntime *runtime, int damage, qint64 nowMs,
                      EntityId &nextEntityId, std::mt19937 &randomEngine, const LevelDefinition &level) {
    if (damage <= 0 || !enemy.alive || enemy.hp <= 0) {
        return;
    }
    const int previousHp = enemy.hp;
    enemy.hp = std::max(0, enemy.hp - damage);
    if (enemy.tier == EnemyTier::Elite && enemy.hp > 0 && enemy.hp <= enemy.maxHp / 2) {
        enemy.breakStateActive = true;
    }
    if (enemy.tier == EnemyTier::Boss && runtime && enemy.hp > 0) {
        const int hpLost = enemy.maxHp - enemy.hp;
        const int step = kBossCrossBarrageHpStep;
        int nextThreshold = ((runtime->bossCrossBarrageLastHpLoss / step) + 1) * step;
        while (nextThreshold <= hpLost) {
            spawnBossThresholdPotion(state, nextEntityId, randomEngine, level, enemy);
            enqueueBossBarrage(*runtime, nextThreshold % kBossCrossSpiralHpStep == 0 ? 2 : 1);
            nextThreshold += step;
        }
        runtime->bossCrossBarrageLastHpLoss = hpLost;
    }
    if (enemy.hp == 0) {
        enemy.alive = false;
        enemy.breakStateActive = false;
        setActorAction(enemy.pose, ActorAction::Dead, nowMs);
        spawnDropsOnEnemyDeath(state, nextEntityId, randomEngine, level, enemy);
        if (runtime) {
            runtime->attackPhase = EnemyAttackPhase::Idle;
            runtime->bossRoaring = false;
            runtime->bossSpikePending = false;
            runtime->bossCrossJumping = false;
            runtime->bossCrossSpiralActive = false;
            runtime->bossCrossSpiralBurstsRemaining = 0;
            runtime->bossBarrageQueue.clear();
        }
    } else if (previousHp != enemy.hp && enemy.kind == EnemyKind::SnowApe) {
        // Elite fracture affects subsequent movement speed; state is surfaced for rendering in EnemyState.
    }
    if (enemy.alive && enemy.hp > 0 && runtime && state.player.character == CharacterId::Moon &&
        std::uniform_int_distribution<int>(0, 99)(randomEngine) < kMoonMagicCageChancePercent) {
        if (runtime->moonCageEndsAtMs <= nowMs) {
            if (runtime->nextAttackAtMs > nowMs) {
                runtime->nextAttackAtMs =
                    saturatingAdd(nowMs, (runtime->nextAttackAtMs - nowMs) * kMoonMagicCageAttackIntervalMultiplier);
            }
            if (runtime->bossPhaseEndsAtMs > nowMs) {
                runtime->bossPhaseEndsAtMs =
                    saturatingAdd(nowMs, (runtime->bossPhaseEndsAtMs - nowMs) * kMoonMagicCageAttackIntervalMultiplier);
            }
        }
        runtime->moonCageEndsAtMs = saturatingAdd(nowMs, kMoonMagicCageDurationMs);
        EffectView *cage = findEffect(state, runtime->moonCageEffectId);
        if (!cage) {
            EntityId effectId = 0;
            if (takeEntityId(nextEntityId, effectId)) {
                EffectView effect;
                effect.id = effectId;
                effect.kind = EffectKind::MoonCage;
                effect.phase = EffectPhase::Active;
                effect.worldPosition = enemy.pose.worldPosition;
                effect.startedAtMs = nowMs;
                effect.endsAtMs = runtime->moonCageEndsAtMs;
                state.effects.push_back(effect);
                runtime->moonCageEffectId = effectId;
            }
        } else {
            cage->phase = EffectPhase::Active;
            cage->worldPosition = enemy.pose.worldPosition;
            cage->startedAtMs = nowMs;
            cage->endsAtMs = runtime->moonCageEndsAtMs;
        }
    }
}

void updateEnemyFacing(EnemyState &enemy, const QPointF &target) {
    const qreal deltaX = target.x() - enemy.pose.worldPosition.x();
    if (deltaX > 18.0) {
        enemy.pose.faceRight = true;
    } else if (deltaX < -18.0) {
        enemy.pose.faceRight = false;
    }
}

QPointF chooseEnemyRoamTarget(const EnemyState &enemy, const GameState &state, const LevelDefinition &level,
                              std::mt19937 &randomEngine, int minimumDistance, int maximumDistance,
                              bool mineRoamNearSelf) {
    int directionX = std::uniform_int_distribution<int>(-100, 100)(randomEngine);
    int directionY = std::uniform_int_distribution<int>(-100, 100)(randomEngine);
    if (directionX == 0 && directionY == 0) {
        directionX = 1;
    }
    const qreal length = std::hypot(static_cast<qreal>(directionX), static_cast<qreal>(directionY));
    const int distance = std::uniform_int_distribution<int>(minimumDistance, maximumDistance)(randomEngine);
    const qreal multiplier = mineRoamNearSelf ? 0.5 : 1.0;
    const QPointF origin = mineRoamNearSelf ? enemy.pose.worldPosition : state.player.pose.worldPosition;
    return clampEnemyToPlayableBounds(origin + QPointF(static_cast<qreal>(directionX) / length * distance * multiplier,
                                                       static_cast<qreal>(directionY) / length * distance * multiplier),
                                      enemy.kind, level.playableBounds);
}

void resolveEnemyPosition(EnemyState &enemy, const GameState &state, const LevelDefinition &level) {
    QPointF candidate = clampEnemyToPlayableBounds(enemy.pose.worldPosition, enemy.kind, level.playableBounds);
    if (resolveSpawnOutsideObstacles(candidate, enemy.kind, state, level.playableBounds)) {
        enemy.pose.worldPosition = clampEnemyToPlayableBounds(candidate, enemy.kind, level.playableBounds);
    } else {
        enemy.pose.worldPosition =
            clampEnemyToPlayableBounds(enemy.pose.worldPosition, enemy.kind, level.playableBounds);
    }
}

void moveEnemyTo(EnemyState &enemy, const QPointF &target, qreal maxStep, const GameState &state,
                 const LevelDefinition &level) {
    enemy.pose.worldPosition =
        moveEnemyToward(enemy.pose.worldPosition, target, maxStep, enemy, state, level.playableBounds);
    resolveEnemyPosition(enemy, state, level);
}

bool enemyIsOnScreen(const EnemyState &enemy, const CameraState &camera) { return isEnemyInsideCamera(enemy, camera); }

void spawnIceSpikeRow(GameState &state, std::vector<EffectRuntime> &effectRuntime, EntityId &nextEntityId,
                      const EnemyState &boss, QPointF direction, qint64 nowMs) {
    const qreal length = std::hypot(direction.x(), direction.y());
    if (length < 0.01) {
        return;
    }
    direction /= length;
    const qreal left = state.camera.worldTopLeft.x();
    const qreal top = state.camera.worldTopLeft.y();
    const qreal right = left + state.camera.logicalSize.width();
    const qreal bottom = top + state.camera.logicalSize.height();
    const QPointF origin(boss.pose.worldPosition.x(), boss.pose.worldPosition.y() + 66.0);
    qreal maxDistance = std::numeric_limits<qreal>::max();
    const auto considerBoundary = [&maxDistance](qreal boundary, qreal originValue, qreal directionValue) {
        if (std::abs(directionValue) < 0.0001) {
            return;
        }
        const qreal distance = (boundary - originValue) / directionValue;
        if (distance > 0.0 && distance < maxDistance) {
            maxDistance = distance;
        }
    };
    considerBoundary(left, origin.x(), direction.x());
    considerBoundary(right, origin.x(), direction.x());
    considerBoundary(top, origin.y(), direction.y());
    considerBoundary(bottom, origin.y(), direction.y());
    if (!std::isfinite(static_cast<double>(maxDistance)) || maxDistance < kBossSpikeSpacing * 0.6) {
        maxDistance = std::max(state.camera.logicalSize.width(), state.camera.logicalSize.height());
    }

    state.effects.erase(std::remove_if(state.effects.begin(), state.effects.end(),
                                       [](const EffectView &effect) { return effect.kind == EffectKind::IceSpikeRow; }),
                        state.effects.end());
    effectRuntime.erase(std::remove_if(effectRuntime.begin(), effectRuntime.end(),
                                       [&state](const EffectRuntime &runtime) {
                                           return std::none_of(state.effects.cbegin(), state.effects.cend(),
                                                               [&runtime](const EffectView &effect) {
                                                                   return effect.id == runtime.effectId;
                                                               });
                                       }),
                        effectRuntime.end());
    EntityId id = 0;
    if (!takeEntityId(nextEntityId, id)) {
        return;
    }
    EffectView row;
    row.id = id;
    row.kind = EffectKind::IceSpikeRow;
    row.phase = EffectPhase::Telegraph;
    row.worldPosition = origin;
    row.direction = direction;
    row.worldSize = QSizeF(maxDistance, kBossSpikeSpacing);
    row.startedAtMs = nowMs;
    row.endsAtMs = saturatingAdd(nowMs, kBossSpikeRowDurationMs + kBossSpikeRowHoldMs);
    row.revealedCount = 1;
    state.effects.push_back(row);
    effectRuntime.push_back({id, 0.0, saturatingAdd(nowMs, kBossSpikeSpawnIntervalMs), false});
}

bool spawnShockwave(GameState &state, std::vector<EffectRuntime> &effectRuntime, EntityId &nextEntityId, QPointF center,
                    bool empowered, qint64 nowMs) {
    EntityId id = 0;
    if (!takeEntityId(nextEntityId, id)) {
        return false;
    }
    EffectView wave;
    wave.id = id;
    wave.kind = empowered ? EffectKind::EmpoweredShockwave : EffectKind::Shockwave;
    wave.phase = EffectPhase::Telegraph;
    wave.worldPosition = center;
    wave.radius = empowered ? kEmpoweredShockwaveTelegraphRadius : kNormalShockwaveTelegraphRadius;
    wave.startedAtMs = nowMs;
    const qint64 delay = empowered ? kEmpoweredShockwaveLockDelayMs : kNormalShockwaveLockDelayMs;
    const qreal maxRadius = empowered ? kEmpoweredShockwaveMaxRadius : kNormalShockwaveMaxRadius;
    const qreal speed = empowered ? kEmpoweredShockwaveExpandSpeed : kNormalShockwaveExpandSpeed;
    const qint64 expansionSteps = static_cast<qint64>(std::ceil((maxRadius - wave.radius) / speed));
    wave.endsAtMs = saturatingAdd(nowMs, delay + expansionSteps * 30);
    state.effects.push_back(wave);
    effectRuntime.push_back({id, wave.radius, 0, false});
    return true;
}

void updateMeleeEnemy(EnemyState &enemy, EnemyRuntime &runtime, GameState &state,
                      std::vector<EffectRuntime> &effectRuntime, EntityId &nextEntityId, const LevelDefinition &level,
                      qint64 nowMs, bool attackEnabled, std::mt19937 &randomEngine) {
    const QPointF player = state.player.pose.worldPosition;
    const QPointF delta = player - enemy.pose.worldPosition;
    const qreal distanceSquared = delta.x() * delta.x() + delta.y() * delta.y();
    if (!attackEnabled) {
        runtime.attackPhase = EnemyAttackPhase::Idle;
        runtime.dodging = false;
        enemy.pose.action = ActorAction::Idle;
        runtime.sawPlayer = true;
        return;
    }
    if (runtime.attackPhase == EnemyAttackPhase::Windup) {
        enemy.pose.action = ActorAction::AttackWindup;
        updateEnemyFacing(enemy, player);
        if (nowMs >= runtime.attackPhaseEndsAtMs) {
            const QPointF charge = runtime.committedTarget - enemy.pose.worldPosition;
            const qreal chargeLength = std::hypot(charge.x(), charge.y());
            if (chargeLength >= 1.0) {
                runtime.attackPhase = EnemyAttackPhase::Charging;
                runtime.chargeStop = runtime.committedTarget - charge / chargeLength * kSnowApeAttackStopDistance;
                runtime.chargeStop = clampEnemyToPlayableBounds(runtime.chargeStop, enemy.kind, level.playableBounds);
                runtime.chargeVelocity = charge / chargeLength * 5.0;
                runtime.attackPhaseEndsAtMs = saturatingAdd(nowMs, 900);
                enemy.pose.action = ActorAction::Charge;
                enemy.pose.faceRight = runtime.chargeVelocity.x() >= 0.0;
            } else {
                runtime.attackPhase = EnemyAttackPhase::Idle;
                enemy.pose.action = ActorAction::Idle;
            }
        }
        return;
    }
    if (runtime.attackPhase == EnemyAttackPhase::Charging) {
        const QPointF before = enemy.pose.worldPosition;
        moveEnemyTo(enemy, runtime.chargeStop, enemyMoonCageMovementSpeed(runtime, nowMs, 5.0), state, level);
        enemy.pose.action = ActorAction::Charge;
        enemy.pose.faceRight = runtime.chargeVelocity.x() >= 0.0;
        const QPointF remaining = runtime.chargeStop - enemy.pose.worldPosition;
        if (std::hypot(remaining.x(), remaining.y()) <= 20.0 ||
            std::hypot(enemy.pose.worldPosition.x() - before.x(), enemy.pose.worldPosition.y() - before.y()) < 0.001 ||
            nowMs >= runtime.attackPhaseEndsAtMs) {
            runtime.attackPhase = EnemyAttackPhase::Slamming;
            runtime.attackPhaseEndsAtMs = saturatingAdd(nowMs, 680);
            runtime.committedTarget = player;
            enemy.pose.action = ActorAction::Slam;
        }
        return;
    }
    if (runtime.attackPhase == EnemyAttackPhase::Slamming) {
        enemy.pose.action = ActorAction::Slam;
        updateEnemyFacing(enemy, player);
        if (nowMs >= runtime.attackPhaseEndsAtMs) {
            const bool empowered = enemy.breakStateActive;
            spawnShockwave(state, effectRuntime, nextEntityId, player, empowered, nowMs);
            runtime.attackPhase = EnemyAttackPhase::Idle;
            enemy.pose.action = ActorAction::Idle;
        }
        return;
    }

    if (runtime.dodging) {
        const qreal speed = enemyMovementSpeedWithMoonCage(enemy, runtime, nowMs, 3.0);
        moveEnemyTo(enemy, runtime.dodgeTarget, speed, state, level);
        if (std::hypot(runtime.dodgeTarget.x() - enemy.pose.worldPosition.x(),
                       runtime.dodgeTarget.y() - enemy.pose.worldPosition.y()) < 0.01) {
            runtime.dodging = false;
        }
        enemy.pose.action = ActorAction::Walk;
        runtime.sawPlayer = true;
        return;
    }
    if (tryEnemyDodge(enemy, runtime, state, level, nowMs)) {
        runtime.nextRepositionAtMs = saturatingAdd(nowMs, 140);
        moveEnemyTo(enemy, runtime.dodgeTarget, enemyMoonCageMovementSpeed(runtime, nowMs, 3.0), state, level);
        enemy.pose.action = ActorAction::Walk;
        return;
    }
    if (distanceSquared <= kSnowApeAttackStartDistance * kSnowApeAttackStartDistance &&
        nowMs >= runtime.nextAttackAtMs) {
        runtime.attackPhase = EnemyAttackPhase::Windup;
        runtime.attackPhaseEndsAtMs = saturatingAdd(nowMs, 380);
        runtime.committedTarget = player;
        runtime.nextAttackAtMs = saturatingAdd(nowMs, 1650 * enemyAttackIntervalMultiplier(runtime, nowMs));
        enemy.pose.action = ActorAction::AttackWindup;
        updateEnemyFacing(enemy, player);
        return;
    }

    QPointF anchor = player;
    const qreal distance = std::sqrt(distanceSquared);
    if (distance > 0.01) {
        anchor -= delta / distance * kSnowApeAttackAnchorDistance;
    } else {
        anchor.setX(anchor.x() + (enemy.pose.faceRight ? -kSnowApeAttackAnchorDistance : kSnowApeAttackAnchorDistance));
    }
    anchor = clampEnemyToPlayableBounds(anchor, enemy.kind, level.playableBounds);
    const qreal maxStep = distanceSquared > kSnowApeMeleeCommitDistance * kSnowApeMeleeCommitDistance
                              ? enemyMovementSpeedWithMoonCage(enemy, runtime, nowMs, 3.0)
                          : distanceSquared > kSnowApeCloseHoldDistance * kSnowApeCloseHoldDistance
                              ? enemyMovementSpeedWithMoonCage(enemy, runtime, nowMs, 2.0)
                              : (enemy.breakStateActive ? 0.75 : 0.55);
    const QPointF before = enemy.pose.worldPosition;
    moveEnemyTo(enemy, anchor, maxStep, state, level);
    updateEnemyFacing(enemy, player);
    enemy.pose.action =
        std::hypot(enemy.pose.worldPosition.x() - before.x(), enemy.pose.worldPosition.y() - before.y()) > 0.01
            ? ActorAction::Walk
            : ActorAction::Idle;
    runtime.sawPlayer = true;
    Q_UNUSED(randomEngine);
}

void updateRangedEnemy(EnemyState &enemy, EnemyRuntime &runtime, GameState &state, EntityId &nextEntityId,
                       const LevelDefinition &level, qint64 nowMs, bool attackEnabled, std::mt19937 &randomEngine) {
    const QPointF player = state.player.pose.worldPosition;
    QPointF delta = player - enemy.pose.worldPosition;
    qreal distanceSquared = delta.x() * delta.x() + delta.y() * delta.y();
    if (runtime.dodging) {
        moveEnemyTo(enemy, runtime.dodgeTarget, enemyMoonCageMovementSpeed(runtime, nowMs, 4.0), state, level);
        if (std::hypot(runtime.dodgeTarget.x() - enemy.pose.worldPosition.x(),
                       runtime.dodgeTarget.y() - enemy.pose.worldPosition.y()) < 0.01) {
            runtime.dodging = false;
        }
    } else if (tryEnemyDodge(enemy, runtime, state, level, nowMs)) {
        runtime.nextRepositionAtMs = saturatingAdd(nowMs, 160);
        moveEnemyTo(enemy, runtime.dodgeTarget, enemyMoonCageMovementSpeed(runtime, nowMs, 4.0), state, level);
    } else if (distanceSquared < 340.0 * 340.0) {
        QPointF away;
        if (delta.x() > 5.0)
            away.setX(-1.0);
        else if (delta.x() < -5.0)
            away.setX(1.0);
        if (delta.y() > 5.0)
            away.setY(-1.0);
        else if (delta.y() < -5.0)
            away.setY(1.0);
        if (std::hypot(away.x(), away.y()) > 0.001) {
            away /= std::hypot(away.x(), away.y());
            moveEnemyTo(enemy, enemy.pose.worldPosition + away, enemyMoonCageMovementSpeed(runtime, nowMs, 1.0), state,
                        level);
        }
    } else {
        if (nowMs >= runtime.nextRepositionAtMs ||
            (std::abs(runtime.roamTarget.x() - enemy.pose.worldPosition.x()) < 12.0 &&
             std::abs(runtime.roamTarget.y() - enemy.pose.worldPosition.y()) < 12.0)) {
            runtime.roamTarget = chooseEnemyRoamTarget(enemy, state, level, randomEngine, 340, 620,
                                                       state.phase == BattlePhase::NormalFight);
            runtime.nextRepositionAtMs = saturatingAdd(nowMs, 850);
        }
        QPointF move;
        const QPointF toRoam = runtime.roamTarget - enemy.pose.worldPosition;
        if (toRoam.x() > 4.0)
            move.setX(1.0);
        else if (toRoam.x() < -4.0)
            move.setX(-1.0);
        if (toRoam.y() > 4.0)
            move.setY(1.0);
        else if (toRoam.y() < -4.0)
            move.setY(-1.0);
        if (distanceSquared > 620.0 * 620.0) {
            delta = player - enemy.pose.worldPosition;
            if (delta.x() > 8.0)
                move.setX(move.x() + 1.0);
            else if (delta.x() < -8.0)
                move.setX(move.x() - 1.0);
            if (delta.y() > 8.0)
                move.setY(move.y() + 1.0);
            else if (delta.y() < -8.0)
                move.setY(move.y() - 1.0);
        }
        for (const EnemyState &other : state.enemies) {
            if (other.id == enemy.id || !other.alive || other.hp <= 0 || other.kind != EnemyKind::Miner) {
                continue;
            }
            const QPointF away = enemy.pose.worldPosition - other.pose.worldPosition;
            const qreal separationDistance = std::hypot(away.x(), away.y());
            if (separationDistance < 0.5 || separationDistance > 180.0) {
                continue;
            }
            const qreal weight = (180.0 - separationDistance) / 180.0;
            move += away / separationDistance * (1.35 * weight);
        }
        const qreal moveLength = std::hypot(move.x(), move.y());
        if (moveLength > 1.0) {
            move /= moveLength;
        }
        moveEnemyTo(enemy, enemy.pose.worldPosition + move, enemyMoonCageMovementSpeed(runtime, nowMs, 1.0), state,
                    level);
    }
    updateEnemyFacing(enemy, player);
    if (runtime.nextAttackAtMs == 0 || std::abs(runtime.nextAttackAtMs - nowMs) > 60000) {
        runtime.nextAttackAtMs = saturatingAdd(nowMs, 420 * enemyAttackIntervalMultiplier(runtime, nowMs));
    }
    if (!runtime.sawPlayer) {
        runtime.nextAttackAtMs = saturatingAdd(nowMs, 620 * enemyAttackIntervalMultiplier(runtime, nowMs));
    }
    runtime.sawPlayer = true;
    bool fired = false;
    if (attackEnabled && nowMs >= runtime.nextAttackAtMs) {
        delta = player - enemy.pose.worldPosition;
        fired = spawnEnemyProjectile(state, nextEntityId, enemy.kind, enemy.pose.worldPosition, delta, 1.0, nowMs, 0,
                                     enemy.tier == EnemyTier::Normal ? 1 : 2);
        const int extra =
            enemy.kind == EnemyKind::Miner
                ? 380 + static_cast<int>((static_cast<unsigned int>(qRound(enemy.pose.worldPosition.x()) * 131) ^
                                          static_cast<unsigned int>(qRound(enemy.pose.worldPosition.y()) * 57) ^
                                          static_cast<unsigned int>(nowMs & 0x3FF)) %
                                         420U)
                : 0;
        runtime.nextAttackAtMs = saturatingAdd(nowMs, (2100 + extra) * enemyAttackIntervalMultiplier(runtime, nowMs));
    }
    enemy.pose.action = fired ? ActorAction::Attack : ActorAction::Walk;
    distanceSquared = delta.x() * delta.x() + delta.y() * delta.y();
    Q_UNUSED(distanceSquared);
}

void updateBossRoamTarget(EnemyState &enemy, EnemyRuntime &runtime, const LevelDefinition &level,
                          std::mt19937 &randomEngine) {
    int directionX = std::uniform_int_distribution<int>(-100, 100)(randomEngine);
    int directionY = std::uniform_int_distribution<int>(-100, 100)(randomEngine);
    if (directionX == 0 && directionY == 0) {
        directionX = 1;
    }
    const qreal length = std::hypot(static_cast<qreal>(directionX), static_cast<qreal>(directionY));
    const int distance = std::uniform_int_distribution<int>(140, 360)(randomEngine);
    runtime.roamTarget =
        clampEnemyToPlayableBounds(enemy.pose.worldPosition + QPointF(std::round(directionX / length * distance),
                                                                      std::round(directionY / length * distance)),
                                   enemy.kind, level.playableBounds);
}

void stabilizeBossFacing(EnemyState &enemy, EnemyRuntime &runtime, qreal moveX, qint64 nowMs) {
    if (std::abs(moveX) < kBossFacingFlipMinMoveX) {
        runtime.bossPendingFaceDirection = 0;
        runtime.bossPendingFaceFrames = 0;
        return;
    }
    const int desired = moveX > 0.0 ? 1 : -1;
    const int current = enemy.pose.faceRight ? 1 : -1;
    if (desired == current) {
        runtime.bossPendingFaceDirection = 0;
        runtime.bossPendingFaceFrames = 0;
        runtime.nextBossFaceFlipAtMs = nowMs;
        return;
    }
    if (desired == runtime.bossPendingFaceDirection) {
        ++runtime.bossPendingFaceFrames;
    } else {
        runtime.bossPendingFaceDirection = desired;
        runtime.bossPendingFaceFrames = 1;
    }
    if (runtime.bossPendingFaceFrames >= kBossFacingConfirmFrames && nowMs >= runtime.nextBossFaceFlipAtMs) {
        enemy.pose.faceRight = desired > 0;
        runtime.nextBossFaceFlipAtMs = saturatingAdd(nowMs, kBossFacingFlipCooldownMs);
        runtime.bossPendingFaceDirection = 0;
        runtime.bossPendingFaceFrames = 0;
    }
}

qint64 randomDuration(std::mt19937 &randomEngine, qint64 minimum, qint64 maximum) {
    return std::uniform_int_distribution<qint64>(minimum, maximum)(randomEngine);
}

void updateBossEnemy(EnemyState &enemy, EnemyRuntime &runtime, GameState &state,
                     std::vector<EffectRuntime> &effectRuntime, EntityId &nextEntityId, const LevelDefinition &level,
                     qint64 nowMs, bool attackEnabled, std::mt19937 &randomEngine) {
    const QPointF player = state.player.pose.worldPosition;
    const int attackMultiplier = enemyAttackIntervalMultiplier(runtime, nowMs);
    const auto scaledDuration = [attackMultiplier](qint64 duration) { return duration * attackMultiplier; };
    QPointF delta = player - enemy.pose.worldPosition;
    if (runtime.bossCrossJumping) {
        enemy.pose.action = ActorAction::Jump;
        updateEnemyFacing(enemy, player);
        runtime.sawPlayer = true;
        return;
    }
    if (!runtime.bossPressureActive) {
        runtime.bossPressureActive =
            std::abs(delta.x()) >= kBossViewChaseThresholdX || std::abs(delta.y()) >= kBossViewChaseThresholdY;
    } else if (std::abs(delta.x()) <= kBossViewReleaseThresholdX && std::abs(delta.y()) <= kBossViewReleaseThresholdY) {
        runtime.bossPressureActive = false;
    }
    if (runtime.bossPhaseEndsAtMs == 0) {
        runtime.bossWalkPhase = true;
        runtime.bossPhaseEndsAtMs =
            saturatingAdd(nowMs, scaledDuration(randomDuration(randomEngine, kBossWalkMinMs, kBossWalkMaxMs)));
    }
    if (nowMs >= runtime.bossPhaseEndsAtMs) {
        runtime.bossWalkPhase = !runtime.bossWalkPhase;
        if (runtime.bossWalkPhase) {
            updateBossRoamTarget(enemy, runtime, level, randomEngine);
            runtime.nextRepositionAtMs = saturatingAdd(nowMs, kBossRoamRefreshMs);
            runtime.bossPhaseEndsAtMs =
                saturatingAdd(nowMs, scaledDuration(randomDuration(randomEngine, kBossWalkMinMs, kBossWalkMaxMs)));
            if (attackEnabled) {
                runtime.bossRoaring = true;
                runtime.bossSpikePending = true;
                const qreal length = std::hypot(delta.x(), delta.y());
                runtime.bossRoarDirection =
                    length > 0.001 ? delta / length : QPointF(enemy.pose.faceRight ? 1.0 : -1.0, 0.0);
                runtime.attackPhaseEndsAtMs = saturatingAdd(nowMs, kBossRoarDurationMs);
            }
        } else {
            runtime.bossPhaseEndsAtMs =
                saturatingAdd(nowMs, scaledDuration(randomDuration(randomEngine, kBossIdleMinMs, kBossIdleMaxMs)));
        }
    }
    if (runtime.bossPressureActive) {
        if (!runtime.bossWalkPhase) {
            runtime.bossWalkPhase = true;
            runtime.bossPhaseEndsAtMs =
                saturatingAdd(nowMs, scaledDuration(randomDuration(randomEngine, kBossWalkMinMs, kBossWalkMaxMs)));
            updateBossRoamTarget(enemy, runtime, level, randomEngine);
            runtime.nextRepositionAtMs = saturatingAdd(nowMs, kBossRoamRefreshMs);
            if (attackEnabled) {
                runtime.bossRoaring = true;
                runtime.bossSpikePending = true;
                const qreal length = std::hypot(delta.x(), delta.y());
                runtime.bossRoarDirection =
                    length > 0.001 ? delta / length : QPointF(enemy.pose.faceRight ? 1.0 : -1.0, 0.0);
                runtime.attackPhaseEndsAtMs = saturatingAdd(nowMs, kBossRoarDurationMs);
            }
        } else if (runtime.bossPhaseEndsAtMs < nowMs + kBossPressureWalkMinMs) {
            runtime.bossPhaseEndsAtMs = saturatingAdd(nowMs, scaledDuration(kBossPressureWalkMinMs));
        }
    }
    if (!attackEnabled) {
        runtime.bossRoaring = false;
        runtime.bossSpikePending = false;
    }
    if (runtime.bossRoaring) {
        enemy.pose.action = ActorAction::Roar;
        if (runtime.bossRoarDirection.x() > 0.05)
            enemy.pose.faceRight = true;
        else if (runtime.bossRoarDirection.x() < -0.05)
            enemy.pose.faceRight = false;
        if (nowMs >= runtime.attackPhaseEndsAtMs) {
            runtime.bossRoaring = false;
            if (runtime.bossSpikePending) {
                delta = player - enemy.pose.worldPosition;
                const qreal length = std::hypot(delta.x(), delta.y());
                runtime.bossRoarDirection =
                    length > 0.001 ? delta / length : QPointF(enemy.pose.faceRight ? 1.0 : -1.0, 0.0);
                spawnIceSpikeRow(state, effectRuntime, nextEntityId, enemy, runtime.bossRoarDirection, nowMs);
                runtime.bossSpikePending = false;
            }
        }
        runtime.sawPlayer = true;
        return;
    }

    QPointF movement;
    if (runtime.bossWalkPhase) {
        if (nowMs >= runtime.nextRepositionAtMs ||
            (std::abs(runtime.roamTarget.x() - enemy.pose.worldPosition.x()) < 20.0 &&
             std::abs(runtime.roamTarget.y() - enemy.pose.worldPosition.y()) < 20.0)) {
            updateBossRoamTarget(enemy, runtime, level, randomEngine);
            runtime.nextRepositionAtMs = saturatingAdd(nowMs, kBossRoamRefreshMs);
        }
        const QPointF toRoam = runtime.roamTarget - enemy.pose.worldPosition;
        if (toRoam.x() > 4.0)
            movement.setX(2.0 * kBossRoamDriftScale);
        else if (toRoam.x() < -4.0)
            movement.setX(-2.0 * kBossRoamDriftScale);
        if (toRoam.y() > 4.0)
            movement.setY(2.0 * kBossRoamDriftScale);
        else if (toRoam.y() < -4.0)
            movement.setY(-2.0 * kBossRoamDriftScale);
        if (runtime.bossPressureActive) {
            const qreal distance = std::hypot(delta.x(), delta.y());
            if (distance > 1.0) {
                movement += delta / distance * (3.0 * kBossViewBiasScale);
            }
        }
    }
    const qreal moveLength = std::hypot(movement.x(), movement.y());
    const qreal movementSpeed = enemyMovementSpeedWithMoonCage(enemy, runtime, nowMs, 3.0);
    if (moveLength > movementSpeed) {
        movement *= movementSpeed / moveLength;
    }
    stabilizeBossFacing(enemy, runtime, movement.x(), nowMs);
    const QPointF before = enemy.pose.worldPosition;
    moveEnemyTo(enemy, before + movement, movementSpeed, state, level);
    const bool moved =
        std::hypot(enemy.pose.worldPosition.x() - before.x(), enemy.pose.worldPosition.y() - before.y()) > 0.05;
    if (!moved) {
        updateEnemyFacing(enemy, player);
    }
    enemy.pose.action = moved ? ActorAction::Walk : ActorAction::Idle;
    runtime.sawPlayer = true;
}

bool updateEnemyActors(GameState &state, const LevelDefinition &level, std::vector<EnemyRuntime> &runtimes,
                       std::vector<EffectRuntime> &effectRuntime, std::mt19937 &randomEngine, EntityId &nextEntityId,
                       qint64 nowMs) {
    updateEnemyVisibility(state, level);
    std::vector<std::size_t> minerAttackOrder;
    for (std::size_t index = 0; index < state.enemies.size(); ++index) {
        const EnemyState &enemy = state.enemies[index];
        if (enemy.visible && enemy.alive && enemy.hp > 0 && enemy.kind == EnemyKind::Miner) {
            minerAttackOrder.push_back(index);
        }
    }
    std::stable_sort(minerAttackOrder.begin(), minerAttackOrder.end(), [&state](std::size_t left, std::size_t right) {
        const QPointF a = state.enemies[left].pose.worldPosition - state.player.pose.worldPosition;
        const QPointF b = state.enemies[right].pose.worldPosition - state.player.pose.worldPosition;
        return a.x() * a.x() + a.y() * a.y() < b.x() * b.x() + b.y() * b.y();
    });
    std::vector<EntityId> attackEnabledMinerIds;
    for (std::size_t index = 0; index < std::min<std::size_t>(3, minerAttackOrder.size()); ++index) {
        attackEnabledMinerIds.push_back(state.enemies[minerAttackOrder[index]].id);
    }

    for (EnemyState &enemy : state.enemies) {
        EnemyRuntime *runtime = findEnemyRuntime(runtimes, enemy.id);
        if (!runtime) {
            return false;
        }
        if (!enemy.alive || enemy.hp <= 0) {
            enemy.hp = 0;
            enemy.alive = false;
            enemy.pose.action = ActorAction::Dead;
            runtime->attackPhase = EnemyAttackPhase::Idle;
            runtime->bossRoaring = false;
            continue;
        }
        resolveEnemyPosition(enemy, state, level);
        if (!enemy.visible || state.player.hp <= 0) {
            runtime->dodging = false;
            runtime->sawPlayer = false;
            if (enemy.kind == EnemyKind::SnowApe) {
                runtime->attackPhase = EnemyAttackPhase::Idle;
                enemy.pose.action = ActorAction::Idle;
            }
            continue;
        }
        const QPointF delta = state.player.pose.worldPosition - enemy.pose.worldPosition;
        const qreal distanceSquared = delta.x() * delta.x() + delta.y() * delta.y();
        const qreal trackingDistance = runtime->sawPlayer ? kEnemyLosePlayerDistance : kEnemyAcquirePlayerDistance;
        if (distanceSquared > trackingDistance * trackingDistance && enemy.kind != EnemyKind::SnowApeKing) {
            runtime->dodging = false;
            runtime->sawPlayer = false;
            if (enemy.kind == EnemyKind::SnowApe) {
                runtime->attackPhase = EnemyAttackPhase::Idle;
                enemy.pose.action = ActorAction::Idle;
            }
            continue;
        }
        const bool attackEnabled = enemy.tier == EnemyTier::Boss || enemy.kind != EnemyKind::Miner ||
                                   std::find(attackEnabledMinerIds.cbegin(), attackEnabledMinerIds.cend(), enemy.id) !=
                                       attackEnabledMinerIds.cend();
        if (enemy.kind == EnemyKind::SnowApeKing) {
            updateBossEnemy(enemy, *runtime, state, effectRuntime, nextEntityId, level, nowMs, attackEnabled,
                            randomEngine);
        } else if (enemy.kind == EnemyKind::SnowApe) {
            updateMeleeEnemy(enemy, *runtime, state, effectRuntime, nextEntityId, level, nowMs, attackEnabled,
                             randomEngine);
        } else {
            updateRangedEnemy(enemy, *runtime, state, nextEntityId, level, nowMs, attackEnabled, randomEngine);
        }
    }
    return true;
}

void updateDrops(GameState &state, const LevelDefinition &level) {
    const qreal pickupRadiusSquared = static_cast<qreal>(kDropPickupRadius * kDropPickupRadius);
    for (DropState &drop : state.drops) {
        if (!drop.active) {
            continue;
        }
        if (drop.settleStepsRemaining > 0) {
            drop.worldPosition += drop.worldVelocity;
            drop.worldVelocity *= kDropVelocityDamping;
            if (std::abs(drop.worldVelocity.x()) < kDropMinVelocity) {
                drop.worldVelocity.setX(0.0);
            }
            if (std::abs(drop.worldVelocity.y()) < kDropMinVelocity) {
                drop.worldVelocity.setY(0.0);
            }
            --drop.settleStepsRemaining;
            drop.worldPosition = clampDropToLevel(drop.worldPosition, level);
            resolveDropOutsideObstacles(drop, state, level);
        }
        const QPointF delta = drop.worldPosition - state.player.pose.worldPosition;
        if (state.player.hp <= 0 || delta.x() * delta.x() + delta.y() * delta.y() > pickupRadiusSquared) {
            continue;
        }
        switch (drop.kind) {
        case DropKind::Energy:
            state.player.energy = std::min(static_cast<float>(state.player.maxEnergy),
                                           state.player.energy + static_cast<float>(drop.value));
            break;
        case DropKind::RecoverPotion:
            state.player.energy = std::min(static_cast<float>(state.player.maxEnergy), state.player.energy + 30.0F);
            state.player.hp = std::min(state.player.maxHp, state.player.hp + 1);
            break;
        case DropKind::EnergyPotion:
            state.player.energy = std::min(static_cast<float>(state.player.maxEnergy), state.player.energy + 30.0F);
            break;
        case DropKind::LifePotion:
            state.player.hp = std::min(state.player.maxHp, state.player.hp + 2);
            break;
        }
        drop.active = false;
    }
    state.drops.erase(
        std::remove_if(state.drops.begin(), state.drops.end(), [](const DropState &drop) { return !drop.active; }),
        state.drops.end());
}

void resolvePlayerEnemyCollisions(GameState &state, const LevelDefinition &level) {
    for (const EnemyState &enemy : state.enemies) {
        if (!enemy.alive || enemy.hp <= 0) {
            continue;
        }
        const QPointF delta = state.player.pose.worldPosition - enemy.pose.worldPosition;
        const qreal distance = std::hypot(delta.x(), delta.y());
        const qreal minimum = kPlayerCollisionRadius + enemyCollisionRadius(enemy.kind);
        if (distance >= minimum) {
            continue;
        }
        QPointF direction = distance > 0.01 ? delta / distance : QPointF(enemy.pose.faceRight ? -1.0 : 1.0, 0.0);
        const qreal overlap = minimum - distance;
        const qreal scale = enemy.kind == EnemyKind::SnowApeKing ? 1.3 : 1.0;
        const QPointF previous = state.player.pose.worldPosition;
        QPointF candidate = clampPlayerToPlayableBounds(previous + direction * overlap * scale, level.playableBounds);
        candidate = resolvePlayerObstacleCollision(candidate, previous, state);
        state.player.pose.worldPosition = clampPlayerToPlayableBounds(candidate, level.playableBounds);
    }
}

void damageCrate(GameState &state, ObstacleState &obstacle, EntityId &nextEntityId, std::mt19937 &randomEngine,
                 const LevelDefinition &level) {
    if (obstacle.destroyed || !obstacle.definition.destructible || obstacle.definition.kind != ObstacleKind::Crate ||
        obstacle.hp <= 0) {
        return;
    }
    --obstacle.hp;
    if (obstacle.hp > 0) {
        return;
    }
    obstacle.hp = 0;
    obstacle.destroyed = true;
    const int roll = std::uniform_int_distribution<int>(0, 99)(randomEngine);
    if (roll < 10) {
        spawnSingleDrop(state, nextEntityId, randomEngine, level, DropKind::EnergyPotion,
                        obstacle.definition.worldPosition, 0);
    } else if (roll < 17) {
        spawnSingleDrop(state, nextEntityId, randomEngine, level, DropKind::LifePotion,
                        obstacle.definition.worldPosition, 0);
    }
}

bool projectileHitsObstacle(const QPointF &position, const ObstacleState &obstacle) {
    if (!obstacleBlocks(obstacle)) {
        return false;
    }
    const ObstacleAabb bounds = obstacleCollisionBounds(obstacle.definition);
    return position.x() >= bounds.minX && position.x() <= bounds.maxX && position.y() >= bounds.minY &&
           position.y() <= bounds.maxY;
}

void updateProjectiles(GameState &state, std::vector<EnemyRuntime> &runtimes, EntityId &nextEntityId,
                       std::mt19937 &randomEngine, const LevelDefinition &level, qint64 nowMs,
                       EntityId &moonChargeEffectId, PlayerRuntime &playerRuntime) {
    for (AttackView &attack : state.attacks) {
        attack.worldPosition += attack.worldVelocity;
        bool removed = attack.worldPosition.x() < level.playableBounds.left() ||
                       attack.worldPosition.x() > level.playableBounds.right() ||
                       attack.worldPosition.y() < level.playableBounds.top() ||
                       attack.worldPosition.y() > level.playableBounds.bottom();
        if (!removed) {
            for (ObstacleState &obstacle : state.obstacles) {
                if (!projectileHitsObstacle(attack.worldPosition, obstacle)) {
                    continue;
                }
                damageCrate(state, obstacle, nextEntityId, randomEngine, level);
                removed = true;
                break;
            }
        }
        if (removed) {
            attack.damage = 0;
            continue;
        }

        if (isPlayerProjectile(attack.kind)) {
            for (EnemyState &enemy : state.enemies) {
                if (!enemy.alive || enemy.hp <= 0) {
                    continue;
                }
                const qreal radius = enemyAttackHitRadius(enemy.kind);
                const QPointF delta = attack.worldPosition - enemy.pose.worldPosition;
                const bool hit =
                    attack.kind == AttackKind::SunSwordQi
                        ? delta.x() * delta.x() + delta.y() * delta.y() <=
                              (radius + kSunUltimateSwordQiHitRadius) * (radius + kSunUltimateSwordQiHitRadius)
                        : std::abs(delta.x()) <= radius && std::abs(delta.y()) <= radius;
                if (!hit) {
                    continue;
                }
                EnemyRuntime *runtime = findEnemyRuntime(runtimes, enemy.id);
                int damage = attack.damage > 0 ? attack.damage : 1;
                if (attack.kind == AttackKind::SunSwordQi) {
                    damage = applySunCriticalPassive(state, damage);
                    updateSunCriticalHalo(state, nextEntityId, nowMs);
                }
                applyEnemyDamage(state, enemy, runtime, damage, nowMs, nextEntityId, randomEngine, level);
                attack.damage = 0;
                break;
            }
        } else if (nowMs >= attack.hitArmedAtMs && state.player.hp > 0) {
            const QPointF delta = attack.worldPosition - state.player.pose.worldPosition;
            if (std::abs(delta.x()) <= kEnemyBulletHitRadius && std::abs(delta.y()) <= kEnemyBulletHitRadius) {
                applyPlayerDamage(state, attack.damage, nowMs, moonChargeEffectId, playerRuntime, randomEngine);
                attack.damage = 0;
            }
        }
    }
    state.attacks.erase(std::remove_if(state.attacks.begin(), state.attacks.end(),
                                       [](const AttackView &attack) { return attack.damage <= 0; }),
                        state.attacks.end());
}

void updateEnemyHazards(GameState &state, std::vector<EffectRuntime> &effectRuntime, EntityId &moonChargeEffectId,
                        qint64 nowMs, PlayerRuntime &playerRuntime, std::mt19937 &randomEngine) {
    for (EffectView &effect : state.effects) {
        EffectRuntime *runtime = nullptr;
        const auto found = std::find_if(effectRuntime.begin(), effectRuntime.end(),
                                        [&effect](const EffectRuntime &entry) { return entry.effectId == effect.id; });
        if (found != effectRuntime.end()) {
            runtime = &*found;
        }
        if (!runtime) {
            continue;
        }
        if (effect.kind == EffectKind::Shockwave || effect.kind == EffectKind::EmpoweredShockwave) {
            const bool empowered = effect.kind == EffectKind::EmpoweredShockwave;
            const qint64 delay = empowered ? kEmpoweredShockwaveLockDelayMs : kNormalShockwaveLockDelayMs;
            const qreal speed = empowered ? kEmpoweredShockwaveExpandSpeed : kNormalShockwaveExpandSpeed;
            const qreal maxRadius = empowered ? kEmpoweredShockwaveMaxRadius : kNormalShockwaveMaxRadius;
            const qreal hitRadius = empowered ? kEmpoweredShockwaveHitRadius : kNormalShockwaveHitRadius;
            const qreal telegraph = empowered ? kEmpoweredShockwaveTelegraphRadius : kNormalShockwaveTelegraphRadius;
            if (nowMs < saturatingAdd(effect.startedAtMs, delay)) {
                effect.phase = EffectPhase::Telegraph;
                effect.radius = telegraph;
                runtime->previousRadius = telegraph;
                continue;
            }
            effect.phase = EffectPhase::Active;
            runtime->previousRadius = effect.radius;
            effect.radius += speed;
            if (!runtime->hitPlayer && state.player.hp > 0) {
                const QPointF delta = state.player.pose.worldPosition - effect.worldPosition;
                const qreal distanceSquared = delta.x() * delta.x() + delta.y() * delta.y();
                const qreal inner = std::max(0.0, runtime->previousRadius - hitRadius);
                const qreal outer = effect.radius + hitRadius;
                if (distanceSquared >= inner * inner && distanceSquared <= outer * outer) {
                    applyPlayerDamage(state, kEnemyShockwaveDamage, nowMs, moonChargeEffectId, playerRuntime,
                                      randomEngine);
                    runtime->hitPlayer = true;
                }
            }
            if (effect.radius > maxRadius) {
                effect.endsAtMs = nowMs;
            }
        } else if (effect.kind == EffectKind::IceSpikeRow) {
            if (effect.revealedCount < static_cast<int>(std::ceil(effect.worldSize.width() / kBossSpikeSpacing)) + 1 &&
                nowMs >= runtime->nextSpawnAtMs) {
                ++effect.revealedCount;
                effect.phase = EffectPhase::Active;
                runtime->nextSpawnAtMs = saturatingAdd(nowMs, kBossSpikeSpawnIntervalMs);
                const int maxCount = static_cast<int>(std::ceil(effect.worldSize.width() / kBossSpikeSpacing)) + 1;
                if (effect.revealedCount >= maxCount) {
                    effect.revealedCount = maxCount;
                    effect.endsAtMs = saturatingAdd(nowMs, kBossSpikeRowHoldMs);
                }
            }
            if (effect.phase == EffectPhase::Active && !runtime->hitPlayer && state.player.hp > 0) {
                const qreal revealedLength =
                    std::min(effect.worldSize.width(), static_cast<qreal>(effect.revealedCount) * kBossSpikeSpacing);
                const QPointF relative = state.player.pose.worldPosition - effect.worldPosition;
                const qreal projection = relative.x() * effect.direction.x() + relative.y() * effect.direction.y();
                const qreal clamped = std::clamp(projection, 0.0, revealedLength);
                const QPointF nearest = effect.worldPosition + effect.direction * clamped;
                const QPointF distance = state.player.pose.worldPosition - nearest;
                if (distance.x() * distance.x() + distance.y() * distance.y() <=
                    kBossSpikeHitRadius * kBossSpikeHitRadius) {
                    applyPlayerDamage(state, kBossSpikeDamage, nowMs, moonChargeEffectId, playerRuntime, randomEngine);
                    runtime->hitPlayer = true;
                }
            }
        }
    }
    state.effects.erase(std::remove_if(state.effects.begin(), state.effects.end(),
                                       [nowMs](const EffectView &effect) {
                                           return (effect.kind == EffectKind::Shockwave ||
                                                   effect.kind == EffectKind::EmpoweredShockwave ||
                                                   effect.kind == EffectKind::IceSpikeRow) &&
                                                  effect.endsAtMs <= nowMs;
                                       }),
                        state.effects.end());
    effectRuntime.erase(std::remove_if(effectRuntime.begin(), effectRuntime.end(),
                                       [&state](const EffectRuntime &runtime) {
                                           return std::none_of(state.effects.cbegin(), state.effects.cend(),
                                                               [&runtime](const EffectView &effect) {
                                                                   return effect.id == runtime.effectId;
                                                               });
                                       }),
                        effectRuntime.end());
}

bool emitBossCrossBurst(GameState &state, EnemyState &boss, EntityId &nextEntityId, EnemyRuntime &runtime, qint64 nowMs,
                        bool spiral) {
    if (!boss.alive || boss.kind != EnemyKind::SnowApeKing) {
        return true;
    }
    if (!spiral) {
        const qreal angleStep = 360.0 / kBossCrossRingBulletCount;
        constexpr qreal kPi = 3.14159265358979323846;
        for (int index = 0; index < kBossCrossRingBulletCount; ++index) {
            const qreal angle = index * angleStep * kPi / 180.0;
            if (!spawnEnemyProjectile(state, nextEntityId, EnemyKind::SnowApeKing, boss.pose.worldPosition,
                                      QPointF(std::cos(angle), std::sin(angle)), kBossCrossRingSpeedScale, nowMs,
                                      kBossCrossHitDelayMs, kBossCrossRingDamage)) {
                return false;
            }
        }
        return true;
    }
    constexpr qreal kPi = 3.14159265358979323846;
    for (int arm = 0; arm < 4; ++arm) {
        const qreal angle = (runtime.bossCrossSpiralAngleDegrees + arm * 90.0) * kPi / 180.0;
        if (!spawnEnemyProjectile(state, nextEntityId, EnemyKind::SnowApeKing, boss.pose.worldPosition,
                                  QPointF(std::cos(angle), std::sin(angle)), kBossCrossSpiralSpeedScale, nowMs,
                                  kBossCrossHitDelayMs, kBossCrossSpiralDamage)) {
            return false;
        }
    }
    runtime.bossCrossSpiralAngleDegrees =
        std::fmod(runtime.bossCrossSpiralAngleDegrees + kBossCrossSpiralAngleStepDegrees, 360.0);
    --runtime.bossCrossSpiralBurstsRemaining;
    if (runtime.bossCrossSpiralBurstsRemaining <= 0) {
        runtime.bossCrossSpiralActive = false;
        runtime.bossCrossSpiralBurstsRemaining = 0;
    }
    return true;
}

bool updateBossCrossBarrage(GameState &state, std::vector<EnemyRuntime> &runtimes, EntityId &nextEntityId,
                            qint64 nowMs) {
    for (EnemyState &boss : state.enemies) {
        if (!boss.alive || boss.hp <= 0 || boss.kind != EnemyKind::SnowApeKing) {
            continue;
        }
        EnemyRuntime *runtime = findEnemyRuntime(runtimes, boss.id);
        if (!runtime) {
            return false;
        }
        if (!boss.visible) {
            runtime->bossCrossJumping = false;
            runtime->bossCrossSpiralActive = false;
            runtime->bossCrossSpiralBurstsRemaining = 0;
            runtime->bossBarrageQueue.clear();
            continue;
        }
        if (runtime->bossCrossJumping) {
            if (nowMs < runtime->bossCrossJumpEndsAtMs) {
                continue;
            }
            runtime->bossCrossJumping = false;
            runtime->bossCrossJumpEndsAtMs = 0;
            if (!runtime->bossBarrageQueue.empty()) {
                const int type = runtime->bossBarrageQueue.front();
                runtime->bossBarrageQueue.pop_front();
                if (type == 2) {
                    runtime->bossCrossSpiralActive = true;
                    runtime->bossCrossSpiralBurstsRemaining = kBossCrossSpiralBurstCount;
                    runtime->bossCrossSpiralCooldownSteps = 0;
                    const QPointF delta = state.player.pose.worldPosition - boss.pose.worldPosition;
                    runtime->bossCrossSpiralAngleDegrees =
                        std::atan2(delta.y(), delta.x()) * 180.0 / 3.14159265358979323846;
                    if (!emitBossCrossBurst(state, boss, nextEntityId, *runtime, nowMs, true)) {
                        return false;
                    }
                    runtime->bossCrossSpiralCooldownSteps = kBossCrossSpiralIntervalSteps - 1;
                } else if (!emitBossCrossBurst(state, boss, nextEntityId, *runtime, nowMs, false)) {
                    return false;
                }
            }
            continue;
        }
        if (runtime->bossCrossSpiralActive && runtime->bossCrossSpiralBurstsRemaining > 0) {
            if (runtime->bossCrossSpiralCooldownSteps > 0) {
                --runtime->bossCrossSpiralCooldownSteps;
                continue;
            }
            if (!emitBossCrossBurst(state, boss, nextEntityId, *runtime, nowMs, true)) {
                return false;
            }
            runtime->bossCrossSpiralCooldownSteps = kBossCrossSpiralIntervalSteps - 1;
            continue;
        }
        if (!runtime->bossBarrageQueue.empty() && !runtime->bossRoaring) {
            runtime->bossCrossJumping = true;
            runtime->bossCrossJumpEndsAtMs = saturatingAdd(nowMs, kBossCrossJumpWindupMs);
            setActorAction(boss.pose, ActorAction::Jump, nowMs);
        }
    }
    return true;
}

bool isPointInsideCamera(const QPointF &point, const CameraState &camera) {
    return QRectF(camera.worldTopLeft, camera.logicalSize).contains(point);
}

bool isFiniteRect(const QRectF &rect) {
    return isFinite(rect.x()) && isFinite(rect.y()) && isFinite(rect.width()) && isFinite(rect.height()) &&
           isFinite(rect.x() + rect.width()) && isFinite(rect.y() + rect.height());
}

bool isSupportedLevelId(LevelId id) { return id == LevelId::Icefield || id == LevelId::IcefieldMinimal; }

bool isSupportedObstacleKind(ObstacleKind kind) {
    switch (kind) {
    case ObstacleKind::Rock:
    case ObstacleKind::Minecart:
    case ObstacleKind::BrokenMinecart:
    case ObstacleKind::OreWall:
    case ObstacleKind::IceWall:
    case ObstacleKind::Rail:
    case ObstacleKind::Crate:
    case ObstacleKind::Torch:
        return true;
    }
    return false;
}

bool validateLevel(const LevelDefinition &level, QString *error) {
    if (!isSupportedLevelId(level.id)) {
        if (error) {
            *error = QStringLiteral("Unsupported level ID.");
        }
        return false;
    }
    if (!isFiniteRect(level.worldBounds) || !level.worldBounds.isValid() || !isFiniteRect(level.playableBounds) ||
        !level.playableBounds.isValid() || !level.worldBounds.contains(level.playableBounds)) {
        if (error) {
            *error = QStringLiteral("Level bounds must be finite, positive, and nested.");
        }
        return false;
    }
    if (!isFinitePoint(level.playerSpawn) || !level.playableBounds.contains(level.playerSpawn)) {
        if (error) {
            *error = QStringLiteral("Player spawn must be finite and inside the playable bounds.");
        }
        return false;
    }

    const WaveDefinition &wave = level.wave;
    const qint64 totalEnemyCount = static_cast<qint64>(wave.normalEnemyCount) + wave.eliteEnemyCount;
    const qint64 gridCellCount = static_cast<qint64>(wave.spawnGridRows) * wave.spawnGridColumns;
    if (wave.normalEnemyCount < 0 || wave.eliteEnemyCount < 0 || wave.spawnGridRows <= 0 ||
        wave.spawnGridColumns <= 0 || totalEnemyCount > gridCellCount || wave.bossSwitchAliveThreshold < 0 ||
        wave.normalVisibleLimit < 0 || wave.eliteVisibleLimit < 0 || wave.normalVisibleLimitWithBoss < 0 ||
        wave.eliteVisibleLimitWithBoss < 0) {
        if (error) {
            *error = QStringLiteral("Wave counts, grid, threshold, or visibility limits are invalid.");
        }
        return false;
    }

    for (const ObstacleDefinition &obstacle : level.obstacles) {
        const QRectF obstacleBounds(obstacle.worldPosition.x() - obstacle.size.width() / 2.0,
                                    obstacle.worldPosition.y() - obstacle.size.height() / 2.0, obstacle.size.width(),
                                    obstacle.size.height());
        if (!isSupportedObstacleKind(obstacle.kind) || !isFinitePoint(obstacle.worldPosition) ||
            !isFinite(obstacle.size.width()) || !isFinite(obstacle.size.height()) || obstacle.size.width() <= 0.0 ||
            obstacle.size.height() <= 0.0 || !isFiniteRect(obstacleBounds) || obstacle.initialHp < 0 ||
            (obstacle.destructible && obstacle.initialHp == 0) || !level.worldBounds.contains(obstacleBounds)) {
            if (error) {
                *error = QStringLiteral("Level contains an invalid obstacle definition.");
            }
            return false;
        }
    }
    return true;
}

QPointF cameraTopLeftFor(const QRectF &worldBounds, const QPointF &playerPosition) {
    const qreal maxX = worldBounds.x() + worldBounds.width() - kLogicalWidth;
    const qreal maxY = worldBounds.y() + worldBounds.height() - kLogicalHeight;
    const qreal centeredX = playerPosition.x() - kLogicalWidth / 2.0;
    const qreal centeredY = playerPosition.y() - kLogicalHeight / 2.0;
    const qreal x =
        worldBounds.width() <= kLogicalWidth ? worldBounds.x() : std::clamp(centeredX, worldBounds.x(), maxX);
    const qreal y =
        worldBounds.height() <= kLogicalHeight ? worldBounds.y() : std::clamp(centeredY, worldBounds.y(), maxY);
    return {x, y};
}

bool takeEntityId(EntityId &nextId, EntityId &id) {
    if (nextId == 0) {
        return false;
    }
    id = nextId;
    nextId = nextId == std::numeric_limits<EntityId>::max() ? 0 : nextId + 1;
    return true;
}

bool isSpawnInsideLevel(const EnemySpawn &spawn, const LevelDefinition &level) {
    return enemyDefinition(spawn.kind, spawn.tier) != nullptr && isFinitePoint(spawn.worldPosition) &&
           level.playableBounds.contains(spawn.worldPosition);
}

qreal enemyObstacleRadius(EnemyKind kind) {
    switch (kind) {
    case EnemyKind::Miner:
        return kMinerObstacleRadius;
    case EnemyKind::SnowApe:
        return kSnowApeObstacleRadius;
    case EnemyKind::SnowApeKing:
        return kSnowApeKingObstacleRadius;
    }
    return 0.0;
}

qreal obstacleCollisionScale(ObstacleKind kind) {
    // Kind-specific scales mirror Final Project/level_map_obstacle_collision.cpp.
    switch (kind) {
    case ObstacleKind::IceWall:
    case ObstacleKind::OreWall:
    case ObstacleKind::Crate:
        return 0.92;
    case ObstacleKind::Rock:
        return 0.70;
    case ObstacleKind::Minecart:
        return 0.58;
    case ObstacleKind::BrokenMinecart:
    case ObstacleKind::Rail:
        return 0.56;
    case ObstacleKind::Torch:
        return 0.60;
    }
    return 1.0;
}

ObstacleAabb obstacleCollisionBounds(const ObstacleDefinition &obstacle) {
    const qreal scale = obstacleCollisionScale(obstacle.kind);
    const qreal halfWidth = obstacle.size.width() * scale / 2.0;
    const qreal halfHeight = obstacle.size.height() * scale / 2.0;
    return {obstacle.worldPosition.x() - halfWidth, obstacle.worldPosition.x() + halfWidth,
            obstacle.worldPosition.y() - halfHeight, obstacle.worldPosition.y() + halfHeight};
}

bool obstacleBlocks(const ObstacleState &obstacle) {
    return obstacle.definition.solid && !(obstacle.definition.destructible && obstacle.destroyed);
}

bool circleIntersectsObstacle(const QPointF &position, qreal radius, const ObstacleState &obstacle) {
    if (!obstacleBlocks(obstacle)) {
        return false;
    }
    const ObstacleAabb bounds = obstacleCollisionBounds(obstacle.definition);
    const qreal nearestX = std::clamp(position.x(), bounds.minX, bounds.maxX);
    const qreal nearestY = std::clamp(position.y(), bounds.minY, bounds.maxY);
    const qreal dx = position.x() - nearestX;
    const qreal dy = position.y() - nearestY;
    return dx * dx + dy * dy <= radius * radius;
}

bool resolveSpawnOutsideObstacles(QPointF &position, EnemyKind kind, const GameState &state,
                                  const QRectF &playableBounds) {
    const qreal radius = enemyObstacleRadius(kind);

    for (int iteration = 0; iteration < kMaxSpawnPushOutIterations; ++iteration) {
        const ObstacleState *hitObstacle = nullptr;
        ObstacleAabb hitBounds;
        for (const ObstacleState &obstacle : state.obstacles) {
            if (!circleIntersectsObstacle(position, radius, obstacle)) {
                continue;
            }
            hitObstacle = &obstacle;
            hitBounds = obstacleCollisionBounds(obstacle.definition);
            break;
        }

        if (hitObstacle == nullptr) {
            return playableBounds.contains(position);
        }

        const qreal nearestX = std::clamp(position.x(), hitBounds.minX, hitBounds.maxX);
        const qreal nearestY = std::clamp(position.y(), hitBounds.minY, hitBounds.maxY);
        const qreal pushX = position.x() - nearestX;
        const qreal pushY = position.y() - nearestY;
        const qreal distanceSquared = pushX * pushX + pushY * pushY;
        if (distanceSquared > 0.0001) {
            const qreal distance = std::sqrt(distanceSquared);
            const qreal overlap = radius - distance + kSpawnPushOutEpsilon;
            if (overlap > 0.0) {
                position += QPointF(pushX / distance * overlap, pushY / distance * overlap);
            }
            continue;
        }

        const qreal distanceToLeft = std::fabs(position.x() - hitBounds.minX);
        const qreal distanceToRight = std::fabs(hitBounds.maxX - position.x());
        const qreal distanceToTop = std::fabs(position.y() - hitBounds.minY);
        const qreal distanceToBottom = std::fabs(hitBounds.maxY - position.y());
        qreal minimumDistance = distanceToLeft;
        enum class PushDirection { Left, Right, Top, Bottom };
        PushDirection direction = PushDirection::Left;
        if (distanceToRight < minimumDistance) {
            minimumDistance = distanceToRight;
            direction = PushDirection::Right;
        }
        if (distanceToTop < minimumDistance) {
            minimumDistance = distanceToTop;
            direction = PushDirection::Top;
        }
        if (distanceToBottom < minimumDistance) {
            direction = PushDirection::Bottom;
        }

        const qreal offset = radius + kSpawnPushOutEpsilon;
        switch (direction) {
        case PushDirection::Left:
            position.setX(hitBounds.minX - offset);
            break;
        case PushDirection::Right:
            position.setX(hitBounds.maxX + offset);
            break;
        case PushDirection::Top:
            position.setY(hitBounds.minY - offset);
            break;
        case PushDirection::Bottom:
            position.setY(hitBounds.maxY + offset);
            break;
        }
    }

    return playableBounds.contains(position) &&
           std::none_of(state.obstacles.cbegin(), state.obstacles.cend(), [&](const ObstacleState &obstacle) {
               return circleIntersectsObstacle(position, radius, obstacle);
           });
}

bool validateWaveEnemies(const std::vector<EnemySpawn> &spawns, const LevelDefinition &level, QString *error) {
    qint64 normalCount = 0;
    qint64 eliteCount = 0;
    for (const EnemySpawn &spawn : spawns) {
        if (!isSpawnInsideLevel(spawn, level)) {
            if (error) {
                *error = QStringLiteral("Stage contains an unsupported enemy or spawn point.");
            }
            return false;
        }
        if (spawn.tier == EnemyTier::Normal) {
            ++normalCount;
        } else if (spawn.tier == EnemyTier::Elite) {
            ++eliteCount;
        } else {
            if (error) {
                *error = QStringLiteral("Wave enemies must use normal or elite tiers.");
            }
            return false;
        }
    }

    if (normalCount != level.wave.normalEnemyCount || eliteCount != level.wave.eliteEnemyCount) {
        if (error) {
            *error = QStringLiteral("Stage enemy counts do not match the level definition.");
        }
        return false;
    }
    return true;
}

bool validateStage(const StageCommand &command, const GameState &state, const LevelDefinition &level, QString *error) {
    if (command.action == StageAction::InitialNormal) {
        if (state.phase != BattlePhase::Ready || command.boss.has_value()) {
            if (error) {
                *error = QStringLiteral("Initial normal stage is not valid for the current phase or command.");
            }
            return false;
        }
        return validateWaveEnemies(command.enemies, level, error);
    }

    if (command.action == StageAction::EnterBoss) {
        if (!level.wave.bossEnabled || state.phase != BattlePhase::NormalFight || !command.boss.has_value() ||
            command.boss->kind != EnemyKind::SnowApeKing || command.boss->tier != EnemyTier::Boss ||
            !isSpawnInsideLevel(*command.boss, level)) {
            if (error) {
                *error = QStringLiteral("Boss stage is disabled or its phase, boss, or spawn point is invalid.");
            }
            return false;
        }
        return validateWaveEnemies(command.enemies, level, error);
    }

    if (error) {
        *error = QStringLiteral("Unsupported stage action.");
    }
    return false;
}

EnemyState makeEnemyState(const EnemySpawn &spawn, qint64 nowMs, EntityId id) {
    const EnemyDefinition *definition = enemyDefinition(spawn.kind, spawn.tier);
    EnemyState enemy;
    enemy.id = id;
    enemy.kind = spawn.kind;
    enemy.tier = spawn.tier;
    enemy.pose.worldPosition = spawn.worldPosition;
    enemy.pose.actionStartedAtMs = nowMs;
    enemy.hp = definition->maxHp;
    enemy.maxHp = definition->maxHp;
    enemy.alive = true;
    // Screen eligibility depends on D's later per-frame visibility rules and is not guessed at stage creation.
    enemy.visible = false;
    return enemy;
}

void updatePlayerMaintenance(GameState &state, PlayerRuntime &runtime, qint64 nowMs) {
    if (state.player.hp <= 0) {
        return;
    }
    if (state.player.armor < state.player.maxArmor) {
        const qint64 regenStartAtMs = saturatingAdd(runtime.lastDamageAtMs, kPlayerArmorRegenDelayMs);
        if (nowMs >= regenStartAtMs) {
            if (runtime.armorRegenTickAtMs < regenStartAtMs) {
                runtime.armorRegenTickAtMs = regenStartAtMs;
            }
            while (state.player.armor < state.player.maxArmor &&
                   nowMs >= saturatingAdd(runtime.armorRegenTickAtMs, kPlayerArmorRegenIntervalMs)) {
                state.player.armor = std::min(state.player.maxArmor, state.player.armor + kPlayerArmorRegenPerTick);
                runtime.armorRegenTickAtMs = saturatingAdd(runtime.armorRegenTickAtMs, kPlayerArmorRegenIntervalMs);
            }
        }
    }
    if (state.player.ultimateActive && state.player.character == CharacterId::Love) {
        while (runtime.loveUltimateNextHealAtMs > 0 && nowMs >= runtime.loveUltimateNextHealAtMs &&
               state.player.ultimateEndsAtMs && runtime.loveUltimateNextHealAtMs <= *state.player.ultimateEndsAtMs) {
            state.player.hp = std::min(state.player.maxHp, state.player.hp + kLoveUltimateHealAmount);
            runtime.loveUltimateNextHealAtMs =
                saturatingAdd(runtime.loveUltimateNextHealAtMs, kLoveUltimateHealIntervalMs);
        }
    }
    if (state.player.ultimateActive && state.player.ultimateEndsAtMs && nowMs >= *state.player.ultimateEndsAtMs) {
        state.player.ultimateActive = false;
        state.player.ultimateEndsAtMs.reset();
        state.effects.erase(std::remove_if(state.effects.begin(), state.effects.end(),
                                           [](const EffectView &effect) {
                                               return effect.kind == EffectKind::MoonWave ||
                                                      effect.kind == EffectKind::SunShield ||
                                                      effect.kind == EffectKind::LoveRecover;
                                           }),
                            state.effects.end());
        runtime.loveUltimateNextHealAtMs = 0;
    }
    state.effects.erase(std::remove_if(state.effects.begin(), state.effects.end(),
                                       [nowMs](const EffectView &effect) {
                                           return effect.kind == EffectKind::LovePurify && effect.endsAtMs <= nowMs;
                                       }),
                        state.effects.end());
}

bool hasLiveEffect(const GameState &state, EffectKind kind, qint64 nowMs) {
    return std::any_of(state.effects.cbegin(), state.effects.cend(), [kind, nowMs](const EffectView &effect) {
        return effect.kind == kind && effect.endsAtMs > nowMs;
    });
}

bool addTimedEffect(GameState &state, EntityId &nextEntityId, EffectKind kind, const QPointF &position, qint64 nowMs,
                    qint64 endsAtMs, EntityId *createdId = nullptr) {
    EntityId id = 0;
    if (!takeEntityId(nextEntityId, id)) {
        return false;
    }
    EffectView effect;
    effect.id = id;
    effect.kind = kind;
    effect.phase = EffectPhase::Active;
    effect.worldPosition = position;
    effect.startedAtMs = nowMs;
    effect.endsAtMs = endsAtMs;
    state.effects.push_back(effect);
    if (createdId) {
        *createdId = id;
    }
    return true;
}

bool triggerCharacterUltimate(GameState &state, EntityId &nextEntityId, qint64 nowMs, EntityId &moonChargeEffectId,
                              qint64 &moonFireballReadyAtMs, PlayerRuntime &playerRuntime,
                              std::vector<PendingMoonRainHit> &pendingMoonRainHits) {
    if (state.player.hp <= 0 || nowMs < state.player.ultimateReadyAtMs) {
        return false;
    }
    const qint64 endsAtMs = saturatingAdd(nowMs, kCharacterUltimateDurationMs);
    switch (state.player.character) {
    case CharacterId::Moon:
        clearMoonCharge(state, moonChargeEffectId);
        state.effects.erase(
            std::remove_if(state.effects.begin(), state.effects.end(),
                           [](const EffectView &effect) { return effect.kind == EffectKind::MoonRain; }),
            state.effects.end());
        pendingMoonRainHits.clear();
        moonFireballReadyAtMs = nowMs;
        if (!addTimedEffect(state, nextEntityId, EffectKind::MoonWave, state.player.pose.worldPosition, nowMs,
                            endsAtMs)) {
            return false;
        }
        break;
    case CharacterId::Sun:
        if (!addTimedEffect(state, nextEntityId, EffectKind::SunShield, state.player.pose.worldPosition, nowMs,
                            endsAtMs)) {
            return false;
        }
        break;
    case CharacterId::Love:
        playerRuntime.loveUltimateNextHealAtMs = saturatingAdd(nowMs, kLoveUltimateHealIntervalMs);
        if (!addTimedEffect(state, nextEntityId, EffectKind::LoveRecover, state.player.pose.worldPosition, nowMs,
                            endsAtMs)) {
            playerRuntime.loveUltimateNextHealAtMs = 0;
            return false;
        }
        break;
    }
    state.player.ultimateActive = true;
    state.player.ultimateEndsAtMs = endsAtMs;
    state.player.ultimateReadyAtMs = saturatingAdd(endsAtMs, kCharacterUltimateCooldownMs);
    return true;
}

void updateAttachedPlayerEffects(GameState &state) {
    for (EffectView &effect : state.effects) {
        if (effect.kind == EffectKind::SunSlash) {
            effect.worldPosition = state.player.pose.worldPosition + effect.direction * 32.0;
        } else if (effect.kind == EffectKind::MoonWave || effect.kind == EffectKind::SunShield ||
                   effect.kind == EffectKind::LoveRecover || effect.kind == EffectKind::LovePurify ||
                   effect.kind == EffectKind::SunCriticalHalo) {
            effect.worldPosition = state.player.pose.worldPosition;
        }
    }
}

void materializePendingLovePurify(GameState &state, PlayerRuntime &runtime, EntityId &nextEntityId, qint64 nowMs) {
    if (!runtime.pendingLovePurify) {
        return;
    }
    runtime.pendingLovePurify = false;
    if (state.player.hp <= 0 || state.player.character != CharacterId::Love ||
        hasLiveEffect(state, EffectKind::LovePurify, nowMs)) {
        return;
    }
    addTimedEffect(state, nextEntityId, EffectKind::LovePurify, state.player.pose.worldPosition,
                   runtime.lovePurifyTriggeredAtMs,
                   saturatingAdd(runtime.lovePurifyTriggeredAtMs, kLovePurifyDurationMs));
}

bool isPointInFrontArc(const QPointF &relative, const QPointF &direction, qreal range) {
    const qreal distanceSquared = relative.x() * relative.x() + relative.y() * relative.y();
    return distanceSquared <= range * range && relative.x() * direction.x() + relative.y() * direction.y() >= 0.0;
}

bool isSegmentInFrontArc(const QPointF &segmentStart, const QPointF &segmentEnd, const QPointF &origin,
                         const QPointF &direction, qreal range) {
    const QPointF segment = segmentEnd - segmentStart;
    const qreal segmentLengthSquared = segment.x() * segment.x() + segment.y() * segment.y();
    qreal projection = 0.0;
    if (segmentLengthSquared > 0.0001) {
        const QPointF toOrigin = origin - segmentStart;
        projection = (toOrigin.x() * segment.x() + toOrigin.y() * segment.y()) / segmentLengthSquared;
    }
    projection = std::clamp(projection, 0.0, 1.0);
    const QPointF nearest = segmentStart + segment * projection;
    return isPointInFrontArc(nearest - origin, direction, range);
}

void updateSunCriticalHalo(GameState &state, EntityId &nextEntityId, qint64 nowMs) {
    const auto halo = std::find_if(state.effects.begin(), state.effects.end(),
                                   [](const EffectView &effect) { return effect.kind == EffectKind::SunCriticalHalo; });
    if (state.player.sunCriticalHitCount < kSunCriticalReadyHitCount) {
        if (halo != state.effects.end()) {
            state.effects.erase(halo);
        }
        return;
    }
    if (halo != state.effects.end()) {
        halo->worldPosition = state.player.pose.worldPosition;
        return;
    }
    EntityId id = 0;
    if (!takeEntityId(nextEntityId, id)) {
        return;
    }
    EffectView effect;
    effect.id = id;
    effect.kind = EffectKind::SunCriticalHalo;
    effect.phase = EffectPhase::Active;
    effect.worldPosition = state.player.pose.worldPosition;
    effect.startedAtMs = nowMs;
    effect.endsAtMs = std::numeric_limits<qint64>::max();
    state.effects.push_back(effect);
}

void updateSunSlashes(GameState &state, std::vector<PendingSunSlash> &pending, std::vector<EnemyRuntime> &runtimes,
                      EntityId &nextEntityId, std::mt19937 &randomEngine, const LevelDefinition &level, qint64 nowMs) {
    for (const PendingSunSlash &slash : pending) {
        for (EnemyState &enemy : state.enemies) {
            if (!enemy.alive || enemy.hp <= 0) {
                continue;
            }
            const QPointF relative = enemy.pose.worldPosition - slash.origin;
            const qreal range = kApolloSlashRange + enemyAttackHitRadius(enemy.kind);
            if (!isPointInFrontArc(relative, slash.direction, range)) {
                continue;
            }
            int damage = kApolloSlashBaseDamage;
            if (std::uniform_int_distribution<int>(0, 99)(randomEngine) < kApolloSlashCritChancePercent) {
                damage *= kApolloSlashCritMultiplier;
            }
            damage = applySunCriticalPassive(state, damage);
            updateSunCriticalHalo(state, nextEntityId, nowMs);
            applyEnemyDamage(state, enemy, findEnemyRuntime(runtimes, enemy.id), damage, nowMs, nextEntityId,
                             randomEngine, level);
        }

        for (ObstacleState &obstacle : state.obstacles) {
            if (obstacle.destroyed || !obstacle.definition.destructible ||
                obstacle.definition.kind != ObstacleKind::Crate || obstacle.hp <= 0) {
                continue;
            }
            if (isPointInFrontArc(obstacle.definition.worldPosition - slash.origin, slash.direction,
                                  kApolloSlashRange)) {
                damageCrate(state, obstacle, nextEntityId, randomEngine, level);
            }
        }

        for (AttackView &attack : state.attacks) {
            if ((attack.kind == AttackKind::MinerBullet || attack.kind == AttackKind::BossCrossBullet) &&
                isPointInFrontArc(attack.worldPosition - slash.origin, slash.direction, kApolloSlashRange)) {
                attack.damage = 0;
            }
        }
        state.attacks.erase(std::remove_if(state.attacks.begin(), state.attacks.end(),
                                           [](const AttackView &attack) { return attack.damage <= 0; }),
                            state.attacks.end());
        state.effects.erase(
            std::remove_if(state.effects.begin(), state.effects.end(),
                           [&slash](const EffectView &e) {
                               if (e.kind == EffectKind::Shockwave || e.kind == EffectKind::EmpoweredShockwave) {
                                   return isPointInFrontArc(e.worldPosition - slash.origin, slash.direction,
                                                            kApolloSlashRange);
                               }
                               if (e.kind == EffectKind::IceSpikeRow) {
                                   const QPointF end = e.worldPosition + e.direction * e.worldSize.width();
                                   return isSegmentInFrontArc(e.worldPosition, end, slash.origin, slash.direction,
                                                              kApolloSlashRange);
                               }
                               return false;
                           }),
            state.effects.end());
    }
    pending.clear();
}

void updateMoonFireballs(GameState &state, std::vector<EffectRuntime> &runtimes,
                         std::vector<EnemyRuntime> &enemyRuntimes, EntityId &nextEntityId, std::mt19937 &randomEngine,
                         const LevelDefinition &level, qint64 nowMs) {
    std::vector<EntityId> fireballIds;
    for (const EffectView &effect : state.effects) {
        if (effect.kind == EffectKind::MoonFireball) {
            fireballIds.push_back(effect.id);
        }
    }
    for (EntityId id : fireballIds) {
        EffectView *effect = findEffect(state, id);
        const auto runtimeIt = std::find_if(runtimes.begin(), runtimes.end(),
                                            [id](const EffectRuntime &runtime) { return runtime.effectId == id; });
        if (!effect || runtimeIt == runtimes.end()) {
            continue;
        }
        EffectRuntime *runtime = &*runtimeIt;
        const qint64 elapsed = elapsedSince(nowMs, effect->startedAtMs);
        if (elapsed < kMoonUltimateFireballFallDurationMs) {
            const qreal progress = static_cast<qreal>(elapsed) / kMoonUltimateFireballFallDurationMs;
            effect->phase = EffectPhase::Telegraph;
            effect->worldPosition =
                runtime->startWorldPosition * (1.0 - progress) + effect->targetWorldPosition * progress;
            continue;
        }
        if (!runtime->hitApplied) {
            runtime->hitApplied = true;
            const QPointF impactPosition = effect->targetWorldPosition;
            effect->phase = EffectPhase::Active;
            effect->worldPosition = impactPosition;
            effect->radius = kMoonUltimateFireballRadius;
            for (EnemyState &enemy : state.enemies) {
                if (!enemy.alive || enemy.hp <= 0) {
                    continue;
                }
                const QPointF delta = enemy.pose.worldPosition - impactPosition;
                const qreal radius = kMoonUltimateFireballRadius + enemyAttackHitRadius(enemy.kind);
                if (delta.x() * delta.x() + delta.y() * delta.y() <= radius * radius) {
                    applyEnemyDamage(state, enemy, findEnemyRuntime(enemyRuntimes, enemy.id),
                                     kMoonUltimateFireballDamage, nowMs, nextEntityId, randomEngine, level);
                }
            }
            const qreal radiusSquared = kMoonUltimateFireballRadius * kMoonUltimateFireballRadius;
            for (ObstacleState &obstacle : state.obstacles) {
                const QPointF delta = obstacle.definition.worldPosition - impactPosition;
                if (!obstacle.destroyed && obstacle.definition.destructible &&
                    obstacle.definition.kind == ObstacleKind::Crate && obstacle.hp > 0 &&
                    delta.x() * delta.x() + delta.y() * delta.y() <= radiusSquared) {
                    damageCrate(state, obstacle, nextEntityId, randomEngine, level);
                }
            }
        }
    }
    state.effects.erase(std::remove_if(state.effects.begin(), state.effects.end(),
                                       [nowMs](const EffectView &effect) {
                                           return effect.kind == EffectKind::MoonFireball && effect.endsAtMs <= nowMs;
                                       }),
                        state.effects.end());
    runtimes.erase(std::remove_if(runtimes.begin(), runtimes.end(),
                                  [&state](const EffectRuntime &runtime) {
                                      return std::none_of(
                                          state.effects.cbegin(), state.effects.cend(),
                                          [&runtime](const EffectView &e) { return e.id == runtime.effectId; });
                                  }),
                   runtimes.end());
}

void updateGameResult(GameState &state, const LevelDefinition &level, qint64 nowMs) {
    if (state.result.outcome != GameOutcome::None) {
        return;
    }
    bool victory = false;
    if (level.id == LevelId::Icefield && state.phase == BattlePhase::BossFight) {
        const bool bossAlive = std::any_of(state.enemies.cbegin(), state.enemies.cend(), [](const EnemyState &enemy) {
            return enemy.tier == EnemyTier::Boss && enemy.alive && enemy.hp > 0;
        });
        const bool regularEnemyAlive =
            std::any_of(state.enemies.cbegin(), state.enemies.cend(), [](const EnemyState &enemy) {
                return enemy.tier != EnemyTier::Boss && enemy.alive && enemy.hp > 0;
            });
        victory = !bossAlive && !regularEnemyAlive;
    }
    if (state.player.hp <= 0 || victory) {
        state.result.outcome = state.player.hp <= 0 ? GameOutcome::Defeat : GameOutcome::Victory;
        state.result.finishedAtMs = nowMs;
        state.result.returnAllowedAtMs = saturatingAdd(nowMs, 3000);
        state.player.dashing = false;
        state.player.charging = false;
        state.player.chargeStartedAtMs.reset();
        if (state.result.outcome == GameOutcome::Defeat) {
            state.player.ultimateActive = false;
            state.player.ultimateEndsAtMs.reset();
            state.effects.erase(std::remove_if(state.effects.begin(), state.effects.end(),
                                               [](const EffectView &effect) {
                                                   return effect.kind == EffectKind::MoonWave ||
                                                          effect.kind == EffectKind::SunShield ||
                                                          effect.kind == EffectKind::LoveRecover ||
                                                          effect.kind == EffectKind::LovePurify;
                                               }),
                                state.effects.end());
        }
    }
}

void setPreparationError(QString *error) {
    if (error) {
        *error = QStringLiteral("Unable to prepare game session state.");
    }
}

} // namespace

GameSession::GameSession() = default;
GameSession::~GameSession() = default;
GameSession::GameSession(GameSession &&) noexcept = default;
GameSession &GameSession::operator=(GameSession &&) noexcept = default;

bool GameSession::initialize(const SessionOptions &options, const LevelDefinition &level, qint64 nowMs,
                             QString *error) {
    if (error) {
        error->clear();
    }
    if (nowMs < 0) {
        if (error) {
            *error = QStringLiteral("Session time must be a non-negative monotonic millisecond value.");
        }
        return false;
    }

    const CharacterDefinition *definition = characterDefinition(options.character);
    if (!definition) {
        if (error) {
            *error = QStringLiteral("Unsupported character ID.");
        }
        return false;
    }
    if (!validateLevel(level, error)) {
        return false;
    }

    try {
        auto candidate = std::make_unique<SessionData>();
        candidate->level = level;
        candidate->flags = options.flags;
        candidate->randomEngine.seed(options.randomSeed);
        candidate->lastPlayerUpdateAtMs = nowMs;
        candidate->playerRuntime.lastDamageAtMs = nowMs;
        candidate->state.nowMs = nowMs;
        candidate->state.levelId = level.id;
        candidate->state.phase = BattlePhase::Ready;
        candidate->state.camera.logicalSize = QSizeF(kLogicalWidth, kLogicalHeight);
        candidate->state.camera.worldTopLeft = cameraTopLeftFor(level.worldBounds, level.playerSpawn);
        candidate->state.effects.reserve(8);
        candidate->state.attacks.reserve(64);
        candidate->state.drops.reserve(64);
        candidate->pendingMoonRainHits.reserve(8);
        candidate->enemyRuntime.reserve(50);
        candidate->effectRuntime.reserve(64);
        candidate->state.player.character = definition->id;
        candidate->state.player.pose.worldPosition = level.playerSpawn;
        candidate->state.player.pose.actionStartedAtMs = nowMs;
        candidate->state.player.hp = definition->maxHp;
        candidate->state.player.maxHp = definition->maxHp;
        candidate->state.player.armor = definition->maxArmor;
        candidate->state.player.maxArmor = definition->maxArmor;
        candidate->state.player.maxEnergy = definition->maxEnergy;
        candidate->state.player.energy = static_cast<float>(definition->maxEnergy);
        candidate->state.player.attackReadyAtMs = nowMs;
        candidate->state.player.skillReadyAtMs = nowMs;
        candidate->state.player.ultimateReadyAtMs = nowMs;
        candidate->state.player.dashReadyAtMs = nowMs;

        candidate->state.obstacles.reserve(level.obstacles.size());
        for (const ObstacleDefinition &obstacle : level.obstacles) {
            EntityId id = 0;
            if (!takeEntityId(candidate->nextEntityId, id)) {
                if (error) {
                    *error = QStringLiteral("Session entity ID space is exhausted.");
                }
                return false;
            }
            candidate->state.obstacles.push_back({id, obstacle, obstacle.initialHp, false});
        }

        // One pointer swap commits the complete candidate; the previous session remains alive until then.
        m_session.swap(candidate);
        return true;
    } catch (const std::bad_alloc &) {
        setPreparationError(error);
        return false;
    } catch (const std::length_error &) {
        setPreparationError(error);
        return false;
    }
}

bool GameSession::updateActors(const InputFrame &input, qint64 nowMs, QString *error) {
    if (error) {
        error->clear();
    }
    if (!m_session) {
        return fail(error, QStringLiteral("Cannot update actors before session initialization."));
    }
    if (nowMs < 0 || (m_session->hasCompletedStep ? nowMs <= m_session->state.nowMs : nowMs < m_session->state.nowMs)) {
        return fail(error, QStringLiteral("Actor update time must follow the last completed logical step."));
    }
    if (m_session->actorsUpdated) {
        return fail(error, QStringLiteral("Actors have already been updated for this logical step."));
    }
    const LevelDefinition &level = m_session->level;
    if (m_session->state.phase != BattlePhase::NormalFight && m_session->state.phase != BattlePhase::BossFight) {
        return fail(error, QStringLiteral("Actor updates require a normal or Boss stage to be active."));
    }
    for (InputAction action : input.heldActions) {
        if (!isValidInputAction(action)) {
            return fail(error, QStringLiteral("Input frame contains an unsupported action."));
        }
    }

    for (const InputEvent &event : input.events) {
        if (!isValidInputEventKind(event.kind) || (event.action && !isValidInputAction(*event.action))) {
            return fail(error, QStringLiteral("Input frame contains an unsupported event."));
        }
        if (event.kind == InputEventKind::Pressed && event.action == InputAction::Attack && event.insideViewport &&
            !isFinitePoint(event.logicalPosition)) {
            return fail(error, QStringLiteral("Attack target must be a finite logical viewport position."));
        }
    }

    GameState &state = m_session->state;
    if (state.result.outcome != GameOutcome::None) {
        m_session->actorsUpdated = true;
        m_session->activeStepMs = nowMs;
        return true;
    }

    const qint64 deltaMs = std::clamp(nowMs - m_session->lastPlayerUpdateAtMs, qint64{0}, qint64{100});
    m_session->lastPlayerUpdateAtMs = nowMs;
    updatePlayerMaintenance(state, m_session->playerRuntime, nowMs);

    bool performedAttack = false;
    for (const InputEvent &event : input.events) {
        if (event.kind == InputEventKind::FocusLost) {
            clearMoonCharge(state, m_session->moonChargeEffectId);
            m_session->attackHeld = false;
            m_session->ultimateHeld = false;
            continue;
        }
        if (event.action == InputAction::Ultimate) {
            if (event.kind == InputEventKind::Pressed) {
                m_session->ultimateHeld = true;
                if (!state.player.ultimateActive && nowMs >= state.player.ultimateReadyAtMs && state.player.hp > 0) {
                    triggerCharacterUltimate(state, m_session->nextEntityId, nowMs, m_session->moonChargeEffectId,
                                             m_session->moonFireballReadyAtMs, m_session->playerRuntime,
                                             m_session->pendingMoonRainHits);
                }
            } else {
                m_session->ultimateHeld = false;
            }
            continue;
        }
        if (event.action != InputAction::Attack) {
            continue;
        }
        if (event.kind == InputEventKind::Pressed && event.insideViewport && !m_session->attackHeld) {
            m_session->attackHeld = true;
            if (state.player.hp <= 0) {
                continue;
            }

            QPointF direction = event.logicalPosition + state.camera.worldTopLeft - state.player.pose.worldPosition;
            qreal directionLength = std::hypot(direction.x(), direction.y());
            if (directionLength < 0.001) {
                direction = QPointF(state.player.pose.faceRight ? 1.0 : -1.0, 0.0);
            } else {
                direction /= directionLength;
            }
            if (direction.x() < 0.0) {
                state.player.pose.faceRight = false;
            } else if (direction.x() > 0.0) {
                state.player.pose.faceRight = true;
            }

            switch (state.player.character) {
            case CharacterId::Moon:
                if (state.player.ultimateActive && state.player.ultimateEndsAtMs &&
                    nowMs < *state.player.ultimateEndsAtMs) {
                    if (nowMs >= m_session->moonFireballReadyAtMs) {
                        EntityId effectId = 0;
                        if (!takeEntityId(m_session->nextEntityId, effectId)) {
                            return fail(error, QStringLiteral("Session entity ID space is exhausted."));
                        }
                        EffectView fireball;
                        fireball.id = effectId;
                        fireball.kind = EffectKind::MoonFireball;
                        fireball.phase = EffectPhase::Telegraph;
                        fireball.worldPosition = state.camera.worldTopLeft - QPointF(78.0, 78.0);
                        fireball.targetWorldPosition = event.logicalPosition + state.camera.worldTopLeft;
                        fireball.startedAtMs = nowMs;
                        fireball.endsAtMs = saturatingAdd(nowMs, kMoonUltimateFireballFallDurationMs +
                                                                     kMoonUltimateFireballImpactHoldMs);
                        fireball.radius = 0.0;
                        state.effects.push_back(fireball);
                        EffectRuntime fireballRuntime;
                        fireballRuntime.effectId = effectId;
                        fireballRuntime.nextSpawnAtMs = saturatingAdd(nowMs, kMoonUltimateFireballFallDurationMs);
                        fireballRuntime.startWorldPosition = fireball.worldPosition;
                        m_session->effectRuntime.push_back(fireballRuntime);
                        m_session->moonFireballReadyAtMs = saturatingAdd(nowMs, kMoonUltimateFireballCooldownMs);
                        state.player.skillReadyAtMs = m_session->moonFireballReadyAtMs;
                    }
                    break;
                }
                clearMoonCharge(state, m_session->moonChargeEffectId);
                {
                    EntityId effectId = 0;
                    if (!takeEntityId(m_session->nextEntityId, effectId)) {
                        return fail(error, QStringLiteral("Session entity ID space is exhausted."));
                    }
                    const QPointF target = event.logicalPosition + state.camera.worldTopLeft;
                    EffectView charge;
                    charge.id = effectId;
                    charge.kind = EffectKind::MoonCharge;
                    charge.phase = EffectPhase::Telegraph;
                    charge.worldPosition = target;
                    charge.targetWorldPosition = target;
                    charge.startedAtMs = nowMs;
                    charge.endsAtMs = saturatingAdd(nowMs, kMoonRainChargeDurationMs);
                    state.effects.push_back(charge);
                    m_session->moonChargeEffectId = effectId;
                    state.player.charging = true;
                    state.player.chargeStartedAtMs = nowMs;
                }
                break;
            case CharacterId::Sun: {
                if (nowMs < state.player.attackReadyAtMs ||
                    (state.player.ultimateActive && state.player.energy < kSunUltimateSwordQiEnergyCost)) {
                    break;
                }
                EntityId effectId = 0;
                if (!takeEntityId(m_session->nextEntityId, effectId)) {
                    return fail(error, QStringLiteral("Session entity ID space is exhausted."));
                }
                EffectView slash;
                slash.id = effectId;
                slash.kind = EffectKind::SunSlash;
                slash.phase = EffectPhase::Active;
                slash.worldPosition = state.player.pose.worldPosition + direction * 32.0;
                slash.direction = direction;
                slash.angleDegrees = std::atan2(direction.y(), direction.x()) * 180.0 / 3.14159265358979323846;
                slash.startedAtMs = nowMs;
                slash.endsAtMs = saturatingAdd(nowMs, kApolloSlashDurationMs);
                state.effects.push_back(slash);
                m_session->pendingSunSlashes.push_back({state.player.pose.worldPosition, direction});
                state.player.attackReadyAtMs = saturatingAdd(nowMs, kApolloSlashCooldownMs);
                if (state.player.ultimateActive) {
                    state.player.energy =
                        std::clamp(state.player.energy - static_cast<float>(kSunUltimateSwordQiEnergyCost), 0.0F,
                                   static_cast<float>(state.player.maxEnergy));
                    const auto qiCount =
                        std::count_if(state.attacks.cbegin(), state.attacks.cend(),
                                      [](const AttackView &attack) { return attack.kind == AttackKind::SunSwordQi; });
                    if (qiCount >= static_cast<std::ptrdiff_t>(kSunUltimateSwordQiMaxCount)) {
                        const auto oldest =
                            std::find_if(state.attacks.begin(), state.attacks.end(), [](const AttackView &attack) {
                                return attack.kind == AttackKind::SunSwordQi;
                            });
                        if (oldest != state.attacks.end()) {
                            state.attacks.erase(oldest);
                        }
                    }
                    EntityId attackId = 0;
                    if (!takeEntityId(m_session->nextEntityId, attackId)) {
                        return fail(error, QStringLiteral("Session entity ID space is exhausted."));
                    }
                    AttackView qi;
                    qi.id = attackId;
                    qi.kind = AttackKind::SunSwordQi;
                    qi.worldPosition = state.player.pose.worldPosition + direction * 32.0;
                    qi.worldVelocity = direction * kSunUltimateSwordQiSpeed;
                    qi.angleDegrees = std::atan2(direction.y(), direction.x()) * 180.0 / 3.14159265358979323846;
                    qi.startedAtMs = nowMs;
                    qi.hitArmedAtMs = nowMs;
                    qi.damage = kSunUltimateSwordQiDamage;
                    state.attacks.push_back(qi);
                }
                performedAttack = true;
                break;
            }
            case CharacterId::Love: {
                const bool loveUltimate = state.player.ultimateActive && state.player.ultimateEndsAtMs &&
                                          nowMs < *state.player.ultimateEndsAtMs;
                const int energyCost = kPlayerBulletEnergyCost * (loveUltimate ? kLoveUltimateEnergyCostMultiplier : 1);
                if (state.player.energy < static_cast<float>(energyCost)) {
                    break;
                }
                const int projectileCount = loveUltimate ? 2 : 1;
                const QPointF perpendicular(-direction.y(), direction.x());
                for (int index = 0; index < projectileCount; ++index) {
                    const auto loveBulletCount =
                        std::count_if(state.attacks.cbegin(), state.attacks.cend(),
                                      [](const AttackView &attack) { return isLoveProjectile(attack.kind); });
                    if (loveBulletCount >= static_cast<std::ptrdiff_t>(kPlayerProjectileMaxCount)) {
                        const auto oldest =
                            std::find_if(state.attacks.begin(), state.attacks.end(),
                                         [](const AttackView &attack) { return isLoveProjectile(attack.kind); });
                        if (oldest != state.attacks.end()) {
                            state.attacks.erase(oldest);
                        }
                    }
                    EntityId attackId = 0;
                    if (!takeEntityId(m_session->nextEntityId, attackId)) {
                        return fail(error, QStringLiteral("Session entity ID space is exhausted."));
                    }
                    const qreal offset =
                        loveUltimate ? (index == 0 ? -kLoveUltimateBulletRowOffset : kLoveUltimateBulletRowOffset)
                                     : 0.0;
                    AttackView projectile;
                    projectile.id = attackId;
                    projectile.kind = loveUltimate ? AttackKind::LoveUltimateBullet : AttackKind::LoveBullet;
                    projectile.worldPosition = state.player.pose.worldPosition + perpendicular * offset;
                    projectile.worldVelocity = direction * kPlayerProjectileSpeed;
                    projectile.angleDegrees = std::atan2(direction.y(), direction.x()) * 180.0 / 3.14159265358979323846;
                    projectile.startedAtMs = nowMs;
                    projectile.hitArmedAtMs = nowMs;
                    projectile.damage = 1;
                    state.attacks.push_back(projectile);
                }
                state.player.energy = std::clamp(state.player.energy - static_cast<float>(energyCost), 0.0F,
                                                 static_cast<float>(state.player.maxEnergy));
                performedAttack = true;
                break;
            }
            }
        } else if (event.kind == InputEventKind::Released && m_session->attackHeld) {
            m_session->attackHeld = false;
            if (!state.player.charging || state.player.hp <= 0 || state.player.character != CharacterId::Moon) {
                continue;
            }
            EffectView *charge = findEffect(state, m_session->moonChargeEffectId);
            if (!charge || charge->kind != EffectKind::MoonCharge || !state.player.chargeStartedAtMs) {
                clearMoonCharge(state, m_session->moonChargeEffectId);
                continue;
            }
            const qint64 elapsedMs = elapsedSince(nowMs, *state.player.chargeStartedAtMs);
            charge->radius = moonRainRadius(elapsedMs);
            const int chargeSeconds = moonRainChargeSeconds(elapsedMs);
            const int energyCost = std::min(
                kMoonRainEnergyCostCap, kMoonRainEnergyCostBase + chargeSeconds * kMoonRainEnergyCostBonusPerSecond);
            if (state.player.energy < static_cast<float>(energyCost)) {
                clearMoonCharge(state, m_session->moonChargeEffectId);
                continue;
            }
            state.player.energy = std::clamp(state.player.energy - static_cast<float>(energyCost), 0.0F,
                                             static_cast<float>(state.player.maxEnergy));
            charge->kind = EffectKind::MoonRain;
            charge->phase = EffectPhase::Active;
            charge->startedAtMs = nowMs;
            charge->endsAtMs = saturatingAdd(nowMs, kMoonRainDurationMs);
            const int damage = std::min(kMoonRainDamagePerTickCap, chargeSeconds * kMoonRainDamageBonusPerSecond);
            const EntityId releasedEffectId = m_session->moonChargeEffectId;
            clearMoonCharge(state, m_session->moonChargeEffectId);
            m_session->pendingMoonRainHits.push_back({releasedEffectId, damage});
        }
    }

    if (m_session->ultimateHeld && state.player.hp > 0 && !state.player.ultimateActive &&
        nowMs >= state.player.ultimateReadyAtMs) {
        triggerCharacterUltimate(state, m_session->nextEntityId, nowMs, m_session->moonChargeEffectId,
                                 m_session->moonFireballReadyAtMs, m_session->playerRuntime,
                                 m_session->pendingMoonRainHits);
    }

    const bool left = input.heldActions.contains(InputAction::MoveLeft);
    const bool right = input.heldActions.contains(InputAction::MoveRight);
    const bool up = input.heldActions.contains(InputAction::MoveUp);
    const bool down = input.heldActions.contains(InputAction::MoveDown);
    qreal dx = (left == right) ? 0.0 : (left ? -kPlayerSpeed : kPlayerSpeed);
    qreal dy = (up == down) ? 0.0 : (up ? -kPlayerSpeed : kPlayerSpeed);
    if (dx < 0.0) {
        state.player.pose.faceRight = false;
    } else if (dx > 0.0) {
        state.player.pose.faceRight = true;
    }

    const bool moving = dx != 0.0 || dy != 0.0;
    const bool wantsDash = input.heldActions.contains(InputAction::Dash);
    if (state.player.dashing) {
        if (!moving || !wantsDash || elapsedSince(nowMs, state.player.dashStartedAtMs) >= kPlayerDashMaxDurationMs ||
            state.player.energy <= 0.0F) {
            state.player.dashing = false;
            state.player.dashReadyAtMs = saturatingAdd(nowMs, kPlayerDashCooldownMs);
        }
    } else if (moving && wantsDash && nowMs >= state.player.dashReadyAtMs && state.player.energy > 0.0F &&
               state.player.hp > 0) {
        state.player.dashing = true;
        state.player.dashStartedAtMs = nowMs;
    }
    if (state.player.dashing) {
        state.player.energy =
            std::clamp(state.player.energy - kPlayerDashEnergyCostPerSecond * static_cast<float>(deltaMs) / 1000.0F,
                       0.0F, static_cast<float>(state.player.maxEnergy));
        if (state.player.energy <= 0.0F) {
            state.player.dashing = false;
            state.player.dashReadyAtMs = saturatingAdd(nowMs, kPlayerDashCooldownMs);
        }
    }
    if (state.player.dashing) {
        dx *= kPlayerDashSpeedMultiplier;
        dy *= kPlayerDashSpeedMultiplier;
    }
    const bool lovePurifyActive =
        state.player.character == CharacterId::Love && hasLiveEffect(state, EffectKind::LovePurify, nowMs);
    if (moving && lovePurifyActive) {
        dx = std::trunc(dx * kLovePurifyMoveNumerator / kLovePurifyMoveDenominator);
        dy = std::trunc(dy * kLovePurifyMoveNumerator / kLovePurifyMoveDenominator);
    }
    if (moving && state.player.hp > 0) {
        const QPointF previous = state.player.pose.worldPosition;
        const QPointF candidate = clampPlayerToPlayableBounds(previous + QPointF(dx, dy), level.playableBounds);
        state.player.pose.worldPosition = resolvePlayerObstacleCollision(candidate, previous, state);
    }

    const bool castActive =
        std::any_of(state.effects.cbegin(), state.effects.cend(), [nowMs](const EffectView &effect) {
            return effect.kind == EffectKind::MoonRain && nowMs < effect.endsAtMs;
        });
    if (state.player.dashing && moving &&
        (m_session->lastDashAfterimageAtMs < 0 ||
         elapsedSince(nowMs, m_session->lastDashAfterimageAtMs) >= kPlayerDashAfterimageSpawnIntervalMs)) {
        EntityId effectId = 0;
        if (takeEntityId(m_session->nextEntityId, effectId)) {
            EffectView afterimage;
            afterimage.id = effectId;
            afterimage.kind = EffectKind::DashAfterimage;
            afterimage.phase = EffectPhase::Fading;
            afterimage.worldPosition = state.player.pose.worldPosition;
            afterimage.opacity = 0.5;
            afterimage.startedAtMs = nowMs;
            afterimage.endsAtMs = saturatingAdd(nowMs, kPlayerDashAfterimageLifetimeMs);
            afterimage.actorPose = state.player.pose;
            afterimage.actorPose->action = ActorAction::Dash;
            afterimage.actorPose->actionStartedAtMs = nowMs;
            state.effects.push_back(afterimage);
            m_session->lastDashAfterimageAtMs = nowMs;
        }
    }
    const ActorAction action = state.player.hp <= 0             ? ActorAction::Dead
                               : state.player.dashing && moving ? ActorAction::Dash
                               : performedAttack                ? ActorAction::Attack
                               : moving                         ? ActorAction::Walk
                               : state.player.charging          ? ActorAction::Charge
                               : castActive                     ? ActorAction::Cast
                                                                : ActorAction::Idle;
    setActorAction(state.player.pose, action, nowMs);

    if (!updateEnemyActors(state, level, m_session->enemyRuntime, m_session->effectRuntime, m_session->randomEngine,
                           m_session->nextEntityId, nowMs)) {
        return fail(error,
                    QStringLiteral("Enemy runtime state is incomplete or the session entity ID space is exhausted."));
    }
    for (EnemyRuntime &runtime : m_session->enemyRuntime) {
        if (runtime.moonCageEffectId == 0) {
            continue;
        }
        EnemyState *owner = nullptr;
        const auto foundEnemy = std::find_if(state.enemies.begin(), state.enemies.end(),
                                             [&runtime](EnemyState &enemy) { return enemy.id == runtime.actorId; });
        if (foundEnemy != state.enemies.end()) {
            owner = &*foundEnemy;
        }
        EffectView *cage = findEffect(state, runtime.moonCageEffectId);
        if (runtime.moonCageEndsAtMs <= nowMs || !owner || !owner->alive || !cage) {
            const EntityId expiredId = runtime.moonCageEffectId;
            state.effects.erase(std::remove_if(state.effects.begin(), state.effects.end(),
                                               [expiredId](const EffectView &e) { return e.id == expiredId; }),
                                state.effects.end());
            runtime.moonCageEffectId = 0;
            runtime.moonCageEndsAtMs = 0;
        } else {
            cage->worldPosition = owner->pose.worldPosition;
            cage->endsAtMs = runtime.moonCageEndsAtMs;
        }
    }
    updateAttachedPlayerEffects(state);
    // The slash visual follows the player after this step's movement; resolve its hit from that same position.
    for (PendingSunSlash &slash : m_session->pendingSunSlashes) {
        slash.origin = state.player.pose.worldPosition;
    }
    m_session->actorsUpdated = true;
    m_session->activeStepMs = nowMs;
    return true;
}

bool GameSession::updateCombat(qint64 nowMs, QString *error) {
    if (error) {
        error->clear();
    }
    if (!m_session) {
        return fail(error, QStringLiteral("Cannot update combat before session initialization."));
    }
    if (!m_session->actorsUpdated || nowMs != m_session->activeStepMs) {
        return fail(error, QStringLiteral("Combat update must complete the current actor step at the same time."));
    }

    GameState &state = m_session->state;
    if (state.result.outcome != GameOutcome::None) {
        state.nowMs = nowMs;
        state.effects.erase(std::remove_if(state.effects.begin(), state.effects.end(),
                                           [nowMs](const EffectView &effect) {
                                               return effect.kind != EffectKind::MoonCharge &&
                                                      effect.kind != EffectKind::SunCriticalHalo &&
                                                      effect.endsAtMs <= nowMs;
                                           }),
                            state.effects.end());
        m_session->actorsUpdated = false;
        m_session->hasCompletedStep = true;
        m_session->activeStepMs = -1;
        return true;
    }
    updateDrops(state, m_session->level);
    resolvePlayerEnemyCollisions(state, m_session->level);
    state.camera.worldTopLeft = cameraTopLeftFor(m_session->level.worldBounds, state.player.pose.worldPosition);
    updateEnemyVisibility(state, m_session->level);
    if (state.player.charging && state.player.chargeStartedAtMs) {
        if (EffectView *charge = findEffect(state, m_session->moonChargeEffectId)) {
            charge->radius = moonRainRadius(elapsedSince(nowMs, *state.player.chargeStartedAtMs));
        }
    }

    updateSunSlashes(state, m_session->pendingSunSlashes, m_session->enemyRuntime, m_session->nextEntityId,
                     m_session->randomEngine, m_session->level, nowMs);

    for (const PendingMoonRainHit &pendingHit : m_session->pendingMoonRainHits) {
        const EffectView *rainView = findEffect(state, pendingHit.effectId);
        if (rainView && rainView->kind == EffectKind::MoonRain && rainView->radius > 0.0 && pendingHit.damage > 0) {
            const EffectView rain = *rainView;
            for (EnemyState &enemy : state.enemies) {
                if (!enemy.alive || enemy.hp <= 0) {
                    continue;
                }
                const QPointF delta = enemy.pose.worldPosition - rain.worldPosition;
                const qreal effectiveRadius = rain.radius + enemyAttackHitRadius(enemy.kind);
                if (delta.x() * delta.x() + delta.y() * delta.y() > effectiveRadius * effectiveRadius) {
                    continue;
                }
                applyEnemyDamage(state, enemy, findEnemyRuntime(m_session->enemyRuntime, enemy.id), pendingHit.damage,
                                 nowMs, m_session->nextEntityId, m_session->randomEngine, m_session->level);
            }

            const qreal areaSquared = rain.radius * rain.radius;
            for (ObstacleState &obstacle : state.obstacles) {
                if (obstacle.destroyed || !obstacle.definition.destructible ||
                    obstacle.definition.kind != ObstacleKind::Crate || obstacle.hp <= 0) {
                    continue;
                }
                const QPointF delta = obstacle.definition.worldPosition - rain.worldPosition;
                if (delta.x() * delta.x() + delta.y() * delta.y() > areaSquared) {
                    continue;
                }
                --obstacle.hp;
                if (obstacle.hp <= 0) {
                    obstacle.hp = 0;
                    obstacle.destroyed = true;
                    const int roll = std::uniform_int_distribution<int>(0, 99)(m_session->randomEngine);
                    if (roll < 10) {
                        spawnSingleDrop(state, m_session->nextEntityId, m_session->randomEngine, m_session->level,
                                        DropKind::EnergyPotion, obstacle.definition.worldPosition, 0);
                    } else if (roll < 17) {
                        spawnSingleDrop(state, m_session->nextEntityId, m_session->randomEngine, m_session->level,
                                        DropKind::LifePotion, obstacle.definition.worldPosition, 0);
                    }
                }
            }
        }
    }
    m_session->pendingMoonRainHits.clear();

    updateMoonFireballs(state, m_session->effectRuntime, m_session->enemyRuntime, m_session->nextEntityId,
                        m_session->randomEngine, m_session->level, nowMs);

    updateProjectiles(state, m_session->enemyRuntime, m_session->nextEntityId, m_session->randomEngine,
                      m_session->level, nowMs, m_session->moonChargeEffectId, m_session->playerRuntime);
    updateEnemyHazards(state, m_session->effectRuntime, m_session->moonChargeEffectId, nowMs, m_session->playerRuntime,
                       m_session->randomEngine);
    materializePendingLovePurify(state, m_session->playerRuntime, m_session->nextEntityId, nowMs);
    if (!updateBossCrossBarrage(state, m_session->enemyRuntime, m_session->nextEntityId, nowMs)) {
        return fail(error, QStringLiteral("Boss attack could not allocate a session entity ID."));
    }
    if (state.player.hp <= 0) {
        clearMoonCharge(state, m_session->moonChargeEffectId);
        m_session->attackHeld = false;
        m_session->ultimateHeld = false;
        m_session->pendingMoonRainHits.clear();
        m_session->pendingSunSlashes.clear();
        state.attacks.clear();
    }
    updateGameResult(state, m_session->level, nowMs);

    state.camera.worldTopLeft = cameraTopLeftFor(m_session->level.worldBounds, state.player.pose.worldPosition);
    updateEnemyVisibility(state, m_session->level);
    state.nowMs = nowMs;
    state.effects.erase(std::remove_if(state.effects.begin(), state.effects.end(),
                                       [nowMs](const EffectView &effect) {
                                           return effect.kind != EffectKind::MoonCharge &&
                                                  effect.kind != EffectKind::SunCriticalHalo &&
                                                  effect.endsAtMs <= nowMs;
                                       }),
                        state.effects.end());
    if (!findEffect(state, m_session->moonChargeEffectId)) {
        m_session->moonChargeEffectId = 0;
    }

    m_session->actorsUpdated = false;
    m_session->hasCompletedStep = true;
    m_session->activeStepMs = -1;
    return true;
}

bool GameSession::applyStage(const StageCommand &command, qint64 nowMs, QString *error) {
    if (error) {
        error->clear();
    }
    if (!m_session) {
        if (error) {
            *error = QStringLiteral("Cannot apply a stage before session initialization.");
        }
        return false;
    }
    if (nowMs < m_session->state.nowMs) {
        if (error) {
            *error = QStringLiteral("Stage time cannot move backwards.");
        }
        return false;
    }
    if (m_session->state.result.outcome != GameOutcome::None) {
        if (error) {
            *error = QStringLiteral("Cannot apply a stage after the game result has been finalized.");
        }
        return false;
    }
    if (!validateStage(command, m_session->state, m_session->level, error)) {
        return false;
    }

    try {
        if (command.boss.has_value() && command.enemies.size() == std::numeric_limits<std::size_t>::max()) {
            if (error) {
                *error = QStringLiteral("Stage contains too many enemy spawns.");
            }
            return false;
        }
        const std::size_t newEnemyCount = command.enemies.size() + (command.boss.has_value() ? 1U : 0U);
        std::vector<EnemyState> newEnemies;
        newEnemies.reserve(newEnemyCount);
        EntityId nextEntityId = m_session->nextEntityId;
        std::mt19937 candidateRandomEngine = m_session->randomEngine;

        const auto appendSpawn = [&](const EnemySpawn &spawn) -> bool {
            EntityId id = 0;
            if (!takeEntityId(nextEntityId, id)) {
                return false;
            }
            newEnemies.push_back(makeEnemyState(spawn, nowMs, id));
            return true;
        };

        for (const EnemySpawn &spawn : command.enemies) {
            if (!appendSpawn(spawn)) {
                if (error) {
                    *error = QStringLiteral("Session entity ID space is exhausted.");
                }
                return false;
            }
        }
        if (command.boss && !appendSpawn(*command.boss)) {
            if (error) {
                *error = QStringLiteral("Session entity ID space is exhausted.");
            }
            return false;
        }

        for (EnemyState &enemy : newEnemies) {
            QPointF correctedPosition = enemy.pose.worldPosition;
            if (!resolveSpawnOutsideObstacles(correctedPosition, enemy.kind, m_session->state,
                                              m_session->level.playableBounds)) {
                if (error) {
                    *error = QStringLiteral("Enemy spawn cannot be resolved outside obstacles and playable bounds.");
                }
                return false;
            }
            enemy.pose.worldPosition = correctedPosition;
        }

        if (command.action == StageAction::InitialNormal && m_session->flags.startNormalBattleWithSixEnemies &&
            newEnemies.size() > kMaxAliveNormalBattleEnemies) {
            std::vector<std::size_t> indices(newEnemies.size());
            for (std::size_t index = 0; index < indices.size(); ++index) {
                indices[index] = index;
            }
            const QPointF playerPosition = m_session->state.player.pose.worldPosition;
            const auto distanceSquared = [&newEnemies, &playerPosition](std::size_t index) {
                const QPointF delta = newEnemies[index].pose.worldPosition - playerPosition;
                return delta.x() * delta.x() + delta.y() * delta.y();
            };
            std::stable_sort(indices.begin(), indices.end(), [&distanceSquared](std::size_t left, std::size_t right) {
                return distanceSquared(left) < distanceSquared(right);
            });
            std::vector<bool> alive(newEnemies.size(), false);
            for (std::size_t index = 0; index < kMaxAliveNormalBattleEnemies; ++index) {
                alive[indices[index]] = true;
            }
            for (std::size_t index = 0; index < newEnemies.size(); ++index) {
                if (!alive[index]) {
                    newEnemies[index].alive = false;
                    newEnemies[index].visible = false;
                    newEnemies[index].hp = 0;
                }
            }
        }

        std::vector<EnemyState> candidateEnemies;
        if (command.action == StageAction::InitialNormal) {
            candidateEnemies = m_session->state.enemies;
        } else {
            const auto bossCount = static_cast<std::size_t>(
                std::count_if(m_session->state.enemies.cbegin(), m_session->state.enemies.cend(),
                              [](const EnemyState &enemy) { return enemy.tier == EnemyTier::Boss; }));
            if (bossCount > candidateEnemies.max_size() - newEnemies.size()) {
                if (error) {
                    *error = QStringLiteral("Stage contains too many enemy states.");
                }
                return false;
            }
            candidateEnemies.reserve(bossCount + newEnemies.size());
            for (const EnemyState &enemy : m_session->state.enemies) {
                if (enemy.tier == EnemyTier::Boss) {
                    candidateEnemies.push_back(enemy);
                }
            }
        }
        if (newEnemies.size() > candidateEnemies.max_size() - candidateEnemies.size()) {
            if (error) {
                *error = QStringLiteral("Stage contains too many enemy states.");
            }
            return false;
        }
        candidateEnemies.reserve(candidateEnemies.size() + newEnemies.size());
        candidateEnemies.insert(candidateEnemies.end(), std::make_move_iterator(newEnemies.begin()),
                                std::make_move_iterator(newEnemies.end()));
        std::vector<EnemyRuntime> candidateEnemyRuntime;
        candidateEnemyRuntime.reserve(candidateEnemies.size());
        for (const EnemyState &enemy : candidateEnemies) {
            const EnemyRuntime *previous = findEnemyRuntime(m_session->enemyRuntime, enemy.id);
            candidateEnemyRuntime.push_back(previous ? *previous
                                                     : makeEnemyRuntime(enemy, nowMs, candidateRandomEngine));
        }
        // All allocations and validation are complete. The following commit operations do not allocate.
        m_session->state.enemies.swap(candidateEnemies);
        m_session->enemyRuntime.swap(candidateEnemyRuntime);
        m_session->randomEngine = std::move(candidateRandomEngine);
        m_session->state.phase =
            command.action == StageAction::InitialNormal ? BattlePhase::NormalFight : BattlePhase::BossFight;
        m_session->state.nowMs = nowMs;
        m_session->lastPlayerUpdateAtMs = nowMs;
        m_session->nextEntityId = nextEntityId;
        return true;
    } catch (const std::bad_alloc &) {
        setPreparationError(error);
        return false;
    } catch (const std::length_error &) {
        setPreparationError(error);
        return false;
    }
}

const GameState *GameSession::state() const { return m_session ? &m_session->state : nullptr; }

GameResult GameSession::result() const { return m_session ? m_session->state.result : GameResult{}; }

void GameSession::end() { m_session.reset(); }

} // namespace QtPort
