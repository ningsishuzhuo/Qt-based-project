#pragma once

#include "game/game_types.h"
#include "game/level/level_definition.h"

#include <QPointF>
#include <QSizeF>

#include <optional>
#include <vector>

namespace QtPort {

enum class ActorAction { Idle, Walk, Dash, Charge, Cast, AttackWindup, Attack, Slam, Roar, Jump, Dead };

struct ActorPose {
    QPointF worldPosition;
    bool faceRight = true;
    ActorAction action = ActorAction::Idle;
    qint64 actionStartedAtMs = 0;
};

struct CameraState {
    QPointF worldTopLeft;
    QSizeF logicalSize{800.0, 600.0};
};

struct PlayerState {
    CharacterId character = CharacterId::Moon;
    ActorPose pose;
    int hp = 0;
    int maxHp = 0;
    int armor = 0;
    int maxArmor = 0;
    int maxEnergy = 0;
    float energy = 0.0F;
    qint64 attackReadyAtMs = 0;
    qint64 skillReadyAtMs = 0;
    qint64 ultimateReadyAtMs = 0;
    qint64 dashReadyAtMs = 0;
    qint64 dashStartedAtMs = 0;
    int sunCriticalHitCount = 0;
    bool charging = false;
    bool dashing = false;
    bool ultimateActive = false;
    std::optional<qint64> chargeStartedAtMs;
    std::optional<qint64> ultimateEndsAtMs;
};

struct EnemyState {
    EntityId id = 0;
    EnemyKind kind = EnemyKind::Miner;
    EnemyTier tier = EnemyTier::Normal;
    ActorPose pose;
    int hp = 0;
    int maxHp = 0;
    bool alive = false;
    bool visible = false;
    bool breakStateActive = false;
};

enum class AttackKind { PlayerBullet, LoveBullet, LoveUltimateBullet, SunSwordQi, MinerBullet, BossCrossBullet };

struct AttackView {
    EntityId id = 0;
    AttackKind kind = AttackKind::PlayerBullet;
    QPointF worldPosition;
    QPointF worldVelocity;
    qreal angleDegrees = 0.0;
    qint64 startedAtMs = 0;
    qint64 hitArmedAtMs = 0;
    int damage = 0;
};

enum class EffectKind {
    DashAfterimage,
    SunSlash,
    SunCriticalHalo,
    SunShield,
    MoonCharge,
    MoonRain,
    MoonFireball,
    MoonWave,
    MoonCage,
    LoveRecover,
    LovePurify,
    Shockwave,
    EmpoweredShockwave,
    IceSpikeRow,
    ArmorBreak
};
enum class EffectPhase { Telegraph, Active, Fading };

struct EffectView {
    EntityId id = 0;
    EffectKind kind = EffectKind::DashAfterimage;
    EffectPhase phase = EffectPhase::Active;
    QPointF worldPosition;
    QPointF targetWorldPosition;
    QPointF direction;
    QSizeF worldSize;
    qreal radius = 0.0;
    qreal angleDegrees = 0.0;
    qreal opacity = 1.0;
    qint64 startedAtMs = 0;
    qint64 endsAtMs = 0;
    int revealedCount = 0;
    std::optional<ActorPose> actorPose;
};

enum class DropKind { Energy, RecoverPotion, EnergyPotion, LifePotion };

struct DropState {
    EntityId id = 0;
    DropKind kind = DropKind::Energy;
    QPointF worldPosition;
    QPointF worldVelocity;
    int value = 0;
    int settleStepsRemaining = 0;
    bool active = false;
};

struct ObstacleState {
    EntityId id = 0;
    ObstacleDefinition definition;
    int hp = 0;
    bool destroyed = false;
};

struct GameState {
    qint64 nowMs = 0;
    LevelId levelId = LevelId::Icefield;
    BattlePhase phase = BattlePhase::Ready;
    CameraState camera;
    PlayerState player;
    GameResult result;
    std::vector<EnemyState> enemies;
    std::vector<AttackView> attacks;
    std::vector<EffectView> effects;
    std::vector<DropState> drops;
    std::vector<ObstacleState> obstacles;
};

} // namespace QtPort
